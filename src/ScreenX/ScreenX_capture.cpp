#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")

#define CAP_W 320
#define CAP_H 240
#define CHUNK 60000
#define LOG_PATH "C:\\temp\\screenx_trace.log"

static volatile LONG g_running = 0;
static HANDLE g_thread = NULL;
static SOCKET g_sock = INVALID_SOCKET;
static DWORD g_frame_id = 0;
static int g_udp_port = 5501;
static int g_direct_udp = 1;
static char g_recv_host[64] = "0.0.0.0";
static void __cdecl ScreenXReceiveCallback(void*,void*,void*);
struct TransportTable {
    void (__cdecl *send)(void*, int, void*);
    void* context;
};
static void (__cdecl *g_transport)(void*, int, void*) = NULL;
static void* g_transport_ctx = NULL;
static void (__cdecl *g_notify)(int, void*) = NULL;
static void* g_notify_ctx = NULL;
static HWND g_owner = NULL;
static HWND g_video_hwnd = NULL;
static HANDLE g_video_ui_thread = NULL;
static unsigned char g_video_frame[CAP_W*CAP_H*3];
static volatile LONG g_video_has = 0;
static CRITICAL_SECTION g_video_cs;
static volatile LONG g_recv_running = 0;
static HANDLE g_recv_thread = NULL;
static SOCKET g_recv_sock = INVALID_SOCKET;

static void SxLog(const char* fmt, ...)
{
    char b[512]; va_list ap; va_start(ap, fmt); _vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    CreateDirectoryA("C:\\temp", NULL);
    HANDLE h = CreateFileA(LOG_PATH, FILE_APPEND_DATA, FILE_SHARE_READ|FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(h,b,(DWORD)strlen(b),&n,NULL); CloseHandle(h); }
}

typedef int (WSAAPI *FN_SENDTO)(SOCKET, const char*, int, int, const sockaddr*, int);
typedef int (WSAAPI *FN_BIND)(SOCKET, const sockaddr*, int);
typedef int (WSAAPI *FN_RECV)(SOCKET, char*, int, int);
static FN_SENDTO g_real_sendto = NULL;
static FN_BIND g_real_bind = NULL;
static FN_RECV g_real_recv = NULL;
static DWORD g_sendto_iat = 0;
static DWORD g_bind_iat = 0;

static int WSAAPI HookedSendto(SOCKET s, const char* buf, int len, int flags, const sockaddr* to, int tolen)
{
    static int logs = 0;
    char dst[64] = "?";
    if (to && to->sa_family == AF_INET) {
        const sockaddr_in* in = (const sockaddr_in*)to;
        sprintf(dst, "%s:%u", inet_ntoa(in->sin_addr), ntohs(in->sin_port));
    }
    int r = g_real_sendto ? g_real_sendto(s,buf,len,flags,to,tolen) : SOCKET_ERROR;
    if (logs++ < 10) SxLog("sendto hook len=%d dst=%s result=%d err=%d",len,dst,r,WSAGetLastError());
    return r;
}

static int WSAAPI HookedBind(SOCKET s, const sockaddr* name, int namelen)
{
    static int logs = 0;
    sockaddr_in any; ZeroMemory(&any,sizeof(any)); any.sin_family=AF_INET;
    char alias[64] = {0};
    if (GetEnvironmentVariableA("SCREENX_BIND_ALIAS", alias, sizeof(alias)) > 0) {
        any.sin_addr.s_addr = inet_addr(alias);
    } else {
        any.sin_addr.s_addr = htonl(INADDR_ANY);
    }
    any.sin_port=((const sockaddr_in*)name)->sin_port;
    int r = g_real_bind ? g_real_bind(s,(const sockaddr*)&any,sizeof(any)) : SOCKET_ERROR;
    if (logs++ < 10) SxLog("bind hook port=%u result=%d err=%d",ntohs(any.sin_port),r,WSAGetLastError());
    return r;
}

static int WSAAPI HookedRecv(SOCKET s, char* buf, int len, int flags)
{
    static int logs = 0;
    int r = g_real_recv ? g_real_recv(s,buf,len,flags) : SOCKET_ERROR;
    if (logs++ < 10) SxLog("recv hook len=%d result=%d err=%d",len,r,WSAGetLastError());
    return r;
}

