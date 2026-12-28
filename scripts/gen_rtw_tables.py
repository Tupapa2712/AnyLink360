#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Genera firmware/wifi/rtw88XX_tables.bin a partir de las tablas de rtw88.

Uso (desde la raiz del proyecto):
    python -I scripts/gen_rtw_tables.py <carpeta de rtw88> [carpeta de salida]

Las tablas (MAC, banda base, radio y potencia) son de Realtek, con licencia
GPL-2.0 OR BSD-3-Clause; se usa BSD-3-Clause y el aviso va dentro de cada archivo.
El formato esta descrito en src/wifi/rtw88/rtw_tables.h. Solo lee texto: no
compila ni ejecuta nada de la carpeta de origen.
"""
import re
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SPDX = "// SPDX-License-Identifier: GPL-2.0 OR BSD-3-Clause"
VERSION, HEADER, ENTRY, NAME = 1, 32, 32, 20
KIND = {"u32": 1, "rtw_phy_pg_cfg_pair": 2, "rtw_txpwr_lmt_cfg_pair": 3}
CHIPS = ["8821c", "8822b", "8822c", "8812a", "8821a"]


def c_int(text):
    return int(text.rstrip("uUlL"), 0)


def table(source, name):
    m = re.search(r"static const (?:struct )?(\w+) %s\[\] = \{(.*?)\n\};" % re.escape(name), source, re.S)
    if not m:
        raise SystemExit("no esta la tabla " + name)
    body = re.sub(r"/\*.*?\*/|//[^\n]*", "", m.group(2), flags=re.S)
    body = body.replace("MASKDWORD", "0xffffffff")
    body = re.sub(r"\bBIT\((\d+)\)", lambda b: str(1 << int(b.group(1))), body)
    body = re.sub(r"\bGENMASK\((\d+), (\d+)\)",
                  lambda g: str((2 << int(g.group(1))) - (1 << int(g.group(2)))), body)
    kind = KIND[m.group(1)]
    if re.search(r"[^\s0-9a-fA-FxXuUlL,{}\-]", body):
        raise SystemExit("contenido inesperado en " + name)
    if kind == 1:
        values = [c_int(v) for v in re.findall(r"[^\s,{}]+", body)]
        return kind, len(values), struct.pack("<%dI" % len(values), *values)
    rows = [[c_int(v) for v in re.findall(r"[^\s,]+", r)] for r in re.findall(r"\{([^{}]*)\}", body)]
    if not rows or any(len(r) != 6 for r in rows):
        raise SystemExit("filas inesperadas en " + name)
    fmt = "<6I" if kind == 2 else "<5Bb"
    return kind, len(rows), b"".join(struct.pack(fmt, *r) for r in rows)


def main():
    src = Path(sys.argv[1])
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "firmware" / "wifi"
    main_h = (src / "main.h").read_text("utf-8")
    enum = re.search(r"enum rtw_chip_type \{(.*?)\}", main_h, re.S).group(1)
    ids = [v.strip() for v in enum.split(",") if v.strip()]
    refs = (ROOT / "src/wifi/rtw88/rtw_table_refs.cpp").read_text("utf-8")
    licence = (ROOT / "third_party/licenses/BSD-3-Clause-rtw88.txt").read_bytes().replace(b"\r\n", b"\n")
    for chip in CHIPS:
        text = (src / ("rtw%s_table.c" % chip)).read_text("utf-8")
        if text.splitlines()[0] != SPDX:
            raise SystemExit("rtw%s_table.c no admite BSD-3-Clause" % chip)
        names = re.search(r"refs_%s\[\] = \{(.*?)\n\};" % chip, refs, re.S).group(1)
        names = re.findall(r'\{ "(\w+)",', names)
        pos = HEADER + ENTRY * len(names)
        index, data = b"", b""
        for name in names:
            kind, rows, blob = table(text, "rtw%s_%s" % (chip, name))
            index += struct.pack("<%dsIII" % NAME, name.encode("ascii"), kind, rows, pos + len(data))
            data += blob + b"\0" * (-len(blob) % 4)
        body = index + data + licence
        total = HEADER + len(body)
        header = struct.pack("<4sIIIIIII", b"ALRT", VERSION, ids.index("RTW_CHIP_TYPE_" + chip.upper()),
                             len(names), total, zlib.crc32(body), pos + len(data), len(licence))
        path = out / ("rtw%s_tables.bin" % chip)
        path.write_bytes(header + body)
        print("%s: %d tablas, %d bytes" % (path.name, len(names), total))


if __name__ == "__main__":
    main()
