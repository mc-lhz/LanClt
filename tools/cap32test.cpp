// Drive LanCap32.dll directly and observe behaviour
#include <windows.h>
#include <stdio.h>

typedef int (__cdecl *PFN_Init)(void);
typedef int (__cdecl *PFN_Close)(void);

int main(int argc, char** argv)
{
    const char* dir = (argc > 1) ? argv[1] : "F:\\Reverse\\reverse\\lanclt";
    SetCurrentDirectoryA(dir);
    SetDllDirectoryA(dir);

    printf("=== LanCap32 driver test  cwd=%s ===\n\n", dir);

    HMODULE h = LoadLibraryA("LanCap32.dll");
    if (!h) {
        printf("LoadLibrary LanCap32 FAILED err=%lu\n", GetLastError());
        return 1;
    }
    printf("LanCap32 loaded\n");

    PFN_Init  pInit  = (PFN_Init)GetProcAddress(h, "LanInitDriver");
    PFN_Close pClose = (PFN_Close)GetProcAddress(h, "LanCloseDriver");
    printf("LanInitDriver=%p  LanCloseDriver=%p\n", pInit, pClose);

    if (pInit) {
        printf("calling LanInitDriver()...\n");
        fflush(stdout);
        int r = pInit();
        printf("LanInitDriver() returned %d\n", r);
    }
    if (pClose) {
        printf("calling LanCloseDriver()...\n");
        int r = pClose();
        printf("LanCloseDriver() returned %d\n", r);
    }
    FreeLibrary(h);
    printf("done\n");
    return 0;
}
