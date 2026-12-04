#define _CRT_SECURE_NO_WARNINGS
#include "server.h"
#include "handler.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <winsock2.h>
#include <windows.h>

typedef struct {
    SOCKET socket;
    const Config *config;
} Client;

static DWORD WINAPI serve(LPVOID arg)
{
    Client client = *(Client *)arg;

    free(arg);
    handle_client(client.socket, client.config);
    closesocket(client.socket);
    return 0;
}

int server_run(const Config *cfg)
{
    WSADATA wsa;
    SOCKADDR_IN addr = {0};
    SOCKET listener;
    DWORD timeout = (DWORD)cfg->timeout * 1000;

    if (WSAStartup(MAKEWORD(2, 2), &wsa)) return 0;
    listener = socket(AF_INET, SOCK_STREAM, 0);
    addr.sin_family = AF_INET;
    addr.sin_port = htons(cfg->port);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (listener == INVALID_SOCKET || bind(listener, (SOCKADDR *)&addr, sizeof addr) || listen(listener, SOMAXCONN)) return 0;
    printf("%s %u, %s %ls\n", "监听端口", cfg->port, "主目录", cfg->root);
    for (;;) {
        SOCKET socket_ = accept(listener, NULL, NULL);
        Client *client;
        HANDLE thread;
        if (socket_ == INVALID_SOCKET) continue;
        client = malloc(sizeof *client);
        if (!client) {
            closesocket(socket_);
            continue;
        }
        client->socket = socket_;
        client->config = cfg;
        setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof timeout);
        setsockopt(socket_, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof timeout);
        thread = CreateThread(NULL, 0, serve, client, 0, NULL);
        if (thread) {
            CloseHandle(thread);
        } else {
            closesocket(socket_);
            free(client);
        }
    }
}
