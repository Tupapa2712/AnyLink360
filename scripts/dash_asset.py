# SPDX-License-Identifier: GPL-3.0-or-later
"""Piezas de gen_dash_art.py: letras TrueType trazadas, archivos .asset de Aurora y paquete nxeart.

    python scripts/dash_asset.py archivo.asset|nxeart [carpeta]    lista lo que lleva y lo saca

Formato .asset: https://github.com/jrobiche/xbox360-aurora-developer-documentation (los hechos, no
codigo). Igual que los que ya usa AnyLink: textura lineal DXT5, 8-in-16, filas de 128 en 128 pixeles.
"""
import hashlib
import io
import struct
import sys
from multiprocessing import Pool
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ICON, BANNER, COVER, BACKGROUND, SHOT = 0, 1, 2, 4, 5       # ranuras del .asset
HEAD = 2048


class Font:
    """Lo justo de TrueType: contorno, ancho y kerning (GPOS, pares) de cada letra."""

    def __init__(self, path):
        self.d = d = Path(path).read_bytes()
        n = struct.unpack(">H", d[4:6])[0]
        self.t = {d[12 + 16 * i:16 + 16 * i].decode(): struct.unpack(">II", d[20 + 16 * i:28 + 16 * i]) for i in range(n)}
        self.upm = self.u16(self.t["head"][0] + 18)
        self.long = self.u16(self.t["head"][0] + 50)
        self.nh = self.u16(self.t["hhea"][0] + 34)
        self.cmap = self._cmap()
        self.kern = self._kern()

    def u16(self, o):
        return struct.unpack(">H", self.d[o:o + 2])[0]

    def i16(self, o):
        return struct.unpack(">h", self.d[o:o + 2])[0]

    def _cmap(self):
        o = self.t["cmap"][0]
        for i in range(self.u16(o + 2)):
            p, e, s = struct.unpack(">HHI", self.d[o + 4 + 8 * i:o + 12 + 8 * i])
            if p == 3 and e == 1 and self.u16(o + s) == 4:
                break
        else:
            raise ValueError("cmap")
        s += o
        n = self.u16(s + 6) // 2
        m = {}
        for k in range(n):
            end, start = self.u16(s + 14 + 2 * k), self.u16(s + 16 + 2 * n + 2 * k)
            delta, ro = self.u16(s + 16 + 4 * n + 2 * k), s + 16 + 6 * n + 2 * k
            r = self.u16(ro)
            for c in range(start, end + 1):
                if c == 0xFFFF:
                    continue
                g = (c + delta) & 0xFFFF if r == 0 else self.u16(ro + r + 2 * (c - start))
                m[c] = (g + delta) & 0xFFFF if r and g else g
        return m

    def _cover(self, o):
        if self.u16(o) == 1:
            return [self.u16(o + 4 + 2 * i) for i in range(self.u16(o + 2))]
        g = []
        for i in range(self.u16(o + 2)):
            a, b = self.u16(o + 4 + 6 * i), self.u16(o + 6 + 6 * i)
            g += range(a, b + 1)
        return g

    def _classes(self, o):
        c = {}
        if self.u16(o) == 1:
            for i in range(self.u16(o + 4)):
                c[self.u16(o + 2) + i] = self.u16(o + 6 + 2 * i)
        else:
            for i in range(self.u16(o + 2)):
                a, b, k = (self.u16(o + 4 + 6 * i + 2 * j) for j in range(3))
                for g in range(a, b + 1):
                    c[g] = k
        return c

    def _kern(self):
        """Funcion (a, b) -> ajuste, con las tablas de la caracteristica 'kern'."""
        o = self.t["GPOS"][0]
        fl, ll = o + self.u16(o + 6), o + self.u16(o + 8)
        ids = set()
        for i in range(self.u16(fl)):
            if self.d[fl + 2 + 6 * i:fl + 6 + 6 * i] == b"kern":
                ft = fl + self.u16(fl + 6 + 6 * i)
                ids |= {self.u16(ft + 4 + 2 * j) for j in range(self.u16(ft + 2))}
        tables = []
        for i in sorted(ids):
            lk = ll + self.u16(ll + 2 + 2 * i)
            for j in range(self.u16(lk + 4)):
                st = lk + self.u16(lk + 6 + 2 * j)
                kind = self.u16(lk)
                if kind == 9:
                    kind = self.u16(st + 2)
                    st += struct.unpack(">I", self.d[st + 4:st + 8])[0]
                if kind != 2 or self.u16(st + 4) != 4 or self.u16(st + 6) != 0:
                    continue
                cov = {g: n for n, g in enumerate(self._cover(st + self.u16(st + 2)))}
                if self.u16(st) == 1:
                    tables.append((1, st, cov, None, None))
                else:
                    tables.append((2, st, cov, self._classes(st + self.u16(st + 8)), self._classes(st + self.u16(st + 10))))

        def get(a, b):
            for kind, st, cov, c1, c2 in tables:
                if a not in cov:
                    continue
                if kind == 1:
                    ps = st + self.u16(st + 10 + 2 * cov[a])
                    for i in range(self.u16(ps)):
                        if self.u16(ps + 2 + 4 * i) == b:
                            return self.i16(ps + 4 + 4 * i)
                else:
                    return self.i16(st + 16 + 2 * (c1.get(a, 0) * self.u16(st + 14) + c2.get(b, 0)))
            return 0
        return get

    def adv(self, g):
        return self.u16(self.t["hmtx"][0] + 4 * min(g, self.nh - 1))

    def contours(self, g):
        lo, gl = self.t["loca"][0], self.t["glyf"][0]
        if self.long:
            a, b = struct.unpack(">II", self.d[lo + 4 * g:lo + 4 * g + 8])
        else:
            a, b = self.u16(lo + 2 * g) * 2, self.u16(lo + 2 * g + 2) * 2
        if a == b:
            return []
        o = gl + a
        n = self.i16(o)
        o += 10
        if n < 0:
            out = []
            while True:
                fl, sub = self.u16(o), self.u16(o + 2)
                o += 4
                if fl & 1:
                    dx, dy = self.i16(o), self.i16(o + 2)
                    o += 4
                else:
                    dx, dy = struct.unpack(">bb", self.d[o:o + 2])
                    o += 2
                m = [1.0, 0.0, 0.0, 1.0]
                if fl & 8:
                    m[0] = m[3] = self.i16(o) / 16384.0
                    o += 2
                elif fl & 0x40:
                    m[0], m[3] = self.i16(o) / 16384.0, self.i16(o + 2) / 16384.0
                    o += 4
                elif fl & 0x80:
                    m = [self.i16(o + 2 * k) / 16384.0 for k in range(4)]
                    o += 8
                out += [[(x * m[0] + y * m[2] + dx, x * m[1] + y * m[3] + dy, c) for x, y, c in k] for k in self.contours(sub)]
                if not fl & 0x20:
                    return out
        ends = [self.u16(o + 2 * i) for i in range(n)]
        o += 2 * n
        o += 2 + self.u16(o)
        count, flags = ends[-1] + 1, []
        while len(flags) < count:
            fl = self.d[o]
            o += 1
            flags.append(fl)
            if fl & 8:
                flags += [fl] * self.d[o]
                o += 1
        axes = []
        for short, same in ((2, 16), (4, 32)):
            v, vals = 0, []
            for fl in flags:
                if fl & short:
                    v += self.d[o] if fl & same else -self.d[o]
                    o += 1
                elif not fl & same:
                    v += self.i16(o)
                    o += 2
                vals.append(v)
            axes.append(vals)
        pts = [(x, y, fl & 1) for x, y, fl in zip(axes[0], axes[1], flags)]
        out, s = [], 0
        for e in ends:
            out.append(pts[s:e + 1])
            s = e + 1
        return out

    def _run(self, s, size, track):
        k, x, last = size / float(self.upm), 0.0, None
        for ch in s:
            g = self.cmap[ord(ch)]
            if last is not None:
                x += self.kern(last, g) * k + track * size
            yield g, x
            x += self.adv(g) * k
            last = g
        self.end = x

    def width(self, s, size, track=0.0):
        list(self._run(s, size, track))
        return self.end

    def path(self, s, size, track=0.0):
        """(d de SVG, ancho), con la linea base en y=0."""
        k, out = size / float(self.upm), []
        for g, x in self._run(s, size, track):
            for c in self.contours(g):
                p = [(x + a * k, -b * k, on) for a, b, on in c]
                if not p[0][2]:
                    p = p[1:] + p[:1] if p[-1][2] == 0 and p[1][2] else p[-1:] + p[:-1]
                q = "M%.2f %.2f" % p[0][:2]
                p.append(p[0])
                i = 1
                while i < len(p):
                    if p[i][2]:
                        q += "L%.2f %.2f" % p[i][:2]
                        i += 1
                        continue
                    n = p[i + 1]
                    e = n if n[2] else ((p[i][0] + n[0]) / 2, (p[i][1] + n[1]) / 2, 1)
                    q += "Q%.2f %.2f %.2f %.2f" % (p[i][0], p[i][1], e[0], e[1])
                    i += 2 if n[2] else 1
                out.append(q + "Z")
        return "".join(out), self.end


