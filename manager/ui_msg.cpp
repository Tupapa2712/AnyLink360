// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui_msg.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if defined(_MSC_VER)
#pragma warning(disable: 4996)
#else
#define _snprintf snprintf
#endif

namespace {

// <MSG><4 cifras del id>(<ARG>dato)*<END>
const char kMsg = '\x01';
const char kArg = '\x02';
const char kEnd = '\x03';
const int kMaxArgs = 4;
const int kMaxDepth = 4;

struct Out {
    char* p;
    size_t cap;
    size_t n;
    void Put(char c) { if (n + 1u < cap) p[n++] = c; }
    void Str(const char* s, size_t len) { for (size_t i = 0u; i < len; ++i) Put(s[i]); }
};

// Longitud del marcador que empieza en '%'; 'conv' es su letra y 'longs' las 'l'.
size_t SpecLen(const char* p, char& conv, int& longs) {
    size_t n = 1u;
    longs = 0;
    while (p[n] == '-' || p[n] == '+' || p[n] == '#' || p[n] == '.' || (p[n] >= '0' && p[n] <= '9')) ++n;
    while (p[n] == 'l') { ++longs; ++n; }
    conv = p[n];
    return conv ? n + 1u : n;
}

// Fin del dato o mensaje que empieza en 'p', saltando los anidados.
const char* SkipValue(const char* p) {
    int depth = 0;
    for (; *p; ++p) {
        if (*p == kMsg) ++depth;
        else if (*p == kEnd) { if (depth == 0) return p; --depth; }
        else if (*p == kArg && depth == 0) return p;
    }
    return p;
}

void Render(const char* in, const char* end, int lang, int depth, Out& out);

void RenderMsg(const char*& p, const char* end, int lang, int depth, Out& out) {
    int id = 0, digits = 0;
    ++p;
    for (; digits < 4 && p < end && *p >= '0' && *p <= '9'; ++digits, ++p) id = id * 10 + (*p - '0');
    const char* arg[kMaxArgs];
    const char* argEnd[kMaxArgs];
    int count = 0;
    while (p < end && *p == kArg) {
        const char* v = p + 1;
        const char* e = SkipValue(v);
        if (e > end) e = end;
        if (count < kMaxArgs) { arg[count] = v; argEnd[count] = e; ++count; }
        p = e;
    }
    if (p < end && *p == kEnd) ++p;
    if (digits != 4) return;
    int next = 0;
    for (const char* t = MTextIn(lang, static_cast<ManagerText>(id)); *t;) {
        if (*t != '%') { out.Put(*t++); continue; }
        char conv;
        int longs;
        t += SpecLen(t, conv, longs);
        if (conv == '%') { out.Put('%'); continue; }
        if (next < count) Render(arg[next], argEnd[next], lang, depth + 1, out);
        else out.Put('?');
        ++next;
    }
}

void Render(const char* in, const char* end, int lang, int depth, Out& out) {
    if (depth > kMaxDepth) return;
    for (const char* p = in; p < end && *p;) {
        if (*p == kMsg) RenderMsg(p, end, lang, depth, out);
        else if (*p == kArg || *p == kEnd) ++p;
        else out.Put(*p++);
    }
}

const char* RenderIn(const char* msg, int lang, char* out, size_t cap) {
    if (!out || cap == 0u) return "";
    Out o = { out, cap, 0u };
    if (msg) Render(msg, msg + strlen(msg), lang, 0, o);
    out[o.n] = '\0';
    UiTrimUtf8(out);
    return out;
}

// Los textos en espanol solo usan Latin-1 fuera del ASCII.
void FoldSpanish(char* s) {
    static const struct { unsigned char b; char c; } kMap[] = {
        { 0x81, 'A' }, { 0x89, 'E' }, { 0x8D, 'I' }, { 0x93, 'O' }, { 0x9A, 'U' }, { 0x9C, 'U' }, { 0x91, 'N' },
        { 0xA1, 'a' }, { 0xA9, 'e' }, { 0xAD, 'i' }, { 0xB3, 'o' }, { 0xBA, 'u' }, { 0xBC, 'u' }, { 0xB1, 'n' }
    };
    char* w = s;
    for (const char* r = s; *r; ++r) {
        const unsigned char b = static_cast<unsigned char>(*r);
        if (b < 0x80u) { *w++ = *r; continue; }
        if (b == 0xC3u && r[1]) {
            ++r;
            for (size_t i = 0u; i < sizeof(kMap) / sizeof(kMap[0]); ++i) {
                if (kMap[i].b == static_cast<unsigned char>(*r)) { *w++ = kMap[i].c; break; }
            }
        }
    }
    *w = '\0';
}

struct PluginText {
    const char* pattern;   // '*' captura un dato
    ManagerText id;
    const char* fixedArg;  // dato fijo cuando el patron no captura ninguno
};

// Lo que escriben usb_bt_driver.cpp, bt_chipset*.cpp, aic_usb_boot.cpp y
// compat.cpp. test_manager_i18n_complete comprueba que no falte ninguno.
const PluginText kPluginTexts[] = {
    { "READY", MT_READY, NULL },
    { "INIT", MT_INIT, NULL },
    { "NO ADAPTER", MT_BTS_NO_ADAPTER, NULL },
    { "INIT: USB attached", MT_BTS_ATTACHED, NULL },
    { "INIT: recovery: reloading firmware/HCI", MT_BTS_RECOVERY, NULL },
    { "INIT: HCI_Reset failed", MT_BTS_INIT_FAIL, NULL },
    { "INIT: Read_Local_Version failed", MT_BTS_INIT_FAIL, NULL },
    { "INIT: firmware loaded, configuring HCI", MT_BTS_FW_LOADED, NULL },
    { "INIT: no firmware required", MT_BTS_FW_NONE, NULL },
    { "INIT: AIC8800 firmware", MT_BTS_FW_SENDING, NULL },
    { "INIT: MediaTek firmware", MT_BTS_FW_SENDING, NULL },
    { "INIT: AIC8800 firmware OK", MT_BTS_FW_LOADED, NULL },
    { "ERROR: HCI recovery failed", MT_BTS_RECOVERY_FAIL, NULL },
    { "ERROR: HCI init failed", MT_BTS_HCI_FAIL, NULL },
    { "ERROR: BT dongle no respondio (3/3)", MT_BTS_NO_ANSWER, NULL },
    { "FIRMWARE MISSING: *", MT_BTS_FW_MISSING, NULL },
    { "FIRMWARE CORRUPT: *", MT_BTS_FW_CORRUPT, NULL },
    { "FIRMWARE FAILED: *", MT_BTS_FW_FAILED, NULL },
    { "AICSemi modo almacenamiento (no soportado)", MT_BTS_AIC_STORAGE, NULL },
    // Motivos
    { "Waiting HCI initialization", MT_WAITING, NULL },
    { "3 intentos de recuperacion fallidos; cooldown 30 s", MT_BTR_WAIT, NULL },
    { "HCI_Reset/recovery failed; cooldown 30 s", MT_BTR_WAIT, NULL },
    { "RecoverHciOnce re-ejecuta BtChipsetOps::load_firmware + post_reset", MT_BTR_RELOAD, NULL },
    { "3/3 ciclos de recuperacion agotados; resets USB detenidos", MT_BTR_EXHAUSTED, NULL },
    { "Controller did not answer HCI_Reset (0x0C03)", MT_BTR_NO_REPLY, "HCI_Reset 0x0C03" },
    { "Controller answered HCI_Reset but not 0x1001", MT_BTR_NO_REPLY, "Read_Local_Version 0x1001" },
    { "Post-FW HCI_Reset failed", MT_BTR_NO_REPLY, "HCI_Reset 0x0C03" },
    { "Post-FW Read_Local_Version failed", MT_BTR_NO_REPLY, "Read_Local_Version 0x1001" },
    { "Intel_Read_Version (0xFC05) fallo o respuesta invalida", MT_BTR_NO_REPLY, "Intel_Read_Version 0xFC05" },
    { "MediaTek: Read_Local_Version fallo; ROM no responde", MT_BTR_NO_REPLY, "Read_Local_Version 0x1001" },
    { "AICSemi 368B:8D81/A69C en modo CD/storage; cambio de modo apagado o agotado", MT_BTR_STORAGE, NULL },
    { "Firmware load failed", MT_BTR_LOAD, "firmware" },
    { "Fallo cargando *", MT_BTR_LOAD, NULL },
    { "Fallo enviando *", MT_BTR_LOAD, NULL },
    { "No se pudo abrir *", MT_BTR_OPEN, NULL },
    { "* demasiado pequeno (*)", MT_BTR_BAD_FILE, NULL },
    { "Firmware .hcd invalido o corrupto (*)", MT_BTR_BAD_FILE, NULL },
    { "Firmware invalido o corrupto (*)", MT_BTR_BAD_FILE, NULL },
    { "Firmware no encontrado en * (*)", MT_BTR_NOT_FOUND, NULL },
    { "Realtek * sin mapeo de firmware", MT_BTR_NO_MAP, NULL },
    { "MediaTek * sin mapeo de firmware", MT_BTR_NO_MAP, NULL },
    { "Firmware cargado por USB antes de la pila HCI", MT_BTR_ACTIVE, NULL },
    { "Firmware ya en marcha al conectarse", MT_BTR_ACTIVE, NULL },
    { "Intel firmware ya operativo (*)", MT_BTR_ACTIVE, NULL },
    { "Realtek RTL8761BU post-FW ya activo (*)", MT_BTR_ACTIVE, NULL },
    { "Post-FW ya activo (*)", MT_BTR_ACTIVE, NULL },
    { "no se pudo abrir el adaptador", MT_BTR_NO_OPEN, NULL },
    { "configuracion USB ilegible", MT_BTR_NO_OPEN, NULL },
    { "SET_CONFIGURATION fallo", MT_BTR_NO_OPEN, NULL },
    { "no se pudieron abrir los endpoints bulk", MT_BTR_NO_OPEN, NULL },
    { "conectado sin USB de alta velocidad; prueba otro puerto o sin hub", MT_BTR_SLOW_PORT, NULL },
    { "firmware arrancado, pero no aparecio el Bluetooth", MT_BTR_NO_BT, NULL },
    { "el firmware no arranco: el adaptador no se ha ido del bus", MT_BTR_NO_START, NULL },
    { "intentos agotados; reinicia la consola", MT_BTR_USED_UP, NULL },
    { "sin memoria", MT_BTR_MEMORY, NULL },
    { "version del chip sin soporte", MT_BTR_CHIP, NULL },
    { "la carga del firmware fallo", MT_BTR_LOAD, "firmware" },
    { "Instalar el firmware de AnyLink y reconectar", MT_BTR_COPY, NULL },
    { "FW version changed", MT_BTR_ACTIVE, NULL },
    { "FW version unchanged (already active?)", MT_BTR_ACTIVE, NULL },
    { "$", MT_BTR_BAD_FILE, "firmware" }, // tamano_incorrecto, error_de_lectura...
    // Ultimo error USB (pantalla DIAGNOSTICO)
    { "Timeout Bulk OUT previo (*)", MT_BTE_TIMEOUT, NULL },
    { "Timeout Bulk OUT USBD_STATUS=0xC00000B5 (*)", MT_BTE_TIMEOUT, NULL },
    { "Fallo Bulk OUT previo USBD_STATUS=*", MT_BTE_SEND, NULL },
    { "Fallo Bulk OUT USBD_STATUS=*", MT_BTE_SEND, NULL },
    { "Excepcion en Bulk OUT: *", MT_BTE_SEND, NULL },
    { "Error USB-HCI: *", MT_BTE_ADAPTER, NULL },
    { "Stream detenido tras 20 fallos Bulk OUT (USBD_STATUS=*)", MT_BTE_STOPPED, NULL },
    // Drivers HID ajenos
    { "Conflicting HID driver active: *. Remove it from * and reboot.", MT_HID_CONFLICT, NULL },
    { "XeUnshackle: built-in UsbdSecPatch active (compatible).", MT_HID_XEUNSHACKLE, NULL },
    { "No conflicting HID drivers detected.", MT_HID_NO_CONFLICT, NULL },
    { "XeUnshackle USB patch is not active. Run XeUnshackle again.", MT_HID_SEC_MISSING, NULL }
};

// Codigo con que el plugin explica un archivo danado: minusculas_con_guiones.
bool IsReasonCode(const char* s) {
    bool under = false;
    for (; *s; ++s) {
        if (*s == '_') under = true;
        else if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9'))) return false;
    }
    return under;
}

// Cada '*' llega hasta la primera aparicion del trozo fijo que le sigue.
// "$" es uno de esos codigos.
bool Match(const char* pat, const char* s, char cap[2][96], int& caps) {
    caps = 0;
    if (pat[0] == '$') return IsReasonCode(s);
    while (*pat) {
        if (*pat != '*') {
            if (*pat++ != *s++) return false;
            continue;
        }
        ++pat;
        size_t lit = 0u;
        while (pat[lit] && pat[lit] != '*') ++lit;
        const char* e = s;
        if (lit == 0u) e = s + strlen(s);
        else while (*e && strncmp(e, pat, lit) != 0) ++e;
        if (lit != 0u && !*e) return false;
        if (caps < 2) {
            size_t n = static_cast<size_t>(e - s);
            if (n > 95u) n = 95u;
            memcpy(cap[caps], s, n);
            cap[caps][n] = '\0';
        }
        ++caps;
        s = e;
    }
    return *s == '\0';
}

const PluginText* FindPluginText(const char* raw, char cap[2][96], int& caps) {
    for (size_t i = 0u; raw && i < sizeof(kPluginTexts) / sizeof(kPluginTexts[0]); ++i) {
        if (Match(kPluginTexts[i].pattern, raw, cap, caps)) return &kPluginTexts[i];
    }
    return NULL;
}

} // namespace

