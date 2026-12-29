# SPDX-License-Identifier: GPL-3.0-or-later
# ============================================================================
#  AnyLink 360 v6.1 - Windows Installer
# ----------------------------------------------------------------------------
#  Installs the AnyLink 360 plugin + Manager onto an Xbox 360 internal HDD,
#  either from a drive mounted on the PC or over FTP.
#
#  AnyLink360_Installer.exe is the recommended way: it keeps a backup, undoes an
#  interrupted installation and can go back. This script has no rollback; it only
#  avoids deleting anything before the new files are in place.
#
#  What it does:
#    1. Picks the right plugin build (RGH/JTAG  vs  ABadAvatar+XeUnshackle).
#    2. Detects a mounted Xbox HDD or connects over FTP.
#    3. Copies the plugin (renamed AnyLink360.xex) to the HDD.
#    4. Copies the Manager app + Aurora cover art.
#    5. Reads/edits DashLaunch launch.ini: finds a free plugin slot and
#       registers AnyLink360.xex.
#    6. Detects conflicting plugins and asks one by one before removing them.
#    7. Optional: checks for a Bluetooth firmware file and warns if the dongle
#       needs it (Realtek RTL8761B/BU).
#
#  Usage (PowerShell):
#    .\AnyLink360_Installer.ps1
#    .\AnyLink360_Installer.ps1 -Drive "F:"
#    .\AnyLink360_Installer.ps1 -FtpHost "192.168.1.50"
# ============================================================================

[CmdletBinding()]
param(
    [string]$Drive = "",       # Xbox HDD mounted on the PC, e.g. "F:" or "F:\"
    [string]$FtpHost = "",     # Xbox FTP address, e.g. "192.168.1.50"
    [string]$FtpUser = "xbox",
    [string]$FtpPass = "xbox",
    [switch]$Force = $false    # Ignora la comprobacion de HDD interno (bajo tu riesgo)
)

$ErrorActionPreference = 'Stop'

# --- Resolve the directory this script lives in (expects plugin files next to it)
$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path

function Write-Step { param([string]$m) Write-Host "  -> $m" -ForegroundColor Cyan }
function Write-Ok   { param([string]$m) Write-Host "  [OK] $m" -ForegroundColor Green }
function Write-Warn { param([string]$m) Write-Host "  [!!] $m" -ForegroundColor Yellow }
function Write-Err  { param([string]$m) Write-Host "  [XX] $m" -ForegroundColor Red }

Write-Host ""
Write-Host "======================================================" -ForegroundColor Magenta
Write-Host "  AnyLink 360 v6.1  -  Windows Installer"             -ForegroundColor Magenta
Write-Host "======================================================" -ForegroundColor Magenta
Write-Host ""

