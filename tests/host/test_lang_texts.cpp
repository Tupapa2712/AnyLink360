// SPDX-License-Identifier: GPL-3.0-or-later
// Los textos del plugin van en UTF-8 comprimido dentro de la imagen y se convierten al elegir idioma:
// cada uno sale identico al de src\lang_texts.h en los 9 idiomas, tambien sin memoria.
#include "x12a_test.h"
#include <windows.h>
#include "src/sys_mem.h"
static int g_live = 0;
static bool g_noMem = false;
static int g_allowed = -1;      // reservas que aun salen bien; -1: todas
static void* FakeAlloc(unsigned n) { if (g_noMem || g_allowed == 0) return NULL; if (g_allowed > 0) --g_allowed; ++g_live; void* const p = malloc(n); memset(p, 0xCD, n); return p; }
static void FakeFree(void* p) { if (p) { --g_live; free(p); } }
#define SysMem_Alloc FakeAlloc
#define SysMem_Free FakeFree
#include "src/lang.cpp"
#include "src/lang_texts.h"

static void Drop() { void* b[LANG_COUNT]; const int n = Lang_TakeMemory(b); for (int i = 0; i < n; ++i) SysMem_Free(b[i]); CHECK(g_live == 0); }

static void TestSame() {
    CHECK(wcscmp(LT(LT_SAFE_BOOT), L"AnyLink 360") == 0);      // aviso antes de elegir idioma
    int same = 0;
    const wchar_t* first[LANG_COUNT];
    for (int pass = 0; pass < 2; ++pass) {
        for (int l = 0; l < LANG_COUNT; ++l) {
            CHECK(Lang_Set(static_cast<u8>(l)) && Lang_Get() == l);
            for (int t = 0; t < LT_COUNT; ++t) {
                const bool ok = kLangSource[l][t] != NULL && kLangSource[l][t][0] != 0 && wcscmp(LT(static_cast<LangText>(t)), kLangSource[l][t]) == 0;
                CHECK(ok);
                same += ok ? 1 : 0;
            }
            if (pass == 0) first[l] = LT(LT_SAFE_BOOT); else CHECK(first[l] == LT(LT_SAFE_BOOT));   // no se mueve
        }
    }
    CHECK(same == 2 * LANG_COUNT * LT_COUNT && g_live == LANG_COUNT);
    CHECK(LT(static_cast<LangText>(LT_COUNT))[0] == 0 && LT(static_cast<LangText>(-1))[0] == 0);
    CHECK(Lang_Set(200u) && Lang_Get() == LANG_EN);
    Drop();
    CHECK(wcscmp(LT(LT_SAFE_BOOT), L"AnyLink 360") == 0);
    printf("  %d textos por %d idiomas\n", LT_COUNT, LANG_COUNT);
}

static void TestNoMemory() {
    g_noMem = true;
    CHECK(!Lang_Set(LANG_ES) && wcscmp(LT(LT_SAFE_BOOT), L"AnyLink 360") == 0);
    g_noMem = false;
    CHECK(Lang_Set(LANG_EN));
    g_noMem = true;
    CHECK(!Lang_Set(LANG_RU) && wcscmp(LT(LT_SAFE_BOOT), kLangSource[LANG_EN][LT_SAFE_BOOT]) == 0);   // sigue el anterior
    CHECK(Lang_Set(LANG_EN));       // ya convertido: no pide nada
    g_noMem = false;
    CHECK(Lang_Set(LANG_RU) && wcscmp(LT(LT_SAFE_BOOT), kLangSource[LANG_RU][LT_SAFE_BOOT]) == 0);
    for (int i = 0; i < 20000; ++i) { Lang_Set(static_cast<u8>(i % LANG_COUNT)); if (g_live > LANG_COUNT) { CHECK(!"crece"); break; } }
    Drop();
}

// Memoria para abrir el idioma pero no para guardarlo: sigue el anterior y no se pierde nada.
static void TestHalfMemory() {
    CHECK(Lang_Set(LANG_EN) && g_live == 1);
    g_allowed = 1;
    CHECK(!Lang_Set(LANG_DA) && g_live == 1 && wcscmp(LT(LT_SAFE_BOOT), kLangSource[LANG_EN][LT_SAFE_BOOT]) == 0);
    g_allowed = -1;
    CHECK(Lang_Set(LANG_DA) && g_live == 2 && wcscmp(LT(LT_SAFE_BOOT), kLangSource[LANG_DA][LT_SAFE_BOOT]) == 0);
    Drop();
}

