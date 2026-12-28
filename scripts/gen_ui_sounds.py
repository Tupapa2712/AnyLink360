# SPDX-License-Identifier: GPL-3.0-or-later
"""Sonidos del Manager: los calcula y escribe manager/ui_sounds_data.h.

Todo sale de aqui: sumas de senos con su envolvente, sin grabaciones ni muestras de nadie.
Solo usa la biblioteca estandar y no hay azar: repetirlo da el mismo archivo.

    python scripts/gen_ui_sounds.py               escribe la cabecera y muestra las medidas
    python scripts/gen_ui_sounds.py --check       falla si la cabecera no es la de este script
    python scripts/gen_ui_sounds.py --demo DIR    ademas, un WAV con todos en orden y sus tiempos

El timbre es uno solo, como una lamina de madera golpeada con fieltro: fundamental, octava y dos
parciales altos que se apagan antes, y una segunda voz casi igual que le da un vaiven lento.
Las notas son siempre Re, Mi, Fa#, La y Si, asi que dos sonidos seguidos no chocan.
"""
import argparse
import array
import math
import os
import struct
import sys
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "manager", "ui_sounds_data.h")
RATE = 24000                # el Manager lo pasa a 48 kHz al arrancar (UiSound_Double)
PEAK_MAX = 0.30             # del total, con el volumen al 100 %
REF_DB = -24.0              # sonoridad de "elegir", con el volumen al 100 %

D3, E3, FS3, A3, B3 = 146.832, 164.814, 184.997, 220.000, 246.942
D4, E4, FS4, A4, B4 = 293.665, 329.628, 369.994, 440.000, 493.883
D5, E5, FS5 = 587.330, 659.255, 739.989

# (relacion con la fundamental, nivel, cuanto dura respecto a ella)
PARTIALS = [(1.0, 1.00, 1.00), (1.004, 0.30, 1.10), (2.0, 0.24, 0.55), (3.01, 0.10, 0.30), (4.17, 0.045, 0.18)]


class Sound(object):
    def __init__(self, name, ms, db, notes, why):
        self.name, self.ms, self.db, self.notes, self.why = name, ms, db, notes, why
        self.pcm = []


# Nota: (ms en que empieza, frecuencia, nivel, ms que tarda en caer a 1/e, brillo).
# db: sonoridad respecto a "elegir". Mismo orden que UiSoundId (manager/ui_sound.h).
SOUNDS = [
    Sound("move", 70, -8.0, [(0, A4, 1.0, 17, 0.5)], "un toque muy suave y corto"),
    Sound("select", 170, 0.0, [(0, D5, 1.0, 42, 1.3)], "una nota mas aguda y clara"),
    Sound("back", 170, -1.5, [(0, FS4, 1.0, 40, 0.8)], "la misma nota, mas grave"),
    Sound("open", 300, -1.0, [(0, D4, 0.8, 55, 0.9), (60, A4, 1.0, 70, 1.0)], "dos notas que suben"),
    Sound("close", 300, -2.0, [(0, A4, 0.8, 50, 0.9), (60, D4, 1.0, 75, 0.8)], "las dos de abrir, al reves"),
    Sound("pair", 520, 0.0, [(0, E4, 0.8, 80, 1.0), (90, A4, 0.9, 90, 1.0), (180, B4, 1.0, 120, 1.1)], "tres notas que suben"),
    Sound("unpair", 520, -1.5, [(0, B4, 0.8, 75, 0.9), (90, A4, 0.8, 80, 0.8), (180, E4, 1.0, 120, 0.8)], "las tres de emparejar, al reves"),
    Sound("wifi", 760, 0.0, [(0, D4, 0.7, 90, 1.0), (75, A4, 0.8, 100, 1.0), (150, B4, 0.85, 110, 1.0), (225, E5, 1.0, 170, 1.1)],
          "arpegio breve de cuatro notas"),
    Sound("warn", 400, 0.5, [(0, B4, 1.0, 45, 1.1), (140, B4, 0.9, 80, 1.1)], "la misma nota dos veces"),
    Sound("error", 460, 1.0, [(0, D4, 1.0, 70, 1.6), (130, B3, 1.0, 105, 1.6)], "dos notas graves que bajan"),
]


