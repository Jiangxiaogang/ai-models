#ifndef CONFIG_H
#define CONFIG_H

#include <windows.h>

typedef struct {
    unsigned short port;
    wchar_t root[MAX_PATH];
} Config;

int config_load(const char *file, Config *cfg);

#endif
