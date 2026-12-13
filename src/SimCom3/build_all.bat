@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "%~dp0"
echo === SimCom (rebuild with fixed exports) ===
cd /d "C:\Users\admin\AppData\Local\Temp\lanclt_revival\simcom_real"
cl /nologo /LD /EHsc /MT /O2 /W3 /D_CRT_SECURE_NO_WARNINGS simcom_real.cpp /Fe:SimCom.dll /link /DEF:SimCom.def /SUBSYSTEM:WINDOWS /MACHINE:X86 ws2_32.lib iphlpapi.lib advapi32.lib user32.lib
echo SimCom exit=%ERRORLEVEL%
echo.
echo === SimCom3 ===
cd /d "%~dp0"
cl /nologo /LD /EHsc /MT /O2 /D_CRT_SECURE_NO_WARNINGS SimCom3.cpp /Fe:SimCom3.dll /link /DEF:SimCom3.def /MACHINE:X86 /SUBSYSTEM:WINDOWS ws2_32.lib
echo SimCom3 exit=%ERRORLEVEL%
echo.
dir *.dll
endlocal
