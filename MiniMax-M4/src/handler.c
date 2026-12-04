#define _CRT_SECURE_NO_WARNINGS
#include "handler.h"
#include "http.h"
#include "page.h"
#include "util.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define BUF_SIZE 8192
#define TEXT_TYPE "text/plain; charset=utf-8"

static int exists(const wchar_t *path)
{
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

static int is_dir(const wchar_t *path)
{
    DWORD attr = GetFileAttributesW(path);

    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static int fail(SOCKET client, int code, const char *status)
{
    char body[64];

    snprintf(body, sizeof body, "%d %s\n", code, status);
    http_reply(client, code, status, TEXT_TYPE, body);
    return code;
}

static int redirect(SOCKET client, const char *url)
{
    char head[6400], location[6200];
    int n;

    url_encode(url, location, sizeof location);
    n = snprintf(head, sizeof head, "HTTP/1.1 301 Moved Permanently\r\nLocation: %s/\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", location);
    http_send(client, head, (size_t)n);
    return 301;
}

static int handle_get(SOCKET client, const Config *cfg, const Request *req)
{
    wchar_t path[PATH_LEN];
    size_t len = strlen(req->path);
    int i;

    if (!path_resolve(cfg->root, req->path, path, PATH_LEN)) return fail(client, 400, "Bad Request");
    if (!exists(path)) return fail(client, 404, "Not Found");
    if (!is_dir(path)) return http_file(client, path, http_type(req->path)) ? 200 : fail(client, 404, "Not Found");
    if (len && req->path[len - 1] != '/') return redirect(client, req->path);
    for (i = 0; i < cfg->index_count; i++) {
        wchar_t name[NAME_LEN], index[PATH_LEN];
        if (!utf8_to_wide(cfg->index[i], name, NAME_LEN)) continue;
        swprintf(index, PATH_LEN, L"%s\\%s", path, name);
        if (exists(index) && !is_dir(index)) return http_file(client, index, http_type(cfg->index[i])) ? 200 : fail(client, 404, "Not Found");
    }
    page_listing(client, path, req->path);
    return 200;
}

static int handle_put(SOCKET client, const Config *cfg, const Request *req, const char *body, size_t have)
{
    wchar_t path[PATH_LEN], dir[PATH_LEN], *slash;
    HANDLE file;
    char buf[65536];
    DWORD written;
    long long left;
    int ok;

    if (req->length < 0) return fail(client, 411, "Length Required");
    if (!path_resolve(cfg->root, req->path, path, PATH_LEN)) return fail(client, 400, "Bad Request");
    if (!*req->path || req->path[strlen(req->path) - 1] == '/') return fail(client, 400, "Bad Request");
    if (is_dir(path)) return fail(client, 409, "Conflict");
    wcsncpy(dir, path, PATH_LEN - 1);
    dir[PATH_LEN - 1] = 0;
    slash = wcsrchr(dir, L'\\');
    if (slash) {
        *slash = 0;
        make_dirs(dir);
    }
    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return fail(client, 403, "Forbidden");
    if ((long long)have > req->length) have = (size_t)req->length;
    left = req->length - (long long)have;
    ok = WriteFile(file, body, (DWORD)have, &written, NULL) && written == have;
    while (ok && left > 0) {
        int want = (int)(left < (long long)sizeof buf ? left : (long long)sizeof buf);
        int n = recv(client, buf, want, 0);
        if (n <= 0) break;
        ok = WriteFile(file, buf, (DWORD)n, &written, NULL) && written == (DWORD)n;
        left -= n;
    }
    CloseHandle(file);
    if (!ok || left > 0) {
        DeleteFileW(path);
        return fail(client, 500, "Internal Server Error");
    }
    return fail(client, 201, "Created");
}

void handle_client(SOCKET client, const Config *cfg)
{
    char buf[BUF_SIZE];
    Request req;
    size_t body, have;
    int code;

    if (!http_read(client, buf, sizeof buf, &req, &body, &have)) return;
    if (text_eq(req.method, "GET")) {
        code = handle_get(client, cfg, &req);
    } else if (text_eq(req.method, "PUT")) {
        code = handle_put(client, cfg, &req, buf + body, have - body);
    } else {
        code = fail(client, 405, "Method Not Allowed");
    }
    printf("%s %s %d\n", req.method, req.path, code);
}
