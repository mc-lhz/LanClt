// Kill modal dialogs of a target process: SendMessage WM_COMMAND(IDOK) / WM_CLOSE
#include <windows.h>
#include <stdio.h>

static DWORD g_pid = 0;
static int   g_closed = 0;

BOOL CALLBACK EnumProc(HWND h, LPARAM l)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != g_pid) return TRUE;

    char cls[256] = {0}, txt[512] = {0};
    GetClassNameA(h, cls, sizeof(cls));
    GetWindowTextA(h, txt, sizeof(txt));

    // find static text + button
    char body[2048] = {0};
    EnumChildWindows(h, [](HWND ch, LPARAM) -> BOOL {
        char c[256] = {0}, t[1024] = {0};
        GetClassNameA(ch, c, sizeof(c));
        GetWindowTextA(ch, t, sizeof(t));
        if (_stricmp(c, "Static") == 0 && t[0]) {
            // report
            printf("      static: %s\n", t);
        }
        if (_stricmp(c, "Button") == 0 && t[0]) {
            printf("      button: %s\n", t);
            SendMessageA(ch, BM_CLICK, 0, 0);
        }
        return TRUE;
    }, 0);

    printf("[dlg] hwnd=0x%p class=%s title=%s\n", h, cls, txt);
    SendMessageA(h, WM_COMMAND, MAKEWPARAM(IDOK, BN_CLICKED), 0);
    SendMessageA(h, WM_CLOSE, 0, 0);
    g_closed++;
    return TRUE;
}

int main(int argc, char** argv)
{
    if (argc < 2) { printf("usage: dlgkill <pid>\n"); return 1; }
    g_pid = (DWORD)atoi(argv[1]);
    printf("=== killing dialogs of pid %lu ===\n", g_pid);
    for (int i = 0; i < 5; i++) {
        EnumWindows(EnumProc, 0);
        Sleep(400);
    }
    printf("=== closed %d dialog(s) ===\n", g_closed);
    return 0;
}
