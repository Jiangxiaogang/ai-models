#define _CRT_SECURE_NO_WARNINGS
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static char *trim(char *text)
{
    char *end = text + strlen(text);

    while (*text == ' ' || *text == '\t') text++;
    while (end > text && strchr(" \t\r\n", end[-1])) end--;
    *end = 0;
    return text;
}

static int to_number(const char *text, int max)
{
    char *end;
    long value = strtol(text, &end, 10);

    return *end || value < 1 || value > max ? 0 : (int)value;
}

static void set_root(Config *cfg, const char *value)
{
    wchar_t path[PATH_LEN];
    int absolute = strchr(value, ':') || *value == '/' || *value == '\\';

    if (!utf8_to_wide(value, path, PATH_LEN)) return;
    if (absolute) {
        wcsncpy(cfg->root, path, PATH_LEN - 1);
    } else {
        app_path(path, cfg->root, PATH_LEN);
    }
    cfg->root[PATH_LEN - 1] = 0;
}

static void set_index(Config *cfg, const char *value)
{
    cfg->index_count = 0;
    while (*value && cfg->index_count < MAX_INDEX) {
        char name[NAME_LEN];
        size_t len = strcspn(value, ","), keep = len < NAME_LEN ? len : NAME_LEN - 1;
        char *text;
        memcpy(name, value, keep);
        name[keep] = 0;
        text = trim(name);
        if (*text) memcpy(cfg->index[cfg->index_count++], text, strlen(text) + 1);
        value += len;
        if (*value) value++;
    }
}

static int read_text(const wchar_t *file, char *text, size_t cap)
{
    wchar_t wide[8192];
    FILE *fp = _wfopen(file, L"rb");
    size_t n;

    if (!fp) return 0;
    n = fread(text, 1, cap - 1, fp);
    fclose(fp);
    text[n] = 0;
    if (n >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) memmove(text, text + 3, n - 2);
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, 8192)) return 1;
    if (!MultiByteToWideChar(CP_ACP, 0, text, -1, wide, 8192)) return 0;
    return WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, (int)cap, NULL, NULL) > 0;
}

int config_load(Config *cfg, const wchar_t *file)
{
    char content[8192];
    char *line;
    int valid = 1, found = read_text(file, content, sizeof content);

    cfg->port = 8080;
    cfg->timeout = 60;
    set_root(cfg, "files");
    set_index(cfg, "index.html,index.htm");
    for (line = found ? strtok(content, "\r\n") : NULL; line; line = strtok(NULL, "\r\n")) {
        char *text = trim(line), *eq, *key, *value;
        if (!*text || strchr(";#[", *text)) continue;
        eq = strchr(text, '=');
        if (!eq) continue;
        *eq = 0;
        key = trim(text);
        value = trim(eq + 1);
        if (text_eq(key, "port")) {
            cfg->port = (unsigned short)to_number(value, 65535);
            valid = valid && cfg->port > 0;
        } else if (text_eq(key, "root")) {
            set_root(cfg, value);
        } else if (text_eq(key, "index")) {
            set_index(cfg, value);
        } else if (text_eq(key, "timeout")) {
            cfg->timeout = to_number(value, 86400);
            valid = valid && cfg->timeout > 0;
        }
    }
    return valid ? 1 : -1;
}
