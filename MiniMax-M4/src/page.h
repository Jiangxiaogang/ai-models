#ifndef PAGE_H
#define PAGE_H

#include <wchar.h>
#include <winsock2.h>

void page_listing(SOCKET client, const wchar_t *dir, const char *url);

#endif
