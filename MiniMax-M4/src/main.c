#define _CRT_SECURE_NO_WARNINGS
#include "config.h"
#include "server.h"
#include "util.h"
#include <stdio.h>
#include <windows.h>

int main(void)
{
    Config cfg;
    wchar_t ini[PATH_LEN];
    int status;

    SetConsoleOutputCP(CP_UTF8);
    app_path(L"config.ini", ini, PATH_LEN);
    status = config_load(&cfg, ini);
    if (status < 0) {
        fprintf(stderr, "%s%ls\n", "配置文件内容无效：", ini);
        return 1;
    }
    if (!status) printf("%s%ls\n", "未找到配置文件，使用默认配置：", ini);
    if (!make_dirs(cfg.root) || !(GetFileAttributesW(cfg.root) & FILE_ATTRIBUTE_DIRECTORY)) {
        fprintf(stderr, "%s%ls\n", "主目录不可用：", cfg.root);
        return 1;
    }
    if (!server_run(&cfg)) {
        fprintf(stderr, "%s%u\n", "无法监听端口", cfg.port);
        return 1;
    }
    return 0;
}
