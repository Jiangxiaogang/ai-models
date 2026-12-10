#ifndef NET_H
#define NET_H

#include <winsock2.h>
#include <stddef.h>

int socket_send_all(SOCKET client, const char *data, size_t length);
void http_date(char *buffer, size_t size);

#endif
