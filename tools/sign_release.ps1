# SPDX-License-Identifier: GPL-3.0-or-later
# Firma SHA256SUMS.txt de una release con ECDSA P-256 (SHA256SUMS.sig: r||s en hexadecimal).
#
#   1. Una sola vez, el autor crea su clave FUERA del repositorio:
#        powershell -ExecutionPolicy Bypass -File tools\sign_release.ps1 -CreateKey
#      y pega la clave publica que se imprime en src\common\release_sig.h y en
#      installer\src\SetInstaller.cs. Hay que compilar y publicar con ella puesta.
#   2. En cada release:  tools\sign_release.ps1 -Dist dist\v6.0.0
#   3. Para comprobarla: tools\sign_release.ps1 -Dist dist\v6.0.0 -Verify
#
# release_p256.key es la clave privada: no se sube, no se comparte y necesita una copia de
# seguridad. Si se pierde, las versiones ya instaladas no aceptaran releases firmadas con otra.
param(
    [string]$Dist = "",
    [string]$KeyDir = "C:\anylink_keys",
    [switch]$CreateKey,
    [switch]$Verify
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Core
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$KeyDir = [System.IO.Path]::GetFullPath($KeyDir)
if (($KeyDir.TrimEnd('\') + '\').StartsWith($root + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw "La clave no puede estar dentro del repositorio: $KeyDir"
}
$keyFile = Join-Path $KeyDir "release_p256.key"
$privateFormat = [System.Security.Cryptography.CngKeyBlobFormat]::EccPrivateBlob
$publicFormat = [System.Security.Cryptography.CngKeyBlobFormat]::EccPublicBlob

if ($CreateKey) {
    if (Test-Path -LiteralPath $keyFile) { throw "Ya existe $keyFile. No se reemplaza." }
    $p = New-Object System.Security.Cryptography.CngKeyCreationParameters
    $p.ExportPolicy = [System.Security.Cryptography.CngExportPolicies]::AllowPlaintextExport
    # Sin nombre: no queda en el almacen de claves de Windows, solo en el archivo.
    # [NullString]: con $null, PowerShell pasa "" y la clave si se guardaria alli.
    $key = [System.Security.Cryptography.CngKey]::Create([System.Security.Cryptography.CngAlgorithm]::ECDsaP256, [NullString]::Value, $p)
    if (-not $key.IsEphemeral) { throw "Windows ha guardado la clave en su almacen; no se usa." }
    New-Item -ItemType Directory -Path $KeyDir -Force | Out-Null
    [System.IO.File]::WriteAllBytes($keyFile, [byte[]]@())
    & icacls $keyFile /inheritance:r /grant:r "$($env:USERNAME):F" | Out-Null
    if ($LASTEXITCODE -ne 0) { Remove-Item -LiteralPath $keyFile -Force; throw "No se pudo proteger $keyFile" }
    [System.IO.File]::WriteAllText($keyFile, [Convert]::ToBase64String($key.Export($privateFormat)))
    Write-Host "Clave privada: $keyFile (guarda una copia fuera de este equipo)"
} else {
    if (-not $Dist) { throw "Falta -Dist <carpeta de la release>" }
    if (-not (Test-Path -LiteralPath $keyFile)) { throw "Falta $keyFile. La crea el autor con -CreateKey." }
    $key = [System.Security.Cryptography.CngKey]::Import([Convert]::FromBase64String([System.IO.File]::ReadAllText($keyFile)), $privateFormat)
}
$ec = New-Object System.Security.Cryptography.ECDsaCng($key)
$ec.HashAlgorithm = [System.Security.Cryptography.CngAlgorithm]::Sha256
$public = $key.Export($publicFormat)[8..71]        # tras la cabecera: X||Y

if ($CreateKey) {
    Write-Host "Clave publica (64 bytes, para los dos archivos):"
    for ($i = 0; $i -lt 64; $i += 8) { Write-Host ("    " + (($public[$i..($i + 7)] | ForEach-Object { "0x{0:x2}" -f $_ }) -join ", ") + ",") }
    exit 0
}

$Dist = (Resolve-Path -LiteralPath $Dist).Path
$sumFile = Join-Path $Dist "SHA256SUMS.txt"
$sigFile = Join-Path $Dist "SHA256SUMS.sig"
$sums = [System.IO.File]::ReadAllBytes($sumFile)
# No se firma una lista que no corresponde a los archivos.
$seen = 0
foreach ($line in ([System.Text.Encoding]::UTF8.GetString($sums) -split "`r?`n")) {
    if (-not $line) { continue }
    $sha, $name = $line -split '  ', 2
    $file = Join-Path $Dist $name
    if (-not (Test-Path -LiteralPath $file) -or (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $sha) { throw "SHA256SUMS.txt no coincide con $name" }
    $seen++
}
if ($seen -eq 0) { throw "SHA256SUMS.txt esta vacio" }

if (-not $Verify) {
    $sig = $ec.SignData($sums)
    [System.IO.File]::WriteAllText($sigFile, (($sig | ForEach-Object { "{0:x2}" -f $_ }) -join "") + "`n")
}
$hex = [System.IO.File]::ReadAllText($sigFile).Trim()
if ($hex -notmatch '^[0-9a-fA-F]{128}$') { throw "SHA256SUMS.sig no tiene 128 cifras" }
$sig = [byte[]](0..63 | ForEach-Object { [Convert]::ToByte($hex.Substring(2 * $_, 2), 16) })
if (-not $ec.VerifyData($sums, $sig)) { throw "La firma NO es valida" }
Write-Host "Firma valida: $sigFile ($seen archivos)"
$header = [System.IO.File]::ReadAllText((Join-Path $root "src\common\release_sig.h"))
if ($header -match 'kReleasePublicKey\[64\]\s*=\s*\{\s*0\s*\}') {
    Write-Host "AVISO: el codigo sigue sin clave publica; el Manager y el instalador no comprobaran esta firma."
}
