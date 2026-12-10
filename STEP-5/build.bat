@echo off
setlocal
set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2017\Professional\VC\Auxiliary\Build\vcvarsall.bat"

if not exist "%VCVARS%" (
    echo Visual Studio 2017 build environment was not found.
    exit /b 1
)

call "%VCVARS%" x86 >nul
if errorlevel 1 exit /b 1

if not exist wwwroot mkdir wwwroot

cl /nologo /c /W4 /WX /O1 /MT /Gy /GL /D_CRT_SECURE_NO_WARNINGS main.c config.c net.c file.c page.c http.c
if errorlevel 1 exit /b 1

link /nologo /MACHINE:X86 /SUBSYSTEM:CONSOLE /MANIFEST:NO /INCREMENTAL:NO /OPT:REF /OPT:ICF /LTCG /OUT:httpd.exe ws2_32.lib main.obj config.obj net.obj file.obj page.obj http.obj
if errorlevel 1 exit /b 1

del /q *.obj
echo Build succeeded: httpd.exe
exit /b 0
