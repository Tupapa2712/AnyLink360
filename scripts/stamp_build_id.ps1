# SPDX-License-Identifier: GPL-3.0-or-later
# Genera/verifica src\build_id.h con <YYYYMMDD-HHMM>+<hash8> (22 chars fijos).
# hash8 = primeros 8 hex del SHA-256 del codigo fuente que se compila
# (src\** excepto build_id.h, mas AnyLink360.def). Se usa el fuente y no el .text
# porque el .text depende del propio ID (no existe punto fijo) y asi el mismo ID
# identifica de forma reproducible a las 3 variantes de plugin de un mismo build.
param(
    [string]$Timestamp = "",
    [switch]$VerifyOnly
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$hdrPath = Join-Path $root "src\build_id.h"

$files = @(Get-ChildItem -LiteralPath (Join-Path $root "src") -Recurse -File |
    Where-Object { $_.Name -ne "build_id.h" -and $_.Extension -match '^\.(c|cpp|h|hpp|inc)$' })
$files += Get-Item -LiteralPath (Join-Path $root "AnyLink360.def")
$files = $files | Sort-Object { $_.FullName.Substring($root.Length).ToLowerInvariant() }

$lines = foreach ($f in $files) {
    $rel = $f.FullName.Substring($root.Length).TrimStart('\').ToLowerInvariant()
    $h = (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "$h  $rel"
}
$joined = [System.Text.Encoding]::UTF8.GetBytes(($lines -join "`n"))
$sha = [System.Security.Cryptography.SHA256]::Create()
try { $hashBytes = $sha.ComputeHash($joined) } finally { $sha.Dispose() }
$fullHash = ([BitConverter]::ToString($hashBytes).Replace("-", "")).ToLowerInvariant()
$shortHash = $fullHash.Substring(0, 8)

if ($VerifyOnly) {
    $hdr = Get-Content -LiteralPath $hdrPath -Raw
    if ($hdr -notmatch 'ANYLINK_BUILD_ID\s+"([^"]+)"') { throw "No se encontro ANYLINK_BUILD_ID" }
    $stamped = $Matches[1]
    if (-not $stamped.EndsWith("+$shortHash")) {
        throw "Mismatch src hash: header=$stamped actual=+$shortHash"
    }
    Write-Output "BUILD_ID_VERIFIED=$stamped (src files=$($files.Count), sha256=$fullHash)"
    exit 0
}

if (-not $Timestamp) { $Timestamp = Get-Date -Format "yyyyMMdd-HHmm" }
$buildId = "$Timestamp+$shortHash"
$content = @(
    "// SPDX-License-Identifier: GPL-3.0-or-later"
    "#pragma once"
    ""
    "// Identificador de build local (formato fijo de 22 caracteres: YYYYMMDD-HHMM+HHHHHHHH)."
    "// No cambia la version del release (ver src/anylink_ipc.h). hash8 = SHA-256 del fuente (ver scripts/stamp_build_id.ps1)."
    "#ifndef ANYLINK_BUILD_ID"
    "#define ANYLINK_BUILD_ID `"$buildId`""
    "#endif"
) -join "`r`n"
$content += "`r`n"
[System.IO.File]::WriteAllText($hdrPath, $content, [System.Text.Encoding]::ASCII)
Write-Output "STAMPED_BUILD_ID=$buildId (src files=$($files.Count), sha256=$fullHash)"
