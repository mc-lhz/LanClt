#include <windows.h>
#include <winsock.h>
#include <stdio.h>
#pragma comment(lib, "ws2_32.lib")
typedef int (__cdecl *FnInit)();
typedef int (__cdecl *FnAddr)(unsigned long,unsigned long);
typedef int (__cdecl *FnStart)(int);
int main()
{
    WSADATA w; WSAStartup(MAKEWORD(2,2),&w);
    HMODULE h=LoadLibraryA("LanCap32_orig.dll");
    if(!h){printf("load failed %lu\n",GetLastError());return 1;}
    FnInit init=(FnInit)GetProcAddress(h,"LanInitDriver");
    FnAddr addr=(FnAddr)GetProcAddress(h,"SetBroadcastAddress");
    FnStart start=(FnStart)GetProcAddress(h,"SetScreenBroadcast");
    if(!init||!addr||!start){printf("getproc failed\n");return 2;}
    printf("init=%d\n",init());
    printf("addr=%d\n",addr(inet_addr("127.0.0.1"),5501));
    printf("start=%d\n",start(1));
    Sleep(3600000);
    return 0;
}
