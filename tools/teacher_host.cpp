#include <windows.h>
#include <stdio.h>
typedef int (__cdecl *Fn)();
int main()
{
    HMODULE h = LoadLibraryA("ScreenX.dll");
    if (!h) { printf("LoadLibrary ScreenX failed %lu\n", GetLastError()); return 1; }
    Fn init = (Fn)GetProcAddress(h, "SX_Initialize");
    Fn start = (Fn)GetProcAddress(h, "SX_SendScreen_Start");
    Fn stop = (Fn)GetProcAddress(h, "SX_SendScreen_Stop");
    if (!init || !start || !stop) { printf("GetProcAddress failed\n"); return 2; }
    printf("init=%d\n", init());
    printf("start=%d\n", start());
    Sleep(120000);
    printf("stop=%d\n", stop());
    return 0;
}
