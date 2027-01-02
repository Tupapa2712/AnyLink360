// SPDX-License-Identifier: GPL-3.0-or-later
// Respaldo de la configuracion (X6): vectores de PBKDF2-SHA256 y AES-256-GCM, archivo cortado y
// alterado byte a byte, que sin la opcion no sale ningun secreto, frase mala, otra version, otra
// consola, y restaurar con un corte o un fallo en CADA operacion de disco: todo lo de antes o todo
// lo nuevo. Se usa el lector de config.ini del plugin para ver lo que veria al arrancar.
#include "x12a_test.h"
#include "backup_job.h"
#include "backup_crypto.h"
#include "src/common/set_settings.h"
#include "src/config_store.h"
#include "src/wifi/wifi_ini.h"
#include <windows.h>
#include <direct.h>
#include <map>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

typedef std::map<std::string, std::string> Tree;
static std::string g_root;
static const char kApps[] = "\\Apps\\AnyLink 360\\";

static std::string Get(const std::string& p) {
    std::string s; FILE* f = fopen(p.c_str(), "rb"); if (!f) return "<no>";
    char b[4096]; for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0; ) s.append(b, n);
    fclose(f); return s;
}
static void Put(const std::string& p, const std::string& d) {
    for (size_t i = 3; i < p.size(); ++i) if (p[i] == '\\') _mkdir(p.substr(0, i).c_str());
    FILE* f = fopen(p.c_str(), "wb"); if (f) { fwrite(d.data(), 1, d.size(), f); fclose(f); }
}
static void Walk(const std::string& dir, const std::string& rel, Tree& t, bool del) {
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::string n = fd.cFileName; if (n == "." || n == "..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { Walk(dir + "\\" + n, rel + "\\" + n, t, del); if (del) RemoveDirectoryA((dir + "\\" + n).c_str()); }
        else if (del) DeleteFileA((dir + "\\" + n).c_str()); else t[rel + "\\" + n] = Get(dir + "\\" + n);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
static Tree Snap(const char* sub = "") { Tree t; Walk(g_root + sub, "", t, false); return t; }
static Tree Apps() { return Snap("\\Apps\\AnyLink 360"); }
static void Reset(const Tree& t) { Tree none; Walk(g_root, "", none, true); for (Tree::const_iterator i = t.begin(); i != t.end(); ++i) Put(g_root + i->first, i->second); }

enum Fault { F_NONE, F_FAIL, F_CUT_HALF, F_CUT_AFTER };
class HostFs : public BackupFs {
public:
    int op, at; Fault mode; bool dead, readOnly; unsigned long freeKb;
    HostFs() : op(0), at(0), mode(F_NONE), dead(false), readOnly(false), freeKb(1000000ul) {}
    int Step() {
        if (dead) return 3;
        if (++op != at) return 0;
        if (mode == F_CUT_HALF) { dead = true; return 1; }
        if (mode == F_CUT_AFTER) { dead = true; return 2; }
        return mode == F_FAIL ? 1 : 0;
    }
    bool Exists(const char* p) { return !dead && FileTxnFs::Exists(p); }
    bool Digest(const char* p, FileDigest& d) { const int s = Step(); return (s == 0 || s == 2) && FileTxnFs::Digest(p, d); }
    bool Copy(const char*, const char*) { CHECK(!"no se espera ninguna copia"); return false; }
    bool Write(const char* p, const void* d, size_t n) {
        const int s = Step(); if (s == 3 || readOnly) return false;
        if (s == 1) { FileTxnFs::Write(p, d, n / 2); return false; }
        return FileTxnFs::Write(p, d, n) && s == 0;
    }
    bool Rename(const char* a, const char* b) { const int s = Step(); return !(s == 1 || s == 3 || readOnly) && FileTxnFs::Rename(a, b) && s == 0; }
    bool Remove(const char* p) { const int s = Step(); return (s == 0 || s == 2) && !readOnly && FileTxnFs::Remove(p); }
    bool MakeDir(const char* p) { const int s = Step(); return !(s == 1 || s == 3) && (CreateDirectoryA(p, NULL) || GetLastError() == ERROR_ALREADY_EXISTS); }
    bool FreeKb(const char*, unsigned long& kb) { kb = freeKb; return true; }
    void List(const char* dir, const char* ext, std::vector<std::string>& out) {
        WIN32_FIND_DATAA fd; HANDLE h = dead ? INVALID_HANDLE_VALUE : FindFirstFileA((std::string(dir) + "\\*" + ext).c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(fd.cFileName); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    BackupGot ReadAll(const char* p, size_t max, std::string& o) { return dead ? BKR_ERROR : BackupFs::ReadAll(p, max, o); }
};

static unsigned g_seed = 1; static int g_random = 0;     // 1: ceros; 2: se repite; 3: falla
static bool Random(void* p, size_t n) {
    if (g_random == 3) return false;
    static unsigned keep; if (g_random != 2) keep = 0; else { if (!keep) keep = g_seed; g_seed = keep; }
    for (size_t i = 0; i < n; ++i) { g_seed = g_seed * 1103515245u + 12345u; static_cast<unsigned char*>(p)[i] = g_random == 1 ? 0 : static_cast<unsigned char>(g_seed >> 16); }
    return true;
}
static unsigned g_clock = 0; static unsigned Now() { return g_clock += 100; }       // 1000 vueltas "tardan" 100 ms
static int g_cancelAt = -1, g_steps = 0; static unsigned g_lastPct = 0;
static bool OnStep(unsigned pct, void*) { CHECK(pct <= 100u); g_lastPct = pct; return g_cancelAt < 0 || ++g_steps < g_cancelAt; }
static BackupEnv Env(HostFs& fs, const char* date = "20261226_141900") {
    BackupEnv e; e.fs = &fs; e.random = Random; e.nowMs = Now; e.step = OnStep; e.user = NULL;
    e.root = g_root; e.appsDir = g_root + "\\Apps\\AnyLink 360"; e.adapterMac = "00:1A:7D:DA:71:13"; e.version = "6.0.0"; e.build = "20261226-1419+00000000"; e.date = date;
    g_cancelAt = -1; g_steps = 0; return e;
}

static std::string FromHex(const char* h) { std::string s; for (; h[0] && h[1]; h += 2) { unsigned v; sscanf(h, "%2x", &v); s += static_cast<char>(v); } return s; }
static const unsigned char* U(const std::string& s) { return reinterpret_cast<const unsigned char*>(s.data()); }

static void TestVectors() {
    static const struct { const char* p; const char* s; unsigned c; const char* dk; } kKdf[] = {
        { "password", "salt", 1, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b" },
        { "password", "salt", 2, "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43" },
        { "password", "salt", 4096, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a" },
        { "passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1" },
        { "passwd", "salt", 1, "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc" },        // RFC 7914
        { "Password", "NaCl", 80000, "4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56" }  // RFC 7914
    };
    for (int i = 0; i < 6; ++i) {
        BackupKdf k; unsigned char out[32];
        k.Start(kKdf[i].p, strlen(kKdf[i].p), kKdf[i].s, strlen(kKdf[i].s), kKdf[i].c);
        while (!k.Run(777)) {}
        k.Key(out); CHECK(k.Done() == kKdf[i].c && std::string(reinterpret_cast<char*>(out), 32) == FromHex(kKdf[i].dk));
    }
    // AES-256-GCM de McGrew y Viega (casos 13 a 16), los de NIST SP 800-38D.
    const std::string zk(32, '\0'), zn(12, '\0'), zp(16, '\0');
    const std::string k = FromHex("feffe9928665731c6d6a8f9467308308feffe9928665731c6d6a8f9467308308"), n = FromHex("cafebabefacedbaddecaf888");
    const std::string p = FromHex("d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255");
    const std::string a = FromHex("feedfacedeadbeeffeedfacedeadbeefabaddad2");
    const std::string c = FromHex("522dc1f099567d07f47f37a32a84427d643a8cdcbfe5c0c97598a2bd2555d1aa8cb08e48590dbb3da7b08b1056828838c5f61e6393ba7a0abcc9f662898015ad");
    const struct { std::string key, iv, aad, pt, ct; const char* tag; } kGcm[4] = {
        { zk, zn, "", "", "", "530f8afbc74536b9a963b4f1c4cb738b" },
        { zk, zn, "", zp, FromHex("cea7403d4d606b6e074ec5d3baf39d18"), "d0d1c8a799996bf0265b98b5d48ab919" },
        { k, n, "", p, c, "b094dac5d93471bdec1a502270e3cc6c" },
        { k, n, a, p.substr(0, 60), c.substr(0, 60), "76fc6ece0f4e1768cddf8853bb2d551b" }
    };
    for (int i = 0; i < 4; ++i) {
        std::string d = kGcm[i].pt + "."; const size_t len = d.size() - 1; unsigned char tag[16];
        Backup_Seal(U(kGcm[i].key), U(kGcm[i].iv), kGcm[i].aad.data(), kGcm[i].aad.size(), &d[0], len, tag);
        CHECK(d.substr(0, len) == kGcm[i].ct && std::string(reinterpret_cast<char*>(tag), 16) == FromHex(kGcm[i].tag));
        CHECK(Backup_Open(U(kGcm[i].key), U(kGcm[i].iv), kGcm[i].aad.data(), kGcm[i].aad.size(), &d[0], len, tag) && d.substr(0, len) == kGcm[i].pt);
        Backup_Seal(U(kGcm[i].key), U(kGcm[i].iv), kGcm[i].aad.data(), kGcm[i].aad.size(), &d[0], len, tag); tag[3] ^= 1;
        CHECK(!Backup_Open(U(kGcm[i].key), U(kGcm[i].iv), kGcm[i].aad.data(), kGcm[i].aad.size(), &d[0], len, tag) && d.substr(0, len) == std::string(len, '\0'));
    }
    unsigned char s1[16], n1[12];
    CHECK(Backup_FreshRandom(Random, s1, n1));
    for (g_random = 1; g_random <= 3; ++g_random) CHECK(!Backup_FreshRandom(Random, s1, n1));
    g_random = 0; CHECK(!Backup_FreshRandom(NULL, s1, n1));
}

// --- Una consola con de todo. Estos valores no pueden salir sin la opcion.
static const char kWifiPass[] = "clave-de-casa-9"; static const char kLinkKey[] = "00112233445566778899AABBCCDDEEFF"; static const char kPadMac[] = "A4:AE:12:34:56:78";
static const char kToken[] = "tok-secreto-123"; static const char kHand[] = "apunte-a-mano-77"; static const char kLtk[] = "LTKLTKLTKLTKLTK!"; static const char kAdapter[] = "00:1A:7D:DA:71:13";
#include "src/ble_link_policy.h"
#include "src/wii_calib.h"
static std::string Bond(unsigned char last, const char* ltk) {
    BleBondTable t; BleBonds_Clear(t); BleBond b; memset(&b, 0, sizeof(b)); b.addr[0] = 0xC8; b.addr[5] = last; b.keySize = 16; memcpy(b.ltk, ltk, 16); BleBonds_Upsert(t, b);
    unsigned char raw[kBleBondsMaxSize]; const size_t n = BleBonds_Serialize(t, raw, sizeof(raw)); return std::string(reinterpret_cast<char*>(raw), n);
}
static std::string Calib() {
    WiiCalTable t; memset(&t, 0, sizeof(t)); const uint8_t a[6] = { 1, 2, 3, 4, 5, 6 }; WiiStickCal c; memset(&c, 0, sizeof(c)); c.xMin = c.yMin = 30; c.xCtr = c.yCtr = 128; c.xMax = c.yMax = 225;
    WiiCalib_Upsert(t, a, c); unsigned char raw[kWiiCalFileMax]; const size_t n = WiiCalib_Serialize(t, raw, sizeof(raw)); return std::string(reinterpret_cast<char*>(raw), n);
}
static std::string A(const char* leaf) { return std::string(kApps) + leaf; }
static const char kMapping[] = "[global]\r\na = button 1\r\ndeadzone.left = 12\r\n[title:4D5307E6]\r\nb = none\r\n";
static const char kProfile[] = "version=1\r\nname=Halo 3\r\n[pads]\r\nbutton.a=b\r\ndeadzone.left=15\r\n[type:guitar]\r\nbutton.back=guide\r\n[kbm]\r\nmouse_sensitivity_x=70\r\n";
static Tree Full() {
    Tree t;
    t[A("config.ini")] = std::string("[AnyLink360]\r\nlanguage=1\r\naudio_volume=63\r\nnet_prefer=wifi\r\nhack_type=rgh\r\ndashboard=aurora\r\nbt_last_port=2\r\nlast_device=") + kPadMac +
        "\r\nservicio_futuro=" + kToken + "\r\nsaved_count=1\r\nsaved_0_mac=" + kPadMac + "\r\nsaved_0_name=DualSense de Ana\r\nsaved_0_cod=0x002508\r\nsaved_0_kind=2\r\nsaved_0_key=" + kLinkKey + "\r\nconfig_end=1\r\n";
    t[A("wifi.ini")] = std::string("adapter=0BDA:8179 driver=rtw88 mode=auto connect_ms=900 dhcp_ms=400 signal=-50\r\n\r\nssid=\"Casa\"\r\npassword=\"") + kWifiPass + "\"\r\nsecurity=wpa3\r\n\r\nssid=\"Libre\"\r\nauto=0\r\n; fin\r\n";
    t[A("profiles\\4D5307E6.ini")] = std::string(kProfile) + "; " + kHand + "\r\nclave_rara=" + kToken + "\r\n";
    t[A("mappings\\054C_0CE6.cfg")] = kMapping; t[A("mappings\\seen.txt")] = "054C_0CE6\r\n";
    t[A("kbm.ini")] = "enabled=1\nmouse_sensitivity_x=50\nkey_a=44\nkey2_b=5\nmouse_rt=1\npreset=0\n";
    t[A("kbm_profiles.ini")] = "# AnyLink 360 - perfiles KBM por TitleID\n\n[0x4D5307E6]\nname=Halo 3\nmouse_sensitivity_x=70\nkey_a=44\n";
    t[A("remap.ini")] = "# AnyLink 360\na=2\nb=1\nswap_ab=0\naxis_lx=0\naxis_lx_inv=1\n"; t[A("pad_modes.ini")] = "mode=1\ntitle.4D5307E6=2\n";
    t[A("periph.ini")] = "p=046D,C294,00000000,4,0,5,100,0,0,0,0,128,255,1,0,128,255,2,0,128,255,3,0,128,255\n";
    t[A("exceptions.ini")] = "# titulos\n[AnyLink360]\nexception=0x415607D1\n"; t[A("dongle.ini")] = "[mi dongle]\r\nvid=0x0A12\r\npid=0x0001\r\nquirks=NO_SUSPEND|SLOW_CMD\r\n";
    t[A("ble_bonds.bin")] = Bond(1, kLtk); t[A("wii_calib.bin")] = Calib();
    t[A("godstix.ini")] = kToken; t[A("doadores.cache")] = kToken; t[A("AnyLink360.log")] = kWifiPass; t[A("seen_titles.txt")] = "0x4D5307E6\n"; t["\\ajeno.txt"] = "no tocar";
    return t;
}
static const std::string kPhrase = "una frase larga \xC3\xB1";

static std::string Latest(HostFs& fs, bool automatic) {
    std::vector<BackupEntry> v; Backup_List(fs, g_root, v);
    for (size_t i = 0; i < v.size(); ++i) if (v[i].automatic == automatic) return v[i].Path();
    return "";
}
static std::string Make(const Tree& t, const std::string* phrase) {
    Reset(t); HostFs fs; BackupEnv e = Env(fs); std::string leaf; unsigned omitted;
    CHECK(Backup_Create(e, g_root, phrase, false, leaf, omitted) == BJ_OK && leaf == "AnyLink360_20261226_141900.alb");
    return Get(g_root + BACKUP_DIR + "\\" + leaf);
}
static void NoSecrets(const std::string& raw) {
    static const char* const kAll[] = { kWifiPass, kLinkKey, kPadMac, kToken, kHand, kLtk, kAdapter, "ALBB", "AWCB", "last_device", "saved_", "bt_last" };
    for (size_t i = 0; i < sizeof(kAll) / sizeof(kAll[0]); ++i) { const bool out = raw.find(kAll[i]) == std::string::npos; if (!out) printf("  sale: %s\n", kAll[i]); CHECK(out); }
}

// "[pads]  ; nota" vale: se guarda la seccion y lo suyo, sin la nota.
static void TestSectionNotes() {
    Tree t = Full(); t[A("profiles\\4D5307E6.ini")] = "version=1\r\n[pads]  ; clave de Ana\r\nbutton.a=b\r\n"; t[A("mappings\\054C_0CE6.cfg")] = "[title:4D5307E6] # clave de Ana\r\na = button 1\r\n";
    const std::string raw = Make(t, NULL); BackupFile f;
    CHECK(Backup_Decode(raw, f) == BKE_OK && raw.find("clave de Ana") == std::string::npos);
    const BackupPart* const a = Backup_FindPart(f.clear, "profiles/4D5307E6.ini"); const BackupPart* const b = Backup_FindPart(f.clear, "mappings/054C_0CE6.cfg");
    CHECK(a && a->data == "version=1\r\n[pads]\r\nbutton.a=b\r\n" && b && b->data == "[title:4D5307E6]\r\na = button 1\r\n");
}

static void TestExport() {
    const std::string plain = Make(Full(), NULL), sealed = Make(Full(), &kPhrase);
    NoSecrets(plain); NoSecrets(sealed);        // con la opcion van cifrados: tampoco se ven
    CHECK(plain.find("Casa") != std::string::npos && plain.find("DualSense de Ana") != std::string::npos);
    HostFs fs; BackupEnv e = Env(fs); BackupFile f;
    CHECK(Backup_Load(e, Latest(fs, false), f) == BJ_OK && f.info.version == "6.0.0" && f.info.build == "20261226-1419+00000000" && f.info.date == "20261226_141900");
    CHECK(f.info.omitted == 2 && f.info.pads.size() == 1 && f.info.pads[0] == "2|DualSense de Ana" && !f.info.automatic);
    CHECK(f.iterations == 50000u && !f.unlocked && f.secret.empty());
    static const char* const kIn[] = { "config.ini", "wifi.ini", "exceptions.ini", "dongle.ini", "kbm.ini", "kbm_profiles.ini", "remap.ini", "periph.ini", "pad_modes.ini", "profiles/4D5307E6.ini", "mappings/054C_0CE6.cfg" };
    CHECK(f.clear.size() == 11);
    for (int i = 0; i < 11; ++i) { const bool has = Backup_FindPart(f.clear, kIn[i]) != NULL; if (!has) printf("  falta %s\n", kIn[i]); CHECK(has); }
    CHECK(Backup_FindPart(f.clear, "profiles/4D5307E6.ini")->data == kProfile && Backup_FindPart(f.clear, "mappings/054C_0CE6.cfg")->data == kMapping);
    CHECK(Backup_FindPart(f.clear, "kbm.ini")->data == "enabled=1\r\nmouse_sensitivity_x=50\r\nkey_a=44\r\nkey2_b=5\r\nmouse_rt=1\r\npreset=0\r\n");
    CHECK(Backup_UnlockWith(e, f, "otra frase larga") == BJ_PHRASE && !f.unlocked && f.secret.empty());
    CHECK(Backup_UnlockWith(e, f, kPhrase) == BJ_OK && f.unlocked && f.secret.size() == 10);
    CHECK(Backup_FindPart(f.secret, "paired.ini")->data.find(kLinkKey) != std::string::npos && Backup_FindPart(f.secret, "config.ini")->data == std::string("servicio_futuro=") + kToken + "\r\n");
    CHECK(Backup_FindPart(f.secret, "adapter.txt")->data == kAdapter && Backup_FindPart(f.secret, "wifi.ini")->data.find(kWifiPass) != std::string::npos);
    // Cancelar a mitad del calculo, azar roto, sin sitio, USB protegido, nada escrito.
    std::string leaf; unsigned om; const Tree before = Snap();
    e = Env(fs, "20261226_150000"); g_cancelAt = 5; CHECK(Backup_Create(e, g_root, &kPhrase, false, leaf, om) == BJ_CANCEL && Snap() == before);
    e = Env(fs, "20261226_150000"); g_cancelAt = 5; f.Reset(); CHECK(Backup_Load(e, Latest(fs, false), f) == BJ_OK && Backup_UnlockWith(e, f, kPhrase) == BJ_CANCEL && !f.unlocked);
    e = Env(fs, "20261226_150000"); for (g_random = 1; g_random <= 3; ++g_random) CHECK(Backup_Create(e, g_root, &kPhrase, false, leaf, om) == BJ_RANDOM);
    g_random = 0; fs.freeKb = 10; CHECK(Backup_Create(e, g_root, NULL, false, leaf, om) == BJ_SPACE); fs.freeKb = 1000000; fs.readOnly = true;
    CHECK(Backup_Create(e, g_root, NULL, false, leaf, om) == BJ_WRITE && Snap() == before && leaf.empty()); fs.readOnly = false;
    CHECK(Backup_Create(e, g_root, NULL, false, leaf, om) == BJ_OK && Backup_Create(e, g_root, NULL, false, leaf, om) == BJ_OK && leaf == "AnyLink360_20261226_150000_2.alb");
    const std::string corta = "corta"; CHECK(Backup_Create(e, g_root, &corta, false, leaf, om) == BJ_PHRASE);
    // Dos respaldos iguales no comparten sal ni nonce.
    CHECK(Make(Full(), &kPhrase).substr(32, 28) != sealed.substr(32, 28));
    // El reloj de la consola decide las vueltas, dentro de los limites.
    CHECK(Backup_Calibrate(e) == 50000u);
    // Cortes y fallos al crear: o no hay respaldo, o esta entero.
    for (int m = F_FAIL; m <= F_CUT_AFTER; ++m) for (int at = 1; at < 40; ++at) {
        Reset(Full()); HostFs bad; bad.mode = static_cast<Fault>(m); bad.at = at; BackupEnv b = Env(bad);
        Backup_Create(b, g_root, NULL, false, leaf, om);
        HostFs ok; b = Env(ok); const std::string p = Latest(ok, false); BackupFile g; CHECK(p.empty() || Backup_Load(b, p, g) == BJ_OK);
        if (bad.op < at) break; CHECK(at < 39);
    }
}

static std::string Resha(std::string raw) { unsigned char h[32]; Backup_Sha256(raw.data(), raw.size() - 32, h); raw.replace(raw.size() - 32, 32, reinterpret_cast<char*>(h), 32); return raw; }
static std::string Raw(const std::string& manifest, const std::string& data) {
    std::string s = "ALBACKUP"; const unsigned v[6] = { 1, 1, static_cast<unsigned>(manifest.size()), static_cast<unsigned>(data.size()), 0, 0 };
    for (int i = 0; i < 6; ++i) for (int b = 0; b < 4; ++b) s += static_cast<char>(v[i] >> (8 * b));
    s.resize(64, '\0'); return Resha(s + manifest + data + std::string(32, '\0'));
}
static std::string Sha(const std::string& d) { unsigned char h[32]; char x[65]; Backup_Sha256(d.data(), d.size(), h); for (int i = 0; i < 32; ++i) sprintf(x + 2 * i, "%02x", h[i]); return x; }
static BackupError Dec(const std::string& raw) { BackupFile f; return Backup_Decode(raw, f); }

static void TestDamaged() {
    const std::string raw = Make(Full(), &kPhrase); BackupFile f; unsigned char key[32];
    CHECK(Backup_Decode(raw, f) == BKE_OK);
    BackupKdf k; k.Start(kPhrase.data(), kPhrase.size(), f.salt, 16, f.iterations); while (!k.Run(5000)) {} k.Key(key);
    CHECK(Backup_Unlock(f, key) == BKE_OK);
    for (size_t n = 0; n < raw.size(); ++n) CHECK(Dec(raw.substr(0, n)) != BKE_OK);
    CHECK(Dec(raw + "x") != BKE_OK);
    int decoded = 0;
    for (size_t i = 0; i < raw.size(); ++i) {
        std::string bad = raw; bad[i] = static_cast<char>(bad[i] ^ (1 << (i % 8)));
        CHECK(Dec(bad) != BKE_OK);
        if (i >= raw.size() - 32) continue;
        // Quien lo cambia y rehace el SHA-256 final puede enganar a lo que va en claro, nunca a la parte cifrada.
        BackupFile g; if (Backup_Decode(Resha(bad), g) != BKE_OK) continue;
        ++decoded; CHECK(Backup_Unlock(g, key) == BKE_PHRASE && g.secret.empty());
    }
    CHECK(decoded > 100);
    // Manifiestos trucados con la suma bien hecha.
    const std::string h = Sha("abcd");
    CHECK(Dec(Raw("part=4|" + h + "|config.ini\nend=1\n", "abcd")) == BKE_OK);
    static const char* const kNames[] = { "..\\x.ini", "../x.ini", "a/../b.ini", "/x.ini", "Hdd1:\\x", "a//b", "a/b/c", "", ".", "x.", "a/.x", "x..y", "esp acio", "con\tab", "profiles/", "nombre-larguisimo-que-no-cabe-en-fatx-jamas.ini" };
    for (size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); ++i) { CHECK(!Backup_NameOk(kNames[i])); CHECK(Dec(Raw("part=4|" + h + "|" + kNames[i] + "\nend=1\n", "abcd")) == BKE_DAMAGED); }
    static const char* const kSizes[] = { "5", "3", "-4", "4294967300", "99999999", "0x4", "", "4 " };
    for (int i = 0; i < 8; ++i) CHECK(Dec(Raw(std::string("part=") + kSizes[i] + "|" + h + "|config.ini\nend=1\n", "abcd")) == BKE_DAMAGED);
    CHECK(Dec(Raw("part=4|" + h + "|a.ini\npart=4|" + h + "|a.ini\nend=1\n", "abcdabcd")) == BKE_DAMAGED);
    CHECK(Dec(Raw("part=4|" + h + "|a.ini\nend=1\n", "abcde")) == BKE_DAMAGED && Dec(Raw("part=4|" + h + "|a.ini\n", "abcd")) == BKE_DAMAGED);
    CHECK(Dec(Raw("part=4|" + Sha("abce") + "|a.ini\nend=1\n", "abcd")) == BKE_DAMAGED && Dec(Raw("end=1\nmas=1\n", "")) == BKE_DAMAGED);
    std::string many; for (int i = 0; i < 401; ++i) { char l[120]; sprintf(l, "part=0|%s|p%d\n", Sha("").c_str(), i); many += l; }
    CHECK(Dec(Raw(many + "end=1\n", "")) == BKE_DAMAGED);
    std::string big = raw; big[16] = big[17] = big[18] = big[19] = '\xFF'; CHECK(Dec(Resha(big)) == BKE_DAMAGED);
    big = raw; big[20] = big[21] = big[22] = big[23] = '\xFF'; CHECK(Dec(Resha(big)) == BKE_DAMAGED);
    big = raw; big[28] = big[29] = big[30] = big[31] = '\xFF'; CHECK(Dec(Resha(big)) == BKE_DAMAGED);      // 4.294 millones de vueltas
    big = raw; big[28] = 1; big[29] = big[30] = big[31] = 0; CHECK(Dec(Resha(big)) == BKE_DAMAGED);        // una vuelta
    big = raw; big[12] = 2; CHECK(Dec(Resha(big)) == BKE_NEWER);
    big = raw; big[8] = 9; CHECK(Dec(Resha(big)) == BKE_OK);                                               // mas nuevo, pero legible
    CHECK(Dec("") == BKE_NOT_BACKUP && Dec("PK\3\4 otra cosa distinta") == BKE_NOT_BACKUP);
}

// Prepara y "reinicia". Devuelve el resultado de preparar.
static BackupJobResult Restore(const std::string& raw, const std::string* phrase, unsigned items, BackupOutcome& out, const char* mac = kAdapter) {
    HostFs fs; BackupEnv e = Env(fs, "20261227_100000"); e.adapterMac = mac; BackupFile f;
    Put(g_root + "\\usb\\r.alb", raw); CHECK(Backup_Load(e, g_root + "\\usb\\r.alb", f) == BJ_OK);
    if (phrase) CHECK(Backup_UnlockWith(e, f, *phrase) == BJ_OK);
    const Tree before = Apps(); const BackupJobResult r = Backup_Prepare(e, f, items, phrase, out);
    Tree now = Apps(); CHECK(now == before);            // hasta reiniciar no cambia nada
    if (r != BJ_OK) { CHECK(!Backup_Pending(fs, g_root)); return r; }
    CHECK(Backup_Pending(fs, g_root));
    FileTxnFs plugin; CHECK(Set_ApplySettings(plugin, e.appsDir.c_str(), g_root.c_str()) == SETS_DONE && !Backup_Pending(fs, g_root));
    CHECK(Snap(SET_DIR_SETTINGS).empty() && Set_ApplySettings(plugin, e.appsDir.c_str(), g_root.c_str()) == SETS_NOTHING);
    return r;
}
static const unsigned kAll = (1u << BKI_COUNT) - 1u;
static std::string App(const char* leaf) { return Get(g_root + kApps + leaf); }

static void TestRestore() {
    const std::string sealed = Make(Full(), &kPhrase), plain = Make(Full(), NULL); BackupOutcome o;
    // Consola limpia, con la frase: vuelve todo lo util.
    Reset(Tree()); Put(g_root + kApps + "installed.txt", "x");
    CHECK(Restore(sealed, &kPhrase, kAll, o) == BJ_OK && o.files == 13);
    CHECK((o.warn & (BKW_ADAPTER | BKW_NO_KEY | BKW_FULL | BKW_NEWER)) == 0 && (o.warn & BKW_CONSOLE) && (o.warn & BKW_UNKNOWN));
    static AnyLinkConfig c; CHECK(LoadAnyLinkConfig((g_root + "\\Apps\\AnyLink 360").c_str(), c));
    CHECK(c.audioVolume == 63 && c.savedDeviceCount == 1 && c.savedDevices[0].hasLinkKey && c.savedDevices[0].linkKey[1] == 0x11 && !strcmp(c.savedDevices[0].macStr, kPadMac));
    CHECK(App("config.ini").find("hack_type") == std::string::npos && App("config.ini").find(std::string("servicio_futuro=") + kToken) != std::string::npos);
    CHECK(App("profiles\\4D5307E6.ini") == Full()[A("profiles\\4D5307E6.ini")] && App("mappings\\054C_0CE6.cfg") == kMapping && App("ble_bonds.bin") == Bond(1, kLtk) && App("wii_calib.bin") == Calib());
    CHECK(App("wifi.ini").find(kWifiPass) != std::string::npos && App("godstix.ini") == "<no>" && App("seen_titles.txt") == "<no>");
    const Tree again = Apps(); CHECK(Restore(sealed, &kPhrase, kAll, o) == BJ_NOTHING && Apps() == again);

    // Sin frase, en la misma consola cambiada: no toca claves ni emparejamientos.
    Tree t = Full(); t[A("config.ini")].replace(t[A("config.ini")].find("audio_volume=63"), 15, "audio_volume=10"); t[A("profiles\\4D5307E6.ini")] = "version=1\r\n[pads]\r\nbutton.a=x\r\n; mio\r\n"; t[A("profiles\\41560914.ini")] = kProfile;
    Reset(t); CHECK(Restore(plain, NULL, kAll, o) == BJ_OK && !(o.warn & (BKW_NO_KEY | BKW_CONSOLE)));
    CHECK(App("config.ini").find("audio_volume=63") != std::string::npos && App("config.ini").find(kLinkKey) != std::string::npos && App("config.ini").find("bt_last_port=2") != std::string::npos && App("config.ini").find(kToken) != std::string::npos);
    CHECK(App("wifi.ini").find(kWifiPass) != std::string::npos && App("ble_bonds.bin") == Bond(1, kLtk) && App("profiles\\41560914.ini") == kProfile);
    CHECK(App("profiles\\4D5307E6.ini") == kProfile && App("profiles\\4D5307E6.ini.bak").find("; mio") != std::string::npos);      // lo que no se entendia queda al lado
    // La copia previa: automatica, abre bien y no lleva secretos; con frase, los lleva cifrados.
    { HostFs fs; BackupEnv e = Env(fs); BackupFile f; const std::string p = Latest(fs, true); CHECK(p.find(o.safety) != std::string::npos && Backup_Load(e, p, f) == BJ_OK && f.info.automatic && f.sealed.empty()); NoSecrets(Get(p)); }
    Reset(t); CHECK(Restore(sealed, &kPhrase, kAll, o) == BJ_OK); { HostFs fs; BackupEnv e = Env(fs); BackupFile f; CHECK(Backup_Load(e, Latest(fs, true), f) == BJ_OK && !f.sealed.empty() && Backup_UnlockWith(e, f, kPhrase) == BJ_OK); NoSecrets(Get(Latest(fs, true))); }
    // Deshacer es restaurar la copia previa.
    Reset(t); CHECK(Restore(plain, NULL, kAll, o) == BJ_OK); { HostFs fs; const std::string back = Get(Latest(fs, true)); CHECK(Restore(back, NULL, kAll, o) == BJ_OK && App("config.ini").find("audio_volume=10") != std::string::npos); }

    // Consola limpia sin frase: la red protegida queda sin clave, no como abierta.
    Reset(Tree()); Put(g_root + kApps + "installed.txt", "x"); CHECK(Restore(plain, NULL, kAll, o) == BJ_OK && o.noKey == 1 && (o.warn & BKW_NO_KEY));
    { WifiIni w; const std::string s = App("wifi.ini"); WifiIni_Parse(s.data(), static_cast<u32>(s.size()), &w); CHECK(w.count == 2 && w.net[0].hasPass && w.net[0].badPass && w.net[0].policy == 2 && !w.net[1].hasPass && w.net[1].manual && w.adapterCount == 1); }
    CHECK(App("ble_bonds.bin") == "<no>" && App("config.ini").find("saved_") == std::string::npos);
    // Solo lo elegido.
    Reset(Tree()); Put(g_root + kApps + "installed.txt", "x"); CHECK(Restore(sealed, &kPhrase, 1u << BKI_PROFILES, o) == BJ_OK && App("config.ini") == "<no>" && App("wifi.ini") == "<no>" && App("remap.ini") == "<no>" && App("kbm_profiles.ini") != "<no>");
    // Otro adaptador Bluetooth, y sin saber cual hay.
    Reset(Tree()); Put(g_root + kApps + "installed.txt", "x"); CHECK(Restore(sealed, &kPhrase, kAll, o, "11:22:33:44:55:66") == BJ_OK && (o.warn & BKW_ADAPTER));
    Reset(Tree()); Put(g_root + kApps + "installed.txt", "x"); CHECK(Restore(sealed, &kPhrase, kAll, o, "") == BJ_OK && !(o.warn & BKW_ADAPTER));
    // Lo que hay de mas en la consola se queda, y si no cabe manda lo que habia.
    t = Full(); std::string cfg = "saved_count=16\r\n"; for (int i = 0; i < 16; ++i) { char l[120]; sprintf(l, "saved_%d_mac=10:00:00:00:00:%02X\r\nsaved_%d_name=M%d\r\n", i, i, i, i); cfg += l; } t[A("config.ini")] = cfg + "config_end=1\r\n";
    std::string w; for (int i = 0; i < 8; ++i) { char l[60]; sprintf(l, "ssid=\"R%d\"\r\npassword=\"clave%d-0000\"\r\n", i, i); w += l; } t[A("wifi.ini")] = w + "; fin\r\n";
    Reset(t); CHECK(Restore(sealed, &kPhrase, kAll, o) == BJ_OK && (o.warn & BKW_FULL) && App("config.ini").find("saved_15_mac=10:00:00:00:00:0F") != std::string::npos && App("wifi.ini").find("clave7-0000") != std::string::npos);
    CHECK(App("config.ini").find(kPadMac) == std::string::npos && App("wifi.ini").find("Casa") == std::string::npos);
    // Un .new entero de un guardado cortado no manda sobre lo restaurado.
    Reset(Full()); Put(g_root + kApps + "config.ini.new", "audio_volume=5\r\nconfig_end=1\r\n"); CHECK(Restore(plain, NULL, kAll, o) == BJ_OK && App("config.ini.new") == "<no>" && App("config.ini").find("audio_volume=63") != std::string::npos);
    // Como mucho cinco copias automaticas; las del usuario no se tocan.
    Reset(Full()); for (int i = 0; i < 9; ++i) { char n[80]; sprintf(n, "%s\\AnyLink360_auto_2026010%d_000000.alb", BACKUP_DIR, i); Put(g_root + n, "x"); sprintf(n, "%s\\AnyLink360_2026010%d_000000.alb", BACKUP_DIR, i); Put(g_root + n, "x"); }
    Put(g_root + BACKUP_DIR + "\\mio.alb", "x"); Put(g_root + kApps + "remap.ini", "a=9\n"); CHECK(Restore(plain, NULL, kAll, o) == BJ_OK);
    { HostFs fs; std::vector<BackupEntry> v; Backup_List(fs, g_root, v); int autos = 0; for (size_t i = 0; i < v.size(); ++i) autos += v[i].automatic; CHECK(autos == 5 && v.size() == 15 && v[0].leaf == o.safety); }
    // Sin sitio o protegido: nada preparado y nada tocado.
    Reset(Tree()); Put(g_root + kApps + "installed.txt", "x"); { HostFs fs; fs.freeKb = 200; BackupEnv e = Env(fs); BackupFile f; CHECK(Backup_Decode(plain, f) == BKE_OK && Backup_Prepare(e, f, kAll, NULL, o) == BJ_SPACE && !Backup_Pending(fs, g_root)); fs.freeKb = 100000; fs.readOnly = true; CHECK(Backup_Prepare(e, f, kAll, NULL, o) == BJ_WRITE && !Backup_Pending(fs, g_root) && Apps().size() == 1); }
    // Cancelar una restauracion preparada no deja archivos con claves.
    { HostFs fs; BackupEnv e = Env(fs); BackupFile f; CHECK(Backup_Decode(sealed, f) == BKE_OK && Backup_UnlockWith(e, f, kPhrase) == BJ_OK && Backup_Prepare(e, f, kAll, &kPhrase, o) == BJ_OK && Snap(SET_DIR_SETTINGS).size() == 14); Backup_DropPending(fs, g_root); CHECK(Snap(SET_DIR_SETTINGS).empty() && !Backup_Pending(fs, g_root)); }
}

static void TestNewer() {
    // Version posterior: claves y partes que esta no conoce. Se importa y se avisa; en claro no cuela emparejamientos.
    BackupInfo i; i.version = "7.1.0"; i.build = "x"; i.date = "20270101_000000"; BackupParts p(5), none;
    p[0].name = "config.ini"; p[0].data = "audio_volume=40\r\nnovedad_7=si\r\nhack_type=pp\r\nsaved_0_mac=AA:AA:AA:AA:AA:AA\r\nsaved_count=1\r\nlast_device=x\r\nconfig_end=1\r\n[otra]\r\n";
    p[1].name = "futuro.ini"; p[1].data = "algo"; p[2].name = "profiles/4D5307E6.ini"; p[2].data = "version=2\r\nname=X\r\nalgo.nuevo=3\r\n"; p[3].name = "mappings/binario.cfg"; p[3].data = std::string("a\0b", 3); p[4].name = "ble_bonds.bin"; p[4].data = Bond(9, kLtk);
    std::string raw; CHECK(Backup_Encode(i, p, none, NULL, NULL, NULL, 0, raw) == BKE_OK && Backup_Encode(i, none, p, NULL, NULL, NULL, 0, raw) != BKE_OK && raw.empty());
    Backup_Encode(i, p, none, NULL, NULL, NULL, 0, raw); Reset(Full()); BackupOutcome o; CHECK(Restore(raw, NULL, kAll, o) == BJ_OK && (o.warn & BKW_NEWER) && (o.warn & BKW_UNKNOWN) && (o.warn & BKW_CONSOLE));
    const std::string c = App("config.ini"); CHECK(c.find("audio_volume=40") != std::string::npos && c.find("novedad_7=si") != std::string::npos && c.find("hack_type=rgh") != std::string::npos && c.find("AA:AA") == std::string::npos && c.find(kLinkKey) != std::string::npos && c.find("servicio_futuro") != std::string::npos);
    CHECK(App("futuro.ini") == "<no>" && App("mappings\\binario.cfg") == "<no>" && App("ble_bonds.bin") == Bond(1, kLtk) && App("profiles\\4D5307E6.ini") == p[2].data);
    i.version = "5.9.9"; p.resize(1); p[0].data = "audio_volume=41\r\n"; Backup_Encode(i, p, none, NULL, NULL, NULL, 0, raw); CHECK(Restore(raw, NULL, kAll, o) == BJ_OK && o.warn == 0 && o.files == 1);
}

static Tree Clean(Tree t) {     // sin lo del propio respaldo ni un .old que no se dejo borrar
    for (Tree::iterator i = t.begin(); i != t.end(); ) { if (i->first.compare(0, 9, "\\AnyLink\\") == 0 || (i->first.size() > 4 && i->first.compare(i->first.size() - 4, 4, ".old") == 0)) t.erase(i++); else ++i; }
    return t;
}
static void ResetStaged(const Tree& t) { Reset(t); _mkdir((g_root + kApps + "profiles").c_str()); _mkdir((g_root + kApps + "mappings").c_str()); }
static void TestCuts() {
    const std::string sealed = Make(Full(), &kPhrase); BackupOutcome o;
    Tree old; old[A("config.ini")] = "audio_volume=10\r\nconfig_end=1\r\n"; old[A("wifi.ini")] = "ssid=\"Otra\"\r\n; fin\r\n"; old[A("profiles\\4D5307E6.ini")] = "version=1\r\nname=Viejo\r\n"; old[A("remap.ini")] = "a=9\n"; old["\\ajeno.txt"] = "no tocar";
    Reset(old); CHECK(Restore(sealed, &kPhrase, kAll, o) == BJ_OK); Tree fresh = Clean(Snap()); fresh.erase("\\usb\\r.alb"); CHECK(fresh != old && fresh.size() == 14);
    const std::string dir = g_root + "\\Apps\\AnyLink 360"; int states[2] = { 0, 0 };
    BackupFile f; { HostFs fs; BackupEnv e = Env(fs); CHECK(Backup_Decode(sealed, f) == BKE_OK && Backup_UnlockWith(e, f, kPhrase) == BJ_OK); }
    // Preparando.
    for (int m = F_FAIL; m <= F_CUT_AFTER; ++m) for (int at = 1; ; ++at) {
        Reset(old); HostFs bad; bad.mode = static_cast<Fault>(m); bad.at = at; BackupEnv e = Env(bad); BackupOutcome r; const BackupJobResult got = Backup_Prepare(e, f, kAll, NULL, r);
        CHECK(Clean(Snap()) == old); FileTxnFs plugin; const SettingsResult s = Set_ApplySettings(plugin, dir.c_str(), g_root.c_str());
        const Tree now = Clean(Snap()); const bool isNew = now == fresh; CHECK(isNew || now == old); CHECK(s == SETS_DONE ? isNew : now == old); if (got == BJ_OK) CHECK(isNew); ++states[isNew];
        if (bad.op < at) break; CHECK(at < 400);
    }
    CHECK(states[0] > 20 && states[1] >= 3);
    // Aplicando: cada corte lo termina el arranque siguiente; cada fallo se deshace o se reintenta.
    Tree staged; { Reset(old); HostFs fs; BackupEnv e = Env(fs); CHECK(Backup_Prepare(e, f, kAll, NULL, o) == BJ_OK); staged = Snap(); }
    states[0] = states[1] = 0;
    for (int m = F_FAIL; m <= F_CUT_AFTER; ++m) for (int at = 1; ; ++at) {
        ResetStaged(staged); HostFs bad; bad.mode = static_cast<Fault>(m); bad.at = at; const SettingsResult first = Set_ApplySettings(bad, dir.c_str(), g_root.c_str());
        if (m == F_FAIL && first != SETS_FAILED) { const Tree now = Clean(Snap()); if (!(now == old || now == fresh)) printf("  mezcla tras fallo en %d\n", at); CHECK(now == old || now == fresh); }
        // Segundo corte, en el arranque que lo estaba terminando.
        if (m != F_FAIL) { HostFs twice; twice.mode = F_CUT_AFTER; twice.at = 1 + at % 23; Set_ApplySettings(twice, dir.c_str(), g_root.c_str()); }
        FileTxnFs plugin; Set_ApplySettings(plugin, dir.c_str(), g_root.c_str());
        const Tree now = Clean(Snap()); const bool isNew = now == fresh; if (!isNew && now != old) printf("  mezcla: modo %d, operacion %d\n", m, at); CHECK(isNew || now == old); ++states[isNew];
        CHECK(Set_ApplySettings(plugin, dir.c_str(), g_root.c_str()) == SETS_NOTHING && Snap(SET_DIR_SETTINGS).size() <= (m == F_FAIL ? 1u : 0u));
        if (m != F_FAIL) { const Tree all = Apps(); for (Tree::const_iterator i = all.begin(); i != all.end(); ++i) CHECK(i->first.find(".old") == std::string::npos); }
        if (bad.op < at) break; CHECK(at < 400);
    }
    // Si limpiar falla, lo que el plugin guarde despues no se vuelve a cambiar.
    for (int at = 1; ; ++at) {
        ResetStaged(staged); HostFs bad; bad.mode = F_FAIL; bad.at = at; const SettingsResult first = Set_ApplySettings(bad, dir.c_str(), g_root.c_str());
        if (first == SETS_DONE || first == SETS_UNDONE) {
            Put(g_root + kApps + "config.ini", "guardado=despues\r\n"); Put(g_root + kApps + "kbm.ini", "enabled=0\n"); FileTxnFs plugin; Set_ApplySettings(plugin, dir.c_str(), g_root.c_str());
            CHECK(App("config.ini") == "guardado=despues\r\n" && App("kbm.ini") == "enabled=0\n");
        }
        if (bad.op < at) break;
    }
    CHECK(states[1] > 50); printf("cortes al aplicar: %d nuevos, %d como antes\n", states[1], states[0]);
    // Archivo preparado danado o indice que se sale de la carpeta: todo como antes.
    ResetStaged(staged); Put(g_root + SET_DIR_SETTINGS "\\003", "otra cosa"); { FileTxnFs plugin; CHECK(Set_ApplySettings(plugin, dir.c_str(), g_root.c_str()) == SETS_UNDONE); } CHECK(Clean(Snap()) == old && Snap(SET_DIR_SETTINGS).empty());
    static const char* const kPath[3] = { "\\ajeno.txt", "\\Apps\\AnyLink 360\\..\\x.xex", "\\Apps\\AnyLink 360 Manager\\default.xex" };
    for (int i = 0; i < 3; ++i) {
        ResetStaged(staged); std::string idx = Get(g_root + SET_DIR_SETTINGS "\\index.txt"); const size_t a = idx.find("\\Apps"); idx.replace(a, idx.find("\r\n", a) - a, kPath[i]); Put(g_root + SET_DIR_SETTINGS "\\index.txt", idx);
        FileTxnFs plugin; CHECK(Set_ApplySettings(plugin, dir.c_str(), g_root.c_str()) == SETS_UNDONE); CHECK(Clean(Snap()) == old);
    }
    f.Reset();
}

static void TestKeys() {
    // Toda clave que guarda el plugin tiene que estar decidida aqui.
    const std::string src = Get("src\\config_store.cpp"); int keys = 0;
    for (size_t p = src.find("CFG_APPEND( \""); p != std::string::npos; p = src.find("CFG_APPEND( \"", p + 1)) {
        const size_t a = p + 13, z = src.find_first_of("=%\"", a); if (src[z] != '=') continue;
        const std::string key = src.substr(a, z - a); ++keys;
        bool known = false; static const char* const kTry[] = { "1", "auto", "enet", "stable", "anylink", "ES" }; for (int i = 0; i < 6; ++i) known = known || Backup_KeyClass(key, kTry[i]) != BKC_UNKNOWN;
        if (!known) printf("  clave sin decidir en backup_data.cpp: %s\n", key.c_str()); CHECK(known);
    }
    CHECK(keys > 60);
    CHECK(Backup_KeyClass("cloud_gaming_mode", "1") == BKC_LOCAL && Backup_KeyClass("cloud_off_v62", "1") == BKC_LOCAL);
    CHECK(Backup_KeyClass("cloud_token", "1") == BKC_UNKNOWN && Backup_KeyClass("audio_volume", "clave") == BKC_UNKNOWN && Backup_KeyClass("net_prefer", kToken) == BKC_UNKNOWN);
    CHECK(Backup_KeyClass("screen_aspect", "4:3") == BKC_SETTING && Backup_KeyClass("text_size", "large") == BKC_SETTING);
    CHECK(Backup_KeyClass("ui_sounds", "0") == BKC_SETTING && Backup_KeyClass("ui_volume", "60") == BKC_SETTING);
    CHECK(Backup_KeyClass("saved_0_key", "1") == BKC_PAIR && Backup_KeyClass("last_device", "1") == BKC_LOCAL && Backup_KeyClass("dashboard_path", "Hdd1:\\Aurora\\Aurora.xex") == BKC_CONSOLE && Backup_KeyClass("exit_dashboard", "omni360") == BKC_CONSOLE);
    // Sitio propio: ni la copia del actualizador, ni lo que borra el instalador de PC.
    const std::string cs = Get("installer\\src\\AnyLink360Installer.cs"); CHECK(cs.find("AnyLink/backup") != std::string::npos && cs.find("settings_backup") == std::string::npos);
    CHECK(std::string(BACKUP_DIR).find(SET_DIR_BACKUP) != 0 && std::string(SET_DIR_SETTINGS).find(SET_DIR_UPDATE "\\") == 0);
}

int main(int argc, char** argv) {
    g_root = std::string(argc > 1 ? argv[1] : ".") + "\\r"; _mkdir(g_root.c_str());
    TestVectors(); TestKeys(); TestSectionNotes(); TestExport(); TestDamaged(); TestRestore(); TestNewer(); TestCuts();
    if (argc > 1) Put(std::string(argv[1]) + "\\muestra.alb", Make(Full(), &kPhrase));      // para abrirlo con otro programa
    Reset(Tree());
    return Finish("test_backup");
}
