# LanClt — 离线复活工程

把早已停运的 **LanStar 2000 VC / LanStar 8** 学生端（被动模块）`LanClt.exe`
在现代 Windows 上重新跑起来：真实冷启动、弹出原版被控界面、并与模拟教师端建立双向 UDP 通信。

> **状态：已达成。** 原版 `LanClt.exe` 稳定运行，13~14 线程，监听 UDP `5030/5040/5300`，
> 持续向教师端 `127.0.0.1:5060` 上报 632 字节数据包，
> 原版面板「i Teaching 2 · 语音教学」「现在开始抢答」「LanStar 8」成功弹出。

![被控界面](docs/screenshots/lanclt_final.png)

---

## 目标程序

| 属性 | 值 |
|------|-----|
| 文件 | `LanClt.exe` |
| 描述 | LanStar Passive Module v7.0.0.1 |
| 格式 | PE32 (x86) / MFC42 |
| ImageBase | `0x400000` |
| EntryPoint | `0x12EB4` |
| 时间戳 | `0x5BA45395` (2018-09-21) |

原程序的 13 个依赖 DLL 在流传的安装目录副本中已被替换为空 stub，另有 2 个完全缺失。
本工程把这些全部重建为**可工作的实现**（不是 stub）。

---

## 三个致命阻塞

这三个问题互相掩盖，必须依次击破。详细推导见 [`docs/REVIVAL_REPORT.md`](docs/REVIVAL_REPORT.md)。

### 1. `0xC000007B` 坏映像

手写的定长 PE 生成器产出的 DLL 缺 `.reloc` 且未置 `RELOCS_STRIPPED`，
同时 PE32 可选头里 `MajorLinkerVersion` 是 `BYTE` 而非 `WORD` 等细节频出错。

**诊断陷阱**：用 64 位宿主做 `LoadLibrary` 全部报 `err=193`，
那是位数不匹配的假象，不是真实原因。必须用 32 位探针（`tools/prober.cpp`）。

**解法**：弃用手写 PE，改用 **MSVC x86 cl.exe 真实编译**。

### 2. `0xC0000139` 入口点缺失

静态比对导入/导出表后精确定位 8 个缺失符号：

```
SimCom.dll   缺  ??1CSimSend@@QAE@XZ        ← 必须非虚析构 (QAE, 不是 UAE)
                  ??0tagParamSend@@QAE@XZ
                  ??0tagParamListen@@QAE@XZ
SimCom3.dll  缺  全部 5 个（原 stub 导出名完全错误）
```

`tagParam*` 的构造函数必须在类体外定义，否则被内联、不生成外部符号。

### 3. `RegOpen failed!` 弹窗

`LanCap32.dll::sub_10001230` 以 `samDesired = 0xF003F`（`KEY_ALL_ACCESS`）打开
`HKLM\SOFTWARE\GoldenSoft\LanStar Settings`。两层原因：

1. **WOW64 重定向** —— 32 位进程读的是 `WOW6432Node`，配置却只写在 64 位视图。
   必须 `reg import LanClt.reg /reg:32` 补写。
2. **令牌降权** —— 同一探针在不同位置运行结果截然不同：

   | 运行位置 | `KEY_ALL_ACCESS` |
   |----------|------------------|
   | `C:\temp\...` | `0 OK` |
   | `F:\Reverse\...` | `5 Access Denied` |

   从该路径启动会获得受限令牌。**必须复制到普通路径运行**，并给
   `HKLM\SOFTWARE\WOW6432Node\GoldenSoft` 授予 `Everyone:FullControl`。

这个弹窗是**模态的**，会卡死整条 `OnUserInit` 链——不关掉它，
`SimCom` 的初始化永远不会执行，进程看起来"活着"却什么都不做。

### 附加：`Send` 目标恒为 0

asm 铁证：全局 `struct in_addr in;` 全程序只有一处写入且是清零（`sub_40C510`）。
于是 `CSimSend::Send` 收到的 `destIP` 永远是 0 → `WSAEADDRNOTAVAIL(10049)`。

在自建 SimCom 内做回落：`HostIP` 字符串 → `inet_addr()`；
退化到 `TeacherIP` DWORD 时必须**字节翻转**，否则会得到 `1.0.0.127`。

---

## 还原的协议

```
LanClt (学生 / 被动模块)
  ├─ UDP 5030  m_ListenInit   type=2  group=0x05063CE0  cb=0x40E520
  ├─ UDP 5040  m_ListenLogin  type=1  group=0            cb=0x40E370
  ├─ UDP 5300  m_ListenComm   (CommIndex 派生)
  └─ UDP →→ 教师端 5060        (Send 目标端口 0x13C4)
```

心跳定时器 `5000 ms`（`SetTimer` nIDEvent=`0x3E9`, uElapse=`0x1388`）。

结构体（`#pragma pack(4)`）：

```
tagParamSend   (0x18):  +0x00 size   +0x08 localIP
tagParamListen (0x2C):  +0x00 size   +0x04 type    +0x08 group
                        +0x0C localIP +0x10 port    +0x14 hWnd  +0x18 callback
```