// Cada idioma cortado o con un byte cambiado: se rechaza o sale otra cosa, sin salir del bufer.
static void TestPacked() {
    static char out[8192 + 16]; static unsigned char bad[8192];
    unsigned raw = 0u, packed = 0u;
    for (int l = 0; l < LANG_COUNT; ++l) {
        const LangPack& p = kLangPack[l];
        raw += p.rawBytes; packed += p.bytes;
        CHECK(p.rawBytes <= 8192u && p.bytes < p.rawBytes);
        CHECK(Lang_Unpack(p.data, p.bytes, out, p.rawBytes));
        CHECK(!Lang_Unpack(p.data, p.bytes - 1u, out, p.rawBytes) && !Lang_Unpack(p.data, 0u, out, p.rawBytes));
        CHECK(!Lang_Unpack(p.data, p.bytes, out, p.rawBytes - 64u));
        for (unsigned i = 0u; i < p.bytes; ++i) {
            memcpy(bad, p.data, p.bytes);
            bad[i] = static_cast<unsigned char>(bad[i] ^ (1u << (i & 7u)));
            const unsigned cap = p.rawBytes - (i % 50u);
            memset(out + cap, 0x5A, 16);
            Lang_Unpack(bad, p.bytes, out, cap);
            bool clean = true;
            for (int k = 0; k < 16; ++k) clean = clean && out[cap + k] == 0x5A;
            CHECK(clean);
        }
    }
    printf("  %u bytes de textos en %u\n", raw, packed);
}

// UTF-8 roto o tabla cortada: se rechaza y nunca se sale del buffer.
static void TestBroken() {
    const wchar_t* index[4]; wchar_t out[64];
    CHECK(Lang_Decode("ab\0\xC3\xB1\0", 6u, 2u, index, out, 64u) == 5u && wcscmp(index[1], L"\x00F1") == 0 && wcscmp(index[0], L"ab") == 0);
    CHECK(Lang_Decode("\xE2\x82\xAC\0", 4u, 1u, index, out, 64u) == 2u && index[0][0] == 0x20ACu);
    static const char* const kBad[] = { "\x80", "\xC3", "\xC3" "a", "\xE2\x82", "\xE2" "ab", "\xF8" "aaa", "\xFF", "\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80" };
    for (int i = 0; i < 10; ++i) CHECK(Lang_Decode(kBad[i], static_cast<unsigned>(strlen(kBad[i])) + 1u, 1u, index, out, 64u) == 0u);
    CHECK(Lang_Decode("ab", 2u, 1u, index, out, 64u) == 0u);            // sin cero final
    CHECK(Lang_Decode("ab\0", 3u, 2u, index, out, 64u) == 0u);          // faltan textos
    CHECK(Lang_Decode("abcd\0", 5u, 1u, index, out, 4u) == 0u);         // no cabe
    unsigned seed = 3u; char junk[80];
    for (int i = 0; i < 20000; ++i) {
        const unsigned n = i % 79u, cap = seed % 60u;
        for (unsigned k = 0; k < n; ++k) { seed = seed * 1664525u + 1013904223u; junk[k] = static_cast<char>((seed >> 9) & 3u ? (seed >> 11) : 0u); }
        for (int k = 0; k < 64; ++k) out[k] = 0x5A5Au;
        Lang_Decode(junk, n, 3u, index, out, cap);
        CHECK(out[cap] == 0x5A5Au);
    }
}

// Los avisos los pinta la consola en un cartel pequeno: ninguno pasa de 60 letras, ya con
// sus datos puestos. El limite es nuestro (no hay uno documentado): unas dos lineas cortas.
static int Longest(const wchar_t* text, int length, int worst) {
    if (length > 60) { printf("  %d letras: ", length); for (; *text; ++text) printf("%lc", *text < 128 ? *text : L'?'); printf("\n"); CHECK(false); }
    return length > worst ? length : worst;
}

