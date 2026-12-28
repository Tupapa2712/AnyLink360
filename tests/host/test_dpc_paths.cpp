// SPDX-License-Identifier: GPL-3.0-or-later
// Lee src/ y sigue las llamadas desde cada funcion que corre en un DPC, en un callback
// de USBD o dentro de un gancho de un juego. Falla si alguna llega, directa o
// indirectamente, al registro, a una espera, a un archivo, a una reserva de memoria o a
// una seccion critica. Argumento opcional: la carpeta src que se examina.
#include "x12a_test.h"
#include <windows.h>
#include <ctype.h>
#include <map>
#include <set>
#include <string>
#include <vector>

typedef std::string Str;

// --- Que se mira ------------------------------------------------------------------
// kUi: gancho del panel de la consola, a IRQL 0 y una vez por accion del usuario; puede
// anotar en el registro (va a memoria) y buscar modulos, pero no esperar ni abrir archivos.
enum RootKind { kDpc = 0, kUi = 1 };
struct Root { const char* file; const char* name; RootKind kind; };
// Funciones que el kernel o un juego llaman sin que el plugin elija el momento.
static const Root kRoots[] = {
#include "dpc_roots.inc"
};
// Ademas, toda funcion que se registre como callback de USBD, DPC o driver, aunque
// alguien olvide apuntarla arriba (ver FindRegistered).

static const char* const kForbidden[] = {
    "LogInfo", "LogError", "LogFlush", "ShowConsoleNotification",
    "Sleep", "SleepEx", "xa_sleep_ms", "KeWaitForSingleObject", "KeWaitForMultipleObjects",
    "WaitForSingleObject", "WaitForMultipleObjects", "WaitForSingleObjectEx", "KeDelayExecutionThread",
    "fopen", "fread", "fwrite", "fclose", "fflush", "remove", "rename", "CreateFileA", "CreateFile", "ReadFile",
    "WriteFile", "DeleteFileA", "MoveFileA", "CreateDirectoryA", "NtCreateFile", "NtOpenFile", "NtReadFile", "NtWriteFile",
    "malloc", "calloc", "realloc", "free", "aj_malloc", "aj_calloc", "aj_free", "SysMem_Alloc", "SysMem_Free",
    "ExAllocatePool", "ExAllocatePoolWithTag", "ExAllocatePoolTypeWithTag", "ExFreePool", "MmAllocatePhysicalMemoryEx",
    "MmFreePhysicalMemory", "XPhysicalAlloc", "XPhysicalFree", "VirtualAlloc", "HeapAlloc",
    "EnterCriticalSection", "RtlEnterCriticalSection", "InitializeCriticalSection",
    "CreateThread", "ExCreateThread", "XexGetModuleHandle", "XexGetProcedureAddress"
};
// Casos revisados a mano: la llamada prohibida no se ejecuta en ese contexto.
struct Allowed { const char* function; const char* callee; const char* why; };
static const Allowed kAllowed[] = {
#include "dpc_allowed.inc"
    { "", "", "" }
};

// --- Lectura ----------------------------------------------------------------------
struct Call { Str name, scope; bool member; int line; };
struct Func { Str file, cls, name; int line; std::vector<Call> calls; };
static std::vector<Func> g_funcs;
static std::map<Str, std::vector<int> > g_byName;
static std::vector<std::pair<Str, Str> > g_registered;  // archivo, funcion

static bool IsWord(char c) { return isalnum(static_cast<unsigned char>(c)) || c == '_'; }

static Str Load(const Str& path) {
    Str s;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
    return s;
}

// Quita comentarios y textos conservando las lineas.
static void Strip(Str& s) {
    for (size_t i = 0; i < s.size();) {
        if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '/') {
            while (i < s.size() && s[i] != '\n') s[i++] = ' ';
        } else if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            while (i < s.size() && !(s[i] == '*' && i + 1 < s.size() && s[i + 1] == '/')) { if (s[i] != '\n') s[i] = ' '; ++i; }
            for (int k = 0; k < 2 && i < s.size(); ++k) s[i++] = ' ';
        } else if (s[i] == '"' || s[i] == '\'') {
            const char q = s[i++];
            while (i < s.size() && s[i] != q && s[i] != '\n') {
                if (s[i] == '\\' && i + 1 < s.size()) { s[i++] = ' '; if (s[i] != '\n') s[i] = ' '; ++i; continue; }
                s[i++] = ' ';
            }
            ++i;
        } else ++i;
    }
}

