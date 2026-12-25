#ifndef HTTP_H
#define HTTP_H

#include "platform.h"

void http_handle_client(SOCKET sock, const wchar_t *root);

#endif
