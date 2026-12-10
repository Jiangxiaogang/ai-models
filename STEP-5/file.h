#ifndef FILE_H
#define FILE_H

#include <winsock2.h>
#include <stddef.h>

typedef struct {
    int is_directory;
    unsigned long long size;
} FileInfo;

int path_join(wchar_t *output, size_t capacity, const wchar_t *directory, const wchar_t *name);
int resolve_path(const wchar_t *root, const char *target, wchar_t *path, size_t capacity);
int get_file_info(const wchar_t *path, FileInfo *info);
int send_file(SOCKET client, const wchar_t *path, unsigned long long size);
int receive_file(SOCKET client, const wchar_t *path, const char *initial, size_t initial_length, unsigned long long content_length);

#endif
