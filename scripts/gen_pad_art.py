# SPDX-License-Identifier: GPL-3.0-or-later
"""Convierte los dibujos de mandos (manager/pads/*.svg) en manager/pad_art_data.h.

Uso (solo cuando cambia un SVG; el .h va en el repositorio y el build no lo necesita):
    python scripts/gen_pad_art.py [--tmp CARPETA] [--only nombre,nombre]

Hace falta Python con Pillow y Edge o Chrome, que solo se usa para dibujar el SVG.
De cada SVG salen dos imagenes:
  * base:  el mando en reposo, sin las piezas que se mueven (grupos id="s_...").
  * atlas: las piezas que se mueven, en color, y una mascara en gris de cada
           control (grupos id="c_...") para tenirlo y encenderlo al pulsarlo.
Cada una se guarda como JPEG de color mas PNG de transparencia: pesa mucho menos
que un PNG completo y el Manager ya sabe leer los dos.
"""
import argparse, glob, io, os, re, subprocess, sys, urllib.parse
from PIL import Image, ImageChops, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'manager', 'pads')
OUT = os.path.join(ROOT, 'manager', 'pad_art_data.h')
W, H = 640, 400                 # lienzo de salida; el SVG es de 960x600
SCALE = W / 960.0
# El orden es el de PadArtId (manager/pad_art.h).
ORDER = ['generic', 'xbox360', 'xboxone', 'ds3', 'ds4', 'ps5', 'switchpro', 'joycon', 'wiimote',
         'nunchuk', 'classic', 'wiiupro', 'gamecube', 'n64', 'bit8', 'guitar', 'drums', 'wheel', 'fstick']
# Identificadores de control; el indice es PadArtCtl.
CTL = ['a', 'b', 'x', 'y', 'lb', 'rb', 'lt', 'rt', 'back', 'start', 'ls', 'rs', 'up', 'down', 'left', 'right',
       'guide', 'capture', 'touch', 'rsu', 'rsd', 'rsl', 'rsr', 'cy', 'cb', 'cg', 'clutch', 'whammy', 'wheel']
BROWSERS = [r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',
            r'C:\Program Files\Microsoft\Edge\Application\msedge.exe',
            r'C:\Program Files\Google\Chrome\Application\chrome.exe']


def browser():
    for b in BROWSERS:
        if os.path.exists(b):
            return b
    sys.exit('No encuentro Edge ni Chrome.')


