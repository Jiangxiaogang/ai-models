#ifndef HTTP_H
#define HTTP_H

#include <winsock2.h>
#include "config.h"

int http_handle(SOCKET s, const Config *cfg);

#endif
