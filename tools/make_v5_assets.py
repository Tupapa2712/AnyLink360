# SPDX-License-Identifier: GPL-3.0-or-later
# Genera los assets HD v5.0 de AnyLink 360 en el estilo visual actual
# (verde oscuro, esfera Bluetooth, lineas lima, tipografia limpia).
# Requiere Pillow (PIL). Uso:
#   python tools\make_v5_assets.py
import os
import math
import random
import shutil
import struct
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AUR = os.path.join(ROOT, "aurora_assets")
SRC = os.path.join(ROOT, "tools", "_art_src")
MGR = os.path.join(ROOT, "manager")
FONTS = r"C:\Windows\Fonts"
F_BOLD = os.path.join(FONTS, "segoeuib.ttf")
F_SEMI = os.path.join(FONTS, "segoeuisl.ttf")
F_REG = os.path.join(FONTS, "segoeui.ttf")
F_MONO = os.path.join(FONTS, "consolab.ttf")


def font(path, size):
    try:
        return ImageFont.truetype(path, size)
    except Exception:
        return ImageFont.load_default()


def add_grain(img, amount=4, seed=1234):
    rnd = random.Random(seed)
    px = img.load()
    w, h = img.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            n = rnd.randint(-amount, amount)
            px[x, y] = (max(0, min(255, r + n)),
                        max(0, min(255, g + n)),
                        max(0, min(255, b + n)), a)
    return img


def fill_tech_panel(img, rect, top=(6, 24, 9), bot=(3, 15, 6)):
    x0, y0, x1, y1 = rect
    w, h = max(1, x1 - x0), max(1, y1 - y0)
    panel = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(panel)
    for y in range(h):
        t = y / max(1, h - 1)
        col = (int(top[0] + (bot[0] - top[0]) * t),
               int(top[1] + (bot[1] - top[1]) * t),
               int(top[2] + (bot[2] - top[2]) * t), 255)
        d.line([(0, y), (w, y)], fill=col)
    # sutiles scanlines
    for y in range(0, h, 4):
        d.line([(0, y), (w, y)], fill=(0, 0, 0, 18))
    add_grain(panel, 4, x0 * 31 + y0)
    img.paste(panel, (x0, y0))


def erase_bright_text(img, rect, threshold=70, sample_dx=-8):
    """Borra texto claro de un rectangulo reemplazandolo por el fondo de la fila."""
    x0, y0, x1, y1 = rect
    w, h = img.size
    px = img.load()
    for y in range(max(0, y0), min(h, y1)):
        sx = max(0, min(w - 1, x0 + sample_dx))
        bg = px[sx, y]
        for x in range(max(0, x0), min(w, x1)):
            r, g, b, a = px[x, y]
            lum = (r * 3 + g * 6 + b) // 10
            if lum > threshold:
                px[x, y] = (bg[0], bg[1], bg[2], a)


