# SPDX-License-Identifier: GPL-3.0-or-later
# src/lang_texts.h -> src/lang_utf8.inc: los textos de cada idioma en UTF-8 y comprimidos.
# Los abre Lang_Unpack (lang.cpp). Uso: python scripts/gen_lang.py [--check]
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SRC = os.path.join(ROOT, "src", "lang_texts.h")
OUT = os.path.join(ROOT, "src", "lang_utf8.inc")


def names():
    with open(os.path.join(ROOT, "src", "lang.h"), encoding="utf-8-sig") as f:
        body = re.search(r"enum LangText \{(.*?)LT_COUNT", f.read(), re.S).group(1)
    return re.findall(r"\bLT_\w+", body)


def unescape(s):
    table = {"n": "\n", "t": "\t", "\\": "\\", '"': '"'}

    def one(m):
        if m.group(1) not in table:
            sys.exit("escape sin soporte: \\" + m.group(1))
        return table[m.group(1)]
    return re.sub(r"\\(.)", one, s)


MIN_COPY, LEN_BITS = 3, 5


def distance_bits(pos):
    return max(1, (pos - 1).bit_length())


# Bit 0 y 8 bits: un byte. Bit 1, distancia - 1 (los bits que pida la posicion) y
# longitud - 3 (5 bits): copia de lo ya escrito. El bit alto de cada byte va primero.
def pack(data):
    n = len(data)
    best = [(0, 1, 0)] * (n + 1)        # coste hasta el final, longitud, distancia
    for i in range(n - 1, -1, -1):
        cost, length, dist = best[i + 1][0] + 9, 1, 0
        top = min(MIN_COPY + (1 << LEN_BITS) - 1, n - i)
        at, size = -1, MIN_COPY
        while size <= top:
            at = data.rfind(data[i:i + size], 0, i + size - 1)
            if at < 0:
                break
            c = best[i + size][0] + 1 + distance_bits(i) + LEN_BITS
            if c < cost:
                cost, length, dist = c, size, i - at
            size += 1
        best[i] = (cost, length, dist)
    bits, i = "", 0
    while i < n:
        _, length, dist = best[i]
        if dist:
            bits += "1" + format(dist - 1, "0%db" % distance_bits(i)) + format(length - MIN_COPY, "0%db" % LEN_BITS)
        else:
            bits += "0" + format(data[i], "08b")
        i += length
    bits += "0" * (-len(bits) % 8)
    return bytes(int(bits[k:k + 8], 2) for k in range(0, len(bits), 8))


def unpack(packed, n):
    bits, at, out = "".join(format(b, "08b") for b in packed), 0, bytearray()

    def take(count):
        nonlocal at
        at += count
        return int(bits[at - count:at], 2)
    while len(out) < n:
        if take(1):
            dist = take(distance_bits(len(out))) + 1
            for _ in range(take(LEN_BITS) + MIN_COPY):
                out.append(out[-dist])
        else:
            out.append(take(8))
    return bytes(out)


def main():
    with open(SRC, encoding="utf-8-sig") as f:
        text = f.read()
    ids = names()
    langs = re.findall(r"// -{10,} (\w\w)\n(.*?)\n    \}", text, re.S)
    if len(langs) != 9:
        sys.exit("se esperaban 9 idiomas, hay %d" % len(langs))
    lines = ["// SPDX-License-Identifier: GPL-3.0-or-later",
             "// GENERADO por scripts/gen_lang.py a partir de lang_texts.h. No editar."]
    sizes = []
    for code, body in langs:
        rows = re.findall(r'^\s*L"((?:[^"\\]|\\.)*)", // (LT_\w+)$', body, re.M)
        if [r[1] for r in rows] != ids:
            sys.exit("%s: los textos no siguen el orden de enum LangText" % code)
        plain = b""
        for raw, name in rows:
            value = unescape(raw)
            if any(ord(c) > 0xFFFF or c == "\0" for c in value):
                sys.exit("%s %s: caracter fuera del plano basico" % (code, name))
            plain += value.encode("utf-8") + b"\0"
        packed = pack(plain)
        if unpack(packed, len(plain)) != plain:
            sys.exit("%s: lo comprimido no sale igual" % code)
        sizes.append((len(plain), len(packed)))
        lines.append("static const unsigned char kLang%s[] = {" % code)
        for k in range(0, len(packed), 24):
            lines.append("    " + ",".join("%d" % b for b in packed[k:k + 24]) + ",")
        lines.append("};")
    lines.append("static const LangPack kLangPack[LANG_COUNT] = {")
    for (code, _), (raw, small) in zip(langs, sizes):
        lines.append("    { kLang%s, %du, %du }," % (code, small, raw))
    lines.append("};")
    data = ("\r\n".join(lines) + "\r\n").encode("ascii")
    if "--check" in sys.argv:
        with open(OUT, "rb") as f:
            sys.exit(0 if f.read().replace(b"\r\n", b"\n") == data.replace(b"\r\n", b"\n") else "lang_utf8.inc no esta al dia")
    with open(OUT, "wb") as f:
        f.write(data)
    print("%s: %d textos x %d idiomas, %d bytes en %d" % (
        os.path.basename(OUT), len(ids), len(langs), sum(s[0] for s in sizes), sum(s[1] for s in sizes)))


main()
