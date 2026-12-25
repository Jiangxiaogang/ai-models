#ifndef FS_H
#define FS_H

#include <windows.h>
#include <winsock2.h>

int url_decode(const char *src, size_t len, char *dst, size_t cap);
int path_resolve(const wchar_t *root, const char *urlpath, wchar_t *out, size_t cap);
int fs_is_dir(const wchar_t *path);
int fs_is_file(const wchar_t *path);
int fs_parent_exists(const wchar_t *path);
int fs_send_file(const wchar_t *path, SOCKET s, int head_only);
int fs_recv_file(const wchar_t *path, SOCKET s, unsigned __int64 len);

#endif
