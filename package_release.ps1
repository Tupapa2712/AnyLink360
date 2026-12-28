# SPDX-License-Identifier: GPL-3.0-or-later
# Empaqueta los artefactos ya compilados de AnyLink 360:
#   - actualiza Apps\AnyLink 360 Manager\default.xex
#   - actualiza el Manager ZIP y el payload del instalador
#   - reconstruye el instalador de PC
#   - genera update_manifest.json, SHA256SUMS.txt, update.txt y el Manager XEX plano con make_update_assets.ps1
#
# Uso (despues de compilar plugins y Manager):
#   powershell -ExecutionPolicy Bypass -File .\package_release.ps1
param(
    [string]$Version = "",
    [string]$BuildId = "",
    [switch]$TestPackage,
    # Todo a esta carpeta (work\ y dist\) sin tocar Apps\, installer\, dist\ ni la raiz.
    [string]$OutDir = "",
    [string]$MinVersion = "4.1.0"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

if (-not $Version) {
    $header = Get-Content (Join-Path $root "src\anylink_ipc.h") -Raw
    if ($header -match 'ANYLINK_RELEASE_VERSION_STR\[\]\s*=\s*"([^"]+)"') {
        $Version = $Matches[1]
    } else {
        throw "No se pudo leer ANYLINK_RELEASE_VERSION_STR"
    }
}
$shortVersion = $Version
if ($Version -match '^(\d+\.\d+)') { $shortVersion = $Matches[1] }

$mgrSrc = Join-Path $root "build\AnyLink360Manager\default.xex"
if (-not (Test-Path -LiteralPath $mgrSrc)) {
    throw "Falta $mgrSrc. Ejecuta manual_build_manager.bat y manager_xex.bat."
}

if ($OutDir) {
    $OutDir = [System.IO.Path]::GetFullPath($OutDir)
    $work = Join-Path $OutDir "work"
    New-Item -ItemType Directory -Path $work -Force | Out-Null
} else {
    $work = $root
    $appsMgr = Join-Path $root "Apps\AnyLink 360 Manager\default.xex"
    New-Item -ItemType Directory -Path (Split-Path -Parent $appsMgr) -Force | Out-Null
    Copy-Item -LiteralPath $mgrSrc -Destination $appsMgr -Force
}

Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Replace-ZipEntry([string]$zipPath,[string]$entryName,[string]$filePath) {
    $zip = [System.IO.Compression.ZipFile]::Open($zipPath, [System.IO.Compression.ZipArchiveMode]::Update)
    try {
        $entry = $zip.GetEntry($entryName)
        if ($entry) { $entry.Delete() }
        $newEntry = $zip.CreateEntry($entryName, [System.IO.Compression.CompressionLevel]::Optimal)
        $in = [System.IO.File]::OpenRead($filePath)
        $out = $newEntry.Open()
        try { $in.CopyTo($out) } finally { $out.Close(); $in.Close() }
    } finally {
        $zip.Dispose()
    }
}

# Los dos ZIP se crean de cero: nada de una version anterior puede quedarse dentro.
$managerZip = Join-Path $work "AnyLink360_Manager_v$shortVersion.zip"
$payload = if ($OutDir) { Join-Path $work "payload.zip" } else { Join-Path $root "installer\payload.zip" }
foreach ($z in @($managerZip, $payload)) { if (Test-Path -LiteralPath $z) { Remove-Item -LiteralPath $z -Force } }
# El del Manager lleva todo para instalar sin red, con el Manager o a mano. Rutas con "/": con "\"
# algunos programas de Mac, Linux y Android no crean las carpetas.
Replace-ZipEntry $managerZip "README_AnyLink360.txt" (Join-Path $root "docs\MANAGER_ZIP_README.txt")
Replace-ZipEntry $managerZip "Apps/AnyLink 360/xw.presets" (Join-Path $root "xw.presets")
Replace-ZipEntry $managerZip "Apps/AnyLink 360/pads.db" (Join-Path $root "pads.db")
Replace-ZipEntry $managerZip "Apps/AnyLink 360 Manager/default.xex" $mgrSrc

Replace-ZipEntry $payload "Apps\AnyLink 360 Manager\default.xex" $mgrSrc
Replace-ZipEntry $payload "Apps\AnyLink 360\xw.presets" (Join-Path $root "xw.presets")
Replace-ZipEntry $payload "Apps\AnyLink 360\pads.db" (Join-Path $root "pads.db")

# Licencias propias y de terceros: viajan con el payload y con el ZIP del Manager
# (ver docs\THIRD_PARTY_NOTICES.txt). Origen en el repo -> ruta dentro de licenses\.
. (Join-Path $root "scripts\pack_lib.ps1")
$licenses = Get-LicenseList
foreach ($pair in $licenses) {
    $licPath = Join-Path $root $pair[0]
    if (-not (Test-Path -LiteralPath $licPath)) { throw "Falta $licPath (licencia)" }
    Replace-ZipEntry $payload ("Apps\AnyLink 360\licenses\" + $pair[1]) $licPath
    Replace-ZipEntry $managerZip ("Apps/AnyLink 360/licenses/" + $pair[1].Replace("\", "/")) $licPath
}

# Sincronizar los firmwares vigentes en el payload (excluye xone_dongle/FW_ACC). Los de
# firmware\wifi van con los demas: el plugin los busca en las dos carpetas.
$fwDir = Join-Path $root "firmware"
if (Test-Path -LiteralPath $fwDir) {
    $fwFiles = @(Get-ChildItem -LiteralPath $fwDir, (Join-Path $fwDir "wifi") -File | Where-Object {
        ($_.Extension -ieq ".bin" -or $_.Extension -ieq ".hcd" -or
         $_.Extension -ieq ".sfi" -or $_.Extension -ieq ".ddc" -or
         $_.Extension -ieq ".bseq") -and
        $_.Name -notmatch '^(xone_dongle|FW_ACC)' -and
        $_.Name -notmatch '\.(bak|tmp)$'
    })
    . (Join-Path $root "scripts\aic_fw.ps1")
    $fwFiles += @(Get-AicFirmware -Root $root)
    foreach ($f in $fwFiles) {
        Replace-ZipEntry $payload ("firmware\" + $f.Name) $f.FullName
        Replace-ZipEntry $managerZip ("Apps/AnyLink 360/firmware/" + $f.Name) $f.FullName
    }
}

# Assets HD v5.0 (Aurora + nxeart) tambien dentro del payload y del ZIP del Manager
$assetNames = @("GCFFFF3601.asset", "BKFFFF3601.asset", "GLFFFF3601.asset", "SSFFFF3601.asset")   # SS es opcional
foreach ($fn in $assetNames) {
    $assetPath = Join-Path $root "aurora_assets\$fn"
    if (Test-Path -LiteralPath $assetPath) {
        $entry = "Apps\AnyLink 360 Manager\aurora_assets\$fn"
        Replace-ZipEntry $payload $entry $assetPath
        Replace-ZipEntry $managerZip $entry.Replace("\", "/") $assetPath
    }
}
$nxeartPath = Join-Path $root "aurora_assets\nxeart"
if (Test-Path -LiteralPath $nxeartPath) {
    Replace-ZipEntry $payload "Apps\AnyLink 360 Manager\nxeart" $nxeartPath
    Replace-ZipEntry $managerZip "Apps/AnyLink 360 Manager/nxeart" $nxeartPath
}
$rghBuild = Join-Path $root "build\AnyLink360_RGH.xex"
$xeBuild  = Join-Path $root "build\AnyLink360_XeUnshackle.xex"
$ppBuild  = Join-Path $root "build\AnyLink360_PeerPressure.xex"
Replace-ZipEntry $payload "AnyLink360_RGH.xex" $rghBuild
Replace-ZipEntry $payload "AnyLink360_XeUnshackle.xex" $xeBuild
Replace-ZipEntry $payload "AnyLink360_PeerPressure.xex" $ppBuild
# Junto al Manager: ahi los busca primero la instalacion con archivos locales.
foreach ($x in @($rghBuild, $xeBuild, $ppBuild)) {
    Replace-ZipEntry $managerZip ("Apps/AnyLink 360 Manager/" + (Split-Path -Leaf $x)) $x
}

$publish = if ($OutDir) { Join-Path $work "publish" } else { Join-Path $root "installer\publish" }
$extra = @()
if ($OutDir) { $extra = @("-p:PayloadZip=$payload", "-p:BaseIntermediateOutputPath=$work\obj/", "-p:OutputPath=$work\bin/") }
Push-Location (Join-Path $root "installer")
try {
    if (Test-Path -LiteralPath $publish) { Remove-Item -LiteralPath $publish -Recurse -Force }
    & dotnet publish -c Release -r win-x64 --self-contained true `
        -p:PublishSingleFile=true `
        -p:EnableCompressionInSingleFile=true `
        -p:IncludeNativeLibrariesForSelfExtract=true `
        -p:IncludeAllContentForSelfExtract=true `
        @extra `
        -o $publish
    if ($LASTEXITCODE -ne 0) { throw "dotnet publish fallo" }
} finally {
    Pop-Location
}

$publishedInstaller = Join-Path $publish "AnyLink360_Installer.exe"
if (-not $OutDir) {
    $rootInstaller = Join-Path $root "AnyLink360_Installer.exe"
    try {
        Copy-Item -LiteralPath $publishedInstaller -Destination $rootInstaller -Force -ErrorAction Stop
    } catch {
        $stamp = Get-Date -Format "yyyyMMdd_HHmmss"
        $backup = Join-Path $root ("AnyLink360_Installer.exe.bak_" + $stamp)
        Move-Item -LiteralPath $rootInstaller -Destination $backup -Force
        Copy-Item -LiteralPath $publishedInstaller -Destination $rootInstaller -Force
    }
}

$updArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", (Join-Path $root "make_update_assets.ps1"), "-Version", $Version, "-MinVersion", $MinVersion)
if ($OutDir) { $updArgs += @("-OutDir", (Join-Path $OutDir "dist"), "-WorkDir", $work) }
if ($BuildId) { $updArgs += @("-BuildId", $BuildId) }
if ($TestPackage) { $updArgs += "-TestPackage" }
& powershell @updArgs
if ($LASTEXITCODE -ne 0) { throw "make_update_assets.ps1 fallo" }

if ($OutDir) {
    Write-Host "Paquete v$Version de prueba en $OutDir\dist (el repositorio no se ha tocado)"
} elseif ($TestPackage) {
    $effBid = $BuildId
    if (-not $effBid) {
        $bidRaw = Get-Content -LiteralPath (Join-Path $root "src\build_id.h") -Raw
        if ($bidRaw -match 'ANYLINK_BUILD_ID\s+"([^"]+)"') { $effBid = $Matches[1] }
    }
    Write-Host "Paquete de prueba v$Version-$effBid empaquetado en $root\dist\v$Version-$effBid (dist\v$Version intacto)"
} else {
    Write-Host "Release v$Version empaquetado en $root\dist\v$Version"
}
