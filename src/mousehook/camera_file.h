// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// AnyLink 360 - gestion de camera_addresses.txt (fase 5): listar, activar o
// desactivar una linea sin borrarla e importar validando. Solo C/C++ estandar:
// lo usan el Manager y las pruebas host. El plugin ignora las lineas con '#'.
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "mousehook_guard.h"

static const char* const kCamFileOffPrefix = "#off# ";
static const size_t kCamFileMaxLines = 128;          // las que carga el plugin
static const size_t kCamFileMaxBytes = 64u * 1024u;

struct CamFileEntry {
    size_t line;          // indice de linea dentro del archivo
    bool enabled;
    LearnedCamera cam;
};

static inline void CamFileSplit(const std::string& text, std::vector<std::string>* out) {
    out->clear();
    size_t i = 0;
    if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0) i = 3;   // BOM
    while (i < text.size()) {
        size_t e = text.find('\n', i);
        if (e == std::string::npos) e = text.size();
        size_t n = e - i;
        while (n > 0 && (text[i + n - 1] == '\r' || text[i + n - 1] == ' ' || text[i + n - 1] == '\t')) --n;
        out->push_back(text.substr(i, n));
        i = e + 1;
    }
}

static inline std::string CamFileJoin(const std::vector<std::string>& lines) {
    std::string s;
    for (size_t i = 0; i < lines.size(); ++i) { s += lines[i]; s += "\r\n"; }
    return s;
}

// La linea sin el prefijo de desactivada.
static inline std::string CamFileBody(const std::string& line, bool* enabled) {
    const size_t n = strlen(kCamFileOffPrefix);
    const bool off = line.compare(0, n, kCamFileOffPrefix) == 0;
    if (enabled) *enabled = !off;
    return off ? line.substr(n) : line;
}

// Mismo parser que el plugin y la misma coherencia que exige antes de escribir.
static inline bool CamFileValid(const std::string& body, LearnedCamera* out) {
    return body.size() < 300 && CamParseLine(body.c_str(), out) && MhLineSane(*out);
}

static inline void CamFileList(const std::string& text, std::vector<CamFileEntry>* out) {
    std::vector<std::string> lines;
    CamFileSplit(text, &lines);
    out->clear();
    for (size_t i = 0; i < lines.size(); ++i) {
        CamFileEntry e;
        e.line = i;
        if (CamFileValid(CamFileBody(lines[i], &e.enabled), &e.cam)) out->push_back(e);
    }
}

// Cambia entre activa y desactivada la linea 'line'. false si no es de camara.
static inline bool CamFileToggle(std::string* text, size_t line) {
    std::vector<std::string> lines;
    CamFileSplit(*text, &lines);
    if (line >= lines.size()) return false;
    bool enabled = true;
    const std::string body = CamFileBody(lines[line], &enabled);
    LearnedCamera cam;
    if (!CamFileValid(body, &cam)) return false;
    lines[line] = enabled ? std::string(kCamFileOffPrefix) + body : body;
    *text = CamFileJoin(lines);
    return true;
}

struct CamFileImportResult {
    unsigned int added;
    unsigned int invalid;     // ni vacias ni comentarios, y el parser las rechaza
    unsigned int repeated;
    unsigned int noRoom;      // no caben en kCamFileMaxLines
};

// Anade a 'dest' las lineas validas de 'source', delante de las que habia (la
// primera que coincide gana). No borra nada.
static inline CamFileImportResult CamFileImport(std::string* dest, const std::string& source) {
    CamFileImportResult r = { 0u, 0u, 0u, 0u };
    std::vector<std::string> have, add, fresh;
    CamFileSplit(*dest, &have);
    CamFileSplit(source, &add);
    std::vector<CamFileEntry> entries;
    CamFileList(*dest, &entries);
    size_t count = entries.size();
    for (size_t i = 0; i < add.size(); ++i) {
        size_t skip = 0;
        while (skip < add[i].size() && (add[i][skip] == ' ' || add[i][skip] == '\t')) ++skip;
        const std::string line = add[i].substr(skip);
        if (line.empty() || line[0] == '#') continue;
        LearnedCamera cam;
        if (!CamFileValid(line, &cam)) { ++r.invalid; continue; }
        bool seen = false;
        for (size_t k = 0; k < have.size() && !seen; ++k) seen = CamFileBody(have[k], NULL) == line;
        for (size_t k = 0; k < fresh.size() && !seen; ++k) seen = fresh[k] == line;
        if (seen) { ++r.repeated; continue; }
        if (count >= kCamFileMaxLines) { ++r.noRoom; continue; }
        fresh.push_back(line);
        ++count;
        ++r.added;
    }
    if (r.added != 0u) {
        fresh.insert(fresh.end(), have.begin(), have.end());
        *dest = CamFileJoin(fresh);
    }
    return r;
}

// 1 = leido, 0 = no existe, -1 = error o demasiado grande.
static inline int CamFileRead(const char* path, std::string* out) {
    out->clear();
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    char buf[1024];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        out->append(buf, n);
        if (out->size() > kCamFileMaxBytes) break;
    }
    const bool bad = ferror(f) != 0 || out->size() > kCamFileMaxBytes;
    fclose(f);
    if (bad) out->clear();
    return bad ? -1 : 1;
}

static inline bool CamFileWriteRaw(const char* path, const std::string& text) {
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    bool ok = text.empty() || fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = (fclose(f) == 0) && ok;
    return ok;
}

// Guarda con copia previa en <path>.bak; si la copia falla no se toca nada y si
// falla la escritura se restaura.
static inline bool CamFileSave(const char* path, const std::string& text) {
    std::string old;
    const int had = CamFileRead(path, &old);
    if (had < 0) return false;
    if (had == 1 && !CamFileWriteRaw((std::string(path) + ".bak").c_str(), old)) return false;
    if (CamFileWriteRaw(path, text)) return true;
    if (had == 1) CamFileWriteRaw(path, old);
    return false;
}
