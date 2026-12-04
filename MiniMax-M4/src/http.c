#define _CRT_SECURE_NO_WARNINGS
#include "http.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static const struct {
    const char *ext, *type;
} types[] = {
    {"html", "text/html; charset=utf-8"},
    {"htm", "text/html; charset=utf-8"},
    {"css", "text/css; charset=utf-8"},
    {"js", "application/javascript; charset=utf-8"},
    {"json", "application/json; charset=utf-8"},
    {"txt", "text/plain; charset=utf-8"},
    {"xml", "text/xml; charset=utf-8"},
    {"svg", "image/svg+xml"},
    {"png", "image/png"},
    {"jpg", "image/jpeg"},
    {"jpeg", "image/jpeg"},
    {"gif", "image/gif"},
    {"ico", "image/x-icon"},
    {"pdf", "application/pdf"},
    {"mp3", "audio/mpeg"},
    {"mp4", "video/mp4"},
    {"zip", "application/zip"}
};

const char *http_type(const char *name)
{
    const char *dot = strrchr(name, '.');
    size_t i;

    if (dot) {
        for (i = 0; i < sizeof types / sizeof *types; i++)
            if (text_eq(dot + 1, types[i].ext)) return types[i].type;
    }
    return "application/octet-stream";
}

static int recv_head(SOCKET client, char *buf, size_t cap, size_t *have)
{
    buf[0] = 0;
    for (*have = 0;;) {
        char *end = strstr(buf, "\r\n\r\n");
        int n;
        if (end) return (int)(end + 4 - buf);
        if (*have + 1 >= cap) return -1;
        n = recv(client, buf + *have, (int)(cap - 1 - *have), 0);
        if (n <= 0) return -1;
        *have += (size_t)n;
        buf[*have] = 0;
    }
}

int http_read(SOCKET client, char *buf, size_t cap, Request *req, size_t *body, size_t *have)
{
    char *line;
    int head = recv_head(client, buf, cap, have);

    if (head < 0) return 0;
    *body = (size_t)head;
    line = strtok(buf, "\r\n");
    if (!line || sscanf(line, "%15s %2047s", req->method, req->path) != 2) return 0;
    req->length = -1;
    for (line = strtok(NULL, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (text_starts(line, "Content-Length:")) {
            req->length = strtoll(line + 15, NULL, 10);
        } else if (text_starts(line, "Expect: 100-continue")) {
            static const char cont[] = "HTTP/1.1 100 Continue\r\n\r\n";
            http_send(client, cont, sizeof cont - 1);
        }
    }
    line = strchr(req->path, '?');
    if (line) *line = 0;
    url_decode(req->path);
    return 1;
}

void http_send(SOCKET client, const void *data, size_t len)
{
    const char *p = data;

    while (len) {
        int n = send(client, p, (int)(len > 65536 ? 65536 : len), 0);
        if (n <= 0) return;
        p += n;
        len -= (size_t)n;
    }
}

void http_reply(SOCKET client, int code, const char *status, const char *type, const char *body)
{
    char head[512];
    int n = snprintf(head, sizeof head, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nConnection: close\r\n", code, status, type);

    if (body) n += snprintf(head + n, sizeof head - n, "Content-Length: %zu\r\n", strlen(body));
    http_send(client, head, (size_t)n);
    http_send(client, "\r\n", 2);
    if (body) http_send(client, body, strlen(body));
}

int http_file(SOCKET client, const wchar_t *path, const char *type)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    LARGE_INTEGER size;
    char head[512], buf[65536];
    DWORD n;
    int len;

    if (file == INVALID_HANDLE_VALUE) return 0;
    GetFileSizeEx(file, &size);
    len = snprintf(head, sizeof head, "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %lld\r\nConnection: close\r\n\r\n", type, size.QuadPart);
    http_send(client, head, (size_t)len);
    while (ReadFile(file, buf, sizeof buf, &n, NULL) && n) http_send(client, buf, n);
    CloseHandle(file);
    return 1;
}
