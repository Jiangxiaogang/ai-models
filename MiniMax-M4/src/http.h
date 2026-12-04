#ifndef HTTP_H
#define HTTP_H

#include <stddef.h>
#include <wchar.h>
#include <winsock2.h>

typedef struct {
    char method[16];
    char path[2048];
    long long length;
} Request;

const char *http_type(const char *name);
int http_read(SOCKET client, char *buf, size_t cap, Request *req, size_t *body, size_t *have);
void http_send(SOCKET client, const void *data, size_t len);
void http_reply(SOCKET client, int code, const char *status, const char *type, const char *body);
int http_file(SOCKET client, const wchar_t *path, const char *type);

#endif