static void InstallSendtoHook()
{
    HMODULE h = GetModuleHandleA("LanCap32_orig.dll");
    if (!h) h = GetModuleHandleA("LanCap32.dll");
    if (!h) { SxLog("sendto hook: LanCap32 module not found"); return; }
    SxLog("sendto hook: module=0x%p",h);
    BYTE* base = (BYTE*)h;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return;
    IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + rva);
    for (; d->Name; d++) {
        if (_stricmp((char*)(base + d->Name), "WS2_32.dll") != 0) continue;
        SxLog("sendto hook: found WS2_32 import oft=0x%lX ft=0x%lX",d->OriginalFirstThunk,d->FirstThunk);
        IMAGE_THUNK_DATA* oft = (IMAGE_THUNK_DATA*)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA* iat = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (int i=0; oft[i].u1.AddressOfData; i++) {
            if (i < 3) SxLog("sendto hook: thunk[%d]=0x%lX",i,oft[i].u1.AddressOfData);
            if (oft[i].u1.Ordinal & IMAGE_ORDINAL_FLAG) {
                if ((oft[i].u1.Ordinal & 0xFFFF) == 16) {
                    g_real_recv = (FN_RECV)iat[i].u1.Function;
                    DWORD slot = (DWORD)(BYTE*)&iat[i].u1.Function;
                    DWORD old = 0;
                    if (VirtualProtect((void*)slot, sizeof(DWORD), PAGE_READWRITE, &old)) {
                        *(FN_RECV*)slot = HookedRecv;
                        VirtualProtect((void*)slot, sizeof(DWORD), old, &old);
                        SxLog("recv IAT hooked by ordinal iat=0x%lX real=0x%p", slot, g_real_recv);
                    }
                }
                if ((oft[i].u1.Ordinal & 0xFFFF) == 2) {
                    g_real_bind = (FN_BIND)iat[i].u1.Function;
                    g_bind_iat = (DWORD)(BYTE*)&iat[i].u1.Function;
                    DWORD old = 0;
                    if (VirtualProtect((void*)g_bind_iat, sizeof(DWORD), PAGE_READWRITE, &old)) {
                        *(FN_BIND*)g_bind_iat = HookedBind;
                        VirtualProtect((void*)g_bind_iat, sizeof(DWORD), old, &old);
                        SxLog("bind IAT hooked by ordinal iat=0x%lX real=0x%p", g_bind_iat, g_real_bind);
                    }
                }
                if ((oft[i].u1.Ordinal & 0xFFFF) == 20) {
                    g_real_sendto = (FN_SENDTO)iat[i].u1.Function;
                    g_sendto_iat = (DWORD)(BYTE*)&iat[i].u1.Function;
                    DWORD old = 0;
                    if (VirtualProtect((void*)g_sendto_iat, sizeof(DWORD), PAGE_READWRITE, &old)) {
                        *(FN_SENDTO*)g_sendto_iat = HookedSendto;
                        VirtualProtect((void*)g_sendto_iat, sizeof(DWORD), old, &old);
                        SxLog("sendto IAT hooked by ordinal iat=0x%lX real=0x%p", g_sendto_iat, g_real_sendto);
                    }
                    return;
                }
                continue;
            }
            const char* name = (const char*)(base + oft[i].u1.AddressOfData + 2);
            if (i < 3) SxLog("sendto hook: name[%d]=%s",i,name);
            if (strcmp(name, "sendto") == 0) {
                g_real_sendto = (FN_SENDTO)iat[i].u1.Function;
                g_sendto_iat = (DWORD)(BYTE*)&iat[i].u1.Function;
                DWORD old = 0;
                if (VirtualProtect((void*)g_sendto_iat, sizeof(DWORD), PAGE_READWRITE, &old)) {
                    *(FN_SENDTO*)g_sendto_iat = HookedSendto;
                    VirtualProtect((void*)g_sendto_iat, sizeof(DWORD), old, &old);
                    SxLog("sendto IAT hooked iat=0x%lX real=0x%p", g_sendto_iat, g_real_sendto);
                }
                return;
            }
        }
    }
}

#pragma pack(push,1)
struct FrameHeader {
    char magic[4];
    uint32_t frame_id;
    uint16_t chunk_index;
    uint16_t chunk_count;
    uint32_t total_len;
    uint16_t width;
    uint16_t height;
};
#pragma pack(pop)

