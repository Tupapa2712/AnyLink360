// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Texto del informe de problema (6.0 fase 7). Cabecera pura, probada en host.
//
// Solo entra lo que esta en una lista de campos permitidos: build, variante,
// kernel, modelo de placa, hack, estado del plugin y del arranque seguro, VID:PID,
// ajustes distintos del valor por defecto y las ultimas lineas utiles del log
// filtradas palabra a palabra (vocabulario de los propios mensajes, numeros
// cortos, 0x.. y VVVV:PPPP). Todo lo demas -nombres, direcciones, IP, rutas,
// claves- sale como "?". Texto plano y no comprimido: lo que da el movil al
// escanear se pega tal cual en un issue.
// El informe no se envia a ningun sitio.

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "report_vocab.h"

static const int kReportMaxDevices = 12;
static const int kReportMaxLines = 24;
static const int kReportMaxInfo = 8;
static const size_t kReportCutRoom = 56u;       // sitio de la linea "cut:"

struct ReportLimits {
    size_t bytes;
    int    lines;       // del log, contando las de estado
    int    info;        // como mucho, de estado
    size_t errorWidth;
    size_t infoWidth;
};
static const ReportLimits kReportFile = { 4000u, kReportMaxLines, kReportMaxInfo, 160u, 240u };
static const ReportLimits kReportQr = { 1100u, 10, 4, 64u, 140u };

struct ReportDevice {
    const char*  kind;        // literal fijo: "USB", "BT", "BLE", "WLS"...
    unsigned int vid;
    unsigned int pid;
};

struct ReportInput {
    const char*   build;          // ANYLINK_BUILD_ID
    const char*   managerVersion;
    unsigned long pluginVersion;  // 0 = plugin no activo
    unsigned long variant;        // 1 RGH, 2 XE, 3 PP, 0 ?
    unsigned long kernel;
    int           hack;           // 0 RGH, 1 XE, 2 PP
    int           pluginState;    // PluginState
    ReportDevice  devices[kReportMaxDevices];
    int           deviceCount;
    bool          hardwareKnown;
    unsigned long hardwareFlags;  // XboxHardwareInfo->Flags: solo se usa el modelo de placa
    unsigned long safeBoot;       // ANYLINK_SAFE_BOOT_GET; 0 = no se sabe
    const char*   configText;     // config.ini tal cual (puede ser NULL)
    const char*   logText;        // final del log (puede ser NULL)
};

struct ReportSetting { const char* key; long def; };

// Unicas claves de config.ini que pueden salir. Sin saved_* ni last_device.
static const ReportSetting kReportSettings[] = {
    {"safe_boot", 1}, {"wifi", 0}, {"usb_modeswitch", 1}, {"diag_net_loopback", 0},
    {"cloud_exit_safe", 1},
    {"audio_volume", 80}, {"audio_muted", 0}, {"mic_volume", 80}, {"mic_enabled", 1},
    {"mic_muted", 0}, {"audio_profile_mode", 0}, {"audio_quality", 1}, {"audio_low_latency", 0},
    {"audio_output_mode", 0}, {"usb_volume", 100}, {"usb_muted", 0}, {"usb_audio_enabled", 1},
    {"usb_channel_mode", 0}, {"auto_reconnect", 1}, {"bt_boot_guard", 1}, {"bt_boot_guard_sec", 20},
    {"usb_eth_enabled", 0}, {"bt_hci_cmd_timeout_ms", 0}, {"bt_ohci_rescan", 0},
    {"bt_audio_enabled", 1}, {"ds4_audio_enabled", 0}, {"bt_ble_enabled", 1}, {"ble_keepalive", 1},
    {"bt_worker_event", 0}, {"hid_switch_minimal_init", 0}, {"usbd_cfglen_patch", 0}, {"hid_enabled", 1}, {"hid_generic", 0},
    {"hid_keyboard_mouse", 0}, {"hid_inject", 1}, {"xinput_safe_hooks", 1},
    {"xinput_kernel_hooks", 1}, {"safe_mode", 0}, {"cloud_gaming_mode", 0}, {"cloud_test", 0},
    {"cloud_exit_fix_all", 0}, {"cloud_exit_fix_early_notify", 0}, {"cloud_exit_fix_enet_detach", 0},
    {"cloud_exit_fix_enet_sync_detach", 0}, {"cloud_exit_fix_enet_offline", 0},
    {"cloud_exit_fix_bt_quiesce", 0}, {"cloud_exit_fix_usb_quiet", 0},
    {"cloud_exit_fix_delay_resume", 0}, {"cloud_exit_fix_hold_ms", 12000},
    {"guide_quick_panel", 1}, {"manager_update_check", 1}, {"vibration_scale", 100},
    {"impulse_triggers", 1}, {"profiles", 1}, {"profile_notice", 0},
    {"reboot_close", 1},
    {"guitar_tilt_on", 48}, {"guitar_tilt_off", 24}, {"diag_verbose", 0},
    {"mem_guard_kb", 512}, {"usb_tether", 0}, {"a2dp_adaptive_bitpool", 0}, {"ui_sounds", 1}, {"ui_volume", 60}
};

