#include "util.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void sb_reserve(StrBuf *b, size_t extra)
{
    size_t need;
    size_t cap;
    char *p;

    if (b->failed) {
        return;
    }
    if (extra > ((size_t)-1) - b->len - 1) {
        b->failed = 1;
        return;
    }
    need = b->len + extra + 1;
    if (need <= b->cap) {
        return;
    }
    cap = b->cap ? b->cap : 4096;
    while (cap < need) {
        if (cap > ((size_t)-1) / 2) {
            b->failed = 1;
            return;
        }
        cap *= 2;
    }
    p = (char *)realloc(b->data, cap);
    if (!p) {
        b->failed = 1;
        return;
    }
    b->data = p;
    b->cap = cap;
}

void sb_init(StrBuf *b)
{
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->failed = 0;
}

void sb_free(StrBuf *b)
{
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

void sb_appendn(StrBuf *b, const char *s, size_t n)
{
    sb_reserve(b, n);
    if (b->failed) {
        return;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = 0;
}

void sb_append(StrBuf *b, const char *s)
{
    sb_appendn(b, s, strlen(s));
}

static void sb_vprintf(StrBuf *b, const char *fmt, va_list ap)
{
    int n;

    n = vsnprintf(NULL, 0, fmt, ap);
    if (n < 0) {
        b->failed = 1;
        return;
    }
    sb_reserve(b, (size_t)n);
    if (b->failed) {
        return;
    }
    vsnprintf(b->data + b->len, b->cap - b->len, fmt, ap);
    b->len += (size_t)n;
}

void sb_printf(StrBuf *b, const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    sb_vprintf(b, fmt, ap);
    va_end(ap);
}

void sb_append_html(StrBuf *b, const char *s)
{
    const char *p;
    const char *start;

    start = s;
    for (p = s; *p; p++) {
        const char *rep = NULL;
        switch (*p) {
        case '&': rep = "&amp;"; break;
        case '<': rep = "&lt;"; break;
        case '>': rep = "&gt;"; break;
        case '"': rep = "&quot;"; break;
        case '\'': rep = "&#39;"; break;
        default: break;
        }
        if (rep) {
            if (p > start) {
                sb_appendn(b, start, (size_t)(p - start));
            }
            sb_append(b, rep);
            start = p + 1;
        }
    }
    if (p > start) {
        sb_appendn(b, start, (size_t)(p - start));
    }
}

void sb_append_url(StrBuf *b, const char *s)
{
    const unsigned char *p;

    for (p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            sb_appendn(b, (const char *)p, 1);
        } else {
            sb_printf(b, "%%%02X", (unsigned)c);
        }
    }
}

int utf8_to_wide(const char *s, wchar_t *out, int cap)
{
    int n;

    if (cap <= 0) {
        return -1;
    }
    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, cap);
    return n > 0 ? 0 : -1;
}

int wide_to_utf8(const wchar_t *s, char *out, int cap)
{
    int n;

    if (cap <= 0) {
        return -1;
    }
    n = WideCharToMultiByte(CP_UTF8, 0, s, -1, out, cap, NULL, NULL);
    return n > 0 ? 0 : -1;
}

int wide_copy(wchar_t *out, int cap, const wchar_t *src)
{
    size_t len;

    if (cap <= 0) {
        return -1;
    }
    len = wcslen(src);
    if (len + 1 > (size_t)cap) {
        return -1;
    }
    memcpy(out, src, (len + 1) * sizeof(wchar_t));
    return 0;
}

int wide_join(wchar_t *out, int cap, const wchar_t *base, const wchar_t *name)
{
    size_t blen;
    size_t nlen;
    int sep;

    if (cap <= 0) {
        return -1;
    }
    blen = wcslen(base);
    nlen = wcslen(name);
    sep = (blen > 0 && base[blen - 1] != L'\\' && base[blen - 1] != L'/') ? 1 : 0;
    if (blen + (size_t)sep + nlen + 1 > (size_t)cap) {
        return -1;
    }
    memcpy(out, base, blen * sizeof(wchar_t));
    if (sep) {
        out[blen++] = L'\\';
    }
    memcpy(out + blen, name, (nlen + 1) * sizeof(wchar_t));
    return 0;
}

int parse_ll(const char *s, long long *out)
{
    long long v = 0;
    const char *p = s;

    if (!*p) {
        return -1;
    }
    for (; *p; p++) {
        int d;
        if (*p < '0' || *p > '9') {
            return -1;
        }
        d = (int)(*p - '0');
        if (v > (LLONG_MAX - d) / 10) {
            return -1;
        }
        v = v * 10 + d;
    }
    *out = v;
    return 0;
}

void format_size(unsigned long long size, char *out, int cap)
{
    static const char *units[] = { "B", "KB", "MB", "GB", "TB" };
    double v = (double)size;
    int i = 0;

    while (v >= 1024.0 && i < 4) {
        v /= 1024.0;
        i++;
    }
    if (i == 0) {
        snprintf(out, (size_t)cap, "%llu B", size);
    } else {
        snprintf(out, (size_t)cap, "%.1f %s", v, units[i]);
    }
}

void format_time(const FILETIME *ft, char *out, int cap)
{
    FILETIME local;
    SYSTEMTIME st;

    if (!FileTimeToLocalFileTime(ft, &local) || !FileTimeToSystemTime(&local, &st)) {
        snprintf(out, (size_t)cap, "-");
        return;
    }
    snprintf(out, (size_t)cap, "%04u-%02u-%02u %02u:%02u",
             (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
             (unsigned)st.wHour, (unsigned)st.wMinute);
}
