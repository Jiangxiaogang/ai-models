# HTTP 文件传输服务器

纯 C99 编写的 Win32 控制台 HTTP 文件服务器，仅使用 Winsock 2 和 Windows API。

## 功能

- 监听端口和主目录可配置。
- `GET` 下载文件，目录优先返回 `index.html` 或 `index.htm`，否则自动生成文件列表。
- `PUT` 上传文件，支持 `Expect: 100-continue`。
- 自动目录页和 `/upload` 页面均提供上传进度、百分比和速度显示。
- 拒绝目录穿越及 Windows 非法路径字符。
- 32 位控制台程序，静态链接 C 运行库，无需安装第三方依赖。

## 构建

运行：

```bat
build.bat
```

脚本使用任务指定的 Visual Studio 2017 环境，以 `/W4 /WX` 编译，任何警告都会导致构建失败。成功后在当前目录生成 `httpd.exe`。

## 配置

编辑程序同目录下的 `server.ini`：

```ini
port=8080
root=wwwroot
```

- `port`：1 到 65535，默认 `8080`。
- `root`：绝对路径，或相对于 EXE 所在目录的路径，默认 `wwwroot`。
- 键名不区分大小写，值可以带双引号，支持空行以及以 `#` 或 `;` 开头的注释行。
- 单层根目录不存在时会自动创建；多级路径需提前创建。

## 运行

```bat
httpd.exe
```

浏览器访问：

```text
http://127.0.0.1:8080/
http://127.0.0.1:8080/upload
```

在目录页选择文件并点击上传，页面会实时显示进度和速度。服务器监听本机所有 IPv4 地址。

## 命令行测试

```bat
curl http://127.0.0.1:8080/
curl http://127.0.0.1:8080/test.txt
curl -T test.txt http://127.0.0.1:8080/test.txt
```

## 文件说明

- `main.c`：程序入口。
- `config.c`：配置加载与路径规范化。
- `http.c`：HTTP 请求解析、路由和服务器循环。
- `file.c`：路径解析、文件发送和接收。
- `page.c`：自动目录页与上传页面。
- `net.c`：可靠发送和 HTTP 日期。
- `build.bat`：构建脚本。

## 运行依赖

程序静态链接 C 运行库，只依赖 Windows 系统 DLL，主要包括 `KERNEL32.dll`、`WS2_32.dll` 及其系统依赖。

## 验证结果

- Visual Studio 2017 `/W4 /WX` 构建成功，0 警告。
- `httpd.exe` 大小为 151040 字节。
- `dumpbin /dependents` 显示仅依赖 `WS2_32.dll` 和 `KERNEL32.dll`。
- 自动目录索引、`index.html` 优先级、目录斜杠重定向测试通过。
- 文本文件、二进制文件下载及上传后下载的哈希校验通过。
- 带 `Expect: 100-continue` 的 PUT 上传测试通过。
- 上传页面包含实时进度、百分比和速度显示。
- 自定义端口与相对主目录配置测试通过。
- 路径穿越请求被拒绝，不存在文件返回 404。
