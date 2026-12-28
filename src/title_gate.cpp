// SPDX-License-Identifier: GPL-3.0-or-later
#include "title_gate.h"

#include <stdio.h>
#include <string.h>

namespace {

char         g_appsDir[260] = "";
unsigned int g_exceptions[TITLE_GATE_MAX_EXCEPTIONS];
int          g_exceptionCount = 0;
unsigned int g_seen[TITLE_GATE_MAX_SEEN];
int          g_seenCount = 0;

void MakePath(char* out, int outSize, const char* fileName) {
    if (outSize <= 0) return;
    out[0] = '\0';
    if (g_appsDir[0] == '\0' || !fileName) return;
    _snprintf(out, static_cast<size_t>(outSize) - 1u, "%s\\%s", g_appsDir, fileName);
    out[outSize - 1] = '\0';
}

bool IsHexDigit(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return c - 'A' + 10;
}

int FindException(unsigned int titleId) {
    for (int i = 0; i < g_exceptionCount; ++i) {
        if (g_exceptions[i] == titleId) return i;
    }
    return -1;
}

int FindSeen(unsigned int titleId) {
    for (int i = 0; i < g_seenCount; ++i) {
        if (g_seen[i] == titleId) return i;
    }
    return -1;
}

// Extrae el primer Title ID hexadecimal de una linea. Acepta comentarios y
// pares clave=valor. Devuelve 0 si no hay ninguno valido.
unsigned int ParseLineId(const char* line) {
    if (!line) return 0u;

    // Buscar un prefijo 0x (ignorando comentarios).
    const char* start = NULL;
    const char* p = line;
    while (*p) {
        if (*p == '#' || *p == ';') break;
        if (*p == '0' && (p[1] == 'x' || p[1] == 'X')) {
            start = p + 2;
            break;
        }
        ++p;
    }

    // Sin prefijo 0x: aceptar "415607D1" o "clave=415607D1".
    if (!start) {
        p = line;
        while (*p == ' ' || *p == '\t') ++p;
        const char* eq = strchr(p, '=');
        if (eq) {
            p = eq + 1;
            while (*p == ' ' || *p == '\t') ++p;
        }
        start = p;
    }

    unsigned int value = 0u;
    int digits = 0;
    while (IsHexDigit(*start) && digits < 8) {
        value = (value << 4) | static_cast<unsigned int>(HexVal(*start));
        ++start;
        ++digits;
    }
    return (digits > 0) ? value : 0u;
}

} // namespace

void TitleGate_Reset() {
    g_exceptionCount = 0;
    g_seenCount = 0;
    memset(g_exceptions, 0, sizeof(g_exceptions));
    memset(g_seen, 0, sizeof(g_seen));
}

void TitleGate_SetAppsDir(const char* appsDir) {
    g_appsDir[0] = '\0';
    if (!appsDir) return;
    _snprintf(g_appsDir, sizeof(g_appsDir) - 1u, "%s", appsDir);
    g_appsDir[sizeof(g_appsDir) - 1] = '\0';
}

bool TitleGate_Load() {
    g_exceptionCount = 0;
    char path[320];
    MakePath(path, sizeof(path), "exceptions.ini");
    if (path[0] == '\0') return false;

    FILE* f = fopen(path, "r");
    if (!f) return false;

    char line[160];
    while (fgets(line, sizeof(line), f)) {
        line[sizeof(line) - 1] = '\0';
        const unsigned int id = ParseLineId(line);
        if (id == 0u) continue;
        if (FindException(id) >= 0) continue;
        if (g_exceptionCount < TITLE_GATE_MAX_EXCEPTIONS) {
            g_exceptions[g_exceptionCount++] = id;
        }
    }
    fclose(f);
    return true;
}

