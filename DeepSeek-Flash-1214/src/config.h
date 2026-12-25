#ifndef CONFIG_H
#define CONFIG_H

#include "platform.h"

typedef struct {
    int port;
    wchar_t root[MAX_PATH];
    wchar_t config_path[MAX_PATH];
    int config_exists;
} Config;

int config_load(Config *cfg, const wchar_t *override_path);

#endif