def make_cover():
    src = Image.open(os.path.join(SRC, "cover_full_900x600.png")).convert("RGBA")
    # Trabajamos a 2400x1600 (2x del resultado 1200x800) y reducimos con LANCZOS.
    big = src.resize((2400, 1600), Image.LANCZOS)
    big = big.filter(ImageFilter.UnsharpMask(radius=2.0, percent=110, threshold=2))

    def sx(v): return int(round(v * 2400.0 / 900.0))
    def sy(v): return int(round(v * 1600.0 / 600.0))

    # Panel izquierdo de caracteristicas (sin numeros de version)
    box = (sx(22), sy(95), sx(418), sy(497))
    fill_tech_panel(big, box, (6, 25, 9), (3, 15, 6))
    d = ImageDraw.Draw(big)
    bx0, by0, bx1, by1 = box
    # Marco con esquinas lima
    frame = (32, 82, 42, 255)
    d.rectangle([bx0, by0, bx1, by1], outline=frame, width=3)
    tick = 34
    hi = (150, 235, 70, 255)
    for cx, cy, dx, dy in [(bx0, by0, 1, 1), (bx1, by0, -1, 1),
                            (bx0, by1, 1, -1), (bx1, by1, -1, -1)]:
        d.line([(cx, cy), (cx + dx * tick, cy)], fill=hi, width=4)
        d.line([(cx, cy), (cx, cy + dy * tick)], fill=hi, width=4)

    lime = (194, 238, 42, 255)
    light = (218, 246, 208, 255)
    dim = (138, 208, 128, 255)
    gold = (230, 220, 120, 255)

    # Cabecera del panel
    f_title = font(F_BOLD, 52)
    d.text((bx0 + 44, by0 + 28), "FEATURES", font=f_title, fill=lime)
    d.line([(bx0 + 44, by0 + 98), (bx1 - 44, by0 + 98)], fill=(70, 130, 60, 255), width=3)

    feats = [
        "HQ BT A2DP 48KHZ AUDIO + HFP MIC + USB UAC1",
        "USB & BT PADS: PS3/PS4/PS5, SWITCH, XBOX, 8BITDO",
        "XINPUT, DIRECTINPUT, GAMESIR & GENERIC HID",
        "REAL P1-P4 WITHOUT OFFICIAL PAD + FULL RUMBLE",
        "COLD-BOOT BT DONGLE + AUTO RECONNECT (16 SAVED)",
        "2D GAMEPAD TESTER, FULL REMAP WIZARD & GUIDE PANEL",
        "XBOX WIRELESS ADAPTER 02FE/02E6 + MT76 RADIO",
        "D3D9 MANAGER: 7 LANGUAGES, 5 THEMES & IPC",
        "INTERNET SPEED TEST (PING + HTTPS DOWNLOAD)",
    ]
    f_feat = font(F_BOLD, 31)
    y = by0 + 124
    for fl in feats:
        # ajuste por si el texto excede el ancho interior
        while d.textlength("> " + fl, font=f_feat) > (bx1 - bx0 - 86) and f_feat.size > 20:
            f_feat = font(F_BOLD, f_feat.size - 1)
        d.text((bx0 + 46, y), ">", font=f_feat, fill=lime)
        d.text((bx0 + 78, y), fl, font=f_feat, fill=light)
        y += 58

    infos = [
        "SUPPORTS USB BT 4.0+ DONGLE & UAC1 USB AUDIO",
        "AUTO STANDARD / HID DETECTION (4:3 AND 16:9)",
        "RGH/JTAG & ABADAVATAR+XEUNSHACKLE - ZERO NAND",
        "TITLE ID: FFFF3601  |  RETAIL XEX2",
    ]
    f_info = font(F_BOLD, 27)
    y += 18
    for idx, ln in enumerate(infos):
        col = gold if idx == len(infos) - 1 else dim
        d.text((bx0 + 46, y), ln, font=f_info, fill=col)
        y += 44

    # Etiqueta inferior izquierda (bajo el codigo de barras) sin version
    tag_l = (sx(170), sy(572), sx(392), sy(598))
    erase_bright_text(big, tag_l, threshold=80)
    d = ImageDraw.Draw(big)
    f_tag_l = font(F_BOLD, 29)
    d.text((tag_l[0] + 12, tag_l[1] + 12), "BT AUDIO, USB & GAMEPADS", font=f_tag_l,
           fill=(180, 232, 170, 255))

    # Etiqueta inferior derecha sin version
    tag_rect = (sx(548), sy(568), sx(796), sy(598))
    erase_bright_text(big, tag_rect, threshold=90, sample_dx=-10)
    d = ImageDraw.Draw(big)
    f_tag = font(F_BOLD, 29)
    tag = "BT AUDIO  •  USB AUDIO  •  GAMEPADS"
    tw = d.textlength(tag, font=f_tag)
    d.text((tag_rect[2] - tw - 8, tag_rect[1] + 14), tag, font=f_tag,
           fill=(178, 236, 168, 255))

    full_1200 = big.resize((1200, 800), Image.LANCZOS)
    full_1200.save(os.path.join(AUR, "cover_full_1200x800.png"), optimize=True)
    full_900 = big.resize((900, 600), Image.LANCZOS)
    full_900.save(os.path.join(AUR, "cover_full_900x600.png"), optimize=True)

    # Portada frontal (arte derecho, 600x849 HD)
    front_crop = big.crop((sx(475), 0, 2400, 1600))
    front_600 = front_crop.resize((600, 849), Image.LANCZOS)
    front_600.save(os.path.join(AUR, "cover_front_600x849.png"), optimize=True)
    front_600.save(os.path.join(AUR, "cover_front.png"), optimize=True)
    full_1200.save(os.path.join(AUR, "cover_full.png"), optimize=True)