// Ajustes de texto: solo sale un valor de la lista. El primero es el de por defecto.
struct ReportWord { const char* key; const char* values[8]; };
static const ReportWord kReportWords[] = {
    {"net_prefer", {"enet", "wifi", NULL, NULL}},
    {"guitar_pickup", {"auto", "lt", "off", NULL}},
    {"guitar_subtype", {"auto", "6", "7", NULL}},
    {"hack_type", {"auto", "rgh", "xe", "pp", NULL}},
    {"update_channel", {"stable", "test", NULL}},
    {"keyboard", {"anylink", "console", NULL}},
    {"screen_aspect", {"auto", "4:3", "16:9", NULL}},
    {"text_size", {"normal", "large", NULL}},
    {"dashboard", {"auto", "aurora", "omni360", "series360", "freestyle", "nexus", "other", NULL}},
    {"exit_dashboard", {"auto", "aurora", "omni360", "series360", "freestyle", "nexus", NULL}}
};

// Claves que no salen nunca y por que; test_report exige que toda clave guardada este
// aqui o en las listas de arriba.
static const char* const kReportNever[] = {
    "bt_last_ctrl", "bt_last_port", "last_device", "saved_count",              // del usuario
    "dashboard_path",                                                          // carpeta del usuario
    "wifi_country",                                                            // donde vive
    "language", "theme", "manager_advanced",                                   // no explican fallos
    "usb_audio_default_v2", "ble_default_v2", "hid_defaults_v2", "lang_defaults_v11", "cloud_off_v62"  // marcas
};

// Mismo orden que SafeBootPhase.
static const int kReportBootPhases = 11;
static const char* const kReportBootPhase[kReportBootPhases] = {
    "?", "settings", "kernel", "network", "ampjack", "usb", "pads", "guide", "audio", "voice", "first-seconds"
};

// Modelo de placa: bits 28 a 31 (xkelib, console_type.h). El numero de serie no se lee.
inline const char* Report_ConsoleName(bool known, unsigned long flags) {
    static const char* const kBoards[7] = {"Xenon", "Zephyr", "Falcon", "Jasper", "Trinity", "Corona", "Winchester"};
    const unsigned long type = (flags >> 28) & 15ul;
    return known && type < 7ul ? kBoards[type] : "?";
}

// Adaptador Wi-Fi con su driver (WifiDriverId).
inline const char* Report_WifiKind(unsigned int driver) {
    static const char* const kKinds[5] = {"WIFI", "WIFI-AIC8800", "WIFI-RTW88", "WIFI-MT76X2", "WIFI-MT7921"};
    return kKinds[driver < 5u ? driver : 0u];
}

