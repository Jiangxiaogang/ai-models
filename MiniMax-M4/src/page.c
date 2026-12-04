#define _CRT_SECURE_NO_WARNINGS
#include "page.h"
#include "http.h"
#include "util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define SEND(client, text) http_send(client, text, sizeof text - 1)

typedef struct {
    char name[1024];
    unsigned long long size;
    FILETIME time;
    int is_dir;
} Entry;

static const char page_head[] =
"<!DOCTYPE html>\n"
"<html lang=\"zh-CN\">\n"
"<head>\n"
"<meta charset=\"utf-8\">\n"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
"<title>文件传输</title>\n"
"<style>\n"
"body{font:14px/1.6 \"Microsoft YaHei\",\"Segoe UI\",sans-serif;max-width:920px;margin:24px auto;padding:0 16px;color:#24292f}\n"
"h1{font-size:18px;font-weight:600;word-break:break-all}\n"
"a{color:#0969da;text-decoration:none}\n"
"a:hover{text-decoration:underline}\n"
"table{border-collapse:collapse;width:100%}\n"
"th,td{padding:6px 10px;border-bottom:1px solid #d8dee4;text-align:left}\n"
"th{background:#f6f8fa;font-weight:600}\n"
".n{text-align:right;white-space:nowrap;color:#57606a}\n"
"#drop{border:2px dashed #d0d7de;border-radius:8px;padding:16px;margin:16px 0;text-align:center}\n"
"#drop.on{border-color:#0969da;background:#ddf4ff}\n"
"#drop p{margin:8px 0 0;color:#57606a}\n"
".row{margin-top:10px;text-align:left}\n"
".row i{display:block;height:8px;border-radius:4px;background:#0969da;width:0}\n"
".row span{font-size:12px;color:#57606a;word-break:break-all}\n"
"</style>\n"
"</head>\n"
"<body>\n";

static const char page_title[] = "<h1>目录 ";

static const char page_body[] =
"</h1>\n"
"<div id=\"drop\">\n"
"<input type=\"file\" id=\"pick\" multiple>\n"
"<p>选择或拖放文件到此处，上传到当前目录，同名文件将被覆盖</p>\n"
"<div id=\"list\"></div>\n"
"</div>\n"
"<table>\n"
"<tr><th>名称</th><th class=\"n\">大小</th><th class=\"n\">修改时间</th></tr>\n";

static const char page_parent[] =
"<tr><td><a href=\"../\">../</a></td><td class=\"n\">-</td><td class=\"n\">-</td></tr>\n";

static const char page_tail[] =
"</table>\n"
"<script>\n"
"var list = document.getElementById('list'), queue = [], busy = false;\n"
"function size(n) {\n"
"    var unit = ['B', 'KB', 'MB', 'GB', 'TB'], i = 0;\n"
"    while (n >= 1024 && i < 4) { n /= 1024; i++; }\n"
"    return n.toFixed(i ? 1 : 0) + ' ' + unit[i];\n"
"}\n"
"function send(file, done) {\n"
"    var row = document.createElement('div'), bar = document.createElement('i'), info = document.createElement('span');\n"
"    row.className = 'row';\n"
"    row.appendChild(bar);\n"
"    row.appendChild(info);\n"
"    list.appendChild(row);\n"
"    var xhr = new XMLHttpRequest(), start = Date.now();\n"
"    xhr.open('PUT', location.pathname + encodeURIComponent(file.name), true);\n"
"    xhr.upload.onprogress = function (e) {\n"
"        var sec = Math.max((Date.now() - start) / 1000, 0.001);\n"
"        bar.style.width = (e.loaded / e.total * 100) + '%';\n"
"        info.textContent = file.name + '  ' + (e.loaded / e.total * 100).toFixed(1) + '%  ' +\n"
"            size(e.loaded) + ' / ' + size(e.total) + '  ' + size(e.loaded / sec) + '/s';\n"
"    };\n"
"    xhr.onload = function () {\n"
"        bar.style.width = '100%';\n"
"        info.textContent = file.name + '  ' + (xhr.status === 201 ? '上传完成' : '上传失败 ' + xhr.status);\n"
"        done();\n"
"    };\n"
"    xhr.onerror = function () { info.textContent = file.name + '  上传失败'; done(); };\n"
"    xhr.send(file);\n"
"}\n"
"function pump() {\n"
"    if (busy) return;\n"
"    if (!queue.length) { setTimeout(function () { location.reload(); }, 1000); return; }\n"
"    busy = true;\n"
"    send(queue.shift(), function () { busy = false; pump(); });\n"
"}\n"
"function pick(files) {\n"
"    if (!files.length) return;\n"
"    for (var i = 0; i < files.length; i++) queue.push(files[i]);\n"
"    pump();\n"
"}\n"
"var drop = document.getElementById('drop');\n"
"drop.ondragover = function (e) { e.preventDefault(); drop.className = 'on'; };\n"
"drop.ondragleave = function () { drop.className = ''; };\n"
"drop.ondrop = function (e) { e.preventDefault(); drop.className = ''; pick(e.dataTransfer.files); };\n"
"document.getElementById('pick').onchange = function () { pick(this.files); this.value = ''; };\n"
"</script>\n"
"</body>\n"
"</html>\n";

