param(
    [string]$OutRoot = 'C:\LanStarExtract',
    [string[]]$SearchRoots = @(
        'C:\Program Files',
        'C:\Program Files (x86)',
        'C:\LanStar',
        'D:\LanStar',
        'E:\LanStar',
        'F:\LanStar'
    )
)

$ErrorActionPreference = 'Stop'
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$out = Join-Path $OutRoot $stamp
New-Item -ItemType Directory -Force -Path $out | Out-Null
Write-Host "[*] output: $out"

$foundDirs = New-Object System.Collections.Generic.HashSet[string]
$needles = @('ScreenX.dll','LanClt.exe','LanTch.exe','Teacher.exe','LanStar.exe')

foreach ($root in $SearchRoots) {
    if (-not (Test-Path -LiteralPath $root)) { continue }
    Write-Host "[*] searching: $root"
    foreach ($name in $needles) {
        Get-ChildItem -LiteralPath $root -Filter $name -File -Recurse -ErrorAction SilentlyContinue |
            ForEach-Object {
                $dir = $_.DirectoryName
                if ($dir) { [void]$foundDirs.Add($dir) }
            }
    }
}

if ($foundDirs.Count -eq 0) {
    Write-Host '[!] no LanStar directories found under default roots.'
    Write-Host '[!] rerun with -SearchRoots "X:\Path\To\LanStar"'
} else {
    $i = 0
    foreach ($dir in $foundDirs) {
        $i++
        $dest = Join-Path $out ("package_{0:D2}" -f $i)
        Write-Host "[*] copying $dir -> $dest"
        Copy-Item -LiteralPath $dir -Destination $dest -Recurse -Force -ErrorAction Continue
    }
}

$regKeys = @(
    'HKLM\SOFTWARE\GoldenSoft',
    'HKLM\SOFTWARE\WOW6432Node\GoldenSoft',
    'HKLM\SOFTWARE\Goldensoft',
    'HKLM\SOFTWARE\WOW6432Node\Goldensoft'
)
$i = 0
foreach ($key in $regKeys) {
    $i++
    $dest = Join-Path $out ("registry_{0:D2}.reg" -f $i)
    Write-Host "[*] exporting $key"
    & reg.exe export $key $dest /y 2>$null
}

Write-Host '[*] collecting services and drivers'
Get-CimInstance Win32_Service -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match 'Lan|Star|Screen|Cap|Gold' -or $_.DisplayName -match 'Lan|Star|Screen|Cap|Gold' } |
    Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $out 'services.csv')

Get-CimInstance Win32_SystemDriver -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match 'Lan|Star|Screen|Cap|Gold' -or $_.DisplayName -match 'Lan|Star|Screen|Cap|Gold' } |
    Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $out 'drivers.csv')

Write-Host '[*] hashing files'
Get-ChildItem -LiteralPath $out -File -Recurse |
    Get-FileHash -Algorithm SHA256 |
    Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $out 'sha256.csv')

$zip = "$out.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
Compress-Archive -Path (Join-Path $out '*') -DestinationPath $zip -ErrorAction Continue
Write-Host "[+] done: $zip"