def render(sound):
    n = RATE * sound.ms // 1000
    y = [0.0] * n
    for start_ms, freq, level, tau_ms, bright in sound.notes:
        first = RATE * start_ms // 1000
        attack = RATE * 5 // 1000
        for ratio, part, life in PARTIALS:
            w = 2.0 * math.pi * freq * ratio / RATE
            a = level * part * (bright if ratio > 1.5 else 1.0)
            k = 1000.0 / (RATE * tau_ms * life)
            for i in range(n - first):
                env = 0.5 - 0.5 * math.cos(math.pi * i / attack) if i < attack else 1.0
                y[first + i] += a * env * math.exp(-i * k) * math.sin(w * i)
    tail = n * 35 // 100        # el final baja a cero sin escalon
    for i in range(tail):
        y[n - 1 - i] *= 0.5 - 0.5 * math.cos(math.pi * i / tail)
    return y


def biquad(x, b, a):
    out, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
    for v in x:
        r = b[0] * v + b[1] * x1 + b[2] * x2 - a[1] * y1 - a[2] * y2
        x2, x1, y2, y1 = x1, v, y1, r
        out.append(r)
    return out


def k_weight(x, rate):
    """Filtro K de ITU-R BS.1770, con los coeficientes para esta frecuencia."""
    k = math.tan(math.pi * 1681.974450955533 / rate)
    q, vh = 0.7071752369554196, 10.0 ** (3.999843853973347 / 20.0)
    vb = vh ** 0.4996667741545416
    d = 1.0 + k / q + k * k
    x = biquad(x, [(vh + vb * k / q + k * k) / d, 2.0 * (k * k - vh) / d, (vh - vb * k / q + k * k) / d],
               [1.0, 2.0 * (k * k - 1.0) / d, (1.0 - k / q + k * k) / d])
    k, q = math.tan(math.pi * 38.13547087602444 / rate), 0.5003270373238773
    d = 1.0 + k / q + k * k
    return biquad(x, [1.0, -2.0, 1.0], [1.0, 2.0 * (k * k - 1.0) / d, (1.0 - k / q + k * k) / d])


def loudness(x, rate=RATE):
    """La mayor sonoridad en una ventana de 100 ms, en dB. BS.1770 usa 400 ms: aqui son sonidos mas cortos."""
    w = rate // 10
    s = [v * v for v in k_weight(list(x) + [0.0] * w, rate)]
    total = sum(s[:w])
    best = total
    for i in range(w, len(s)):
        total += s[i] - s[i - w]
        best = max(best, total)
    return -0.691 + 10.0 * math.log10(best / w + 1e-12)


def make_all():
    for s in SOUNDS:
        y = render(s)
        gain = 10.0 ** ((REF_DB + s.db - loudness(y)) / 20.0)
        s.pcm = [int(math.floor(v * gain * 32767.0 + 0.5)) for v in y]


def measure(s):
    x = [v / 32768.0 for v in s.pcm]
    peak = max(abs(v) for v in x)
    step = max(abs(x[i] - x[i - 1]) for i in range(1, len(x)))
    # Centro del espectro (Hz), por Goertzel cada 50 Hz.
    num = den = 0.0
    for f in range(100, 8001, 50):
        w = 2.0 * math.pi * f / RATE
        c, s1, s2 = 2.0 * math.cos(w), 0.0, 0.0
        for v in x:
            s1, s2 = v + c * s1 - s2, s1
        p = s1 * s1 + s2 * s2 - c * s1 * s2
        num += p * f
        den += p
    return {"peak": peak, "loud": loudness(x), "step": step, "centre": num / den,
            "dc": sum(x) / len(x), "ends": (s.pcm[0], s.pcm[-1])}


def check_measures():
    bad = []
    for s in SOUNDS:
        m = measure(s)
        print("%-7s %4d ms  pico %.3f (%5.1f dB)  sonoridad %6.1f dB (%+.1f)  centro %5.0f Hz  escalon %.3f  extremos %d,%d  %s"
              % (s.name, s.ms, m["peak"], 20.0 * math.log10(m["peak"]), m["loud"], m["loud"] - REF_DB, m["centre"], m["step"],
                 m["ends"][0], m["ends"][1], s.why))
        if m["peak"] > PEAK_MAX or m["ends"] != (0, 0) or abs(m["dc"]) > 0.001 or abs(m["loud"] - REF_DB - s.db) > 0.1:
            bad.append(s.name)
    total = sum(len(s.pcm) for s in SOUNDS)
    print("total %d muestras, %d bytes en el .xex, %d ms" % (total, total * 2, sum(s.ms for s in SOUNDS)))
    return bad