static int compare(const void *a, const void *b)
{
    const Entry *x = a, *y = b;

    if (x->is_dir != y->is_dir) return y->is_dir - x->is_dir;
    return strcmp(x->name, y->name);
}

static void size_text(unsigned long long bytes, char *dst, size_t cap)
{
    static const char *unit[] = {"B", "KB", "MB", "GB", "TB"};
    double value = (double)bytes;
    int i = 0;

    while (value >= 1024 && i < 4) {
        value /= 1024;
        i++;
    }
    snprintf(dst, cap, i ? "%.1f %s" : "%.0f %s", value, unit[i]);
}

static void time_text(FILETIME time, char *dst, size_t cap)
{
    FILETIME local;
    SYSTEMTIME st;

    FileTimeToLocalFileTime(&time, &local);
    FileTimeToSystemTime(&local, &st);
    snprintf(dst, cap, "%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}

void page_listing(SOCKET client, const wchar_t *dir, const char *url)
{
    WIN32_FIND_DATAW data;
    HANDLE find;
    Entry *items = NULL;
    size_t count = 0, cap = 0, i;
    wchar_t pattern[PATH_LEN];
    char title[2400], text[8192], link[2400], name[3900], size[32], time[32];

    http_reply(client, 200, "OK", "text/html; charset=utf-8", NULL);
    html_escape(url, title, sizeof title);
    SEND(client, page_head);
    SEND(client, page_title);
    http_send(client, title, strlen(title));
    SEND(client, page_body);
    if (strcmp(url, "/")) SEND(client, page_parent);
    swprintf(pattern, PATH_LEN, L"%s\\*", dir);
    find = FindFirstFileW(pattern, &data);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) continue;
            if (count == cap) {
                Entry *grown;
                cap = cap ? cap * 2 : 64;
                grown = realloc(items, cap * sizeof *items);
                if (!grown) break;
                items = grown;
            }
            wide_to_utf8(data.cFileName, items[count].name, sizeof items[count].name);
            items[count].size = ((unsigned long long)data.nFileSizeHigh << 32) | data.nFileSizeLow;
            items[count].time = data.ftLastWriteTime;
            items[count].is_dir = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            count++;
        } while (FindNextFileW(find, &data));
        FindClose(find);
    }
    qsort(items, count, sizeof *items, compare);
    for (i = 0; i < count; i++) {
        Entry *item = &items[i];
        const char *slash = item->is_dir ? "/" : "";
        url_encode(item->name, link, sizeof link);
        html_escape(item->name, name, sizeof name);
        size_text(item->size, size, sizeof size);
        time_text(item->time, time, sizeof time);
        snprintf(text, sizeof text, "<tr><td><a href=\"%s%s\">%s%s</a></td><td class=\"n\">%s</td><td class=\"n\">%s</td></tr>\n",
            link, slash, name, slash, item->is_dir ? "-" : size, time);
        http_send(client, text, strlen(text));
    }
    free(items);
    SEND(client, page_tail);
}
