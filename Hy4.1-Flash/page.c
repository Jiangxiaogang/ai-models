#include "page.h"
#include "net.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

typedef struct {
    char *p;
    size_t n, cap;
} Buf;

typedef struct {
    wchar_t name[MAX_PATH];
    unsigned __int64 size;
    int dir;
} Entry;

static void add(Buf *b, const char *s)
{
    size_t l = strlen(s);
    if (b->n + l + 1 > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 4096;
        char *q;
        while (cap < b->n + l + 1) cap *= 2;
        q = (char *)realloc(b->p, cap);
        if (!q) return;
        b->p = q;
        b->cap = cap;
    }
    memcpy(b->p + b->n, s, l);
    b->n += l;
    b->p[b->n] = 0;
}

static void addf(Buf *b, const char *fmt, ...)
{
    char tmp[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    add(b, tmp);
}

static void utf8(const wchar_t *s, char *out, size_t cap)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, out, (int)cap, NULL, NULL);
    if (n <= 0) out[0] = 0;
}

static void add_esc(Buf *b, const char *s)
{
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '<') add(b, "&lt;");
        else if (c == '>') add(b, "&gt;");
        else if (c == '&') add(b, "&amp;");
        else if (c == '"') add(b, "&quot;");
        else if (c < 32) {
            char t[8];
            snprintf(t, sizeof(t), "&#%u;", c);
            add(b, t);
        } else {
            char t[2];
            t[0] = (char)c;
            t[1] = 0;
            add(b, t);
        }
    }
}

static void add_url(Buf *b, const wchar_t *s)
{
    static const char hex[] = "0123456789ABCDEF";
    char u[4096], t[4] = { '%', 0, 0, 0 };
    size_t i;
    utf8(s, u, sizeof(u));
    for (i = 0; u[i]; i++) {
        unsigned char c = (unsigned char)u[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            char q[2];
            q[0] = (char)c;
            q[1] = 0;
            add(b, q);
        } else {
            t[1] = hex[c >> 4];
            t[2] = hex[c & 15];
            t[3] = 0;
            add(b, t);
        }
    }
}

static void fmt_size(unsigned __int64 n, char *out, size_t cap)
{
    if (n < 1024) snprintf(out, cap, "%I64u B", n);
    else if (n < 1024 * 1024) snprintf(out, cap, "%.1f KB", n / 1024.0);
    else if (n < 1024ULL * 1024 * 1024) snprintf(out, cap, "%.1f MB", n / 1048576.0);
    else snprintf(out, cap, "%.2f GB", n / 1073741824.0);
}

static int cmp(const void *a, const void *b)
{
    const Entry *x = (const Entry *)a, *y = (const Entry *)b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return _wcsicmp(x->name, y->name);
}

static int collect(const wchar_t *dir, Entry **out, size_t *count)
{
    WIN32_FIND_DATAW fd;
    HANDLE h;
    wchar_t pattern[4096];
    Entry *list = NULL;
    size_t n = 0, cap = 0;
    if (wcslen(dir) + 2 >= 4096) return 0;
    wcscpy(pattern, dir);
    wcscat(pattern, L"*");
    h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        Entry *q;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 16;
            q = (Entry *)realloc(list, cap * sizeof(Entry));
            if (!q) { FindClose(h); free(list); return 0; }
            list = q;
        }
        wcscpy(list[n].name, fd.cFileName);
        list[n].size = ((unsigned __int64)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        list[n].dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        n++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    qsort(list, n, sizeof(Entry), cmp);
    *out = list;
    *count = n;
    return 1;
}

