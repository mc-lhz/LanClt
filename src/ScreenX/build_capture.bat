@echo off
setlocal
cd /d "%~dp0"
g++ -m32 -shared -O2 -static -static-libgcc -static-libstdc++ -o "..\..\bin\ScreenX.dll" ScreenX_capture.cpp ScreenX_capture.def -lws2_32 -lgdi32 -luser32
if errorlevel 1 exit /b 1
g++ -m32 -O2 -static -o "..\..\bin\teacher_host.exe" "..\..\tools\teacher_host.cpp"
exit /b %errorlevel%