// Aplica las condiciones que separan consola y PC; las demas ramas se miran todas.
static void Preprocess(Str& s) {
    std::vector<int> st;    // 1 = se queda, 0 = fuera, 2 = condicion desconocida
    size_t i = 0;
    while (i < s.size()) {
        size_t end = s.find('\n', i);
        if (end == Str::npos) end = s.size();
        size_t p = i;
        while (p < end && (s[p] == ' ' || s[p] == '\t')) ++p;
        bool drop = false;
        if (p < end && s[p] == '#') {
            Str d = s.substr(p + 1, end - p - 1);
            while (!d.empty() && isspace(static_cast<unsigned char>(d[0]))) d.erase(0, 1);
            const bool xbox = d.find("_XBOX") != Str::npos;
            const bool host = d.find("_HOST_TEST") != Str::npos;
            if (d.compare(0, 5, "ifdef") == 0 || (d.compare(0, 2, "if") == 0 && d.compare(0, 6, "ifndef") != 0)) {
                const bool neg = d.find('!') != Str::npos;
                st.push_back(xbox ? (neg ? 0 : 1) : (host ? 0 : 2));
            } else if (d.compare(0, 6, "ifndef") == 0) st.push_back(xbox ? 0 : (host ? 1 : 2));
            else if (d.compare(0, 4, "else") == 0) { if (!st.empty() && st.back() != 2) st.back() = 1 - st.back(); }
            else if (d.compare(0, 5, "endif") == 0) { if (!st.empty()) st.pop_back(); }
            drop = true;
            while (end < s.size() && end > 0 && (s[end - 1] == '\\' || (s[end - 1] == '\r' && end > 1 && s[end - 2] == '\\'))) {
                end = s.find('\n', end + 1);
                if (end == Str::npos) end = s.size();
            }
        }
        for (size_t k = 0; k < st.size(); ++k) if (st[k] == 0) drop = true;
        if (drop) for (size_t k = i; k < end; ++k) if (s[k] != '\n') s[k] = ' ';
        i = end + 1;
    }
}

static Str WordBefore(const Str& s, size_t p, size_t& start) {
    while (p > 0 && isspace(static_cast<unsigned char>(s[p - 1]))) --p;
    size_t e = p;
    while (p > 0 && IsWord(s[p - 1])) --p;
    start = p;
    return s.substr(p, e - p);
}

static bool Keyword(const Str& w) {
    static const char* const k[] = { "if", "for", "while", "switch", "return", "sizeof", "catch", "defined", "__except",
        "__declspec", "__attribute__", "do", "else", "case", "new", "delete", "throw", "typedef", "__asm", "asm", "align" };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) if (w == k[i]) return true;
    return w.empty() || isdigit(static_cast<unsigned char>(w[0]));
}

// Nombre de la funcion en una cabecera "tipo A::B(args) ...".
static bool HeaderName(const Str& h, Str& cls, Str& name) {
    int depth = 0;
    for (size_t i = 0; i < h.size(); ++i) {
        if (h[i] == '(') {
            if (depth == 0) {
                size_t at;
                const Str w = WordBefore(h, i, at);
                // Una macro suelta delante, "MACRO(a) tipo f(b) {": el nombre es el siguiente.
                size_t z = i, d = 0;
                do { if (h[z] == '(') ++d; else if (h[z] == ')') --d; ++z; } while (z < h.size() && d > 0);
                while (z < h.size() && isspace(static_cast<unsigned char>(h[z]))) ++z;
                const bool macro = z < h.size() && IsWord(h[z]) && h.compare(z, 5, "const") != 0 && h.find('(', z) != Str::npos;
                if (!Keyword(w) && !macro) {
                    name = w;
                    cls.clear();
                    if (at >= 2 && h[at - 1] == ':' && h[at - 2] == ':') cls = WordBefore(h, at - 2, at);
                    return true;
                }
            }
            ++depth;
        } else if (h[i] == ')') --depth;
        else if (h[i] == '=' && depth == 0) return false;
    }
    return false;
}

