#ifndef CONFIG_H
#define CONFIG_H

#include <wchar.h>

#define CONFIG_PATH_MAX 260

typedef struct {
    int port;
    wchar_t root[CONFIG_PATH_MAX];
} Config;

int config_load(const wchar_t *exe_path, Config *config);

#endif