# ---------------------------------------------------------------- DXT5
def _pack565(c):
    r, g, b = (min(255.0, max(0.0, v)) for v in c)
    return (int(r * 31 / 255 + .5) << 11) | (int(g * 63 / 255 + .5) << 5) | int(b * 31 / 255 + .5)


def _full(v):
    r, g, b = v >> 11, (v >> 5) & 63, v & 31
    return (r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)


def _palette(a, b):
    p, q = _full(a), _full(b)
    return p, q, tuple((2 * x + y) // 3 for x, y in zip(p, q)), tuple((x + 2 * y) // 3 for x, y in zip(p, q))


def _fit(px, a, b):
    pal, err, idx = _palette(a, b), 0, []
    for r, g, bl in px:
        best = min(((r - c[0]) ** 2 * 3 + (g - c[1]) ** 2 * 6 + (bl - c[2]) ** 2, i) for i, c in enumerate(pal))
        err += best[0]
        idx.append(best[1])
    return err, a, b, idx


BAYER = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)


def _smooth(px):
    """Bloque casi liso: 5 y 6 bits por canal dejan bandas en un degradado. Se buscan dos colores
    que tengan el tono medio entre ellos y se reparte con una trama."""
    m = [sum(p[k] for p in px) / 16.0 for k in range(3)]
    lim = []
    for k, bits in ((0, 31), (1, 63), (2, 31)):
        lo = min(bits - 1, int(m[k] * bits / 255.0))
        lim.append(((lo, lo + 1), (lo + 1, lo), (lo, lo), (lo + 1, lo + 1)))
    best = None
    for r in lim[0]:
        for g in lim[1]:
            for b in lim[2]:
                v = [r[i] << 11 | g[i] << 5 | b[i] for i in (0, 1)]
                p, q = _full(v[0]), _full(v[1])
                d = [x - y for x, y in zip(p, q)]
                s = float(sum(x * x for x in d))
                u = min(1.0, max(0.0, sum((m[k] - q[k]) * d[k] for k in range(3)) / s)) if s else 1.0
                e = sum(abs(m[k] - q[k] - u * d[k]) ** 2 for k in range(3)) + s * 1e-3
                if best is None or e < best[0]:
                    best = e, v, q, d, s, m
    _, (a, b), q, d, s, m = best
    if a == b:
        return struct.pack("<HHI", a, a, 0)
    order, idx = (1, 3, 2, 0), []                           # de b a a, de tercio en tercio
    for i, c in enumerate(px):
        u = sum((c[k] - q[k]) * d[k] for k in range(3)) / s
        idx.append(order[min(3, max(0, int(u * 3 + (BAYER[i] + .5) / 16.0)))])
    if a < b:
        a, b, idx = b, a, [(1, 0, 3, 2)[i] for i in idx]
    return struct.pack("<HHI", a, b, sum(i << (2 * n) for n, i in enumerate(idx)))


