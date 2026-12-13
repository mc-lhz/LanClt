@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "%~dp0"
cl /nologo /MT /O2 /D_CRT_SECURE_NO_WARNINGS launcher.cpp /Fe:launcher.exe /link psapi.lib
echo built exit=%ERRORLEVEL%
endlocal
