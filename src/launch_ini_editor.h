// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Editor puro y sin dependencias de plataforma para launch.ini (DashLaunch) y
// pploader.ini (Peer Pressure). Compartido entre el instalador integrado del
// Manager y las pruebas unitarias de host.

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "plugin_table.h"

static const size_t kIniValueCap = 264u;   // DashLaunch y pploader: rutas de menos de 260
static const size_t kIniLineCap  = 360u;

struct LaunchIniSlotInfo {
    char value[kIniValueCap];
    bool isEmpty;
    bool isConflict;
    bool isAnyLink;
    const PluginRow* row;       // plugin conocido, o NULL
};

struct LaunchIniSlots {
    LaunchIniSlotInfo slots[5];
    char              defaultPath[kIniValueCap];
    bool              hasDefault;
    bool              fileFound;
};

inline int LaunchIni_ToLowerAscii(int c) {
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    return c;
}

inline bool LaunchIni_ContainsNoCase(const char* haystack, const char* needle) {
    if (!haystack || !needle || !needle[0]) return false;
    const size_t n = strlen(needle);
    for (const char* p = haystack; *p; ++p) {
        size_t i = 0;
        while (i < n && p[i] != '\0' &&
               LaunchIni_ToLowerAscii(static_cast<unsigned char>(p[i])) ==
               LaunchIni_ToLowerAscii(static_cast<unsigned char>(needle[i]))) {
            ++i;
        }
        if (i == n) return true;
    }
    return false;
}

inline bool LaunchIni_EqualsNoCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (LaunchIni_ToLowerAscii(static_cast<unsigned char>(*a)) !=
            LaunchIni_ToLowerAscii(static_cast<unsigned char>(*b))) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

inline void LaunchIni_TrimCopy(const char* src, size_t srcLen, char* dst, size_t dstCap) {
    if (!dst || dstCap == 0u) return;
    dst[0] = '\0';
    if (!src) return;
    size_t start = 0u;
    while (start < srcLen && (src[start] == ' ' || src[start] == '\t' ||
                              src[start] == '\r' || src[start] == '\n')) {
        ++start;
    }
    size_t end = srcLen;
    while (end > start && (src[end - 1u] == ' ' || src[end - 1u] == '\t' ||
                           src[end - 1u] == '\r' || src[end - 1u] == '\n')) {
        --end;
    }
    size_t n = end - start;
    if (n >= dstCap) n = dstCap - 1u;
    if (n > 0u) memcpy(dst, src + start, n);
    dst[n] = '\0';
}

// #59: false solo si el config.ini dice manager_update_check=0. Sin la clave, o con
// cualquier otro valor, el Manager busca actualizaciones al abrir como siempre.
inline bool ManagerUpdateCheck_Enabled(const char* configText) {
    const char* p = configText;
    while (p && *p) {
        const char* nl = strchr(p, '\n');
        char line[128];
        LaunchIni_TrimCopy(p, nl ? static_cast<size_t>(nl - p) : strlen(p), line, sizeof(line));
        const char* eq = strchr(line, '=');
        if (eq) {
            char key[64];
            char val[16];
            LaunchIni_TrimCopy(line, static_cast<size_t>(eq - line), key, sizeof(key));
            if (LaunchIni_EqualsNoCase(key, "manager_update_check")) {
                LaunchIni_TrimCopy(eq + 1, strlen(eq + 1), val, sizeof(val));
                return strcmp(val, "0") != 0;
            }
        }
        p = nl ? nl + 1 : NULL;
    }
    return true;
}

inline bool LaunchIni_IsAnyLinkPlugin(const char* value) {
    if (!value || !value[0]) return false;
    return LaunchIni_ContainsNoCase(value, "AnyLink360");
}

// Conocido como incompatible: el usuario puede quitarlo del ini.
inline bool LaunchIni_IsConflictingPlugin(const char* value) {
    const PluginRow* row = PluginTable_Lookup(value);
    return row != NULL && row->action == PA_REMOVE;
}

inline const char* LaunchIni_ConflictLabel(const char* value) {
    return LaunchIni_IsConflictingPlugin(value) ? PluginTable_Lookup(value)->label : "";
}

// Longitud de la marca BOM de UTF-8 al principio, o 0.
inline size_t LaunchIni_BomLen(const char* text) {
    return (text && strncmp(text, "\xEF\xBB\xBF", 3u) == 0) ? 3u : 0u;
}

// UTF-16: ni DashLaunch ni pploader lo leen, y editarlo como texto normal lo romperia.
inline bool LaunchIni_IsUtf16(const char* text) {
    if (!text || !text[0]) return false;
    const unsigned char a = static_cast<unsigned char>(text[0]);
    const unsigned char b = static_cast<unsigned char>(text[1]);
    return (a == 0xFFu && b == 0xFEu) || (a == 0xFEu && b == 0xFFu);
}

// Fin de linea que ya usa el archivo.
inline const char* LaunchIni_Eol(const char* text) {
    const char* nl = text ? strchr(text, '\n') : NULL;
    return (nl && (nl == text || nl[-1] != '\r')) ? "\n" : "\r\n";
}

