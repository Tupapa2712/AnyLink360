// SPDX-License-Identifier: GPL-3.0-or-later
#include "lang.h"
#include "once_buffer.h"

#include <string.h>

namespace {

// kLangPack[idioma]: los textos seguidos en UTF-8, cada uno con su cero, comprimidos por
// separado. Generado de lang_texts.h; el formato esta en scripts/gen_lang.py.
struct LangPack { const unsigned char* data; unsigned short bytes; unsigned short rawBytes; };
#include "lang_utf8.inc"

// Un bloque por idioma usado: LT_COUNT punteros y los textos en UTF-16. No se sueltan al
// cambiar de idioma, asi que un texto ya entregado por LT() sigue valiendo.
OnceBuffer g_table[LANG_COUNT];
void* volatile g_active = NULL;     // const wchar_t* [LT_COUNT] del idioma en uso
volatile u8 g_lang = LANG_EN;

} // namespace

static bool TakeBits(const unsigned char* in, unsigned bitCount, unsigned* at, unsigned count, unsigned* value) {
    if (count > bitCount - *at) return false;
    unsigned v = 0u;
    for (; count > 0u; --count, ++*at) v = (v << 1) | ((in[*at >> 3] >> (7u - (*at & 7u))) & 1u);
    *value = v;
    return true;
}

// true solo si llena out justo con rawBytes y gasta toda la entrada. Nunca sale de los bufers.
bool Lang_Unpack(const unsigned char* in, unsigned bytes, char* out, unsigned rawBytes) {
    const unsigned bitCount = bytes * 8u;
    unsigned at = 0u, used = 0u, distBits = 1u;
    while (used < rawBytes) {
        unsigned v = 0u, dist = 0u;
        if (!TakeBits(in, bitCount, &at, 1u, &v)) return false;
        if (v == 0u) {
            if (!TakeBits(in, bitCount, &at, 8u, &v)) return false;
            out[used++] = static_cast<char>(v);
            continue;
        }
        while ((1u << distBits) < used) ++distBits;
        if (!TakeBits(in, bitCount, &at, distBits, &dist) || !TakeBits(in, bitCount, &at, 5u, &v)) return false;
        ++dist;
        v += 3u;
        if (dist > used || v > rawBytes - used) return false;
        for (; v > 0u; --v, ++used) out[used] = out[used - dist];
    }
    return bitCount - at < 8u;
}

// Todo el plano basico, que es lo que cabe en un wchar_t de la consola. 0: texto roto.
unsigned Lang_DecodeOne(const char** p, wchar_t* out) {
    const unsigned char* s = reinterpret_cast<const unsigned char*>(*p);
    unsigned c = s[0], n = 1u;
    if (c >= 0x80u) {
        if ((c & 0xE0u) == 0xC0u) { c &= 0x1Fu; n = 2u; }
        else if ((c & 0xF0u) == 0xE0u) { c &= 0x0Fu; n = 3u; }
        else return 0u;
        for (unsigned i = 1u; i < n; ++i) {
            if ((s[i] & 0xC0u) != 0x80u) return 0u;
            c = (c << 6) | (s[i] & 0x3Fu);
        }
        if (c < (n == 2u ? 0x80u : 0x800u) || (c >= 0xD800u && c <= 0xDFFFu)) return 0u;
    }
    *out = static_cast<wchar_t>(c);
    *p += n;
    return n;
}

// out NULL: solo cuenta. Devuelve los wchar_t que ocupan los count textos, ceros
// incluidos; 0 si algo no es UTF-8 o no cabe en cap.
unsigned Lang_Decode(const char* utf8, unsigned bytes, unsigned count, const wchar_t** index, wchar_t* out,
                     unsigned cap) {
    const char* p = utf8;
    const char* const end = utf8 + bytes;
    unsigned used = 0u;
    for (unsigned t = 0u; t < count; ++t) {
        if (index) index[t] = out + used;
        wchar_t c;
        do {
            if (p >= end || Lang_DecodeOne(&p, &c) == 0u || (out && used >= cap)) return 0u;
            if (out) out[used] = c;
            ++used;
        } while (c != 0);
    }
    return p == end ? used : 0u;
}

static const void* LoadText(u8 lang, const char* text, unsigned bytes) {
    const unsigned chars = Lang_Decode(text, bytes, LT_COUNT, NULL, NULL, 0u);
    if (chars == 0u) return NULL;
    const unsigned head = LT_COUNT * sizeof(const wchar_t*);
    // Se llena antes de publicarlo: nadie ve una tabla a medias.
    void* const mem = SysMem_Alloc(head + chars * sizeof(wchar_t));
    if (!mem) return NULL;
    if (Lang_Decode(text, bytes, LT_COUNT, static_cast<const wchar_t**>(mem),
                    reinterpret_cast<wchar_t*>(static_cast<char*>(mem) + head), chars) != chars) {
        SysMem_Free(mem);
        return NULL;
    }
    ONCE_BUFFER_SYNC();
    void* const ready = InterlockedCompareExchangePointer(const_cast<void**>(&g_table[lang]), mem, NULL);
    if (!ready) return mem;
    SysMem_Free(mem);   // otro hilo llego antes
    ONCE_BUFFER_SYNC();
    return ready;
}

static const void* LoadLang(u8 lang) {
    const void* const ready = OnceBuffer_Get(g_table[lang]);
    if (ready) return ready;
    const LangPack& pack = kLangPack[lang];
    char* const text = static_cast<char*>(SysMem_Alloc(pack.rawBytes));     // unos 4 KB, solo mientras se abre
    if (!text) return NULL;
    const void* const table = Lang_Unpack(pack.data, pack.bytes, text, pack.rawBytes) ? LoadText(lang, text, pack.rawBytes) : NULL;
    SysMem_Free(text);
    return table;
}

bool Lang_Set(u8 lang) {
    if (lang >= LANG_COUNT) lang = LANG_EN;
    g_lang = lang;      // el panel del HUD y el Manager traen sus propios textos
    const void* const table = LoadLang(lang);
    if (!table) return false;   // sigue el idioma anterior
    ONCE_BUFFER_SYNC();
    g_active = const_cast<void*>(table);
    return true;
}

u8 Lang_Get() {
    return g_lang;
}

const wchar_t* LT(LangText id) {
    if (id < 0 || id >= LT_COUNT) return L"";
    const wchar_t* const* const table = static_cast<const wchar_t* const*>(OnceBuffer_Get(g_active));
    return table ? table[id] : L"AnyLink 360";
}

int Lang_TakeMemory(void** out) {
    OnceBuffer_Take(g_active);
    for (int i = 0; i < LANG_COUNT; ++i) out[i] = OnceBuffer_Take(g_table[i]);
    return LANG_COUNT;
}

const char* Lang_Code(u8 lang) {
    switch (lang) {
        case LANG_ES: return "ES";
        case LANG_PT: return "PT";
        case LANG_FR: return "FR";
        case LANG_RU: return "RU";
        case LANG_PL: return "PL";
        case LANG_DE: return "DE";
        case LANG_ZH: return "ZH";
        case LANG_DA: return "DA";
        default: return "EN";
    }
}
