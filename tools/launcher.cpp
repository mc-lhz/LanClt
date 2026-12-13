// 32-bit launcher v2: start LanClt.exe, watch it, LEAVE IT RUNNING.
#include <windows.h>
#include <psapi.h>
#include <stdio.h>
#include <string.h>

#pragma comment(lib, "psapi.lib")

static int CountModules(HANDLE h)
{
    HMODULE mods[512];
    DWORD needed = 0;
    if (!EnumProcessModules(h, mods, sizeof(mods), &needed)) return -1;
    return (int)(needed / sizeof(HMODULE));
}

int main(int argc, char** argv)
{
    const char* exe = (argc > 1) ? argv[1] : "F:\\Reverse\\reverse\\lanclt\\LanClt.exe";
    char workDir[MAX_PATH];
    strcpy_s(workDir, MAX_PATH, exe);
    char* p = strrchr(workDir, '\\');
    if (p) *p = 0;

    printf("=== launch %s\n=== cwd   %s\n\n", exe, workDir);

    STARTUPINFOA si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    char cmd[MAX_PATH + 8];
    sprintf_s(cmd, sizeof(cmd), "\"%s\"", exe);

    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, workDir, &si, &pi)) {
        printf("CreateProcess FAILED err=%lu\n", GetLastError());
        return 1;
    }
    printf("pid=%lu\n", pi.dwProcessId);

    for (int i = 0; i < 12; i++) {
        DWORD wr = WaitForSingleObject(pi.hProcess, 1000);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        int m = CountModules(pi.hProcess);
        printf("[t=%2ds] %s  exit=0x%08X  modules=%d\n",
               i + 1,
               wr == WAIT_OBJECT_0 ? "ENDED " : "ACTIVE",
               code, m);
        if (wr == WAIT_OBJECT_0) {
            if (code == 0xC000007B) printf("      -> STATUS_INVALID_IMAGE_FORMAT\n");
            if (code == 0xC0000135) printf("      -> STATUS_DLL_NOT_FOUND\n");
            if (code == 0xC0000139) printf("      -> STATUS_ENTRYPOINT_NOT_FOUND\n");
            if (code == 0xC0000142) printf("      -> STATUS_DLL_INIT_FAILED\n");
            if (code == 0xC0000005) printf("      -> STATUS_ACCESS_VIOLATION\n");
            break;
        }
    }

    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    if (code == STILL_ACTIVE) {
        printf("\n>>> LanClt is RUNNING (pid=%lu) - leaving it alive\n", pi.dwProcessId);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
