#include "config.h"
#include "file.h"
#include "net.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

int path_join(wchar_t *output, size_t capacity, const wchar_t *directory, const wchar_t *name) {
    size_t directory_length = wcslen(directory);
    size_t name_length = wcslen(name);
    int add_slash = directory_length != 0 && name_length != 0 &&
        directory[directory_length - 1] != L'\\' && directory[directory_length - 1] != L'/';

    if (directory_length + name_length + (size_t)add_slash + 1 > capacity) {
        return 0;
    }

    wcscpy(output, directory);
    if (add_slash) {
        wcscat(output, L"\\");
    }
    wcscat(output, name);
    return 1;
}

static int hex_value(char value) {
    if (value >= '0' && value <= '9') {
        return value - '0';
    }
    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }
    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }
    return -1;
}

static int decode_path(const char *target, char *output, size_t capacity) {
    const char *cursor = target;
    const char *end = target;
    size_t used = 0;

    while (*end != '\0' && *end != '?' && *end != '#') {
        ++end;
    }

    if (end == target || target[0] != '/') {
        return 0;
    }

    while (cursor < end) {
        unsigned char value = (unsigned char)*cursor++;

        if (value == '%') {
            int high;
            int low;

            if (end - cursor < 2) {
                return 0;
            }
            high = hex_value(cursor[0]);
            low = hex_value(cursor[1]);
            if (high < 0 || low < 0) {
                return 0;
            }
            value = (unsigned char)((high << 4) | low);
            cursor += 2;
        }

        if (value == 0 || value == '\\' || value == ':' || value == '<' ||
            value == '>' || value == '"' || value == '|' || value == '?' ||
            value == '*' || value < 0x20 || value == 0x7f) {
            return 0;
        }

        if (used + 1 >= capacity) {
            return 0;
        }
        output[used++] = (char)value;
    }

    output[used] = '\0';
    return 1;
}

int resolve_path(const wchar_t *root, const char *target, wchar_t *path, size_t capacity) {
    char decoded[2048];
    char relative[2048];
    char *segment;
    wchar_t wide_relative[CONFIG_PATH_MAX];
    int wide_length;

    if (!decode_path(target, decoded, sizeof(decoded))) {
        return 0;
    }

    relative[0] = '\0';
    segment = decoded + 1;
    while (*segment != '\0') {
        char *slash = strchr(segment, '/');
        size_t length = slash != NULL ? (size_t)(slash - segment) : strlen(segment);
        size_t significant = length;
        size_t used;

        while (significant > 0 &&
               (segment[significant - 1] == ' ' || segment[significant - 1] == '.')) {
            --significant;
        }

        if (significant == 0 ||
            (significant == 1 && segment[0] == '.') ||
            (significant == 2 && segment[0] == '.' && segment[1] == '.')) {
            return 0;
        }

        if (!(significant == 1 && segment[0] == '.')) {
            used = strlen(relative);
            if (used + length + 2 > sizeof(relative)) {
                return 0;
            }
            if (used != 0) {
                relative[used++] = '\\';
            }
            memcpy(relative + used, segment, length);
            used += length;
            relative[used] = '\0';
        }

        if (slash == NULL) {
            break;
        }
        segment = slash + 1;
    }

    if (relative[0] == '\0') {
        return path_join(path, capacity, root, L"");
    }

    wide_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, relative, -1,
        wide_relative, CONFIG_PATH_MAX);
    if (wide_length == 0 || (size_t)wide_length > capacity) {
        return 0;
    }

    return path_join(path, capacity, root, wide_relative);
}

int get_file_info(const wchar_t *path, FileInfo *info) {
    DWORD attributes = GetFileAttributesW(path);
    HANDLE file;
    LARGE_INTEGER size;

    if (attributes == INVALID_FILE_ATTRIBUTES) {
        return 0;
    }

    info->is_directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    info->size = 0;
    if (info->is_directory) {
        return 1;
    }

    file = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        return 0;
    }

    if (!GetFileSizeEx(file, &size)) {
        CloseHandle(file);
        return 0;
    }

    CloseHandle(file);
    info->size = (unsigned long long)size.QuadPart;
    return 1;
}

