# SPDX-License-Identifier: GPL-3.0-or-later
# Letras chinas del Manager, del panel de la Guia y de los avisos de la consola.
# Uso: python scripts/gen_cjk.py CARPETA   (pip install pillow fonttools opencc-python-reimplemented)
# CARPETA, fuera del repo, lleva:
#   NotoSansSC.ttf            google/fonts, ofl/notosanssc (OFL 1.1)
#   BoutiqueBitmap9x9.ttf     BoutiqueBitmap9x9_1.93.ttf (docs/THIRD_PARTY_NOTICES.txt)
#   XenonCLatin.ttf           opcional: la de la consola en chino, del SDK; solo se comprueba
# Escribe manager/manager_cjk.h, src/ampjack/xbox360/hud_cjk.h, hud_cjk_map.h, src/cjk_trad.h y los
# codigos del bloque ZH de hud_text.h (los saca de sus comentarios). Tras cambiar un texto chino,
# otra vez; las pruebas de host dicen si falta alguna letra.
import os
import re
import sys

from fontTools.ttLib import TTFont
from opencc import OpenCC
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
HEAD = "// SPDX-License-Identifier: GPL-3.0-or-later\n// GENERADO por scripts/gen_cjk.py. No editar.\n"
CELL = 24       # Manager: 24 x 24 puntos con 4 niveles
HUD = 9         # panel: 9 x 9 puntos
# Cambios de letra que dependen de la palabra y que OpenCC no puede acertar una a una.
TRAD = {"后": "後", "里": "裡", "台": "台", "复": "復", "系": "系", "制": "制", "面": "面", "准": "準"}


def path(rel):
    return os.path.join(ROOT, *rel.split("/"))


def read(rel):
    with open(path(rel), encoding="utf-8-sig", newline="") as f:
        return f.read().replace("\r\n", "\n")


def write(rel, text):
    crlf = bom = False
    if os.path.exists(path(rel)):
        with open(path(rel), "rb") as f:
            old = f.read()
        crlf, bom = b"\r\n" in old, old.startswith(b"\xef\xbb\xbf")
    data = (text.replace("\n", "\r\n") if crlf else text).encode("utf-8")
    with open(path(rel), "wb") as f:
        f.write((b"\xef\xbb\xbf" if bom else b"") + data)


def wide(c):
    return 0x3000 <= ord(c) <= 0x9FFF or 0xFF00 <= ord(c) <= 0xFF60


def level1():
    # GB2312: signos (filas 1 y 3) y las 3755 letras de uso corriente (filas 16 a 55).
    out = set()
    for row in [1, 3] + list(range(16, 56)):
        for col in range(1, 95):
            try:
                c = bytes([0xA0 + row, 0xA0 + col]).decode("gb2312")
            except UnicodeDecodeError:
                continue
            if wide(c):
                out.add(c)
    return out


def rows(values, fmt, per):
    lines = []
    for i in range(0, len(values), per):
        lines.append("    " + ", ".join(fmt % v for v in values[i:i + per]))
    return ",\n".join(lines)


def need(have, wanted, what):
    miss = sorted(c for c in wanted if ord(c) not in have)
    if miss:
        sys.exit("%s no tiene: %s" % (what, " ".join(miss)))


