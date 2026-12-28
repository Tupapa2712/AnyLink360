// SPDX-License-Identifier: GPL-3.0-or-later
// El codigo del plugin no usa malloc/free/new del CRT: solo sys_mem.h o las
// funciones del nucleo (ver sys_mem.h).
#include <windows.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "sys_mem.h"

static int g_ok = 0, g_bad = 0, g_files = 0;
static void Check(bool ok, const char* what) { if (ok) ++g_ok; else { ++g_bad; printf("FALLO: %s\n", what); } }

// Quita comentarios y cadenas; conserva los saltos de linea.
static std::string Strip(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            while (i < s.size() && s[i] != '\n') ++i;
            if (i < s.size()) o += '\n';
        } else if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            for (i += 2; i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/'); ++i) if (s[i] == '\n') o += '\n';
            ++i;
        } else if (s[i] == '"' || s[i] == '\'') {
            const char q = s[i];
            for (++i; i < s.size() && s[i] != q && s[i] != '\n'; ++i) if (s[i] == '\\') ++i;
            o += ' ';
        } else o += s[i];
    }
    return o;
}

// Linea de la primera llamada al CRT, o 0.
static int FindCrtAlloc(const std::string& src) {
    static const char* const kNames[] = { "malloc", "calloc", "realloc", "free", "_strdup", "strdup", "new" };
    const std::string s = Strip(src);
    int line = 1;
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '\n') ++line;
        if (!isalpha((unsigned char)s[i]) && s[i] != '_') { ++i; continue; }
        size_t e = i;
        while (e < s.size() && (isalnum((unsigned char)s[e]) || s[e] == '_')) ++e;
        const std::string w = s.substr(i, e - i);
        size_t n = e;
        while (n < s.size() && (s[n] == ' ' || s[n] == '\t')) ++n;
        for (int k = 0; k < 7; ++k) {
            if (w != kNames[k] || n >= s.size()) continue;
            if (k == 6 ? (isalpha((unsigned char)s[n]) || s[n] == '_' || s[n] == '(') : s[n] == '(') return line;
        }
        i = e;
    }
    return 0;
}

static void Scan(const std::string& dir) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::string name = fd.cFileName, path = dir + "\\" + name;
        if (name == "." || name == "..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            // ampjack redirige malloc a ExAllocatePool; xkelib son cabeceras y utilidades de PC.
            if (path != "src\\ampjack" && name != "xkelib") Scan(path);
            continue;
        }
        const size_t dot = name.rfind('.');
        const std::string ext = dot == std::string::npos ? "" : name.substr(dot);
        if ((ext != ".cpp" && ext != ".c" && ext != ".h") || name == "sys_mem.h") continue;
        // Instalar un conjunto entero es cosa del Manager: el plugin solo incluye set_rollback.h.
        if (dir == "src\\common" && (name == "set_install.h" || name == "set_record.h" || name == "set_release.h")) continue;
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) { Check(false, path.c_str()); continue; }
        std::string text;
        char buf[8192];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
        fclose(f);
        ++g_files;
        const int line = FindCrtAlloc(text);
        char msg[600];
        _snprintf(msg, sizeof(msg) - 1, "%s:%d usa memoria del CRT", path.c_str(), line);
        msg[sizeof(msg) - 1] = 0;
        Check(line == 0, msg);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

int main() {
    Check(FindCrtAlloc("a;\nx = (char*)malloc (4);") == 2, "detecta malloc");
    Check(FindCrtAlloc("free(p);") == 1, "detecta free");
    Check(FindCrtAlloc("T* t = new T();") == 1, "detecta new");
    Check(FindCrtAlloc("// malloc(4)\n/* free(p) */ g(\"new X\"); SysMem_Free(p); is_new = 1;") == 0, "ignora comentarios y nombres");
    void* p = SysMem_Alloc(0u);
    Check(p != NULL, "tamano 0 da memoria");
    SysMem_Free(p);
    SysMem_Free(NULL);
    Scan("src");
    Check(g_files > 100, "se ha recorrido src");
    printf("test_sys_mem: %d ok, %d fallos (%d archivos)\n", g_ok, g_bad, g_files);
    return g_bad ? 1 : 0;
}
