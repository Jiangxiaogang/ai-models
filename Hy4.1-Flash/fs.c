#include "fs.h"
#include "net.h"
#include <stdio.h>
#include <string.h>

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int url_decode(const char *src, size_t len, char *dst, size_t cap)
{
    size_t i, j = 0;
    for (i = 0; i < len; i++) {
        unsigned char c;
        if (src[i] == '%') {
            int a, b;
            if (i + 2 >= len || j + 1 >= cap) return 0;
            a = hex_val(src[i + 1]);
            b = hex_val(src[i + 2]);
            if (a < 0 || b < 0) return 0;
            c = (unsigned char)((a << 4) | b);
            i += 2;
        } else {
            if (j + 1 >= cap) return 0;
            c = (unsigned char)src[i];
        }
        if (!c) return 0;
        dst[j++] = (char)c;
    }
    dst[j] = 0;
    return 1;
}

int path_resolve(const wchar_t *root, const char *urlpath, wchar_t *out, size_t cap)
{
    char dec[4096];
    wchar_t rel[4096], full[4096];
    size_t i, rlen = wcslen(root);
    if (!url_decode(urlpath, strlen(urlpath), dec, sizeof(dec))) return 0;
    for (i = 0; dec[i]; i++) {
        if (dec[i] == '\\') return 0;
        if (dec[i] == '/') dec[i] = '\\';
    }
    i = 0;
    while (dec[i] == '\\') i++;
    if (MultiByteToWideChar(CP_UTF8, 0, dec + i, -1, rel, 4096) <= 0) return 0;
    if (rlen + wcslen(rel) + 1 >= sizeof(full) / sizeof(wchar_t)) return 0;
    if (cap < sizeof(full) / sizeof(wchar_t)) return 0;
    wcscpy(full, root);
    wcscat(full, rel);
    if (!GetFullPathNameW(full, 4096, out, NULL)) return 0;
    return _wcsnicmp(out, root, rlen) == 0;
}

int fs_is_dir(const wchar_t *path)
{
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

int fs_is_file(const wchar_t *path)
{
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

int fs_parent_exists(const wchar_t *path)
{
    wchar_t parent[4096];
    wchar_t *slash;
    if (wcslen(path) >= 4096) return 0;
    wcscpy(parent, path);
    slash = wcsrchr(parent, L'\\');
    if (!slash || slash == parent) return 0;
    slash[1] = 0;
    return fs_is_dir(parent);
}

static const char *mime(const wchar_t *path)
{
    static const struct { const wchar_t *ext; const char *type; } map[] = {
        { L".html", "text/html; charset=utf-8" },
        { L".htm",  "text/html; charset=utf-8" },
        { L".txt",  "text/plain; charset=utf-8" },
        { L".css",  "text/css" },
        { L".js",   "application/javascript" },
        { L".json", "application/json" },
        { L".xml",  "application/xml" },
        { L".png",  "image/png" },
        { L".jpg",  "image/jpeg" },
        { L".jpeg", "image/jpeg" },
        { L".gif",  "image/gif" },
        { L".ico",  "image/x-icon" },
        { L".svg",  "image/svg+xml" },
        { L".pdf",  "application/pdf" },
        { L".zip",  "application/zip" },
        { L".mp4",  "video/mp4" },
        { L".mp3",  "audio/mpeg" }
    };
    const wchar_t *dot = wcsrchr(path, L'.');
    size_t i;
    if (!dot) return "application/octet-stream";
    for (i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (!_wcsicmp(dot, map[i].ext)) return map[i].type;
    }
    return "application/octet-stream";
}

int fs_send_file(const wchar_t *path, SOCKET s, int head_only)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    LARGE_INTEGER sz;
    char hdr[512], buf[65536];
    DWORD n;
    int len;
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (!GetFileSizeEx(h, &sz)) {
        CloseHandle(h);
        return 0;
    }
    len = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %I64u\r\n"
        "Connection: close\r\n\r\n", mime(path), (unsigned __int64)sz.QuadPart);
    if (len <= 0 || net_send(s, hdr, len) != 0) {
        CloseHandle(h);
        return 0;
    }
    if (head_only) {
        CloseHandle(h);
        return 1;
    }
    while (ReadFile(h, buf, sizeof(buf), &n, NULL) && n) {
        if (net_send(s, buf, (int)n) != 0) break;
    }
    CloseHandle(h);
    return 1;
}

int fs_recv_file(const wchar_t *path, SOCKET s, unsigned __int64 len)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    char buf[65536];
    if (h == INVALID_HANDLE_VALUE) return 0;
    while (len > 0) {
        int want = (int)(len < sizeof(buf) ? len : sizeof(buf));
        DWORD w;
        if (net_recv_exact(s, buf, want) != 0 || !WriteFile(h, buf, (DWORD)want, &w, NULL) ||
            w != (DWORD)want) {
            CloseHandle(h);
            return 0;
        }
        len -= (unsigned __int64)want;
    }
    CloseHandle(h);
    return 1;
}
