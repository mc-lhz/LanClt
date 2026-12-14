# 屏幕共享复现记录（自定义 ScreenX 链路）

> 状态：真实桌面采集与双向显示已跑通；当前传输与接收端为自实现，**不是原始 LanStar ScreenX/媒体协议复原**。

## 当前架构

```text
学生屏幕 -> 教师端
LanClt.exe
  -> LanCap32.dll
    -> ScreenX.dll (GDI capture)
      -> UDP 5501
        -> screen_receiver.py

教师屏幕 -> 学生端
teacher_host.exe
  -> ScreenX.dll (GDI capture)
    -> UDP 5502
      -> screen_receiver.py
```

## 关键文件

- `src/ScreenX/ScreenX_capture.cpp`：GDI 桌面捕获、320x240 BGR24、UDP 分块发送。
- `src/ScreenX/ScreenX_capture.def`：ScreenX 导出表。
- `tools/teacher_host.cpp`：教师端采集宿主。
- `tools/inject_screen.py`：在 LanClt 进程内调用 `SetBroadcastAddress` / `SetScreenBroadcast`。
- `python/screen_receiver.py`：UDP 分块重组、BGR->RGB、Tkinter 显示。
- `bin/ScreenX.dll`：自实现 ScreenX 采集模块。

## 自定义帧协议

每个 UDP 包包含 20 字节头：

```c
struct FrameHeader {
    char     magic[4];       // "SXR1"
    uint32_t frame_id;
    uint16_t chunk_index;
    uint16_t chunk_count;
    uint32_t total_len;
    uint16_t width;
    uint16_t height;
};
```

320x240x3 = 230400 字节，按每块 60000 字节切成 4 块。

## 本地复现

1. 保持 `LanClt.exe` 运行。
2. 学生端屏幕接收：

```powershell
python python\screen_receiver.py 5501 "Teacher Receiver"
```

3. 在 LanClt 进程内启动学生端采集：

```powershell
python tools\inject_screen.py
```

4. 教师端屏幕接收：

```powershell
python python\screen_receiver.py 5502 "LanClt Student - Teacher Screen"
```

5. 教师端采集：

```powershell
$env:SCREENX_UDP_PORT='5502'
bin\teacher_host.exe
```

## 验证证据

- `C:\temp\screenx_trace.log`：`capture thread started screen=1707x1067`
- `C:\temp\screen_receiver_5501.log`：学生端画面持续到达教师端。
- `C:\temp\screen_receiver_5502.log`：教师端画面持续到达学生端。
- `C:\temp\screen_frame_5501.png`、`C:\temp\screen_frame_5502.png`：真实桌面帧。

## 限制

- 320x240、约 10 FPS。
- UDP 分块无重传。
- 未加密、未压缩。
- 捕获整个桌面，接收窗口可能进入画面形成递归。
- 原始 LanStar ScreenX.dll 与原始媒体协议仍需进一步复原。
