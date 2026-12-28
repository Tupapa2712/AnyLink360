# SPDX-License-Identifier: GPL-3.0-or-later
# Firmware del AIC8800D80 para los paquetes. No esta en git: se lee de una carpeta local
# (firmware\aic8800) y se comprueba contra scripts\aic8800_fw.sha256.
function Get-AicFirmware {
    param([string]$Root, [string]$Dir = "")
    if (-not $Dir) { $Dir = Join-Path $Root "firmware\aic8800" }
    $list = Join-Path $Root "scripts\aic8800_fw.sha256"
    $out = @()
    foreach ($line in (Get-Content -LiteralPath $list)) {
        if ($line -match '^\s*(#|$)') { continue }
        $sha, $size, $name = $line -split '\s+'
        $path = Join-Path $Dir $name
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
            throw "Falta el firmware AIC8800 '$name' en $Dir (origen y hashes: $list)"
        }
        $file = Get-Item -LiteralPath $path
        $got = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($file.Length -ne [long]$size -or $got -ne $sha) {
            throw "El firmware AIC8800 '$name' no coincide: $($file.Length) bytes, SHA-256 $got; se esperaba $size bytes, $sha"
        }
        $out += $file
    }
    if ($out.Count -ne 9) { throw "La lista $list debe tener 9 archivos y tiene $($out.Count)" }
    return $out
}