function Test-XboxInternalHdd {
    param([string]$DriveLetter)
    # Devuelve "hdd", "usb-flash", "external" o "unknown".
    try {
        $di = [System.IO.DriveInfo]::new(($DriveLetter.TrimEnd('\') + "\"))
        if ($di.DriveType -eq [System.IO.DriveType]::Removable) { return "usb-flash" }
        try {
            $logical = Get-CimInstance Win32_LogicalDisk -Filter "DeviceID='$($DriveLetter.TrimEnd('\'))'" -ErrorAction Stop
            $part    = Get-CimAssociatedInstance -InputObject $logical -ResultClassName Win32_DiskPartition -ErrorAction Stop
            $disk    = Get-CimAssociatedInstance -InputObject $part -ResultClassName Win32_DiskDrive -ErrorAction Stop
            $media   = [string]$disk.MediaType
            if ($media -match 'External')  { return "external" }
            if ($media -match 'Removable') { return "usb-flash" }
        } catch { }
        return "hdd"
    } catch {
        return "unknown"
    }
}

# ---------------------------------------------------------------------------
# 1. Choose the plugin variant (hack type)
# ---------------------------------------------------------------------------
$variant = ""
if ($Drive -or $FtpHost) {
    # Non-interactive: still need the variant
}
while ($variant -notin @("1","2")) {
    Write-Host "Choose your console type:" -ForegroundColor White
    Write-Host "  1) RGH / JTAG"
    Write-Host "  2) ABadAvatar + XeUnshackle  (or ABadUpdate/BadUpdate)"
    $variant = Read-Host "Enter 1 or 2"
}
$pluginSrc = if ($variant -eq "1") {
    Join-Path $ScriptDir "AnyLink360_RGH.xex"
} else {
    Join-Path $ScriptDir "AnyLink360_XeUnshackle.xex"
}
if (-not (Test-Path $pluginSrc)) { Write-Err "Missing plugin file: $pluginSrc"; exit 1 }

$managerSrc   = Join-Path $ScriptDir "Apps\AnyLink 360 Manager\default.xex"
# Plugin and Manager always go together and from the same build.
if (-not (Test-Path $managerSrc)) { Write-Err "Missing Manager file: $managerSrc. Nothing was changed."; exit 1 }
$latin = [System.Text.Encoding]::GetEncoding(28591)
$build = [regex]::Match($latin.GetString([System.IO.File]::ReadAllBytes($pluginSrc)), 'ANYLINK_BUILD_ID=(\d{8}-\d{4}\+[0-9a-f]{8})').Groups[1].Value
if (-not $build -or $latin.GetString([System.IO.File]::ReadAllBytes($managerSrc)).IndexOf($build, [StringComparison]::Ordinal) -lt 0) {
    Write-Err "Plugin and Manager are from different builds. Nothing was changed."; exit 1
}
$nxeartSrc    = Join-Path $ScriptDir "Apps\AnyLink 360 Manager\nxeart"
if (-not (Test-Path $nxeartSrc)) { $nxeartSrc = Join-Path $ScriptDir "aurora_assets\nxeart" }
$assetDirSrc  = Join-Path $ScriptDir "Apps\AnyLink 360 Manager\aurora_assets"
if (-not (Test-Path $assetDirSrc)) { $assetDirSrc = Join-Path $ScriptDir "aurora_assets" }

# ---------------------------------------------------------------------------
# 2. Determine the destination (mounted drive or FTP)
# ---------------------------------------------------------------------------
$mode = ""   # "drive" or "ftp"
$destRoot = ""

if ($FtpHost) {
    $mode = "ftp"
} elseif ($Drive) {
    $mode = "drive"
    $destRoot = $Drive.TrimEnd('\') + "\"
    if (-not (Test-Path $destRoot)) { Write-Err "Drive not found: $Drive"; exit 1 }
} else {
    Write-Host ""
    Write-Host "How is the Xbox 360 internal HDD connected?" -ForegroundColor White
    Write-Host "  1) Mounted as a drive on this PC (USB/SATA adapter)"
    Write-Host "  2) Over FTP (network)"
    $conn = Read-Host "Enter 1 or 2"
    if ($conn -eq "1") {
        $mode = "drive"
        $Drive = Read-Host "Drive letter of the Xbox HDD (e.g. F:)"
        $destRoot = $Drive.TrimEnd('\') + "\"
        if (-not (Test-Path $destRoot)) { Write-Err "Drive not found: $Drive"; exit 1 }
    } else {
        $mode = "ftp"
        $FtpHost = Read-Host "Xbox IP address (e.g. 192.168.1.50)"
        $FtpUser = Read-Host "FTP username (default: xbox)"
        $FtpPass = Read-Host "FTP password (default: xbox)"
        if (-not $FtpUser) { $FtpUser = "xbox" }
        if (-not $FtpPass) { $FtpPass = "xbox" }
    }
}

Write-Host ""
Write-Step "Destination: $(if ($mode -eq 'ftp') { "ftp://$FtpHost" } else { "$Drive (mounted)" })"

# ---------------------------------------------------------------------------
# 2b. Verificar que el destino sea el HDD interno (nunca USB ni disco externo)
# ---------------------------------------------------------------------------
if ($mode -eq "drive") {
    $cls = Test-XboxInternalHdd $Drive
    if ($cls -eq "usb-flash") {
        if ($Force) {
            Write-Warn "AVISO (-Force): el destino '$Drive' es una memoria USB."
            Write-Warn "Instalar en USB puede crashear la consola. Continuando por peticion explicita."
        } else {
            Write-Err "El destino '$Drive' es una memoria USB, NO el disco duro interno."
            Write-Err "AnyLink 360 NO puede instalarse en USB: provoca crasheos o errores."
            Write-Err "No se detecto un HDD interno. Conecta el disco duro interno de la"
            Write-Err "Xbox 360 (Hdd1:) e intentalo de nuevo. Usa -Force para ignorar (bajo tu riesgo)."
            exit 1
        }
    } elseif ($cls -eq "external") {
        # AVISO, no bloqueo: el HDD interno de la Xbox 360 conectado por
        # adaptador USB->SATA tambien reporta "External hard disk media".
        Write-Warn "AVISO: el destino '$Drive' reporta 'disco externo' (puede ser el HDD"
        Write-Warn "interno conectado por adaptador USB). Instalar en un disco externo/USB"
        Write-Warn "puede crashear la consola. Asegurate de que sea el HDD interno (Hdd1:)."
    }
}

# ---------------------------------------------------------------------------
# Helpers for copying (drive vs FTP)
# ---------------------------------------------------------------------------
function Copy-ToXbox {
    param([string]$Src, [string]$RelPath)
    $rel = $RelPath -replace '\\','/'
    if ($mode -eq "drive") {
        $dst = Join-Path $destRoot ($rel -replace '/','\')
        $dstDir = Split-Path -Parent $dst
        if (-not (Test-Path $dstDir)) { New-Item -ItemType Directory -Force $dstDir | Out-Null }
        # Beside the old one first: a full disk or an unplugged drive leaves the old file.
        Copy-Item $Src "$dst.new" -Force
        if ((Get-FileHash "$dst.new" -Algorithm SHA256).Hash -ne (Get-FileHash $Src -Algorithm SHA256).Hash) { throw "Bad copy: $dst" }
        Move-Item "$dst.new" $dst -Force
    } else {
        # Upload via .NET FtpWebRequest (simple, no external tools)
        $uri = "ftp://$FtpHost/$rel"
        $ftp = [System.Net.FtpWebRequest]::Create($uri)
        $ftp.Method = [System.Net.WebRequestMethods+Ftp]::UploadFile
        $ftp.Credentials = New-Object System.Net.NetworkCredential($FtpUser, $FtpPass)
        $ftp.UseBinary = $true
        $bytes = [System.IO.File]::ReadAllBytes((Resolve-Path $Src))
        $ftp.ContentLength = $bytes.Length
        $s = $ftp.GetRequestStream()
        $s.Write($bytes, 0, $bytes.Length)
        $s.Close()
        # Consumir la respuesta (226) para cerrar la conexion de control; sin esto
        # las peticiones FTP posteriores pueden colgarse o reutilizar una conexion mala.
        $r = $ftp.GetResponse()
        $r.Close()
    }
}

function Read-XboxBytes {
    param([string]$RelPath)
    if ($mode -eq "drive") {
        $p = Join-Path $destRoot ($RelPath -replace '/','\')
        if (Test-Path $p) { return ,([System.IO.File]::ReadAllBytes($p)) }
        return $null
    } else {
        try {
            $uri = "ftp://$FtpHost/$($RelPath -replace '\\','/')"
            $ftp = [System.Net.FtpWebRequest]::Create($uri)
            $ftp.Method = [System.Net.WebRequestMethods+Ftp]::DownloadFile
            $ftp.Credentials = New-Object System.Net.NetworkCredential($FtpUser, $FtpPass)
            $ftp.UseBinary = $true
            $resp = $ftp.GetResponse()
            $ms = New-Object System.IO.MemoryStream
            $resp.GetResponseStream().CopyTo($ms); $resp.Close()
            return ,($ms.ToArray())
        } catch { return $null }
    }
}

function Ensure-XboxDir {
    param([string]$RelPath)
    $rel = $RelPath -replace '\\','/'
    if ($mode -eq "drive") {
        $d = Join-Path $destRoot ($rel -replace '/','\')
        if (-not (Test-Path $d)) { New-Item -ItemType Directory -Force $d | Out-Null }
    } else {
        $uri = "ftp://$FtpHost/$rel"
        try {
            $ftp = [System.Net.FtpWebRequest]::Create($uri)
            $ftp.Method = [System.Net.WebRequestMethods+Ftp]::MakeDirectory
            $ftp.Credentials = New-Object System.Net.NetworkCredential($FtpUser, $FtpPass)
            $ftp.UseBinary = $true
            $r = $ftp.GetResponse()
            $r.Close()
        } catch {
            # 550 (ya existe) u otro error: se ignora; se crean en orden para
            # asegurar que el padre exista antes que el hijo.
        }
    }
}

function Remove-XboxFile {
    param([string]$RelPath)
    $rel = $RelPath -replace '\\','/'
    if ($mode -eq "drive") {
        $p = Join-Path $destRoot ($rel -replace '/','\')
        if (Test-Path $p) { Remove-Item $p -Force -ErrorAction SilentlyContinue }
    } else {
        try {
            $ftp = [System.Net.FtpWebRequest]::Create("ftp://$FtpHost/$rel")
            $ftp.Method = [System.Net.WebRequestMethods+Ftp]::DeleteFile
            $ftp.Credentials = New-Object System.Net.NetworkCredential($FtpUser, $FtpPass)
            $ftp.UseBinary = $true
            $r = $ftp.GetResponse(); $r.Close()
        } catch { }
    }
}

# ---------------------------------------------------------------------------
# 3. Detect conflicts BEFORE copying anything
# ---------------------------------------------------------------------------
Write-Host ""
Write-Step "Checking for conflicting plugins..."

# Same rows as PA_REMOVE in src\plugin_table.h (test_plugin_table compares them).
# pattern ; file = exact file name, sub = anywhere in the path ; label
# PLUGIN_TABLE inicio
$conflictTable = @(
    "blue360;sub;Blue360/BT360",
    "bt360;sub;Blue360/BT360",
    "bt_plugin;sub;Blue360/BT360",
    "xbox360bt;sub;Blue360/BT360",
    "usbdsecpatch;sub;UsbdSecPatch",
    "xinputcapspatch;sub;XInputCapsPatch",
    "hiddriver;sub;hiddriver360",
    "hid_filter;sub;USB HID",
    "hidfilter;sub;USB HID",
    "usbhid;sub;USB HID",
    "xboxhid;sub;USB HID",
    "x360remap;sub;X360Remap",
    "netusb360;sub;NetUsb360",
    "usbnet360;sub;NetUsb360",
    "cusbenet;sub;CUsbEnet",
    "usbenet;sub;CUsbEnet",
    "ampjack;sub;AmpJack",
    "xw.xex;file;AmpJack",
    "xw1.xex;file;AmpJack",
    "xa.xex;file;AmpJack",
    "usb_audio;sub;USB Audio",
    "usbaudio;sub;USB Audio",
    "xbaudio;sub;USB Audio"
)
# PLUGIN_TABLE fin

function Get-ConflictLabel {
    param([string]$Value)
    if ($Value -match '(?i)AnyLink360') { return $null }
    foreach ($row in $conflictTable) {
        $pattern, $match, $label = $row -split ';'
        $rx = [regex]::Escape($pattern)
        if ($match -eq "file") { $rx = '(?:^|[\\/:= \t"])' + $rx + '(?:["\s;]|$)' }
        if ($Value -match "(?i)$rx") { return $label }
    }
    return $null
}

# Encoding of the file, so it is written back the same way: UTF-8 or, if it is not
# valid UTF-8, ANSI (Latin1 keeps every byte).
$launchBytes = Read-XboxBytes "launch.ini"
$launchEnc = New-Object System.Text.UTF8Encoding($false)
$launchRaw = $null
if ($launchBytes -and $launchBytes.Length -gt 0) {
    if ($launchBytes.Length -ge 3 -and $launchBytes[0] -eq 0xEF -and $launchBytes[1] -eq 0xBB -and $launchBytes[2] -eq 0xBF) {
        $launchEnc = New-Object System.Text.UTF8Encoding($true)
        $launchRaw = $launchEnc.GetString($launchBytes, 3, $launchBytes.Length - 3)
    } else {
        try {
            $launchRaw = (New-Object System.Text.UTF8Encoding($false, $true)).GetString($launchBytes)
        } catch {
            $launchEnc = [System.Text.Encoding]::GetEncoding(28591)
            $launchRaw = $launchEnc.GetString($launchBytes)
        }
        if ($launchRaw.Contains([string][char]0)) {
            Write-Err "launch.ini is UTF-16. Save it as plain text and run the installer again."
            exit 1
        }
    }
}
$launchEol = "`r`n"
if ($launchRaw -and $launchRaw.Contains("`n") -and -not $launchRaw.Contains("`r`n")) { $launchEol = "`n" }

$found = $false
if ($launchRaw) {
    $kept = @()
    foreach ($line in ($launchRaw -split "`r?`n")) {
        $label = $null
        if ($line -match '(?i)^\s*(plugin\s*[1-5])\s*=\s*(\S.*)$') {
            $slot = $Matches[1]; $value = $Matches[2]
            $label = Get-ConflictLabel $value
        }
        if ($label) {
            if (-not $found) {
                Write-Warn "Se detectaron plugins CONFLICTIVOS en launch.ini."
                Write-Warn "AnyLink 360 ya hace su trabajo; con los dos a la vez puede haber errores."
            }
            $found = $true
            $ans = Read-Host "  $slot = $value [$label]. Quitarlo de launch.ini? (S/N)"
            if ($ans -match '(?i)^[sy]') {
                $semi = $value.IndexOf(';')
                if ($semi -ge 0) { $kept += $value.Substring($semi) }
                Write-Ok "$label quitado de $slot."
                continue
            }
            Write-Warn "Se mantiene $label."
        }
        $kept += $line
    }
    $launchRaw = ($kept -join $launchEol)
}
if (-not $found) { Write-Ok "No se detectaron plugins conflictivos." }

# ---------------------------------------------------------------------------
# 3b. Create the required folder structure (avoid path errors on FTP/HDD)
# ---------------------------------------------------------------------------
Write-Host ""
Write-Step "Creating required folders..."
$folders = @(
    "Apps",
    "Apps/AnyLink 360 Manager",
    "Apps/AnyLink 360 Manager/aurora_assets",
    "Apps/AnyLink 360",
    "Apps/AnyLink 360/firmware"
)
foreach ($f in $folders) {
    Ensure-XboxDir $f
}
Write-Ok "Folders ready."

# ---------------------------------------------------------------------------
# 5. Copy the Manager app + universal nxeart + Aurora assets
# ---------------------------------------------------------------------------
if (Test-Path $managerSrc) {
    Write-Step "Installing Manager app ..."
    Copy-ToXbox $managerSrc "Apps/AnyLink 360 Manager/default.xex"
    if (Test-Path $nxeartSrc) {
        Copy-ToXbox $nxeartSrc "Apps/AnyLink 360 Manager/nxeart"
    }
    Write-Ok "Manager installed."
} else {
    Write-Warn "Manager app not found next to this script (Apps\AnyLink 360 Manager\default.xex). Skipping."
}

$presetsSrc = Join-Path $ScriptDir "Apps\AnyLink 360\xw.presets"
if (-not (Test-Path $presetsSrc)) { $presetsSrc = Join-Path $ScriptDir "xw.presets" }
if ((Test-Path $presetsSrc) -and -not (Read-XboxBytes "Apps/AnyLink 360/xw.presets")) {
    Write-Step "Installing EQ & AmpJack presets (xw.presets) ..."
    Copy-ToXbox $presetsSrc "Apps/AnyLink 360/xw.presets"
    Write-Ok "xw.presets installed."
}

# Base de mapeos conocidos para mandos nuevos (SDL_GameControllerDB, zlib).
$padsSrc = Join-Path $ScriptDir "Apps\AnyLink 360\pads.db"
if (-not (Test-Path $padsSrc)) { $padsSrc = Join-Path $ScriptDir "pads.db" }
if (Test-Path $padsSrc) {
    Copy-ToXbox $padsSrc "Apps/AnyLink 360/pads.db"
    Write-Ok "pads.db installed."
}

# Licencias de terceros que trae el paquete (mousehook, generador QR).
$licSrc = Join-Path $ScriptDir "Apps\AnyLink 360\licenses"
if (Test-Path $licSrc) {
    Write-Step "Copying third-party licenses ..."
    $licBase = (Resolve-Path $licSrc).Path.TrimEnd('\')
    Ensure-XboxDir "Apps/AnyLink 360/licenses"
    Get-ChildItem -LiteralPath $licBase -Recurse -Directory | ForEach-Object {
        Ensure-XboxDir ("Apps/AnyLink 360/licenses/" + ($_.FullName.Substring($licBase.Length + 1) -replace '\\','/'))
    }
    Get-ChildItem -LiteralPath $licBase -Recurse -File | ForEach-Object {
        Copy-ToXbox $_.FullName ("Apps/AnyLink 360/licenses/" + ($_.FullName.Substring($licBase.Length + 1) -replace '\\','/'))
    }
    Write-Ok "Licenses copied."
}

if (Test-Path $assetDirSrc) {
    Write-Step "Installing dashboard cover art (nxeart + Aurora assets) ..."
    $assetFiles = @("GCFFFF3601.asset", "BKFFFF3601.asset", "GLFFFF3601.asset")
    foreach ($fn in $assetFiles) {
        $fp = Join-Path $assetDirSrc $fn
        if (Test-Path $fp) {
            Copy-ToXbox $fp ("Apps/AnyLink 360 Manager/aurora_assets/" + $fn)
        }
    }

    # Dynamically detect Aurora directory from launch.ini + common fallbacks and populate any existing FFFF3601_* entries
    $auroraRoots = New-Object System.Collections.Generic.List[string]
    $addRoot = {
        param([string]$r)
        if (-not $r) { return }
        $norm = ($r -replace '\\','/').Trim().Trim('/')
        if ($norm -and -not ($auroraRoots | Where-Object { $_ -ieq $norm })) {
            $auroraRoots.Add($norm)
        }
    }
    if ($launchRaw) {
        foreach ($ln in ($launchRaw -split "`r?`n")) {
            if ($ln -match '(?i)^\s*(?:Default|BUT_[A-Za-z0-9_]+)\s*=\s*(.+)$') {
                $val = $Matches[1].Trim()
                $idx = $val.IndexOf("Aurora.xex", [System.StringComparison]::OrdinalIgnoreCase)
                if ($idx -ge 0) {
                    $prefix = $val.Substring(0, $idx) -replace '\\','/'
                    if ($prefix -notmatch ':' -or $prefix -match '(?i)^Hdd1?:') {
                        $prefix = ($prefix -replace '(?i)^Hdd1?:','').Trim('/')
                        & $addRoot $prefix
                    }
                }
            }
        }
    }
    foreach ($fb in @("AuroraLaunch", "Aurora", "Apps/Aurora", "Dashboard/Aurora", "Aurora 0.7b", "Aurora 0.7b.2")) {
        & $addRoot $fb
    }

    foreach ($ar in $auroraRoots) {
        $gdRel = "$ar/Data/GameData"
        if ($mode -eq "drive") {
            $gdLocal = Join-Path $destRoot ($gdRel -replace '/','\')
            if (Test-Path $gdLocal) {
                Get-ChildItem $gdLocal -Directory -Filter "FFFF3601_*" | ForEach-Object {
                    foreach ($fn in $assetFiles) {
                        $fp = Join-Path $assetDirSrc $fn
                        if (Test-Path $fp) { Copy-ToXbox $fp ("$gdRel/$($_.Name)/$fn") }
                    }
                }
            }
        } else {
            try {
                $ftp = [System.Net.FtpWebRequest]::Create("ftp://$FtpHost/$gdRel/")
                $ftp.Method = [System.Net.WebRequestMethods+Ftp]::ListDirectory
                $ftp.Credentials = New-Object System.Net.NetworkCredential($FtpUser, $FtpPass)
                $ftp.UseBinary = $true
                $resp = $ftp.GetResponse()
                $sr = New-Object System.IO.StreamReader($resp.GetResponseStream())
                while (($line = $sr.ReadLine()) -ne $null) {
                    $clean = (($line.Trim().TrimEnd('/')) -replace '\\','/').Split('/')[-1]
                    if ($clean -match '(?i)^FFFF3601_') {
                        foreach ($fn in $assetFiles) {
                            $fp = Join-Path $assetDirSrc $fn
                            if (Test-Path $fp) { Copy-ToXbox $fp ("$gdRel/$clean/$fn") }
                        }
                    }
                }
                $sr.Close(); $resp.Close()
            } catch { }
        }
    }
    Write-Ok "Dashboard cover art installed."
}

# ---------------------------------------------------------------------------
# 7. Bluetooth firmware hint (Realtek RTL8761B/BU)
# ---------------------------------------------------------------------------
Write-Host ""
$fwDir = Join-Path $ScriptDir "firmware"
if (Test-Path $fwDir) {
    $fwFiles = Get-ChildItem $fwDir -File
    if ($fwFiles.Count -gt 0) {
        Write-Step "Installing Bluetooth firmware ..."
        foreach ($f in $fwFiles) {
            Copy-ToXbox $f.FullName ("Apps/AnyLink 360/firmware/" + $f.Name)
        }
        Write-Ok "Bluetooth firmware installed ($($fwFiles.Count) file(s))."
    } else {
        Write-Warn "firmware folder exists but has no .bin files."
    }
} else {
    Write-Warn "No firmware folder next to this script."
    Write-Warn "If you use a Realtek RTL8761B/BU adapter (TP-Link UB500/UB600), add"
    Write-Warn "rtl8761b_fw.bin + rtl8761b_config.bin to a 'firmware' folder, or Bluetooth"
    Write-Warn "scanning won't work."
}

# ---------------------------------------------------------------------------
# 4. Copy the plugin (renamed to AnyLink360.xex)
# ---------------------------------------------------------------------------
Write-Host ""
Write-Step "Installing plugin as AnyLink360.xex ..."
Copy-ToXbox $pluginSrc "AnyLink360.xex"
Write-Ok "Plugin installed."

# ---------------------------------------------------------------------------
# 6. Update DashLaunch launch.ini (register the plugin in a free slot)
# ---------------------------------------------------------------------------
Write-Host ""
Write-Step "Updating DashLaunch launch.ini ..."

$launch = $launchRaw
if (-not $launch) {
    $launch = @"
[Plugins]
plugin1 = Hdd:\AnyLink360.xex
"@
    Write-Warn "No launch.ini found; created a minimal one with AnyLink360.xex in slot 1."
} else {
    # Recordar el slot actual de AnyLink para no moverlo de posicion.
    $existingSlot = $null
    foreach ($ln in ($launch -split "`r?`n")) {
        if ($ln -match '(?i)^\s*plugin\s*([1-5])\s*=\s*(.*)$') {
            $slotNum = [int]$Matches[1]
            $slotVal = $Matches[2]
            if ($slotVal -match '(?i)AnyLink360') { $existingSlot = $slotNum; break }
        }
    }
    # Strip any old AnyLink360 plugin entries so there are no stale/duplicate slots
    $cleanedLines = @()
    foreach ($ln in ($launch -split "`r?`n")) {
        if ($ln -match '(?i)^\s*plugin\s*[1-5]\s*=.*AnyLink360') { continue }
        $cleanedLines += $ln
    }
    $launch = ($cleanedLines -join $launchEol)
    # Reutilizar el slot anterior; si no, el primer libre (plugin1..plugin5)
    $freeSlot = $existingSlot
    if (-not $freeSlot) {
        for ($i = 1; $i -le 5; $i++) {
            if ($launch -notmatch "(?im)^[ \t]*plugin[ \t]*$i[ \t]*=[ \t]*[^;\r\n \t]") { $freeSlot = $i; break }
        }
    }
    if ($freeSlot) {
        # Una linea "pluginN =" vacia del mismo slot sobra.
        $launch = (@($launch -split "`r?`n") | Where-Object { $_ -notmatch "(?i)^\s*plugin\s*$freeSlot\s*=" }) -join $launchEol
        if ($launch -match '(?im)^\[Plugins\]') {
            $launch = $launch -replace '(?im)(^\[Plugins\])', "`$1$($launchEol)plugin$freeSlot = Hdd:\AnyLink360.xex"
        } else {
            $launch = $launch + "$launchEol[Plugins]$($launchEol)plugin$freeSlot = Hdd:\AnyLink360.xex$launchEol"
        }
        Write-Ok "Registered AnyLink360.xex in plugin slot $freeSlot."
    } else {
        Write-Err "No free plugin slot (plugin1..plugin5 all in use). Installation aborted:"
        Write-Err "free a slot in launch.ini and run the installer again."
        exit 1
    }
}

# Write launch.ini back; the original bytes go to launch.ini.bak first
if ($launch) {
    $tmp = [System.IO.Path]::GetTempFileName()
    if ($launchBytes -and $launchBytes.Length -gt 0) {
        [System.IO.File]::WriteAllBytes($tmp, $launchBytes)
        Copy-ToXbox $tmp "launch.ini.bak"
    }
    [System.IO.File]::WriteAllText($tmp, $launch, $launchEnc)
    Copy-ToXbox $tmp "launch.ini"
    Remove-Item $tmp -Force
}

# Old copies of the plugin, now that launch.ini no longer names them. Settings, mappings
# and files of other programs are never deleted.
foreach ($op in @("Plugins/AnyLink360.xex", "AnyLink360_RGH.xex", "AnyLink360_RGH_JTAG.xex", "AnyLink360_XeUnshackle.xex")) {
    Remove-XboxFile $op
}

Write-Host ""
Write-Host "======================================================" -ForegroundColor Magenta
Write-Host "  Installation complete. Reboot the console."          -ForegroundColor Green
Write-Host "======================================================" -ForegroundColor Magenta
Write-Host ""
