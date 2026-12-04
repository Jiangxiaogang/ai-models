@echo off
if not defined VCVARS set VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2017\Professional\VC\Auxiliary\Build\vcvarsall.bat
call "%VCVARS%" x86 || exit /b 1
cl /nologo /W4 /WX /O1 /MT /GS- /GL /DNDEBUG /utf-8 /Fe:fileserver.exe src\*.c ws2_32.lib /link /LTCG /OPT:REF /OPT:ICF || exit /b 1
del /q *.obj
