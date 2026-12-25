#ifndef UTIL_H
#define UTIL_H

#include "platform.h"
#include <stddef.h>
#include <stdarg.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int failed;
} StrBuf;

void sb_init(StrBuf *b);
void sb_free(StrBuf *b);
void sb_append(StrBuf *b, const char *s);
void sb_appendn(StrBuf *b, const char *s, size_t n);
void sb_printf(StrBuf *b, const char *fmt, ...);
void sb_append_html(StrBuf *b, const char *s);
void sb_append_url(StrBuf *b, const char *s);

int utf8_to_wide(const char *s, wchar_t *out, int cap);
int wide_to_utf8(const wchar_t *s, char *out, int cap);
int wide_copy(wchar_t *out, int cap, const wchar_t *src);
int wide_join(wchar_t *out, int cap, const wchar_t *base, const wchar_t *name);
int parse_ll(const char *s, long long *out);
void format_size(unsigned long long size, char *out, int cap);
void format_time(const FILETIME *ft, char *out, int cap);

#endif