def _color(px):
    if all(max(p[k] for p in px) - min(p[k] for p in px) <= 10 for k in range(3)):
        return _smooth(px)
    n = len(px)
    m = [sum(p[k] for p in px) / float(n) for k in range(3)]
    q = [[p[k] - m[k] for k in range(3)] for p in px]
    cov = [[sum(v[i] * v[j] for v in q) for j in range(3)] for i in range(3)]
    ax = [max(1e-6, cov[i][i]) for i in range(3)]
    for _ in range(6):
        ax = [sum(cov[i][j] * ax[j] for j in range(3)) for i in range(3)]
        s = max(abs(v) for v in ax) or 1.0
        ax = [v / s for v in ax]
    s = sum(v * v for v in ax) or 1.0
    pr = [sum(v[k] * ax[k] for k in range(3)) / s for v in q]
    best = _fit(px, _pack565([m[k] + ax[k] * max(pr) for k in range(3)]), _pack565([m[k] + ax[k] * min(pr) for k in range(3)]))
    for _ in range(3):                                      # minimos cuadrados con los indices que salieron
        w = [(1.0, 0.0, 2 / 3.0, 1 / 3.0)[i] for i in best[3]]
        aa, bb, ab = sum(x * x for x in w), sum((1 - x) ** 2 for x in w), sum(x * (1 - x) for x in w)
        det = aa * bb - ab * ab
        if abs(det) < 1e-6:
            break
        ea, eb = [], []
        for k in range(3):
            sa, sb = sum(x * p[k] for x, p in zip(w, px)), sum((1 - x) * p[k] for x, p in zip(w, px))
            ea.append((sa * bb - sb * ab) / det)
            eb.append((sb * aa - sa * ab) / det)
        new = _fit(px, _pack565(ea), _pack565(eb))
        if new[0] >= best[0]:
            break
        best = new
    _, a, b, idx = best
    if a < b:                                               # a > b: siempre cuatro colores
        a, b, idx = b, a, [(1, 0, 3, 2)[i] for i in idx]
    return struct.pack("<HHI", a, b, sum(i << (2 * n) for n, i in enumerate(idx)) if a != b else 0)