inline bool Report_IsDigit(char c) { return c >= '0' && c <= '9'; }
inline bool Report_IsHex(char c) {
    return Report_IsDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
inline bool Report_IsAlnum(char c) {
    return Report_IsDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
inline char Report_Lower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool Report_InVocab(const char* w, size_t len) {
    if (len < 2u || len > 32u) return false;
    char low[33];
    for (size_t i = 0; i < len; ++i) low[i] = Report_Lower(w[i]);
    low[len] = '\0';
    int lo = 0, hi = kReportVocabCount - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const int c = strcmp(low, kReportVocab[mid]);
        if (c == 0) return true;
        if (c < 0) hi = mid - 1; else lo = mid + 1;
    }
    return false;
}

inline bool Report_TokenAllowed(const char* w, size_t len) {
    size_t i = 0;
    while (i < len && Report_IsDigit(w[i])) ++i;
    if (i == len) return len <= 5u;
    if (len > 2u && len <= 10u && w[0] == '0' && (w[1] == 'x' || w[1] == 'X')) {
        for (i = 2u; i < len; ++i) if (!Report_IsHex(w[i])) return false;
        return true;
    }
    return Report_InVocab(w, len);
}

// VVVV:PPPP aislado (no forma parte de una cadena mas larga con ':').
inline bool Report_IsVidPid(const char* s, size_t pos, size_t len) {
    if (pos + 9u > len || s[pos + 4u] != ':') return false;
    for (size_t i = 0; i < 9u; ++i) {
        if (i != 4u && !Report_IsHex(s[pos + i])) return false;
    }
    if (pos > 0u && (Report_IsAlnum(s[pos - 1u]) || s[pos - 1u] == ':')) return false;
    if (pos + 9u < len) {
        if (Report_IsAlnum(s[pos + 9u])) return false;
        if (s[pos + 9u] == ':' && pos + 10u < len && Report_IsHex(s[pos + 10u])) return false;
    }
    return true;
}

// Largo de la cadena "a.b.c" / "AA:BB:CC" / "de ad be" que empieza en pos:
// IP, direcciones y claves volcadas por bytes. 0 si no lo es.
inline size_t Report_ChainLength(const char* s, size_t pos, size_t len) {
    size_t i = pos;
    int parts = 0;
    size_t end = pos;
    while (i < len) {
        size_t j = i;
        bool digits = true;
        while (j < len && Report_IsAlnum(s[j])) {
            if (!Report_IsHex(s[j])) return parts >= 3 ? end - pos : 0u;
            if (!Report_IsDigit(s[j])) digits = false;
            ++j;
        }
        const size_t n = j - i;
        if (n == 0u || !(n <= 2u || (digits && n <= 5u) || (parts > 0 && n == 4u))) break;
        ++parts;
        end = j;
        if (j + 1u < len && (s[j] == '.' || s[j] == ':' || s[j] == '-' || s[j] == ' ') &&
            Report_IsHex(s[j + 1u])) {
            i = j + 1u;
        } else {
            break;
        }
    }
    return parts >= 3 ? end - pos : 0u;
}

// Copia filtrada de una linea. Devuelve el largo.
inline size_t Report_SanitizeLine(const char* in, size_t len, char* out, size_t cap) {
    if (!out || cap == 0u) return 0u;
    size_t o = 0u;
    size_t i = 0u;
    bool lastHidden = false;
    while (i < len && o + 1u < cap) {
        const char c = in[i];
        const bool start = Report_IsAlnum(c) && (i == 0u || !Report_IsAlnum(in[i - 1u]));
        if (start && Report_IsVidPid(in, i, len)) {
            for (size_t k = 0; k < 9u && o + 1u < cap; ++k) out[o++] = in[i + k];
            i += 9u;
            lastHidden = false;
            continue;
        }
        const size_t chain = start ? Report_ChainLength(in, i, len) : 0u;
        if (chain != 0u) {
            if (!lastHidden) out[o++] = '?';
            lastHidden = true;
            i += chain;
            continue;
        }
        if (Report_IsAlnum(c)) {
            size_t j = i;
            while (j < len && Report_IsAlnum(in[j])) ++j;
            if (Report_TokenAllowed(in + i, j - i)) {
                for (size_t k = i; k < j && o + 1u < cap; ++k) out[o++] = in[k];
                lastHidden = false;
            } else {
                if (!lastHidden) out[o++] = '?';
                lastHidden = true;
            }
            i = j;
            continue;
        }
        if (strchr(" .,;:()[]=-/+'<>|!%#", c) != NULL && c != '\0') {
            out[o++] = c;
            if (c != ' ' && c != '.' && c != ':' && c != '-') lastHidden = false;
        } else if (!lastHidden) {
            out[o++] = '?';       // \ @ acentos, bytes raros...
            lastHidden = true;
        }
        ++i;
    }
    out[o] = '\0';
    return o;
}

inline bool Report_Append(char* out, size_t cap, size_t& pos, const char* s) {
    const size_t n = strlen(s);
    if (pos + n + 1u > cap) return false;
    memcpy(out + pos, s, n + 1u);
    pos += n;
    return true;
}

// Valor entero de key en config.ini (ultima aparicion). false si falta o no es
// un numero corto.
inline bool Report_ConfigNumber(const char* text, const char* key, long& value) {
    bool found = false;
    const size_t keyLen = strlen(key);
    const char* p = text;
    while (p && *p) {
        const char* nl = strchr(p, '\n');
        if (strncmp(p, key, keyLen) == 0 && p[keyLen] == '=') {
            const char* v = p + keyLen + 1u;
            const char* q = (*v == '-') ? v + 1 : v;
            int digits = 0;
            while (Report_IsDigit(q[digits])) ++digits;
            const char after = q[digits];
            if (digits >= 1 && digits <= 6 && (after == '\0' || after == '\r' || after == '\n')) {
                value = atol(v);
                found = true;
            }
        }
        p = nl ? nl + 1 : NULL;
    }
    return found;
}

// Valor de w.key si es uno de los permitidos y no el de por defecto; si no, NULL.
inline const char* Report_ConfigWord(const char* text, const ReportWord& w) {
    const char* found = NULL;
    const size_t keyLen = strlen(w.key);
    const char* p = text;
    while (p && *p) {
        if (strncmp(p, w.key, keyLen) == 0 && p[keyLen] == '=') {
            const char* v = p + keyLen + 1u;
            found = NULL;
            for (int i = 1; i < 8 && w.values[i]; ++i) {
                const size_t n = strlen(w.values[i]);
                if (strncmp(v, w.values[i], n) == 0 && (v[n] == '\0' || v[n] == '\r' || v[n] == '\n')) found = w.values[i];
            }
        }
        const char* nl = strchr(p, '\n');
        p = nl ? nl + 1 : NULL;
    }
    return found;
}

// Linea del log que ayuda: todos los [ERROR] y, de los [INFO], la sesion anterior, el
// arranque y las salidas de Cloud. Devuelve 0 si no, 1 si es error, 2 si es de estado.
// *text queda en el mensaje, ya sin nivel ni tiempo.
inline int Report_LogKind(const char* line, const char** text) {
    const bool error = strncmp(line, "[ERROR]", 7u) == 0;
    if (!error && strncmp(line, "[INFO]", 6u) != 0) return 0;
    const char* s = line + (error ? 7 : 6);
    while (*s == ' ') ++s;
    if (*s == '[' && Report_IsDigit(s[1])) {       // [ms]
        while (*s && *s != ']' && *s != '\n') ++s;
        if (*s == ']') ++s;
    }
    while (*s == ' ') ++s;
    *text = s;
    if (error) return 1;
    static const char* const kTags[7] = {"[DIAG-EXIT]", "[CLOUD-BC]", "[ARRANQUE]", "[SALUD] Sesion anterior",
                                          "[DIAG-NEWDEV]", "[NUBE]", "[DASH]"};
    for (int i = 0; i < 7; ++i) {
        if (strncmp(s, kTags[i], strlen(kTags[i])) == 0) return strncmp(s, "[CLOUD-BC] vivo", 15u) == 0 ? 0 : 2;
    }
    return 0;
}

// Lo que cabe, por orden: cabecera (siempre), dispositivos, ajustes y log de lo mas nuevo
// a lo mas viejo. Al faltar sitio se pierde primero el log viejo, luego el nuevo, luego
// ajustes y al final dispositivos; la ultima linea dice cuanto falta.
struct ReportFit {
    char*  out;
    size_t cap;
    size_t pos;
    bool   full;    // ya se dejo algo fuera: nada menos importante se cuela detras

    bool Add(const char* s) {
        if (!full && !Report_Append(out, cap, pos, s)) full = true;
        return !full;
    }
};

inline size_t Report_Build(const ReportInput& in, const ReportLimits& lim, char* out, size_t cap) {
    if (!out || cap == 0u) return 0u;
    out[0] = '\0';
    if (cap > lim.bytes + 1u) cap = lim.bytes + 1u;
    if (cap <= kReportCutRoom) return 0u;
    ReportFit fit = { out, cap - kReportCutRoom, 0u, false };
    char line[260];
    static const char* const kVariant[4] = {"?", "RGH", "XE", "PP"};
    static const char* const kHack[3] = {"RGH/JTAG", "XeUnshackle/ABadAvatar", "PeerPressure"};
    static const char* const kState[6] = {"ACTIVE", "NO_IPC", "NOT_LISTED", "SLOTS_BUSY",
                                          "XEX_MISSING", "NOT_LOADED"};

    _snprintf(line, sizeof(line) - 1u, "AnyLink360 %s build %s\n",
              in.managerVersion ? in.managerVersion : "?", in.build ? in.build : "?");
    line[sizeof(line) - 1u] = '\0';
    fit.Add(line);
    _snprintf(line, sizeof(line) - 1u, "variant=%s plugin=%lu kernel=%lu console=%s hack=%s state=%s\n",
              kVariant[in.variant < 4ul ? in.variant : 0ul], in.pluginVersion, in.kernel,
              Report_ConsoleName(in.hardwareKnown, in.hardwareFlags),
              (in.hack >= 0 && in.hack < 3) ? kHack[in.hack] : "?",
              (in.pluginState >= 0 && in.pluginState < 6) ? kState[in.pluginState] : "?");
    line[sizeof(line) - 1u] = '\0';
    fit.Add(line);
    if (in.safeBoot != 0ul) {
        const unsigned long why = (in.safeBoot >> 16) & 15ul;
        const unsigned long phase = (in.safeBoot >> 8) & 0xFFul;
        _snprintf(line, sizeof(line) - 1u, "boot=%s failed=%lu last=%s\n",
                  why == 0ul ? "normal" : (why == 1ul ? "minimal" : "forced-minimal"), in.safeBoot & 0xFFul,
                  kReportBootPhase[phase < static_cast<unsigned long>(kReportBootPhases) ? phase : 0ul]);
        line[sizeof(line) - 1u] = '\0';
        fit.Add(line);
    }

    int cutDevices = 0, cutSettings = 0, cutLines = 0;
    for (int i = 0; i < in.deviceCount && i < kReportMaxDevices; ++i) {
        const ReportDevice& d = in.devices[i];
        _snprintf(line, sizeof(line) - 1u, "%s %04X:%04X\n", d.kind,
                  d.vid & 0xFFFFu, d.pid & 0xFFFFu);
        line[sizeof(line) - 1u] = '\0';
        if (!fit.Add(line)) ++cutDevices;
    }

    if (in.configText) {
        fit.Add("cfg:");
        for (size_t i = 0; i < sizeof(kReportSettings) / sizeof(kReportSettings[0]); ++i) {
            long v = 0;
            if (!Report_ConfigNumber(in.configText, kReportSettings[i].key, v) ||
                v == kReportSettings[i].def) continue;
            _snprintf(line, sizeof(line) - 1u, " %s=%ld", kReportSettings[i].key, v);
            line[sizeof(line) - 1u] = '\0';
            if (!fit.Add(line)) ++cutSettings;
        }
        for (size_t i = 0; i < sizeof(kReportWords) / sizeof(kReportWords[0]); ++i) {
            const char* v = Report_ConfigWord(in.configText, kReportWords[i]);
            if (!v) continue;
            _snprintf(line, sizeof(line) - 1u, " %s=%s", kReportWords[i].key, v);
            line[sizeof(line) - 1u] = '\0';
            if (!fit.Add(line)) ++cutSettings;
        }
        fit.Add("\n");
    }

    if (in.logText) {
        // Las ultimas lineas utiles. Las de estado no pasan de kReportMaxInfo: un arranque
        // hablador no tapa los errores.
        const char* last[kReportMaxLines];
        const char* info[kReportMaxInfo];
        int count = 0, infos = 0;
        const char* text = NULL;
        for (const char* p = in.logText; *p;) {
            const int kind = Report_LogKind(p, &text);
            if (kind == 1) last[count++ % kReportMaxLines] = text;
            if (kind == 2) info[infos++ % kReportMaxInfo] = text;
            const char* nl = strchr(p, '\n');
            if (!nl) break;
            p = nl + 1;
        }
        const int keepInfo = infos < lim.info ? infos : lim.info;
        const int room = lim.lines - keepInfo;
        const int keepErrors = count < room ? count : room;
        _snprintf(line, sizeof(line) - 1u, "log: errors=%d info=%d\n", keepErrors, keepInfo);
        line[sizeof(line) - 1u] = '\0';
        fit.Add(line);
        int e = 0, n = 0;
        while (e < keepErrors || n < keepInfo) {
            const char* err = e < keepErrors ? last[(count - 1 - e) % kReportMaxLines] : NULL;
            const char* inf = n < keepInfo ? info[(infos - 1 - n) % kReportMaxInfo] : NULL;
            const bool useError = err != NULL && (inf == NULL || err > inf);    // la mas nueva
            const char* s = useError ? err : inf;
            if (useError) ++e; else ++n;
            size_t len = 0u;
            while (s[len] && s[len] != '\r' && s[len] != '\n') ++len;
            const size_t width = useError ? lim.errorWidth : lim.infoWidth;
            const size_t o = Report_SanitizeLine(s, len, line, (width < sizeof(line) - 2u ? width : sizeof(line) - 2u) + 1u);
            line[o] = '\n';
            line[o + 1u] = '\0';
            if (!fit.Add(line)) ++cutLines;
        }
    }
    if (fit.full) {
        if (fit.pos > 0u && out[fit.pos - 1u] != '\n') out[fit.pos++] = '\n';
        _snprintf(line, sizeof(line) - 1u, "cut: log=%d cfg=%d dev=%d, see report.txt\n",
                  cutLines, cutSettings, cutDevices);
        line[sizeof(line) - 1u] = '\0';
        Report_Append(out, cap, fit.pos, line);
    }
    return fit.pos;
}
