#include "page.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    wchar_t name[MAX_PATH];
    unsigned long long size;
    FILETIME mtime;
    int is_dir;
} DirEntry;

static const char PAGE_HEAD[] =
"<!doctype html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
"<title>文件传输服务器</title><style>"
"*{box-sizing:border-box}"
"body{margin:0;font-family:system-ui,'Segoe UI','Microsoft YaHei',sans-serif;background:#f4f6f8;color:#1f2933}"
".wrap{max-width:960px;margin:32px auto;padding:0 16px}"
"h1{font-size:22px;margin:0 0 8px}"
".crumb{margin:0 0 20px;color:#52606d;font-size:14px;word-break:break-all}"
".crumb a{color:#1d4ed8;text-decoration:none}"
".upload{background:#fff;border:1px solid #d9e2ec;border-radius:8px;padding:16px;margin-bottom:20px}"
"button{background:#1d4ed8;color:#fff;border:0;border-radius:6px;padding:7px 16px;font-size:14px;cursor:pointer}"
"button:disabled{background:#9fb3c8;cursor:default}"
".list{margin-top:12px;font-size:13px}"
".list>div{margin-top:8px}"
"progress{width:200px;height:12px;vertical-align:middle}"
".list span{margin-left:8px;color:#52606d}"
"table{width:100%;border-collapse:collapse;background:#fff;border:1px solid #d9e2ec;border-radius:8px;overflow:hidden}"
"th,td{padding:10px 14px;border-bottom:1px solid #eef2f6;text-align:left;font-size:14px}"
"th{background:#f0f4f8;color:#334e68;font-weight:600}"
"tr:last-child td{border-bottom:0}"
"td a{color:#1d4ed8;text-decoration:none;word-break:break-all}"
"td a:hover{text-decoration:underline}"
".sz,.tm{white-space:nowrap;color:#52606d}"
"</style></head><body><div class=\"wrap\">"
"<h1>文件传输服务器</h1>";

static const char UPLOAD_BOX[] =
"<div class=\"upload\">"
"<input type=\"file\" id=\"files\" multiple> "
"<button type=\"button\" id=\"btn\" onclick=\"upload()\">上传</button>"
"<div class=\"list\" id=\"list\"></div>"
"</div>";

static const char PAGE_SCRIPT[] =
"<script>"
"var busy=false;"
"function fmt(n){"
"var u=['B','KB','MB','GB','TB'],i=0;"
"while(n>=1024&&i<4){n/=1024;i++;}"
"return n.toFixed(i?1:0)+' '+u[i];"
"}"
"function uploadOne(file,done){"
"var row=document.createElement('div');"
"var name=document.createElement('span');name.textContent=file.name;"
"var bar=document.createElement('progress');bar.max=100;bar.value=0;"
"var info=document.createElement('span');info.textContent='0%';"
"row.appendChild(name);row.appendChild(bar);row.appendChild(info);"
"var list=document.getElementById('list');"
"list.insertBefore(row,list.firstChild);"
"var start=Date.now();"
"var xhr=new XMLHttpRequest();"
"xhr.upload.onprogress=function(e){"
"var elapsed=(Date.now()-start)/1000;"
"var speed=elapsed>0?e.loaded/elapsed:0;"
"var pct=e.lengthComputable?(e.loaded*100/e.total):0;"
"bar.value=pct;"
"info.textContent=(e.lengthComputable?pct.toFixed(1)+'% ':'')+"
"fmt(e.loaded)+(e.lengthComputable?' / '+fmt(e.total):'')+' '+fmt(speed)+'/s';"
"};"
"xhr.onload=function(){"
"var ok=xhr.status>=200&&xhr.status<300;"
"if(ok){bar.value=100;info.textContent='100% 上传完成';}"
"else{info.textContent='上传失败 ('+xhr.status+')';}"
"done(ok);"
"};"
"xhr.onerror=function(){info.textContent='上传失败 (网络错误)';done(false);};"
"xhr.open('PUT',encodeURIComponent(file.name),true);"
"xhr.send(file);"
"}"
"function upload(){"
"if(busy)return;"
"var files=document.getElementById('files').files;"
"if(!files.length)return;"
"busy=true;"
"var btn=document.getElementById('btn');btn.disabled=true;"
"var i=0,failed=0;"
"function next(){"
"if(i>=files.length){"
"btn.disabled=false;busy=false;"
"if(failed){alert('有 '+failed+' 个文件上传失败');}"
"else{setTimeout(function(){location.reload();},600);}"
"return;"
"}"
"uploadOne(files[i++],function(ok){if(!ok)failed++;next();});"
"}"
"next();"
"}"
"</script></div></body></html>";