void UiTrimUtf8(char* s) {
    if (!s) return;
    const size_t n = strlen(s);
    size_t i = n;
    while (i > 0u && n - i < 3u && (static_cast<unsigned char>(s[i - 1u]) & 0xC0u) == 0x80u) --i;
    if (i == 0u) return;
    const unsigned char lead = static_cast<unsigned char>(s[i - 1u]);
    const size_t need = lead >= 0xF0u ? 4u : lead >= 0xE0u ? 3u : lead >= 0xC0u ? 2u : 1u;
    if (n - (i - 1u) < need) s[i - 1u] = '\0';
}

void UiMsgSet(char* out, size_t cap, int id, ...) {
    if (!out || cap < 8u) return;
    // Se arma aparte: un dato puede ser el propio 'out'.
    char tmp[640];
    Out o = { tmp, sizeof(tmp) < cap ? sizeof(tmp) : cap, 0u };
    char num[40];
    o.Put(kMsg);
    _snprintf(num, sizeof(num) - 1u, "%04d", id);
    o.Str(num, 4u);
    va_list ap;
    va_start(ap, id);
    for (const char* t = MTextIn(ML_EN, static_cast<ManagerText>(id)); *t;) {
        if (*t != '%') { ++t; continue; }
        char conv;
        int longs;
        const size_t len = SpecLen(t, conv, longs);
        char fmt[16];
        const size_t fl = len < sizeof(fmt) - 1u ? len : sizeof(fmt) - 1u;
        memcpy(fmt, t, fl);
        fmt[fl] = '\0';
        t += len;
        if (conv == '%') continue;
        o.Put(kArg);
        if (conv == 's') {
            const char* s = va_arg(ap, const char*);
            if (s) o.Str(s, strlen(s));
            continue;
        }
        if (longs >= 2) _snprintf(num, sizeof(num) - 1u, fmt, va_arg(ap, unsigned long long));
        else if (longs == 1) _snprintf(num, sizeof(num) - 1u, fmt, va_arg(ap, unsigned long));
        else _snprintf(num, sizeof(num) - 1u, fmt, va_arg(ap, unsigned int));
        num[sizeof(num) - 1u] = '\0';
        o.Str(num, strlen(num));
    }
    va_end(ap);
    o.Put(kEnd);
    tmp[o.n] = '\0';
    memcpy(out, tmp, o.n + 1u);
}

