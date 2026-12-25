@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\Professional\VC\Auxiliary\Build\vcvarsall.bat" x86
if errorlevel 1 exit /b 1
if not exist build mkdir build
cl /nologo /TC /W4 /O1 /MT /GL /GF /Gy /GS- /utf-8 /DNDEBUG ^
    /Fo"build\\" /Fe"httpfile.exe" ^
    src\main.c src\config.c src\util.c src\fs.c src\page.c src\http.c ^
    /link /LTCG /OPT:REF /OPT:ICF /INCREMENTAL:NO /SUBSYSTEM:CONSOLE ws2_32.lib
if errorlevel 1 exit /b 1
echo Build OK: httpfile.exe