static DWORD WINAPI CaptureThread(LPVOID)
{
    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, CAP_W, CAP_H);
    HGDIOBJ old = SelectObject(mem, bmp);
    BITMAPINFO bi; ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = CAP_W;
    bi.bmiHeader.biHeight = -CAP_H;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;
    unsigned char* pixels = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, CAP_W*CAP_H*3);
    unsigned char* packet = (unsigned char*)HeapAlloc(GetProcessHeap(), 0, sizeof(FrameHeader)+CHUNK);
    char port_buf[16] = {0};
    if (GetEnvironmentVariableA("SCREENX_UDP_PORT", port_buf, sizeof(port_buf)) > 0) {
        g_udp_port = atoi(port_buf);
        if (g_udp_port <= 0 || g_udp_port > 65535) g_udp_port = 5501;
    }
    char disable_buf[8] = {0};
    if (GetEnvironmentVariableA("SCREENX_DISABLE_DIRECT_UDP", disable_buf, sizeof(disable_buf)) > 0 && disable_buf[0]=='1') {
        g_direct_udp = 0;
    }
    SxLog("capture thread started screen=%dx%d udp_port=%d", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), g_udp_port);

    while (InterlockedCompareExchange(&g_running,1,1)==1) {
        StretchBlt(mem,0,0,CAP_W,CAP_H,screen,0,0,
                   GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN),SRCCOPY);
        int got = GetDIBits(mem,bmp,0,CAP_H,pixels,&bi,DIB_RGB_COLORS);
        if (got == CAP_H) {
            DWORD fid = InterlockedIncrement((LONG*)&g_frame_id);
            uint32_t total = CAP_W*CAP_H*3;
            uint16_t count = (uint16_t)((total + CHUNK - 1)/CHUNK);
            for (uint16_t i=0;i<count && InterlockedCompareExchange(&g_running,1,1)==1;i++) {
                uint32_t off = (uint32_t)i*CHUNK;
                uint32_t len = total-off; if (len>CHUNK) len=CHUNK;
                FrameHeader* fh = (FrameHeader*)packet;
                memcpy(fh->magic,"SXR1",4);
                fh->frame_id=fid; fh->chunk_index=i; fh->chunk_count=count;
                fh->total_len=total; fh->width=CAP_W; fh->height=CAP_H;
                memcpy(packet+sizeof(FrameHeader), pixels+off, len);
                if (g_transport) {
                    static int transport_logs = 0;
                    if (transport_logs++ < 3) SxLog("transport send len=%d", sizeof(FrameHeader)+(int)len);
                    g_transport(packet, sizeof(FrameHeader)+(int)len, g_transport_ctx);
                    if (transport_logs <= 3) SxLog("transport returned");
                }
                if (g_direct_udp && g_sock != INVALID_SOCKET) {
                    SOCKADDR_IN to; ZeroMemory(&to,sizeof(to)); to.sin_family=AF_INET;
                    to.sin_addr.s_addr=inet_addr("127.0.0.1"); to.sin_port=htons((u_short)g_udp_port);
                    sendto(g_sock,(char*)packet,sizeof(FrameHeader)+len,0,(SOCKADDR*)&to,sizeof(to));
                }
            }
        }
        Sleep(100);
    }
    SxLog("capture thread stopped");
    HeapFree(GetProcessHeap(),0,packet); HeapFree(GetProcessHeap(),0,pixels);
    SelectObject(mem,old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(NULL,screen);
    return 0;
}

static LRESULT CALLBACK VideoWndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        if (InterlockedCompareExchange(&g_video_has,1,1)==1) {
            RECT rc; GetClientRect(h, &rc);
            BITMAPINFO bi; ZeroMemory(&bi, sizeof(bi));
            bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth = CAP_W;
            bi.bmiHeader.biHeight = -CAP_H;
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 24;
            bi.bmiHeader.biCompression = BI_RGB;
            EnterCriticalSection(&g_video_cs);
            StretchDIBits(dc,0,0,rc.right,rc.bottom,0,0,CAP_W,CAP_H,g_video_frame,&bi,DIB_RGB_COLORS,SRCCOPY);
            LeaveCriticalSection(&g_video_cs);
        }
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h,msg,wp,lp);
}

