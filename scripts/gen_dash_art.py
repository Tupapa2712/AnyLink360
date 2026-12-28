#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Dibuja las imagenes de AnyLink 360 para los dashboards. Sin numero de version: valen para todas.

    python scripts/gen_dash_art.py [--out CARPETA] [--captures CARPETA] [--sheet HOJA.png] [--only banner,icono]

Escribe en aurora_assets/propuesta_v6: los SVG (src/), los PNG y JPG de cada tamano, los .asset
de Aurora y nxeart. NO toca las imagenes que van en el paquete: eso lo hace, cuando se apruebe,
scripts/activate_dash_art.py.

Todo el dibujo es propio. Las letras son Chakra Petch y Barlow (SIL OFL 1.1, tools/_art_src/fonts)
y en los SVG van ya trazadas. Hace falta Pillow y Edge o Chrome, que solo pinta el SVG.
--sheet: solo compone la hoja de antes y despues con lo que ya esta hecho.
--captures: carpeta con las pantallas del Manager que pinta tests/host/dash_captures.cmd; sin
ella se usan las que ya hay en la propuesta.
"""
import argparse
import io
import math
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

import dash_asset as da

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "aurora_assets" / "propuesta_v6"
FONTS = ROOT / "tools" / "_art_src" / "fonts"
FEATURES = (("pad", "Controllers"), ("phones", "Headphones"), ("keys", "Keyboard & mouse"))
SHOTS = ("hub", "audio", "controls", "tester")          # capturas, en el orden en que salen
BROWSERS = [r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
            r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
            r"C:\Program Files\Google\Chrome\Application\chrome.exe"]

NAME = da.Font(FONTS / "ChakraPetch-SemiBold.ttf")
TEXT = da.Font(FONTS / "Barlow-SemiBold.ttf")


def f(v):
    return ("%.2f" % v).rstrip("0").rstrip(".")


# ---------------------------------------------------------------- piezas
DEFS = """
<radialGradient id="orb" cx=".5" cy=".5" r=".5" fx=".5" fy=".80">
 <stop offset="0" stop-color="#E9FF8A"/><stop offset=".24" stop-color="#A6E82E"/><stop offset=".55" stop-color="#43B52A"/>
 <stop offset=".82" stop-color="#1C8528"/><stop offset="1" stop-color="#0C5A1E"/></radialGradient>
<radialGradient id="halo"><stop offset="0" stop-color="#B8F23A" stop-opacity=".75"/><stop offset=".55" stop-color="#6CD42F" stop-opacity=".32"/>
 <stop offset="1" stop-color="#3FAE2B" stop-opacity="0"/></radialGradient>
<linearGradient id="gloss" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FAFFE9" stop-opacity=".95"/>
 <stop offset=".5" stop-color="#D2FF9A" stop-opacity=".42"/><stop offset="1" stop-color="#C4FF7A" stop-opacity=".10"/></linearGradient>
<linearGradient id="rim" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".95"/>
 <stop offset=".45" stop-color="#CFF78A" stop-opacity=".35"/><stop offset="1" stop-color="#E4FF8A" stop-opacity=".85"/></linearGradient>
<linearGradient id="mark" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#E3FBD0"/></linearGradient>
<linearGradient id="ring" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#9BE22B"/><stop offset=".45" stop-color="#fff"/>
 <stop offset="1" stop-color="#D9FF7A"/></linearGradient>
<linearGradient id="ringb" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#5DBB2E"/><stop offset="1" stop-color="#B7EE5A"/></linearGradient>
<radialGradient id="node" cx=".38" cy=".30" r=".75"><stop offset="0" stop-color="#fff"/><stop offset=".45" stop-color="#E6FF9C"/>
 <stop offset="1" stop-color="#86CF22"/></radialGradient>
