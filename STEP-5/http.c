#include "config.h"
#include "http.h"
#include "file.h"
#include "net.h"
#include "page.h"

#include <windows.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_HEADER 16384
#define MAX_TARGET 2048

static int read_headers(SOCKET client, char *buffer, size_t capacity, size_t *used) {
    size_t length = 0;

    buffer[0] = '\0';
    for (;;) {
        int count;

        if (strstr(buffer, "\r\n\r\n") != NULL) {
            *used = length;
            return 1;
        }
        if (length + 1 >= capacity) {
            return -1;
        }

        count = recv(client, buffer + length, (int)(capacity - length - 1), 0);
        if (count == SOCKET_ERROR || count == 0) {
            return count == 0 ? 0 : -1;
        }
        length += (size_t)count;
        buffer[length] = '\0';
    }
}

static char *trim(char *text) {
    char *end;

    while (isspace((unsigned char)*text)) {
        ++text;
    }
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        --end;
    }
    *end = '\0';
    return text;
}

static int parse_content_length(const char *text, unsigned long long *length) {
    char *end = NULL;
    unsigned long long value;

    if (*text == '\0' || *text == '-') {
        return 0;
    }

    errno = 0;
    value = strtoull(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') {
        return 0;
    }

    *length = value;
    return 1;
}

static int send_error(SOCKET client, int code, const char *reason, const char *message) {
    char body[512];
    char headers[512];
    int body_length = snprintf(body, sizeof(body),
        "<!doctype html><html><head><title>%d %s</title></head>"
        "<body><h1>%d %s</h1><p>%s</p></body></html>",
        code, reason, code, reason, message);
    int header_length;

    if (body_length < 0) {
        return 0;
    }
    header_length = snprintf(headers, sizeof(headers),
        "HTTP/1.1 %d %s\r\nContent-Type: text/html; charset=utf-8\r\n"
        "Content-Length: %d\r\nConnection: close\r\n\r\n",
        code, reason, body_length);

    return header_length > 0 &&
        socket_send_all(client, headers, (size_t)header_length) &&
        socket_send_all(client, body, (size_t)body_length);
}

static int send_empty(SOCKET client, int code, const char *reason) {
    char response[256];
    int length = snprintf(response, sizeof(response),
        "HTTP/1.1 %d %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
        code, reason);

    return length > 0 && socket_send_all(client, response, (size_t)length);
}

static int send_redirect(SOCKET client, const char *target) {
    char location[MAX_TARGET + 2];
    char response[MAX_TARGET + 256];
    int length = snprintf(location, sizeof(location), "%s/", target);

    if (length <= 0 || length >= (int)sizeof(location)) {
        return 0;
    }
    length = snprintf(response, sizeof(response),
        "HTTP/1.1 301 Moved Permanently\r\nLocation: %s\r\n"
        "Content-Length: 0\r\nConnection: close\r\n\r\n", location);

    return length > 0 && socket_send_all(client, response, (size_t)length);
}

