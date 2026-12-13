// LspCtrl.dll  —  LSP control stub (Layered Service Provider hook module)
// LanClt.exe imports exactly one symbol: LSPCtrl
// Real DLL is lost; this stub reports success so the client continues booting.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

extern "C" int __cdecl LSPCtrl(void)
{
    return 1;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID p)
{
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(h);
    return TRUE;
}