def make_background():
    src = Image.open(os.path.join(SRC, "background_1280x720.png")).convert("RGBA")
    img = src.resize((1920, 1080), Image.LANCZOS)
    img = img.filter(ImageFilter.UnsharpMask(radius=1.6, percent=120, threshold=2))

    # Tapar la linea "v1.1 | BT AUDIO..." y redibujar sin version.
    x0, y0, x1, y1 = 1320, 1002, 1892, 1052
    erase_bright_text(img, (x0, y0, x1, y1), threshold=55, sample_dx=-12)
    d = ImageDraw.Draw(img)
    f = font(F_BOLD, 23)
    tag = "BT AUDIO  •  USB AUDIO  •  GAMEPADS"
    tw = d.textlength(tag, font=f)
    d.text((x1 - tw - 6, y0 + 17), tag, font=f, fill=(150, 214, 122, 255))

    # Marco tecnologico sutil y esquinas para acabado HD.
    frame = Image.new("RGBA", img.size, (0, 0, 0, 0))
    fd = ImageDraw.Draw(frame)
    m = 30
    w, h = img.size
    fd.rectangle([m, m, w - m, h - m], outline=(110, 210, 72, 65), width=2)
    tick = 46
    hi = (194, 238, 42, 150)
    for cx, cy, dx, dy in [(m, m, 1, 1), (w - m, m, -1, 1),
                            (m, h - m, 1, -1), (w - m, h - m, -1, -1)]:
        fd.line([(cx, cy), (cx + dx * tick, cy)], fill=hi, width=3)
        fd.line([(cx, cy), (cx, cy + dy * tick)], fill=hi, width=3)
    img = Image.alpha_composite(img, frame)

    img.save(os.path.join(AUR, "background_1920x1080.png"), optimize=True)
    img.resize((1280, 720), Image.LANCZOS).save(
        os.path.join(AUR, "background_1280x720.png"), optimize=True)


def make_banner():
    src = Image.open(os.path.join(SRC, "banner_512x128.png")).convert("RGBA")
    big = src.resize((1024, 256), Image.LANCZOS)
    big = big.filter(ImageFilter.UnsharpMask(radius=1.5, percent=140, threshold=2))
    # Tapar tagline inferior con version
    x0, y0, x1, y1 = 270, 176, 840, 216
    erase_bright_text(big, (x0, y0, x1, y1), threshold=65, sample_dx=-14)
    d = ImageDraw.Draw(big)
    f = font(F_BOLD, 23)
    tag = "BT AUDIO  •  USB UAC1  •  GAMEPADS"
    d.text((x0 + 8, y0 + 12), tag, font=f, fill=(160, 222, 130, 255))
    big.save(os.path.join(AUR, "banner_1024x256.png"), optimize=True)
    big.resize((512, 128), Image.LANCZOS).save(
        os.path.join(AUR, "banner_512x128.png"), optimize=True)