const char* UiMsgText(const char* msg, char* out, size_t cap) {
    return RenderIn(msg, MGetLang(), out, cap);
}

const char* UiMsgLog(const char* msg, char* out, size_t cap) {
    if (!out || cap == 0u) return "";
    RenderIn(msg, ML_ES, out, cap);
    FoldSpanish(out);
    return out;
}

const char* UiPluginText(const char* raw, char* out, size_t cap) {
    if (!out || cap == 0u) return "";
    char arg[2][96];
    int caps = 0;
    const PluginText* t = FindPluginText(raw, arg, caps);
    if (!t) {
        _snprintf(out, cap, "%s", raw ? raw : "");
    } else if (t->fixedArg) {
        _snprintf(out, cap, MText(t->id), t->fixedArg);
    } else {
        // El plugin escribe "(desconocido)" si no sabe que archivo pedia.
        for (int i = 0; i < caps && i < 2; ++i) {
            if (strcmp(arg[i], "(desconocido)") == 0) strcpy(arg[i], "?");
        }
        _snprintf(out, cap, MText(t->id), caps > 0 ? arg[0] : "", caps > 1 ? arg[1] : "");
    }
    out[cap - 1u] = '\0';
    UiTrimUtf8(out);
    return out;
}

bool UiPluginTextKnown(const char* raw) {
    char arg[2][96];
    int caps = 0;
    return FindPluginText(raw, arg, caps) != NULL;
}
