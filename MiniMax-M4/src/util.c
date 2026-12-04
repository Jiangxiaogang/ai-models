#define _CRT_SECURE_NO_WARNINGS
#include "util.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

int utf8_to_wide(const char *src, wchar_t *dst, size_t cap)
{
    return MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, (int)cap) > 0;
}

void wide_to_utf8(const wchar_t *src, char *dst, size_t cap)
{
    WideCharToMultiByte(CP_UTF8, 0, src, -1, dst, (int)cap, NULL, NULL);
}

void app_path(const wchar_t *name, wchar_t *dst, size_t cap)
{
    wchar_t exe[PATH_LEN];
    wchar_t *slash;

    GetModuleFileNameW(NULL, exe, PATH_LEN);
    slash = wcsrchr(exe, L'\\');
    if (slash) slash[1] = 0;
    swprintf(dst, cap, L"%s%s", exe, name);
}

int text_eq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

int text_starts(const char *text, const char *prefix)
{
    for (; *prefix; text++, prefix++)
        if (tolower((unsigned char)*text) != tolower((unsigned char)*prefix)) return 0;
    return 1;
}

static int hex_value(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void url_decode(char *text)
{
    char *out = text;

    for (; *text; text++) {
        int high = hex_value(text[1]), low = hex_value(text[2]);
        if (*text == '%' && high >= 0 && low >= 0) {
            *out++ = (char)(high * 16 + low);
            text += 2;
        } else {
            *out++ = *text;
        }
    }
    *out = 0;
}

void url_encode(const char *src, char *dst, size_t cap)
{
    static const char hex[] = "0123456789ABCDEF";
    char *end = dst + cap - 1;

    for (; *src && dst < end - 2; src++) {
        unsigned char c = (unsigned char)*src;
        if (isalnum(c) || strchr("-_.~/", c)) {
            *dst++ = (char)c;
        } else {
            *dst++ = '%';
            *dst++ = hex[c >> 4];
            *dst++ = hex[c & 15];
        }
    }
    *dst = 0;
}

void html_escape(const char *src, char *dst, size_t cap)
{
    char *end = dst + cap - 1;

    for (; *src && dst < end - 5; src++) {
        const char *rep = *src == '&' ? "&amp;" : *src == '<' ? "&lt;" : *src == '>' ? "&gt;" : *src == '"' ? "&quot;" : NULL;
        if (rep) {
            size_t n = strlen(rep);
            memcpy(dst, rep, n);
            dst += n;
        } else {
            *dst++ = *src;
        }
    }
    *dst = 0;
}

int path_resolve(const wchar_t *root, const char *url, wchar_t *dst, size_t cap)
{
    size_t n = wcslen(root);

    if (n >= cap) return 0;
    wcscpy(dst, root);
    while (*url) {
        size_t len;
        int wide;
        url += strspn(url, "/\\");
        if (!*url) break;
        len = strcspn(url, "/\\");
        if (len == 1 && *url == '.') {
            url += 1;
            continue;
        }
        if (len == 2 && !strncmp(url, "..", 2)) return 0;
        if (memchr(url, ':', len) || n + len + 2 > cap) return 0;
        if (n && dst[n - 1] != L'\\') dst[n++] = L'\\';
        wide = MultiByteToWideChar(CP_UTF8, 0, url, (int)len, dst + n, (int)(cap - n));
        if (wide <= 0) return 0;
        n += (size_t)wide;
        dst[n] = 0;
        url += len;
    }
    return 1;
}

int make_dirs(const wchar_t *path)
{
    wchar_t work[PATH_LEN];
    size_t skip = wcslen(path) > 3 ? 3 : wcslen(path);
    wchar_t *p;

    wcsncpy(work, path, PATH_LEN - 1);
    work[PATH_LEN - 1] = 0;
    for (p = work + skip; *p; p++) {
        if (*p != L'\\') continue;
        *p = 0;
        CreateDirectoryW(work, NULL);
        *p = L'\\';
    }
    return CreateDirectoryW(work, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}
