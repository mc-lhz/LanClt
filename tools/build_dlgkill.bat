@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "%~dp0"
cl /nologo /MT /O2 /EHsc /D_CRT_SECURE_NO_WARNINGS dlgkill.cpp /Fe:dlgkill.exe /link user32.lib
echo exit=%ERRORLEVEL%
endlocal