static void Parse(const Str& file, const Str& s) {
    std::vector<Str> scope;     // nombre de clase, o vacio para namespace/extern
    size_t stmt = 0;
    int line = 1;
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '\n') { ++line; continue; }
        if (c == ';') { stmt = i + 1; continue; }
        if (c == '}') { if (!scope.empty()) scope.pop_back(); stmt = i + 1; continue; }
        if (c != '{') continue;
        const Str h = s.substr(stmt, i - stmt);
        Str cls, name;
        size_t p = h.find_first_not_of(" \t\r\n");
        const Str lead = p == Str::npos ? Str() : h.substr(p);
        const bool type = lead.compare(0, 5, "class") == 0 || lead.compare(0, 6, "struct") == 0 ||
                          lead.compare(0, 5, "union") == 0 || lead.compare(0, 8, "template") == 0 || lead.compare(0, 7, "typedef") == 0;
        if (lead.compare(0, 9, "namespace") == 0 || (lead.compare(0, 6, "extern") == 0 && lead.find('(') == Str::npos)) {
            scope.push_back("");
            stmt = i + 1;
            continue;
        }
        const bool func = HeaderName(h, cls, name);
        if (type && !func) {
            size_t a = lead.find_first_of(" \t\r\n"), b;
            if (lead.compare(0, 8, "template") == 0) a = lead.rfind("struct") != Str::npos ? lead.rfind("struct") + 6 : lead.size();
            if (lead.compare(0, 7, "typedef") == 0) a = lead.size();
            if (a > lead.size()) a = lead.size();
            while (a < lead.size() && !IsWord(lead[a])) ++a;
            b = a;
            while (b < lead.size() && IsWord(lead[b])) ++b;
            scope.push_back(lead.substr(a, b - a));
            stmt = i + 1;
            continue;
        }
        // Cuerpo hasta la llave que cierra.
        size_t e = i + 1;
        int depth = 1;
        while (e < s.size() && depth > 0) { if (s[e] == '{') ++depth; else if (s[e] == '}') --depth; ++e; }
        if (func) {
            Func f;
            f.file = file;
            f.cls = cls.empty() && !scope.empty() ? scope.back() : cls;
            f.name = name;
            f.line = line;
            int l = line;
            for (size_t k = i; k < e; ++k) {
                if (s[k] == '\n') ++l;
                if (s[k] != '(') continue;
                size_t at;
                Call q;
                q.name = WordBefore(s, k, at);
                if (Keyword(q.name)) continue;
                q.line = l;
                size_t z = at;
                while (z > i && isspace(static_cast<unsigned char>(s[z - 1]))) --z;
                q.member = z > 1 && (s[z - 1] == '.' || (s[z - 1] == '>' && s[z - 2] == '-'));
                if (z > 1 && s[z - 1] == ':' && s[z - 2] == ':') { size_t t; q.scope = WordBefore(s, z - 2, t); }
                f.calls.push_back(q);
            }
            g_byName[name].push_back(static_cast<int>(g_funcs.size()));
            g_funcs.push_back(f);
        }
        for (size_t k = i; k < e; ++k) if (s[k] == '\n') ++line;
        i = e - 1;
        stmt = e;
    }
}

