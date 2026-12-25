#include "net.h"
#include <ws2tcpip.h>
#include <string.h>

int net_init(void)
{
    WSADATA ws;
    return WSAStartup(MAKEWORD(2, 2), &ws);
}

void net_cleanup(void)
{
    WSACleanup();
}

SOCKET net_listen(unsigned short port)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    struct sockaddr_in addr;
    int on = 1;
    if (s == INVALID_SOCKET) return INVALID_SOCKET;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof(on));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR ||
        listen(s, SOMAXCONN) == SOCKET_ERROR) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

int net_send(SOCKET s, const char *buf, int len)
{
    int off = 0;
    while (off < len) {
        int n = send(s, buf + off, len - off, 0);
        if (n == SOCKET_ERROR && WSAGetLastError() == WSAEINTR) continue;
        if (n <= 0) return -1;
        off += n;
    }
    return 0;
}

int net_recv_exact(SOCKET s, char *buf, int len)
{
    int off = 0;
    while (off < len) {
        int n = recv(s, buf + off, len - off, 0);
        if (n == SOCKET_ERROR && WSAGetLastError() == WSAEINTR) continue;
        if (n <= 0) return -1;
        off += n;
    }
    return 0;
}

int net_recv_line(SOCKET s, char *buf, int cap)
{
    int n = 0;
    char c;
    while (n < cap - 1) {
        int r = recv(s, &c, 1, 0);
        if (r == SOCKET_ERROR && WSAGetLastError() == WSAEINTR) continue;
        if (r <= 0) return -1;
        if (c == '\n') break;
        if (c != '\r') buf[n++] = c;
    }
    buf[n] = 0;
    return n;
}
