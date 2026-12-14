# 屏幕共享复现记录：LanCap32 原生 transport + LanClt 窗口

> 当前状态：教师端真实桌面已通过 LanCap32 原生 transport 发送，LanClt 进程内 LanCap32 原生 recv 接收，ScreenX 回调重组并绘制到 LanClt 自身窗口。Python 不参与接收或显示，仅用于启动时注入 API 调用。
>
> 注意：原始 `ScreenX.dll` 仍缺失；当前 ScreenX 为自实现模块。LanCap32 原生协议/传输/窗口已复现，但 ScreenX 内部编解码不是原版实现。

## 原生链路

```text
teacher_native.exe
  -> LanCap32_orig.dll
    -> SetBroadcastAddress(127.0.0.1, 5501)
    -> SetScreenBroadcast(1)
    -> ScreenX.dll SX_SendScreen_Start
    -> GDI 捕获桌面 320x240 BGR24
    -> SX_SetTransport 原生回调
    -> LanCap32 原生 UDP 封装/发送

LanClt.exe
  -> LanCap32.dll
    -> SetScreenReceive(1, 0)
    -> 原生 UDP recv
    -> ScreenX 接收回调
    -> SXR1 分块重组
    -> LanClt 客户区视频子窗口
```

## 关键修复点

1. `SX_SetTransport` 第二个参数是 LanCap32 接收回调槽，不是普通 context；ScreenX 必须写入自己的回调地址。
2. LanCap32 原生 socket 默认绑定网卡 IP，向 `127.0.0.1` 发送会返回 `10049 WSAEADDRNOTAVAIL`。
3. 同机教师/学生不能同时绑定同一地址的 5501；教师绑定 `127.0.0.2:5501`，学生监听 `127.0.0.1:5501`。
4. 学生端必须关闭 ScreenX 直收 socket，否则会抢走 LanCap32 应接收的原生包。
5. `SetScreenReceive` 前需设置 LanCap32 接收全局地址/端口，并初始化 Owner/Visible/MessageDrain/FullScreen 等窗口状态。

## 关键文件

- `src/ScreenX/ScreenX_capture.cpp`：GDI 捕获、原生 transport 调用、原生接收回调、分块重组、LanClt 视频子窗口。
- `src/ScreenX/ScreenX_capture.def`：ScreenX 导出表。
- `tools/teacher_native.cpp`：教师端 LanCap32 原生广播宿主。
- `tools/inject_receive.py`：在 LanClt 进程内设置接收地址并调用原生接收 API。
- `python/screen_receiver.py`：早期自定义 UDP 调试接收器，原生链路不使用。
- `bin/ScreenX.dll`：自实现 ScreenX 模块。

## 原生复现环境

学生端：

```powershell
$env:SCREENX_RECV_PORT='5501'
$env:SCREENX_RECV_HOST='127.0.0.1'
$env:SCREENX_NATIVE_RECV='1'
LanClt.exe
python tools\inject_receive.py
```

教师端：

```powershell
$env:SCREENX_DISABLE_DIRECT_UDP='1'
$env:SCREENX_BIND_ALIAS='127.0.0.2'
bin\teacher_native.exe
```

## 验证证据

`C:\temp\screenx_trace.log` 中同时出现：

```text
sendto hook ... dst=127.0.0.1:5501 result=1432 err=0
recv hook ... result=1432 err=0
native recv cb ... len=60020
draw received frame ... size=320x240
```

LanClt 窗口截图：`C:\temp\lanclt_native_receive.png`。

## 限制

- ScreenX 捕获、SXR1 分块和绘制为自实现，不是原始 ScreenX 编解码。
- 320x240、约 10 FPS。
- 同机回环别名方式仅用于本地验证；跨机部署需使用实际网卡 IP。
- 拿到原版 ScreenX.dll 后，可替换当前模块并对比原始实现。