数据包：

```
+0x00 DWORD 消息类型    (5030 接受 1/2；5040 要求 2)
+0x04 DWORD 目标IP      (须等于 inet_addr(HostIP))
+0x24 DWORD 用户索引
+0x50 DWORD 0x01        上报表观察值
+0x54 DWORD 0x02
+0x5C ..    消息体      最小包 0x50=80 字节；上报包 632 字节
```

回调契约：`void cb(void* lp, UINT ucb, DWORD hWnd)`

---

## 构建

### 依赖

- **MSVC 2022 BuildTools (x86)** — `cl.exe` 19.44
  通常在 `C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\<ver>\bin\Hostx86\x86\`
- Windows SDK

### 编译自建 DLL

```bat
:: SimCom.dll (真实 Winsock 实现)
cd src\SimCom
build.bat

:: SimCom3.dll / LspCtrl.dll / ScreenX.dll
cd src\SimCom3
build_all.bat
```

或手动：

```bat
cl /nologo /LD /EHsc /MT /O2 /D_CRT_SECURE_NO_WARNINGS simcom_real.cpp ^
   /Fe:SimCom.dll /link /DEF:SimCom.def /SUBSYSTEM:WINDOWS /MACHINE:X86 ^
   ws2_32.lib iphlpapi.lib advapi32.lib user32.lib
```

产物在 `bin/`，可直接覆盖到运行目录。

---

## 运行

```bat
:: 1) 一次性：写入注册表（32 位视图）并授权
scripts\grant_reg.ps1
reg import LanClt.reg /reg:32

:: 2) 启动（教师端 + LanClt）
scripts\launch_lanclt.bat
```

或分步：

```bat
:: 模拟教师端（监听 UDP 5060）
python python\teacher_udp.py 5060

:: LanClt —— 必须从普通路径运行，不能从受限目录
cd <普通路径>\lanclt_runtime
LanClt.exe
```

通信日志：`C:\temp\simcom_trace.log`

预期：

```
CSimSend::InitInstance size=0x18 localIP=192.168.x.x
CSimListen::InitInstance ... port=5030 ... cb=0x40E520
CSimListen::InitInstance ... port=5040 ... cb=0x40E370
CSimSend::Send destIP was 0 -> HostIP "127.0.0.1" = 127.0.0.1
CSimSend::Send -> 127.0.0.1:5060  len=632
```

---

## 验证

```bat
:: 导入/导出符号闭合
python analysis\check_imports.py
:: -> ALL IMPORT SYMBOLS SATISFIED

:: 32 位逐库加载探针
tools\prober.exe F:\Reverse\reverse\lanclt
:: -> 14 个 DLL 全部 map=ok full=ok

:: 注册表权限探针（关键：换不同目录对比）
tools\regprobe.exe
```

---

## 目录结构

```
.
├── src/
│   ├── SimCom/     simcom_real.cpp  SimCom.def  build.bat      # 真实 Winsock 实现
│   ├── SimCom3/    SimCom3.cpp      SimCom3.def build_all.bat
│   ├── LspCtrl/    LspCtrl.cpp      LspCtrl.def
│   └── ScreenX/    ScreenX.cpp      ScreenX.def build_stubs.bat # 39 个 SX_ 导出
├── bin/            4 个自建 DLL 产物（可直接覆盖）
├── tools/          32 位诊断工具源码 + 构建脚本
│   ├── prober.cpp      逐库加载探针（区分坏映像 vs 依赖缺失）
│   ├── launcher.cpp    启动并枚举模块、报告真实退出码
│   ├── regprobe.cpp    复现 KEY_ALL_ACCESS 访问，输出真实错误码
│   ├── dlgkill.cpp     关闭模态弹窗（用于突破阻塞）
│   ├── cap32test.cpp   直接驱动 LanCap32
│   └── testhost.cpp    SimCom 接口自测
├── python/         teacher_udp.py（教师端）  probe_lanclt.py（发包探针）
├── analysis/       check_imports.py  diag_static.py（导入导出/依赖链静态分析）
├── scripts/        launch_lanclt.bat  grant_reg.ps1
└── docs/           REVIVAL_REPORT.md  screenshots/
```

---

## 说明

本仓库**不包含**原版 LanStar 的第三方二进制（`LanClt.exe`、`MFC42.DLL`、
原始 `LanCap32.dll` 等），只提供自建 DLL、源码、工具与分析文档。
运行时需自备已提取的原版安装目录，把 `bin/` 里的 4 个 DLL 覆盖进去。

---

## 尚未完成

| 项目 | 说明 |
|------|------|
| 教师端下发指令 | 已能收 LanClt 上报包；反向下发（黑屏/锁屏/广播）需继续破译 `OnUserComm` 的 switch 与 `COMM_*` 数值映射 |
| 屏幕广播 | `ScreenX.dll` 为接口实现，真实屏采/编码依赖原厂驱动，不可得 |
| 声音链路 | `LanSound.dll` 仍为早期 stub，未重建 |
| 受限目录直跑 | 需放宽该目录 ACL，否则始终用普通路径副本 |
