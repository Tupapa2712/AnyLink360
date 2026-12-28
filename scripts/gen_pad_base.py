#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Genera pads.db (base conocida de mandos) desde SDL_GameControllerDB.

Uso: python scripts/gen_pad_base.py <gamecontrollerdb.txt> pads.db
     python scripts/gen_pad_base.py --dump pads.db

Solo entran las entradas de Windows del controlador DirectInput de SDL (GUID 03000000 con
los dos ultimos bytes a cero). Es el unico cuyo orden se deduce del descriptor HID:
SDL_dinputjoystick.c numera los botones por uso HID y los ejes por su puesto en
DIJOYSTATE2, X Y Z Rx Ry Rz Slider. Linux ordena por codigos evdev, macOS mete controles de
otras paginas y las demas entradas de Windows van por controladores propios de SDL.

Formato (todo big-endian): "APDB", version 1, tamano de registro 30, cantidad u16, CRC32 de
los registros; luego VID u16, PID u16, 25 origenes y un byte a cero, por VID:PID.
Origen: 0 nada, 1..32 boton, 0x40+n cruceta (arriba, derecha, abajo, izquierda),
0x80 + eje*4 + (0 mitad +, 1 mitad -, 2 entero, 3 entero invertido).
"""
import re
import struct
import sys
import zlib

TARGETS = ["a", "b", "x", "y", "start", "back", "guide", "dpup", "dpdown", "dpleft", "dpright",
           "leftshoulder", "rightshoulder", "leftstick", "rightstick", "lefttrigger", "righttrigger",
           "-lefty", "+lefty", "-leftx", "+leftx", "-righty", "+righty", "-rightx", "+rightx"]
IGNORED = re.compile(r"^(platform|crc|type|face|sdk[<>]=|misc\d|paddle\d|touchpad)")
HATS = {1: 0, 2: 1, 4: 2, 8: 3}
SOURCE = re.compile(r"^([+-]?)a(\d+)(~?)$|^b(\d+)$|^h(\d+)\.(\d+)$")


def half(code, positive):
    """Mitad de un eje completo; None si el origen no es un eje completo."""
    if code < 0x80 or (code & 3) < 2:
        return None
    if (code & 3) == 3:
        positive = not positive
    return (code & ~3) | (0 if positive else 1)


def source(text):
    m = SOURCE.match(text)
    if not m:
        return None
    if m.group(4):
        n = int(m.group(4))
        return n + 1 if n < 32 else None
    if m.group(5):
        return 0x40 + HATS[int(m.group(6))] if m.group(5) == "0" and int(m.group(6)) in HATS else None
    axis, sign, inv = int(m.group(2)), m.group(1), bool(m.group(3))
    if axis > 6:
        return None
    if sign:
        return 0x80 + axis * 4 + (1 if (sign == "-") != inv else 0)
    return 0x80 + axis * 4 + (3 if inv else 2)


def record(fields):
    """25 origenes, o None si algo no se puede expresar."""
    out = [0] * len(TARGETS)
    for item in fields:
        if ":" not in item:
            if item.strip():
                return None
            continue
        key, value = item.split(":", 1)
        if IGNORED.match(key):
            continue
        code = source(value)
        if code is None:
            return None
        if key in ("leftx", "lefty", "rightx", "righty"):
            pos, neg = half(code, True), half(code, False)
            if pos is None:
                return None
            out[TARGETS.index("+" + key)] = pos
            out[TARGETS.index("-" + key)] = neg
        elif key in TARGETS:
            out[TARGETS.index(key)] = code
        else:
            return None
    # Un mando sin A y B utiles no mejora lo que ya hace el parser.
    return out if out[0] and out[1] else None


def convert(lines):
    found, dropped, stats = {}, set(), {"windows": 0, "otro_driver": 0, "no_expresable": 0}
    for line in lines:
        line = line.strip()
        if not line or line.startswith("#") or "platform:Windows" not in line:
            continue
        stats["windows"] += 1
        parts = line.split(",")
        guid = parts[0].lower()
        if len(guid) != 32 or not guid.startswith("03000000") or not guid.endswith("0000") \
                or guid[12:16] != "0000" or guid[20:28] != "00000000" or "hint:" in line:
            stats["otro_driver"] += 1
            continue
        vid, pid = struct.unpack("<H", bytes.fromhex(guid[8:12]))[0], struct.unpack("<H", bytes.fromhex(guid[16:20]))[0]
        rec = record(parts[2:])
        if vid == 0 or rec is None:
            stats["no_expresable"] += 1
            continue
        key = (vid, pid)
        if key in found and found[key] != rec:
            dropped.add(key)
        found[key] = rec
    for key in dropped:     # dos mapeos distintos para el mismo VID:PID: ninguno
        del found[key]
    stats["contradictorios"] = len(dropped)
    stats["registros"] = len(found)
    return found, stats


def pack(found):
    body = b"".join(struct.pack(">HH", *k) + bytes(found[k]) + b"\0" for k in sorted(found))
    return b"APDB" + struct.pack(">BBHI", 1, 30, len(found), zlib.crc32(body)) + body


def main(argv):
    if argv[:1] == ["--dump"] and len(argv) == 2:
        data = open(argv[1], "rb").read()
        for i in range(12, len(data), 30):
            print("%04X:%04X %s" % (*struct.unpack(">HH", data[i:i + 4]), data[i + 4:i + 29].hex()))
        return 0
    if len(argv) != 2:
        print(__doc__)
        return 2
    with open(argv[0], encoding="utf-8") as f:
        found, stats = convert(f)
    with open(argv[1], "wb") as f:
        f.write(pack(found))
    print(" ".join("%s=%d" % kv for kv in stats.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
