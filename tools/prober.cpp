// 32-bit dependency prober: LoadLibrary each DLL and report exact failure
#include <windows.h>
#include <stdio.h>
#include <string.h>

static const char* ErrName(DWORD e)
{
    switch (e) {
    case 0:    return "OK";
    case 2:    return "FILE_NOT_FOUND";
    case 3:    return "PATH_NOT_FOUND";
    case 126:  return "MOD_NOT_FOUND";
    case 127:  return "PROC_NOT_FOUND";
    case 193:  return "BAD_EXE_FORMAT";
    case 998:  return "NOACCESS";
    case 1114: return "DLL_INIT_FAILED";
    case 1157: return "DLL_NOT_FOUND";
    default:   return "?";
    }
}

int main(int argc, char** argv)
{
    const char* dir = (argc > 1) ? argv[1] : "F:\\Reverse\\reverse\\lanclt";
    SetCurrentDirectoryA(dir);

    // non-system DLLs statically imported by LanClt.exe
    const char* names[] = {
        "LspCtrl.dll",
        "SimCom.dll",
        "SimCom3.dll",
        "gbm.dll",
        "LanSound.dll",
        "Collusion.dll",
        "LanCap32.dll",
        "LanHookEx.dll",
        "ScreenX.dll",
        "LiveSend.dll",
        "LiveRecv.dll",
        "LanComp.dll",
        "DxInfo.dll",
        "IJL15.dll",
    };
    const int n = (int)(sizeof(names) / sizeof(names[0]));

    printf("=== dependency prober (x86)  dir=%s ===\n\n", dir);

    int bad = 0;
    for (int i = 0; i < n; i++) {
        char path[MAX_PATH];
        sprintf_s(path, MAX_PATH, "%s\\%s", dir, names[i]);

        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
            printf("[MISSING ] %-16s\n", names[i]);
            bad++;
            continue;
        }

        HMODULE h1 = LoadLibraryExA(path, NULL, DONT_RESOLVE_DLL_REFERENCES);
        DWORD e1 = h1 ? 0 : GetLastError();

        HMODULE h2 = LoadLibraryExA(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        DWORD e2 = h2 ? 0 : GetLastError();

        printf("[%-7s] %-16s map=%s(%lu)  full=%s(%lu)\n",
               (e1 == 0 && e2 == 0) ? "OK" : "FAIL",
               names[i],
               e1 == 0 ? "ok" : "err", e1,
               e2 == 0 ? "ok" : "err", e2);

        if (e1) printf("           map  : %lu %s\n", e1, ErrName(e1));
        if (e2) { printf("           full : %lu %s\n", e2, ErrName(e2)); bad++; }

        if (h2) FreeLibrary(h2);
        if (h1) FreeLibrary(h1);

        if (h2 && (_stricmp(names[i], "SimCom.dll") == 0)) {
            const char* syms[] = {
                "SimGetNetCard", "SimGetCompName", "RegReadDWORD", "RegReadString",
                "SimGetHostIP", "SimInitInstance", "SimExitInstance",
                "RegWriteDWORD", "RegWriteString",
                "??0CSimSend@@QAE@XZ",
                "?Send@CSimSend@@QAEHPAXKKH@Z",
                "?InitInstance@CSimSend@@QAEHPAUtagParamSend@@@Z",
                "??0CSimListen@@QAE@XZ",
                "?InitInstance@CSimListen@@QAEHPAUtagParamListen@@@Z",
                "?Reset@tagParamListen@@QAEHXZ",
            };
            int miss = 0;
            for (int k = 0; k < (int)(sizeof(syms) / sizeof(syms[0])); k++)
                if (!GetProcAddress(h2, syms[k])) { printf("           missing export: %s\n", syms[k]); miss++; }
            printf("           exports: %s\n", miss ? "INCOMPLETE" : "all present");
        }
    }

    printf("\n=== summary: %d problem item(s) ===\n", bad);
    return bad ? 1 : 0;
}
