#include "config.h"
#include "page.h"
#include "file.h"
#include "net.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

static int send_text(SOCKET client, const char *text) {
    return socket_send_all(client, text, strlen(text));
}

static int html_escape(const char *source, char *output, size_t capacity) {
    size_t used = 0;

    while (*source != '\0') {
        const char *replacement = NULL;
        size_t length;

        switch (*source) {
            case '&': replacement = "&amp;"; break;
            case '<': replacement = "&lt;"; break;
            case '>': replacement = "&gt;"; break;
            case '"': replacement = "&quot;"; break;
            case '\'': replacement = "&#39;"; break;
            default: break;
        }

        length = replacement != NULL ? strlen(replacement) : 1;
        if (used + length >= capacity) {
            return 0;
        }

        if (replacement != NULL) {
            memcpy(output + used, replacement, length);
        } else {
            output[used] = *source;
        }
        used += length;
        ++source;
    }

    output[used] = '\0';
    return 1;
}

static int url_encode(const char *source, char *output, size_t capacity) {
    static const char hex[] = "0123456789ABCDEF";
    size_t used = 0;

    while (*source != '\0') {
        unsigned char value = (unsigned char)*source++;
        int plain = (value >= 'a' && value <= 'z') ||
            (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9') ||
            value == '-' || value == '_' || value == '.' || value == '~';
        size_t length = plain ? 1 : 3;

        if (used + length >= capacity) {
            return 0;
        }

        if (plain) {
            output[used++] = (char)value;
        } else {
            output[used++] = '%';
            output[used++] = hex[value >> 4];
            output[used++] = hex[value & 0x0f];
        }
    }

    output[used] = '\0';
    return 1;
}

static int send_upload_markup(SOCKET client) {
    return send_text(client,
        "<h2>Upload</h2>"
        "<form id=\"upload\">"
        "<input id=\"file\" type=\"file\" required>"
        "<button type=\"submit\">Upload</button>"
        "</form>"
        "<progress id=\"progress\" max=\"1\" value=\"0\"></progress>"
        "<p id=\"status\">Choose a file to upload.</p>"
        "<script>"
        "(function () {"
        "var form = document.getElementById('upload');"
        "var input = document.getElementById('file');"
        "var progress = document.getElementById('progress');"
        "var status = document.getElementById('status');"
        "form.addEventListener('submit', function (event) {"
        "event.preventDefault();"
        "if (!input.files.length) return;"
        "var file = input.files[0];"
        "var base = document.body.getAttribute('data-upload-root') === 'yes' ? '/' : location.pathname;"
        "var request = new XMLHttpRequest();"
        "var started = performance.now();"
        "request.open('PUT', base + encodeURIComponent(file.name));"
        "request.upload.addEventListener('progress', function (event) {"
        "if (!event.lengthComputable) return;"
        "var elapsed = performance.now() - started;"
        "var speed = elapsed > 0 ? event.loaded * 1000 / elapsed / 1024 : 0;"
        "var percent = event.total ? Math.round(event.loaded * 100 / event.total) : 0;"
        "progress.max = event.total;"
        "progress.value = event.loaded;"
        "status.textContent = percent + '% - ' + (event.loaded / 1024).toFixed(1) +"
        "' KB / ' + speed.toFixed(1) + ' KB/s';"
        "});"
        "request.addEventListener('load', function () {"
        "if (request.status >= 200 && request.status < 300) {"
        "progress.value = progress.max;"
        "status.textContent = 'Upload complete: ' + file.name;"
        "} else {"
        "status.textContent = 'Upload failed: HTTP ' + request.status;"
        "}"
        "});"
        "request.addEventListener('error', function () {"
        "status.textContent = 'Upload failed: network error';"
        "});"
        "status.textContent = 'Uploading ' + file.name + ' ...';"
        "request.send(file);"
        "});"
        "}());"
        "</script>");
}

int page_upload(SOCKET client) {
    static const char header[] =
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
        "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>HTTP File Transfer</title><style>"
        "body{font:16px sans-serif;max-width:760px;margin:40px auto;padding:0 16px}"
        "input,button{font:inherit;margin:8px 0}progress{width:100%;height:24px}"
        "</style></head><body data-upload-root=\"yes\"><h1>HTTP File Transfer</h1>";
    static const char footer[] =
        "<p><a href=\"/\">Back to file list</a></p></body></html>";

    return send_text(client, header) && send_upload_markup(client) && send_text(client, footer);
}

int page_directory(SOCKET client, const wchar_t *path, const char *url_path) {
    wchar_t pattern[CONFIG_PATH_MAX];
    WIN32_FIND_DATAW data;
    HANDLE find;
    char escaped_path[4096];
    char head[8192];
    int ok;

    if (!path_join(pattern, CONFIG_PATH_MAX, path, L"*")) {
        return send_text(client,
            "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    }

    find = FindFirstFileW(pattern, &data);
    if (find == INVALID_HANDLE_VALUE) {
        return send_text(client,
            "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    }

    if (!html_escape(url_path, escaped_path, sizeof(escaped_path))) {
        strcpy(escaped_path, "/");
    }

    snprintf(head, sizeof(head),
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
        "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Files - %s</title><style>"
        "body{font:16px sans-serif;max-width:900px;margin:32px auto;padding:0 16px}"
        "table{width:100%%;border-collapse:collapse}th,td{text-align:left;padding:8px;"
        "border-bottom:1px solid #ddd}th:last-child,td:last-child{text-align:right}"
        "input,button{font:inherit;margin:8px 0}progress{width:100%%;height:24px}"
        "</style></head><body><h1>File list</h1><p>Path: %s</p>",
        escaped_path, escaped_path);

    ok = send_text(client, head);
    if (ok) {
        ok = send_upload_markup(client);
    }
    if (ok && strcmp(url_path, "/") != 0) {
        ok = send_text(client, "<p><a href=\"../\">Parent directory</a></p>");
    }
    if (ok) {
        ok = send_text(client,
            "<table><thead><tr><th>Name</th><th>Size</th></tr></thead><tbody>");
    }

    do {
        char utf8[1024];
        char escaped[4096];
        char encoded[4096];
        char size_text[32];
        char row[8192];
        int needed;
        int directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0) {
            continue;
        }

        needed = WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1,
            NULL, 0, NULL, NULL);
        if (needed <= 0 || needed > (int)sizeof(utf8)) {
            continue;
        }
        if (WideCharToMultiByte(CP_UTF8, 0, data.cFileName, -1,
            utf8, needed, NULL, NULL) == 0) {
            continue;
        }
        if (!html_escape(utf8, escaped, sizeof(escaped)) ||
            !url_encode(utf8, encoded, sizeof(encoded) - 1)) {
            continue;
        }
        if (directory) {
            strcat(encoded, "/");
        }

        if (directory) {
            strcpy(size_text, "-");
        } else {
            ULARGE_INTEGER size;

            size.LowPart = data.nFileSizeLow;
            size.HighPart = data.nFileSizeHigh;
            snprintf(size_text, sizeof(size_text), "%llu", size.QuadPart);
        }

        snprintf(row, sizeof(row),
            "<tr><td><a href=\"./%s\">%s</a></td><td>%s</td></tr>\n",
            encoded, escaped, size_text);
        ok = send_text(client, row);
    } while (ok && FindNextFileW(find, &data));

    if (ok) {
        ok = send_text(client, "</tbody></table></body></html>");
    }

    FindClose(find);
    return ok;
}
