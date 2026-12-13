@echo off
chcp 65001 >nul
setlocal EnableDelayedExpansion
title LanClt 离线复活 - 纪念版启动器

set RUN_DIR=%~dp0lanclt_runtime
set PY=F:\Python3.9\python.exe

echo ============================================================
echo   LanClt 离线复活 - 纪念版
echo   目标: LanStar Passive Module v7.0.0.1 (PE32 MFC)
echo ============================================================
echo.

if not exist "%RUN_DIR%\LanClt.exe" (
  echo [错误] 运行目录不存在: %RUN_DIR%
  echo 请确认 lanclt_runtime 目录与本源在同一路径下。
  pause & exit /b 1
)

echo [1/3] 启动模拟教师端 (UDP 5060 监听) ...
start "LanStar Teacher" /min "%PY%" -u "%~dp0teacher_udp.py" 5060
timeout /t 2 >nul

echo [2/3] 启动 LanClt ...
cd /d "%RUN_DIR%"
start "" "LanClt.exe"

echo [3/3] 等待初始化 (约 5 秒) ...
timeout /t 5 >nul

echo.
echo ============================================================
echo   已启动。
echo   - LanClt 监听 UDP 5030 / 5040 / 5300
echo   - 主动上报至教师端 UDP 5060
echo   - 通信日志: C:\temp\simcom_trace.log
echo.
echo   关闭本窗口不会结束 LanClt。
echo   如需停止: taskkill /F /IM LanClt.exe
echo ============================================================
echo.
pause
endlocal