static const char *mime_type(const wchar_t *path) {
    const wchar_t *extension = wcsrchr(path, L'.');

    if (extension == NULL) {
        return "application/octet-stream";
    }
    if (_wcsicmp(extension, L".html") == 0 || _wcsicmp(extension, L".htm") == 0)
        return "text/html; charset=utf-8";
    if (_wcsicmp(extension, L".txt") == 0 || _wcsicmp(extension, L".log") == 0)
        return "text/plain; charset=utf-8";
    if (_wcsicmp(extension, L".css") == 0)
        return "text/css; charset=utf-8";
    if (_wcsicmp(extension, L".js") == 0)
        return "application/javascript; charset=utf-8";
    if (_wcsicmp(extension, L".json") == 0)
        return "application/json; charset=utf-8";
    if (_wcsicmp(extension, L".xml") == 0)
        return "application/xml; charset=utf-8";
    if (_wcsicmp(extension, L".png") == 0)
        return "image/png";
    if (_wcsicmp(extension, L".jpg") == 0 || _wcsicmp(extension, L".jpeg") == 0)
        return "image/jpeg";
    if (_wcsicmp(extension, L".gif") == 0)
        return "image/gif";
    if (_wcsicmp(extension, L".svg") == 0)
        return "image/svg+xml";
    if (_wcsicmp(extension, L".ico") == 0)
        return "image/x-icon";
    if (_wcsicmp(extension, L".pdf") == 0)
        return "application/pdf";
    if (_wcsicmp(extension, L".zip") == 0)
        return "application/zip";
    if (_wcsicmp(extension, L".mp4") == 0)
        return "video/mp4";
    return "application/octet-stream";
}

int send_file(SOCKET client, const wchar_t *path, unsigned long long size) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    char headers[1024];
    char date[64];
    char buffer[65536];

    if (file == INVALID_HANDLE_VALUE) {
        return 0;
    }

    http_date(date, sizeof(date));
    snprintf(headers, sizeof(headers),
        "HTTP/1.1 200 OK\r\nDate: %s\r\nServer: TinyHTTP\r\n"
        "Content-Type: %s\r\nContent-Length: %llu\r\nConnection: close\r\n\r\n",
        date, mime_type(path), size);

    if (!socket_send_all(client, headers, strlen(headers))) {
        CloseHandle(file);
        return 0;
    }

    for (;;) {
        DWORD count;

        if (!ReadFile(file, buffer, sizeof(buffer), &count, NULL) || count == 0) {
            break;
        }
        if (!socket_send_all(client, buffer, count)) {
            CloseHandle(file);
            return 0;
        }
    }

    CloseHandle(file);
    return 1;
}

static int write_all(HANDLE file, const char *data, size_t length) {
    while (length > 0) {
        DWORD written;

        if (!WriteFile(file, data, (DWORD)length, &written, NULL) || written == 0) {
            return 0;
        }
        data += written;
        length -= (size_t)written;
    }
    return 1;
}

int receive_file(SOCKET client, const wchar_t *path, const char *initial,
    size_t initial_length, unsigned long long content_length) {
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    unsigned long long remaining = content_length;
    char buffer[65536];

    if (file == INVALID_HANDLE_VALUE) {
        return 0;
    }

    if ((unsigned long long)initial_length > remaining) {
        initial_length = (size_t)remaining;
    }

    if (initial_length != 0 && !write_all(file, initial, initial_length)) {
        CloseHandle(file);
        DeleteFileW(path);
        return 0;
    }
    remaining -= initial_length;

    while (remaining > 0) {
        int requested = remaining < sizeof(buffer) ? (int)remaining : (int)sizeof(buffer);
        int count = recv(client, buffer, requested, 0);

        if (count == SOCKET_ERROR || count == 0) {
            CloseHandle(file);
            DeleteFileW(path);
            return 0;
        }

        if (!write_all(file, buffer, (size_t)count)) {
            CloseHandle(file);
            DeleteFileW(path);
            return 0;
        }
        remaining -= (unsigned long long)count;
    }

    CloseHandle(file);
    return 1;
}
