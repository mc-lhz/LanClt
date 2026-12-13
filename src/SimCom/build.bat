@echo off
setlocal
set VSDIR=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
if errorlevel 1 (
  echo [ERROR] vcvars32.bat failed
  exit /b 1
)
cd /d "%~dp0"
echo === cl ===
cl 2>&1 | findstr /C:"x86"
echo.
echo === compile ===
cl /nologo /LD /EHsc /MT /O2 /W3 /D_CRT_SECURE_NO_WARNINGS simcom_real.cpp /Fe:SimCom.dll /link /DEF:SimCom.def /SUBSYSTEM:WINDOWS /MACHINE:X86 ws2_32.lib iphlpapi.lib advapi32.lib user32.lib
echo.
echo exit=%ERRORLEVEL%
if exist SimCom.dll (
  echo === SimCom.dll built ===
  dir SimCom.dll
) else (
  echo === SimCom.dll MISSING ===
)
endlocal

