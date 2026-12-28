# SPDX-License-Identifier: GPL-3.0-or-later
# Comprueba que un plugin cabe entre su base (0x91D00000) y xbdm.xex
# (0x91F00000): sin ese hueco la consola no lo carga junto al depurador.
# Uso: powershell -File scripts\check_image_size.ps1 build\AnyLink360.xex
param([Parameter(Mandatory = $true)][string]$Xex)
$ErrorActionPreference = "Stop"
$base = [uint32]2446327808     # 0x91D00000
$limit = [uint32]0x200000
$low = 32768       # con menos, el siguiente cambio puede no caber: avisa, no falla

$b = [System.IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Xex).ProviderPath)
function Get-U32([uint32]$o) {
    return ([uint32]$b[$o] * 16777216) + ([uint32]$b[$o + 1] * 65536) + ([uint32]$b[$o + 2] * 256) + $b[$o + 3]
}
if ([System.Text.Encoding]::ASCII.GetString($b, 0, 4) -ne "XEX2") { Write-Host "IMAGE_FAIL: no es un XEX2"; exit 1 }
$size = Get-U32 ((Get-U32 16) + 4)
$load = [uint32]0
for ($i = 0; $i -lt (Get-U32 20); ++$i) {
    if ((Get-U32 (24 + 8 * $i)) -eq 0x10201) { $load = Get-U32 (28 + 8 * $i) }
}
$text = "imagen 0x{0:X} en 0x{1:X8}, margen {2} bytes" -f $size, $load, ([int64]$limit - $size)
if ($load -ne $base -or $size -ge $limit) { Write-Host "IMAGE_FAIL: $text"; exit 1 }
Write-Host "IMAGE_OK: $text"
if (([int64]$limit - $size) -lt $low) { Write-Host "IMAGE_LOW: quedan menos de $low bytes; ver docs\extra\MEMORIA.md" }
exit 0
