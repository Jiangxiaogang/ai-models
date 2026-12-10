#ifndef PAGE_H
#define PAGE_H

#include <winsock2.h>

int page_upload(SOCKET client);
int page_directory(SOCKET client, const wchar_t *path, const char *url_path);

#endif