// callback = X;  KeInitializeDpc(&d, X, ...);  xa_usbd_run(X, ...);  AddDevice = X
static void FindRegistered(const Str& file, const Str& s) {
    static const char* const keys[] = { "callback", "AddDevice", "RemoveDevice" };
    static const char* const calls[] = { "KeInitializeDpc", "g_pKeInitDpc", "pInitDpc", "xa_usbd_run", "BtUsbd_RunOnDpc" };
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); ++k) {
        const Str key = keys[k];
        for (size_t p = s.find(key); p != Str::npos; p = s.find(key, p + 1)) {
            size_t q = p + key.size();
            if (IsWord(s[p - 1]) || IsWord(s[q])) continue;
            while (q < s.size() && isspace(static_cast<unsigned char>(s[q]))) ++q;
            if (s[q] != '=' || s[q + 1] == '=') continue;
            const size_t end = s.find(';', q);
            size_t b = end;
            while (b > q && !IsWord(s[b - 1])) --b;
            size_t a = b;
            while (a > q && IsWord(s[a - 1])) --a;
            g_registered.push_back(std::make_pair(file, s.substr(a, b - a)));
        }
    }
    for (size_t k = 0; k < sizeof(calls) / sizeof(calls[0]); ++k) {
        const Str key = calls[k];
        for (size_t p = s.find(key + "("); p != Str::npos; p = s.find(key + "(", p + 1)) {
            if (s.compare(p > 5 ? p - 5 : 0, 5, "void ") == 0) continue;    // su propia definicion
            const size_t end = s.find(';', p);
            // Todas las palabras de los argumentos que resulten ser funciones.
            for (size_t a = p + key.size(); a < end && s[a] != '{'; ++a) {
                if (key == "xa_usbd_run" && s[a] == ',') break;     // solo la funcion, no su dato
                if (!IsWord(s[a]) || IsWord(s[a - 1])) continue;
                size_t b = a;
                while (IsWord(s[b])) ++b;
                g_registered.push_back(std::make_pair(file, s.substr(a, b - a)));
            }
        }
    }
}

static void Walk(const Str& dir, const Str& rel) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const Str n = fd.cFileName;
        if (n == "." || n == "..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (n != "xkelib" && n != "msvc_inc") Walk(dir + "\\" + n, rel + n + "/");
            continue;
        }
        const size_t dot = n.rfind('.');
        const Str ext = dot == Str::npos ? "" : n.substr(dot);
        if (ext != ".cpp" && ext != ".c" && ext != ".h") continue;
        Str s = Load(dir + "\\" + n);
        Strip(s);
        Preprocess(s);
        Parse(rel + n, s);
        FindRegistered(rel + n, s);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

// --- Recorrido --------------------------------------------------------------------
static void Resolve(const Func& from, const Call& c, std::vector<int>& out) {
    std::map<Str, std::vector<int> >::const_iterator it = g_byName.find(c.name);
    if (it == g_byName.end()) return;
    std::vector<int> same, all;
    for (size_t i = 0; i < it->second.size(); ++i) {
        const Func& f = g_funcs[it->second[i]];
        if (!c.scope.empty() && f.cls != c.scope && !f.cls.empty()) continue;
        if (c.member && f.cls.empty()) continue;
        if (!c.member && c.scope.empty() && !f.cls.empty() && f.cls != from.cls) continue;
        all.push_back(it->second[i]);
        if (f.file == from.file) same.push_back(it->second[i]);
    }
    out = same.empty() ? all : same;
}

static RootKind g_kind = kDpc;
static bool Forbidden(const Str& n) {
    if (g_kind == kUi && (n == "LogInfo" || n == "LogError" || n == "XexGetModuleHandle" || n == "XexGetProcedureAddress")) return false;
    for (size_t i = 0; i < sizeof(kForbidden) / sizeof(kForbidden[0]); ++i) if (n == kForbidden[i]) return true;
    return false;
}
static std::set<Str> g_usedAllowed;
static bool IsAllowed(const Str& fn, const Str& callee) {
    for (size_t i = 0; i < sizeof(kAllowed) / sizeof(kAllowed[0]); ++i) {
        if (fn == kAllowed[i].function && callee == kAllowed[i].callee) { g_usedAllowed.insert(fn + ">" + callee); return true; }
    }
    return false;
}