def header():
    out = ["// SPDX-License-Identifier: GPL-3.0-or-later",
           "// Generado por scripts/gen_ui_sounds.py: no se edita a mano. PCM de 16 bits, mono, %d Hz." % RATE,
           "#pragma once", ""]
    for s in SOUNDS:
        out.append("static const short kUiPcm_%s[%d] = {" % (s.name, len(s.pcm)))
        for i in range(0, len(s.pcm), 24):
            out.append(",".join(str(v) for v in s.pcm[i:i + 24]) + ("," if i + 24 < len(s.pcm) else ""))
        out.append("};")
    out += ["", "struct UiPcm { const char* name; const short* data; unsigned int samples; };",
            "static const UiPcm kUiPcm[%d] = {" % len(SOUNDS)]
    out.append(",\n".join('    { "%s", kUiPcm_%s, %du }' % (s.name, s.name, len(s.pcm)) for s in SOUNDS))
    out += ["};", "static const unsigned int kUiPcmRate = %du;" % RATE, ""]
    return "\n".join(out)


def double_rate(x):
    """Lo mismo que UiSound_Double en manager/ui_sound.h."""
    taps = [20600, -6200, 3019, -1556, 762, -330, 115, -26]
    out, n = [], len(x)
    for i in range(n):
        out.append(x[i])
        acc = 0
        for k, h in enumerate(taps):
            acc += h * ((x[i - k] if i >= k else 0) + (x[i + 1 + k] if i + 1 + k < n else 0))
        out.append(max(-32768, min(32767, (acc + 16384) >> 15)))
    return out


def write_demo(folder):
    names = {"move": "Moverse", "select": "Elegir", "back": "Volver", "open": "Abrir", "close": "Cerrar", "pair": "Emparejar",
             "unpair": "Desconectar", "wifi": "Wi-Fi conectado", "warn": "Aviso", "error": "Error"}
    gain, pcm, lines = 0.6, [0] * 24000, ["Todos los sonidos, al volumen de fabrica (60 %).", "", "Empieza   Dura     Sonido"]

    def put(label, sounds, gap_ms):
        start = len(pcm)
        for s in sounds:
            pcm.extend(int(v * gain) for v in double_rate(s.pcm))
            pcm.extend([0] * (48 * gap_ms))
        ms = (len(pcm) - start) // 48 - gap_ms
        lines.append("%6.2f s  %4d ms  %s" % (start / 48000.0, ms, label))
        pcm.extend([0] * (48000 - 48 * gap_ms))

    by = dict((s.name, s) for s in SOUNDS)
    for s in SOUNDS:
        put("%s (%s): %s" % (names[s.name], s.name, s.why), [s], 0)
    put("Bajar por una lista: 8 movimientos y elegir", [by["move"]] * 8 + [by["select"]], 60)
    os.makedirs(folder, exist_ok=True)
    data = array.array("h", pcm)
    if sys.byteorder == "big":
        data.byteswap()
    with wave.open(os.path.join(folder, "sonidos_manager.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(48000)
        w.writeframes(data.tobytes())
    with open(os.path.join(folder, "sonidos_manager.txt"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--check", action="store_true")
    p.add_argument("--demo")
    a = p.parse_args()
    make_all()
    bad = check_measures()
    if bad:
        print("FUERA DE MEDIDA: " + ", ".join(bad))
        return 1
    text = header()
    if a.check:
        with open(OUT, encoding="ascii") as f:
            same = f.read() == text
        print("cabecera al dia" if same else "LA CABECERA NO COINCIDE")
        if not same:
            return 1
    else:
        with open(OUT, "w", encoding="ascii", newline="\n") as f:
            f.write(text)
    if a.demo:
        write_demo(a.demo)
    return 0


if __name__ == "__main__":
    sys.exit(main())
