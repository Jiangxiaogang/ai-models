#include "config.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *trim(char *s)
{
    char *e;

    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') {
        s++;
    }
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) {
        e--;
    }
    *e = 0;
    return s;
}

static int get_exe_dir(wchar_t *dir, int cap)
{
    wchar_t path[MAX_PATH];
    DWORD n;
    wchar_t *slash;

    n = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        return -1;
    }
    slash = wcsrchr(path, L'\\');
    if (!slash) {
        return -1;
    }
    if (slash == path + 2 && path[1] == L':') {
        slash[1] = L'\\';
        slash[2] = 0;
    } else {
        *slash = 0;
    }
    return wide_copy(dir, cap, path);
}

static int is_absolute(const wchar_t *p)
{
    if (p[0] == L'\\' || p[0] == L'/') {
        return 1;
    }
    if (((p[0] >= L'A' && p[0] <= L'Z') || (p[0] >= L'a' && p[0] <= L'z')) &&
        p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) {
        return 1;
    }
    return 0;
}

static void strip_trailing_slash(wchar_t *path)
{
    size_t len = wcslen(path);

    while (len > 1 && (path[len - 1] == L'\\' || path[len - 1] == L'/')) {
        if (len == 3 && path[1] == L':') {
            break;
        }
        path[--len] = 0;
    }
}

static int text_to_wide(const char *s, wchar_t *out, int cap)
{
    int n;

    n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, out, cap);
    if (n > 0) {
        return 0;
    }
    n = MultiByteToWideChar(CP_ACP, 0, s, -1, out, cap);
    return n > 0 ? 0 : -1;
}

static int build_root(Config *cfg, const wchar_t *exe_dir, const wchar_t *raw_root)
{
    wchar_t full[MAX_PATH];
    wchar_t combined[MAX_PATH];
    DWORD n;

    if (is_absolute(raw_root)) {
        if (wide_copy(combined, MAX_PATH, raw_root) != 0) {
            return -1;
        }
    } else {
        if (wide_join(combined, MAX_PATH, exe_dir, raw_root) != 0) {
            return -1;
        }
    }
    n = GetFullPathNameW(combined, MAX_PATH, full, NULL);
    if (n == 0 || n >= MAX_PATH) {
        return -1;
    }
    strip_trailing_slash(full);
    return wide_copy(cfg->root, MAX_PATH, full);
}

int config_load(Config *cfg, const wchar_t *override_path)
{
    wchar_t exe_dir[MAX_PATH];
    wchar_t default_path[MAX_PATH];
    wchar_t raw_root[MAX_PATH];
    char root_text[1024];
    char line[1024];
    FILE *fp;
    int port = 8080;
    int first = 1;

    memset(cfg, 0, sizeof *cfg);
    cfg->port = 8080;
    if (get_exe_dir(exe_dir, MAX_PATH) != 0) {
        return -1;
    }
    if (override_path) {
        DWORD n = GetFullPathNameW(override_path, MAX_PATH, cfg->config_path, NULL);
        if (n == 0 || n >= MAX_PATH) {
            return -1;
        }
    } else {
        if (wide_join(default_path, MAX_PATH, exe_dir, L"config.ini") != 0) {
            return -1;
        }
        if (wide_copy(cfg->config_path, MAX_PATH, default_path) != 0) {
            return -1;
        }
    }

    memcpy(root_text, "www", 4);
    fp = _wfopen(cfg->config_path, L"rb");
    if (!fp) {
        if (override_path) {
            return -1;
        }
    } else {
        cfg->config_exists = 1;
        while (fgets(line, (int)sizeof line, fp)) {
            char *key;
            char *val;
            char *eq;

            if (first) {
                first = 0;
                if (strlen(line) >= 3 &&
                    (unsigned char)line[0] == 0xEF &&
                    (unsigned char)line[1] == 0xBB &&
                    (unsigned char)line[2] == 0xBF) {
                    memmove(line, line + 3, strlen(line + 3) + 1);
                }
            }
            key = trim(line);
            if (!*key || *key == '#' || *key == ';') {
                continue;
            }
            eq = strchr(key, '=');
            if (!eq) {
                continue;
            }
            *eq = 0;
            key = trim(key);
            val = trim(eq + 1);
            if (_stricmp(key, "port") == 0) {
                long long v;
                if (parse_ll(val, &v) != 0 || v < 1 || v > 65535) {
                    fclose(fp);
                    return -1;
                }
                port = (int)v;
            } else if (_stricmp(key, "root") == 0) {
                size_t len = strlen(val);
                if (len >= 2 && val[0] == '"' && val[len - 1] == '"') {
                    val[len - 1] = 0;
                    val++;
                }
                if (strlen(val) >= sizeof root_text) {
                    fclose(fp);
                    return -1;
                }
                memcpy(root_text, val, strlen(val) + 1);
            }
        }
        fclose(fp);
    }

    if (text_to_wide(root_text, raw_root, MAX_PATH) != 0) {
        return -1;
    }
    if (!raw_root[0]) {
        return -1;
    }
    if (build_root(cfg, exe_dir, raw_root) != 0) {
        return -1;
    }
    cfg->port = port;
    return 0;
}