static int cmp_entry(const void *a, const void *b)
{
    const DirEntry *ea = (const DirEntry *)a;
    const DirEntry *eb = (const DirEntry *)b;
    int c;

    if (ea->is_dir != eb->is_dir) {
        return ea->is_dir ? -1 : 1;
    }
    c = CompareStringOrdinal(ea->name, -1, eb->name, -1, TRUE);
    return c - CSTR_EQUAL;
}

static int load_entries(const wchar_t *dir_path, DirEntry **out_items, size_t *out_count)
{
    wchar_t pattern[MAX_PATH + 4];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    DirEntry *items = NULL;
    size_t count = 0;
    size_t cap = 0;

    *out_items = NULL;
    *out_count = 0;
    if (wide_join(pattern, MAX_PATH + 4, dir_path, L"*") != 0) {
        return -1;
    }
    h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return -1;
    }
    do {
        size_t len;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) {
            continue;
        }
        if (count == cap) {
            size_t ncap = cap ? cap * 2 : 64;
            DirEntry *p = (DirEntry *)realloc(items, ncap * sizeof *p);
            if (!p) {
                free(items);
                FindClose(h);
                return -1;
            }
            items = p;
            cap = ncap;
        }
        len = wcslen(fd.cFileName);
        memcpy(items[count].name, fd.cFileName, (len + 1) * sizeof(wchar_t));
        items[count].is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
        items[count].size = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        items[count].mtime = fd.ftLastWriteTime;
        count++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (count > 1) {
        qsort(items, count, sizeof *items, cmp_entry);
    }
    *out_items = items;
    *out_count = count;
    return 0;
}

int page_render_dir(StrBuf *out, const char *url_path, const wchar_t *dir_path)
{
    DirEntry *items;
    size_t count;
    size_t i;
    char utf8[MAX_PATH * 4];
    char num[64];
    char timebuf[32];

    if (load_entries(dir_path, &items, &count) != 0) {
        return -1;
    }
    sb_init(out);
    sb_append(out, PAGE_HEAD);
    sb_append(out, "<div class=\"crumb\">当前目录: <a href=\"/\">根目录</a> ");
    sb_append_html(out, url_path);
    sb_append(out, "</div>");
    sb_append(out, UPLOAD_BOX);
    sb_append(out, "<table><thead><tr><th>名称</th><th>大小</th><th>修改时间</th></tr></thead><tbody>");
    if (strcmp(url_path, "/") != 0) {
        sb_append(out, "<tr><td><a href=\"../\">../ 上级目录</a></td><td class=\"sz\">-</td><td class=\"tm\">-</td></tr>");
    }
    for (i = 0; i < count; i++) {
        if (wide_to_utf8(items[i].name, utf8, (int)sizeof utf8) != 0) {
            continue;
        }
        sb_append(out, "<tr><td><a href=\"");
        sb_append_url(out, utf8);
        if (items[i].is_dir) {
            sb_append(out, "/");
        }
        sb_append(out, "\">");
        sb_append_html(out, utf8);
        if (items[i].is_dir) {
            sb_append(out, "/");
        }
        sb_append(out, "</a></td><td class=\"sz\">");
        if (items[i].is_dir) {
            sb_append(out, "-");
        } else {
            format_size(items[i].size, num, (int)sizeof num);
            sb_append_html(out, num);
        }
        sb_append(out, "</td><td class=\"tm\">");
        format_time(&items[i].mtime, timebuf, (int)sizeof timebuf);
        sb_append_html(out, timebuf);
        sb_append(out, "</td></tr>");
    }
    if (count == 0) {
        sb_append(out, "<tr><td colspan=\"3\">空目录</td></tr>");
    }
    sb_append(out, "</tbody></table></div>");
    sb_append(out, PAGE_SCRIPT);
    free(items);
    if (out->failed) {
        sb_free(out);
        return -1;
    }
    return 0;
}
