# HTTP 文件传输服务器

纯 C99 编写的 Win32 控制台 HTTP 文件传输服务器。

## 功能

- 目录自动索引，支持中文文件名与目录
- GET / HEAD 下载文件（`Content-Disposition: attachment`）
- PUT 上传文件，支持自动创建子目录、`Expect: 100-continue`
- 网页端支持多文件上传，实时显示进度、已传大小与上传速度
- 防止路径穿越及访问 Windows 保留设备名

## 编译

运行 `build.bat`（使用 VS2017 x86 工具链），生成根目录下的 `httpfile.exe`。

## 配置

默认读取可执行文件同目录下的 `config.ini`，也可通过命令行指定：

```
httpfile.exe [配置文件路径]
```

配置项：

```
port=8080
root=www
```

- `port`：监听端口，范围 1-65535。
- `root`：文件根目录，支持绝对路径，或相对于可执行文件目录的路径；不存在时自动创建。
- 配置文件使用 UTF-8 编码，`#` 或 `;` 开头的行为注释。

## 访问

启动后浏览器打开 `http://localhost:8080/`，在页面顶部选择文件并点击“上传”，列表中的文件或目录可直接点击下载或进入。

## 限制

- 仅支持 HTTP，不支持 HTTPS
- PUT 需要携带 `Content-Length`，暂不支持 `Transfer-Encoding: chunked`
