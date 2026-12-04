#ifndef HANDLER_H
#define HANDLER_H

#include "config.h"
#include <winsock2.h>

void handle_client(SOCKET client, const Config *cfg);

#endif
