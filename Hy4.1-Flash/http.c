#include "http.h"
#include "fs.h"
#include "net.h"
#include "page.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void reply(SOCKET s, int code, const char *reason, const char *extra,
                  const char *body)
{
    char hdr[512];
    int len = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\nContent-Type: text/plain; charset=utf-8\r\n"
        "Content-Length: %Iu\r\nConnection: close\r\n%s\r\n",
        code, reason, strlen(body), extra ? extra : "");
    if (len > 0) {
        net_send(s, hdr, len);
        if (*body) net_send(s, body, (int)strlen(body));
    }
}

static void redirect(SOCKET s, const char *loc)
{
    char hdr[1024];
    int len = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 301 Moved Permanently\r\nLocation: %s\r\n"
        "Content-Length: 0\r\nConnection: close\r\n\r\n", loc);
    if (len > 0) net_send(s, hdr, len);
}

int http_handle(SOCKET s, const Config *cfg)
{
    char line[8192], path[4096], method[16], ver[32], loc[4096];
    unsigned __int64 clen = 0;
    int has_len = 0, chunked = 0, n, head;
    wchar_t full[4096];
    char *q;
    n = net_recv_line(s, line, sizeof(line));
    if (n <= 0 || sscanf(line, "%15s %4095s %31s", method, path, ver) != 3) return 0;
    while ((n = net_recv_line(s, line, sizeof(line))) > 0) {
        if (!_strnicmp(line, "Content-Length:", 15)) {
            clen = _strtoui64(line + 15, NULL, 10);
            has_len = 1;
        } else if (!_strnicmp(line, "Transfer-Encoding:", 18) &&
                   !_strnicmp(line + 18, " chunked", 8)) {
            chunked = 1;
        }
    }
    if (n < 0) return 0;
    q = strchr(path, '?');
    if (q) *q = 0;
    if (!path_resolve(cfg->root, path, full, 4096)) {
        reply(s, 400, "Bad Request", "", "Bad Request\r\n");
        return 0;
    }
    head = !strcmp(method, "HEAD");
    if (!strcmp(method, "GET") || head) {
        if (fs_is_dir(full)) {
            size_t l = strlen(path);
            if (l == 0 || path[l - 1] != '/') {
                if (snprintf(loc, sizeof(loc), "%s/", path) > 0) redirect(s, loc);
                return 0;
            }
            if (!head) page_send_dir(full, path, s);
            else {
                reply(s, 200, "OK", "", "");
            }
        } else if (fs_is_file(full)) {
            fs_send_file(full, s, head);
        } else {
            reply(s, 404, "Not Found", "", "Not Found\r\n");
        }
    } else if (!strcmp(method, "PUT")) {
        if (chunked) {
            reply(s, 501, "Not Implemented", "", "Chunked not supported\r\n");
        } else if (!has_len) {
            reply(s, 411, "Length Required", "", "Content-Length required\r\n");
        } else if (fs_is_dir(full) || !fs_parent_exists(full)) {
            reply(s, 409, "Conflict", "", "Invalid target\r\n");
        } else if (fs_recv_file(full, s, clen)) {
            reply(s, 201, "Created", "", "");
        } else {
            reply(s, 500, "Internal Server Error", "", "Write failed\r\n");
        }
    } else {
        reply(s, 405, "Method Not Allowed", "Allow: GET, HEAD, PUT\r\n",
              "Method Not Allowed\r\n");
    }
    return 1;
}
