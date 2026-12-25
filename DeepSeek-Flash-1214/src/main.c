#include "platform.h"
#include "config.h"
#include "fs.h"
#include "http.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    SOCKET sock;
    wchar_t root[MAX_PATH];
} Client;

static SOCKET g_listen = INVALID_SOCKET;
static volatile LONG g_stop = 0;

static void print_wide(const wchar_t *w)
{
    char buf[MAX_PATH * 4];
    int n = WideCharToMultiByte(CP_ACP, 0, w, -1, buf, (int)sizeof buf, NULL, NULL);
    if (n > 0) {
        printf("%s", buf);
    } else {
        printf("?");
    }
}

static BOOL WINAPI on_ctrl(DWORD type)
{
    (void)type;
    InterlockedExchange(&g_stop, 1);
    if (g_listen != INVALID_SOCKET) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
    }
    return TRUE;
}

static DWORD WINAPI client_thread(LPVOID arg)
{
    Client *c = (Client *)arg;

    http_handle_client(c->sock, c->root);
    shutdown(c->sock, SD_SEND);
    closesocket(c->sock);
    free(c);
    return 0;
}

int main(int argc, char **argv)
{
    Config cfg;
    wchar_t override_path[MAX_PATH];
    const wchar_t *override = NULL;
    WSADATA wsa;
    SOCKET listen_sock;
    struct sockaddr_in addr;
    int opt = 1;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 1) {
        if (MultiByteToWideChar(CP_ACP, 0, argv[1], -1, override_path, MAX_PATH) <= 0) {
            printf("Invalid config path\n");
            return 1;
        }
        override = override_path;
    }
    if (config_load(&cfg, override) != 0) {
        printf("Failed to load config\n");
        return 1;
    }
    if (fs_ensure_dir(cfg.root) != 0) {
        printf("Failed to create root directory: ");
        print_wide(cfg.root);
        printf("\n");
        return 1;
    }
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        printf("WSAStartup failed\n");
        return 1;
    }
    listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_sock == INVALID_SOCKET) {
        printf("socket failed\n");
        WSACleanup();
        return 1;
    }
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, (int)sizeof opt);
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((u_short)cfg.port);
    if (bind(listen_sock, (struct sockaddr *)&addr, (int)sizeof addr) == SOCKET_ERROR) {
        printf("bind failed on port %d\n", cfg.port);
        closesocket(listen_sock);
        WSACleanup();
        return 1;
    }
    if (listen(listen_sock, SOMAXCONN) == SOCKET_ERROR) {
        printf("listen failed\n");
        closesocket(listen_sock);
        WSACleanup();
        return 1;
    }
    g_listen = listen_sock;
    SetConsoleCtrlHandler(on_ctrl, TRUE);

    printf("HTTP File Server\n");
    printf("Config: ");
    print_wide(cfg.config_path);
    printf(cfg.config_exists ? "\n" : " (defaults)\n");
    printf("Root: ");
    print_wide(cfg.root);
    printf("\n");
    printf("Listening: http://localhost:%d/\n", cfg.port);

    for (;;) {
        SOCKET cs = accept(listen_sock, NULL, NULL);
        Client *c;
        HANDLE th;
        if (cs == INVALID_SOCKET) {
            if (g_stop) {
                break;
            }
            if (WSAGetLastError() == WSAEINTR) {
                continue;
            }
            continue;
        }
        c = (Client *)malloc(sizeof *c);
        if (!c) {
            closesocket(cs);
            continue;
        }
        c->sock = cs;
        if (wide_copy(c->root, MAX_PATH, cfg.root) != 0) {
            closesocket(cs);
            free(c);
            continue;
        }
        th = CreateThread(NULL, 0, client_thread, c, 0, NULL);
        if (th) {
            CloseHandle(th);
        } else {
            closesocket(cs);
            free(c);
        }
    }
    if (g_listen != INVALID_SOCKET) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
    }
    WSACleanup();
    printf("Server stopped\n");
    return 0;
}