static void CreateVideoWindowOnThread(HWND owner)
{
    if (!owner || !IsWindow(owner)) return;
    if (g_video_hwnd && IsWindow(g_video_hwnd) && GetParent(g_video_hwnd)==owner) {
        RECT rc; GetClientRect(owner,&rc);
        SetWindowPos(g_video_hwnd,HWND_TOP,0,0,rc.right,rc.bottom,SWP_SHOWWINDOW);
        return;
    }
    if (g_video_hwnd && IsWindow(g_video_hwnd)) DestroyWindow(g_video_hwnd);
    WNDCLASSA wc; ZeroMemory(&wc,sizeof(wc));
    wc.lpfnWndProc = VideoWndProc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "LanCltVideoWindow";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassA(&wc);
    RECT rc; GetClientRect(owner,&rc);
    g_video_hwnd = CreateWindowExA(0,"LanCltVideoWindow","",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,
                                    0,0,rc.right,rc.bottom,owner,NULL,wc.hInstance,NULL);
    SetWindowPos(g_video_hwnd,HWND_TOP,0,0,rc.right,rc.bottom,SWP_SHOWWINDOW);
    SxLog("video child created owner=0x%p child=0x%p size=%dx%d",owner,g_video_hwnd,rc.right,rc.bottom);
}

