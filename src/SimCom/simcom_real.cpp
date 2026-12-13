// ============================================================================
// (comment)
// (comment)
//    tagParamListen : { size, type, group, localIP, port, hWnd, callback, ... }
//    tagParamSend   : { size, localIP, ... }
// (comment)
//    Send           : int Send(void* buf, ULONG len, ULONG destIP, int destPort)
//
// (comment)
// (comment)
// (comment)
// ============================================================================
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#include <iphlpapi.h>

// ---------------------------------------------------------------------------
// (comment)
// ---------------------------------------------------------------------------
#define SIMCOM_LOG_PATH "C:\\temp\\simcom_trace.log"

static void SimLog(const char* fmt, ...)
{
    char body[1800];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf_s(body, sizeof(body), _TRUNCATE, fmt, ap);
    va_end(ap);

    SYSTEMTIME st;
    GetLocalTime(&st);

    char line[2048];
    _snprintf_s(line, sizeof(line), _TRUNCATE,
                "[%02d:%02d:%02d.%03d][tid=%lu] %s\r\n",
                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                (unsigned long)GetCurrentThreadId(), body);

    CreateDirectoryA("C:\\temp", NULL);
    HANDLE h = CreateFileA(SIMCOM_LOG_PATH, FILE_APPEND_DATA,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(h, line, (DWORD)strlen(line), &written, NULL);
        CloseHandle(h);
    }
}

