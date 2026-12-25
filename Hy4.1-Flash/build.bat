@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\Professional\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
cl /nologo /W4 /WX /MT /O2 /Os /GL /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /TC main.c config.c net.c fs.c page.c http.c /Fe:httpserver.exe /link /OPT:REF /OPT:ICF /LTCG /SUBSYSTEM:CONSOLE ws2_32.lib
