#include <windows.h>
#include <stdio.h>

#include "config.h"
#include "http.h"

int main(void) {
    wchar_t exe_path[CONFIG_PATH_MAX];
    Config config;
    DWORD length = GetModuleFileNameW(NULL, exe_path, CONFIG_PATH_MAX);

    if (length == 0 || length >= CONFIG_PATH_MAX) {
        fwprintf(stderr, L"Cannot determine executable path.\n");
        return 1;
    }

    if (!config_load(exe_path, &config)) {
        fwprintf(stderr, L"Cannot load server.ini or open the root directory.\n");
        return 1;
    }

    wprintf(L"Root: %ls\n", config.root);
    if (!http_server(config.port, config.root)) {
        fwprintf(stderr, L"HTTP server failed.\n");
        return 1;
    }

    return 0;
}
