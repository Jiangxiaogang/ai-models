#include "config.h"
#include "file.h"

#include <windows.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *trim(char *text) {
    char *end;

    while (isspace((unsigned char)*text)) {
        ++text;
    }

    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        --end;
    }
    *end = '\0';
    return text;
}

static int ensure_root(const wchar_t *root) {
    DWORD attributes = GetFileAttributesW(root);

    if (attributes == INVALID_FILE_ATTRIBUTES) {
        if (!CreateDirectoryW(root, NULL)) {
            return 0;
        }
        attributes = GetFileAttributesW(root);
    }

    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

int config_load(const wchar_t *exe_path, Config *config) {
    wchar_t directory[CONFIG_PATH_MAX];
    wchar_t ini_path[CONFIG_PATH_MAX];
    wchar_t *slash;
    FILE *file;
    char line[1024];

    config->port = 8080;
    wcscpy(directory, exe_path);
    slash = wcsrchr(directory, L'\\');
    if (slash != NULL) {
        slash[1] = L'\0';
    } else {
        wcscpy(directory, L".");
    }

    if (!path_join(ini_path, CONFIG_PATH_MAX, directory, L"server.ini") ||
        !path_join(config->root, CONFIG_PATH_MAX, directory, L"wwwroot")) {
        return 0;
    }

    if (GetFileAttributesW(ini_path) != INVALID_FILE_ATTRIBUTES) {
        file = _wfopen(ini_path, L"r");
        if (file == NULL) {
            return 0;
        }

        while (fgets(line, sizeof(line), file) != NULL) {
            char *key;
            char *value;
            char *equals;
            size_t length;

            key = trim(line);
            if (*key == '\0' || *key == '#' || *key == ';') {
                continue;
            }

            equals = strchr(key, '=');
            if (equals == NULL) {
                continue;
            }
            *equals = '\0';
            key = trim(key);
            value = trim(equals + 1);
            length = strlen(value);

            if (length >= 2 && value[0] == '"' && value[length - 1] == '"') {
                value[length - 1] = '\0';
                ++value;
            }

            if (_stricmp(key, "port") == 0) {
                char *end = NULL;
                long port;

                errno = 0;
                port = strtol(value, &end, 10);
                if (errno != 0 || end == value || *end != '\0' || port < 1 || port > 65535) {
                    fclose(file);
                    return 0;
                }
                config->port = (int)port;
            } else if (_stricmp(key, "root") == 0) {
                wchar_t relative[CONFIG_PATH_MAX];
                int count;

                if (*value == '\0') {
                    fclose(file);
                    return 0;
                }

                count = MultiByteToWideChar(CP_ACP, 0, value, -1, relative, CONFIG_PATH_MAX);
                if (count == 0) {
                    fclose(file);
                    return 0;
                }

                if (relative[0] == L'\\' || relative[0] == L'/' ||
                    (relative[0] != L'\0' && relative[1] == L':')) {
                    if (wcslen(relative) >= CONFIG_PATH_MAX) {
                        fclose(file);
                        return 0;
                    }
                    wcscpy(config->root, relative);
                } else if (!path_join(config->root, CONFIG_PATH_MAX, directory, relative)) {
                    fclose(file);
                    return 0;
                }
            }
        }

        fclose(file);
    }

    {
        wchar_t normalized[CONFIG_PATH_MAX];
        DWORD length = GetFullPathNameW(config->root, CONFIG_PATH_MAX, normalized, NULL);

        if (length == 0 || length >= CONFIG_PATH_MAX) {
            return 0;
        }
        wcscpy(config->root, normalized);
    }

    return ensure_root(config->root);
}
