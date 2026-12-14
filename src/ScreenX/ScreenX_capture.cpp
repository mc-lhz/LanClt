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
static void (__cdecl *g_transport)(void*, int, void*) = NULL;
static void* g_transport_ctx = NULL;
static void (__cdecl *g_notify)(int, void*) = NULL;
static void* g_notify_ctx = NULL;

static void SxLog(const char* fmt, ...)
{
    char b[512]; va_list ap; va_start(ap, fmt); _vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    CreateDirectoryA("C:\\temp", NULL);
    HANDLE h = CreateFileA(LOG_PATH, FILE_APPEND_DATA, FILE_SHARE_READ|FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(h,b,(DWORD)strlen(b),&n,NULL); CloseHandle(h); }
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
                if (g_sock != INVALID_SOCKET) {
                    SOCKADDR_IN to; ZeroMemory(&to,sizeof(to)); to.sin_family=AF_INET;
                    to.sin_addr.s_addr=inet_addr("127.0.0.1"); to.sin_port=htons((u_short)g_udp_port);
                    sendto(g_sock,(char*)packet,sizeof(FrameHeader)+len,0,(SOCKADDR*)&to,sizeof(to));
                }
                /* 直接走 UDP 5501；LanCap32 transport 保留接口但不在 mock 链路调用。 */
            }
        }
        Sleep(100);
    }
    SxLog("capture thread stopped");
    HeapFree(GetProcessHeap(),0,packet); HeapFree(GetProcessHeap(),0,pixels);
    SelectObject(mem,old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(NULL,screen);
    return 0;
}

extern "C" int __cdecl SX_SendScreen_Stop();
extern "C" int __cdecl SX_Initialize() { SxLog("SX_Initialize"); return 1; }
extern "C" int __cdecl SX_Finalize() { SX_SendScreen_Stop(); return 1; }
extern "C" int __cdecl SX_SetCompressorList(void*) { return 1; }
extern "C" int __cdecl SX_SetTransport(void (__cdecl *fn)(void*,int,void*), void* ctx)
{ g_transport=fn; g_transport_ctx=ctx; SxLog("SX_SetTransport fn=%p ctx=%p",fn,ctx); return 1; }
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
extern "C" int __cdecl SX_Receive_Start() { return 1; }
extern "C" int __cdecl SX_Receive_Stop() { return 1; }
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
extern "C" int __cdecl SX_Render_SetOwner(HWND) { return 1; }
extern "C" int __cdecl SX_Render_SetVisible(int) { return 1; }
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
    if (r==DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(h);
    if (r==DLL_PROCESS_DETACH && g_running) { InterlockedExchange(&g_running,0); if(g_sock!=INVALID_SOCKET) closesocket(g_sock); }
    return TRUE;
}
