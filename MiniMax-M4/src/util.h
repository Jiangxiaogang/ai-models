#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <wchar.h>

#define PATH_LEN 512

int utf8_to_wide(const char *src, wchar_t *dst, size_t cap);
void wide_to_utf8(const wchar_t *src, char *dst, size_t cap);
void app_path(const wchar_t *name, wchar_t *dst, size_t cap);
int text_eq(const char *a, const char *b);
int text_starts(const char *text, const char *prefix);
void url_decode(char *text);
void url_encode(const char *src, char *dst, size_t cap);
void html_escape(const char *src, char *dst, size_t cap);
int path_resolve(const wchar_t *root, const char *url, wchar_t *dst, size_t cap);
int make_dirs(const wchar_t *path);

#endif