struct HackDetectSignals {
    unsigned long activePluginVariant; // 0=none, 1=RGH, 2=XE, 3=PeerPressure
    bool modulePploaderLoaded;
    bool moduleXeUnshackleLoaded;
    bool filePpLoaderExists;
    bool fileXeUnshackleOnUsb;
    bool fileUsbLaunchIniExists;
    bool fileHddLaunchIniExists;
};

// Deteccion inteligente del hack de la Xbox 360 (solo lectura, determinista):
// Devuelve 0 = RGH/JTAG/RGH3, 1 = ABadAvatar+XeUnshackle, 2 = Peer Pressure+pploader.
inline int LaunchIni_DetectHackFromSignals(const HackDetectSignals& s, bool* outHighConfidence) {
    if (outHighConfidence) *outHighConfidence = true;
    if (s.activePluginVariant == 3u || s.modulePploaderLoaded || s.filePpLoaderExists) {
        return 2;
    }
    if (s.activePluginVariant == 2u || s.moduleXeUnshackleLoaded || s.fileXeUnshackleOnUsb) {
        return 1;
    }
    if (s.activePluginVariant == 1u) {
        return 0;
    }
    if (s.fileUsbLaunchIniExists && !s.fileHddLaunchIniExists) {
        return 1;
    }
    if (s.fileHddLaunchIniExists) {
        return 0;
    }
    if (outHighConfidence) *outHighConfidence = false;
    return 0;
}

inline unsigned long LaunchIni_ParseSemVer(const char* str) {
    if (!str || !str[0]) return 0u;
    const char* p = str;
    if (*p == 'v' || *p == 'V') ++p;
    unsigned long parts[3] = { 0u, 0u, 0u };
    int idx = 0;
    while (*p && idx < 3) {
        if (*p >= '0' && *p <= '9') {
            parts[idx] = parts[idx] * 10u + static_cast<unsigned long>(*p - '0');
            if (parts[idx] > 255u) parts[idx] = 255u;
        } else if (*p == '.') {
            ++idx;
        } else {
            break;
        }
        ++p;
    }
    return (parts[0] << 16) | (parts[1] << 8) | parts[2];
}

inline bool LaunchIni_IsNewerVersion(unsigned long remoteVer,
                                        unsigned long localMgrVer,
                                        bool pluginActive,
                                        unsigned long localPluginVer) {
    if (remoteVer == 0u) return false;
    if (remoteVer > localMgrVer) return true;
    if (pluginActive && localPluginVer != 0u && remoteVer > localPluginVer) return true;
    return false;
}

// Nueva revision de la MISMA version (5.2.0 -> 5.2.0 con otro build=).
// update.txt publica el build exacto (YYYYMMDD-HHMM+hash8); si difiere del
// build del Manager actual, hay una actualizacion pendiente aunque la version
// numerica sea identica.
inline bool LaunchIni_IsSameVersionNewRevision(unsigned long remoteVer,
                                               unsigned long localMgrVer,
                                               const char* remoteBuild,
                                               const char* localBuild) {
    if (remoteVer == 0u || remoteVer != localMgrVer) return false;
    if (!remoteBuild || !remoteBuild[0] || !localBuild || !localBuild[0]) return false;
    return strcmp(remoteBuild, localBuild) != 0;
}

inline int LaunchIni_ParsePluginSlotKey(const char* key) {
    if (!key) return 0;
    if (LaunchIni_EqualsNoCase(key, "plugin1")) return 1;
    if (LaunchIni_EqualsNoCase(key, "plugin2")) return 2;
    if (LaunchIni_EqualsNoCase(key, "plugin3")) return 3;
    if (LaunchIni_EqualsNoCase(key, "plugin4")) return 4;
    if (LaunchIni_EqualsNoCase(key, "plugin5")) return 5;
    return 0;
}

