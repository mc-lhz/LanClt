@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "%~dp0"
cl /nologo /MT /O2 /D_CRT_SECURE_NO_WARNINGS regprobe.cpp /Fe:regprobe.exe /link advapi32.lib user32.lib
if exist regprobe.exe ( echo === RUN === & regprobe.exe ) else ( echo BUILD FAILED )
endlocal
