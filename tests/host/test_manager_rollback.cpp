// SPDX-License-Identifier: GPL-3.0-or-later
// X1: instalacion del conjunto entero con un corte o un fallo en CADA operacion de disco.
// Despues de recuperar solo valen dos estados: todo lo de antes o todo lo nuevo.
#include "src/common/set_install.h"
extern "C" {
#include "src/ampjack/core/sha256.h"
}
#include <windows.h>
#include <direct.h>
#include <map>
#include <string>
#include <vector>

static int g_checks = 0, g_fails = 0;
static std::string g_what;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; if (g_fails < 40) printf("FAIL %d: %s [%s]\n", __LINE__, #c, g_what.c_str()); } } while (0)

static std::string g_root;
typedef std::map<std::string, std::string> Tree;

static std::string Get(const std::string& p) {
    std::string s;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return "<no>";
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0; ) s.append(b, n);
    fclose(f);
    return s;
}
static void Dirs(const std::string& p) {
    for (size_t i = 3; i < p.size(); ++i) if (p[i] == '\\') _mkdir(p.substr(0, i).c_str());
}
static void Put(const std::string& p, const std::string& d) {
    Dirs(p);
    FILE* f = fopen(p.c_str(), "wb");
    if (f) { fwrite(d.data(), 1, d.size(), f); fclose(f); }
}
static void Walk(const std::string& dir, const std::string& rel, Tree& t, bool del) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::string n = fd.cFileName;
        if (n == "." || n == "..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            Walk(dir + "\\" + n, rel + "\\" + n, t, del);
            if (del) RemoveDirectoryA((dir + "\\" + n).c_str());
        } else if (del) DeleteFileA((dir + "\\" + n).c_str());
        else t[rel + "\\" + n] = Get(dir + "\\" + n);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
static Tree Snap() { Tree t; Walk(g_root, "", t, false); return t; }
static void Reset(const Tree& t) {
    Tree none;
    Walk(g_root, "", none, true);
    for (Tree::const_iterator i = t.begin(); i != t.end(); ++i) Put(g_root + i->first, i->second);
}
static std::string Sha(const std::string& d) {
    unsigned char h[32];
    char hex[65];
    struct sha256 c;
    sha256_init(&c);
    sha256_update(&c, d.data(), d.size());
    sha256_final(&c, h);
    for (int i = 0; i < 32; ++i) sprintf(hex + i * 2, "%02x", h[i]);
    return hex;
}