bool TitleGate_Save() {
    char path[320];
    MakePath(path, sizeof(path), "exceptions.ini");
    if (path[0] == '\0') return false;

    FILE* f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# AnyLink 360 - titulos SIN emulacion de mando Xbox 360\n");
    fprintf(f, "# Formato: exception=0x<TITLEID>\n");
    fprintf(f, "[AnyLink360]\n");
    for (int i = 0; i < g_exceptionCount; ++i) {
        fprintf(f, "exception=0x%08X\n", g_exceptions[i]);
    }
    fflush(f);
    fclose(f);
    return true;
}

bool TitleGate_LoadSeen() {
    g_seenCount = 0;
    char path[320];
    MakePath(path, sizeof(path), "seen_titles.txt");
    if (path[0] == '\0') return false;

    FILE* f = fopen(path, "r");
    if (!f) return false;

    char line[160];
    while (fgets(line, sizeof(line), f)) {
        line[sizeof(line) - 1] = '\0';
        const unsigned int id = ParseLineId(line);
        if (id == 0u) continue;
        if (FindSeen(id) >= 0) continue;
        if (g_seenCount < TITLE_GATE_MAX_SEEN) {
            g_seen[g_seenCount++] = id;
        }
    }
    fclose(f);
    return true;
}

bool TitleGate_SaveSeen() {
    char path[320];
    MakePath(path, sizeof(path), "seen_titles.txt");
    if (path[0] == '\0') return false;

    FILE* f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# AnyLink 360 - titulos vistos (los anade el plugin al arrancar)\n");
    for (int i = 0; i < g_seenCount; ++i) {
        fprintf(f, "0x%08X\n", g_seen[i]);
    }
    fflush(f);
    fclose(f);
    return true;
}

bool TitleGate_IsExcluded(unsigned int titleId) {
    if (titleId == 0u) return false;
    return FindException(titleId) >= 0;
}

bool TitleGate_SetExcluded(unsigned int titleId, bool excluded) {
    if (titleId == 0u) return false;
    const int idx = FindException(titleId);
    if (!excluded) {
        if (idx < 0) return false;
        for (int i = idx; i + 1 < g_exceptionCount; ++i) {
            g_exceptions[i] = g_exceptions[i + 1];
        }
        --g_exceptionCount;
        return true;
    }
    if (idx >= 0) return false;
    if (g_exceptionCount >= TITLE_GATE_MAX_EXCEPTIONS) return false;
    g_exceptions[g_exceptionCount++] = titleId;
    return true;
}

bool TitleGate_Remove(unsigned int titleId) {
    return TitleGate_SetExcluded(titleId, false);
}

int TitleGate_Count() {
    return g_exceptionCount;
}

unsigned int TitleGate_GetAt(int idx) {
    if (idx < 0 || idx >= g_exceptionCount) return 0u;
    return g_exceptions[idx];
}

bool TitleGate_MarkSeen(unsigned int titleId) {
    if (titleId == 0u) return false;
    // El ultimo abierto va al final. El orden solo se guarda cuando aparece uno nuevo.
    int at = FindSeen(titleId);
    const bool isNew = at < 0;
    if (isNew && g_seenCount >= TITLE_GATE_MAX_SEEN) at = 0;    // sale el mas antiguo
    if (at >= 0) {
        for (int i = at; i + 1 < g_seenCount; ++i) g_seen[i] = g_seen[i + 1];
        --g_seenCount;
    }
    g_seen[g_seenCount++] = titleId;
    return isNew;
}

bool TitleGate_IsSeen(unsigned int titleId) {
    if (titleId == 0u) return false;
    return FindSeen(titleId) >= 0;
}

int TitleGate_SeenCount() {
    return g_seenCount;
}

unsigned int TitleGate_GetSeenAt(int idx) {
    if (idx < 0 || idx >= g_seenCount) return 0u;
    return g_seen[idx];
}

unsigned int TitleGate_ParseId(const char* text) {
    if (!text) return 0u;
    return ParseLineId(text);
}