def make_icon():
    S = 1024
    img = Image.new("RGBA", (S, S), (2, 13, 5, 255))
    px = img.load()
    cx, cy = S / 2.0, S / 2.0
    # Fondo radial verde oscuro
    for y in range(S):
        for x in range(S):
            dx, dy = x - cx, y - cy
            r = math.sqrt(dx * dx + dy * dy) / (S * 0.72)
            v = max(0.0, 1.0 - r)
            rr = int(3 + 10 * v * v)
            gg = int(16 + 52 * v * v)
            bb = int(6 + 16 * v * v)
            px[x, y] = (rr, gg, bb, 255)
    d = ImageDraw.Draw(img, "RGBA")
    # Rejilla tenue
    for v in range(0, S, 64):
        d.line([(v, 0), (v, S)], fill=(80, 170, 80, 16), width=1)
        d.line([(0, v), (S, v)], fill=(80, 170, 80, 16), width=1)

    # Anillos orbitales
    for rad, alpha, wd in [(470, 90, 7), (430, 150, 5), (392, 220, 8), (330, 70, 3)]:
        d.ellipse([cx - rad, cy - rad, cx + rad, cy + rad],
                  outline=(120, 225, 80, alpha), width=wd)
    # Arcos decorativos
    for start, end, col in [(16, 74, (194, 238, 42, 230)), (196, 252, (110, 230, 100, 190)),
                            (106, 150, (194, 238, 42, 170)), (286, 330, (110, 230, 100, 140))]:
        d.arc([cx - 440, cy - 440, cx + 440, cy + 440], start, end, fill=col, width=10)
    # Marcas de radar
    for ang in range(0, 360, 30):
        a = math.radians(ang)
        r0, r1 = 408, 438
        d.line([(cx + math.cos(a) * r0, cy + math.sin(a) * r0),
                (cx + math.cos(a) * r1, cy + math.sin(a) * r1)],
               fill=(180, 240, 100, 140), width=3)

    # Esfera luminosa
    sphere = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    spx = sphere.load()
    R = 350.0
    for y in range(S):
        for x in range(S):
            dx, dy = x - cx, y - cy
            dist = math.sqrt(dx * dx + dy * dy)
            if dist <= R:
                t = dist / R
                # brillo desplazado hacia arriba-izquierda
                hx, hy = dx + 70, dy + 70
                hdist = math.sqrt(hx * hx + hy * hy) / R
                glow = max(0.0, 1.0 - hdist * 0.95)
                rim = max(0.0, 1.0 - abs(t - 0.93) / 0.07) * 0.5
                rr = int(min(255, 50 + 170 * glow + 70 * rim))
                gg = int(min(255, 155 + 95 * glow + 50 * rim))
                bb = int(min(255, 24 + 90 * glow * glow + 30 * rim))
                a = int(255 * min(1.0, (1.0 - max(0.0, t - 0.94) / 0.06)))
                spx[x, y] = (rr, gg, bb, max(0, min(255, a)))
    img = Image.alpha_composite(img, sphere)
    d = ImageDraw.Draw(img, "RGBA")
    # Brillo especular
    hl = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hl)
    hd.ellipse([cx - 250, cy - 300, cx + 120, cy - 20], fill=(235, 255, 190, 75))
    hl = hl.filter(ImageFilter.GaussianBlur(34))
    img = Image.alpha_composite(img, hl)
    d = ImageDraw.Draw(img, "RGBA")
    # Aro de la esfera
    d.ellipse([cx - 352, cy - 352, cx + 352, cy + 352],
              outline=(220, 255, 140, 210), width=10)
    d.ellipse([cx - 340, cy - 340, cx + 340, cy + 340],
              outline=(30, 110, 40, 220), width=8)

    # Runa Bluetooth con sombra/glow y trazo lima
    rune_pts = [
        [(cx, cy - 250), (cx, cy + 250)],
        [(cx, cy - 250), (cx + 165, cy - 115), (cx - 165, cy + 115)],
        [(cx, cy + 250), (cx + 165, cy + 115), (cx - 165, cy - 115)],
    ]
    glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    for line in rune_pts:
        gd.line(line, fill=(210, 255, 90, 230), width=62, joint="curve")
    glow = glow.filter(ImageFilter.GaussianBlur(26))
    img = Image.alpha_composite(img, glow)
    d = ImageDraw.Draw(img, "RGBA")
    for line in rune_pts:
        d.line(line, fill=(12, 44, 16, 255), width=72, joint="curve")
    for line in rune_pts:
        d.line(line, fill=(178, 238, 58, 255), width=46, joint="curve")
    for line in rune_pts:
        d.line(line, fill=(232, 255, 150, 230), width=16, joint="curve")

    # Marco exterior con recorte redondeado
    mask = Image.new("L", (S, S), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle([8, 8, S - 9, S - 9], radius=110, fill=255)
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(img, (0, 0), mask)
    d = ImageDraw.Draw(out, "RGBA")
    d.rounded_rectangle([8, 8, S - 9, S - 9], radius=110, outline=(194, 238, 42, 230), width=12)
    d.rounded_rectangle([28, 28, S - 29, S - 29], radius=94, outline=(70, 180, 70, 130), width=5)

    icon512 = out.resize((512, 512), Image.LANCZOS)
    icon512.save(os.path.join(AUR, "icon_512x512.png"), optimize=True)
    icon512.resize((256, 256), Image.LANCZOS).save(os.path.join(AUR, "icon_256x256.png"), optimize=True)
    # SPA (X_IMAGEID_GAME) limita el PNG a 16384 bytes: icono 64x64 optimizado.
    icon64 = icon512.resize((64, 64), Image.LANCZOS)
    icon64.save(os.path.join(MGR, "icon.png"), optimize=True)
    icon64.save(os.path.join(AUR, "icon_64x64.png"), optimize=True)
    icon512.resize((128, 128), Image.LANCZOS).save(os.path.join(AUR, "icon_128x128.png"), optimize=True)


# ---------------------------------------------------------------------------
# Escritor de .asset Aurora (RXEA, RGBA8 sin compresion, formato documentado)
# ---------------------------------------------------------------------------
def _pad32(v):
    return ((v + 31) // 32) * 32


def make_asset(entries):
    """entries: lista de (slot_index, PIL.Image RGBA). Devuelve bytes .asset"""
    data = bytearray()
    header = bytearray(2048)
    flags = 0
    for slot, img in entries:
        img = img.convert("RGBA")
        w, h = img.size
        pw, ph = _pad32(w), _pad32(h)
        canvas = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
        canvas.paste(img, (0, 0))
        raw = bytearray(canvas.tobytes())  # RGBA fila superior primero
        # swizzle (0,1,2,3) es identidad; endian ENDIAN_8_IN_16 = swap pares
        for i in range(0, len(raw), 2):
            raw[i], raw[i + 1] = raw[i + 1], raw[i]
        offset = len(data)
        data.extend(raw)
        flags |= (1 << slot)
        pitch = pw // 32
        c0 = ((pitch & 0x1FF) << 22) | 2
        c1 = (1 << 6) | 6  # ENDIAN_8_IN_16 + RGBA8
        c2 = ((h - 1) << 13) | (w - 1)
        c3 = (3 << 10) | (2 << 7) | (1 << 4) | 0  # swizzle W=3,Z=2,Y=1,X=0
        c4 = 0
        c5 = (1 << 11) | (1 << 9)  # packed mips + dimension 2D
        base = 0x14 + slot * 0x40
        struct.pack_into(">III", header, base, offset, len(raw), 0)
        th = base + 12
        vals = [3, 1, 0, 0, 0, 0xFFFF0000, 0xFFFF0000, c0, c1, c2, c3, c4, c5]
        struct.pack_into(">13I", header, th, *vals)
    struct.pack_into(">III", header, 0, 0x52584541, 1, len(data))
    struct.pack_into(">II", header, 12, flags, 0)
    return bytes(header) + bytes(data)


def make_aurora_assets():
    cover = Image.open(os.path.join(AUR, "cover_full_900x600.png")).convert("RGBA")
    bg = Image.open(os.path.join(AUR, "background_1920x1080.png")).convert("RGBA")
    icon = Image.open(os.path.join(AUR, "icon_128x128.png")).convert("RGBA")
    banner = Image.open(os.path.join(AUR, "banner_512x128.png")).convert("RGBA")

    gc = make_asset([(2, cover)])                     # slot 2 = Boxart
    bk = make_asset([(4, bg)])                        # slot 4 = Background
    gl = make_asset([(0, icon), (1, banner)])         # 0 = Icon, 1 = Banner

    dests = [
        AUR,
        os.path.join(AUR, "GameData", "FFFF3601_00000000"),
        os.path.join(AUR, "GameData", "FFFF3601_00000189"),
        os.path.join(ROOT, "Aurora", "Data", "GameData", "FFFF3601_00000000"),
        os.path.join(ROOT, "Aurora", "Data", "GameData", "FFFF3601_00000189"),
        os.path.join(ROOT, "Apps", "AnyLink 360 Manager", "aurora_assets"),
    ]
    for d in dests:
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "GCFFFF3601.asset"), "wb").write(gc)
        open(os.path.join(d, "BKFFFF3601.asset"), "wb").write(bk)
        open(os.path.join(d, "GLFFFF3601.asset"), "wb").write(gl)
    # Copias PNG en Apps Manager para consistencia
    appmgr = os.path.join(ROOT, "Apps", "AnyLink 360 Manager", "aurora_assets")
    for fn in ["cover_front.png", "cover_full_900x600.png", "cover_full_1200x800.png",
               "background_1920x1080.png", "background_1280x720.png",
               "banner_512x128.png", "banner_1024x256.png",
               "icon_128x128.png", "icon_256x256.png"]:
        p = os.path.join(AUR, fn)
        if os.path.exists(p):
            shutil.copy2(p, os.path.join(appmgr, fn))
    print("Assets OK: GC=%d BK=%d GL=%d bytes" % (len(gc), len(bk), len(gl)))


def main():
    make_cover()
    make_background()
    make_banner()
    make_icon()
    make_aurora_assets()
    print("v5.0 HD assets generated in", AUR)


if __name__ == "__main__":
    main()