static const char *head_html =
    "<!doctype html><html lang=zh><meta charset=utf-8><meta name=viewport "
    "content='width=device-width,initial-scale=1'><title>Index</title>"
    "<style>body{font:14px/1.6 Consolas,monospace;margin:30px;background:#fafafa;color:#222}"
    "h1{font-size:20px}.up{padding:14px;background:#fff;border:1px solid #ddd;margin-bottom:18px}"
    "button{padding:4px 14px;cursor:pointer}.bar{height:6px;background:#eee;margin-top:8px;display:none}"
    ".bar i{display:block;height:100%;width:0;background:#4a90e2}"
    "table{border-collapse:collapse;width:100%;background:#fff}"
    "td,th{padding:6px 10px;border-bottom:1px solid #eee;text-align:left}"
    "th{background:#f0f0f0}a{color:#06c;text-decoration:none}a:hover{text-decoration:underline}"
    "#info{margin-left:10px}</style><body>";

static const char *up_html =
    "<div class=up><input type=file id=f multiple><button id=b>Upload</button>"
    "<span id=info></span><div class=bar id=bar><i></i></div></div>";

static const char *js_html =
    "<script>"
    "var f=document.getElementById('f'),b=document.getElementById('b'),"
    "bar=document.getElementById('bar'),i=bar.firstElementChild,info=document.getElementById('info');"
    "function fmt(n){return n>1048576?(n/1048576).toFixed(2)+' MB/s':(n/1024).toFixed(1)+' KB/s';}"
    "function up(a,k){"
    "if(k>=a.length){b.disabled=false;info.textContent='Done';setTimeout(function(){location.reload()},400);return;}"
    "var file=a[k],x=new XMLHttpRequest(),last=0,t=Date.now(),sp=0;b.disabled=true;bar.style.display='block';"
    "x.upload.onprogress=function(e){"
    "var now=Date.now(),dt=(now-t)/1000,p=e.total?(e.loaded/e.total*100):0;"
    "if(dt>0){sp=sp*0.6+((e.loaded-last)/dt)*0.4;t=now;last=e.loaded;}"
    "i.style.width=p.toFixed(1)+'%';"
    "info.textContent=file.name+'  '+p.toFixed(1)+'%  '+fmt(sp);"
    "};"
    "x.onload=function(){if(x.status>=200&&x.status<300)up(a,k+1);"
    "else{info.textContent='Error '+x.status;b.disabled=false;}};"
    "x.onerror=function(){info.textContent='Network error';b.disabled=false;};"
    "x.open('PUT',location.pathname+encodeURIComponent(file.name),true);"
    "x.send(file);"
    "}"
    "b.onclick=function(){if(f.files.length)up(f.files,0);};"
    "</script></body></html>";

int page_send_dir(const wchar_t *dir, const char *urlpath, SOCKET s)
{
    Buf b = { 0 };
    Entry *list = NULL;
    size_t count = 0, i;
    char hdr[256], size[32];
    int len;
    add(&b, head_html);
    add(&b, "<h1>Index of ");
    add_esc(&b, urlpath);
    add(&b, "</h1>");
    add(&b, up_html);
    add(&b, "<table><tr><th>Name<th>Size</tr>");
    if (strcmp(urlpath, "/") != 0) {
        add(&b, "<tr><td><a href=..>../</a><td>-</tr>");
    }
    if (collect(dir, &list, &count)) {
        for (i = 0; i < count; i++) {
            add(&b, "<tr><td><a href=\"");
            add_url(&b, list[i].name);
            if (list[i].dir) add(&b, "/");
            add(&b, "\">");
            {
                char u[4096];
                utf8(list[i].name, u, sizeof(u));
                add_esc(&b, u);
            }
            add(&b, list[i].dir ? "/</a><td>-" : "</a><td>");
            if (!list[i].dir) {
                fmt_size(list[i].size, size, sizeof(size));
                add_esc(&b, size);
            }
            add(&b, "</tr>");
        }
        free(list);
    }
    add(&b, "</table>");
    add(&b, js_html);
    len = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
        "Content-Length: %Iu\r\nConnection: close\r\n\r\n", b.n);
    if (len <= 0 || net_send(s, hdr, len) != 0 || net_send(s, b.p, (int)b.n) != 0) {
        free(b.p);
        return 0;
    }
    free(b.p);
    return 1;
}