def sheet(svg, styles, tmp, cols=6):
    """Dibuja el SVG una vez por estilo y devuelve las imagenes RGBA."""
    cells = ''
    for st in styles:
        s = svg.replace('</style>', st + '</style>', 1)
        cells += '<img src="data:image/svg+xml,%s">' % urllib.parse.quote(s)
    rows = (len(styles) + cols - 1) // cols
    page = os.path.join(tmp, 'pad_art.html')
    shot = os.path.join(tmp, 'pad_art.png')
    with open(page, 'w', encoding='utf-8') as fh:
        fh.write('<!doctype html><style>html,body{margin:0;background:transparent}body{width:%dpx}'
                 'img{width:%dpx;height:%dpx;float:left}</style>%s' % (cols * W, W, H, cells))
    if os.path.exists(shot):
        os.remove(shot)
    subprocess.run([browser(), '--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1',
                    '--default-background-color=00000000', '--user-data-dir=' + os.path.join(tmp, 'pad_art_profile'),
                    '--window-size=%d,%d' % (cols * W, rows * H), '--screenshot=' + shot,
                    'file:///' + page.replace('\\', '/').replace(' ', '%20')],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120, check=False)
    im = Image.open(shot).convert('RGBA')
    if im.size != (cols * W, rows * H):
        sys.exit('Captura de tamano inesperado: %r' % (im.size,))
    return [im.crop(((i % cols) * W, (i // cols) * H, (i % cols + 1) * W, (i // cols + 1) * H)) for i in range(len(styles))]


def ramp(im, lo, hi):
    return im.point([0 if v <= lo else 255 if v >= hi else (v - lo) * 255 // (hi - lo) for v in range(256)])


def lit(alone, vis):
    """Mascara gris con relieve: el color lo pone el Manager."""
    a = ImageChops.multiply(ramp(alone.getchannel('A'), 185, 245), ramp(vis.convert('RGB').convert('L'), 90, 200))
    box = a.getbbox()
    if not box:
        return None, None
    g = alone.convert('RGB').convert('L')
    hist = g.histogram(ramp(a, 200, 201))
    tot = sum(hist) or 1
    acc, lo, hi = 0, 0, 255
    for v in range(256):
        acc += hist[v]
        if acc <= tot * .05: lo = v
        if acc <= tot * .97: hi = v
    hi = max(hi, lo + 24)
    g = g.point([max(110, min(255, 110 + (v - lo) * 145 // (hi - lo))) for v in range(256)])
    return Image.merge('RGBA', (g, g, g, a)).crop(box), box


def bleed(im):
    """Extiende el color bajo lo transparente para que el JPEG no ensucie los bordes."""
    a = im.getchannel('A')
    acc = Image.new('RGBA', im.size, (0, 0, 0, 0))
    acc.paste(im, (0, 0), a.point(lambda v: 255 if v else 0))
    under = Image.new('RGB', im.size, (24, 28, 26))
    for r in (24, 12, 6, 3, 1):
        blur = im.convert('RGBa').filter(ImageFilter.GaussianBlur(r)).convert('RGBA')
        under.paste(blur.convert('RGB'), (0, 0), blur.getchannel('A').point(lambda v: 255 if v > 8 else 0))
    under.paste(im.convert('RGB'), (0, 0), a.point(lambda v: 255 if v > 24 else 0))
    return under


def pack(parts):
    """Estanterias de mayor a menor; la anchura es fija y la altura, la que haga falta."""
    aw = 512
    x = y = shelf = 0
    pos = {}
    for key, im in sorted(parts.items(), key=lambda kv: (-kv[1].height, kv[0])):
        if x + im.width + 2 > aw:
            x, y, shelf = 0, y + shelf, 0
        pos[key] = (x + 1, y + 1)
        x += im.width + 2
        shelf = max(shelf, im.height + 2)
    ah = (y + shelf + 31) // 32 * 32
    atlas = Image.new('RGBA', (aw, ah), (0, 0, 0, 0))
    for key, im in parts.items():
        atlas.paste(im, pos[key])
    return atlas, pos


def encode(im, q):
    j, p = io.BytesIO(), io.BytesIO()
    bleed(im).save(j, 'JPEG', quality=q, subsampling=0, optimize=True)
    im.getchannel('A').save(p, 'PNG', optimize=True)
    return j.getvalue(), p.getvalue()


def attr(tag, name):
    m = re.search(r'%s="([^"]*)"' % name, tag)
    return m.group(1) if m else None


def convert(name, tmp):
    svg = open(os.path.join(SRC, name + '.svg'), encoding='utf-8').read()
    ctls = re.findall(r'<g id="c_(\w+)"[^>]*>', svg)
    movs = re.findall(r'<g id="s_(\w+)"[^>]*>', svg)
    for c in ctls + movs:
        if c not in CTL:
            sys.exit('%s: control desconocido "%s"' % (name, c))
    st = ['[id^=s_]{display:none}']
    show = '#art *{}#art>*{display:none}#%s{display:inline!important}#%s [data-hl]{display:inline}'
    for c in ctls:
        st.append(show % ('c_' + c, 'c_' + c))
        st.append('[id^=s_]{display:none}#art>*{filter:brightness(0)}#c_%s{filter:brightness(0) invert(1)}'
                  '#c_%s [data-hl]{display:inline}' % (c, c))
    for m in movs:
        st.append(show % ('s_' + m, 's_' + m))
    ims = sheet(svg, st, tmp)
    parts, rows = {}, []
    for i, c in enumerate(ctls):
        sp, box = lit(ims[1 + 2 * i], ims[2 + 2 * i])
        if sp is None:
            sys.exit('%s: el control "%s" no se ve' % (name, c))
        parts['c_' + c] = sp
        color = attr(re.search(r'<g id="c_%s"[^>]*>' % c, svg).group(0), 'data-color')
        rows.append(dict(key='c_' + c, id=c, kind=0, box=box, color=color or '#9BFF45', cx=0, cy=0, tr=0))
    for i, m in enumerate(movs):
        im = ims[1 + 2 * len(ctls) + i]
        box = im.getbbox()
        tag = re.search(r'<g id="s_%s"[^>]*>' % m, svg).group(0)
        parts['s_' + m] = im.crop(box)
        rows.append(dict(key='s_' + m, id=m, kind=2 if attr(tag, 'data-rot') else 1, box=box, color='#FFFFFF',
                         cx=float(attr(tag, 'data-cx')) * SCALE, cy=float(attr(tag, 'data-cy')) * SCALE,
                         tr=float(attr(tag, 'data-travel') or 0) * SCALE))
    atlas, pos = pack(parts)
    return ims[0], atlas, [dict(r, uv=pos[r['key']]) for r in rows]


def c_array(name, data):
    # En palabras de 32 bits, en el orden de bytes de la consola y del PC por separado
    # saldria mas corto, pero asi no depende de quien lo compile.
    out = ['static const unsigned char %s[%d] = {' % (name, len(data))]
    for i in range(0, len(data), 32):
        out.append(','.join(str(b) for b in data[i:i + 32]) + ',')
    out.append('};')
    return '\n'.join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--tmp', default=os.path.join(ROOT, 'build', 'pad_art'))
    ap.add_argument('--preview', help='guarda aqui base y atlas en PNG para mirarlos')
    a = ap.parse_args()
    tmp = os.path.abspath(a.tmp)
    os.makedirs(tmp, exist_ok=True)
    have = sorted(os.path.splitext(os.path.basename(f))[0] for f in glob.glob(os.path.join(SRC, '*.svg')))
    if have != sorted(ORDER):
        sys.exit('Los SVG no coinciden con la lista: %r' % sorted(set(have) ^ set(ORDER)))
    blob, table, total = [], [], 0
    for n in ORDER:
        base, atlas, rows = convert(n, tmp)
        if a.preview:
            os.makedirs(a.preview, exist_ok=True)
            base.save(os.path.join(a.preview, n + '_base.png'))
            atlas.save(os.path.join(a.preview, n + '_atlas.png'))
        fs = encode(base, 82) + encode(atlas, 82)
        for suf, data in zip(('BaseC', 'BaseA', 'AtlasC', 'AtlasA'), fs):
            blob.append(c_array('kPadArt_%s_%s' % (n, suf), data))
        total += sum(map(len, fs))
        rl = []
        for r in rows:
            b = r['box']
            rl.append('    { %d, %d, %d, %d, %d, %d, %d, %d, 0x%sUL, %.1ff, %.1ff, %.1ff },' % (
                CTL.index(r['id']), r['kind'], b[0], b[1], b[2] - b[0], b[3] - b[1], r['uv'][0], r['uv'][1],
                r['color'].lstrip('#').upper(), r['cx'], r['cy'], r['tr']))
        blob.append('static const PadArtPart kPadArt_%s_Parts[%d] = {\n%s\n};' % (n, len(rl), '\n'.join(rl)))
        table.append('    { "%s", kPadArt_%s_Parts, %d, %d, %d,\n      { { kPadArt_%s_BaseC, %d }, { kPadArt_%s_BaseA, %d }, { kPadArt_%s_AtlasC, %d }, { kPadArt_%s_AtlasA, %d } } },' % (
            n, n, len(rl), atlas.width, atlas.height, n, len(fs[0]), n, len(fs[1]), n, len(fs[2]), n, len(fs[3])))
        print('%-10s controles %2d  atlas %dx%d  %6d bytes' % (n, len(rows), atlas.width, atlas.height, sum(map(len, fs))))
    with open(OUT, 'w', encoding='ascii', newline='\n') as fh:
        fh.write('// SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n'
                 '// Generado por scripts/gen_pad_art.py a partir de manager/pads/*.svg. No editar a mano.\n'
                 '// Solo lo incluye manager/pad_art.cpp.\n\n')
        fh.write('\n'.join(blob))
        fh.write('\n\nstatic const PadArtSheet kPadArtSheets[%d] = {\n%s\n};\n' % (len(ORDER), '\n'.join(table)))
    print('total %d bytes -> %s' % (total, OUT))


if __name__ == '__main__':
    main()
