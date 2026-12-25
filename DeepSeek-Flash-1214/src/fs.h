#ifndef FS_H
#define FS_H

#include "platform.h"

int fs_ensure_dir(const wchar_t *path);
int fs_ensure_parent(const wchar_t *root, const wchar_t *full);
int fs_resolve(const wchar_t *root, const char *url_path, wchar_t *full, int cap, int *trailing_slash);

#endif
