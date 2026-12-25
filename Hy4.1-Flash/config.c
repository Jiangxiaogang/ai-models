#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = 0;
}

static int root_norm(wchar_t *root)
{
    wchar_t tmp[MAX_PATH];
    size_t n;
    if (!GetFullPathNameW(root, MAX_PATH, tmp, NULL)) return -1;
    n = wcslen(tmp);
    if (n && tmp[n - 1] != L'\\') {
        if (n + 1 >= MAX_PATH) return -1;
        wcscat(tmp, L"\\");
    }
    wcscpy(root, tmp);
    return 0;
}

static int parse_line(const char *line, Config *cfg)
{
    const char *eq = strchr(line, '=');
    char key[32], val[MAX_PATH * 3];
    size_t n;
    if (!eq || line[0] == '#') return 0;
    n = (size_t)(eq - line);
    if (n >= sizeof(key)) return 0;
    memcpy(key, line, n);
    key[n] = 0;
    while (eq[1] == ' ' || eq[1] == '\t') eq++;
    if (strlen(eq + 1) >= sizeof(val)) return 0;
    strcpy(val, eq + 1);
    trim(val);
    if (!strcmp(key, "port")) {
        long p = atol(val);
        if (p < 1 || p > 65535) return -1;
        cfg->port = (unsigned short)p;
    } else if (!strcmp(key, "root")) {
        if (MultiByteToWideChar(CP_UTF8, 0, val, -1, cfg->root, MAX_PATH) <= 0) return -1;
        return root_norm(cfg->root);
    }
    return 0;
}

int config_load(const char *file, Config *cfg)
{
    FILE *fp;
    char line[4096];
    wchar_t *slash;
    cfg->port = 8080;
    if (GetModuleFileNameW(NULL, cfg->root, MAX_PATH) <= 0) return -1;
    slash = wcsrchr(cfg->root, L'\\');
    if (!slash) return -1;
    slash[1] = 0;
    fp = fopen(file, "r");
    if (!fp) return 0;
    while (fgets(line, sizeof(line), fp)) {
        if (parse_line(line, cfg) != 0) {
            fclose(fp);
            return -1;
        }
    }
    fclose(fp);
    return 0;
}