static std::set<Str> g_reported;
static int g_visited = 0;
static void Follow(int root) {
    std::vector<int> queue(1, root);
    std::map<int, int> parent;
    parent[root] = -1;
    for (size_t q = 0; q < queue.size(); ++q) {
        const Func& f = g_funcs[queue[q]];
        ++g_visited;
        for (size_t i = 0; i < f.calls.size(); ++i) {
            const Call& c = f.calls[i];
            if (g_kind == kUi && (c.name == "LogInfo" || c.name == "LogError")) continue;
            if (Forbidden(c.name) && !c.member) {
                if (IsAllowed(f.name, c.name)) continue;
                char at[32];
                _snprintf(at, sizeof(at), ":%d", c.line);
                const Str key = f.file + at + " " + c.name;
                if (!g_reported.insert(key).second) continue;
                Str path;
                for (int n = queue[q]; n >= 0; n = parent[n]) path = g_funcs[n].name + (path.empty() ? "" : " > ") + path;
                printf("%s%s: %s llega a %s\n", f.file.c_str(), at, path.c_str(), c.name.c_str());
                continue;
            }
            std::vector<int> to;
            Resolve(f, c, to);
            for (size_t k = 0; k < to.size(); ++k) {
                if (IsAllowed(f.name, c.name)) continue;
                if (parent.count(to[k])) continue;
                parent[to[k]] = queue[q];
                queue.push_back(to[k]);
            }
        }
    }
}

int main(int argc, char** argv) {
    const Str src = argc > 1 && strstr(argv[1], "src") ? argv[1] : "src";
    Walk(src, "");
    CHECK(g_funcs.size() > 1500u);
    std::set<int> roots, ui;
    for (size_t i = 0; i < sizeof(kRoots) / sizeof(kRoots[0]); ++i) {
        bool found = false;
        const std::vector<int>& v = g_byName[kRoots[i].name];
        for (size_t k = 0; k < v.size(); ++k) {
            if (g_funcs[v[k]].file == kRoots[i].file) { (kRoots[i].kind == kUi ? ui : roots).insert(v[k]); found = true; }
        }
        if (!found) printf("raiz que ya no existe: %s en %s\n", kRoots[i].name, kRoots[i].file);
        CHECK(found);
    }
    for (size_t i = 0; i < g_registered.size(); ++i) {
        const std::vector<int>& v = g_byName[g_registered[i].second];
        for (size_t k = 0; k < v.size(); ++k) if (g_funcs[v[k]].file == g_registered[i].first) roots.insert(v[k]);
    }
    for (std::set<int>::const_iterator it = roots.begin(); it != roots.end(); ++it) Follow(*it);
    g_kind = kUi;
    for (std::set<int>::const_iterator it = ui.begin(); it != ui.end(); ++it) Follow(*it);
    CHECK(g_reported.empty());
    // UsbAudioAddDevice corre dentro del aviso de USBD.
    // Abrir un endpoint desde un hilo es entrar en USBD desde otra CPU: siempre por UsbdDpc_*.
    static const char* const kSerialized[] = { "usb_audio.cpp", "usb_hid.cpp" };
    for (size_t i = 0; i < g_funcs.size(); ++i) {
        if (g_funcs[i].file != kSerialized[0] && g_funcs[i].file != kSerialized[1]) continue;
        if (g_funcs[i].name == "UsbAudioAddDevice") continue;
        for (size_t k = 0; k < g_funcs[i].calls.size(); ++k) {
            const Str& n = g_funcs[i].calls[k].name;
            const bool direct = n == "pOpenEndpoint" || n == "pOpenDefault" || n == "p_OpenEndpoint" ||
                                n == "p_OpenDefaultEndpoint" || n == "pCloseEndpoint" || n == "pCloseDefault";
            if (direct) printf("USBD sin pasar por el DPC: %s en %s\n", n.c_str(), g_funcs[i].name.c_str());
            CHECK(!direct);
        }
    }
    for (size_t i = 0; kAllowed[i].function[0]; ++i) {
        const bool used = g_usedAllowed.count(Str(kAllowed[i].function) + ">" + kAllowed[i].callee) != 0;
        if (!used) printf("excepcion que ya no hace falta: %s > %s\n", kAllowed[i].function, kAllowed[i].callee);
        CHECK(used);
    }
    printf("%u funciones leidas, %u raices, %d visitas, %u rutas prohibidas\n", static_cast<unsigned>(g_funcs.size()),
           static_cast<unsigned>(roots.size() + ui.size()), g_visited, static_cast<unsigned>(g_reported.size()));
    return Finish("test_dpc_paths");
}
