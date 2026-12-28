#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Genera AnyLink360-<version>-omni360.zip para la tienda de Omni 360 (docs/OMNI360_TIENDA.md).

Una sola carpeta "AnyLink 360 Manager" con el Manager, los tres plugins, el firmware, la portada,
los ajustes de sonido y las licencias: se instala sin red. Solo usa archivos ya empaquetados.

    python scripts/make_omni360_zip.py --dist dist/v6.0.0 [--out carpeta]
    python scripts/make_omni360_zip.py --self-test
No publica nada. La comprobacion es la misma que hace verify_release.py.
"""
import argparse
import io
import sys
import zipfile
from pathlib import Path

import verify_release as vr


def build(expected):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for name in sorted(expected):
            # Fecha fija: el mismo paquete da el mismo .zip.
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            zf.writestr(info, expected[name])
    return buf.getvalue()


def self_test(expected):
    """El .zip bueno pasa y cada defecto se detecta."""
    good = build(expected)
    first = sorted(expected)[0]

    def broken(change):
        d = dict(expected)
        change(d)
        return build(d)

    folder = vr.OMNI_FOLDER + "/"
    cases = {
        "falta el Manager": broken(lambda d: d.pop(folder + "default.xex")),
        "falta un firmware": broken(lambda d: d.pop(next(n for n in d if "/firmware/" in n))),
        "falta una licencia": broken(lambda d: d.pop(folder + "licenses/LICENSE")),
        "segunda carpeta": broken(lambda d: d.update({"Otra/x": b"1"})),
        "archivo suelto": broken(lambda d: d.update({"x.txt": b"1"})),
        "nombre largo": broken(lambda d: d.update({folder + "n" * 43: b"1"})),
        "contenido cambiado": broken(lambda d: d.update({first: b"otro"})),
        "cortado": good[:len(good) // 2],
    }
    ok = not vr.omni360_problems(good, expected)
    print("%s  .zip correcto" % ("PASS" if ok else "FAIL"))
    for name, data in cases.items():
        seen = bool(vr.omni360_problems(data, expected))
        print("%s  detecta: %s" % ("PASS" if seen else "FAIL", name))
        ok = ok and seen
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", default=str(vr.ROOT / "dist" / ("v" + vr.VERSION)))
    ap.add_argument("--out", help="carpeta de salida (por defecto, la del paquete)")
    ap.add_argument("--self-test", action="store_true", help="no escribe nada: prueba la comprobacion")
    args = ap.parse_args()
    dist = Path(args.dist).resolve()
    files = {p.name: p.read_bytes() for p in dist.iterdir() if p.is_file() and p.name != vr.OMNI_ZIP}
    try:
        expected = vr.omni360_files(files)
    except KeyError as exc:
        print("Falta %s en %s" % (exc, dist))
        return 1
    missing = sorted(n for n, d in expected.items() if not d)
    if missing:
        print("Faltan o estan vacios: %s" % missing)
        return 1
    if args.self_test:
        return 0 if self_test(expected) else 1
    data = build(expected)
    bad = vr.omni360_problems(data, expected)
    if bad:
        print("ERROR: " + "; ".join(bad))
        return 1
    out = Path(args.out).resolve() if args.out else dist
    out.mkdir(parents=True, exist_ok=True)
    (out / vr.OMNI_ZIP).write_bytes(data)
    print("%s: %d archivos, %d bytes, sha256 %s" % (out / vr.OMNI_ZIP, len(expected), len(data), vr.sha(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
