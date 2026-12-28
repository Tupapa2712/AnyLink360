#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Genera src/pad_types_sdl.h desde controller_list.h de SDL.

Uso: python scripts/gen_pad_types.py <controller_list.h> <commit de SDL> src/pad_types_sdl.h
"""
import re
import sys

TYPES = {
    "XBoxEliteController": "PADT_XONE", "PS5EdgeController": "PADT_PS5",
    "XBox360Controller": "PADT_X360", "XInputSwitchController": "PADT_X360",
    "XInputPS4Controller": "PADT_X360", "XBoxOneController": "PADT_XONE",
    "PS3Controller": "PADT_PS3", "PS4Controller": "PADT_PS4", "PS5Controller": "PADT_PS5",
    "SwitchProController": "PADT_SWITCH", "SwitchJoyConLeft": "PADT_SWITCH",
    "SwitchJoyConRight": "PADT_SWITCH", "SwitchJoyConPair": "PADT_SWITCH",
    "SwitchInputOnlyController": "PADT_SWITCH_INPUT",
}
ROW = re.compile(r"^\s*\{\s*MAKE_CONTROLLER_ID\s*\(\s*(0[xX][0-9a-fA-F]+)\s*,\s*(0[xX][0-9a-fA-F]+)\s*\)"
                 r"\s*,\s*k_eControllerType_(\w+)")


def main(src, commit, dst):
    groups, seen, skipped = {}, set(), {}
    for line in open(src, encoding="utf-8"):
        m = ROW.match(line)
        if not m:
            continue
        vid, pid, kind = int(m.group(1), 16), int(m.group(2), 16), m.group(3)
        if kind not in TYPES:
            skipped[kind] = skipped.get(kind, 0) + 1
            continue
        # 0000:0000 no identifica nada; los Joy-Con 2 usan otro protocolo.
        if vid == 0 or (vid == 0x057E and pid in (0x2066, 0x2067, 0x2068)):
            continue
        if (vid, pid) in seen:  # SDL usa la primera coincidencia
            continue
        seen.add((vid, pid))
        groups.setdefault((vid, TYPES[kind]), []).append(pid)
    keys = sorted(groups, key=lambda k: (k[0], k[1]))
    out = [
        "// SPDX-License-Identifier: Zlib",
        "// Copyright (C) Valve Corporation",
        "//",
        "// VERSION MODIFICADA: tabla compacta generada por scripts/gen_pad_types.py desde",
        "// src/joystick/controller_list.h de SDL (commit %s)." % commit,
        "// Solo VID, PID y tipo; no es el archivo original. Licencia: third_party/licenses/Zlib-SDL.txt",
        "#pragma once",
        "",
        '#include "bt_chipset_db.h"',
        "",
        "enum PadType {",
        "    PADT_UNKNOWN = 0, PADT_X360, PADT_XONE, PADT_PS3, PADT_PS4, PADT_PS5,",
        "    PADT_SWITCH, PADT_SWITCH_INPUT",
        "};",
        "",
        "// Los PID de cada grupo van seguidos en kPadPids, en el mismo orden.",
        "struct PadTypeGroup { u16 vid; u8 type; u8 count; };",
        "static const PadTypeGroup kPadGroups[] = {",
    ]
    pids, line = [], "   "
    for vid, kind in keys:
        ids = sorted(groups[(vid, kind)])
        assert len(ids) < 256
        item = " { 0x%04Xu, %s, %du }," % (vid, kind, len(ids))
        if len(line) + len(item) > 110:
            out.append(line)
            line = "   "
        line += item
        pids += ids
    out += [line, "};", "static const u16 kPadPids[] = {"]
    for i in range(0, len(pids), 12):
        out.append("    " + " ".join("0x%04X," % p for p in pids[i:i + 12]))
    out += [
        "};",
        "",
        "static inline u8 PadType_Lookup(u16 vid, u16 pid) {",
        "    unsigned at = 0u;",
        "    for (unsigned g = 0u; g < sizeof(kPadGroups) / sizeof(kPadGroups[0]); ++g) {",
        "        if (kPadGroups[g].vid == vid) {",
        "            for (unsigned i = 0u; i < kPadGroups[g].count; ++i) {",
        "                if (kPadPids[at + i] == pid) return kPadGroups[g].type;",
        "            }",
        "        }",
        "        at += kPadGroups[g].count;",
        "    }",
        "    return PADT_UNKNOWN;",
        "}",
        "",
    ]
    with open(dst, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    print("%d mandos, %d grupos, %d bytes; sin usar: %s"
          % (len(pids), len(keys), len(pids) * 2 + len(keys) * 4, skipped))


if __name__ == "__main__":
    main(*sys.argv[1:4])
