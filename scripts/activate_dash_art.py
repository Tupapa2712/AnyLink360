#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pone las imagenes nuevas de los dashboards (aurora_assets/propuesta_v6) en lugar de las actuales.

    python scripts/activate_dash_art.py            las activa y guarda las de antes
    python scripts/activate_dash_art.py --undo     vuelve a las de antes
    python scripts/activate_dash_art.py --status   dice cuales estan puestas; no cambia nada

Solo toca los archivos de PLAN. No compila, no empaqueta y no usa git. Las de antes quedan en
aurora_assets/anteriores_v5. Despues hay que compilar el Manager (lleva el icono dentro) y
regenerar el paquete.
"""
import argparse
import hashlib
import os
import shutil
import sys
from pathlib import Path

ART = "aurora_assets"
NEW = ART + "/propuesta_v6"
OLD = ART + "/anteriores_v5"
ASSETS = ("GCFFFF3601.asset", "BKFFFF3601.asset", "GLFFFF3601.asset")
SAME = ASSETS + ("SSFFFF3601.asset", "nxeart", "icon_512x512.png", "icon_256x256.png", "icon_128x128.png", "icon_64x64.png",
                 "banner_1024x256.png", "banner_512x128.png", "cover_full_1200x800.png", "cover_full_900x600.png",
                 "cover_front_600x849.png", "background_1920x1080.png", "background_1280x720.png")
# (archivo que se cambia, archivo de la propuesta)
PLAN = [(ART + "/" + n, n) for n in SAME]
PLAN += [(ART + "/cover_full.png", "cover_full_1200x800.png"), (ART + "/cover_front.png", "cover_front_600x849.png")]
PLAN += [("%s/GameData/%s/%s" % (ART, d, n), n) for d in ("FFFF3601_00000000", "FFFF3601_00000189") for n in ASSETS]
PLAN += [("manager/icon.png", "manager_icon.png")]


def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest() if p.is_file() else None


def sums(p):
    return {n: h for h, n in (l.split("  ", 1) for l in p.read_text(encoding="ascii").splitlines() if l)}


def put(src, dst):
    """Copia al lado, comprueba y cambia de golpe."""
    tmp = dst.with_name(dst.name + ".nuevo")
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, tmp)
    if sha(tmp) != sha(src):
        tmp.unlink()
        raise OSError("copia distinta: %s" % dst)
    os.replace(tmp, dst)


def restore(root, saved):
    for name, was in saved.items():
        dst = root / name
        if was == "no estaba":
            if dst.exists():
                dst.unlink()
        else:
            put(root / OLD / name, dst)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--undo", action="store_true")
    ap.add_argument("--status", action="store_true")
    ap.add_argument("--root", default=str(Path(__file__).resolve().parent.parent), help="otra copia del proyecto")
    args = ap.parse_args()
    root = Path(args.root).resolve()
    want = sums(root / NEW / "SHA256SUMS.txt")
    listing = root / OLD / "SHA256SUMS.txt"
    active = [d for d, s in PLAN if sha(root / d) == want[s]]
    if args.status:
        print("nuevas puestas: %d de %d; copia de las de antes: %s" % (len(active), len(PLAN), "si" if listing.exists() else "no"))
        return 0

    if args.undo:
        if not listing.exists():
            print("No hay copia de las de antes: no se cambia nada.")
            return 1
        saved = sums(listing)
        bad = [n for n, h in saved.items() if h != "no estaba" and sha(root / OLD / n) != h]
        bad += [d for d, s in PLAN if sha(root / d) not in (want[s], saved.get(d), None)]
        if bad:
            print("No se cambia nada: hay archivos tocados despues.\n  " + "\n  ".join(bad))
            return 1
        restore(root, saved)
        wrong = [n for n, h in saved.items() if (sha(root / n) or "no estaba") != h]
        if wrong:
            print("ERROR al volver: " + ", ".join(wrong))
            return 1
        shutil.rmtree(root / OLD)
        print("Vuelven las de antes: %d archivos." % len(saved))
        return 0

    wrong = [s for _, s in PLAN if sha(root / NEW / s) != want[s]]
    if wrong:
        print("La propuesta no coincide con su SHA256SUMS.txt: " + ", ".join(sorted(set(wrong))))
        return 1
    if len(active) == len(PLAN):
        print("Ya estan puestas.")
        return 0
    if listing.exists():
        print("Ya hay una copia en %s y las nuevas no estan todas puestas. Primero: --undo" % OLD)
        return 1
    saved = {}
    for dst, _ in PLAN:                                     # primero la copia entera; la lista, al final
        h = sha(root / dst)
        if h:
            put(root / dst, root / OLD / dst)
        saved[dst] = h or "no estaba"
    listing.write_text("".join("%s  %s\n" % (h, n) for n, h in saved.items()), encoding="ascii", newline="\n")
    try:
        for dst, src in PLAN:
            put(root / NEW / src, root / dst)
    except OSError as exc:
        restore(root, saved)
        shutil.rmtree(root / OLD)
        print("ERROR: %s. Se han dejado las de antes." % exc)
        return 1
    for dst, src in PLAN:
        print("%s  %s" % (sha(root / dst), dst))
    print("Puestas: %d archivos. Las de antes estan en %s (--undo las devuelve).\n"
          "Falta: manual_build_manager.bat y manager_xex.bat (el icono va dentro del Manager), y regenerar el paquete." % (len(PLAN), OLD))
    return 0


if __name__ == "__main__":
    sys.exit(main())