inline void LaunchIni_ParseSlots(const char* text, LaunchIniSlots& out) {
    memset(&out, 0, sizeof(out));
    for (int i = 0; i < 5; ++i) out.slots[i].isEmpty = true;
    if (!text) return;
    out.fileFound = true;

    char section[64];
    section[0] = '\0';
    const char* p = text + LaunchIni_BomLen(text);
    while (*p) {
        const char* nl = strchr(p, '\n');
        const size_t lineLen = nl ? static_cast<size_t>(nl - p) : strlen(p);
        char line[kIniLineCap];
        LaunchIni_TrimCopy(p, lineLen, line, sizeof(line));
        if (line[0] == '[' && strlen(line) >= 2u) {
            const char* close = strchr(line, ']');
            if (close) {
                LaunchIni_TrimCopy(line + 1, static_cast<size_t>(close - (line + 1)),
                                   section, sizeof(section));
            }
        } else if (line[0] != '\0' && line[0] != ';' && line[0] != '#') {
            const char* eq = strchr(line, '=');
            if (eq) {
                char key[64];
                char val[kIniValueCap];
                LaunchIni_TrimCopy(line, static_cast<size_t>(eq - line), key, sizeof(key));
                LaunchIni_TrimCopy(eq + 1, strlen(eq + 1), val, sizeof(val));
                if (LaunchIni_EqualsNoCase(section, "Plugins")) {
                    const int slot = LaunchIni_ParsePluginSlotKey(key);
                    if (slot >= 1 && slot <= 5) {
                        LaunchIniSlotInfo& info = out.slots[slot - 1];
                        _snprintf(info.value, sizeof(info.value) - 1u, "%s", val);
                        info.value[sizeof(info.value) - 1u] = '\0';
                        info.isEmpty = (val[0] == '\0');
                        info.isAnyLink = LaunchIni_IsAnyLinkPlugin(val);
                        info.isConflict = LaunchIni_IsConflictingPlugin(val);
                        info.row = info.isAnyLink ? NULL : PluginTable_Lookup(val);
                    }
                } else if (LaunchIni_EqualsNoCase(section, "Paths") &&
                           LaunchIni_EqualsNoCase(key, "Default") && val[0] != '\0') {
                    _snprintf(out.defaultPath, sizeof(out.defaultPath) - 1u, "%s", val);
                    out.defaultPath[sizeof(out.defaultPath) - 1u] = '\0';
                    out.hasDefault = true;
                }
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
}

inline bool LaunchIni_Append(char* out, size_t outCap, size_t& pos, const char* s, size_t n) {
    if (!out || pos + n + 1u > outCap) return false;
    if (n > 0u) memcpy(out + pos, s, n);
    pos += n;
    out[pos] = '\0';
    return true;
}

inline bool LaunchIni_AppendStr(char* out, size_t outCap, size_t& pos, const char* s) {
    return LaunchIni_Append(out, outCap, pos, s, strlen(s));
}

// Copia una linea tal cual, con su fin de linea; si era la ultima y no tenia, pone eol.
inline bool LaunchIni_AppendLine(char* out, size_t outCap, size_t& pos, const char* p, size_t rawLen,
                                 bool hasNl, const char* eol) {
    if (hasNl) return LaunchIni_Append(out, outCap, pos, p, rawLen + 1u);
    return LaunchIni_Append(out, outCap, pos, p, rawLen) && LaunchIni_AppendStr(out, outCap, pos, eol);
}

// Escribe "pluginN = valor". Si la linea sustituida llevaba un comentario detras, lo
// conserva en una linea propia.
inline bool LaunchIni_AppendSlot(char* out, size_t outCap, size_t& pos, const char* key, int slot,
                                 const char* value, const char* oldValue, const char* eol) {
    const char* note = oldValue ? strchr(oldValue, ';') : NULL;
    if (note && !(LaunchIni_AppendStr(out, outCap, pos, note) && LaunchIni_AppendStr(out, outCap, pos, eol))) return false;
    char num[8];
    _snprintf(num, sizeof(num) - 1u, "%d = ", slot);
    num[sizeof(num) - 1u] = '\0';
    return LaunchIni_AppendStr(out, outCap, pos, key) && LaunchIni_AppendStr(out, outCap, pos, num) &&
           LaunchIni_AppendStr(out, outCap, pos, value) && LaunchIni_AppendStr(out, outCap, pos, eol);
}

// Vacia los slots que el usuario eligio (bit 0 = plugin1). No toca nada mas, y nunca
// vacia el de AnyLink.
inline bool LaunchIni_ClearSlots(const char* text, unsigned int mask, char* out, size_t outCap, int* outCleared) {
    if (outCleared) *outCleared = 0;
    if (!text || !out || outCap == 0u || LaunchIni_IsUtf16(text)) return false;
    const char* const eol = LaunchIni_Eol(text);
    size_t pos = 0u;
    out[0] = '\0';
    int cleared = 0;
    bool inPlugins = false;
    const char* p = text + LaunchIni_BomLen(text);
    if (!LaunchIni_Append(out, outCap, pos, text, static_cast<size_t>(p - text))) return false;
    while (*p) {
        const char* nl = strchr(p, '\n');
        const size_t rawLen = nl ? static_cast<size_t>(nl - p) : strlen(p);
        char trimmed[kIniLineCap];
        LaunchIni_TrimCopy(p, rawLen, trimmed, sizeof(trimmed));
        const char* close = trimmed[0] == '[' ? strchr(trimmed, ']') : NULL;
        const char* eq = strchr(trimmed, '=');
        bool done = false;
        if (close) {
            char sec[64];
            LaunchIni_TrimCopy(trimmed + 1, static_cast<size_t>(close - (trimmed + 1)), sec, sizeof(sec));
            inPlugins = LaunchIni_EqualsNoCase(sec, "Plugins");
        } else if (inPlugins && eq && trimmed[0] != ';' && trimmed[0] != '#') {
            char key[64];
            char val[kIniValueCap];
            LaunchIni_TrimCopy(trimmed, static_cast<size_t>(eq - trimmed), key, sizeof(key));
            LaunchIni_TrimCopy(eq + 1, strlen(eq + 1), val, sizeof(val));
            const int slot = LaunchIni_ParsePluginSlotKey(key);
            if (slot != 0 && (mask & (1u << (slot - 1))) != 0u && val[0] && !LaunchIni_IsAnyLinkPlugin(val)) {
                key[6] = '\0';
                if (!LaunchIni_AppendSlot(out, outCap, pos, key, slot, "", val, eol)) return false;
                ++cleared;
                done = true;
            }
        }
        if (!done && !LaunchIni_Append(out, outCap, pos, p, rawLen + (nl ? 1u : 0u))) return false;
        if (!nl) break;
        p = nl + 1;
    }
    if (outCleared) *outCleared = cleared;
    return true;
}

// Edita launch.ini preservando todas las secciones y lineas ajenas (incluido
// [Paths] Default = Aurora).
// preferredSlot: 0 = automatico (reutiliza AnyLink existente o primer hueco),
//                1..5 = slot explicito elegido por el usuario.
inline bool LaunchIni_Edit(const char* existingText,
                           const char* pluginPathValue,
                           int preferredSlot,
                           bool removeConflicts,
                           char* outText,
                           size_t outCap,
                           int* outChosenSlot,
                           int* outConflictsRemoved) {
    if (!pluginPathValue || !pluginPathValue[0] || !outText || outCap < 128u) return false;
    if (preferredSlot < 0 || preferredSlot > 5 || LaunchIni_IsUtf16(existingText)) return false;
    outText[0] = '\0';
    if (outChosenSlot) *outChosenSlot = 0;
    if (outConflictsRemoved) *outConflictsRemoved = 0;

    LaunchIniSlots parsed;
    if (existingText && existingText[0]) {
        LaunchIni_ParseSlots(existingText, parsed);
    } else {
        memset(&parsed, 0, sizeof(parsed));
        for (int i = 0; i < 5; ++i) parsed.slots[i].isEmpty = true;
    }

    char finalSlots[5][kIniValueCap];
    int conflictsRemoved = 0;
    int existingAnyLinkSlot = 0;
    for (int i = 0; i < 5; ++i) {
        finalSlots[i][0] = '\0';
        if (parsed.slots[i].isAnyLink) {
            if (existingAnyLinkSlot == 0) existingAnyLinkSlot = i + 1;
            // Limpiar duplicados viejos de AnyLink; el slot definitivo se asigna abajo.
            finalSlots[i][0] = '\0';
        } else if (removeConflicts && parsed.slots[i].isConflict) {
            ++conflictsRemoved;
            finalSlots[i][0] = '\0';
        } else {
            _snprintf(finalSlots[i], sizeof(finalSlots[i]) - 1u, "%s", parsed.slots[i].value);
            finalSlots[i][sizeof(finalSlots[i]) - 1u] = '\0';
        }
    }

    int chosenSlot = 0;
    if (preferredSlot >= 1 && preferredSlot <= 5) {
        chosenSlot = preferredSlot;
    } else if (existingAnyLinkSlot >= 1 && existingAnyLinkSlot <= 5) {
        chosenSlot = existingAnyLinkSlot;
    } else {
        for (int i = 0; i < 5; ++i) {
            if (finalSlots[i][0] == '\0') {
                chosenSlot = i + 1;
                break;
            }
        }
    }
    if (chosenSlot < 1 || chosenSlot > 5) {
        // Todos los slots ocupados por plugins no conflictivos en modo auto: fail-closed.
        return false;
    }

    _snprintf(finalSlots[chosenSlot - 1], sizeof(finalSlots[chosenSlot - 1]) - 1u, "%s", pluginPathValue);
    finalSlots[chosenSlot - 1][sizeof(finalSlots[chosenSlot - 1]) - 1u] = '\0';

    if (outChosenSlot) *outChosenSlot = chosenSlot;
    if (outConflictsRemoved) *outConflictsRemoved = conflictsRemoved;

    size_t pos = 0u;
    if (!existingText || !existingText[0]) {
        if (!LaunchIni_AppendStr(outText, outCap, pos, "[Plugins]\r\n")) return false;
        for (int i = 0; i < 5; ++i) {
            char buf[kIniLineCap];
            _snprintf(buf, sizeof(buf) - 1u, "plugin%d = %s\r\n", i + 1, finalSlots[i]);
            buf[sizeof(buf) - 1u] = '\0';
            if (!LaunchIni_AppendStr(outText, outCap, pos, buf)) return false;
        }
        return true;
    }

    const char* const eol = LaunchIni_Eol(existingText);
    bool sawPluginsSection = false;
    bool inPluginsSection = false;
    bool writtenSlot[5] = { false, false, false, false, false };

    const char* p = existingText + LaunchIni_BomLen(existingText);
    if (!LaunchIni_Append(outText, outCap, pos, existingText, static_cast<size_t>(p - existingText))) return false;
    while (*p) {
        const char* nl = strchr(p, '\n');
        const size_t rawLen = nl ? static_cast<size_t>(nl - p) : strlen(p);

        char trimmed[kIniLineCap];
        LaunchIni_TrimCopy(p, rawLen, trimmed, sizeof(trimmed));

        if (trimmed[0] == '[' && strchr(trimmed, ']') != NULL) {
            if (inPluginsSection) {
                for (int i = 0; i < 5; ++i) {
                    if (!writtenSlot[i]) {
                        if (!LaunchIni_AppendSlot(outText, outCap, pos, "plugin", i + 1, finalSlots[i], NULL, eol)) return false;
                        writtenSlot[i] = true;
                    }
                }
            }
            const char* close = strchr(trimmed, ']');
            char secName[64];
            LaunchIni_TrimCopy(trimmed + 1, static_cast<size_t>(close - (trimmed + 1)),
                               secName, sizeof(secName));
            inPluginsSection = LaunchIni_EqualsNoCase(secName, "Plugins");
            if (inPluginsSection) sawPluginsSection = true;

            if (!LaunchIni_AppendLine(outText, outCap, pos, p, rawLen, nl != NULL, eol)) return false;
        } else if (inPluginsSection && trimmed[0] != '\0' && trimmed[0] != ';' && trimmed[0] != '#') {
            const char* eq = strchr(trimmed, '=');
            int slot = 0;
            if (eq) {
                char key[64];
                LaunchIni_TrimCopy(trimmed, static_cast<size_t>(eq - trimmed), key, sizeof(key));
                slot = LaunchIni_ParsePluginSlotKey(key);
            }
            if (slot >= 1 && slot <= 5) {
                if (!writtenSlot[slot - 1]) {
                    // Un slot que no cambia se copia tal cual (6.0 fase 7).
                    char val[kIniValueCap];
                    LaunchIni_TrimCopy(eq + 1, strlen(eq + 1), val, sizeof(val));
                    if (strcmp(val, finalSlots[slot - 1]) == 0) {
                        if (!LaunchIni_AppendLine(outText, outCap, pos, p, rawLen, nl != NULL, eol)) return false;
                    } else {
                        if (!LaunchIni_AppendSlot(outText, outCap, pos, "plugin", slot, finalSlots[slot - 1], val, eol)) return false;
                    }
                    writtenSlot[slot - 1] = true;
                }
            } else {
                if (!LaunchIni_AppendLine(outText, outCap, pos, p, rawLen, nl != NULL, eol)) return false;
            }
        } else {
            if (!LaunchIni_AppendLine(outText, outCap, pos, p, rawLen, nl != NULL, eol)) return false;
        }

        if (!nl) break;
        p = nl + 1;
    }

    if (inPluginsSection) {
        for (int i = 0; i < 5; ++i) {
            if (!writtenSlot[i]) {
                if (!LaunchIni_AppendSlot(outText, outCap, pos, "plugin", i + 1, finalSlots[i], NULL, eol)) return false;
                writtenSlot[i] = true;
            }
        }
    } else if (!sawPluginsSection) {
        if (pos > 0u && outText[pos - 1u] != '\n') {
            if (!LaunchIni_AppendStr(outText, outCap, pos, eol)) return false;
        }
        if (!LaunchIni_AppendStr(outText, outCap, pos, eol) ||
            !LaunchIni_AppendStr(outText, outCap, pos, "[Plugins]") ||
            !LaunchIni_AppendStr(outText, outCap, pos, eol)) return false;
        for (int i = 0; i < 5; ++i) {
            if (!LaunchIni_AppendSlot(outText, outCap, pos, "plugin", i + 1, finalSlots[i], NULL, eol)) return false;
        }
    }

    return true;
}

// Donde esta AnyLink en [Plugins], sin interpretar nada mas. Posiciones dentro del texto.
struct LaunchIniSpots {
    bool   any, loads, section;   // loads: alguna linea carga ya 'want'
    size_t at, len;               // valor de la primera linea de AnyLink
    size_t head;                  // justo detras de la linea [Plugins]
    size_t line[5];               // detras del '=' de cada pluginN vacio; 0 = no hay linea
    unsigned int used;            // slots con algo; bit 0 = plugin1
};

// Hdd: y Hdd1:, o Usb: y Usb0:, son la misma unidad.
inline bool LaunchIni_SamePath(const char* a, const char* b) {
    const char* const ca = strchr(a, ':');
    const char* const cb = strchr(b, ':');
    if (!ca || !cb || ca == a || cb == b) return a[0] && LaunchIni_EqualsNoCase(a, b);
    if (!LaunchIni_EqualsNoCase(ca, cb)) return false;
    size_t na = static_cast<size_t>(ca - a), nb = static_cast<size_t>(cb - b);
    if (na == 4u && (LaunchIni_ToLowerAscii(a[0]) == 'h' ? a[3] == '1' : a[3] == '0')) --na;
    if (nb == 4u && (LaunchIni_ToLowerAscii(b[0]) == 'h' ? b[3] == '1' : b[3] == '0')) --nb;
    if (na != nb) return false;
    for (size_t i = 0u; i < na; ++i) {
        if (LaunchIni_ToLowerAscii(a[i]) != LaunchIni_ToLowerAscii(b[i])) return false;
    }
    return true;
}

inline void LaunchIni_FindSpots(const char* text, const char* want, LaunchIniSpots& s) {
    memset(&s, 0, sizeof(s));
    bool inPlugins = false;
    const char* p = text + LaunchIni_BomLen(text);
    while (*p) {
        const char* nl = strchr(p, '\n');
        const char* const end = nl ? nl : p + strlen(p);
        while (p < end && (*p == ' ' || *p == '\t')) ++p;
        const char* q = p;
        if (*p == '[') {
            while (q < end && *q != ']') ++q;
            if (q < end) {
                char sec[64];
                LaunchIni_TrimCopy(p + 1, static_cast<size_t>(q - p - 1), sec, sizeof(sec));
                inPlugins = LaunchIni_EqualsNoCase(sec, "Plugins");
                if (inPlugins && !s.section) {
                    s.section = true;
                    s.head = static_cast<size_t>((nl ? nl + 1 : end) - text);
                }
            }
        } else if (inPlugins && p < end && *p != ';' && *p != '#') {
            while (q < end && *q != '=') ++q;
            char key[64], val[kIniValueCap];
            LaunchIni_TrimCopy(p, static_cast<size_t>(q - p), key, sizeof(key));
            const int slot = q < end ? LaunchIni_ParsePluginSlotKey(key) : 0;
            if (slot != 0) {
                const char* a = ++q;
                while (q < end && *q != ';') ++q;
                const char* b = q;
                while (a < b && (*a == ' ' || *a == '\t')) ++a;
                while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r')) --b;
                LaunchIni_TrimCopy(a, static_cast<size_t>(b - a), val, sizeof(val));
                if (!val[0]) {
                    const char* const eq = strchr(p, '=');
                    if (s.line[slot - 1] == 0u) s.line[slot - 1] = static_cast<size_t>(eq + 1 - text);
                } else {
                    s.used |= 1u << (slot - 1);
                    if (LaunchIni_IsAnyLinkPlugin(val)) {
                        if (want && LaunchIni_SamePath(val, want)) s.loads = true;
                        if (!s.any) {
                            s.any = true;
                            s.at = static_cast<size_t>(a - text);
                            s.len = static_cast<size_t>(b - a);
                        }
                    }
                }
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
}

// Hace que [Plugins] cargue 'value' tocando una sola linea: la de AnyLink o, si no hay, un
// hueco. false si no hay donde ponerla.
inline bool LaunchIni_PointTo(const char* text, const char* value, char* out, size_t outCap) {
    LaunchIniSpots s;
    if (!out || outCap == 0u || LaunchIni_IsUtf16(text)) return false;
    LaunchIni_FindSpots(text, value, s);
    size_t pos = 0u, at = s.at, len = s.len;
    int slot = 0;
    out[0] = '\0';
    if (!s.any) {
        while (slot < 5 && (s.used & (1u << slot)) != 0u) ++slot;
        if (!s.section || slot == 5) return false;
        at = s.line[slot] ? s.line[slot] : s.head;
        len = 0u;
    }
    if (!LaunchIni_Append(out, outCap, pos, text, at)) return false;
    if (s.any) {
        if (!LaunchIni_AppendStr(out, outCap, pos, value)) return false;
    } else if (s.line[slot]) {
        if (!LaunchIni_AppendStr(out, outCap, pos, " ") || !LaunchIni_AppendStr(out, outCap, pos, value)) return false;
    } else {
        const char* const eol = LaunchIni_Eol(text);
        if (text[at - 1u] != '\n' && !LaunchIni_AppendStr(out, outCap, pos, eol)) return false;
        if (!LaunchIni_AppendSlot(out, outCap, pos, "plugin", slot + 1, value, NULL, eol)) return false;
    }
    return LaunchIni_AppendStr(out, outCap, pos, text + at + len);
}

// ---------------------------------------------------------------------------
// pploader.ini (Peer Pressure + pploader 1.2, proferabg/pploader, MIT).
// Lo que hace pploader (pploader/Main.cpp):
//   * FindIniPath(): usa Usb:\pploader.ini si existe; si no, Hdd:\pploader.ini.
//     Si no existe ninguno, crea Hdd:\pploader.ini con Plugin1 = xbdm.
//   * ParsePluginIni(): solo lee claves Plugin1..Plugin5 (sin distinguir
//     mayusculas) dentro de [Plugins]. Una linea sin '=' se ignora.
// AnyLink <= 5.3.0 escribia la ruta como linea suelta y en
// Hdd:\PeerPressure\pploader.ini (#64). Este editor reutiliza LaunchIni_Edit
// (mismo formato [Plugins] / PluginN = ruta) y repara ese formato roto.
// ---------------------------------------------------------------------------
static const char kPpLoaderIniHdd[]    = "Hdd1:\\pploader.ini";   // = Hdd:\pploader.ini
static const char kPpLoaderIniUsb[]    = "Usb0:\\pploader.ini";   // = Usb:\pploader.ini (tiene prioridad)
static const char kPpLoaderIniLegacy[] = "Hdd1:\\PeerPressure\\pploader.ini"; // ruta erronea de <= 5.3.0

static const size_t kPpLoaderIniMax    = 16384u;                  // si es mayor no carga ninguno

// pploader solo crea Hdd:, Usb: y Usb0:. "Hdd1:" es valido en DashLaunch, no ahi.
inline void PpLoaderIni_FixDrive(char* value) {
    if (value && LaunchIni_ContainsNoCase(value, "hdd1:") && value[3] == '1') {
        memmove(value + 3, value + 4, strlen(value + 4) + 1u);
    }
}

// Ini que pploader leera de verdad en el proximo arranque.
inline const char* PpLoaderIni_EffectivePath(bool usbIniExists) {
    return usbIniExists ? kPpLoaderIniUsb : kPpLoaderIniHdd;
}

// Copia el texto quitando, dentro de [Plugins], las lineas sin '=' que
// mencionan AnyLink360 (formato roto de 5.3.0). Tambien quita la marca BOM: pploader no
// la salta y no reconoceria [Plugins]. Todo lo demas se conserva.
inline bool PpLoaderIni_StripBareAnyLinkLines(const char* in, char* out, size_t outCap, int* outRemoved) {
    if (!out || outCap == 0u) return false;
    out[0] = '\0';
    if (outRemoved) *outRemoved = 0;
    if (!in) return true;
    if (LaunchIni_IsUtf16(in)) return false;
    const char* const eol = LaunchIni_Eol(in);
    size_t pos = 0u;
    int removed = 0;
    bool inPlugins = false;
    const char* p = in + LaunchIni_BomLen(in);
    while (*p) {
        const char* nl = strchr(p, '\n');
        const size_t rawLen = nl ? static_cast<size_t>(nl - p) : strlen(p);
        char trimmed[kIniLineCap];
        LaunchIni_TrimCopy(p, rawLen, trimmed, sizeof(trimmed));
        bool drop = false;
        if (trimmed[0] == '[') {
            const char* close = strchr(trimmed, ']');
            if (close) {
                char sec[64];
                LaunchIni_TrimCopy(trimmed + 1, static_cast<size_t>(close - (trimmed + 1)), sec, sizeof(sec));
                inPlugins = LaunchIni_EqualsNoCase(sec, "Plugins");
            } else {
                inPlugins = false;
            }
        } else if (inPlugins && trimmed[0] != '\0' && trimmed[0] != ';' && trimmed[0] != '#' &&
                   strchr(trimmed, '=') == NULL && LaunchIni_IsAnyLinkPlugin(trimmed)) {
            drop = true;
            ++removed;
        }
        if (!drop) {
            if (!LaunchIni_AppendLine(out, outCap, pos, p, rawLen, nl != NULL, eol)) return false;
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (outRemoved) *outRemoved = removed;
    return true;
}

// Reescribe [Plugins] en el orden y con las mayusculas de pploader
// (Plugin1..Plugin5), conservando comentarios, claves ajenas y otras secciones.
inline bool PpLoaderIni_Canonicalize(const char* in, char* out, size_t outCap) {
    if (!in || !out || outCap == 0u) return false;
    LaunchIniSlots slots;
    LaunchIni_ParseSlots(in, slots);
    const char* const eol = LaunchIni_Eol(in);
    size_t pos = 0u;
    out[0] = '\0';
    bool inPlugins = false;
    bool emitted = false;
    const char* p = in;
    while (*p) {
        const char* nl = strchr(p, '\n');
        const size_t rawLen = nl ? static_cast<size_t>(nl - p) : strlen(p);
        char trimmed[kIniLineCap];
        LaunchIni_TrimCopy(p, rawLen, trimmed, sizeof(trimmed));
        bool skip = false;
        if (trimmed[0] == '[') {
            const char* close = strchr(trimmed, ']');
            char sec[64];
            sec[0] = '\0';
            if (close) LaunchIni_TrimCopy(trimmed + 1, static_cast<size_t>(close - (trimmed + 1)), sec, sizeof(sec));
            inPlugins = LaunchIni_EqualsNoCase(sec, "Plugins");
            if (inPlugins) {
                if (emitted) {
                    skip = true; // segunda cabecera [Plugins]: sus claves ya se fusionaron
                } else {
                    if (!LaunchIni_AppendStr(out, outCap, pos, "[Plugins]") || !LaunchIni_AppendStr(out, outCap, pos, eol)) return false;
                    for (int i = 0; i < 5; ++i) {
                        if (!LaunchIni_AppendSlot(out, outCap, pos, "Plugin", i + 1, slots.slots[i].value, NULL, eol)) return false;
                    }
                    emitted = true;
                    skip = true;
                }
            }
        } else if (inPlugins) {
            const char* eq = strchr(trimmed, '=');
            if (eq) {
                char key[64];
                LaunchIni_TrimCopy(trimmed, static_cast<size_t>(eq - trimmed), key, sizeof(key));
                if (LaunchIni_ParsePluginSlotKey(key) != 0) skip = true;
            }
        }
        if (!skip && !(trimmed[0] == '\0' && !nl)) {
            if (!LaunchIni_AppendLine(out, outCap, pos, p, rawLen, nl != NULL, eol)) return false;
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (!emitted) {
        if (!LaunchIni_AppendStr(out, outCap, pos, "[Plugins]") || !LaunchIni_AppendStr(out, outCap, pos, eol)) return false;
        for (int i = 0; i < 5; ++i) {
            if (!LaunchIni_AppendSlot(out, outCap, pos, "Plugin", i + 1, slots.slots[i].value, NULL, eol)) return false;
        }
    }
    return true;
}

// Edita pploader.ini con el formato real de pploader:
//   [Plugins]
//   Plugin1 = Hdd:\PeerPressure\AnyLink360.xex
//   Plugin2 = Hdd:\PeerPressure\thermal-manager.xex
// - Conserva los plugins ajenos (thermal-manager, xbdm...) en su slot.
// - Reutiliza el slot de AnyLink si ya existe; si no, el primer slot vacio.
// - Fail-closed (false) si los 5 slots estan ocupados por plugins ajenos.
// - Si no hay ini, empieza por el contenido por defecto de pploader
//   (Plugin1 = xbdm) cuando xbdmValue no es NULL.
// scratch: buffer de trabajo del llamador (>= tamano del ini + 1).
inline bool PpLoaderIni_Edit(const char* existingText,
                             const char* pluginPathValue,
                             int preferredSlot,
                             bool removeConflicts,
                             const char* xbdmValue,
                             char* scratch,
                             size_t scratchCap,
                             char* outText,
                             size_t outCap,
                             int* outChosenSlot,
                             int* outConflictsRemoved,
                             int* outBareLinesRepaired) {
    if (!pluginPathValue || !pluginPathValue[0] || !scratch || scratchCap < 64u) return false;
    if (outBareLinesRepaired) *outBareLinesRepaired = 0;
    if (existingText && existingText[0]) {
        if (!PpLoaderIni_StripBareAnyLinkLines(existingText, scratch, scratchCap, outBareLinesRepaired))
            return false;
    } else {
        size_t pos = 0u;
        scratch[0] = '\0';
        if (!LaunchIni_AppendStr(scratch, scratchCap, pos, "[Plugins]\r\n")) return false;
        if (xbdmValue && xbdmValue[0]) {
            if (!LaunchIni_AppendStr(scratch, scratchCap, pos, "Plugin1 = ")) return false;
            if (!LaunchIni_AppendStr(scratch, scratchCap, pos, xbdmValue)) return false;
            if (!LaunchIni_AppendStr(scratch, scratchCap, pos, "\r\n")) return false;
        }
    }
    // LaunchIni_Edit escribe en outText; luego se ordena [Plugins] en scratch
    // y se copia de vuelta (los dos buffers deben tener el mismo tamano).
    if (!LaunchIni_Edit(scratch, pluginPathValue, preferredSlot, removeConflicts,
                        outText, outCap, outChosenSlot, outConflictsRemoved))
        return false;
    if (!PpLoaderIni_Canonicalize(outText, scratch, scratchCap)) return false;
    const size_t n = strlen(scratch);
    if (n + 1u > outCap || n > kPpLoaderIniMax) return false;
    memcpy(outText, scratch, n + 1u);
    return true;
}

// Quita AnyLink de un ini (desinstalar o limpiar la ruta erronea de 5.3.0):
// vacia su PluginN y borra lineas sueltas con AnyLink360. No toca nada mas.
inline bool PpLoaderIni_RemoveAnyLink(const char* existingText,
                                      char* scratch, size_t scratchCap,
                                      char* outText, size_t outCap,
                                      int* outRemoved) {
    if (outRemoved) *outRemoved = 0;
    if (!existingText || !scratch || !outText || outCap == 0u) return false;
    int bare = 0;
    if (!PpLoaderIni_StripBareAnyLinkLines(existingText, scratch, scratchCap, &bare)) return false;
    const char* const eol = LaunchIni_Eol(scratch);
    size_t pos = 0u;
    outText[0] = '\0';
    int removed = bare;
    bool inPlugins = false;
    const char* p = scratch;
    while (*p) {
        const char* nl = strchr(p, '\n');
        const size_t rawLen = nl ? static_cast<size_t>(nl - p) : strlen(p);
        char trimmed[kIniLineCap];
        LaunchIni_TrimCopy(p, rawLen, trimmed, sizeof(trimmed));
        bool blanked = false;
        if (trimmed[0] == '[') {
            const char* close = strchr(trimmed, ']');
            char sec[64];
            sec[0] = '\0';
            if (close) LaunchIni_TrimCopy(trimmed + 1, static_cast<size_t>(close - (trimmed + 1)), sec, sizeof(sec));
            inPlugins = LaunchIni_EqualsNoCase(sec, "Plugins");
        } else if (inPlugins) {
            const char* eq = strchr(trimmed, '=');
            if (eq) {
                char key[64];
                char val[kIniValueCap];
                LaunchIni_TrimCopy(trimmed, static_cast<size_t>(eq - trimmed), key, sizeof(key));
                LaunchIni_TrimCopy(eq + 1, strlen(eq + 1), val, sizeof(val));
                const int slot = LaunchIni_ParsePluginSlotKey(key);
                if (slot >= 1 && slot <= 5 && LaunchIni_IsAnyLinkPlugin(val)) {
                    if (!LaunchIni_AppendSlot(outText, outCap, pos, "Plugin", slot, "", val, eol)) return false;
                    blanked = true;
                    ++removed;
                }
            }
        }
        if (!blanked) {
            if (!LaunchIni_AppendLine(outText, outCap, pos, p, rawLen, nl != NULL, eol)) return false;
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (outRemoved) *outRemoved = removed;
    return true;
}