def _alpha(v):
    hi, lo = max(v), min(v)
    if hi == lo:
        return bytes((hi, lo)) + b"\0" * 6
    pal = [hi, lo] + [((7 - i) * hi + i * lo) // 7 for i in range(1, 7)]
    bits = 0
    for n, a in enumerate(v):
        bits |= min(range(8), key=lambda i: abs(pal[i] - a)) << (3 * n)
    return bytes((hi, lo)) + bits.to_bytes(6, "little")


def _row(job):
    raw, blocks = job
    out = bytearray()
    for bx in range(blocks):
        px = []
        for y in range(4):
            o = (y * blocks * 4 + bx * 4) * 4
            px += [tuple(raw[o + 4 * x:o + 4 * x + 4]) for x in range(4)]
        al = [p[3] for p in px]
        rgb = [p[:3] for p in px]
        solid = [p[:3] for p in px if p[3]]
        if solid and len(solid) < 16:                       # lo transparente no manda en el color
            m = tuple(sum(p[k] for p in solid) // len(solid) for k in range(3))
            rgb = [p[:3] if p[3] else m for p in px]
        out += _alpha(al) + _color(rgb)
    return bytes(out)


def dxt5(im, pool=None):
    """Imagen -> bloques DXT5, con ancho y alto llevados a multiplos de 128 repitiendo el borde."""
    im = im.convert("RGBA")
    w, h = im.size
    pw, ph = (w + 127) & ~127, (h + 127) & ~127
    full = Image.new("RGBA", (pw, ph))
    full.paste(im, (0, 0))
    if pw > w:
        full.paste(im.crop((w - 1, 0, w, h)).resize((pw - w, h)), (w, 0))
    if ph > h:
        full.paste(full.crop((0, h - 1, pw, h)).resize((pw, ph - h)), (0, h))
    raw = full.tobytes()
    jobs = [(raw[y * pw * 16:(y + 1) * pw * 16], pw // 4) for y in range(ph // 4)]
    return b"".join(pool.map(_row, jobs) if pool else map(_row, jobs)), pw


def swap16(b):
    out = bytearray(b)
    out[0::2], out[1::2] = b[1::2], b[0::2]
    return bytes(out)


def make_asset(entries, pool=None):
    """[(ranura, imagen)] -> bytes del .asset."""
    head, data, flags, shots = bytearray(HEAD), b"", 0, 0
    struct.pack_into(">II", head, 0, 0x52584541, 1)
    for slot, im in entries:
        w, h = im.size
        tex, pitch = dxt5(im, pool)
        struct.pack_into(">16I", head, 0x14 + slot * 64, len(data), len(tex), 0, 3, 1, 0, 0, 0, 0xFFFF0000, 0xFFFF0000,
                         ((pitch // 32) << 22) | 2, 0x54, ((h - 1) << 13) | (w - 1), 0xD10, 0, 0xA00)
        data += swap16(tex)
        flags |= 1 << slot
        shots += slot >= SHOT
    struct.pack_into(">III", head, 8, len(data), flags, shots)
    return bytes(head) + data


def read_asset(d):
    """bytes -> {ranura: imagen}; falla si algo no cuadra."""
    magic, ver, size, flags, shots = struct.unpack(">5I", d[:20])
    if magic != 0x52584541 or ver != 1 or size != len(d) - HEAD:
        raise ValueError("cabecera")
    out = {}
    for slot in range(25):
        e = struct.unpack(">16I", d[0x14 + slot * 64:0x14 + slot * 64 + 64])
        if not e[1]:
            continue
        w, h, pitch = (e[12] & 0x1FFF) + 1, (e[12] >> 13) + 1, ((e[10] >> 22) & 0x1FF) * 32
        ph = (h + 127) & ~127
        if e[10] >> 31 or e[11] != 0x54 or not flags >> slot & 1 or e[1] != pitch * ph or e[0] + e[1] > size:
            raise ValueError("ranura %d" % slot)
        tex = swap16(d[HEAD + e[0]:HEAD + e[0] + e[1]])
        out[slot] = Image.frombytes("RGBA", (pitch, ph), tex, "bcn", (3, "BC3")).crop((0, 0, w, h))
    if shots != sum(s >= SHOT for s in out):
        raise ValueError("capturas")
    return out


# ---------------------------------------------------------------- nxeart (STFS, una sola tabla)
HDR, BLK, MAX_BLOCKS = 0xB000, 4096, 170


def read_nxeart(d):
    """bytes -> {nombre: datos}, comprobando todas las sumas."""
    sha = lambda b: hashlib.sha1(b).digest()
    if d[:4] != b"LIVE" or sha(d[0x344:HDR]) != d[0x32C:0x340] or sha(d[HDR:HDR + BLK]) != d[0x381:0x395]:
        raise ValueError("cabecera")
    block = lambda n: d[HDR + BLK * (n + 1):HDR + BLK * (n + 2)]
    total = struct.unpack(">I", d[0x395:0x399])[0]
    if len(d) != HDR + BLK * (total + 1):
        raise ValueError("largo")
    nxt = []
    for i in range(total):
        e = d[HDR + 24 * i:HDR + 24 * i + 24]
        if sha(block(i)) != e[:20] or e[20] != 0x80:
            raise ValueError("bloque %d" % i)
        nxt.append(int.from_bytes(e[21:24], "big"))
    out = {}
    for i in range(BLK // 64):
        e = block(0)[64 * i:64 * i + 64]
        if not e[0x28]:
            break
        n, size, data = int.from_bytes(e[0x2F:0x32], "little"), struct.unpack(">I", e[0x34:0x38])[0], b""
        while n != 0xFFFFFF:
            data += block(n)
            n = nxt[n]
        out[e[:e[0x28] & 0x3F].decode()] = data[:size]
    return out


def make_nxeart(base, files, icon):
    """El mismo paquete con otros archivos: solo cambian los datos, el icono y las sumas."""
    d = bytearray(base[:HDR])
    if len(icon) > 0x4000:
        raise ValueError("icono de nxeart de mas de 16 KB")
    for at, n in ((0x171A, 0x1712), (0x571A, 0x1716)):
        d[at:at + 0x4000] = icon.ljust(0x4000, b"\0")
        struct.pack_into(">I", d, n, len(icon))
    table, blocks, nxt = b"", [b""], [0xFFFFFF]
    for name, data in files.items():
        n, first = -(-len(data) // BLK), len(blocks)
        table += (name.encode().ljust(0x28, b"\0") + bytes((0x40 | len(name),)) + n.to_bytes(3, "little") * 2 + first.to_bytes(3, "little") +
                  b"\xff\xff" + struct.pack(">I", len(data)) + bytes.fromhex("2d6f00202d6f0020"))
        blocks += [data[k * BLK:(k + 1) * BLK].ljust(BLK, b"\0") for k in range(n)]
        nxt += list(range(first + 1, first + n)) + [0xFFFFFF]
    blocks[0] = table.ljust(BLK, b"\0")
    if len(blocks) > MAX_BLOCKS:
        raise ValueError("nxeart: %d bloques, caben %d" % (len(blocks), MAX_BLOCKS))
    h = b"".join(hashlib.sha1(b).digest() + b"\x80" + n.to_bytes(3, "big") for b, n in zip(blocks, nxt)).ljust(BLK, b"\0")
    d[0x381:0x395] = hashlib.sha1(h).digest()
    struct.pack_into(">I", d, 0x395, len(blocks))
    struct.pack_into(">Q", d, 0x34C, BLK * (len(blocks) + 1))
    d[0x32C:0x340] = hashlib.sha1(d[0x344:HDR]).digest()
    return bytes(d) + h + b"".join(blocks)


# ---------------------------------------------------------------- guardar
def png(im, rgb=True):
    b = io.BytesIO()
    (im.convert("RGB") if rgb else im).save(b, "PNG", optimize=True)
    return b.getvalue()


def jpg(im, q=92):
    b = io.BytesIO()
    im.convert("RGB").save(b, "JPEG", quality=q, subsampling=0, optimize=True)
    return b.getvalue()


def write_all(out, im, captures, shots):
    """im: laminas de gen_dash_art. Escribe la carpeta entera y vuelve a leer lo escrito."""
    fit = lambda name, w, h: im[name].resize((w, h), Image.LANCZOS)
    small = {n: fit("icono_chico", n, n) for n in (64, 128)}
    icon64 = png(small[64], False)
    files = {"icon_512x512.png": png(im["icono"], False), "icon_256x256.png": png(fit("icono", 256, 256), False),
             "icon_128x128.png": png(small[128], False), "icon_64x64.png": icon64, "manager_icon.png": icon64,
             "banner_1024x256.png": png(im["banner"]), "banner_512x128.png": png(fit("banner", 512, 128)),
             "banner_420x95.png": png(im["banner_420"]),
             "cover_full_1200x800.png": png(fit("caratula", 1200, 800)), "cover_full_900x600.png": png(fit("caratula", 900, 600)),
             "cover_front_600x849.png": png(im["portada"]),
             "background_1920x1080.png": png(im["fondo"]), "background_1280x720.png": png(fit("fondo", 1280, 720)),
             "omni360/icon.png": png(im["icono"], False), "omni360/cover.jpg": jpg(im["omni_portada"]),
             "omni360/wallpaper.jpg": jpg(fit("fondo", 1280, 720))}
    caps = []
    for i, name in enumerate(shots):
        there = out / "capturas" / ("%d_%s.png" % (i + 1, name))
        s = Image.open(Path(captures) / (name + ".bmp") if captures else there).convert("RGB")
        if s.size != (1280, 720):
            raise ValueError("captura %s: %s" % (name, s.size))
        files["capturas/%d_%s.png" % (i + 1, name)] = png(s)
        caps.append(s.resize((1000, 562), Image.LANCZOS))
    with Pool() as pool:
        files["GCFFFF3601.asset"] = make_asset([(COVER, fit("caratula", 900, 600))], pool)
        files["BKFFFF3601.asset"] = make_asset([(BACKGROUND, fit("fondo", 1280, 720))], pool)
        files["GLFFFF3601.asset"] = make_asset([(ICON, small[128]), (BANNER, im["banner_420"])], pool)
        files["SSFFFF3601.asset"] = make_asset([(SHOT + i, s) for i, s in enumerate(caps)], pool)
    base = (ROOT / "aurora_assets" / "nxeart").read_bytes()
    files["nxeart"] = make_nxeart(base, {
        "DashStyle": read_nxeart(base)["DashStyle"], "nxebanner.png": png(im["banner_420"]), "nxebg.jpg": jpg(fit("fondo", 1280, 720), 90),
        "nxeboxart.jpg": jpg(fit("portada", 219, 300)), "nxecover.png": png(fit("caratula", 900, 600)), "nxeslot.jpg": jpg(im["ranura"])}, icon64)
    if len(icon64) > 16384:
        raise ValueError("el icono del Manager pasa de 16 KB")
    for name, data in files.items():
        p = out / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        if name.endswith(".asset"):
            read_asset(p.read_bytes())
        elif name == "nxeart":
            read_nxeart(p.read_bytes())
        else:
            Image.open(p).load()
    text = "".join("%s  %s\n" % (hashlib.sha256(files[n]).hexdigest(), n) for n in sorted(files))
    (out / "SHA256SUMS.txt").write_text(text, encoding="ascii", newline="\n")
    print(text + "%d archivos, %d bytes" % (len(files), sum(map(len, files.values()))))
    return 0


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    d = Path(sys.argv[1]).read_bytes()
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    if out:
        out.mkdir(parents=True, exist_ok=True)
    if d[:4] == b"RXEA":
        for slot, im in read_asset(d).items():
            print("ranura %d: %dx%d" % ((slot,) + im.size))
            if out:
                im.save(out / ("%s_%d.png" % (Path(sys.argv[1]).stem, slot)))
    else:
        for name, data in read_nxeart(d).items():
            print("%s: %d bytes" % (name, len(data)))
            if out:
                (out / name).write_bytes(data)
    return 0


if __name__ == "__main__":
    sys.exit(main())