static const char* IpStr(DWORD ip)
{
    static char b[4][32]; static int k = 0;
    k = (k + 1) & 3;
    BYTE* p = (BYTE*)&ip;
    sprintf_s(b[k], sizeof(b[k]), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
    return b[k];
}

// forward declarations (definitions appear later in this file)
extern "C" int __cdecl RegReadDWORD(HKEY hKey, LPCSTR subKey, LPCSTR valueName, DWORD* out);
extern "C" int __cdecl RegReadString(HKEY hKey, LPCSTR subKey, LPCSTR valueName, LPSTR buf, DWORD size);

static DWORD BSwap32(DWORD v)
{
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

// ---------------------------------------------------------------------------
// (comment)
// ---------------------------------------------------------------------------
#pragma pack(push, 4)

struct tagParamSend            // asm: size = 0x18
{
    DWORD size;                // +0x00 = 0x18
    DWORD reserved1;           // +0x04
    DWORD localIP;             // +0x08
    DWORD reserved2;           // +0x0C
    DWORD reserved3;           // +0x10
    DWORD reserved4;           // +0x14
    tagParamSend();            // defined out-of-line -> emits ??0tagParamSend@@QAE@XZ
};

struct tagParamListen          // asm: size = 0x2C
{
    DWORD size;                // +0x00 = 0x2C
    DWORD type;                // +0x04  1=Login 2=Init 3=Comm
    DWORD group;               // +0x08
    DWORD localIP;             // +0x0C
    DWORD port;                // +0x10  5030/5040/5300
    DWORD hWnd;                // +0x14
    DWORD callback;            // +0x18
    DWORD reserved[4];         // +0x1C .. +0x28
    tagParamListen();          // emits ??0tagParamListen@@QAE@XZ
    int Reset();               // emits ?Reset@tagParamListen@@QAEHXZ
};

#pragma pack(pop)

tagParamSend::tagParamSend()
{
    memset(this, 0, sizeof(*this));
    size = (DWORD)sizeof(*this);
}

tagParamListen::tagParamListen()
{
    memset(this, 0, sizeof(*this));
    size = (DWORD)sizeof(*this);
}

int tagParamListen::Reset()
{
    memset(this, 0, sizeof(*this));
    size = (DWORD)sizeof(*this);
    return 1;
}

typedef void (__cdecl *LISTEN_CB)(void* lp, UINT ucb, DWORD hWnd);

static DWORD g_localIP = 0;
static BOOL  g_wsaDone = FALSE;

static BOOL EnsureWsa()
{
    if (g_wsaDone) return TRUE;
    WSADATA wd;
    if (WSAStartup(MAKEWORD(2, 2), &wd) == 0) { g_wsaDone = TRUE; return TRUE; }
    SimLog("WSAStartup failed err=%d", WSAGetLastError());
    return FALSE;
}

// ===========================================================================
//  CSimSend
// ===========================================================================
class CSimSend
{
public:
    CSimSend();
    ~CSimSend();                 // NON-virtual: LanClt imports ??1CSimSend@@QAE@XZ
    int  InitInstance(tagParamSend* p);
    int  Send(void* buf, unsigned long len, unsigned long destIP, int destPort);
    void Release();

private:
    SOCKET m_sock;
    DWORD  m_localIP;
    DWORD  m_sent;
    DWORD  m_recv;
};

CSimSend::CSimSend()
{
    m_sock = INVALID_SOCKET;
    m_localIP = 0;
    m_sent = m_recv = 0;
    SimLog("CSimSend::ctor");
}

CSimSend::~CSimSend()
{
    SimLog("CSimSend::dtor");
    Release();
}

int CSimSend::InitInstance(tagParamSend* p)
{
    SimLog("CSimSend::InitInstance size=0x%X localIP=0x%08X(%s)",
           p ? p->size : 0, p ? p->localIP : 0, IpStr(p ? p->localIP : 0));

    if (!EnsureWsa()) return 0;
    if (m_sock != INVALID_SOCKET) { closesocket(m_sock); m_sock = INVALID_SOCKET; }

    m_localIP = p ? p->localIP : 0;

    m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_sock == INVALID_SOCKET) {
        SimLog("CSimSend: socket() failed err=%d", WSAGetLastError());
        return 0;
    }

    // (comment)
    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = 0;
    if (bind(m_sock, (sockaddr*)&a, sizeof(a)) == SOCKET_ERROR) {
        SimLog("CSimSend: bind() failed err=%d", WSAGetLastError());
    }

    BOOL yes = TRUE;
    setsockopt(m_sock, SOL_SOCKET, SO_BROADCAST, (char*)&yes, sizeof(yes));
    SimLog("CSimSend::InitInstance OK");
    return 1;
}

int CSimSend::Send(void* buf, unsigned long len, unsigned long destIP, int destPort)
{
    if (m_sock == INVALID_SOCKET) {
        SimLog("CSimSend::Send  but socket invalid  (len=%lu dst=%s:%d)",
               len, IpStr(destIP), destPort);
        return 0;
    }

    // ---------------------------------------------------------------------
    // LanClt.exe keeps its destination in a global `struct in_addr in;`
    // which sub_40C510 only ever zeroes (verified in the disassembly).
    // So destIP arrives as 0 and sendto() fails with WSAEADDRNOTAVAIL(10049).
    // Fall back to the configured TeacherIP so the client can actually talk
    // to our simulated teacher.
    // ---------------------------------------------------------------------
    if (destIP == 0 || destIP == 0xFFFFFFFF)
    {
        DWORD ip = 0;

        // Preferred: HostIP is a dotted string, so inet_addr() yields the
        // exact byte order sockaddr_in expects.
        char hostip[64] = {0};
        if (RegReadString(HKEY_LOCAL_MACHINE,
                          "SOFTWARE\\GoldenSoft\\LanStar Settings",
                          "HostIP", hostip, sizeof(hostip))
            && hostip[0] && (ip = inet_addr(hostip)) != INADDR_NONE)
        {
            destIP = ip;
            SimLog("CSimSend::Send destIP was 0 -> HostIP \"%s\" = %s", hostip, IpStr(destIP));
        }
        else
        {
            // Secondary: TeacherIP is a raw DWORD written in host order,
            // so byte-swap it into network order.
            DWORD raw = 0;
            if (RegReadDWORD(HKEY_LOCAL_MACHINE,
                             "SOFTWARE\\GoldenSoft\\LanStar 2000 VC\\Client",
                             "TeacherIP", &raw) && raw != 0)
            {
                destIP = BSwap32(raw);
                SimLog("CSimSend::Send destIP was 0 -> TeacherIP raw=0x%08X swapped=%s",
                       raw, IpStr(destIP));
            }
            else if (m_localIP)
            {
                destIP = m_localIP;
                SimLog("CSimSend::Send destIP was 0 -> localIP %s", IpStr(destIP));
            }
            else
            {
                destIP = inet_addr("127.0.0.1");
                SimLog("CSimSend::Send destIP was 0 -> 127.0.0.1");
            }
        }
    }

    sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = destIP;
    to.sin_port = htons((u_short)destPort);

    int n = sendto(m_sock, (const char*)buf, (int)len, 0, (sockaddr*)&to, sizeof(to));
    if (n == SOCKET_ERROR) {
        SimLog("CSimSend::Send FAILED err=%d len=%lu dst=%s:%d",
               WSAGetLastError(), len, IpStr(destIP), destPort);
        return 0;
    }
    m_sent++;
    SimLog("CSimSend::Send -> %s:%d  len=%d", IpStr(destIP), destPort, n);

    // dump first 0x60 bytes of packet header
    if (buf && len >= 0x0C) {
        const BYTE* b = (const BYTE*)buf;
        char hex[0x60 * 3 + 1]; hex[0] = 0;
        int lim = (int)(len < 0x60 ? len : 0x60);
        for (int i = 0; i < lim; i++) {
            char t[4]; sprintf_s(t, "%02X ", b[i]); strcat_s(hex, sizeof(hex), t);
        }
        SimLog("    hdr: %s", hex);
    }
    return 1;
}

void CSimSend::Release()
{
    if (m_sock != INVALID_SOCKET) {
        closesocket(m_sock);
        m_sock = INVALID_SOCKET;
    }
    SimLog("CSimSend::Release (sent=%lu)", m_sent);
}

// ===========================================================================
//  CSimListen
// ===========================================================================
class CSimListen
{
public:
    CSimListen();
    virtual ~CSimListen();
    int  InitInstance(tagParamListen* p);
    void Release();

private:
    static DWORD WINAPI ThreadProc(LPVOID param);

    HANDLE      m_thread;
    SOCKET      m_sock;
    DWORD       m_port;
    DWORD       m_hWnd;
    LISTEN_CB   m_cb;
    volatile LONG m_run;
    DWORD       m_count;
};

CSimListen::CSimListen()
{
    m_thread = NULL;
    m_sock = INVALID_SOCKET;
    m_port = 0;
    m_hWnd = 0;
    m_cb = NULL;
    m_run = 0;
    m_count = 0;
    SimLog("CSimListen::ctor");
}

CSimListen::~CSimListen()
{
    SimLog("CSimListen::dtor");
    Release();
}

int CSimListen::InitInstance(tagParamListen* p)
{
    SimLog("CSimListen::InitInstance size=0x%X type=%lu group=0x%08X localIP=%s port=%lu hWnd=0x%X cb=0x%X",
           p ? p->size : 0,
           p ? p->type : 0,
           p ? p->group : 0,
           IpStr(p ? p->localIP : 0),
           p ? p->port : 0,
           p ? p->hWnd : 0,
           p ? p->callback : 0);

    if (!p) return 0;
    if (!EnsureWsa()) return 0;

    Release();

    m_port = p->port;
    m_hWnd = p->hWnd;
    m_cb   = (LISTEN_CB)p->callback;

    m_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (m_sock == INVALID_SOCKET) {
        SimLog("CSimListen: socket() failed err=%d", WSAGetLastError());
        return 0;
    }

    BOOL yes = TRUE;
    setsockopt(m_sock, SOL_SOCKET, SO_REUSEADDR, (char*)&yes, sizeof(yes));
    setsockopt(m_sock, SOL_SOCKET, SO_BROADCAST, (char*)&yes, sizeof(yes));

    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);      //     INADDR_ANY            
    a.sin_port = htons((u_short)m_port);

    if (bind(m_sock, (sockaddr*)&a, sizeof(a)) == SOCKET_ERROR) {
        int e = WSAGetLastError();
        SimLog("CSimListen: bind(%lu) FAILED err=%d", m_port, e);
        closesocket(m_sock);
        m_sock = INVALID_SOCKET;
        return 0;
    }

    DWORD to = 1000;
    setsockopt(m_sock, SOL_SOCKET, SO_RCVTIMEO, (char*)&to, sizeof(to));

    m_run = 1;
    m_thread = CreateThread(NULL, 0, ThreadProc, this, 0, NULL);
    if (!m_thread) {
        SimLog("CSimListen: CreateThread failed err=%d", GetLastError());
        Release();
        return 0;
    }
    SimLog("CSimListen::InitInstance OK  listening on UDP %lu", m_port);
    return 1;
}

