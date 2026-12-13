@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "%~dp0"
echo === LspCtrl ===
cl /nologo /LD /EHsc /MT /O2 /D_CRT_SECURE_NO_WARNINGS LspCtrl.cpp /Fe:LspCtrl.dll /link /DEF:LspCtrl.def /MACHINE:X86 /SUBSYSTEM:WINDOWS
echo === ScreenX ===
cl /nologo /LD /EHsc /MT /O2 /D_CRT_SECURE_NO_WARNINGS ScreenX.cpp /Fe:ScreenX.dll /link /DEF:ScreenX.def /MACHINE:X86 /SUBSYSTEM:WINDOWS
echo.
echo === built ===
dir *.dll
endlocal