def manager(fonts):
    noto = os.path.join(fonts, "NotoSansSC.ttf")
    text = read("manager/i18n.cpp")
    used = {c for c in "".join(re.findall(r'L"((?:[^"\\]|\\.)*)"', text)) if wide(c)}
    chars = sorted(used | level1())
    need(TTFont(noto).getBestCmap(), chars, "Noto Sans SC")
    font = ImageFont.truetype(noto, CELL)
    font.set_variation_by_axes([500])
    words = []
    for c in chars:
        im = Image.new("L", (CELL, CELL), 0)
        ImageDraw.Draw(im).text((0, 21), c, font=font, fill=255, anchor="ls")
        bits = 0
        for v in im.tobytes():
            bits = (bits << 2) | ((v * 3 + 127) // 255)
        total = CELL * CELL * 2
        words += [(bits >> (total - 32 * (k + 1))) & 0xFFFFFFFF for k in range(total // 32)]
    write("manager/manager_cjk.h", HEAD +
          "// Noto Sans SC Medium, (c) 2014-2021 Adobe, SIL OFL 1.1 (docs/THIRD_PARTY_NOTICES.txt). Las letras de\n"
          "// los textos y el nivel 1 de GB2312, para nombres de redes y mandos. 24 x 24, 2 bits por punto.\n"
          "#pragma once\n\n"
          "enum { MANAGER_CJK_COUNT = %d, MANAGER_CJK_SIZE = %d, MANAGER_CJK_WORDS = %d };\n\n" %
          (len(chars), CELL, CELL * CELL // 16) +
          "static const unsigned short kManagerCjkCp[MANAGER_CJK_COUNT] = {\n" +
          rows([ord(c) for c in chars], "0x%04X", 16) + "\n};\n\n"
          "static const unsigned int kManagerCjkBits[MANAGER_CJK_COUNT * MANAGER_CJK_WORDS] = {\n" +
          rows(words, "0x%X", 12) + "\n};\n")
    return used, len(chars)


def lang_texts():
    block = read("src/lang_texts.h").split("// ------------------------------------------------------------------ ZH")[1].split("\n    }", 1)[0]
    return {k: v for v, k in re.findall(r'L"((?:[^"\\]|\\.)*)", // (LT_\w+)', block)}


def hud(fonts, lt):
    rel = "src/ampjack/xbox360/hud_text.h"
    text = read(rel)
    head, rest = text.split("\t{ /* ZH", 1)
    body, tail = rest.split("\n\t},", 1)
    words = re.findall(r'^\t\t"[^\n]*", /\* (.*?) \*/$', body, re.M)
    chars = {c for t in words for c in t if wide(c)}
    # El panel de pestanas pinta tambien textos de lang_texts.h.
    chars |= {c for k, v in lt.items() if k.startswith(("LT_PN_", "LT_GP_")) for c in v if wide(c)}
    chars = sorted(chars)
    if len(chars) > 32 * 128:
        sys.exit("demasiadas letras para el panel")
    name = os.path.join(fonts, "BoutiqueBitmap9x9.ttf")
    need(TTFont(name).getBestCmap(), chars, "Boutique Bitmap 9x9")
    font = ImageFont.truetype(name, 10)
    out = []
    for c in chars:
        big = Image.new("1", (30, 30), 0)
        ImageDraw.Draw(big).text((10, 20), c, font=font, fill=1, anchor="ls")
        box = big.getbbox()
        if box[0] < 10 or box[2] > 10 + HUD or box[1] < 13 or box[3] > 13 + HUD:
            sys.exit("%s se sale de 9 x 9: %s" % (c, box))
        bits = 0
        for y in range(HUD):
            for x in range(HUD):
                bits = (bits << 1) | (1 if big.getpixel((10 + x, 13 + y)) else 0)
        bits <<= 7
        out.append("\t{ %s }, /* %s */" % (", ".join("0x%02X" % (bits >> (80 - 8 * k) & 0xFF) for k in range(11)), c))
    write("src/ampjack/xbox360/hud_cjk.h",
          "// SPDX-License-Identifier: GPL-3.0-or-later\n"
          "/* Generated by scripts/gen_cjk.py: do not edit. Boutique Bitmap 9x9 1.93, (c) 2020-2026 Cen-cyun Liu and\n"
          " * Luke Liu (docs/THIRD_PARTY_NOTICES.txt): only the characters the panel shows, 9 x 9, the first dot in\n"
          " * the top bit. Character k is the bytes 0xC0 | k >> 7, 0x80 | (k & 0x7F), and takes two cells. */\n"
          "#ifndef HUD_CJK_H\n#define HUD_CJK_H\n\n#define HC_COUNT %d\n#define HC_SIZE 9\n\n"
          "static const u8 HC_FONT[HC_COUNT][11] = {\n%s\n};\n\n#endif\n" % (len(chars), "\n".join(out)))
    write("src/ampjack/xbox360/hud_cjk_map.h", HEAD +
          "// Los caracteres de HC_FONT (hud_cjk.h), en su orden.\n#pragma once\n\n"
          "static const unsigned short kHudCjkCp[%d] = {\n%s\n};\n" % (len(chars), rows([ord(c) for c in chars], "0x%04X", 12)))

    def code(t):
        s = ""
        for c in t:
            if wide(c):
                k = chars.index(c)
                s += "\\%03o\\%03o" % (0xC0 | k >> 7, 0x80 | (k & 0x7F))
            elif c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-%+:/.<> ":
                s += c
            elif c in "',":
                s += "\\%03o" % (0x80 + "',".index(c))
            elif c in "?()_":
                s += "\\%03o" % (0x80 + 47 + "?()_".index(c))
            else:
                sys.exit("hud_text.h: %r no tiene letra (%s)" % (c, t))
        return s
    body = re.sub(r'^\t\t"[^\n]*", /\* (.*?) \*/$',
                  lambda m: '\t\t"%s", /* %s */' % (code(m.group(1)), m.group(1)), body, flags=re.M)
    write(rel, head + "\t{ /* ZH" + body + "\n\t}," + tail)
    return len(chars)


def system(fonts, lt):
    # Salvo en chino simplificado, la consola solo trae letras chinas tradicionales o japonesas.
    cc = OpenCC("s2t")
    # Los LT_PN_ solo salen en el panel, con su propia letra.
    used = sorted({c for k, v in lt.items() if not k.startswith("LT_PN_") for c in v if wide(c)})
    pairs = []
    for c in used:
        t = TRAD.get(c) or cc.convert(c)
        if len(t) != 1:
            sys.exit("%s pasa a %s" % (c, t))
        try:
            jis = len(t.encode("euc_jp")) == 2
        except UnicodeEncodeError:
            jis = False
        if not jis:
            sys.exit("%s (%s) no esta en JIS X 0208: cambiar la redaccion" % (t, c))
        c.encode("gb2312")
        if t != c:
            pairs.append((c, t))
    latin = os.path.join(fonts, "XenonCLatin.ttf")
    if os.path.exists(latin):
        need(TTFont(latin).getBestCmap(), {t for _, t in pairs} | {c for c in used if c not in dict(pairs)}, "XenonCLatin")
    write("src/cjk_trad.h", HEAD +
          "// Letra simplificada y su tradicional, solo las de lang_texts.h y ordenadas (cjk_system.h).\n#pragma once\n\n"
          "static const unsigned short kCjkTrad[%d][2] = {\n%s\n};\n" % (len(pairs),
          rows(["{ 0x%04X, 0x%04X }" % (ord(a), ord(b)) for a, b in pairs], "%s", 5)))
    return pairs


def main():
    if len(sys.argv) != 2:
        sys.exit("uso: python scripts/gen_cjk.py CARPETA_DE_FUENTES")
    sys.stdout.reconfigure(encoding="utf-8")
    lt = lang_texts()
    used, total = manager(sys.argv[1])
    n = hud(sys.argv[1], lt)
    pairs = system(sys.argv[1], lt)
    print("Manager: %d letras (%d en los textos). Panel: %d. Avisos: %d pasan a tradicional" % (total, len(used), n, len(pairs)))
    print(" ".join(a + b for a, b in pairs))


main()