DWORD WINAPI CSimListen::ThreadProc(LPVOID param)
{
    CSimListen* self = (CSimListen*)param;
    BYTE buf[65536];
    SimLog("CSimListen[%lu]: recv thread started", self->m_port);

    while (InterlockedCompareExchange(&self->m_run, 1, 1) == 1) {
        sockaddr_in from;
        int flen = sizeof(from);
        int n = recvfrom(self->m_sock, (char*)buf, sizeof(buf), 0, (sockaddr*)&from, &flen);
        if (n == SOCKET_ERROR) {
            int e = WSAGetLastError();
            if (e == WSAETIMEDOUT) continue;
            SimLog("CSimListen[%lu]: recvfrom err=%d", self->m_port, e);
            break;
        }
        self->m_count++;
        SimLog("CSimListen[%lu]: recv %d bytes from %s:%d",
               self->m_port, n, IpStr(from.sin_addr.s_addr), ntohs(from.sin_port));

        if (n >= 0x0C) {
            char hex[0x60 * 3 + 1]; hex[0] = 0;
            int lim = (n < 0x60 ? n : 0x60);
            for (int i = 0; i < lim; i++) {
                char t[4]; sprintf_s(t, "%02X ", buf[i]); strcat_s(hex, sizeof(hex), t);
            }
            SimLog("    hdr: %s", hex);
            const DWORD* dw = (const DWORD*)buf;
            SimLog("    dw[0]=%lu dw[1]=%s dw[9]=%lu",
                   dw[0], IpStr(dw[1]), (n >= 40) ? dw[9] : 0);
        }

        if (self->m_cb) {
            __try {
                self->m_cb(buf, (UINT)n, self->m_hWnd);
                SimLog("CSimListen[%lu]: callback returned", self->m_port);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {
                SimLog("CSimListen[%lu]: callback EXCEPTION 0x%X",
                       self->m_port, GetExceptionCode());
            }
        }
    }
    SimLog("CSimListen[%lu]: recv thread exit (total=%lu)", self->m_port, self->m_count);
    return 0;
}

void CSimListen::Release()
{
    if (InterlockedExchange(&m_run, 0) == 1) {
        if (m_sock != INVALID_SOCKET) {
            // (comment)
            sockaddr_in a; memset(&a, 0, sizeof(a));
            a.sin_family = AF_INET;
            a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            a.sin_port = htons((u_short)m_port);
            const char wake[4] = {0,0,0,0};
            sendto(m_sock, wake, 4, 0, (sockaddr*)&a, sizeof(a));
        }
        if (m_thread) {
            WaitForSingleObject(m_thread, 1500);
            CloseHandle(m_thread);
            m_thread = NULL;
        }
    }
    if (m_sock != INVALID_SOCKET) {
        closesocket(m_sock);
        m_sock = INVALID_SOCKET;
    }
    SimLog("CSimListen::Release port=%lu total=%lu", m_port, m_count);
}

// ===========================================================================
// (comment)
// ===========================================================================
// ---------------------------------------------------------------------------
// ?????????? 64 ?????????WOW64 ???????
// 32 ?????? HKLM\SOFTWARE\WOW6432Node?????? 64 ???????
// LanStar ?????????????????????????
// ---------------------------------------------------------------------------
static LONG OpenKeySmart(HKEY root, LPCSTR subKey, REGSAM extra, HKEY* out)
{
    *out = NULL;
    LONG r = RegOpenKeyExA(root, subKey, 0, KEY_READ | KEY_WOW64_64KEY | extra, out);
    if (r == ERROR_SUCCESS) return r;
    r = RegOpenKeyExA(root, subKey, 0, KEY_READ | extra, out);
    if (r == ERROR_SUCCESS) return r;
    r = RegOpenKeyExA(root, subKey, 0, KEY_READ | KEY_WOW64_32KEY | extra, out);
    return r;
}

extern "C" int __cdecl RegReadDWORD(HKEY hKey, LPCSTR subKey, LPCSTR valueName, DWORD* out)
{
    if (!out) return 0;
    HKEY hk = NULL;
    LONG r = OpenKeySmart(hKey, subKey, 0, &hk);
    if (r != ERROR_SUCCESS) {
        SimLog("RegReadDWORD: RegOpenKeyEx(%s) failed %ld", subKey, r);
        return 0;
    }
    DWORD type = 0, cb = sizeof(DWORD), val = 0;
    r = RegQueryValueExA(hk, valueName, NULL, &type, (LPBYTE)&val, &cb);
    RegCloseKey(hk);
    if (r != ERROR_SUCCESS) {
        SimLog("RegReadDWORD: RegQueryValueEx(%s\\%s) failed %ld", subKey, valueName, r);
        return 0;
    }
    *out = val;
    SimLog("RegReadDWORD: %s\\%s = %lu (0x%08X)", subKey, valueName, val, val);
    return 1;
}

extern "C" int __cdecl RegReadString(HKEY hKey, LPCSTR subKey, LPCSTR valueName, LPSTR buf, DWORD size)
{
    if (!buf || size == 0) return 0;
    buf[0] = 0;
    HKEY hk = NULL;
    LONG r = OpenKeySmart(hKey, subKey, 0, &hk);
    if (r != ERROR_SUCCESS) {
        SimLog("RegReadString: RegOpenKeyEx(%s) failed %ld", subKey, r);
        return 0;
    }
    DWORD type = 0, cb = size;
    r = RegQueryValueExA(hk, valueName, NULL, &type, (LPBYTE)buf, &cb);
    RegCloseKey(hk);
    if (r != ERROR_SUCCESS) {
        SimLog("RegReadString: RegQueryValueEx(%s\\%s) failed %ld", subKey, valueName, r);
        return 0;
    }
    buf[size - 1] = 0;
    SimLog("RegReadString: %s\\%s = \"%s\"", subKey, valueName, buf);
    return 1;
}

extern "C" int __cdecl RegWriteDWORD(HKEY hKey, LPCSTR subKey, LPCSTR valueName, DWORD val)
{
    HKEY hk = NULL;
    LONG r = RegCreateKeyExA(hKey, subKey, 0, NULL, 0, KEY_WRITE, NULL, &hk, NULL);
    if (r != ERROR_SUCCESS) return 0;
    r = RegSetValueExA(hk, valueName, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
    RegCloseKey(hk);
    return (r == ERROR_SUCCESS) ? 1 : 0;
}

extern "C" int __cdecl RegWriteString(HKEY hKey, LPCSTR subKey, LPCSTR valueName, LPCSTR val)
{
    HKEY hk = NULL;
    LONG r = RegCreateKeyExA(hKey, subKey, 0, NULL, 0, KEY_WRITE, NULL, &hk, NULL);
    if (r != ERROR_SUCCESS) return 0;
    r = RegSetValueExA(hk, valueName, 0, REG_SZ, (const BYTE*)val, (DWORD)strlen(val) + 1);
    RegCloseKey(hk);
    return (r == ERROR_SUCCESS) ? 1 : 0;
}

// ===========================================================================
// (comment)
//    SimGetNetCard(BYTE* buf):
// (comment)
// (comment)
// ===========================================================================
extern "C" int __cdecl SimGetNetCard(BYTE* buf)
{
    IP_ADAPTER_INFO* ai = NULL;
    ULONG sz = 0;
    if (GetAdaptersInfo(NULL, &sz) != ERROR_BUFFER_OVERFLOW || sz == 0) {
        SimLog("SimGetNetCard: GetAdaptersInfo sizing failed");
        // (comment)
        if (buf) {
            DWORD ip = inet_addr("127.0.0.1");
            memcpy(buf, &ip, 4);
            WORD m = 8;
            memcpy(buf + 4, &m, 2);
        }
        return 1;
    }
    ai = (IP_ADAPTER_INFO*)HeapAlloc(GetProcessHeap(), 0, sz);
    if (!ai) return 0;
    if (GetAdaptersInfo(ai, &sz) != ERROR_SUCCESS) {
        HeapFree(GetProcessHeap(), 0, ai);
        return 0;
    }

    int count = 0;
    int written = 0;
    for (IP_ADAPTER_INFO* p = ai; p; p = p->Next) {
        if (p->Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        count++;
        if (buf) {
            DWORD ip = inet_addr(p->IpAddressList.IpAddress.String);
            WORD mask = 24;
            memcpy(buf + written, &ip, 4);
            memcpy(buf + written + 4, &mask, 2);
            written += 6;
            SimLog("SimGetNetCard: adapter \"%s\" ip=%s", p->Description, p->IpAddressList.IpAddress.String);
        }
    }
    if (count == 0 && buf) {
        DWORD ip = inet_addr("127.0.0.1");
        memcpy(buf, &ip, 4);
        WORD m = 8;
        memcpy(buf + 4, &m, 2);
        count = 1;
        SimLog("SimGetNetCard: no physical NIC, fallback 127.0.0.1");
    }
    HeapFree(GetProcessHeap(), 0, ai);
    SimLog("SimGetNetCard: count=%d buf=%p", count, buf);
    return count;
}

extern "C" int __cdecl SimGetCompName(LPSTR buf, DWORD size)
{
    if (!buf || size == 0) return 0;
    DWORD n = size;
    if (!GetComputerNameA(buf, &n)) {
        strcpy_s(buf, size, "LANCLT-PC");
    }
    SimLog("SimGetCompName: \"%s\"", buf);
    return 1;
}

extern "C" int __cdecl SimGetHostIP(DWORD* out)
{
    char name[256] = {0};
    DWORD n = sizeof(name);
    if (!GetComputerNameA(name, &n)) return 0;
    struct hostent* he = gethostbyname(name);
    if (!he || !he->h_addr_list || !he->h_addr_list[0]) {
        SimLog("SimGetHostIP: gethostbyname(\"%s\") failed", name);
        return 0;
    }
    DWORD ip = *(DWORD*)he->h_addr_list[0];
    if (out) *out = ip;
    SimLog("SimGetHostIP: %s", IpStr(ip));
    return 1;
}

extern "C" int __cdecl SimInitInstance()
{
    SimLog("SimInitInstance");
    EnsureWsa();
    return 1;
}

extern "C" int __cdecl SimExitInstance()
{
    SimLog("SimExitInstance");
    return 1;
}

// ===========================================================================
//  DllMain
// ===========================================================================
BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved)
{
    switch (reason)
    {
    case DLL_PROCESS_ATTACH:
        // NOTE: this runs under the loader lock when SimCom.dll is a static
        // import of LanClt.exe. Doing CRT I/O (fopen) or WSAStartup here is
        // illegal and silently fails / deadlocks. All real initialisation is
        // deferred to the first API call instead.
        DisableThreadLibraryCalls(hModule);
        break;
    case DLL_PROCESS_DETACH:
        if (g_wsaDone) { WSACleanup(); g_wsaDone = FALSE; }
        break;
    }
    return TRUE;
}


