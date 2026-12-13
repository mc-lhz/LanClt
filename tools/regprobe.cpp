// 32-bit probe: reproduce LanCap32's exact RegOpenKeyExA call
#include <windows.h>
#include <stdio.h>

int main(void)
{
    printf("=== 32-bit registry probe (mimics LanCap32::sub_10001230) ===\n\n");

    const char* keys[] = {
        "SOFTWARE\\GoldenSoft\\LanStar Settings",
        "SOFTWARE\\Goldensoft\\LanStar Settings",
        "SOFTWARE\\GoldenSoft\\LanStar 2000 VC\\Client",
        "SOFTWARE\\GoldenSoft\\LanCapture",
        "SOFTWARE\\Goldensoft\\LanCapture",
    };

    for (int i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++) {
        HKEY hk = NULL;
        LONG r = RegOpenKeyExA(HKEY_LOCAL_MACHINE, keys[i], 0, 0xF003F, &hk);
        printf("%-45s KEY_ALL_ACCESS(0xF003F) -> %4ld  %s\n",
               keys[i], r, r == 0 ? "OK" : "FAIL");
        if (r != 0) {
            char msg[512] = {0};
            FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM, NULL, r, 0, msg, sizeof(msg), NULL);
            printf("      %s", msg);
        }
        if (hk) { RegCloseKey(hk); hk = NULL; }

        // also try with 64-bit view flag, in case the app was built to ask for it
        r = RegOpenKeyExA(HKEY_LOCAL_MACHINE, keys[i], 0, 0xF003F | KEY_WOW64_64KEY, &hk);
        if (r != 0) {
            HKEY hk2 = NULL;
            LONG r2 = RegOpenKeyExA(HKEY_LOCAL_MACHINE, keys[i], 0, KEY_READ | KEY_WOW64_64KEY, &hk2);
            printf("      64bit-view READ -> %4ld %s\n", r2, r2 == 0 ? "(key exists in 64-bit view)" : "(absent)");
            if (hk2) RegCloseKey(hk2);
        }
        if (hk) { RegCloseKey(hk); hk = NULL; }
    }

    printf("\n=== who am I ===\n");
    char user[256] = {0}; DWORD n = sizeof(user);
    GetUserNameA(user, &n);
    printf("user = %s\n", user);

    BOOL adm = FALSE;
    PSID sid = NULL;
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &sid)) {
        CheckTokenMembership(NULL, sid, &adm);
        FreeSid(sid);
    }
    printf("elevated = %s\n", adm ? "YES" : "NO");

    printf("\n=== lookup exact path used by 32-bit process ===\n");
    printf("(32-bit process reads HKLM\\SOFTWARE -> redirected to WOW6432Node)\n");
    return 0;
}
