// SimCom3.dll  --  LanStar 2000 secondary comm module
// LanClt.exe imports exactly 5 symbols (all CSimSend3 members):
//   ??0CSimSend3@@QAE@XZ                                 ctor
//   ??1CSimSend3@@UAE@XZ                                 virtual dtor
//   ?InitInstance@CSimSend3@@QAEHPAUtagParamSend3@@@Z    int Init(tagParamSend3*)
//   ?Send@CSimSend3@@QAEHPAEKKG@Z                        int Send(BYTE*, ULONG, ULONG, USHORT)
//   ?Release@CSimSend3@@QAEXXZ                           void Release()
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>

#pragma comment(lib, "ws2_32.lib")

static CRITICAL_SECTION g_cs;
static BOOL g_csInit = FALSE;
static void Log3(const char* fmt, ...)
{
    if (!g_csInit) { InitializeCriticalSection(&g_cs); g_csInit = TRUE; }
    EnterCriticalSection(&g_cs);
    FILE* f = NULL;
    if (fopen_s(&f, "C:\\temp\\simcom3_trace.log", "a") == 0 && f) {
        SYSTEMTIME st; GetLocalTime(&st);
        fprintf(f, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
        fputc('\n', f); fclose(f);
    }
    LeaveCriticalSection(&g_cs);
}

#pragma pack(push, 4)
struct tagParamSend3
{
    DWORD size;
    DWORD reserved1;
    DWORD localIP;
    DWORD reserved2;
    DWORD reserved3;
    DWORD reserved4;
    tagParamSend3();
};
#pragma pack(pop)

tagParamSend3::tagParamSend3()
{
    memset(this, 0, sizeof(*this));
    size = (DWORD)sizeof(*this);
}

class CSimSend3
{
public:
    CSimSend3();
    virtual ~CSimSend3();          // UAE = virtual dtor (matches LanClt import)
    int  InitInstance(tagParamSend3* p);
    int  Send(unsigned char* buf, unsigned long len, unsigned long destIP, unsigned short destPort);
    void Release();

private:
    SOCKET m_sock;
    DWORD  m_sent;
};

CSimSend3::CSimSend3()
{
    m_sock = INVALID_SOCKET;
    m_sent = 0;
    CreateDirectoryA("C:\\temp", NULL);
    Log3("CSimSend3::ctor");
}

CSimSend3::~CSimSend3()
{
    Log3("CSimSend3::dtor");
    Release();
}

int CSimSend3::InitInstance(tagParamSend3* p)
{
    Log3("CSimSend3::InitInstance size=0x%X localIP=0x%08X", p ? p->size : 0, p ? p->localIP : 0);

    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) {
        Log3("CSimSend3: WSAStartup failed");
        return 0;
    }
    if (m_sock != INVALID_SOCKET) { closesocket(m_sock); m_sock = INVALID_SOCKET; }

    m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_sock == INVALID_SOCKET) {
        Log3("CSimSend3: socket() failed err=%d", WSAGetLastError());
        return 0;
    }
    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(m_sock, (sockaddr*)&a, sizeof(a));
    BOOL yes = TRUE;
    setsockopt(m_sock, SOL_SOCKET, SO_BROADCAST, (char*)&yes, sizeof(yes));

    Log3("CSimSend3::InitInstance OK");
    return 1;
}

int CSimSend3::Send(unsigned char* buf, unsigned long len, unsigned long destIP, unsigned short destPort)
{
    if (m_sock == INVALID_SOCKET) {
        Log3("CSimSend3::Send ignored (no socket) len=%lu port=%u", len, destPort);
        return 0;
    }
    sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = destIP;
    to.sin_port = htons(destPort);

    int n = sendto(m_sock, (const char*)buf, (int)len, 0, (sockaddr*)&to, sizeof(to));
    if (n == SOCKET_ERROR) {
        Log3("CSimSend3::Send FAILED err=%d", WSAGetLastError());
        return 0;
    }
    m_sent++;
    BYTE* p = (BYTE*)&destIP;
    Log3("CSimSend3::Send -> %u.%u.%u.%u:%u len=%d", p[0], p[1], p[2], p[3], destPort, n);
    return 1;
}

void CSimSend3::Release()
{
    if (m_sock != INVALID_SOCKET) { closesocket(m_sock); m_sock = INVALID_SOCKET; }
    Log3("CSimSend3::Release (sent=%lu)", m_sent);
}

static DWORD g_dummy = 0;
BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID p)
{
    if (reason == DLL_PROCESS_ATTACH) {
        // loader-lock safe: no CRT I/O here (static import of LanClt.exe)
        DisableThreadLibraryCalls(h);
    } else if (reason == DLL_PROCESS_DETACH) {
    }
    (void)g_dummy;
    return TRUE;
}

