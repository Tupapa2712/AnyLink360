# SPDX-License-Identifier: GPL-3.0-or-later
# El pack de firmware lleva los nueve archivos del AIC8800D80 con su SHA-256, se niega a
# generarse sin ellos, y el plugin busca en la carpeta donde se instalan.
param([string]$Work)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
if (-not $Work) { $Work = Join-Path $root "build\host_msvc\fw_pack_aic" }
$ok = 0; $bad = 0
function Assert-That([bool]$cond, [string]$what) {
    if ($cond) { $script:ok++ } else { $script:bad++; Write-Output "FAIL: $what" }
}
function Invoke-Pack([string]$out, [string]$aic) {
    try {
        $null = & (Join-Path $root "make_firmware_pack.ps1") -OutDir $out -AicDir $aic *>&1
        return ""
    } catch { return "$_" }
    finally { Set-Location $root }
}

$real = Join-Path $root "firmware\aic8800"
$empty = Join-Path $Work "vacia"; $wrong = Join-Path $Work "mala"; $out = Join-Path $Work "pack"
foreach ($d in $empty, $wrong, $out) { New-Item -ItemType Directory -Force -Path $d | Out-Null }
$list = @(Get-Content (Join-Path $root "scripts\aic8800_fw.sha256") | Where-Object { $_ -notmatch '^\s*(#|$)' } |
    ForEach-Object { $p = $_ -split '\s+'; @{ sha = $p[0]; size = [long]$p[1]; name = $p[2] } })
Assert-That ($list.Count -eq 9) "la lista tiene nueve archivos"

Assert-That ((Invoke-Pack $out $empty) -match "Falta el firmware AIC8800") "sin archivos: error claro"
foreach ($e in $list) { Set-Content -LiteralPath (Join-Path $wrong $e.name) -Value "no" }
Assert-That ((Invoke-Pack $out $wrong) -match "no coincide") "archivo distinto: error claro"
Assert-That ((Invoke-Pack $out $real) -eq "") "con los de firmware\aic8800 se genera"

$pack = Join-Path $out "AnyLink360_firmware.pack"
$found = @{}
if (Test-Path -LiteralPath $pack) {
    $r = New-Object System.IO.BinaryReader([System.IO.File]::OpenRead($pack))
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $null = $r.ReadBytes(12)
        $count = $r.ReadUInt32()
        for ($i = 0; $i -lt $count; $i++) {
            $name = [System.Text.Encoding]::ASCII.GetString($r.ReadBytes($r.ReadUInt16()))
            $data = $r.ReadBytes($r.ReadUInt32())
            $found[$name] = ([BitConverter]::ToString($sha.ComputeHash($data)) -replace '-', '').ToLowerInvariant()
        }
    } finally { $r.Close() }
}
foreach ($e in $list) { Assert-That ($found[$e.name] -eq $e.sha) "el pack lleva $($e.name)" }

# Nombres sueltos en el pack: el Manager y el instalador los dejan en Apps\AnyLink 360\firmware.
$code = Get-Content -Raw (Join-Path $root "src\bt_chipset_aic.cpp")
foreach ($drive in "Usb:", "Usb1:", "Usb2:", "Usb3:", "Hdd:") {
    Assert-That ($code.Contains('"' + $drive + '\\Apps\\AnyLink 360\\firmware"')) "el plugin busca en $drive Apps"
}
$tracked = @(git -C $root ls-files | Where-Object { $_ -match '(?i)(fmacfw|fw_patch|fw_adid)[^/]*\.bin$' })
Assert-That ($tracked.Count -eq 0) "ningun firmware AIC en git"

Write-Output "test_fw_pack_aic: $ok ok, $bad fallos"
exit ([int]($bad -ne 0))