enum Fault { F_NONE, F_FAIL, F_CUT_HALF, F_CUT_AFTER };
class TestFs : public SetFs {
public:
    int op, at;
    Fault mode;
    bool dead;
    int noRename;             // 1: un .xex en uso no deja cambiarle el nombre; 2: ni borrarlo
    unsigned long freeKb;
    bool usbAway;
    TestFs() : op(0), at(0), mode(F_NONE), dead(false), noRename(0), freeKb(1000000ul), usbAway(false) {}
    // 0: hacerla; 1: fallar dejando la mitad; 2: hacerla y cortar
    int Step() {
        if (dead) return 3;
        if (++op != at) return 0;
        if (mode == F_CUT_HALF) { dead = true; return 1; }
        if (mode == F_CUT_AFTER) { dead = true; return 2; }
        return mode == F_FAIL ? 1 : 0;
    }
    static void Half(const char* dst, const std::string& d) {
        FILE* f = fopen(dst, "wb");
        if (f) { fwrite(d.data(), 1, d.size() / 2, f); fclose(f); }
    }
    static bool Protected(const std::string& p) {
        return p.compare(0, g_root.size() + 9, g_root + "\\AnyLink\\") != 0 && p.size() > 4 &&
               p.compare(p.size() - 4, 4, ".xex") == 0;
    }
    virtual bool Exists(const char* p) { return !dead && FileTxnFs::Exists(p); }
    virtual bool Digest(const char* p, FileDigest& d) { const int s = Step(); return (s == 0 || s == 2) && FileTxnFs::Digest(p, d); }
    virtual bool Copy(const char* a, const char* b) {
        const int s = Step();
        if (s == 3) return false;
        if (s == 1) { Half(b, Get(a)); return false; }
        return FileTxnFs::Copy(a, b) && s == 0;
    }
    virtual bool Write(const char* p, const void* d, size_t n) {
        const int s = Step();
        if (s == 3) return false;
        if (s == 1) { Half(p, std::string(static_cast<const char*>(d), n)); return false; }
        return FileTxnFs::Write(p, d, n) && s == 0;
    }
    virtual bool Rename(const char* a, const char* b) {
        const int s = Step();
        if (s == 1 || s == 3) return false;
        if (noRename && strstr(b, ".old") && Protected(a)) return false;
        return FileTxnFs::Rename(a, b) && s == 0;
    }
    virtual bool Remove(const char* p) {
        const int s = Step();
        if (noRename == 2 && FileTxnFs::Exists(p) && Protected(p)) return false;
        return (s == 0 || s == 2) && FileTxnFs::Remove(p);
    }
    virtual bool MakeDir(const char* p) {
        const int s = Step();
        if (s == 1 || s == 3) return false;
        return CreateDirectoryA(p, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
    }
    virtual bool RemoveDir(const char* p) { const int s = Step(); return (s == 0 || s == 2) && RemoveDirectoryA(p) != 0; }
    virtual bool Sha256(const char* p, char hex[65]) {
        const int s = Step();
        if (s == 1 || s == 3 || !FileTxnFs::Exists(p)) return false;
        strcpy(hex, Sha(Get(p)).c_str());
        return true;
    }
    virtual bool FreeKb(const char*, unsigned long& kb) { kb = freeKb; return true; }
    virtual bool Mounted(const char*) { return !usbAway; }
};

static const char kPlugin[] = "\\AnyLink360.xex";
static const char kIni[] = "\\launch.ini";
static const char kMgr[] = "\\Apps\\AnyLink 360 Manager\\default.xex";
static const char kDir[] = "\\Apps\\AnyLink 360\\";
static const char kDl[] = "\\AnyLink\\update\\dl\\";

struct Job {
    std::vector<SetItem> items;
    void Add(const char* path, const std::string& data, SetKind kind, bool move) {
        SetItem it;
        memset(&it, 0, sizeof(it));
        strcpy(it.path, path);
        char n[16];
        sprintf(n, "%02d", static_cast<int>(items.size()));
        const std::string src = g_root + kDl + n;
        if (kind < SK_KEEP) {
            Put(src, data);
            strcpy(it.src, src.c_str());
            strcpy(it.sha, Sha(data).c_str());
            it.size = static_cast<unsigned long>(data.size());
        } else if (!data.empty()) strcpy(it.sha, Sha(data).c_str());
        it.kind = static_cast<unsigned char>(kind);
        it.moveSrc = move;
        items.push_back(it);
    }
};

static Tree Old() {
    Tree t;
    t[kPlugin] = "XEX2 plugin 5.3";
    t[kIni] = "[Plugins]\r\nplugin1 = Hdd:\\otro.xex\r\nplugin2 = Hdd:\\AnyLink360.xex\r\n";
    t["\\otro.xex"] = "plugin ajeno";
    t[kMgr] = "XEX2 manager 5.3";
    t[std::string(kDir) + "pads.db"] = "base vieja";
    t[std::string(kDir) + "xw.presets"] = "igual en las dos";
    t[std::string(kDir) + "config.ini"] = "language=1\r\n";
    t[std::string(kDir) + "mappings\\1.map"] = "del usuario";
    t[std::string(kDir) + "firmware\\rtl8192ee_fw.bin"] = "ya no existe";
    t[std::string(kDir) + "firmware\\mio.bin"] = "puesto por el usuario";
    return t;
}
static Tree Fresh() {
    Tree t = Old();
    t[kPlugin] = "XEX2 plugin 6.1 nuevo";
    t[kIni] = "[Plugins]\r\nplugin1 = Hdd:\\otro.xex\r\nplugin2 = Hdd:\\AnyLink360.xex\r\nplugin3 =\r\n";
    t[kMgr] = "XEX2 manager 6.1 nuevo";
    t[std::string(kDir) + "pads.db"] = "base nueva";
    t[std::string(kDir) + "firmware\\nuevo.bin"] = "firmware nuevo";
    t[std::string(kDir) + "licenses\\hostap\\BSD.txt"] = "licencia";
    t.erase(std::string(kDir) + "firmware\\rtl8192ee_fw.bin");
    return t;
}
static void Fill(Job& j, const Tree& want) {
    // Desordenado a proposito: el orden lo pone Set_Commit.
    j.Add(kIni, want.find(kIni)->second, SK_LOADER, false);
    j.Add(kPlugin, want.find(kPlugin)->second, SK_PLUGIN, true);
    j.Add(kMgr, want.find(kMgr)->second, SK_MANAGER, true);
    static const char* const kData[] = { "pads.db", "xw.presets", "firmware\\nuevo.bin", "licenses\\hostap\\BSD.txt" };
    for (int i = 0; i < 4; ++i) {
        const std::string p = std::string(kDir) + kData[i];
        j.Add(p.c_str(), want.find(p)->second, SK_DATA, i != 0);
    }
    j.Add((std::string(kDir) + "config.ini").c_str(), "", SK_KEEP, false);
    j.Add((std::string(kDir) + "firmware\\rtl8192ee_fw.bin").c_str(), "ya no existe", SK_DELETE, false);
    j.Add((std::string(kDir) + "firmware\\mio.bin").c_str(), "otro contenido", SK_DELETE, false);
}
static void Plan(SetPlan& p, Job& j, const char* ver, const char* from, const char* build) {
    memset(&p, 0, sizeof(p));
    p.item = &j.items[0];
    p.count = static_cast<int>(j.items.size());
    p.root = g_root.c_str();
    strcpy(p.fromVersion, ver);
    strcpy(p.fromBuild, from);
    strcpy(p.fromVariant, "rgh");
    strcpy(p.build, build);
}
static const char kB1[] = "20261223-0214+4e162d63";
static const char kB2[] = "20270101-0000+00000001";
static const char kB3[] = "20270201-0000+00000002";

// Lo instalado sin lo propio de la actualizacion.
static Tree Installed(bool* litter) {
    Tree t = Snap(), out;
    if (litter) *litter = false;
    for (Tree::iterator i = t.begin(); i != t.end(); ++i) {
        if (i->first.compare(0, 9, "\\AnyLink\\") == 0) continue;
        const std::string e = i->first.size() > 4 ? i->first.substr(i->first.size() - 4) : "";
        if (e == ".new" || e == ".old" || e == ".bak" || e == ".bnw" || e == ".src") { if (litter) *litter = true; continue; }
        out[i->first] = i->second;
    }
    return out;
}
static bool HasJournal() { return Get(g_root + SET_JOURNAL) != "<no>"; }

// En cualquier instante: el ini esta entero y su plugin, si esta, esta entero.
static void Bootable(const Tree& a, const Tree& b, bool inPlace) {
    const std::string ini = Get(g_root + kIni);
    const std::string old = Get(g_root + "\\launch.ini.old");
    CHECK(ini == a.find(kIni)->second || ini == b.find(kIni)->second || (ini == "<no>" && old != "<no>"));
    const std::string x = Get(g_root + kPlugin);
    CHECK(x == a.find(kPlugin)->second || x == b.find(kPlugin)->second || x == "<no>" || (inPlace && HasJournal()));
    if (ini == b.find(kIni)->second && a.find(kIni)->second != ini) CHECK(x == b.find(kPlugin)->second || HasJournal());
}

static int Run(Fault mode, int at, int noRename, SetResult* res, TestFs* outFs) {
    const Tree before = Old();
    Reset(before);
    Job j;
    Fill(j, Fresh());
    SetPlan p;
    Plan(p, j, "5.3.0", kB1, kB2);
    TestFs fs;
    fs.mode = mode;
    fs.at = at;
    fs.noRename = noRename;
    const SetResult r = Set_Install(fs, p);
    if (res) *res = r;
    if (outFs) *outFs = fs;
    return fs.op;
}

static int g_inis = 0;
static char g_mem[kSetKeepMem];
static bool Guard(TestFs& fs, const char* build, bool failed, RollbackResult& rb) {
    g_inis = 0;
    return Set_GuardBoot(fs, g_root.c_str(), build, failed, failed ? g_mem : NULL, rb, g_inis);
}
static RollbackResult GoBack(TestFs& fs, const char* build) { return Set_GoBack(fs, g_root.c_str(), build, g_inis); }

// Un ini que el usuario cambia despues de instalar. before: lo que habia; edit: ini tras instalar
// ("" = no se toca); want: como debe quedar al volver; what: lo que se dice.
static const char kOther[] = "\\Plugins\\AnyLink360.xex";
static void UserIni(const char* name, const Tree& before, const std::string& ini, const std::string& edit,
                    const std::string& want, int what, bool moved, const std::string& iniPath) {
    g_what = name;
    Tree start, end;
    // Cada operacion en los tres casos distintos; en los demas, una de cada tres: tarda.
    const int step = strcmp(name, "plugin ajeno") == 0 || strcmp(name, "otra ruta") == 0 || what == SETI_SAVED ? 1 : 3;
    for (int pass = 0; pass < 3; ++pass) {              // 0: normal; 1: cortes al volver; 2: cortes al arrancar
        for (int at = pass ? 1 : 0; at < 400; at += step) {
            char w[96];
            sprintf(w, "%s pasada %d op %d", name, pass, at);
            g_what = w;
            Reset(before);
            Job j;
            j.Add(kPlugin, "XEX2 plugin 6.1 nuevo", SK_PLUGIN, true);
            j.Add(iniPath.c_str(), ini, SK_LOADER, false);
            if (moved) j.Add(kOther, "", SK_DELETE, false);
            SetPlan p;
            Plan(p, j, "5.3.0", kB1, kB2);
            TestFs fs;
            CHECK(Set_Install(fs, p) == SETR_OK);
            const std::string disk = iniPath[0] == '\\' ? g_root + iniPath : iniPath;
            const std::string rel = disk.substr(g_root.size());
            if (!edit.empty()) Put(disk, edit);
            start = Installed(NULL);
            end = before;
            if (want.empty()) end.erase(rel); else end[rel] = want;
            TestFs cut;
            cut.at = at;
            cut.mode = at == 0 ? F_NONE : (at & 1) ? F_CUT_HALF : F_CUT_AFTER;
            RollbackResult rb = RB_OK;
            if (pass == 2) {
                // Sin plugin anterior en el mismo sitio no hay nada pendiente que vigilar.
                Put(g_root + SET_PENDING, std::string("build=") + kB2 + "\r\nbackup=" + p.backup + "\r\nend=1\r\n");
                CHECK(Guard(cut, kB2, true, rb));
            } else rb = GoBack(cut, kB2);
            if (!cut.dead) { CHECK(rb == RB_OK && g_inis == what && Installed(NULL) == end); }
            TestFs ok;
            if (at & 2) Guard(ok, kB2, false, rb);          // lo termina el plugin o el Manager
            CHECK(rb == RB_OK || cut.dead);
            CHECK(Set_Recover(ok, g_root.c_str()) != SETV_BROKEN);
            const Tree now = Installed(NULL);
            CHECK(now == end || (cut.dead && now == start));
            CHECK(!HasJournal());
            if (what & SETI_SAVED) CHECK(now == start || Get(disk + ".bak") == edit);
            else CHECK(Get(disk + ".bak") == "<no>");
            if (now == start) {                                  // y se puede repetir
                CHECK(GoBack(ok, kB2) == RB_OK && Installed(NULL) == end);
            }
            if (pass == 0 || !cut.dead) break;
        }
    }
}

static void UserInis() {
    const std::string mine = "Hdd:\\AnyLink360.xex", older = "Hdd:\\Plugins\\AnyLink360.xex";
    const std::string head = "; mio\r\n[Paths]\r\nDefault = Hdd:\\Aurora\\Aurora.xex\r\n[Plugins]\r\nplugin1 = Hdd:\\otro.xex\r\n";
    const std::string foreign = "plugin3 = Hdd:\\nuevo.xex\r\n[Settings]\r\nnxemini = false\r\n";
    const std::string fresh = head + "plugin2 = " + mine + "\r\n";
    Tree a;
    a[kPlugin] = "XEX2 plugin 5.3";
    a["\\otro.xex"] = "plugin ajeno";
    a[kIni] = head + "plugin2 = Hdd1:\\AnyLink360.xex\r\n";
    UserIni("sin cambios", a, fresh, "", a[kIni], 0, false, kIni);
    UserIni("plugin ajeno", a, fresh, fresh + foreign, fresh + foreign, SETI_KEPT, false, kIni);
    UserIni("sin AnyLink", a, fresh, head + foreign, head.substr(0, head.find("plugin1")) + "plugin2 = Hdd1:\\AnyLink360.xex\r\n" +
            head.substr(head.find("plugin1")) + foreign, SETI_KEPT | SETI_POINTED, false, kIni);
    UserIni("hueco", a, fresh, head + "plugin2 =\r\n" + foreign, head + "plugin2 = Hdd1:\\AnyLink360.xex\r\n" + foreign,
            SETI_KEPT | SETI_POINTED, false, kIni);
    std::string full = "[plugins]\n";
    for (int i = 1; i < 6; ++i) { char l[48]; sprintf(l, "plugin%d = Hdd:\\p%d.xex\n", i, i); full += l; }
    UserIni("lleno", a, fresh, full, a[kIni], SETI_SAVED, false, kIni);
    UserIni("utf16", a, fresh, std::string("\xFF\xFE[\0P\0", 6), a[kIni], SETI_SAVED, false, kIni);
    UserIni("enorme", a, fresh, fresh + ";" + std::string(17000, 'x'), a[kIni], SETI_SAVED, false, kIni);
    UserIni("vacio", a, fresh, fresh + foreign, fresh + foreign, SETI_KEPT, false, "\\pploader.ini");

    // El que vuelve esta en otra ruta: cambia solo esa linea.
    Tree m = a;
    m[kOther] = m[kPlugin];
    m.erase(kPlugin);
    m[kIni] = head + "plugin2 = " + older + "\r\n";
    UserIni("otra ruta", m, fresh, fresh + foreign, m[kIni] + foreign, SETI_KEPT | SETI_POINTED, true, kIni);
    UserIni("otra ruta con nota", m, fresh, head + "Plugin2=" + mine + "  ; nota\r\n" + foreign,
            head + "Plugin2=" + older + "  ; nota\r\n" + foreign, SETI_KEPT | SETI_POINTED, true, kIni);
    Tree none = m;
    none.erase(kIni);
    UserIni("no existia", none, fresh, "", "", 0, true, kIni);
    UserIni("no existia y cambio", none, fresh, fresh + foreign, m[kIni] + foreign, SETI_KEPT | SETI_POINTED, true, kIni);
    // En otra unidad.
    const std::string usb = g_root + "\\usb\\launch.ini";
    Tree u = m;
    u["\\usb\\launch.ini"] = m[kIni];
    UserIni("usb", u, fresh, fresh + foreign, m[kIni] + foreign, SETI_KEPT | SETI_POINTED, true, usb);

    g_what = "unidad quitada";
    for (int had = 0; had < 2; ++had) {
        Tree before = had ? u : m;
        Reset(before);
        Dirs(usb);
        Job j;
        j.Add(kPlugin, "XEX2 plugin 6.1 nuevo", SK_PLUGIN, true);
        j.Add(usb.c_str(), fresh, SK_LOADER, false);
        j.Add(kOther, "", SK_DELETE, false);
        SetPlan p;
        Plan(p, j, "5.3.0", kB1, kB2);
        TestFs fs;
        CHECK(Set_Install(fs, p) == SETR_OK);
        const Tree b = Installed(NULL);
        fs.usbAway = true;
        CHECK(GoBack(fs, kB2) == RB_DRIVE && Installed(NULL) == b && !HasJournal());
        // Corte ya empezado: no se da por terminado hasta que vuelva la unidad.
        CHECK(Set_WriteJournal(fs, g_root.c_str(), "apply", p.backup, kB2));
        RollbackResult rb = RB_OK;
        CHECK(Guard(fs, kB2, false, rb) && rb == RB_FAILED && HasJournal());
        CHECK(Get(usb) == fresh && Get(g_root + kPlugin) != "<no>");
        fs.usbAway = false;
        CHECK(Guard(fs, kB2, false, rb) && rb == RB_OK && Installed(NULL) == before && !HasJournal());
    }

    // Dos copias, con cambios del usuario entre medias y al final; cortes en cada operacion.
    for (int mid = 0; mid < 2; ++mid) {
        for (int at = 0; at < 600; ++at) {
            char w[64];
            sprintf(w, "cadena %d op %d", mid, at);
            g_what = w;
            Reset(m);
            TestFs fs;
            SetPlan p;
            {
                Job j;
                j.Add(kPlugin, "XEX2 6.1", SK_PLUGIN, true);
                j.Add(kIni, fresh, SK_LOADER, false);
                j.Add(kOther, "", SK_DELETE, false);
                Plan(p, j, "5.3.0", kB1, kB2);
                CHECK(Set_Install(fs, p) == SETR_OK);
            }
            if (mid) Put(g_root + kIni, fresh + foreign);
            const std::string two = Get(g_root + kIni) + "; 6.1 completada\r\n";
            {
                Job j;                                       // reparar la misma: tambien es una copia
                j.Add(kIni, two, SK_LOADER, false);
                j.Add(kPlugin, "XEX2 6.1 reparada", SK_PLUGIN, true);
                Plan(p, j, "6.1.0", kB2, kB2);
                CHECK(Set_Install(fs, p) == SETR_OK);
            }
            const std::string last = "plugin4 = Hdd:\\ultimo.xex\r\n";
            if (!mid) Put(g_root + kIni, two + last);
            Tree end = m;
            end[kIni] = mid ? m[kIni] + foreign : m[kIni] + "; 6.1 completada\r\n" + last;
            TestFs cut;
            cut.at = at;
            cut.mode = at == 0 ? F_NONE : (at & 1) ? F_CUT_HALF : F_CUT_AFTER;
            const RollbackResult rb = GoBack(cut, kB2);
            if (!cut.dead) CHECK(rb == RB_OK && Installed(NULL) == end && g_inis == (SETI_KEPT | SETI_POINTED));
            TestFs ok;
            CHECK(Set_Recover(ok, g_root.c_str()) != SETV_BROKEN);
            // Un corte entre las dos copias deja la primera deshecha; repetir acaba.
            const RollbackResult again = GoBack(ok, kB2);
            CHECK(again == RB_OK || again == RB_NO_BACKUP);
            CHECK(Installed(NULL) == end && !HasJournal());
            if (at != 0 && !cut.dead) break;
        }
    }

    // Copia sin la linea put=: no se sabe si lo cambio alguien, asi que se conserva.
    g_what = "sin put";
    {
        Reset(a);
        Job j;
        j.Add(kPlugin, "XEX2 6.1", SK_PLUGIN, true);
        j.Add(kIni, fresh, SK_LOADER, false);
        SetPlan p;
        Plan(p, j, "5.3.0", kB1, kB2);
        TestFs fs;
        CHECK(Set_Install(fs, p) == SETR_OK);
        const std::string index = g_root + SET_DIR_BACKUP "\\" + p.backup + "\\index.txt";
        std::string t = Get(index);
        const size_t i = t.find("put=");
        CHECK(i != std::string::npos);
        t.erase(i, t.find('\n', i) + 1 - i);
        Put(index, t);
        CHECK(GoBack(fs, kB2) == RB_OK && Get(g_root + kIni) == fresh && Get(g_root + kPlugin) == a[kPlugin]);
    }
}

int main(int argc, char** argv) {
    char full[MAX_PATH];
    _fullpath(full, argc > 1 ? argv[1] : "build\\host_msvc\\test_manager_rollback", MAX_PATH);
    g_root = std::string(full) + "\\r";
    Dirs(g_root + "\\x");
    const Tree a = Old(), b = Fresh();
    bool litter = false;
    SetResult r = SETR_OK;

    // Normal: todo lo nuevo, se borra solo lo que se sabe que sobra y queda la copia.
    const int total = Run(F_NONE, 0, 0, &r, NULL);
    CHECK(r == SETR_OK);
    CHECK(Installed(&litter) == b && !litter && !HasJournal());
    CHECK(Get(g_root + SET_PENDING).find(kB2) != std::string::npos);
    CHECK(Get(g_root + "\\AnyLink\\backup\\5.3.0_20261223-0214\\index.txt").find("version=5.3.0") != std::string::npos);
    {   // Repetirla no hace nada.
        Job j;
        Fill(j, b);
        SetPlan p;
        Plan(p, j, "6.1.0", kB2, kB2);
        TestFs fs;
        CHECK(Set_Install(fs, p) == SETR_NOTHING);
        CHECK(Installed(&litter) == b && !HasJournal());
    }
    // Volver atras con lo que dejo esa instalacion.
    {
        TestFs fs;
        char name[kSetNameMax];
        CHECK(Set_Previous(g_root.c_str(), kB2, name));
        CHECK(GoBack(fs, kB2) == RB_OK);
        CHECK(Installed(&litter) == a && !litter && !HasJournal() && Get(g_root + SET_PENDING) == "<no>");
        CHECK(!Set_Previous(g_root.c_str(), kB1, name));
        CHECK(GoBack(fs, kB1) == RB_NO_BACKUP);
        CHECK(Installed(NULL) == a);
    }
    Run(F_NONE, 0, 1, &r, NULL);                // sin permiso de renombrar lo que esta en uso
    CHECK(r == SETR_OK && Installed(&litter) == b);

    // Un fallo o un corte en cada operacion.
    int ends[8] = { 0 };
    for (int nr = 0; nr < 3; ++nr) {
        for (int mode = F_FAIL; mode <= F_CUT_AFTER; ++mode) {
            for (int at = 1; at <= total + 8; at += nr == 0 ? 1 : 2) {   // con nr, una de cada dos: tarda
                char w[64];
                sprintf(w, "modo %d op %d nr %d", mode, at, nr);
                g_what = w;
                Run(static_cast<Fault>(mode), at, nr, &r, NULL);
                Bootable(a, b, nr == 2);
                if (mode == F_FAIL) {
                    ++ends[r];
                    const Tree now = Installed(&litter);
                    if (r == SETR_OK) {
                        // Con la version nueva ya puesta puede quedar basura; nunca faltar nada.
                        Tree extra = now;
                        extra.erase(std::string(kDir) + "firmware\\rtl8192ee_fw.bin");
                        CHECK(extra == b);
                    } else if (r != SETR_ROLLBACK_FAILED) {
                        CHECK(now == a);
                    }
                }
                // Siguiente arranque: el plugin deshace o no hace nada; luego se abre el Manager.
                TestFs fs;
                RollbackResult rb = RB_OK;
                if (at & 1) Guard(fs, kB2, false, rb);
                CHECK(rb == RB_OK);
                const SetRecover v = Set_Recover(fs, g_root.c_str());
                CHECK(v != SETV_BROKEN);
                Tree now = Installed(&litter);
                if (mode == F_FAIL && r == SETR_OK) now.erase(std::string(kDir) + "firmware\\rtl8192ee_fw.bin");
                CHECK(now == a || now == b);
                CHECK(!HasJournal());
                if (mode != F_FAIL) CHECK(!litter);
                CHECK(now != b || Get(g_root + SET_PENDING) != "<no>");
                CHECK(now != a || Get(g_root + SET_PENDING) == "<no>");
                // Y desde ahi se puede volver a instalar.
                if (at % 7 == 0) {
                    Job j;
                    Fill(j, b);
                    SetPlan p;
                    Plan(p, j, "5.3.0", kB1, kB2);
                    const SetResult again = Set_Install(fs, p);
                    CHECK(again == SETR_OK || again == SETR_NOTHING);
                    CHECK(Installed(NULL) == b);
                }
            }
        }
    }
    printf("operaciones=%d  fallo: ok=%d origen=%d copia=%d preparar=%d vuelta=%d pendiente=%d\n", total,
           ends[SETR_OK], ends[SETR_SOURCE], ends[SETR_BACKUP], ends[SETR_STAGE], ends[SETR_ROLLED_BACK],
           ends[SETR_ROLLBACK_FAILED]);

    // Dos cortes: uno al instalar y otro mientras se deshace o se limpia.
    for (int at = 1; at <= total; at += 5) {
        for (int second = 1; second < 90; second += 4) {
            char w[64];
            sprintf(w, "doble %d/%d", at, second);
            g_what = w;
            Run(F_CUT_HALF, at, 0, &r, NULL);
            TestFs fs;
            fs.mode = (second & 4) ? F_CUT_HALF : F_CUT_AFTER;
            fs.at = second;
            Set_Recover(fs, g_root.c_str());
            const bool cut = fs.dead;
            TestFs ok;
            CHECK(Set_Recover(ok, g_root.c_str()) != SETV_BROKEN);
            const Tree now = Installed(&litter);
            CHECK((now == a || now == b) && !litter && !HasJournal());
            if (!cut) break;
        }
    }
    // Cortes en "Volver a la version anterior".
    g_what = "volver";
    for (int at = 1; at < 200; ++at) {
        Run(F_NONE, 0, 0, &r, NULL);
        TestFs fs;
        fs.mode = (at & 1) ? F_CUT_HALF : F_CUT_AFTER;
        fs.at = at;
        GoBack(fs, kB2);
        const bool cut = fs.dead;
        TestFs ok;
        CHECK(Set_Recover(ok, g_root.c_str()) != SETV_BROKEN);
        const Tree now = Installed(&litter);
        CHECK((now == a || now == b) && !litter && !HasJournal());
        if (!cut) break;
    }

    // Arranque seguro: solo si la version nueva nunca arranco bien, y una sola vez.
    g_what = "arranque";
    {
        RollbackResult rb = RB_OK;
        TestFs fs;
        Run(F_NONE, 0, 0, &r, NULL);
        CHECK(!Guard(fs, kB2, false, rb));           // primer arranque
        CHECK(!Guard(fs, kB1, true, rb));            // fallos de otra compilacion
        CHECK(Installed(NULL) == b);
        CHECK(Guard(fs, kB2, true, rb) && rb == RB_OK);
        CHECK(Installed(&litter) == a && !litter && !HasJournal());
        CHECK(!Guard(fs, kB2, true, rb));            // no se repite
        CHECK(!Guard(fs, kB1, true, rb));

        Run(F_NONE, 0, 0, &r, NULL);
        CHECK(!Set_GuardStable(fs, g_root.c_str(), kB1));
        CHECK(Set_GuardStable(fs, g_root.c_str(), kB2));
        CHECK(!Guard(fs, kB2, true, rb));            // fallos posteriores a un arranque bueno
        CHECK(Installed(NULL) == b);

        // Corte justo tras anotar "clean": los arranques fallidos tambien la deshacen.
        Run(F_NONE, 0, 0, &r, NULL);
        CHECK(Set_WriteJournal(fs, g_root.c_str(), "clean", "5.3.0_20261223-0214", kB2));
        CHECK(!Guard(fs, kB2, false, rb));
        CHECK(Installed(NULL) == b);
        CHECK(Guard(fs, kB2, true, rb) && rb == RB_OK);
        CHECK(Installed(NULL) == a && !HasJournal());

        // Copia danada: no se toca nada y no se intenta en cada arranque.
        Run(F_NONE, 0, 0, &r, NULL);
        Put(g_root + "\\AnyLink\\backup\\5.3.0_20261223-0214\\001", "roto");
        CHECK(Guard(fs, kB2, true, rb) && rb == RB_DAMAGED);
        CHECK(Installed(NULL) == b && !HasJournal());
        CHECK(!Guard(fs, kB2, true, rb));
        CHECK(GoBack(fs, kB2) == RB_DAMAGED && Installed(NULL) == b);

        // Primera instalacion: no hay a que volver.
        Tree clean;
        clean[kIni] = a.find(kIni)->second;
        Reset(clean);
        Job j;
        Fill(j, b);
        SetPlan p;
        Plan(p, j, "", "", kB2);
        CHECK(Set_Install(fs, p) == SETR_OK);
        CHECK(Get(g_root + SET_PENDING) == "<no>");
        CHECK(!Guard(fs, kB2, true, rb));
        char name[kSetNameMax];
        CHECK(!Set_Previous(g_root.c_str(), kB2, name));
    }

    // Origen que no coincide, disco lleno: nada tocado.
    g_what = "origen";
    {
        Reset(a);
        Job j;
        Fill(j, b);
        Put(j.items[1].src, "XEX2 plugin 6.1 nuevX");
        SetPlan p;
        Plan(p, j, "5.3.0", kB1, kB2);
        TestFs fs;
        CHECK(Set_Install(fs, p) == SETR_SOURCE && strcmp(p.failed, kPlugin) == 0);
        CHECK(Installed(&litter) == a && !litter);
        Put(j.items[1].src, b.find(kPlugin)->second);
        fs.freeKb = 100ul;
        CHECK(Set_Install(fs, p) == SETR_SPACE && Installed(&litter) == a && !litter);
    }

    // Tres versiones y una reparacion entre medias: quedan dos copias y se vuelve en orden.
    g_what = "copias";
    {
        Run(F_NONE, 0, 0, &r, NULL);
        TestFs fs;
        SetPlan p;
        Tree c = b;
        {
            Job j;                                    // completar la 6.1: misma compilacion
            const std::string lic = std::string(kDir) + "licenses\\MAS.txt";
            c[lic] = "mas";
            j.Add(lic.c_str(), "mas", SK_DATA, true);
            Plan(p, j, "6.1.0", kB2, kB2);
            CHECK(Set_Install(fs, p) == SETR_OK && Installed(NULL) == c);
        }
        Tree d = c;
        {
            Job j;
            d[kPlugin] = "XEX2 plugin 6.2";
            j.Add(kPlugin, d[kPlugin], SK_PLUGIN, true);
            Plan(p, j, "6.1.0", kB2, kB3);
            CHECK(Set_Install(fs, p) == SETR_OK && Installed(NULL) == d);
        }
        SetBackupList l;
        Set_ReadList(g_root.c_str(), l);
        CHECK(l.count == 3);
        CHECK(GoBack(fs, kB3) == RB_OK && Installed(NULL) == c);
        CHECK(GoBack(fs, kB2) == RB_OK && Installed(&litter) == a && !litter);
        // Cuatro versiones seguidas: solo las dos ultimas.
        for (int v = 0; v < 4; ++v) {
            Job j;
            char data[32], from[32], to[32];
            sprintf(data, "XEX2 v%d", v);
            sprintf(from, "2027010%d-0000", v);
            sprintf(to, "2027010%d-0000", v + 1);
            j.Add(kPlugin, data, SK_PLUGIN, true);
            Plan(p, j, "7.0.0", from, to);
            CHECK(Set_Install(fs, p) == SETR_OK);
        }
        Set_ReadList(g_root.c_str(), l);
        CHECK(l.count == 2);
        Tree t = Snap();
        int dirs = 0;
        for (Tree::iterator i = t.begin(); i != t.end(); ++i) if (i->first.find("\\index.txt") != std::string::npos) ++dirs;
        CHECK(dirs == 2);
    }

    UserInis();

    // Archivos de estado manipulados: rutas fuera de sitio o lineas raras no hacen nada.
    g_what = "hostil";
    {
        Reset(a);
        TestFs fs;
        Put(g_root + SET_JOURNAL, "state=rollback\r\nbackup=..\\..\\x\r\nend=1\r\n");
        CHECK(Set_Recover(fs, g_root.c_str()) == SETV_BROKEN);
        Put(g_root + SET_JOURNAL, "state=rollback\r\nbackup=z\r\nbuild=x\r\nend=1\r\n");
        Put(g_root + "\\AnyLink\\backup\\z\\index.txt", "had=000|5|zz\r\nnew=\\..\\otro.xex\r\nend=1\r\n");
        Set_Recover(fs, g_root.c_str());
        Put(g_root + "\\AnyLink\\backup\\z\\index.txt", std::string("new=") + std::string(500, 'a') + "\r\nend=1\r\n");
        Set_Recover(fs, g_root.c_str());
        Put(g_root + SET_JOURNAL, "state=apply\r\nbackup=z\r\n");      // cortado: no vale
        CHECK(Set_Recover(fs, g_root.c_str()) == SETV_NOTHING);
        CHECK(Installed(NULL) == a);
    }
    printf("test_manager_rollback: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
