#ifndef PAGE_H
#define PAGE_H

#include <windows.h>
#include <winsock2.h>

int page_send_dir(const wchar_t *path, const char *urlpath, SOCKET s);

#endif
