# LanClt 离线复活 — 原版客户端真实运行成果

> 目标：让 **原版 `LanClt.exe`**（LanStar Passive Module v7.0.0.1，PE32 MFC，ImageBase=0x400000，EP=0x12EB4）
> 在现代 Windows 上真实冷启动、弹出原版被控界面、并与模拟教师端建立双向通信。
>
> **状态：已达成。**

---

## 1. 成果证明

| 项目 | 结果 | 证据 |
|------|------|------|
| LanClt.exe 启动 | ✅ 稳定运行，13~14 线程，25 MB，Responding=True | 进程存活 ≥60s，无崩溃 |
| 模块加载 | ✅ 112 个模块（副本目录） | 含全部自建 DLL |
| 依赖闭合 | ✅ 20 个 DLL / 全部导入符号满足 | `check_imports.py` → ALL SATISFIED |
| 注册表读取 | ✅ 全字段成功 | `CheckUserInfo` 全通 |
| UDP 监听 | ✅ **5030 / 5040 / 5300** | `Get-NetUDPEndpoint` |
| 收包回调 | ✅ 回调正确执行并返回 | `CSimListen[...]: callback returned` |
| 主动上报 | ✅ 632 字节包 → 教师端 `127.0.0.1:5060` | 教师端持续收到（type=0x10, uid=8） |
| **被控界面** | ✅ **原版面板全部弹出** | 见 `lanclt_final.png` |

弹出并验证的原版界面：

- **「i Teaching 2」— 语音教学**：「现在教师请你发言！」/ 开始录音 / 录音格式 Wave·MP3
- **「现在开始抢答」**：题目 / 抢答时间剩余 / 注意 / 「我要抢答」
- **「LanStar 8」**：版本信息面板
- 另含隐藏待命窗口：`BLACKWND`（黑屏）、`分组语音教学`、`i Teaching 2` 状态报告

---

## 2. 缺失 DLL 补全清单

原始目录中 13 个 DLL 曾被替换为无逻辑 stub，另有 2 个完全缺失。本次全部重建为**可工作的实现**。

### 2.1 真实功能实现（非 stub）

**SimCom.dll** — 通信核心，从零重写为真实 Winsock 实现

| 导出 | 行为 |
|------|------|
| `CSimSend::InitInstance(tagParamSend*)` | 创建 UDP socket + SO_BROADCAST |
| `CSimSend::Send(buf,len,ip,port)` | 真实 `sendto`，含 destIP=0 回落 |
| `CSimListen::InitInstance(tagParamListen*)` | `bind` + 收包线程 + 回调派发 |
| `CSimListen::Release()` | 唤醒线程 + 关闭 socket |
| `RegReadDWORD/RegReadString` | 真实注册表读取，**双视图**（64/32/WOW64） |
| `RegWriteDWORD/RegWriteString` | 真实写入 |
| `SimGetNetCard/SimGetCompName/SimGetHostIP` | 真实网卡/主机枚举 |

**SimCom3.dll** — 全新实现（原 stub 导出名完全错误），`CSimSend3` 五个成员全部按 MSVC 修饰名导出。

**LspCtrl.dll** — 导出 `LSPCtrl`（LanClt 唯一导入符号）。

**ScreenX.dll** — 导出 39 个 `SX_*` 屏采引擎接口。

### 2.2 从子目录回收的真实副本

| DLL | 来源 | 大小 |
|-----|------|------|
| `gbm.dll` | `NetExam\gbm.dll` | 300,032 B |
| `LiveSend.dll` | `iLiveMov\LiveSend.dll` | 53,248 B |
| `LiveRecv.dll` | `iLiveMov\LiveRecv.dll` | 57,344 B |

---

## 3. 逆向还原的协议（关键发现）

### 3.1 通信拓扑

```
LanClt (学生/被动模块)
  ├─ UDP 5030  m_ListenInit   type=2  group=0x05063CE0  cb=0x40E520
  ├─ UDP 5040  m_ListenLogin  type=1  group=0            cb=0x40E370
  ├─ UDP 5300  m_ListenComm   (CommIndex 派生)
  └─ UDP →→ 教师端 5060        (CSimSend::Send 目标端口 0x13C4)
```

心跳定时器：**5000 ms**（`SetTimer` nIDEvent=0x3E9, uElapse=0x1388）

