@echo off
setlocal
set VSDIR=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul 2>&1
cd /d "%~dp0"
cl /nologo /EHsc /MT /O2 /D_CRT_SECURE_NO_WARNINGS testhost.cpp /Fe:testhost.exe /link ws2_32.lib advapi32.lib
echo exit=%ERRORLEVEL%
if exist testhost.exe (
  echo.
  echo === running testhost ===
  testhost.exe
)
endlocal
