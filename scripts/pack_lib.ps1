# SPDX-License-Identifier: GPL-3.0-or-later
# Lo que comparten package_release.ps1 y make_update_assets.ps1.

# Origen en el repo -> ruta dentro de licenses\ (la misma lista que scripts\verify_release.py).
function Get-LicenseList {
    return @(
        @("LICENSE", "LICENSE"),
        @("CREDITS.md", "CREDITS.md"),
        @("third_party\licenses\Apache-2.0.txt", "ampjack\Apache-2.0.txt"),
        @("third_party\licenses\BSD-3-Clause-hostap.txt", "hostap\BSD-3-Clause.txt"),
        @("third_party\licenses\BSD-3-Clause-rtw88.txt", "rtw88\BSD-3-Clause.txt"),
        @("third_party\licenses\BSD-3-Clause-Clear-mt76.txt", "mt76\BSD-3-Clause-Clear.txt"),
        @("third_party\licenses\Zlib-SDL.txt", "SDL\Zlib.txt"),
        @("third_party\licenses\Zlib-SDL_GameControllerDB.txt", "SDL_GameControllerDB\Zlib.txt"),
        @("third_party\licenses\firmware-Realtek.txt", "firmware\Realtek.txt"),
        @("third_party\licenses\firmware-Intel.txt", "firmware\Intel.txt"),
        @("third_party\licenses\firmware-MediaTek.txt", "firmware\MediaTek.txt"),
        @("third_party\licenses\firmware-Broadcom.txt", "firmware\Broadcom.txt"),
        @("src\mousehook\LICENSE",                 "mousehook\LICENSE"),
        @("src\mousehook\NOTICE_X360REMAPP.txt",   "mousehook\NOTICE_X360REMAPP.txt"),
        @("src\ampjack\LICENSE",                   "ampjack\LICENSE"),
        @("src\ampjack\NOTICE",                    "ampjack\NOTICE"),
        @("src\ampjack\PRESETS_CREDITS.txt",       "ampjack\PRESETS_CREDITS.txt"),
        @("AMPJACK_NOTICE.txt",                     "ampjack\AMPJACK_NOTICE.txt"),
        @("src\ampjack\micro-ecc\LICENSE.txt",     "micro-ecc\LICENSE.txt"),
        @("src\usb_enet\LICENSE_GPL-2.0.txt",      "usb_enet\LICENSE_GPL-2.0.txt"),
        @("src\usb_enet\xkelib\LICENSE",           "xkelib\LICENSE"),
        @("third_party\XboxTLS\LICENSE",            "XboxTLS\LICENSE"),
        @("third_party\qrcodegen\LICENSE.txt",      "qrcodegen\LICENSE.txt"),
        @("docs\THIRD_PARTY_NOTICES.txt",           "THIRD_PARTY_NOTICES.txt")
    )
}

# Paquete ALFWPACK v1. $Entries: @{ Name = ...; Path = ... }
function Write-AlfwPack([string]$OutFile, [object[]]$Entries) {
    $ms = New-Object System.IO.MemoryStream
    $bw = New-Object System.IO.BinaryWriter($ms)
    try {
        $bw.Write([byte[]][System.Text.Encoding]::ASCII.GetBytes("ALFWPACK"))
        $bw.Write([uint32]1)
        $bw.Write([uint32]$Entries.Count)
        foreach ($e in $Entries) {
            if (-not (Test-Path -LiteralPath $e.Path -PathType Leaf)) { throw "Falta $($e.Path)" }
            $name = [System.Text.Encoding]::ASCII.GetBytes($e.Name)
            $data = [System.IO.File]::ReadAllBytes($e.Path)
            $bw.Write([uint16]$name.Length)
            $bw.Write($name)
            $bw.Write([uint32]$data.Length)
            $bw.Write($data)
        }
        $bw.Flush()
        [System.IO.File]::WriteAllBytes($OutFile, $ms.ToArray())
    } finally {
        $bw.Dispose()
        $ms.Dispose()
    }
}