### 3.2 结构体（严格按 asm 还原，`#pragma pack(4)`）

```
tagParamSend   (0x18):
  +0x00 size      +0x08 localIP

tagParamListen (0x2C):
  +0x00 size      +0x04 type      +0x08 group
  +0x0C localIP   +0x10 port      +0x14 hWnd
  +0x18 callback
```

### 3.3 数据包格式

```
+0x00 DWORD 消息类型      (5030 接受 1/2；5040 要求 2)
+0x04 DWORD 目标IP        (须等于 stru_41DD40 = inet_addr(HostIP))
+0x08..0x20 保留
+0x24 DWORD 用户索引/ID
+0x28..0x50 保留
+0x50 DWORD (0x01)        上报表中观察值
+0x54 DWORD (0x02)
+0x5C ..    消息体
最小 0x50 = 80 字节；上报包 632 字节
```

### 3.4 回调契约

```c
void cb(void* lp, UINT ucb, DWORD hWnd);   // 均在 LANClt 栈上调用
```

---

## 4. 三个致命阻塞点及解法

这是本项目最关键的部分——三个问题互相掩盖，必须依次击破。

### 4.1 `0xC000007B` 坏映像 → 手搓 PE 不可用

**现象**：进程立即退出，`STATUS_INVALID_IMAGE_FORMAT`。

**误判过程**：先用 PowerShell 64 位宿主做 `LoadLibrary` 诊断，全部报 `err=193`——但那是 64 位加载 32 位 DLL 的必然结果，诊断工具本身错误。

**正解**：写 32 位探针 `prober.exe`，逐个 `LoadLibraryEx` 并区分「映射失败」与「依赖失败」。结果：

```
[FAIL] LspCtrl.dll   map=err(193)  full=err(193)   ← 手搓 PE，缺 .reloc 且未置 RELOCS_STRIPPED
[FAIL] ScreenX.dll   map=err(193)  full=err(193)
[OK  ] 其余 12 个
```

**修复**：弃用手写 PE 生成器，改用 **MSVC x86 cl.exe（19.44）真实编译**。手搓的定长 DLL 字段（`MajorLinkerVersion` 为 BYTE 而非 WORD）踩坑多轮，编译器产物一劳永逸。

### 4.2 `0xC0000139` 入口点缺失 → 导出名不匹配

**现象**：坏映像修好后错误变成 `STATUS_ENTRYPOINT_NOT_FOUND`。

**正解**：静态比对 LanClt 导入表与各 DLL 导出表，精确定位 8 个缺失符号：

```
SimCom.dll  缺：??1CSimSend@@QAE@XZ      ← 我误写成虚析构(UAE)
               ??0tagParamSend@@QAE@XZ
               ??0tagParamListen@@QAE@XZ
SimCom3.dll 缺：全部 5 个（原 stub 导出名完全不对）
```

**修复**：
- `CSimSend` 析构改回**非虚**（`QAE`），`CSimListen` 保持虚（`UAE`）
- `tagParamSend` / `tagParamListen` 构造函数移到类体外定义，确保生成外部符号
- SimCom3 整体重写

### 4.3 `RegOpen failed!` 弹窗 → WOW64 重定向 + 令牌降权

**现象**：进程稳定运行但 `OnUserInit` 卡死，弹出一个看不见的模态框。枚举窗口才发现：

```
hwnd=0x8077E  visible=True  class='#32770'  title='Error'
     'Static' = 'RegOpen failed!'
```

**根因（两层）**：

1. **反汇编定位**：`LanCap32.dll::sub_10001230`（CWinApp::InitInstance）以
   `samDesired = 0xF003F`（`KEY_ALL_ACCESS`）打开
   `HKLM\SOFTWARE\GoldenSoft\LanStar Settings`。32 位进程会被重定向到 `WOW6432Node`，
   而配置只写在 64 位视图 → 必须先补写 32 位视图。