static void TestLength() {
    static const int kPlain[] = {
        LT_LOADED, LT_SAFE_MODE, LT_BT_ERROR, LT_USB_AUDIO_ON, LT_USB_AUDIO_OFF, LT_CONFLICT, LT_BT_DEVICE_DISCONNECTED, LT_BT_LIMIT,
        LT_BT_ACL_OK, LT_BT_ERROR_GENERIC, LT_BT_AUDIO_CLOSED, LT_BT_AUDIO_ACTIVE, LT_BT_HFP_FALLBACK, LT_BT_TIMEOUT, LT_ERR_PROTECTED,
        LT_BT_DISCONNECT_PADS, LT_FACTORY_RESTORED, LT_BT_ADAPTER_READY, LT_BT_SCAN_ERROR, LT_BT_SCAN_TIMEOUT, LT_BT_FIRMWARE_MISSING,
        LT_BT_ADAPTER_DETECTED, LT_BT_ADAPTER_LOST, LT_SAFE_MODE_AUTO, LT_BT_RECONNECT_ADAPTER, LT_GP_MGR_NOT_FOUND, LT_CLOUD_MODE,
        LT_AJ_AUDIO, LT_AJ_XW_READY, LT_AJ_XW_NO_FW, LT_AJ_COPY_02FE, LT_AJ_COPY_02E6, LT_AJ_PAD_ON, LT_AJ_SLOTS_FULL, LT_AJ_MIC_OFF,
        LT_AJ_MIC_ON, LT_SEC_MISSING, LT_UPDATE_UNDONE, LT_MEM_LOW_AUDIO, LT_MEM_LOW_WIFI, LT_MEM_LOW_ENET, LT_MEM_LOW_TETHER,
        LT_YIELD_GUIDE, LT_YIELD_PADS };
    static const int kNumber[] = { LT_BT_SCAN_DONE, LT_SAFE_BOOT, LT_HID_SLOT_LIMIT };
    static const int kName[] = { LT_HID_CONNECTED, LT_HID_DISCONNECTED, LT_PROFILE_ON, LT_PAD_AUTO_MAP };
    static const int kReason[] = { LT_HID_ERR_USB, LT_HID_ERR_DESC, LT_HID_ERR_NO_INPUT };
    wchar_t name[64], msg[256];
    for (int i = 0; i < 63; ++i) name[i] = L'W';
    name[63] = 0;
    int worst = 0;
    for (int l = 0; l < LANG_COUNT; ++l) {
        const wchar_t* const* const t = kLangSource[l];
        for (int i = 0; i < static_cast<int>(sizeof(kPlain) / sizeof(kPlain[0])); ++i) {
            CHECK(wcschr(t[kPlain[i]], L'%') == NULL);
            worst = Longest(t[kPlain[i]], static_cast<int>(wcslen(t[kPlain[i]])), worst);
        }
        for (int i = 0; i < 3; ++i) worst = Longest(t[kNumber[i]], _snwprintf(msg, 255, t[kNumber[i]], 99), worst);
        for (int i = 0; i < 4; ++i) worst = Longest(t[kName[i]], _snwprintf(msg, 255, t[kName[i]], name), worst);
        for (int i = 0; i < 3; ++i) worst = Longest(t[LT_HID_FAILED], _snwprintf(msg, 255, t[LT_HID_FAILED], t[kReason[i]]), worst);
        // El nombre de mando mas comun sale entero, y uno corto no se rellena.
        _snwprintf(msg, 255, t[LT_HID_CONNECTED], L"DualSense Wireless Controller (BT)");
        CHECK(wcsstr(msg, L"DualSense Wireless Controller (BT)") != NULL);
        // Un aviso nuevo (empieza por AnyLink) tiene que estar en las listas de arriba.
        for (int k = 0; k < LT_COUNT; ++k) {
            bool listed = k == LT_HID_FAILED;
            for (int i = 0; i < static_cast<int>(sizeof(kPlain) / sizeof(kPlain[0])); ++i) listed = listed || kPlain[i] == k;
            for (int i = 0; i < 3; ++i) listed = listed || kNumber[i] == k;
            for (int i = 0; i < 4; ++i) listed = listed || kName[i] == k;
            CHECK(listed || wcsncmp(t[k], L"AnyLink", 7) != 0);
        }
    }
    printf("  aviso mas largo: %d letras\n", worst);
}

int main() {
    TestLength(); TestSame(); TestNoMemory(); TestHalfMemory(); TestPacked(); TestBroken();
    return Finish("test_lang_texts");
}
