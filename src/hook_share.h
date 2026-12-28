// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// De quien es el salto que hay en una funcion del sistema: nuestro, de otro plugin, o de los
// dos encadenados. Solo mira palabras ya leidas; quien llama valida la memoria.

enum HookShareState {
    HOOK_FREE = 0,      // nadie
    HOOK_OURS,          // solo AnyLink
    HOOK_CHAINED,       // AnyLink, que llama despues al que ya estaba
    HOOK_CEDED,         // otro, y AnyLink no lo toca
    HOOK_COVERED        // otro engancho encima de AnyLink
};

struct HookShare {
    int          state;
    unsigned int jump;  // a donde salta el otro; 0 si no se sabe
};

// Destino del salto en w[0..3], leido en la direccion at; 0 si no es un salto. indirect: el
// destino esta guardado en esa direccion (lwz).
static inline unsigned int HookJump_Target(const unsigned int* w, unsigned int at, bool& indirect) {
    indirect = false;
    if ((w[0] & 0xFC000002u) == 0x48000000u) {      // b o bl
        const unsigned int li = w[0] & 0x03FFFFFCu;
        return at + ((li & 0x02000000u) ? (li | 0xFC000000u) : li);
    }
    if ((w[0] & 0xFC1F0000u) != 0x3C000000u || w[3] != 0x4E800420u) return 0u;
    const unsigned int reg = (w[0] >> 21) & 31u;
    if (w[2] != (0x7C0903A6u | (reg << 21))) return 0u;
    const unsigned int hi = (w[0] & 0xFFFFu) << 16, lo = w[1] & 0xFFFFu;
    const unsigned int sext = lo | ((lo & 0x8000u) ? 0xFFFF0000u : 0u);
    const unsigned int op = w[1] & 0xFFFF0000u, pair = (reg << 21) | (reg << 16);
    if (op == (0x60000000u | pair)) return hi | lo;
    if (op == (0x38000000u | pair)) return hi + sext;
    if (op == (0x80000000u | pair)) { indirect = true; return hi + sext; }
    return 0u;
}

// now: lo que hay ahora. original y patched: lo que habia y lo que escribio AnyLink, si active.
static inline HookShare HookShare_Of(bool active, const unsigned int* now, const unsigned int* original,
                                     const unsigned int* patched, unsigned int at, bool& indirect) {
    HookShare s = { HOOK_FREE, 0u };
    indirect = false;
    if (!active) {
        s.jump = HookJump_Target(now, at, indirect);
        if (s.jump) s.state = HOOK_CEDED;
        return s;
    }
    bool same = true;
    for (int i = 0; i < 4; ++i) if (now[i] != patched[i]) same = false;
    s.jump = HookJump_Target(same ? original : now, at, indirect);
    s.state = !same ? HOOK_COVERED : (s.jump ? HOOK_CHAINED : HOOK_OURS);
    return s;
}

// Un export del sistema puede empezar con una rama a otra parte de su propio modulo.
static inline HookShare HookShare_System(HookShare s) {
    if (s.state == HOOK_CEDED) s.state = HOOK_FREE;
    if (s.state == HOOK_CHAINED) s.state = HOOK_OURS;
    s.jump = 0u;
    return s;
}

// La que mas dice de un grupo de ganchos.
static inline int HookShare_Rank(int state) {
    static const int kRank[5] = { 0, 1, 2, 4, 3 };
    return kRank[state >= 0 && state < 5 ? state : 0];
}

static inline const char* HookShare_Text(int state) {
    static const char* const kText[5] = { "sin ganchos", "solo AnyLink", "compartida con", "cedida a", "enganchada encima por" };
    return kText[state >= 0 && state < 5 ? state : 0];
}
