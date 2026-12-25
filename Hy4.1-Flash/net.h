#ifndef NET_H
#define NET_H

#include <winsock2.h>

int net_init(void);
void net_cleanup(void);
SOCKET net_listen(unsigned short port);
int net_send(SOCKET s, const char *buf, int len);
int net_recv_line(SOCKET s, char *buf, int cap);
int net_recv_exact(SOCKET s, char *buf, int len);

#endif
