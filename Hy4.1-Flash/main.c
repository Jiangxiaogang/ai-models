#include <windows.h>
#include <stdio.h>
#include "config.h"
#include "http.h"
#include "net.h"

static Config g_cfg;

static DWORD WINAPI worker(LPVOID arg)
{
    SOCKET s = (SOCKET)(UINT_PTR)arg;
    http_handle(s, &g_cfg);
    closesocket(s);
    return 0;
}

int main(int argc, char **argv)
{
    SOCKET srv, client;
    if (config_load(argc > 1 ? argv[1] : "config.txt", &g_cfg) != 0) {
        fprintf(stderr, "config error\n");
        return 1;
    }
    if (net_init() != 0) {
        fprintf(stderr, "winsock error\n");
        return 1;
    }
    srv = net_listen(g_cfg.port);
    if (srv == INVALID_SOCKET) {
        fprintf(stderr, "listen error %u\n", (unsigned)WSAGetLastError());
        net_cleanup();
        return 1;
    }
    printf("HTTP server on port %u, root %ls\n", g_cfg.port, g_cfg.root);
    fflush(stdout);
    while ((client = accept(srv, NULL, NULL)) != INVALID_SOCKET) {
        if (!CreateThread(NULL, 0, worker, (LPVOID)(UINT_PTR)client, 0, NULL))
            closesocket(client);
    }
    closesocket(srv);
    net_cleanup();
    return 0;
}
