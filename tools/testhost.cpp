// 32 位测试宿主：验证 SimCom.dll 能加载且导出可用
#include <windows.h>
#include <stdio.h>

typedef int  (__cdecl *PFN_SimInit)(void);
typedef int  (__cdecl *PFN_GetNetCard)(BYTE*);
typedef int  (__cdecl *PFN_GetCompName)(LPSTR, DWORD);
typedef int  (__cdecl *PFN_RegReadDWORD)(HKEY, LPCSTR, LPCSTR, DWORD*);
typedef int  (__cdecl *PFN_RegReadString)(HKEY, LPCSTR, LPCSTR, LPSTR, DWORD);

int main()
{
    printf("=== SimCom.dll loader test (x86) ===\n");
    HMODULE h = LoadLibraryA("SimCom.dll");
    if (!h) {
        printf("LoadLibrary FAILED err=%lu\n", GetLastError());
        return 1;
    }
    printf("LoadLibrary OK  h=0x%p\n", h);

    PFN_SimInit      pInit = (PFN_SimInit)GetProcAddress(h, "SimInitInstance");
    PFN_GetNetCard   pNic  = (PFN_GetNetCard)GetProcAddress(h, "SimGetNetCard");
    PFN_GetCompName  pName = (PFN_GetCompName)GetProcAddress(h, "SimGetCompName");
    PFN_RegReadDWORD pDwd  = (PFN_RegReadDWORD)GetProcAddress(h, "RegReadDWORD");
    PFN_RegReadString pStr = (PFN_RegReadString)GetProcAddress(h, "RegReadString");

    printf("symbols: Init=%p Nic=%p Name=%p Dw=%p Str=%p\n", pInit, pNic, pName, pDwd, pStr);

    if (pInit)  printf("SimInitInstance() = %d\n", pInit());
    if (pName) { char b[260] = {0}; int r = pName(b, sizeof(b)); printf("SimGetCompName() = %d \"%s\"\n", r, b); }
    if (pNic) {
        int n = pNic(NULL);
        printf("SimGetNetCard(NULL) = %d (count)\n", n);
        if (n > 0) {
            BYTE* buf = (BYTE*)calloc(n, 6);
            int m = pNic(buf);
            printf("SimGetNetCard(buf) = %d\n", m);
            for (int i = 0; i < n && i < 4; i++) {
                DWORD ip; memcpy(&ip, buf + i * 6, 4);
                BYTE* p = (BYTE*)&ip;
                printf("  nic[%d] = %u.%u.%u.%u\n", i, p[0], p[1], p[2], p[3]);
            }
            free(buf);
        }
    }
    if (pDwd) {
        DWORD v = 0;
        int r = pDwd(HKEY_LOCAL_MACHINE, "SOFTWARE\\GoldenSoft\\LanStar 2000 VC\\Client", "TeacherIP", &v);
        printf("RegReadDWORD(TeacherIP) = %d val=0x%08X\n", r, v);
    }
    if (pStr) {
        char b[260] = {0};
        int r = pStr(HKEY_LOCAL_MACHINE, "SOFTWARE\\GoldenSoft\\LanStar Settings", "HostIP", b, sizeof(b));
        printf("RegReadString(HostIP) = %d \"%s\"\n", r, b);
    }

    // 测试 CSimSend / CSimListen
    printf("\n--- C++ interfaces ---\n");
    typedef void* (__thiscall *PFN_ctor)(void*);
    typedef int   (__thiscall *PFN_InitSend)(void*, void*);

    // 手工构造 tagParamSend {size=0x18, localIP}
    struct { DWORD size, r1, ip, r2, r3, r4; } ps;
    memset(&ps, 0, sizeof(ps));
    ps.size = sizeof(ps);
    ps.ip = inet_addr("127.0.0.1");

    BYTE sendObj[256]; memset(sendObj, 0, sizeof(sendObj));
    PFN_ctor pCtorSend = (PFN_ctor)GetProcAddress(h, "??0CSimSend@@QAE@XZ");
    PFN_InitSend pInitSend = (PFN_InitSend)GetProcAddress(h, "?InitInstance@CSimSend@@QAEHPAUtagParamSend@@@Z");
    printf("ctor=%p InitInstance=%p\n", pCtorSend, pInitSend);
    if (pCtorSend && pInitSend) {
        pCtorSend(sendObj);
        int r = pInitSend(sendObj, &ps);
        printf("CSimSend::InitInstance = %d\n", r);
    }

    // tagParamListen {size=0x2C, type, group, localIP, port, hWnd, cb}
    struct { DWORD size, type, group, ip, port, hwnd, cb, r[4]; } pl;
    memset(&pl, 0, sizeof(pl));
    pl.size = sizeof(pl);
    pl.type = 1;
    pl.ip = inet_addr("127.0.0.1");
    pl.port = 5040;

    BYTE lisObj[256]; memset(lisObj, 0, sizeof(lisObj));
    PFN_ctor pCtorLis = (PFN_ctor)GetProcAddress(h, "??0CSimListen@@QAE@XZ");
    PFN_InitSend pInitLis = (PFN_InitSend)GetProcAddress(h, "?InitInstance@CSimListen@@QAEHPAUtagParamListen@@@Z");
    printf("ctor=%p InitInstance=%p\n", pCtorLis, pInitLis);
    if (pCtorLis && pInitLis) {
        pCtorLis(lisObj);
        int r = pInitLis(lisObj, &pl);
        printf("CSimListen::InitInstance(port=5040) = %d\n", r);
    }

    printf("\n>>> keep alive 4s, log should appear\n");
    Sleep(4000);

    FreeLibrary(h);
    printf("done\n");
    return 0;
}