<linearGradient id="word" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#DDF8CC"/></linearGradient>
<clipPath id="orbclip"><circle r="98"/></clipPath>
<clipPath id="orbclip2"><circle r="98" cy="13"/></clipPath><clipPath id="fr"><rect x="-200" y="0" width="400" height="100"/></clipPath><clipPath id="ba"><rect x="-200" y="-100" width="400" height="100.3"/></clipPath>
"""

TILT, RX, RY, LIFT = -19, 148, 36, -13


def orbit(w):
    """La orbita entera: dos elipses descentradas, para que por delante sea mas gruesa."""
    def e(rx, ry, cy, s):
        return "M%s %sA%s %s 0 1 %d %s %sA%s %s 0 1 %d %s %sZ" % tuple(
            [f(-rx), f(cy), f(rx), f(ry), s, f(rx), f(cy), f(rx), f(ry), s, f(-rx), f(cy)])
    return e(RX, RY, 0, 1) + e(RX - w * .30, RY - w * .72, -w * .28, 0)


def emblem(cx, cy, r, ring=9.0, halo=True, mark=21.0):
    """La marca: una A dentro de un orbe; la orbita es su travesano y lleva un nodo."""
    a = math.radians(-38)
    nx, ny = RX * math.cos(a), RY * math.sin(a)
    out = ['<g transform="translate(%s %s) scale(%s)">' % (f(cx), f(cy), f(r / 100.0) if r >= 1 else r)]
    if halo:
        out.append('<circle r="190" fill="url(#halo)"/>')
    out.append('<g transform="translate(0 %d) rotate(%d)" clip-path="url(#ba)"><path d="%s" fill="url(#ringb)"/></g>' % (LIFT, TILT, orbit(ring)))
    out.append('<circle r="100" fill="url(#orb)"/>')
    out.append('<g clip-path="url(#orbclip)">'
               '<path d="M-47 50L0 -54L47 50" fill="none" stroke="#063414" stroke-opacity=".45" stroke-width="%s" '
               'stroke-linejoin="round" stroke-linecap="round" transform="translate(0 5)"/>'
               '<path d="M-47 50L0 -54L47 50" fill="none" stroke="url(#mark)" stroke-width="%s" stroke-linejoin="round" '
               'stroke-linecap="round"/>'
               '<path d="M-92 -18C-60 -2 -30 2 0 -4S62 -26 94 -30V-110H-92Z" fill="url(#gloss)" opacity=".62"/></g>' % (f(mark), f(mark)))
    out.append('<circle r="97.5" fill="none" stroke="url(#rim)" stroke-width="4"/>')
    out.append('<g transform="translate(0 %d) rotate(%d)"><g clip-path="url(#orbclip2)"><path d="%s" fill="#063414" fill-opacity=".38" '
               'transform="translate(0 6)" clip-path="url(#fr)"/></g><path d="%s" fill="url(#ring)" clip-path="url(#fr)"/>'
               '<circle cx="%s" cy="%s" r="%s" fill="url(#node)"/></g>'
               % (LIFT, TILT, orbit(ring), orbit(ring), f(nx), f(ny), f(ring * 1.45 + 1)))
    out.append('</g>')
    return "".join(out)


def blades(w, h, cx, n=5, step=.105, r=1.25, white=.5, side=1):
    """Hojas curvas de cristal que entran por un lado: el canto recoge la luz y se apaga hacia dentro."""
    out = []
    R = h * r
    for i in range(n):
        x = cx + side * (R + i * step * h * (1 + i * .16))
        out.append('<circle cx="%s" cy="%s" r="%s" fill="url(#blade)" opacity="%s"/>'
                   '<circle cx="%s" cy="%s" r="%s" fill="none" stroke="#F6FFE6" stroke-opacity="%s" stroke-width="%s"/>'
                   % (f(x), f(h * .56), f(R), f(white * (1 - i / (n + 1.5))), f(x), f(h * .56), f(R), f(min(1, white * 1.5) * (1 - i / (n + 1.5))),
                      f(max(.8, h / 560.0))))
    return "".join(out)


def blade_defs():
    return ('<radialGradient id="blade"><stop offset=".72" stop-color="#6FD62C" stop-opacity="0"/><stop offset=".92" stop-color="#8DEB45" stop-opacity=".26"/>'
            '<stop offset="1" stop-color="#E6FFC4" stop-opacity=".62"/></radialGradient>')


ICONS = {   # rejilla de 48, trazo
    "pad": '<path d="M15 13.5H33C39 13.5 41.5 18 43 25.5C44.3 32 43.5 37 39.8 37C36.6 37 35 32 31 30.5H17C13 32 11.4 37 8.2 37C4.5 37 3.7 32 5 25.5C6.500 18 9 13.500 15 13.500Z"/>'
           '<path d="M16 18.500V25.500M12.500 22H19.500"/><circle cx="32" cy="19.800" r="1.700" class="s"/><circle cx="35.500" cy="24" r="1.700" class="s"/>',
    "phones": '<path d="M8 28V24A16 16 0 0 1 40 24V28"/><rect x="5.500" y="26.500" width="8" height="13" rx="3.500"/>'
              '<rect x="34.500" y="26.500" width="8" height="13" rx="3.500"/>',
    "keys": '<rect x="3.500" y="16" width="27" height="17" rx="3"/><path d="M9 21.500H9.100M14 21.500H14.100M19 21.500H19.100M24.500 21.500H24.600M10.500 27.500H23.500"/>'
            '<rect x="35" y="14.500" width="10" height="20" rx="5"/><path d="M40 19V22"/>',
}


def icon(name, x, y, size, color="#fff", width=2.8):
    return ('<g transform="translate(%s %s) scale(%s)" fill="none" stroke="%s" stroke-width="%s" stroke-linecap="round" stroke-linejoin="round">%s</g>'
            % (f(x), f(y), size / 48.0, color, width, ICONS[name].replace('class="s"', 'fill="%s" stroke="none"' % color)))


def text(font, s, x, y, size, fill="#fff", anchor="start", track=0.0, extra=""):
    d, w = font.path(s, size, track)
    x -= {"start": 0, "middle": w / 2, "end": w}[anchor]
    return '<path transform="translate(%s %s)" d="%s" fill="%s"%s/>' % (f(x), f(y), d, fill, " " + extra if extra else "")


def wordmark(x, y, size, anchor="start", shadow=True, num="#C8F24A", fill="url(#word)"):
    """AnyLink 360 en una linea; el numero, en lima, como los titulos del Manager."""
    gap = size * .26
    w1, w2 = NAME.width("AnyLink", size, -.005), NAME.width("360", size, 0)
    total = w1 + gap + w2
    x -= {"start": 0, "middle": total / 2, "end": total}[anchor]
    out = ""
    if shadow:
        for dy, op in ((.05, .30), (.025, .35)):
            out += '<g opacity="%s">%s%s</g>' % (op, text(NAME, "AnyLink", x, y + size * dy, size, "#02210B", track=-.005),
                                               text(NAME, "360", x + w1 + gap, y + size * dy, size, "#02210B"))
    return out + text(NAME, "AnyLink", x, y, size, fill, track=-.005) + text(NAME, "360", x + w1 + gap, y, size, num)


def wordmark_width(size):
    return NAME.width("AnyLink", size, -.005) + size * .26 + NAME.width("360", size, 0)


def svg(w, h, body, defs=""):
    return ('<?xml version="1.0" encoding="UTF-8"?>\n<!-- SPDX-License-Identifier: GPL-3.0-or-later. Generado por scripts/gen_dash_art.py. -->\n'
            '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d"><defs>%s%s%s</defs>%s</svg>\n'
            % (w, h, w, h, DEFS, blade_defs(), defs, body))


def field(w, h, gx, gy, reach, light=1.0):
    """Fondo: verde con la luz donde va el orbe."""
    d = ('<radialGradient id="fd" gradientUnits="userSpaceOnUse" cx="%s" cy="%s" r="%s"><stop offset="0" stop-color="#5DBB28"/>'
         '<stop offset=".26" stop-color="#2A8A28"/><stop offset=".60" stop-color="#0D4A1D"/><stop offset="1" stop-color="#04200D"/></radialGradient>'
         % (f(gx), f(gy), f(reach)))
    return d, '<rect width="%d" height="%d" fill="#04200D"/><rect width="%d" height="%d" fill="url(#fd)" opacity="%s"/>' % (w, h, w, h, light)


# ---------------------------------------------------------------- laminas
def art_icon(small=False):
    """small: para 64 y 128, con trazos mas gruesos y el orbe mas grande."""
    d = ('<clipPath id="tile"><rect x="6" y="6" width="500" height="500" rx="92"/></clipPath>'
         '<radialGradient id="tl" cx=".5" cy=".5" r=".72"><stop offset="0" stop-color="#3FA52A"/><stop offset=".6" stop-color="#0F5220"/>'
         '<stop offset="1" stop-color="#04240F"/></radialGradient>')
    e = emblem(254, 262, 172, ring=17, mark=30) if small else emblem(254, 260, 160, ring=12, mark=24)
    b = ('<g clip-path="url(#tile)"><rect width="512" height="512" fill="url(#tl)"/>%s</g>'
         '<rect x="10" y="10" width="492" height="492" rx="88" fill="none" stroke="url(#rim)" stroke-width="%d"/>' % (e, 10 if small else 7))
    return svg(512, 512, b, d)


def art_banner(w, h):
    d, bg = field(w, h, h * .62, h * .5, w * .62)
    x, room = h * 1.20, w - h * 1.73
    size = min(h * .40, room / (wordmark_width(100) / 100.0))
    line = "Controllers, headphones, keyboard & mouse"
    sub = min(h * .142, room / (TEXT.width(line, 100, .01) / 100.0))
    end = x + max(wordmark_width(size), TEXT.width(line, sub, .01) + size * .03)
    b = bg + blades(w, h, end + h * .16, n=3, step=.20, r=2.2, white=.34)       # las hojas, sin pisar el texto
    b += emblem(h * .60, h * .52, h * .315, ring=11, mark=23)
    b += wordmark(x, h * .57, size) + text(TEXT, line, x + size * .03, h * .57 + size * .30 + sub, sub, "#E6FAD6", track=.01)
    return svg(w, h, b, d)


def art_background(w=1920, h=1080):
    """Sin texto y oscuro a la izquierda: encima van las listas del dashboard."""
    d, bg = field(w, h, w * .73, h * .46, w * .74, .82)
    b = bg + blades(w, h, w * .52, n=6, step=.15, r=1.05, white=.34)
    b += emblem(w * .73, h * .47, h * .20)
    return svg(w, h, b, d)


def chips(cx, cy, gap, r):
    """Los tres rasgos, cada uno en su burbuja."""
    out, x = "", cx - gap * (len(FEATURES) - 1) / 2.0
    for ic, _ in FEATURES:
        out += bubble(x, cy, r) + icon(ic, x - r * .62, cy - r * .62, r * 1.24)
        x += gap
    return out


def bubble(x, y, r):
    return ('<circle cx="%s" cy="%s" r="%s" fill="url(#bub)" stroke="#F4FFE2" stroke-opacity=".70" stroke-width="%s"/>'
            % (f(x), f(y), f(r), f(r * .055)))


BUBBLE = ('<linearGradient id="bub" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".42"/>'
          '<stop offset=".5" stop-color="#E9FFD0" stop-opacity=".14"/><stop offset="1" stop-color="#C8F24A" stop-opacity=".26"/></linearGradient>')


def front(x, y, w, h):
    """Cara de la caratula dentro de un recorte."""
    tall = h / float(w) > 1.3
    ey, wy, cy = (.365, .725, .855) if tall else (.365, .765, .900)
    k = w if tall else w * .93
    b = '<g transform="translate(%s %s)"><g clip-path="url(#front)"><rect width="%d" height="%d" fill="url(#ff)"/>' % (f(x), f(y), w, h)
    b += blades(w, h, w * .40, n=6, step=.10, r=.88, white=.50)
    b += '<rect y="%s" width="%d" height="%s" fill="url(#foot)"/>' % (f(h * .52), w, f(h * .48))
    b += emblem(w * .5, h * ey, k * .255)
    b += wordmark(w * .5, h * wy, k * .148, "middle")
    b += chips(w * .5, h * cy, k * .205, k * .066)
    d = BUBBLE + ('<clipPath id="front"><rect width="%d" height="%d"/></clipPath><radialGradient id="ff" gradientUnits="userSpaceOnUse" cx="%s" cy="%s" r="%s">'
         '<stop offset="0" stop-color="#7ED02B"/><stop offset=".30" stop-color="#359828"/><stop offset=".66" stop-color="#125A20"/>'
         '<stop offset="1" stop-color="#073515"/></radialGradient><linearGradient id="foot" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#04200D" stop-opacity="0"/>'
         '<stop offset=".40" stop-color="#04200D" stop-opacity=".68"/><stop offset="1" stop-color="#04200D" stop-opacity=".86"/></linearGradient>'
         % (w, h, f(w * .5), f(h * ey), f(h * .74)))
    return d, b + "</g></g>"


def art_front(w=425, h=600):
    d, b = front(0, 0, w, h)
    return svg(w, h, b, d)


def art_cover():
    """Caratula entera, 900x600: contraportada, lomo (424-475) y portada (475-900), como las de Aurora."""
    d, b = front(475, 0, 425, 600)
    d += ('<clipPath id="back"><rect width="424" height="600"/></clipPath><linearGradient id="bk" x1="0" y1="0" x2="0" y2="1">'
          '<stop offset="0" stop-color="#1D7A25"/><stop offset=".5" stop-color="#0D4A1C"/><stop offset="1" stop-color="#05260F"/></linearGradient>'
          '<linearGradient id="sp" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#0A4319"/><stop offset=".35" stop-color="#36A02A"/>'
          '<stop offset="1" stop-color="#0A4319"/></linearGradient>')
    k = '<g clip-path="url(#back)"><rect width="424" height="600" fill="url(#bk)"/>' + blades(424, 600, 424 * .87, n=4, step=.07, r=1.0, white=.30)
    k += text(NAME, "Bring your", 48, 138, 42, "url(#word)") + text(NAME, "own gear.", 48, 185, 42, "#C8F24A")
    for i, (ic, name) in enumerate(FEATURES):
        y = 290 + i * 88
        k += bubble(77, y, 29) + icon(ic, 59, y - 18, 36) + text(TEXT, name, 126, y + 9, 26, "#fff")
    k += "</g>"
    s = ('<rect x="424" width="51" height="600" fill="url(#sp)"/><path d="M424.500 0V600M474.500 0V600" stroke="#F4FFE2" stroke-opacity=".45"/>'
         '<g transform="translate(449.500 40) rotate(90)">%s</g>' % wordmark(0, 9.5, 28, shadow=False))
    s += emblem(449.5, 557, 14, ring=14, halo=False, mark=26)
    return svg(900, 600, k + s + b, d)


def art_slot():
    w, h = 420, 320
    d, bg = field(w, h, w * .5, h * .40, w * .72)
    b = bg + blades(w, h, w * .42, n=6, step=.15, r=1.0, white=.42)
    b += emblem(w * .5, h * .40, h * .245) + wordmark(w * .5, h * .885, h * .155, "middle")
    return svg(w, h, b, d)


# ---------------------------------------------------------------- pintar
def browser():
    for b in BROWSERS:
        if os.path.exists(b):
            return b
    sys.exit("No encuentro Edge ni Chrome.")


def render(jobs, tmp):
    """jobs: {nombre: (svg, ancho, alto)} -> {nombre: imagen RGBA}. Pinta al doble y reduce."""
    done = {}
    for name, (src, w, h) in jobs.items():
        page, shot = tmp / (name + ".html"), tmp / (name + ".png")
        body = src[src.index("<svg"):].replace('width="', 'data-w="', 1).replace('height="', 'data-h="', 1)
        page.write_text('<!doctype html><meta charset="utf-8"><style>html,body{margin:0;background:transparent;overflow:hidden}'
                        'svg{display:block;width:%dpx;height:%dpx}</style>%s' % (w * 2, h * 2, body), encoding="utf-8")
        subprocess.run([browser(), "--headless=new", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1",
                        "--default-background-color=00000000", "--user-data-dir=%s" % (tmp / "perfil"),
                        "--window-size=%d,%d" % (max(w * 2, 600), h * 2 + 200), "--screenshot=%s" % shot, page.as_uri()],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120, check=False)
        if not shot.exists():
            sys.exit("El navegador no pinto " + name)
        done[name] = Image.open(shot).convert("RGBA").crop((0, 0, w * 2, h * 2)).resize((w, h), Image.LANCZOS)
    return done


# ---------------------------------------------------------------- hoja de antes y despues
def sheet(new, dest):
    """Lo que hay hoy y la propuesta, sacado de los propios archivos que lee cada dashboard."""
    old = ROOT / "aurora_assets"
    read = lambda d, n: da.read_asset((d / (n + "FFFF3601.asset")).read_bytes())
    nx = {d: da.read_nxeart((d / "nxeart").read_bytes()) for d in (old, new)}
    pic = lambda d, n: Image.open(io.BytesIO(nx[d][n])).convert("RGBA")
    scale = lambda im, w: im.resize((w, round(im.height * w / im.width)), Image.LANCZOS)
    face = lambda im: im.crop((475, 0, 900, 600))
    W, H, L, R, INK, DIM = 1840, 5200, 40, 940, (240, 245, 236), (160, 176, 156)
    page = Image.new("RGBA", (W, H), (22, 26, 23, 255))
    d = ImageDraw.Draw(page)
    font = lambda n: ImageFont.truetype(str(FONTS / "Barlow-SemiBold.ttf"), n)
    d.text((L, 34), "AnyLink 360: imagenes para los dashboards".replace("imagenes", "im\u00e1genes"), font=font(44), fill=INK)
    d.text((L, 92), "A la izquierda, las que hay ahora. A la derecha, la propuesta. Nada se cambia hasta que el autor lo apruebe.", font=font(24), fill=DIM)
    d.text((L, 142), "AHORA", font=font(30), fill=(240, 180, 90))
    d.text((R, 142), "PROPUESTA", font=font(30), fill=(200, 242, 74))
    y = [196]

    def row(title, where, left, right):
        """left y right: [(imagen, pie)]; left vacio = hoy no existe."""
        d.line((L, y[0], W - L, y[0]), fill=(62, 74, 62), width=2)
        d.text((L, y[0] + 14), title, font=font(28), fill=INK)
        d.text((L, y[0] + 50), where, font=font(21), fill=DIM)
        top, low = y[0] + 92, 0
        for x0, items in ((L, left), (R, right)):
            x = x0
            if not items:
                d.text((x, top + 8), "Hoy no hay ninguna.", font=font(22), fill=DIM)
            for im, cap in items:
                page.alpha_composite(im.convert("RGBA"), (x, top))
                d.text((x, top + im.height + 6), cap, font=font(18), fill=DIM)
                low = max(low, top + im.height + 34)
                x += max(im.width, int(d.textlength(cap, font=font(18)))) + 24
                if x - 24 > x0 + W / 2 - L:
                    raise ValueError("no cabe: " + title)
        y[0] = low + 22

    a, b = read(old, "GC")[2], read(new, "GC")[2]
    row("Car\u00e1tula entera \u2014 GCFFFF3601.asset, 900\u00d7600", "Aurora y Freestyle. Contraportada, lomo y portada. Omni 360 y Series 360 la copian de Aurora.",
        [(scale(a, 860), "a escala, 860 de ancho")], [(scale(b, 860), "a escala, 860 de ancho")])
    row("La portada, como sale en la lista de juegos", "Es la cara derecha de la car\u00e1tula. El tama\u00f1o depende del dise\u00f1o que tenga puesto Aurora; aqu\u00ed, tres.",
        [(scale(face(a), w), "%d de ancho" % w) for w in (260, 170, 110)], [(scale(face(b), w), "%d de ancho" % w) for w in (260, 170, 110)])
    a, b = read(old, "BK")[4], read(new, "BK")[4]
    row("Fondo \u2014 BKFFFF3601.asset, 1280\u00d7720", "Aurora y Freestyle, a pantalla completa detr\u00e1s de las listas. Por eso no lleva texto y la izquierda es oscura.",
        [(scale(a, 860), "a escala, 860 de ancho")], [(scale(b, 860), "a escala, 860 de ancho")])
    a, b = read(old, "GL"), read(new, "GL")
    row("Banner \u2014 GLFFFF3601.asset: ahora 512\u00d7128, propuesta 420\u00d795", "Aurora y Freestyle. 420\u00d795 es la medida de Aurora; el de ahora lo aplasta un poco.",
        [(a[1], "tama\u00f1o real")], [(b[1], "tama\u00f1o real")])
    row("Icono \u2014 GLFFFF3601.asset, 128\u00d7128, e icono del Manager, 64\u00d764", "El de 64 va dentro del Manager y de nxeart: lo ense\u00f1an el panel original, Omni 360 y los administradores de archivos.",
        [(a[0], "128"), (Image.open(ROOT / "manager" / "icon.png"), "64"), (scale(Image.open(old / "icon_512x512.png"), 256), "256, para la web")],
        [(b[0], "128"), (Image.open(new / "manager_icon.png"), "64"), (scale(Image.open(new / "icon_512x512.png"), 256), "256, para la web")])
    row("Paquete nxeart: portada 219\u00d7300, ranura 420\u00d7320 y banner 420\u00d795", "Junto al Manager. Lo leen los dashboards que usan las im\u00e1genes del panel original. Lleva adem\u00e1s la car\u00e1tula y el fondo de arriba.",
        [(pic(old, "nxeboxart.jpg"), "219\u00d7300"), (pic(old, "nxeslot.jpg"), "420\u00d7320")], [(pic(new, "nxeboxart.jpg"), "219\u00d7300"), (pic(new, "nxeslot.jpg"), "420\u00d7320")])
    s = read(new, "SS")
    row("Capturas \u2014 SSFFFF3601.asset, cuatro de 1000\u00d7562", "Ficha del Manager en Aurora. Son pantallas reales del Manager, pintadas en el PC con datos de ejemplo.",
        [], [(scale(s[k], 416), "%d de 4" % (i + 1)) for i, k in enumerate(sorted(s)[:2])])
    y[0] -= 22
    for i, k in enumerate(sorted(s)[2:]):
        page.alpha_composite(scale(s[k], 416), (R + 440 * i, y[0]))
        d.text((R + 440 * i, y[0] + 240), "%d de 4" % (i + 3), font=font(18), fill=DIM)
    y[0] += 290
    o = new / "omni360"
    row("Tienda de Omni 360: portada 418\u00d7512, fondo 1280\u00d7720 e icono 512\u00d7512", "No van en el paquete: se entregan si un d\u00eda se pide entrar en su tienda (docs\\OMNI360_TIENDA.md).",
        [], [(scale(Image.open(o / "cover.jpg"), 209), "portada"), (scale(Image.open(o / "wallpaper.jpg"), 400), "fondo"), (scale(Image.open(o / "icon.png"), 160), "icono")])
    dest.parent.mkdir(parents=True, exist_ok=True)
    page.crop((0, 0, W, y[0] + 10)).convert("RGB").save(dest, optimize=True)
    print("%s: %dx%d" % (dest, W, y[0] + 10))
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(OUT))
    ap.add_argument("--captures")
    ap.add_argument("--only")
    ap.add_argument("--sheet")
    args = ap.parse_args()
    out = Path(args.out).resolve()
    if args.sheet:
        return sheet(out, Path(args.sheet))
    src = out / "src"
    src.mkdir(parents=True, exist_ok=True)
    art = {"icono": art_icon(), "icono_chico": art_icon(True), "banner": art_banner(1024, 256), "banner_420": art_banner(420, 95), "fondo": art_background(),
           "portada": art_front(), "caratula": art_cover(), "ranura": art_slot(), "omni_portada": art_front(418, 512)}
    if args.only:
        art = {k: v for k, v in art.items() if k in args.only.split(",")}
    size = {"icono": [512], "icono_chico": [512], "banner": [(1024, 256)], "banner_420": [(420, 95)], "fondo": [(1920, 1080)], "portada": [(600, 849)],
            "caratula": [(1800, 1200)], "ranura": [(420, 320)], "omni_portada": [(418, 512)]}
    for k, v in art.items():
        (src / (k + ".svg")).write_text(v, encoding="utf-8", newline="\n")
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        jobs = {k: (v,) + ((size[k][0],) * 2 if isinstance(size[k][0], int) else size[k][0]) for k, v in art.items()}
        im = render(jobs, Path(t))
    if args.only:
        for k, v in im.items():
            v.save(out / ("prueba_%s.png" % k))
        return 0
    return da.write_all(out, im, args.captures, SHOTS)


if __name__ == "__main__":
    sys.exit(main())
