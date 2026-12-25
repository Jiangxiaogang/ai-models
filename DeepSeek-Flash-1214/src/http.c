#include "http.h"
#include "fs.h"
#include "page.h"
#include "util.h"
#include <stdio.h>
#include <string.h>

#define MAX_TARGET 2048

typedef struct {
    SOCKET sock;
    char buf[8192];
    int pos;
    int len;
} Reader;

typedef struct {
    char method[16];
    char raw_target[MAX_TARGET];
    char path[MAX_TARGET];
    long long content_length;
    int have_length;
    int chunked;
    int expect_continue;
} HttpRequest;

static int http_send_all(SOCKET s, const char *data, size_t len)
{
    size_t sent = 0;

    while (sent < len) {
        size_t rest = len - sent;
        int chunk = rest > 65536 ? 65536 : (int)rest;
        int n = send(s, data + sent, chunk, 0);
        if (n == SOCKET_ERROR || n <= 0) {
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

static int send_head(SOCKET s, int code, const char *reason, const char *ctype,
                     unsigned long long len, const char *extra)
{
    char buf[1024];
    int n;

    n = snprintf(buf, sizeof buf,
                 "HTTP/1.1 %d %s\r\n"
                 "Server: HttpFileServer\r\n"
                 "Content-Type: %s\r\n"
                 "Content-Length: %llu\r\n"
                 "Connection: close\r\n"
                 "%s"
                 "\r\n",
                 code, reason, ctype, len, extra ? extra : "");
    if (n <= 0 || (size_t)n >= sizeof buf) {
        return -1;
    }
    return http_send_all(s, buf, (size_t)n);
}

static void send_error(SOCKET s, int code, const char *reason, int head, const char *extra)
{
    char body[256];
    int n;

    n = snprintf(body, sizeof body,
                 "<!doctype html><meta charset=\"utf-8\"><title>%d %s</title>"
                 "<h1>%d %s</h1>",
                 code, reason, code, reason);
    if (n < 0) {
        n = 0;
    }
    if (send_head(s, code, reason, "text/html; charset=utf-8", (unsigned long long)n, extra) == 0 && !head) {
        http_send_all(s, body, (size_t)n);
    }
}

static int reader_read(Reader *r, char *dst, int max)
{
    int n;

    if (max <= 0) {
        return 0;
    }
    if (r->pos >= r->len) {
        int got = recv(r->sock, r->buf, (int)sizeof r->buf, 0);
        if (got <= 0) {
            return 0;
        }
        r->pos = 0;
        r->len = got;
    }
    n = r->len - r->pos;
    if (n > max) {
        n = max;
    }
    memcpy(dst, r->buf + r->pos, (size_t)n);
    r->pos += n;
    return n;
}

static int read_line(Reader *r, char *out, int cap, int *out_len)
{
    int n = 0;

    for (;;) {
        char c;
        if (reader_read(r, &c, 1) <= 0) {
            return 0;
        }
        if (c == '\n') {
            break;
        }
        if (c == '\r') {
            continue;
        }
        if (n >= cap - 1) {
            return -1;
        }
        out[n++] = c;
    }
    out[n] = 0;
    *out_len = n;
    return 1;
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static int url_decode_path(const char *src, char *dst, int cap)
{
    int n = 0;

    while (*src) {
        unsigned char c;
        if (*src == '%') {
            int hi;
            int lo;
            if (!src[1] || !src[2]) {
                return -1;
            }
            hi = hex_val(src[1]);
            lo = hex_val(src[2]);
            if (hi < 0 || lo < 0) {
                return -1;
            }
            c = (unsigned char)((hi << 4) | lo);
            src += 3;
        } else {
            c = (unsigned char)*src++;
        }
        if (c == 0 || n >= cap - 1) {
            return -1;
        }
        dst[n++] = (char)c;
    }
    dst[n] = 0;
    return 0;
}

static int parse_request(Reader *r, HttpRequest *req)
{
    char line[4096];
    int len = 0;
    int rc;
    char *sp1;
    char *target;
    char *sp2;
    char *p;
    int header_count = 0;

    memset(req, 0, sizeof *req);
    req->content_length = -1;
    rc = read_line(r, line, (int)sizeof line, &len);
    if (rc == 0) {
        return 0;
    }
    if (rc < 0) {
        return -1;
    }
    sp1 = strchr(line, ' ');
    if (!sp1) {
        return -1;
    }
    *sp1 = 0;
    if (strlen(line) >= sizeof req->method) {
        return -1;
    }
    memcpy(req->method, line, strlen(line) + 1);
    target = sp1 + 1;
    sp2 = strchr(target, ' ');
    if (!sp2) {
        return -1;
    }
    *sp2 = 0;
    if (strncmp(sp2 + 1, "HTTP/", 5) != 0) {
        return -1;
    }
    if (target[0] != '/' || strlen(target) >= sizeof req->raw_target) {
        return -1;
    }
    p = strchr(target, '?');
    if (p) {
        *p = 0;
    }
    for (p = target; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c <= 0x20 || c == 0x7f) {
            return -1;
        }
    }
    if (url_decode_path(target, req->path, (int)sizeof req->path) != 0) {
        return -1;
    }
    memcpy(req->raw_target, target, strlen(target) + 1);

    for (;;) {
        char *colon;
        char *value;
        char *end;
        rc = read_line(r, line, (int)sizeof line, &len);
        if (rc <= 0) {
            return -1;
        }
        if (len == 0) {
            break;
        }
        if (++header_count > 100) {
            return -1;
        }
        colon = strchr(line, ':');
        if (!colon) {
            continue;
        }
        *colon = 0;
        value = colon + 1;
        while (*value == ' ' || *value == '\t') {
            value++;
        }
        end = value + strlen(value);
        while (end > value && (end[-1] == ' ' || end[-1] == '\t')) {
            end--;
        }
        *end = 0;
        if (_stricmp(line, "Content-Length") == 0) {
            long long cl;
            if (parse_ll(value, &cl) != 0) {
                return -1;
            }
            if (req->have_length && req->content_length != cl) {
                return -1;
            }
            req->content_length = cl;
            req->have_length = 1;
        } else if (_stricmp(line, "Expect") == 0) {
            if (_stricmp(value, "100-continue") == 0) {
                req->expect_continue = 1;
            }
        } else if (_stricmp(line, "Transfer-Encoding") == 0) {
            if (_stricmp(value, "chunked") == 0) {
                req->chunked = 1;
            }
        }
    }
    return 1;
}

static void serve_file(SOCKET s, const wchar_t *full, int head)
{
    HANDLE h;
    LARGE_INTEGER size;
    char buf[32768];

    h = CreateFileW(full, GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        send_error(s, 403, "Forbidden", head, NULL);
        return;
    }
    if (!GetFileSizeEx(h, &size)) {
        CloseHandle(h);
        send_error(s, 500, "Internal Server Error", head, NULL);
        return;
    }
    if (send_head(s, 200, "OK", "application/octet-stream",
                  (unsigned long long)size.QuadPart,
                  "Content-Disposition: attachment\r\n") != 0 || head) {
        CloseHandle(h);
        return;
    }
    for (;;) {
        DWORD n = 0;
        if (!ReadFile(h, buf, (DWORD)sizeof buf, &n, NULL) || n == 0) {
            break;
        }
        if (http_send_all(s, buf, (size_t)n) != 0) {
            break;
        }
    }
    CloseHandle(h);
}

static void serve_dir(SOCKET s, const HttpRequest *req, const wchar_t *full, int head)
{
    StrBuf page;

    sb_init(&page);
    if (page_render_dir(&page, req->path, full) != 0) {
        sb_free(&page);
        send_error(s, 500, "Internal Server Error", head, NULL);
        return;
    }
    if (send_head(s, 200, "OK", "text/html; charset=utf-8",
                  (unsigned long long)page.len, NULL) == 0 && !head) {
        http_send_all(s, page.data, page.len);
    }
    sb_free(&page);
}

static void handle_get(SOCKET s, const HttpRequest *req, const wchar_t *root, int head)
{
    wchar_t full[MAX_PATH];
    int trailing = 0;
    DWORD attr;

    if (fs_resolve(root, req->path, full, MAX_PATH, &trailing) != 0) {
        send_error(s, 400, "Bad Request", head, NULL);
        return;
    }
    attr = GetFileAttributesW(full);
    if (attr == INVALID_FILE_ATTRIBUTES) {
        send_error(s, 404, "Not Found", head, NULL);
        return;
    }
    if (attr & FILE_ATTRIBUTE_DIRECTORY) {
        if (!trailing) {
            char loc[MAX_TARGET + 32];
            int n = snprintf(loc, sizeof loc, "Location: %s/\r\n", req->raw_target);
            if (n <= 0 || (size_t)n >= sizeof loc) {
                send_error(s, 500, "Internal Server Error", head, NULL);
                return;
            }
            send_head(s, 301, "Moved Permanently", "text/html; charset=utf-8", 0, loc);
            return;
        }
        serve_dir(s, req, full, head);
        return;
    }
    serve_file(s, full, head);
}

static void handle_put(Reader *r, const HttpRequest *req, const wchar_t *root)
{
    wchar_t full[MAX_PATH];
    int trailing = 0;
    DWORD attr;
    HANDLE h;
    char buf[16384];
    long long remain;
    static const char cont[] = "HTTP/1.1 100 Continue\r\n\r\n";

    if (fs_resolve(root, req->path, full, MAX_PATH, &trailing) != 0 || trailing) {
        send_error(r->sock, 400, "Bad Request", 0, NULL);
        return;
    }
    if (!req->have_length && !req->chunked) {
        send_error(r->sock, 411, "Length Required", 0, NULL);
        return;
    }
    if (req->chunked) {
        send_error(r->sock, 501, "Not Implemented", 0, NULL);
        return;
    }
    attr = GetFileAttributesW(full);
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        send_error(r->sock, 409, "Conflict", 0, NULL);
        return;
    }
    if (req->expect_continue) {
        if (http_send_all(r->sock, cont, sizeof cont - 1) != 0) {
            return;
        }
    }
    if (fs_ensure_parent(root, full) != 0) {
        send_error(r->sock, 403, "Forbidden", 0, NULL);
        return;
    }
    h = CreateFileW(full, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        send_error(r->sock, 403, "Forbidden", 0, NULL);
        return;
    }
    remain = req->content_length;
    while (remain > 0) {
        int want = remain > (long long)sizeof buf ? (int)sizeof buf : (int)remain;
        int got = 0;
        DWORD written = 0;
        while (got < want) {
            int n = reader_read(r, buf + got, want - got);
            if (n <= 0) {
                CloseHandle(h);
                DeleteFileW(full);
                send_error(r->sock, 400, "Bad Request", 0, NULL);
                return;
            }
            got += n;
        }
        if (!WriteFile(h, buf, (DWORD)got, &written, NULL) || written != (DWORD)got) {
            CloseHandle(h);
            DeleteFileW(full);
            send_error(r->sock, 500, "Internal Server Error", 0, NULL);
            return;
        }
        remain -= got;
    }
    CloseHandle(h);
    send_head(r->sock, 201, "Created", "text/plain; charset=utf-8", 3, NULL);
    http_send_all(r->sock, "OK\n", 3);
}

void http_handle_client(SOCKET sock, const wchar_t *root)
{
    Reader r;
    HttpRequest req;
    int rc;

    r.sock = sock;
    r.pos = 0;
    r.len = 0;
    rc = parse_request(&r, &req);
    if (rc < 0) {
        send_error(sock, 400, "Bad Request", 0, NULL);
        return;
    }
    if (rc == 0) {
        return;
    }
    if (strcmp(req.method, "GET") == 0) {
        handle_get(sock, &req, root, 0);
    } else if (strcmp(req.method, "HEAD") == 0) {
        handle_get(sock, &req, root, 1);
    } else if (strcmp(req.method, "PUT") == 0) {
        handle_put(&r, &req, root);
    } else {
        send_error(sock, 405, "Method Not Allowed", 0, "Allow: GET, HEAD, PUT\r\n");
    }
}
