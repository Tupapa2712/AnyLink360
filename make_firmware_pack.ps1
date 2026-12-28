# SPDX-License-Identifier: GPL-3.0-or-later
# Genera el paquete de firmware redistribuible y su manifiesto firmware.txt.
#
# Formato del pack (little-endian):
#   "ALFWPACK" (8 bytes)
#   uint32 formatVersion = 1
#   uint32 fileCount
#   por archivo:
#     uint16 nameLength + name (ASCII, solo nombre base)
#     uint32 dataLength + data
#
# Solo se empaquetan archivos .bin/.hcd redistribuibles de los directorios
# firmware\ y firmware\wifi\ (sin la carpeta en el nombre). Se excluyen los binarios propietarios del Xbox Wireless Adapter
# (02FE/02E6); esos siguen siendo exclusivos del instalador de PC.
param(
    [string]$FirmwareVersion = "5.1.0",
    # Carpeta donde escribir el pack y firmware.txt (por defecto la raiz).
    [string]$OutDir = "",
    # Carpeta del firmware AIC8800D80 (por defecto firmware\aic8800; no esta en git).
    [string]$AicDir = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

if ([string]::IsNullOrWhiteSpace($FirmwareVersion)) {
    throw "FirmwareVersion no puede estar vacia"
}

$fwDir = Join-Path $root "firmware"
if (-not (Test-Path -LiteralPath $fwDir)) {
    throw "Falta el directorio $fwDir"
}

# Excluir explicitamente los firmwares propietarios de Microsoft/Xbox Wireless
# Adapter y cualquier resto temporal/backup. Solo .bin y .hcd redistribuibles.
$files = @(Get-ChildItem -LiteralPath $fwDir, (Join-Path $fwDir "wifi") -File | Where-Object {
    ($_.Extension -ieq ".bin" -or $_.Extension -ieq ".hcd" -or
     $_.Extension -ieq ".sfi" -or $_.Extension -ieq ".ddc" -or
     $_.Extension -ieq ".bseq") -and
    $_.Name -notmatch '^(xone_dongle|FW_ACC)' -and
    $_.Name -notmatch '\.(bak|tmp)$'
})
# El del AIC8800D80 va con los demas; si falta o no coincide, no hay pack.
. (Join-Path $root "scripts\aic_fw.ps1")
$files = @($files + @(Get-AicFirmware -Root $root -Dir $AicDir) | Sort-Object Name)
if ($files.Count -eq 0) {
    throw "No hay firmwares redistribuibles en $fwDir"
}
if ($files.Count -gt 256) {
    throw "Demasiados archivos de firmware: $($files.Count) (maximo 256)"
}

$ms = New-Object System.IO.MemoryStream
$bw = New-Object System.IO.BinaryWriter($ms)
try {
    $bw.Write([byte[]][System.Text.Encoding]::ASCII.GetBytes("ALFWPACK"))
    $bw.Write([uint32]1)
    $bw.Write([uint32]$files.Count)
    foreach ($f in $files) {
        $nameBytes = [System.Text.Encoding]::ASCII.GetBytes($f.Name)
        if ($nameBytes.Length -lt 1 -or $nameBytes.Length -gt 96) {
            throw "Nombre de firmware invalido: $($f.Name)"
        }
        if ($f.Name -match '[\\/:*?"<>|]' -or $f.Name -match '\.\.') {
            throw "Nombre de firmware con caracteres invalidos: $($f.Name)"
        }
        $data = [System.IO.File]::ReadAllBytes($f.FullName)
        if ($data.Length -gt 4MB) {
            throw "Firmware demasiado grande: $($f.Name)"
        }
        $bw.Write([uint16]$nameBytes.Length)
        $bw.Write($nameBytes)
        $bw.Write([uint32]$data.Length)
        $bw.Write($data)
    }
    $bw.Flush()
    $packBytes = $ms.ToArray()
} finally {
    $bw.Dispose()
    $ms.Dispose()
}

$packName = "AnyLink360_firmware.pack"
$manifestName = "firmware.txt"
if (-not $OutDir) { $OutDir = $root }
$packPath = Join-Path $OutDir $packName
$manifestPath = Join-Path $OutDir $manifestName
[System.IO.File]::WriteAllBytes($packPath, $packBytes)

$sha = (Get-FileHash -LiteralPath $packPath -Algorithm SHA256).Hash.ToLowerInvariant()
$size = (Get-Item -LiteralPath $packPath).Length
$manifest = @(
    "manifest=1"
    "version=$FirmwareVersion"
    "pack=$packName"
    "sha256_pack=$sha"
    "size_pack=$size"
    "files=$($files.Count)"
) -join "`r`n"
$manifest += "`r`n"
[System.IO.File]::WriteAllText($manifestPath, $manifest, [System.Text.Encoding]::ASCII)

Write-Host "Firmware pack generado: $packName ($($files.Count) archivos, $size bytes)"
Write-Host "  firmware.txt: $manifestPath"
Write-Host "  sha256_pack:  $sha"

[PSCustomObject]@{
    PackName = $packName
    ManifestName = $manifestName
    PackPath = $packPath
    ManifestPath = $manifestPath
    Sha256 = $sha
    Size = $size
    Files = $files.Count
    Version = $FirmwareVersion
}