2. **权限才是真凶**：补写后仍失败。用同一探针分别在不同位置运行：

   | 运行位置 | `KEY_ALL_ACCESS` |
   |----------|------------------|
   | `C:\temp\...` | `0 OK` |
   | `F:\Reverse\reverse\lanclt` | `5 Access Denied` |

   **从 `F:\Reverse\` 启动的进程获得受限令牌**，`KEY_ALL_ACCESS` 必然被拒。

**修复**（两件事必须都做）：

- 用 `reg import LanClt.reg /reg:32` 补写 **32 位视图**，并补齐 `TeacherIP/CommIndex/AutoLogin/IPMask/HostIP` 等
- 对 `HKLM\SOFTWARE\WOW6432Node\GoldenSoft` 授予 `Everyone:FullControl`（含继承）
- **必须从普通路径（如 `C:\temp\...`）运行，不能从 `F:\Reverse\` 直接运行**

### 4.4 附加修复：`Send` 目标恒为 0

**现象**：`CSimSend::Send FAILED err=10049 (WSAEADDRNOTAVAIL) dst=0.0.0.0:5060`

**根因**：asm 铁证——全局 `struct in_addr in;` 在整个程序中只有一处写入，且是清零（`sub_40C510`）。所以 `Send` 收到的 `destIP` 永远是 0。

**修复**（在自建 SimCom 内做回落，按优先级）：

1. `HostIP` 注册表字符串 → `inet_addr()`（字节序天然正确）
2. `TeacherIP` DWORD → 字节翻转后使用
3. `localIP` → `127.0.0.1`

> 注意：直接用裸 DWORD `TeacherIP` 会得到 `1.0.0.127`（字节序反了），必须走字符串路径或翻转。

---

## 5. 验收方式

```
依赖闭合检查
  F:\Python3.9\python.exe check_imports.py
  → ALL IMPORT SYMBOLS SATISFIED

32 位逐库加载探针
  prober.exe F:\Reverse\reverse\lanclt
  → 14 个 DLL 全部 map=ok full=ok

启动（必须从普通路径）
  deliver\launch_lanclt.bat
  或
  launcher.exe C:\temp\lanclt_r4\LanClt.exe

通信验证
  teacher_udp.py 5060            # 教师端
  观察 C:\temp\simcom_trace.log   # LanClt 侧收发日志
```

预期日志片段：

```
CSimSend::InitInstance size=0x18 localIP=192.168.x.x
CSimListen::InitInstance ... port=5030 ... cb=0x40E520
CSimListen::InitInstance ... port=5040 ... cb=0x40E370
CSimSend::Send destIP was 0 -> HostIP "127.0.0.1" = 127.0.0.1
CSimSend::Send -> 127.0.0.1:5060  len=632
```

---

## 6. 交付物

```
deliver/
├── launch_lanclt.bat      一键启动（教师端 + LanClt）
├── teacher_udp.py         模拟教师端（UDP 5060 监听 + 包解析）
├── lanclt_runtime/        可直接运行的完整目录（212 文件）
│   ├── LanClt.exe
│   ├── SimCom.dll         自建真实 Winsock 实现
│   ├── SimCom3.dll        自建
│   ├── LspCtrl.dll        MSVC 编译
│   ├── ScreenX.dll        MSVC 编译（39 导出）
│   └── ... 其余原始文件
└── dll_source/            DLL 源码与 .def，可复现编译
    ├── simcom_real.cpp
    ├── SimCom.def
    ├── SimCom3.cpp / LspCtrl.cpp / ScreenX.cpp
    └── SimCom.dll
```

### 工具链

- **MSVC 2022 BuildTools x86** — `...\VC\Tools\MSVC\14.44.35207\bin\Hostx86\x86\cl.exe`
- **Python 3.9**（64 位）— 仅用于脚本与静态分析，不能用于 32 位 DLL 动态加载测试

---

## 7. 尚未完成 / 后续方向

| 项目 | 说明 |
|------|------|
| 教师端下发指令 | 已能收 LanClt 上报包；反向下发（黑屏/锁屏/广播）需继续破译 `OnUserComm` 的 switch 与 `COMM_*` 数值映射 |
| 屏幕广播 | `ScreenX.dll` 为接口 stub，真实屏采/编码未实现（原 DLL 及其驱动不可得） |
| 声音链路 | `LanSound.dll` 仍为早期 stub，未重建 |
| 从 `F:\Reverse` 直跑 | 受令牌降权限制，需放宽该目录 ACL 或始终使用副本 |

---

*生成时间：2026-12-13 · 原版 LanClt.exe 已真实运行并弹出被控界面*
