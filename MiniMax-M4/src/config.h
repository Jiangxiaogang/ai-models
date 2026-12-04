#ifndef CONFIG_H
#define CONFIG_H

#include "util.h"

#define MAX_INDEX 8
#define NAME_LEN 64

typedef struct {
    unsigned short port;
    int timeout;
    wchar_t root[PATH_LEN];
    char index[MAX_INDEX][NAME_LEN];
    int index_count;
} Config;

int config_load(Config *cfg, const wchar_t *file);

#endif
