# SPDX-License-Identifier: GPL-3.0-or-later
# Genera los assets del actualizador para un release de AnyLink 360.
# Uso:
#   powershell -ExecutionPolicy Bypass -File .\make_update_assets.ps1
#   powershell -ExecutionPolicy Bypass -File .\make_update_assets.ps1 -Version 4.2.0
#
# Requiere haber compilado antes:
#   build\AnyLink360_RGH.xex
#   build\AnyLink360_XeUnshackle.xex
#   build\AnyLink360_PeerPressure.xex
#   build\AnyLink360Manager\default.xex
param(
    [string]$Version = "",
    [string]$FirmwareVersion = "5.1.0",
    [string]$BuildId = "",
    [switch]$TestPackage,
    # Version mas antigua desde la que se puede actualizar directamente a esta.
    [string]$MinVersion = "4.1.0",
    # Carpeta de salida en vez de dist\; entonces no se copia nada a la raiz.
    [string]$OutDir = "",
    # Con -OutDir: carpeta donde package_release.ps1 dejo el ZIP del Manager y el instalador.
    [string]$WorkDir = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

if (-not $Version) {
    $header = Get-Content (Join-Path $root "src\anylink_ipc.h") -Raw
    if ($header -match 'ANYLINK_RELEASE_VERSION_STR\[\]\s*=\s*"([^"]+)"') {
        $Version = $Matches[1]
    } else {
        throw "No se pudo leer ANYLINK_RELEASE_VERSION_STR de src\anylink_ipc.h"
    }
}

$rghSrc = Join-Path $root "build\AnyLink360_RGH.xex"
$xeSrc  = Join-Path $root "build\AnyLink360_XeUnshackle.xex"
$ppSrc  = Join-Path $root "build\AnyLink360_PeerPressure.xex"
$mgrSrc = Join-Path $root "build\AnyLink360Manager\default.xex"
foreach ($p in @($rghSrc, $xeSrc, $ppSrc, $mgrSrc)) {
    if (-not (Test-Path -LiteralPath $p)) {
        throw "Falta $p. Compila el plugin y el Manager antes de generar los assets."
    }
}

if (-not $BuildId) {
    $bidPath = Join-Path $root "src\build_id.h"
    if (Test-Path -LiteralPath $bidPath) {
        $bidRaw = Get-Content -LiteralPath $bidPath -Raw
        if ($bidRaw -match 'ANYLINK_BUILD_ID\s+"([^"]+)"') {
            $BuildId = $Matches[1]
        }
    }
}
if (-not $BuildId) {
    $stamp = Get-Date -Format "yyyyMMdd-HHmm"
    $BuildId = "$stamp+" + ((Get-FileHash -LiteralPath $rghSrc -Algorithm SHA256).Hash.ToLowerInvariant().Substring(0, 8))
}

$dist = if ($OutDir) {
    [System.IO.Path]::GetFullPath($OutDir)
} elseif ($TestPackage) {
    Join-Path $root ("dist\v" + $Version + "-" + $BuildId)
} else {
    Join-Path $root ("dist\v" + $Version)
}
New-Item -ItemType Directory -Path $dist -Force | Out-Null

$rghName = "AnyLink360_RGH.xex"
$xeName  = "AnyLink360_XeUnshackle.xex"
$ppName  = "AnyLink360_PeerPressure.xex"
$mgrName = "AnyLink360_Manager.xex"

$top = if ($OutDir) { $dist } else { $root }
$rghDst = Join-Path $top $rghName
$xeDst  = Join-Path $top $xeName
$ppDst  = Join-Path $top $ppName
$mgrDst = Join-Path $top $mgrName

Copy-Item -LiteralPath $rghSrc -Destination $rghDst -Force
Copy-Item -LiteralPath $xeSrc  -Destination $xeDst  -Force
Copy-Item -LiteralPath $ppSrc  -Destination $ppDst  -Force
Copy-Item -LiteralPath $mgrSrc -Destination $mgrDst -Force

$shaRgh = (Get-FileHash -LiteralPath $rghDst -Algorithm SHA256).Hash.ToLowerInvariant()
$shaXe  = (Get-FileHash -LiteralPath $xeDst  -Algorithm SHA256).Hash.ToLowerInvariant()
$shaPp  = (Get-FileHash -LiteralPath $ppDst  -Algorithm SHA256).Hash.ToLowerInvariant()
$shaMgr = (Get-FileHash -LiteralPath $mgrDst -Algorithm SHA256).Hash.ToLowerInvariant()

# Generar pack ligero de assets graficos + presets (formato ALFWPACK v1)
# para que el asistente del Manager pueda descargar carátulas, nxeart y xw.presets
# automáticamente incluso si el usuario descargó solo AnyLink360_Manager.xex.
$assetsPackName = "AnyLink360_assets.pack"
$assetsPackPath = Join-Path $dist $assetsPackName
$assetSources = @(
    @{ Name = "GCFFFF3601.asset"; Path = (Join-Path $root "aurora_assets\GCFFFF3601.asset") },
    @{ Name = "BKFFFF3601.asset"; Path = (Join-Path $root "aurora_assets\BKFFFF3601.asset") },
    @{ Name = "GLFFFF3601.asset"; Path = (Join-Path $root "aurora_assets\GLFFFF3601.asset") },
    @{ Name = "nxeart";           Path = (Join-Path $root "aurora_assets\nxeart") },
    @{ Name = "xw.presets";       Path = (Join-Path $root "xw.presets") },
    @{ Name = "pads.db";          Path = (Join-Path $root "pads.db") }
)
# Capturas para Aurora: solo si estan (scripts\activate_dash_art.py).
$shots = Join-Path $root "aurora_assets\SSFFFF3601.asset"
if (Test-Path -LiteralPath $shots) { $assetSources += @{ Name = "SSFFFF3601.asset"; Path = $shots } }

. (Join-Path $root "scripts\pack_lib.ps1")
Write-AlfwPack $assetsPackPath $assetSources
$shaAssets = (Get-FileHash -LiteralPath $assetsPackPath -Algorithm SHA256).Hash.ToLowerInvariant()
$licensesPackName = "AnyLink360_licenses.pack"
Write-AlfwPack (Join-Path $dist $licensesPackName) @(Get-LicenseList | ForEach-Object {
    @{ Name = $_[1].Replace("\", "/"); Path = (Join-Path $root $_[0]) } })

$manifestLines = @(
    "manifest=1"
    "version=$Version"
    "build=$BuildId"
    "rgh=$rghName"
    "xe=$xeName"
    "pp=$ppName"
    "manager=$mgrName"
    "sha256_rgh=$shaRgh"
    "sha256_xe=$shaXe"
    "sha256_pp=$shaPp"
    "sha256_manager=$shaMgr"
)
if ($shaAssets) {
    $manifestLines += "assets=$assetsPackName"
    $manifestLines += "sha256_assets=$shaAssets"
    # CRC32 de la cabecera de pads.db: el Manager solo baja el pack por ella si la suya es otra.
    $padsDb = Join-Path $root "pads.db"
    if (Test-Path -LiteralPath $padsDb) {
        $h = [System.IO.File]::ReadAllBytes($padsDb)
        $manifestLines += ("pads_db={0:x2}{1:x2}{2:x2}{3:x2}" -f $h[8], $h[9], $h[10], $h[11])
    }
}
$manifest = ($manifestLines -join "`r`n") + "`r`n"

# update.txt se genera solo dentro de dist: el de la raiz no se toca.
$manifestDist = Join-Path $dist "update.txt"
[System.IO.File]::WriteAllText($manifestDist, $manifest, [System.Text.Encoding]::ASCII)

$firmwareInfo = & (Join-Path $root "make_firmware_pack.ps1") -FirmwareVersion $FirmwareVersion -OutDir $dist
if (-not $firmwareInfo -or -not (Test-Path -LiteralPath $firmwareInfo.PackPath)) {
    throw "No se pudo generar el firmware pack"
}
if (-not $OutDir) {
    foreach ($f in @($rghDst, $xeDst, $ppDst, $mgrDst)) { Copy-Item -LiteralPath $f -Destination $dist -Force }
}

# Copias adicionales que acompañan al release, sin ser referenciadas por update.txt.
$jtag = Join-Path $top "AnyLink360_RGH_JTAG.xex"
$jtagBuild = Join-Path $root "build\AnyLink360_RGH_JTAG.xex"
if (Test-Path -LiteralPath $jtagBuild) {
    Copy-Item -LiteralPath $jtagBuild -Destination $jtag -Force
}
if (-not $OutDir -and (Test-Path -LiteralPath $jtag)) {
    Copy-Item -LiteralPath $jtag -Destination $dist -Force
}
$shortVersion = $Version
if ($Version -match '^(\d+\.\d+)') { $shortVersion = $Matches[1] }
$stage = if ($OutDir -and $WorkDir) { $WorkDir } else { $root }
$managerZipCandidates = @(
    (Join-Path $stage "AnyLink360_Manager_v$Version.zip"),
    (Join-Path $stage "AnyLink360_Manager_v$shortVersion.zip")
)
foreach ($managerZip in $managerZipCandidates) {
    if (Test-Path -LiteralPath $managerZip) {
        Copy-Item -LiteralPath $managerZip -Destination $dist -Force
        break
    }
}
$installer = Join-Path $root "AnyLink360_Installer.exe"
$installerPublished = if ($OutDir -and $WorkDir) { Join-Path $WorkDir "publish\AnyLink360_Installer.exe" } else { Join-Path $root "installer\publish\AnyLink360_Installer.exe" }
if (Test-Path -LiteralPath $installerPublished) {
    $installer = $installerPublished
}
if (Test-Path -LiteralPath $installer) {
    Copy-Item -LiteralPath $installer -Destination $dist -Force
}

# update_manifest.json: lo que leen el Manager y el instalador desde la 6.0 (src\common\
# update_manifest.h). Los de la 5.3 siguen leyendo update.txt y firmware.txt, que no cambian.
$entries = foreach ($e in @(
    @($rghName, "rgh", "plugin"), @($xeName, "xe", "plugin"), @($ppName, "pp", "plugin"),
    @($mgrName, "all", "manager"), @($firmwareInfo.PackName, "all", "firmware"),
    @($assetsPackName, "all", "assets"), @($licensesPackName, "all", "licenses"))) {
    $path = Join-Path $dist $e[0]
    '    {{"file":"{0}","variant":"{1}","role":"{2}","size":{3},"sha256":"{4}"}}' -f $e[0], $e[1], $e[2],
        (Get-Item -LiteralPath $path).Length, (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
}
$channel = if ($Version.Contains("-")) { "test" } else { "stable" }
$json = "{`n  `"schema`":1,`n  `"version`":`"$Version`",`n  `"build`":`"$BuildId`",`n  `"channel`":`"$channel`",`n  `"min_version`":`"$MinVersion`",`n  `"files`":[`n" +
        ($entries -join ",`n") + "`n  ]`n}`n"
[System.IO.File]::WriteAllText((Join-Path $dist "update_manifest.json"), $json, [System.Text.Encoding]::ASCII)

# Una firma de otra tanda ya no vale: hay que volver a firmar (tools\sign_release.ps1).
$oldSig = Join-Path $dist "SHA256SUMS.sig"
if (Test-Path -LiteralPath $oldSig) { Remove-Item -LiteralPath $oldSig -Force }

$sumFile = Join-Path $dist "SHA256SUMS.txt"
$distFiles = Get-ChildItem -LiteralPath $dist -File | Where-Object { $_.Name -notin @("SHA256SUMS.txt", "SHA256SUMS.sig") } | Sort-Object Name
$sumLines = foreach ($df in $distFiles) {
    $dh = (Get-FileHash -LiteralPath $df.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$dh  $($df.Name)"
}
[System.IO.File]::WriteAllLines($sumFile, $sumLines, (New-Object System.Text.UTF8Encoding($false)))

Write-Host "Update assets generados para v$Version (build=$BuildId)"
Write-Host "  update_manifest.json, SHA256SUMS.txt y update.txt (sin firmar: tools\sign_release.ps1)"
Write-Host "  $rghName  $shaRgh"
Write-Host "  $xeName   $shaXe"
Write-Host "  $ppName   $shaPp"
Write-Host "  $mgrName  $shaMgr"
Write-Host "  firmware.txt + $($firmwareInfo.PackName) ($($firmwareInfo.Files) archivos, $($firmwareInfo.Size) bytes)"
Write-Host "  sha256_pack: $($firmwareInfo.Sha256)"
Write-Host "  dist:               $dist"
