// SPDX-License-Identifier: GPL-3.0-or-later
// X1: de una release al conjunto instalado, con un GitHub simulado. Falla cada descarga y cada
// operacion de disco: o queda todo lo nuevo o no cambia nada. Y que se borra y que no.
#include "src/common/set_release.h"
#include "src/common/dash_detect.h"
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

typedef std::map<std::string, std::string> Tree;
static const std::string R = "build\\host_msvc\\sr";
#define APP "\\Apps\\AnyLink 360"
#define MGR "\\Apps\\AnyLink 360 Manager"

static std::string Get(const std::string& p) {
    std::string s;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return "<no>";
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0; ) s.append(b, n);
    fclose(f);
    return s;
}
static void Put(const std::string& p, const std::string& d) {
    for (size_t i = 3; i < p.size(); ++i) if (p[i] == '\\') _mkdir(p.substr(0, i).c_str());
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
// Sin \AnyLink\ (descargas y copias).
static Tree Snap() {
    Tree t, o;
    Walk(R, "", t, false);
    for (Tree::iterator i = t.begin(); i != t.end(); ++i) if (i->first.compare(0, 9, "\\AnyLink\\") != 0) o[i->first] = i->second;
    return o;
}
static void Reset(const Tree& t) {
    Tree none;
    Walk(R, "", none, true);
    for (Tree::const_iterator i = t.begin(); i != t.end(); ++i) Put(R + i->first, i->second);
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

class HostFs : public SetFs {
public:
    int op, at;
    HostFs() : op(0), at(0) {}
    bool Bad() { return ++op == at; }
    virtual bool Digest(const char* p, FileDigest& d) { return !Bad() && FileTxnFs::Digest(p, d); }
    virtual bool Copy(const char* a, const char* b) { return !Bad() && FileTxnFs::Copy(a, b); }
    virtual bool Write(const char* p, const void* d, size_t n) { return !Bad() && FileTxnFs::Write(p, d, n); }
    virtual bool Rename(const char* a, const char* b) { return !Bad() && FileTxnFs::Rename(a, b); }
    virtual bool Remove(const char* p) { return !Bad() && FileTxnFs::Remove(p); }
    virtual bool MakeDir(const char* p) { if (Bad()) return false; _mkdir(p); return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
    virtual bool RemoveDir(const char* p) { return _rmdir(p) == 0; }
    virtual bool Sha256(const char* p, char hex[65]) {
        if (Bad() || !FileTxnFs::Exists(p)) return false;
        strcpy(hex, Sha(::Get(p)).c_str());
        return true;
    }
    virtual bool FreeKb(const char*, unsigned long& kb) { kb = 1000000ul; return true; }
};

enum NetFault { N_NONE, N_DOWN, N_CUT, N_ALTER, N_404 };
class FakeNet : public SetNet {
public:
    Tree files;
    int op, at;
    NetFault mode;
    std::vector<std::string> asked;
    FakeNet() : op(0), at(0), mode(N_NONE) {}
    virtual int Get(const char* url, char* mem, size_t cap, size_t* len, const char* file, unsigned long maxBytes, char sha[65]) {
        asked.push_back(url);
        const bool hit = ++op == at;
        if (hit && mode == N_DOWN) return 0;
        Tree::iterator i = files.find(url);
        if (i == files.end() || (hit && mode == N_404)) return 404;
        std::string d = i->second;
        if (hit && mode == N_CUT) d = d.substr(0, d.size() / 2);
        if (hit && mode == N_ALTER) d[d.size() / 2] ^= 1;
        if (d.size() > maxBytes) return 0;
        strcpy(sha, Sha(d).c_str());
        if (mem) { if (d.size() > cap) return 0; memcpy(mem, d.data(), d.size()); *len = d.size(); }
        else Put(file, d);
        return 200;
    }
};

static std::string U32(size_t v) { std::string s(4, 0); for (int i = 0; i < 4; ++i) s[i] = static_cast<char>(v >> (8 * i)); return s; }
static std::string Pack(const Tree& t) {
    std::string s = "ALFWPACK" + U32(1) + U32(t.size());
    for (Tree::const_iterator i = t.begin(); i != t.end(); ++i) {
        s += U32(i->first.size()).substr(0, 2) + i->first + U32(i->second.size()) + i->second;
    }
    return s;
}
static const char* kBase = "https://h/r/latest/download/";
static void Publish(FakeNet& n, const std::string& ver, const std::string& build, const Tree& fw, const Tree& assets, const Tree& lic) {
    const struct { const char* name; const char* variant; const char* role; std::string data; } f[] = {
        { "AnyLink360_RGH.xex", "rgh", "plugin", "XEX2 rgh " + build }, { "AnyLink360_XeUnshackle.xex", "xe", "plugin", "XEX2 xe " + build },
        { "AnyLink360_PeerPressure.xex", "pp", "plugin", "XEX2 pp " + build }, { "AnyLink360_Manager.xex", "all", "manager", "XEX2 mgr " + build },
        { "AnyLink360_firmware.pack", "all", "firmware", Pack(fw) }, { "AnyLink360_assets.pack", "all", "assets", Pack(assets) },
        { "AnyLink360_licenses.pack", "all", "licenses", Pack(lic) } };
    std::string m = "{\"schema\":1,\"version\":\"" + ver + "\",\"build\":\"" + build + "\",\"channel\":\"stable\",\"min_version\":\"\",\"files\":[", sums;
    n.files.clear();
    for (int i = 0; i < 7; ++i) {
        char size[32];
        sprintf(size, "%u", static_cast<unsigned>(f[i].data.size()));
        m += std::string(i ? "," : "") + "{\"file\":\"" + f[i].name + "\",\"variant\":\"" + f[i].variant + "\",\"role\":\"" + f[i].role +
             "\",\"size\":" + size + ",\"sha256\":\"" + Sha(f[i].data) + "\"}";
        n.files[std::string(kBase) + f[i].name] = f[i].data;
        sums += Sha(f[i].data) + "  " + f[i].name + "\r\n";
    }
    m += "]}";
    n.files[std::string(kBase) + "update_manifest.json"] = m;
    n.files[std::string(kBase) + "SHA256SUMS.txt"] = sums + Sha(m) + "  update_manifest.json\r\n";
}

static SetTarget Target() {
    SetTarget t;
    memset(&t, 0, sizeof(t));
    strcpy(t.root, R.c_str());
    t.hack = HACK_RGH;
    strcpy(t.plugin, "\\AnyLink360.xex");
    strcpy(t.manager[0], MGR "\\default.xex");
    t.managers = 1;
    strcpy(t.aurora[0], (R + "\\Aurora\\Data\\GameData\\FFFF3601_00000189").c_str());
    t.auroras = 1;
    strcpy(t.gameData[0], (R + "\\Aurora\\Data\\GameData").c_str());
    t.gameDatas = 1;
    strcpy(t.keepFw[0], "mio.bin");
    t.keepFws = 1;
    return t;
}

// 0 = instalado; si no, no debe haber cambiado nada.
static int Run(FakeNet& net, HostFs& fs, const SetTarget& t, const char* fromVersion, const char* fromBuild) {
    std::vector<SetRelease> r(1);
    std::vector<SetWork> w(1);
    int out = 1;
    SetWork_Init(w[0], t);
    const RelProgress p = { NULL, NULL };
    if (Rel_Fetch(net, kBase, r[0]) != REL_OK) out = 2;
    else if (Rel_Download(net, fs, r[0], t, w[0], p) != REL_OK) out = 3;
    else if (!Work_Finish(fs, t, w[0])) out = 4;
    else {
        SetPlan plan;
        memset(&plan, 0, sizeof(plan));
        plan.item = w[0].b.item;
        plan.count = w[0].b.count;
        plan.root = t.root;
        strcpy(plan.fromVersion, fromVersion);
        strcpy(plan.fromBuild, fromBuild);
        strcpy(plan.fromVariant, "rgh");
        strcpy(plan.build, r[0].m.build);
        const SetResult s = Set_Install(fs, plan);
        out = s == SETR_OK ? 0 : s == SETR_NOTHING ? -1 : 10 + s;
        if (s == SETR_OK) Work_DropTemps(fs, t);
    }
    SetBuilder_Free(w[0].b);
    return out;
}

static void TestDash() {
    DashList l;
    memset(&l, 0, sizeof(l));
    Dash_ScanIni("[Paths]\r\nBUT_A = Usb:\\Series360\\default.xex\r\nDefault = Hdd:\\Dash\\Aurora\\Aurora.xex\r\n"
                 "BUT_B = Hdd:\\Apps\\Omni360\\Omni360.xex\nBUT_X=Hdd:\\Juego\\default.xex\n;BUT_Y = Hdd:\\Freestyle\\default.xex\n"
                 "Guide = \n[Plugins]\nplugin1 = Hdd:\\Aurora\\x.xex\n", l);
    CHECK(l.count == 3);
    CHECK(strcmp(l.e[0].dir, "Usb0:\\Series360") == 0 && l.e[0].kind == DASH_SERIES360 && !l.e[0].isDefault);
    CHECK(strcmp(l.e[1].dir, "Hdd1:\\Dash\\Aurora") == 0 && l.e[1].kind == DASH_AURORA && l.e[1].isDefault);
    CHECK(l.e[2].kind == DASH_OMNI360);
    CHECK(Dash_Primary(l, DASH_AUTO) == DASH_AURORA && Dash_Primary(l, DASH_NEXUS) == DASH_NEXUS);
    CHECK(Dash_Add(l, "hdd1:\\dash\\AURORA\\", DASH_AURORA, false) == 1 && l.count == 3);
    CHECK(Dash_Classify("Hdd1:\\Nexus\\default.xex") == DASH_NEXUS && Dash_Classify("Hdd1:\\x\\default.xex") == DASH_OTHER);
    CHECK(Dash_IsOurTitleDir("FFFF3601_00000189") && Dash_IsOurTitleDir("ffff3601_0000018A"));
    CHECK(!Dash_IsOurTitleDir("FFFF3601_00000000") && !Dash_IsOurTitleDir("FFFF3601_1") && !Dash_IsOurTitleDir("FFFF3602_00000189") &&
          !Dash_IsOurTitleDir("FFFF3601_000001890"));
    for (int i = 0; i < DASH_COUNT; ++i) CHECK(Dash_ParseSetting(Dash_Key(i)) == i);
    // Al salir: el .xex propio antes que default.xex, y solo los que estan.
    CHECK(strcmp(Dash_Exe(DASH_OMNI360, 0), "Omni360.xex") == 0 && strcmp(Dash_Exe(DASH_OMNI360, 1), "default.xex") == 0 && !Dash_Exe(DASH_OMNI360, 2));
    CHECK(strcmp(Dash_Exe(DASH_NEXUS, 0), "default.xex") == 0 && !Dash_Exe(DASH_NEXUS, 1));
    CHECK(!Dash_Exe(DASH_AUTO, 0) && !Dash_Exe(DASH_OTHER, 0) && !Dash_Exe(DASH_COUNT, 0) && !Dash_Exe(DASH_AURORA, -1));
    bool have[DASH_COUNT] = { false };
    CHECK(Dash_NextExit(have, DASH_AUTO, 1) == DASH_AUTO && Dash_NextExit(have, DASH_NEXUS, 1) == DASH_AUTO);
    have[DASH_AURORA] = have[DASH_OMNI360] = have[DASH_OTHER] = true;
    CHECK(Dash_NextExit(have, DASH_AUTO, 1) == DASH_AURORA && Dash_NextExit(have, DASH_AURORA, 1) == DASH_OMNI360);
    CHECK(Dash_NextExit(have, DASH_OMNI360, 1) == DASH_AUTO && Dash_NextExit(have, DASH_AUTO, -1) == DASH_OMNI360);
    // La carpeta elegida a mano se mira aunque el dashboard no se reconozca; las demas, no.
    DashEntry other = l.e[0];
    other.kind = DASH_OTHER;
    CHECK(!other.manual && !Dash_LookInside(other) && Dash_LookInside(l.e[1]));
    other.manual = true;
    CHECK(Dash_LookInside(other));
    CHECK(Dash_ParseSetting("x") == DASH_AUTO && Dash_ParseSetting(NULL) == DASH_AUTO);
    memset(&l, 0, sizeof(l));
    Dash_ScanIni("Default = \\Device\\Flash\\dash.xex\nDefault = " , l);
    CHECK(l.count <= 1);
    memset(&l, 0, sizeof(l));
    for (int i = 0; i < 40; ++i) { char d[40]; sprintf(d, "Hdd1:\\Aurora%d", i); Dash_Add(l, d, DASH_AURORA, false); }
    CHECK(l.count == kDashMax);
}

// Las capturas van en el paquete solo si estan aprobadas, y nunca encima de las del usuario.
static void TestShots() {
#define SS_AT "\\Aurora\\Data\\GameData\\FFFF3601_00000189\\SSFFFF3601.asset"
#define SS_MGR MGR "\\aurora_assets\\SSFFFF3601.asset"
    char path[160];
    CHECK(Set_PackPath(UR_ASSETS, "SSFFFF3601.asset", path) && strcmp(path, SS_MGR) == 0);
    CHECK(!Set_PackPath(UR_ASSETS, "SS41560855.asset", path));
    Tree fw, a1, a2, lic;
    fw["a.bin"] = "fw";
    lic["LICENSE"] = "gpl";
    a1["GCFFFF3601.asset"] = "gc"; a1["nxeart"] = "nx"; a1["pads.db"] = "p"; a1["xw.presets"] = "x";
    Tree none = a1;
    a1["SSFFFF3601.asset"] = std::string(5000, '1');
    a2 = a1;
    a2["SSFFFF3601.asset"] = std::string(5000, '2');
    FakeNet n0, n1, n2;
    Publish(n0, "6.0.0", "20261226-1000+aaaaaaaa", fw, none, lic);
    Publish(n1, "6.1.0", "20270101-1000+bbbbbbbb", fw, a1, lic);
    Publish(n2, "6.2.0", "20270201-1000+cccccccc", fw, a2, lic);
    const SetTarget t = Target();
    HostFs fs;
    const std::string mine(4000, 'u'), empty(2048, 'e');
    const std::string* const kWas[3] = { NULL, &empty, &mine };
    for (int i = 0; i < 3; ++i) {
        Tree s;
        s["\\Aurora\\Data\\GameData\\FFFF3601_00000189\\GameAssetInfo.bin"] = "de aurora";
        s["\\AnyLink360.xex"] = "XEX2 5.3";
        s["\\launch.ini"] = "[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\n";
        if (kWas[i]) s[SS_AT] = *kWas[i];
        Reset(s);
        g_what = "capturas: paquete sin ellas";
        CHECK(Run(n0, fs, t, "5.3.0", "") == 0);
        Tree a = Snap();
        CHECK(kWas[i] ? a[SS_AT] == *kWas[i] : a.count(SS_AT) == 0u);
        CHECK(a.count(SS_MGR) == 0u);
        g_what = "capturas: la primera vez";
        CHECK(Run(n1, fs, t, "6.0.0", "20261226-1000+aaaaaaaa") == 0);
        a = Snap();
        CHECK(a[SS_MGR] == a1["SSFFFF3601.asset"] && a[SS_AT] == (i == 2 ? mine : a1["SSFFFF3601.asset"]));
        g_what = "capturas: version siguiente";
        CHECK(Run(n2, fs, t, "6.1.0", "20270101-1000+bbbbbbbb") == 0);
        a = Snap();
        CHECK(a[SS_MGR] == a2["SSFFFF3601.asset"] && a[SS_AT] == (i == 2 ? mine : a2["SSFFFF3601.asset"]));
        CHECK(a["\\Aurora\\Data\\GameData\\FFFF3601_00000189\\GameAssetInfo.bin"] == "de aurora");
    }
}

int main() {
    TestDash();
    TestShots();
    Tree fw1, as1, lic, fw2, as2;
    fw1["a.bin"] = "fw a 1"; fw1["viejo.bin"] = "fw viejo"; fw1["cambiado.bin"] = "fw c"; fw1["mio.bin"] = "fw de fabrica"; fw1["xone_dongle_x.bin"] = "no";
    as1["GCFFFF3601.asset"] = "gc1"; as1["BKFFFF3601.asset"] = "bk1"; as1["nxeart"] = "nxe1"; as1["pads.db"] = "pads1"; as1["xw.presets"] = "presets1";
    lic["LICENSE"] = "gpl"; lic["third_party/BSD.txt"] = "bsd";
    fw2 = fw1; fw2.erase("viejo.bin"); fw2.erase("cambiado.bin"); fw2["nuevo.bin"] = "fw n";
    as2 = as1; as2["GCFFFF3601.asset"] = "gc2"; as2["xw.presets"] = "presets2";

    Tree user;
    user[APP "\\config.ini"] = "a=1\r\n";
    user[APP "\\wifi.ini"] = "w"; user[APP "\\periph.ini"] = "p"; user[APP "\\mappings\\x.cfg"] = "m"; user[APP "\\profiles\\4D5307E6.ini"] = "pj"; user[APP "\\camera_addresses.txt"] = "c";
    user[APP "\\firmware\\xone_dongle_02fe.bin"] = "ms"; user[APP "\\firmware\\mio.bin"] = "el mio"; user[APP "\\AnyLink360.log"] = "log";
    user[APP "\\desconocido.dat"] = "?"; user["\\AnyLink\\firmware\\aic8800\\f.bin"] = "aic";
    user["\\Aurora\\Data\\GameData\\FFFF3601_00000189\\SSFFFF3601.asset"] = "de aurora";
    user["\\Aurora\\Data\\GameData\\41560855_00000001\\GC41560855.asset"] = "otro";
    user["\\launch.ini"] = "[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\n";
    Tree start = user;
    start["\\AnyLink360.xex"] = "XEX2 5.3";
    start[MGR "\\default.xex"] = "XEX2 mgr 5.3";
    start[APP "\\firmware\\a.bin"] = "fw a 0";
    start["\\AnyLink360_update.xex"] = "resto";
    start["\\Aurora\\Data\\GameData\\FFFF3601_00000189\\GCFFFF3601.asset"] = "gc0";
    start["\\Aurora\\Data\\GameData\\FFFF3601_00000000\\GCFFFF3601.asset"] = "no es nuestro";

    FakeNet v1, v2;
    Publish(v1, "6.0.0", "20261226-1000+aaaaaaaa", fw1, as1, lic);
    Publish(v2, "6.1.0", "20270101-1000+bbbbbbbb", fw2, as2, lic);
    const SetTarget t = Target();

    g_what = "5.3 a 6.0";
    Reset(start);
    HostFs fs;
    CHECK(Run(v1, fs, t, "5.3.0", "") == 0);
    Tree a = Snap();
    CHECK(a["\\AnyLink360.xex"] == "XEX2 rgh 20261226-1000+aaaaaaaa" && a[MGR "\\default.xex"] == "XEX2 mgr 20261226-1000+aaaaaaaa");
    CHECK(a[APP "\\firmware\\a.bin"] == "fw a 1" && a[APP "\\firmware\\viejo.bin"] == "fw viejo");
    CHECK(a[APP "\\licenses\\third_party\\BSD.txt"] == "bsd" && a[MGR "\\nxeart"] == "nxe1" && a[APP "\\pads.db"] == "pads1");
    CHECK(a["\\Aurora\\Data\\GameData\\FFFF3601_00000189\\GCFFFF3601.asset"] == "gc1" && a[MGR "\\aurora_assets\\GCFFFF3601.asset"] == "gc1");
    CHECK(a["\\Aurora\\Data\\GameData\\FFFF3601_00000000\\GCFFFF3601.asset"] == "no es nuestro");
    CHECK(a.count(APP "\\firmware\\xone_dongle_x.bin") == 0 && a.count("\\AnyLink360_update.xex") == 0);
    for (Tree::iterator i = user.begin(); i != user.end(); ++i) CHECK(Get(R + i->first) == i->second);
    for (size_t i = 0; i < v1.asked.size(); ++i) CHECK(v1.asked[i].find("XeUnshackle") == std::string::npos && v1.asked[i].find("PeerPressure") == std::string::npos);
    std::vector<SetRecord> rec(1);
    CHECK(SetRecord_Read(R.c_str(), rec[0]) && SetRecord_Whole(fs, R.c_str(), rec[0], "6.0.0", "20261226-1000+aaaaaaaa"));
    CHECK(!SetRecord_Whole(fs, R.c_str(), rec[0], "6.0.0", "20261226-1001+aaaaaaaa") && strcmp(rec[0].variant, "rgh") == 0);

    g_what = "repetir";
    v1.asked.clear();
    CHECK(Run(v1, fs, t, "6.0.0", "20261226-1000+aaaaaaaa") == -1);
    CHECK(v1.asked.size() == 5u);                          // listas, firma, plugin y Manager; ningun paquete
    CHECK(Snap() == a);

    g_what = "6.0 a 6.1";
    Put(R + APP "\\firmware\\cambiado.bin", "tocado por el usuario");
    Put(R + APP "\\xw.presets", "ajustes del usuario");
    Tree v60;
    Walk(R, "", v60, false);
    const Tree before = Snap();
    CHECK(Run(v2, fs, t, "6.0.0", "20261226-1000+aaaaaaaa") == 0);
    Tree b = Snap();
    CHECK(b.count(APP "\\firmware\\viejo.bin") == 0);
    CHECK(b[APP "\\firmware\\cambiado.bin"] == "tocado por el usuario" && b[APP "\\xw.presets"] == "ajustes del usuario");
    CHECK(b[APP "\\firmware\\nuevo.bin"] == "fw n" && b["\\Aurora\\Data\\GameData\\FFFF3601_00000189\\GCFFFF3601.asset"] == "gc2");
    for (Tree::iterator i = user.begin(); i != user.end(); ++i) CHECK(Get(R + i->first) == i->second);
    int inis = 0;
    CHECK(Set_GoBack(fs, R.c_str(), "20270101-1000+bbbbbbbb", inis) == RB_OK && Snap() == before);

    // Cada peticion: sin red, cortada, alterada, 404.
    int bad = 0;
    for (int m = N_DOWN; m <= N_404; ++m) {
        for (int k = 1; k <= 8; ++k) {
            char what[40];
            sprintf(what, "red modo %d peticion %d", m, k);
            g_what = what;
            FakeNet n = v2;
            n.op = 0; n.at = k; n.mode = static_cast<NetFault>(m);
            Reset(v60);
            const int r = Run(n, fs, t, "6.0.0", "20261226-1000+aaaaaaaa");
            if (r == 0) CHECK((k == 3 && m >= N_ALTER) || n.op < k || (k == 3 && m == N_CUT));   // el .sig es opcional
            else { ++bad; CHECK(Snap() == before); }
        }
    }
    CHECK(bad >= 24);

    // Cada operacion de disco.
    int total = 0;
    { HostFs f; Reset(v60); CHECK(Run(v2, f, t, "6.0.0", "20261226-1000+aaaaaaaa") == 0); total = f.op; }
    const Tree done = Snap();
    int same = 0, whole = 0;
    for (int k = 1; k <= total; ++k) {
        char what[40];
        sprintf(what, "disco %d", k);
        g_what = what;
        HostFs f;
        f.at = k;
        Reset(v60);
        const int r = Run(v2, f, t, "6.0.0", "20261226-1000+aaaaaaaa");
        HostFs ok;
        Set_Recover(ok, R.c_str());
        const Tree now = Snap();
        if (r == 0) {
            ++whole;
            Tree x = now;                                 // un borrado fallido solo deja lo que sobraba
            for (Tree::iterator i = x.begin(); i != x.end(); ++i) CHECK(!done.count(i->first) || done.find(i->first)->second == i->second);
            for (Tree::const_iterator i = done.begin(); i != done.end(); ++i) CHECK(x.count(i->first) == 1);
        } else { ++same; CHECK(now == before); }
    }
    CHECK(same > 50 && whole > 0);

    g_what = "listas";
    {
        FakeNet n = v2;
        std::vector<SetRelease> r(1);
        std::string& s = n.files[std::string(kBase) + "SHA256SUMS.txt"];
        const std::string keep = s;
        s = keep.substr(0, keep.find("AnyLink360_licenses.pack") - 66);
        Reset(v60);
        CHECK(Run(n, fs, t, "6.0.0", "x") == 2 && Snap() == before);        // sin el manifiesto en la lista
        s = keep;
        n.files[std::string(kBase) + "SHA256SUMS.sig"] = std::string(128, '1');
        CHECK(Rel_Fetch(n, kBase, r[0]) == REL_BAD_SIG && r[0].sig == SIG_BAD);
        n.files.erase(std::string(kBase) + "SHA256SUMS.sig");
        n.files.erase(std::string(kBase) + "update_manifest.json");
        CHECK(Rel_Fetch(n, kBase, r[0]) == REL_NO_MANIFEST);
        SetTarget x = t;
        x.hack = HACK_UNKNOWN;
        CHECK(Run(v2, fs, x, "6.0.0", "x") == 3 && Snap() == before);
    }

    g_what = "version anterior sin manifiesto";
    {
        FakeNet n;
        const std::string rgh = "XEX2 rgh 5.3", mgr = "XEX2 mgr 5.3", pack = Pack(fw1);
        n.files[std::string(kBase) + "update.txt"] = "manifest=1\r\nversion=5.3.0\r\nbuild=20261101-1000+cc\r\nrgh=AnyLink360_RGH.xex\r\nxe=X.xex\r\npp=P.xex\r\nmanager=M.xex\r\n"
            "sha256_rgh=" + Sha(rgh) + "\r\nsha256_xe=" + Sha("x") + "\r\nsha256_pp=" + Sha("x") + "\r\nsha256_manager=" + Sha(mgr) + "\r\n";
        n.files[std::string(kBase) + "firmware.txt"] = "manifest=1\r\npack=F.pack\r\nsha256_pack=" + Sha(pack) + "\r\n";
        n.files[std::string(kBase) + "AnyLink360_RGH.xex"] = rgh;
        n.files[std::string(kBase) + "M.xex"] = mgr;
        n.files[std::string(kBase) + "F.pack"] = pack;
        std::vector<SetRelease> r(1);
        std::vector<SetWork> w(1);
        Reset(v60);
        const RelProgress p = { NULL, NULL };
        SetWork_Init(w[0], t);
        CHECK(Rel_Fetch(n, kBase, r[0]) == REL_NO_MANIFEST);
        CHECK(Rel_FetchOld(n, kBase, r[0]) == REL_OK && strcmp(r[0].m.version, "5.3.0") == 0);
        CHECK(Update_Decide("6.0.0", "20261226-1000+a", r[0].m.version, r[0].m.build, "", UPD_CHANNEL_TEST) == UPD_OLDER);
        CHECK(Rel_Download(n, fs, r[0], t, w[0], p) == REL_OK && Work_Finish(fs, t, w[0]));
        SetBuilder_Free(w[0].b);
        n.files[std::string(kBase) + "M.xex"] = "otro";
        SetWork_Init(w[0], t);
        CHECK(Rel_FetchOld(n, kBase, r[0]) == REL_OK && Rel_Download(n, fs, r[0], t, w[0], p) == REL_BAD_FILE);
        SetBuilder_Free(w[0].b);
    }

    g_what = "trabajo";
    {
        SetJobInfo j, k;
        SetBuilder b, c;
        memset(&j, 0, sizeof(j));
        SetBuilder_Init(b);
        SetBuilder_Init(c);
        strcpy(j.op, "install"); strcpy(j.manager, "Hdd1:" MGR "\\default.xex"); strcpy(j.staged, "Hdd1:\\x.xex");
        strcpy(j.stagedSha, std::string(64, 'a').c_str()); strcpy(j.build, "20261226-1000+a"); j.tries = 1;
        SetBuilder_Add(b, SK_DATA, APP "\\pads.db", "Hdd1:\\AnyLink\\update\\dl\\3_001", std::string(64, 'b').c_str(), 77ul, true);
        SetBuilder_Add(b, SK_DELETE, APP "\\v.bin", "", "", 0ul, false);
        Reset(Tree());
        _mkdir((R + "\\AnyLink").c_str()); _mkdir((R + "\\AnyLink\\update").c_str());
        CHECK(SetJob_Write(fs, R.c_str(), j, b) && SetJob_Read(R.c_str(), k, c));
        CHECK(memcmp(&j, &k, sizeof(j)) == 0 && c.count == 2 && memcmp(&b.item[0], &c.item[0], sizeof(SetItem)) == 0 && c.item[1].kind == SK_DELETE);
        const std::string whole = Get(R + SET_JOB);
        for (size_t i = 0; i < whole.size() - 2; i += 7) {
            SetBuilder d;
            SetBuilder_Init(d);
            Put(R + SET_JOB, whole.substr(0, i));
            CHECK(!SetJob_Read(R.c_str(), k, d));
            SetBuilder_Free(d);
        }
        SetBuilder_Free(b);
        SetBuilder_Free(c);
    }
    Reset(Tree());
    printf("test_set_release: %d comprobaciones, %d operaciones de disco, %d fallos\n", g_checks, total, g_fails);
    return g_fails != 0;
}
