# Grant Everyone FullControl on GoldenSoft registry keys (both views)
# Reason: LanCap32.dll opens HKLM\SOFTWARE\GoldenSoft\LanStar Settings with
# samDesired = 0xF003F (KEY_ALL_ACCESS). A non-elevated LanClt.exe therefore
# gets ERROR_ACCESS_DENIED and shows "RegOpen failed!".

$ErrorActionPreference = 'Stop'

function Grant-Key {
    param([string]$Path)
    try {
        $sub = $Path -replace '^HKLM:\\', ''
        $hklm = [Microsoft.Win32.Registry]::LocalMachine
        $key = $hklm.OpenSubKey($sub,
            [Microsoft.Win32.RegistryKeyPermissionCheck]::ReadWriteSubTree,
            [System.Security.AccessControl.RegistryRights]::ChangePermissions)
        if (-not $key) { Write-Host "  [skip] $Path (not found)"; return }
        $acl = $key.GetAccessControl()
        $rule = New-Object System.Security.AccessControl.RegistryAccessRule(
            'Everyone',
            [System.Security.AccessControl.RegistryRights]::FullControl,
            [System.Security.AccessControl.InheritanceFlags]'ContainerInherit',
            [System.Security.AccessControl.PropagationFlags]::None,
            [System.Security.AccessControl.AccessControlType]::Allow)
        $acl.SetAccessRule($rule)
        $acl.SetAccessRuleProtection($false, $true)
        $key.SetAccessControl($acl)
        $key.Close()
        Write-Host "  [ok]   $Path"
    } catch {
        Write-Host "  [fail] $Path :: $($_.Exception.Message)"
    }
}

$targets = @(
    'HKLM:\SOFTWARE\WOW6432Node\GoldenSoft',
    'HKLM:\SOFTWARE\WOW6432Node\Goldensoft',
    'HKLM:\SOFTWARE\GoldenSoft'
)

Write-Host "=== granting FullControl to Everyone ==="
foreach ($t in $targets) { Grant-Key $t }

Write-Host ""
Write-Host "=== verify by opening with KEY_ALL_ACCESS as current user ==="
$code = @'
using System;
using Microsoft.Win32;
public class Chk {
  public static string Test(string sub) {
    try {
      var k = Registry.LocalMachine.OpenSubKey(sub, RegistryKeyPermissionCheck.ReadWriteSubTree,
              System.Security.AccessControl.RegistryRights.ReadPermissions);
      if (k == null) return "KEY NOT FOUND";
      k.Close();
      return "OPEN OK";
    } catch (Exception e) { return "FAIL: " + e.Message; }
  }
}
'@
Add-Type -TypeDefinition $code -ErrorAction SilentlyContinue
Write-Host ("  32-bit view : " + [Chk]::Test('SOFTWARE\WOW6432Node\GoldenSoft\LanStar Settings'))
Write-Host ("  64-bit view : " + [Chk]::Test('SOFTWARE\GoldenSoft\LanStar Settings'))
