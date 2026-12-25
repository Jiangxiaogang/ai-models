#include "fs.h"
#include "util.h"
#include <string.h>

static int make_dir(const wchar_t *path)
{
    DWORD attr;

    if (CreateDirectoryW(path, NULL)) {
        return 0;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        attr = GetFileAttributesW(path);
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            return 0;
        }
    }
    return -1;
}

int fs_ensure_dir(const wchar_t *path)
{
    wchar_t buf[MAX_PATH];
    int len;
    int i;
    int start;

    if (wide_copy(buf, MAX_PATH, path) != 0) {
        return -1;
    }
    len = (int)wcslen(buf);
    if (len == 0) {
        return -1;
    }
    start = (len >= 2 && buf[1] == L':') ? 3 : 0;
    for (i = start; i < len; i++) {
        if (buf[i] == L'\\' || buf[i] == L'/') {
            wchar_t saved = buf[i];
            buf[i] = 0;
            if (make_dir(buf) != 0) {
                buf[i] = saved;
                return -1;
            }
            buf[i] = saved;
        }
    }
    return make_dir(buf);
}

int fs_ensure_parent(const wchar_t *root, const wchar_t *full)
{
    wchar_t buf[MAX_PATH];
    size_t root_len;
    size_t len;
    size_t i;

    if (wide_copy(buf, MAX_PATH, full) != 0) {
        return -1;
    }
    root_len = wcslen(root);
    len = wcslen(buf);
    if (len <= root_len) {
        return 0;
    }
    for (i = root_len; i < len; i++) {
        if (buf[i] == L'\\') {
            wchar_t saved = buf[i];
            buf[i] = 0;
            if (make_dir(buf) != 0) {
                buf[i] = saved;
                return -1;
            }
            buf[i] = saved;
        }
    }
    return 0;
}

static wchar_t upper_w(wchar_t c)
{
    if (c >= L'a' && c <= L'z') {
        return c - (L'a' - L'A');
    }
    return c;
}

static int reserved_name(const wchar_t *seg, size_t len)
{
    size_t base = 0;
    wchar_t c0;
    wchar_t c1;
    wchar_t c2;

    while (base < len && seg[base] != L'.') {
        base++;
    }
    while (base > 0 && seg[base - 1] == L' ') {
        base--;
    }
    if (base == 3) {
        c0 = upper_w(seg[0]);
        c1 = upper_w(seg[1]);
        c2 = upper_w(seg[2]);
        if ((c0 == L'C' && c1 == L'O' && c2 == L'N') ||
            (c0 == L'P' && c1 == L'R' && c2 == L'N') ||
            (c0 == L'A' && c1 == L'U' && c2 == L'X') ||
            (c0 == L'N' && c1 == L'U' && c2 == L'L')) {
            return 1;
        }
    }
    if (base == 4) {
        c0 = upper_w(seg[0]);
        c1 = upper_w(seg[1]);
        c2 = upper_w(seg[2]);
        if (((c0 == L'C' && c1 == L'O' && c2 == L'M') ||
             (c0 == L'L' && c1 == L'P' && c2 == L'T')) &&
            seg[3] >= L'1' && seg[3] <= L'9') {
            return 1;
        }
    }
    return 0;
}

static int valid_segment(const wchar_t *seg, size_t len)
{
    size_t i;
    wchar_t last;

    if (len == 0 || len >= MAX_PATH) {
        return 0;
    }
    if ((len == 1 && seg[0] == L'.') ||
        (len == 2 && seg[0] == L'.' && seg[1] == L'.')) {
        return 0;
    }
    last = seg[len - 1];
    if (last == L' ' || last == L'.') {
        return 0;
    }
    if (reserved_name(seg, len)) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        wchar_t c = seg[i];
        if (c < 32 || c == L'\\' || c == L':' || c == L'*' || c == L'?' ||
            c == L'"' || c == L'<' || c == L'>' || c == L'|' || c == L'/') {
            return 0;
        }
    }
    return 1;
}

int fs_resolve(const wchar_t *root, const char *url_path, wchar_t *full, int cap, int *trailing_slash)
{
    wchar_t wide[2048];
    wchar_t cur[MAX_PATH];
    wchar_t segbuf[MAX_PATH];
    wchar_t next[MAX_PATH];
    const wchar_t *p;
    const wchar_t *seg;
    size_t seglen;

    if (utf8_to_wide(url_path, wide, 2048) != 0) {
        return -1;
    }
    if (wide[0] != L'/') {
        return -1;
    }
    if (wide_copy(cur, MAX_PATH, root) != 0) {
        return -1;
    }
    *trailing_slash = 0;
    p = wide + 1;
    if (*p == 0) {
        *trailing_slash = 1;
        return wide_copy(full, cap, cur);
    }
    while (*p) {
        seg = p;
        while (*p && *p != L'/') {
            p++;
        }
        seglen = (size_t)(p - seg);
        if (!valid_segment(seg, seglen)) {
            return -1;
        }
        memcpy(segbuf, seg, seglen * sizeof(wchar_t));
        segbuf[seglen] = 0;
        if (wide_join(next, MAX_PATH, cur, segbuf) != 0) {
            return -1;
        }
        if (wide_copy(cur, MAX_PATH, next) != 0) {
            return -1;
        }
        if (*p == L'/') {
            if (p[1] == 0) {
                *trailing_slash = 1;
                break;
            }
            p++;
        }
    }
    return wide_copy(full, cap, cur);
}
