# SPDX-License-Identifier: GPL-3.0-or-later
# src/lang_texts.h -> src/lang_utf8.inc (UTF-8 con escapes: el compilador convierte los
# literales normales a la pagina ANSI). Uso: python scripts/gen_lang.py [--check]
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


def literal(text):
    out = ""
    for b in text.encode("utf-8"):
        c = chr(b)
        if 32 <= b < 127 and c not in '"\\?':
            out += c
        else:
            out += "\\%03o" % b
    return out + "\\000"


def main():
    with open(SRC, encoding="utf-8-sig") as f:
        text = f.read()
    ids = names()
    langs = re.findall(r"// -{10,} (\w\w)\n(.*?)\n    \}", text, re.S)
    if len(langs) != 7:
        sys.exit("se esperaban 7 idiomas, hay %d" % len(langs))
    lines = ["// SPDX-License-Identifier: GPL-3.0-or-later",
             "// GENERADO por scripts/gen_lang.py a partir de lang_texts.h. No editar."]
    for code, body in langs:
        rows = re.findall(r'^\s*L"((?:[^"\\]|\\.)*)", // (LT_\w+)$', body, re.M)
        if [r[1] for r in rows] != ids:
            sys.exit("%s: los textos no siguen el orden de enum LangText" % code)
        lines.append("static const char kLang%s[] =" % code)
        for raw, name in rows:
            value = unescape(raw)
            if any(ord(c) > 0xFFFF or c == "\0" for c in value):
                sys.exit("%s %s: caracter fuera del plano basico" % (code, name))
            lines.append('    "%s"' % literal(value))
        lines[-1] += ";"
    # El cero final del propio literal no cuenta.
    lines.append("static const char* const kLangUtf8[LANG_COUNT] = { %s };" % ", ".join("kLang" + c for c, _ in langs))
    lines.append("static const unsigned kLangUtf8Bytes[LANG_COUNT] = { %s };" %
                 ", ".join("sizeof(kLang%s) - 1u" % c for c, _ in langs))
    data = ("\r\n".join(lines) + "\r\n").encode("ascii")
    if "--check" in sys.argv:
        with open(OUT, "rb") as f:
            sys.exit(0 if f.read().replace(b"\r\n", b"\n") == data.replace(b"\r\n", b"\n") else "lang_utf8.inc no esta al dia")
    with open(OUT, "wb") as f:
        f.write(data)
    print("%s: %d textos x %d idiomas" % (os.path.basename(OUT), len(ids), len(langs)))


main()