static void handle_client(SOCKET client, const wchar_t *root) {
    char buffer[MAX_HEADER];
    size_t used;
    int read_result = read_headers(client, buffer, sizeof(buffer), &used);
    char *header_end;
    char *line_end;
    char method[16];
    char target[MAX_TARGET];
    char version[16];
    char route[MAX_TARGET];
    char *cursor;
    size_t route_length;
    size_t body_offset;
    unsigned long long content_length = 0;
    int has_length = 0;
    int invalid_length = 0;
    int has_transfer_encoding = 0;
    int expect_continue = 0;

    if (read_result == 0) {
        return;
    }
    if (read_result < 0) {
        send_error(client, 431, "Request Header Fields Too Large", "Request header is too large.");
        return;
    }

    header_end = strstr(buffer, "\r\n\r\n");
    line_end = strstr(buffer, "\r\n");
    if (header_end == NULL || line_end == NULL) {
        return;
    }

    *line_end = '\0';
    if (sscanf(buffer, "%15s %2047s %15s", method, target, version) != 3) {
        send_error(client, 400, "Bad Request", "Malformed request line.");
        return;
    }
    if (strcmp(version, "HTTP/1.1") != 0 && strcmp(version, "HTTP/1.0") != 0) {
        send_error(client, 505, "HTTP Version Not Supported", "Only HTTP/1.0 and HTTP/1.1 are supported.");
        return;
    }
    if (target[0] != '/') {
        send_error(client, 400, "Bad Request", "Request target must be an absolute path.");
        return;
    }

    cursor = line_end + 2;
    while (cursor < header_end) {
        char *end = strstr(cursor, "\r\n");
        char *colon;
        char *name;
        char *value;

        if (end == NULL || end > header_end) {
            break;
        }
        *end = '\0';
        colon = strchr(cursor, ':');
        if (colon != NULL) {
            *colon = '\0';
            name = trim(cursor);
            value = trim(colon + 1);

            if (_stricmp(name, "Content-Length") == 0) {
                has_length = 1;
                if (!parse_content_length(value, &content_length)) {
                    invalid_length = 1;
                }
            } else if (_stricmp(name, "Transfer-Encoding") == 0) {
                has_transfer_encoding = 1;
            } else if (_stricmp(name, "Expect") == 0 && _stricmp(value, "100-continue") == 0) {
                expect_continue = 1;
            }
        }
        cursor = end + 2;
    }

    body_offset = (size_t)(header_end - buffer) + 4;
    route_length = strcspn(target, "?#");
    if (route_length >= sizeof(route)) {
        send_error(client, 414, "URI Too Long", "Request target is too long.");
        return;
    }
    memcpy(route, target, route_length);
    route[route_length] = '\0';

    if (strcmp(method, "GET") == 0) {
        wchar_t path[CONFIG_PATH_MAX];
        wchar_t index_path[CONFIG_PATH_MAX];
        FileInfo info;

        if (strcmp(route, "/upload") == 0 || strcmp(route, "/upload/") == 0) {
            page_upload(client);
            return;
        }
        if (!resolve_path(root, target, path, CONFIG_PATH_MAX)) {
            send_error(client, 400, "Bad Request", "Invalid path.");
            return;
        }
        if (!get_file_info(path, &info)) {
            send_error(client, 404, "Not Found", "File or directory was not found.");
            return;
        }

        if (info.is_directory) {
            if (route[route_length - 1] != '/') {
                send_redirect(client, route);
                return;
            }
            if (path_join(index_path, CONFIG_PATH_MAX, path, L"index.html") &&
                get_file_info(index_path, &info) && !info.is_directory) {
                send_file(client, index_path, info.size);
                return;
            }
            if (path_join(index_path, CONFIG_PATH_MAX, path, L"index.htm") &&
                get_file_info(index_path, &info) && !info.is_directory) {
                send_file(client, index_path, info.size);
                return;
            }
            page_directory(client, path, route);
            return;
        }

        send_file(client, path, info.size);
        return;
    }

    if (strcmp(method, "PUT") == 0) {
        wchar_t path[CONFIG_PATH_MAX];
        DWORD attributes;

        if (has_transfer_encoding) {
            send_error(client, 501, "Not Implemented", "Chunked uploads are not supported.");
            return;
        }
        if (!has_length) {
            send_error(client, 411, "Length Required", "Content-Length is required.");
            return;
        }
        if (invalid_length) {
            send_error(client, 400, "Bad Request", "Invalid Content-Length.");
            return;
        }
        if (route[route_length - 1] == '/') {
            send_error(client, 400, "Bad Request", "Upload target must be a file.");
            return;
        }
        if (!resolve_path(root, target, path, CONFIG_PATH_MAX)) {
            send_error(client, 400, "Bad Request", "Invalid path.");
            return;
        }

        attributes = GetFileAttributesW(path);
        if (attributes != INVALID_FILE_ATTRIBUTES &&
            (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            send_error(client, 409, "Conflict", "Upload target is a directory.");
            return;
        }

        if (expect_continue) {
            static const char continue_response[] = "HTTP/1.1 100 Continue\r\n\r\n";
            socket_send_all(client, continue_response, sizeof(continue_response) - 1);
        }

        if (!receive_file(client, path, buffer + body_offset, used - body_offset, content_length)) {
            send_error(client, 500, "Internal Server Error", "Could not write uploaded file.");
            return;
        }

        send_empty(client, 201, "Created");
        return;
    }

    send_error(client, 405, "Method Not Allowed", "Only GET and PUT are supported.");
}

int http_server(int port, const wchar_t *root) {
    WSADATA data;
    SOCKET server;
    struct sockaddr_in address;
    DWORD timeout = 30000;
    int reuse = 1;

    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        return 0;
    }

    server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET) {
        WSACleanup();
        return 0;
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((u_short)port);

    if (setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse)) != 0 ||
        setsockopt(server, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout)) != 0 ||
        setsockopt(server, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof(timeout)) != 0 ||
        bind(server, (struct sockaddr *)&address, sizeof(address)) == SOCKET_ERROR ||
        listen(server, SOMAXCONN) == SOCKET_ERROR) {
        fprintf(stderr, "Cannot listen on port %d.\n", port);
        closesocket(server);
        WSACleanup();
        return 0;
    }

    printf("Listening on port %d\n", port);
    fflush(stdout);

    for (;;) {
        SOCKET client = accept(server, NULL, NULL);

        if (client == INVALID_SOCKET) {
            fprintf(stderr, "Accept failed: %d\n", WSAGetLastError());
            closesocket(server);
            WSACleanup();
            return 0;
        }

        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof(timeout));
        handle_client(client, root);
        closesocket(client);
    }
}