static DWORD WINAPI VideoUIThread(LPVOID param)
{
    CreateVideoWindowOnThread((HWND)param);
    MSG msg;
    while (GetMessageA(&msg,NULL,0,0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}

static void EnsureVideoWindow(HWND owner)
{
    if (!owner || !IsWindow(owner)) return;
    if (g_video_hwnd && IsWindow(g_video_hwnd) && GetParent(g_video_hwnd)==owner) {
        RECT rc; GetClientRect(owner,&rc);
        SetWindowPos(g_video_hwnd,HWND_TOP,0,0,rc.right,rc.bottom,SWP_SHOWWINDOW);
        return;
    }
    if (!g_video_ui_thread) {
        g_video_ui_thread = CreateThread(NULL,0,VideoUIThread,owner,0,NULL);
    }
}

static void DrawReceivedFrame(const unsigned char* bgr, int w, int h)
{
    if (!g_owner || !IsWindow(g_owner)) return;
    EnsureVideoWindow(g_owner);
    if (!g_video_hwnd) return;
    EnterCriticalSection(&g_video_cs);
    memcpy(g_video_frame,bgr,CAP_W*CAP_H*3);
    InterlockedExchange(&g_video_has,1);
    LeaveCriticalSection(&g_video_cs);
    RECT rc; GetClientRect(g_owner,&rc);
    SetWindowPos(g_video_hwnd,HWND_TOP,0,0,rc.right,rc.bottom,SWP_SHOWWINDOW);
    InvalidateRect(g_video_hwnd,NULL,FALSE);
}

static void ProcessReceivedPacket(const unsigned char* packet, int n)
{
    static unsigned char chunk_data[4][CHUNK];
    static unsigned char frame[CAP_W*CAP_H*3];
    static int chunk_got[4] = {0,0,0,0};
    static DWORD current_id = 0xFFFFFFFF;
    static int count = 0, total = 0, width = 0, height = 0;
    if (n < (int)sizeof(FrameHeader)) return;
    FrameHeader* fh=(FrameHeader*)packet;
    if (memcmp(fh->magic,"SXR1",4)!=0) return;
    if (fh->chunk_index >= fh->chunk_count || fh->chunk_count > 4) return;
    if (fh->frame_id != current_id) {
        current_id=fh->frame_id; count=fh->chunk_count; total=fh->total_len;
        width=fh->width; height=fh->height;
        ZeroMemory(chunk_got,sizeof(chunk_got));
        if (total > CAP_W*CAP_H*3 || width != CAP_W || height != CAP_H) return;
    }
    int len=n-sizeof(FrameHeader);
    if (len > CHUNK) return;
    memcpy(chunk_data[fh->chunk_index],packet+sizeof(FrameHeader),len);
    chunk_got[fh->chunk_index]=len;
    int complete=1; for(int i=0;i<count;i++) if(!chunk_got[i]) complete=0;
    if (complete) {
        int off=0; for(int i=0;i<count;i++){ memcpy(frame+off,chunk_data[i],chunk_got[i]); off+=chunk_got[i]; }
        if (off==total) {
            static int draw_logs = 0;
            if (draw_logs++ < 3) SxLog("draw received frame id=%lu size=%dx%d",current_id,width,height);
            DrawReceivedFrame(frame,width,height);
        }
        current_id=0xFFFFFFFF;
    }
}

static DWORD WINAPI ReceiveThread(LPVOID)
{
    int port = 5500;
    char port_buf[16] = {0};
    if (GetEnvironmentVariableA("SCREENX_RECV_PORT", port_buf, sizeof(port_buf)) > 0) {
        port = atoi(port_buf);
        if (port <= 0 || port > 65535) port = 5500;
    }
    SOCKET s = socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if (s == INVALID_SOCKET) { SxLog("receive socket failed"); return 0; }
    BOOL yes=TRUE; setsockopt(s,SOL_SOCKET,SO_REUSEADDR,(char*)&yes,sizeof(yes));
    GetEnvironmentVariableA("SCREENX_RECV_HOST", g_recv_host, sizeof(g_recv_host));
    SOCKADDR_IN a; ZeroMemory(&a,sizeof(a)); a.sin_family=AF_INET;
    a.sin_addr.s_addr=inet_addr(g_recv_host); a.sin_port=htons((u_short)port);
    if (bind(s,(SOCKADDR*)&a,sizeof(a)) == SOCKET_ERROR) {
        SxLog("receive bind %d failed %d",port,WSAGetLastError()); closesocket(s); return 0;
    }
    g_recv_sock=s;
    DWORD to=200; setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(char*)&to,sizeof(to));
    SxLog("receive thread started port=%d owner=0x%p",port,g_owner);

    while (InterlockedCompareExchange(&g_recv_running,1,1)==1) {
        unsigned char packet[sizeof(FrameHeader)+CHUNK];
        SOCKADDR_IN from; int flen=sizeof(from);
        int n=recvfrom(s,(char*)packet,sizeof(packet),0,(SOCKADDR*)&from,&flen);
        if (n==SOCKET_ERROR) { int e=WSAGetLastError(); if(e==WSAETIMEDOUT) continue; break; }
        ProcessReceivedPacket(packet,n);
    }
    SxLog("receive thread stopped");
    closesocket(s); g_recv_sock=INVALID_SOCKET;
    return 0;
}

static void __cdecl ScreenXReceiveCallback(void* a, void* b, void* c)
{
    static int logs = 0;
    if (logs++ < 3) SxLog("native recv cb a=%p data=%p len=%lu",a,b,(unsigned long)(uintptr_t)c);
    if (b && c) ProcessReceivedPacket((const unsigned char*)b,(int)(uintptr_t)c);
}

extern "C" int __cdecl SX_SendScreen_Stop();
extern "C" int __cdecl SX_Initialize() { SxLog("SX_Initialize"); InstallSendtoHook(); return 1; }
extern "C" int __cdecl SX_Finalize() { SX_SendScreen_Stop(); return 1; }
extern "C" int __cdecl SX_SetCompressorList(void*) { return 1; }
extern "C" int __cdecl SX_SetTransport(TransportTable* table)
{
    if (!table) return 0;
    g_transport = table->send;
    g_transport_ctx = table->context;
    if (g_transport_ctx) *(void**)g_transport_ctx = (void*)&ScreenXReceiveCallback;
    SxLog("SX_SetTransport fn=%p ctx=%p recv_cb=%p", g_transport, g_transport_ctx, (void*)&ScreenXReceiveCallback);
    return 1;
}
extern "C" int __cdecl SX_SetNotifyCallback(void (__cdecl *fn)(int,void*), void* ctx)
{ g_notify=fn; g_notify_ctx=ctx; return 1; }
extern "C" int __cdecl SX_SetCaptureDriverEnable(int) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetBitmapStretchDetectEnable(int, void*) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetBitmapStretchEnable(int) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetBitmapFormat(int) { return 1; }
extern "C" int __cdecl SX_SendScreen_SetCompressorCurrent(int) { return 1; }
extern "C" int __cdecl SX_SendScreen_Start()
{
    SxLog("SX_SendScreen_Start");
    if (InterlockedCompareExchange(&g_running,1,1)==1) return 1;
    WSADATA w; WSAStartup(MAKEWORD(2,2),&w);
    g_sock=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    InterlockedExchange(&g_running,1);
    g_thread=CreateThread(NULL,0,CaptureThread,NULL,0,NULL);
    return g_thread?1:0;
}
extern "C" int __cdecl SX_SendScreen_Stop()
{
    SxLog("SX_SendScreen_Stop");
    InterlockedExchange(&g_running,0);
    if (g_sock!=INVALID_SOCKET) { closesocket(g_sock); g_sock=INVALID_SOCKET; }
    if (g_thread) { WaitForSingleObject(g_thread,2000); CloseHandle(g_thread); g_thread=NULL; }
    return 1;
}
extern "C" int __cdecl SX_SendScreen_PostFull() { return 1; }
extern "C" int __cdecl SX_SendScreen_PostFullXOR() { return 1; }
extern "C" int __cdecl SX_SendPlaying_Start() { return 1; }
extern "C" int __cdecl SX_SendPlaying_Stop() { return 1; }
extern "C" int __cdecl SX_Receive_Start(int index)
{
    SxLog("SX_Receive_Start index=%d",index);
    char native[8] = {0};
    if (GetEnvironmentVariableA("SCREENX_NATIVE_RECV", native, sizeof(native)) > 0 && native[0]=='1') {
        SxLog("native receive mode: direct UDP receiver disabled");
        return 1;
    }
    if (InterlockedCompareExchange(&g_recv_running,1,1)==1) return 1;
    WSADATA w; WSAStartup(MAKEWORD(2,2),&w);
    InterlockedExchange(&g_recv_running,1);
    g_recv_thread=CreateThread(NULL,0,ReceiveThread,NULL,0,NULL);
    return g_recv_thread?1:0;
}
extern "C" int __cdecl SX_Receive_Stop(int index)
{
    SxLog("SX_Receive_Stop index=%d",index);
    InterlockedExchange(&g_recv_running,0);
    if (g_recv_sock!=INVALID_SOCKET) closesocket(g_recv_sock);
    if (g_recv_thread) { WaitForSingleObject(g_recv_thread,2000); CloseHandle(g_recv_thread); g_recv_thread=NULL; }
    return 1;
}
extern "C" int __cdecl SX_Playback_Start() { return 1; }
extern "C" int __cdecl SX_Playback_Stop() { return 1; }
extern "C" int __cdecl SX_Playback_Pause() { return 1; }
extern "C" int __cdecl SX_Playback_DragPlay() { return 1; }
extern "C" int __cdecl SX_RecordOutgoing_Start() { return 1; }
extern "C" int __cdecl SX_RecordOutgoing_Stop() { return 1; }
extern "C" int __cdecl SX_RecordOutgoing_Pause() { return 1; }
extern "C" int __cdecl SX_RecordOutgoing_IsRunning() { return 0; }
extern "C" int __cdecl SX_RecordIngoing_Start() { return 1; }
extern "C" int __cdecl SX_RecordIngoing_Stop() { return 1; }
extern "C" int __cdecl SX_RecordIngoing_Pause() { return 1; }
extern "C" int __cdecl SX_RecordIngoing_IsRunning() { return 0; }
extern "C" int __cdecl SX_Render_SetOwner(LONG a, HWND b)
{
    HWND h = IsWindow((HWND)a) ? (HWND)a : (IsWindow(b) ? b : g_owner);
    if (h) g_owner=h;
    EnsureVideoWindow(g_owner);
    SxLog("SX_Render_SetOwner a=0x%lX b=0x%p selected=0x%p",a,b,g_owner);
    return 1;
}
extern "C" int __cdecl SX_Render_SetVisible(int a, int b)
{
    int v = (a == -3) ? b : ((a == 0 && b == 1) ? 1 : a);
    SxLog("SX_Render_SetVisible a=%d b=%d use=%d",a,b,v);
    if(g_owner&&IsWindow(g_owner)) ShowWindow(g_owner,v?SW_SHOW:SW_HIDE);
    return 1;
}
extern "C" int __cdecl SX_Render_SetFullScreen(int) { return 1; }
extern "C" int __cdecl SX_Render_SetCursorShow(int) { return 1; }
extern "C" int __cdecl SX_Render_SetSourcePosition(RECT*) { return 1; }
extern "C" int __cdecl SX_Render_SetTargetPosition(RECT*) { return 1; }
extern "C" int __cdecl SX_Render_SetStretchMode(int) { return 1; }
extern "C" int __cdecl SX_Render_GetSourceScreenSize(int* w,int* h)
{ if(w)*w=GetSystemMetrics(SM_CXSCREEN); if(h)*h=GetSystemMetrics(SM_CYSCREEN); return 1; }
extern "C" int __cdecl SX_Render_GetSnapShot(void*,int,int) { return 1; }

BOOL APIENTRY DllMain(HMODULE h,DWORD r,LPVOID)
{
    if (r==DLL_PROCESS_ATTACH) { InitializeCriticalSection(&g_video_cs); DisableThreadLibraryCalls(h); }
    if (r==DLL_PROCESS_DETACH) {
        if (g_running) { InterlockedExchange(&g_running,0); if(g_sock!=INVALID_SOCKET) closesocket(g_sock); }
        if (g_recv_running) { InterlockedExchange(&g_recv_running,0); if(g_recv_sock!=INVALID_SOCKET) closesocket(g_recv_sock); }
        DeleteCriticalSection(&g_video_cs);
    }
    return TRUE;
}
