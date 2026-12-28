// SPDX-License-Identifier: GPL-3.0-or-later
// Fase 7: instalar / reparar / diagnosticar, sustitucion de archivos con fallos
// provocados a mitad y mezcla de config.ini.
#include "manager/install_logic.h"
#include "src/config_merge.h"
#include "src/config_store.h"
#include <windows.h>
#include <stdio.h>
#include <string>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static std::string g_dir;
static std::string P(const char* leaf) { return g_dir + "\\" + leaf; }

static void Put(const std::string& path, const std::string& data) {
    FILE* f = fopen(path.c_str(), "wb");
    if (f) { fwrite(data.data(), 1, data.size(), f); fclose(f); }
}
static std::string Get(const std::string& path) {
    std::string s;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return "<no existe>";
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}
static std::string Xex(const char* variant, size_t filler) {
    std::string s("XEX2");
    s.append(4, '\0');
    s.push_back(0); s.push_back(0); s.push_back(0x20); s.push_back(0);   // datos en 0x2000
    s.append(0x2000, 'h');
    s += "ANYLINK_BUILD_VARIANT=";
    s += variant;
    s.push_back('\0');
    s.append(filler, 'x');
    return s;
}

// Fallos provocados: el N-esimo uso de una operacion falla.
class FaultFs : public FileTxnFs {
public:
    int failCopy, shortCopy, failRename, failWrite;
    const char* onlyRenameTo;
    bool stickyRename;
    FaultFs() : failCopy(0), shortCopy(0), failRename(0), failWrite(0),
                onlyRenameTo(NULL), stickyRename(false) {}
    virtual bool Copy(const char* src, const char* dst) {
        if (failCopy > 0 && --failCopy == 0) {       // disco lleno: queda un trozo
            FILE* f = fopen(dst, "wb");
            if (f) { fwrite("XE", 1, 2, f); fclose(f); }
            return false;
        }
        if (shortCopy > 0 && --shortCopy == 0) {     // "exito" pero incompleto
            FILE* f = fopen(dst, "wb");
            if (f) { fwrite("XEX2", 1, 4, f); fclose(f); }
            return true;
        }
        return FileTxnFs::Copy(src, dst);
    }
    virtual bool Rename(const char* from, const char* to) {
        if (onlyRenameTo && std::string(to) != onlyRenameTo) return FileTxnFs::Rename(from, to);
        if (failRename > 0 && (stickyRename || --failRename == 0)) return false;
        return FileTxnFs::Rename(from, to);
    }
    virtual bool Write(const char* path, const void* data, size_t len) {
        if (failWrite > 0 && --failWrite == 0) {
            FILE* f = fopen(path, "wb");
            if (f) { fwrite(data, 1, len / 2, f); fclose(f); }
            return false;
        }
        return FileTxnFs::Write(path, data, len);
    }
};

static const char kIni[] =
    "[Paths]\r\nDefault = Hdd:\\Aurora\\Aurora.xex\r\n"
    "[Plugins]\r\nplugin1 = Hdd:\\xbdm.xex\r\n; comentario\r\nplugin2 = \r\nplugin3 = Hdd:\\UsbdSecPatch.xex\r\n"
    "[Settings]\r\nliveblock = true\r\n";

static InstallRequest Req(const std::string& src, const std::string& dst, const std::string& ini) {
    InstallRequest rq;
    rq.xexSource = src.empty() ? NULL : src.c_str();
    rq.xexDest = dst.c_str();
    rq.iniPath = ini.c_str();
    rq.iniValue = "Hdd:\\AnyLink360.xex";
    rq.xbdmValue = NULL;
    rq.variant = 1;
    rq.preferredSlot = 0;
    rq.isPpLoader = false;
    rq.removeSlots = 0u;
    return rq;
}

static bool NoLeftovers() {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((g_dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return true;
    bool clean = true;
    do {
        const std::string n = fd.cFileName;
        const size_t dot = n.rfind('.');
        const std::string ext = dot == std::string::npos ? "" : n.substr(dot);
        if (ext == ".new" || ext == ".old" || ext == ".bnw" || ext == ".src") {
            printf("  sobra %s\n", n.c_str());
            clean = false;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return clean;
}

static void TestReplace() {
    const std::string src = P("src.bin"), dst = P("dst.bin");
    const std::string a(9000, 'a'), b(12000, 'b');
    FileTxnFs fs;
    Put(src, b); Put(dst, a);
    CHECK(FileTxn_Replace(fs, src.c_str(), dst.c_str(), true) == TXN_OK);
    CHECK(Get(dst) == b && Get(P("dst.bin.bak")) == a && NoLeftovers());

    CHECK(FileTxn_Replace(fs, P("falta.bin").c_str(), dst.c_str(), true) == TXN_SOURCE_MISSING);
    Put(P("vacio.bin"), "");
    CHECK(FileTxn_Replace(fs, P("vacio.bin").c_str(), dst.c_str(), true) == TXN_SOURCE_MISSING);
    CHECK(Get(dst) == b);

    // Disco lleno al copiar, copia corta y fallo del .bak: el destino no cambia.
    Put(src, a);
    { FaultFs f; f.failCopy = 1; CHECK(FileTxn_Replace(f, src.c_str(), dst.c_str(), true) == TXN_COPY_FAILED); }
    CHECK(Get(dst) == b && NoLeftovers());
    { FaultFs f; f.shortCopy = 1; CHECK(FileTxn_Replace(f, src.c_str(), dst.c_str(), true) == TXN_VERIFY_FAILED); }
    CHECK(Get(dst) == b && NoLeftovers());
    { FaultFs f; f.failCopy = 2; CHECK(FileTxn_Replace(f, src.c_str(), dst.c_str(), true) == TXN_BACKUP_FAILED); }
    CHECK(Get(dst) == b && NoLeftovers());
    CHECK(Get(P("dst.bin.bak")) == a);

    // Falla el renombrado del nuevo: vuelve el anterior.
    { FaultFs f; f.failRename = 1; f.onlyRenameTo = dst.c_str();
      CHECK(FileTxn_Replace(f, src.c_str(), dst.c_str(), false) == TXN_SWAP_FAILED); }
    CHECK(Get(dst) == b && NoLeftovers());
    // No se puede renombrar el destino (en uso): se sobrescribe con copia previa.
    { FaultFs f; f.failRename = 1; f.onlyRenameTo = P("dst.bin.old").c_str();
      const std::string old = P("dst.bin.old"); f.onlyRenameTo = old.c_str();
      CHECK(FileTxn_Replace(f, src.c_str(), dst.c_str(), false) == TXN_OK); }
    CHECK(Get(dst) == a);
    // Ni se puede volver: se informa y queda el .old.
    { FaultFs f; f.failRename = 1; f.stickyRename = true; const std::string d = dst; f.onlyRenameTo = d.c_str();
      Put(src, b);
      CHECK(FileTxn_Replace(f, src.c_str(), dst.c_str(), false) == TXN_RESTORE_FAILED); }
    CHECK(Get(P("dst.bin.old")) == a);
    // Siguiente arranque: se recupera.
    FileTxn_Recover(fs, dst.c_str());
    CHECK(Get(dst) == a && NoLeftovers());

    char out[300];
    CHECK(FileTxn_Sidecar("Hdd1:\\x\\0123456789012345678901234567890123456789", ".new", out, sizeof(out)));
    CHECK(strlen(strrchr(out, '\\') + 1) == 42u);
}

static void TestInstall() {
    const std::string src = P("nuevo.xex"), dst = P("AnyLink360.xex"), ini = P("launch.ini");
    const std::string oldXex = Xex("RGH", 100), newXex = Xex("RGH", 5000);
    FileTxnFs fs;
    Put(src, newXex); Put(dst, oldXex); Put(ini, kIni);

    InstallRequest rq = Req(src, dst, ini);
    InstallResult r = Install_Run(fs, rq);
    CHECK(r.stage == INSTALL_DONE && r.slot == 2 && r.conflictsRemoved == 0 && r.iniChanged);
    CHECK(Get(dst) == newXex && Get(P("AnyLink360.xex.bak")) == oldXex);
    CHECK(Get(P("launch.ini.bak")) == kIni);
    const std::string after = Get(ini);
    CHECK(after.find("plugin1 = Hdd:\\xbdm.xex") != std::string::npos);
    CHECK(after.find("plugin3 = Hdd:\\UsbdSecPatch.xex") != std::string::npos);
    CHECK(after.find("; comentario") != std::string::npos);
    CHECK(after.find("liveblock = true") != std::string::npos);
    CHECK(after.find("plugin2 = Hdd:\\AnyLink360.xex") != std::string::npos);
    CHECK(NoLeftovers());

    // Reparar con todo ya bien: no se reescribe nada.
    Put(P("launch.ini.bak"), "marca");
    rq = Req("", dst, ini);
    r = Install_Run(fs, rq);
    CHECK(r.stage == INSTALL_DONE && !r.iniChanged && r.slot == 2);
    CHECK(Get(P("launch.ini.bak")) == "marca" && Get(ini) == after);

    // Cada fallo deja plugin e ini como estaban.
    Put(dst, oldXex); Put(ini, kIni);
    rq = Req(P("falta.xex"), dst, ini);
    CHECK(Install_Run(fs, rq).stage == INSTALL_XEX_SOURCE);
    const std::string bad = P("malo.xex");
    Put(bad, "XEX2");
    rq = Req(bad, dst, ini);
    CHECK(Install_Run(fs, rq).stage == INSTALL_XEX_DAMAGED);
    Put(bad, newXex.substr(0, 4000));              // cortado antes de los datos
    CHECK(Install_Run(fs, rq).stage == INSTALL_XEX_DAMAGED);
    Put(bad, Xex("XEUNSHACKLE", 10));
    CHECK(Install_Run(fs, rq).stage == INSTALL_XEX_VARIANT);
    Put(bad, Xex("PEERPRESSURE", 10));
    CHECK(Install_Run(fs, rq).stage == INSTALL_XEX_VARIANT);
    rq = Req(src, dst, ini);
    rq.preferredSlot = 1;
    CHECK(Install_Run(fs, rq).stage == INSTALL_SLOT_FOREIGN);
    rq.preferredSlot = 3;                          // conflictivo sin permiso para quitarlo
    CHECK(Install_Run(fs, rq).stage == INSTALL_SLOT_FOREIGN);
    CHECK(Get(dst) == oldXex && Get(ini) == kIni && NoLeftovers());

    const std::string full = "[Plugins]\r\nplugin1 = a.xex\r\nplugin2 = b.xex\r\nplugin3 = c.xex\r\n"
                             "plugin4 = d.xex\r\nplugin5 = e.xex\r\n";
    Put(ini, full);
    rq = Req(src, dst, ini);
    CHECK(Install_Run(fs, rq).stage == INSTALL_SLOTS_FULL);
    CHECK(Get(ini) == full && Get(dst) == oldXex);
    Put(ini, std::string(kInstallIniMax + 10, ';'));
    CHECK(Install_Run(fs, rq).stage == INSTALL_INI_TOO_BIG);
    CHECK(Get(ini).size() == kInstallIniMax + 10 && Get(dst) == oldXex);

    // Disco lleno copiando el plugin.
    Put(ini, kIni);
    { FaultFs f; f.failCopy = 1; r = Install_Run(f, rq); CHECK(r.stage == INSTALL_XEX_WRITE && r.txn == TXN_COPY_FAILED); }
    CHECK(Get(dst) == oldXex && Get(ini) == kIni && NoLeftovers());
    // Disco lleno escribiendo el ini: el plugin ya es el nuevo, el ini intacto.
    { FaultFs f; f.failWrite = 1; r = Install_Run(f, rq); CHECK(r.stage == INSTALL_INI_WRITE); }
    CHECK(Get(dst) == newXex && Get(ini) == kIni && NoLeftovers());

    // Sin ini previo se crea.
    DeleteFileA(ini.c_str());
    r = Install_Run(fs, rq);
    CHECK(r.stage == INSTALL_DONE && Get(ini).find("AnyLink360.xex") != std::string::npos);

    // pploader.ini: se conservan los demas plugins.
    Put(ini, "[Plugins]\r\nPlugin1 = Hdd:\\PeerPressure\\xbdm.xex\r\n");
    Put(src, Xex("PEERPRESSURE", 20));
    rq = Req(src, dst, ini);
    rq.variant = 3; rq.isPpLoader = true; rq.iniValue = "Hdd:\\PeerPressure\\AnyLink360.xex";
    r = Install_Run(fs, rq);
    CHECK(r.stage == INSTALL_DONE);
    CHECK(Get(ini).find("xbdm.xex") != std::string::npos);
    CHECK(Get(ini).find("PeerPressure\\AnyLink360.xex") != std::string::npos);
}

static PluginState Diagnose(const char* ini, bool ipc, bool loaded, bool xex) {
    PluginStateInput in;
    memset(&in, 0, sizeof(in));
    LaunchIni_ParseSlots(ini, in.slots);
    in.ipcOk = ipc; in.moduleLoaded = loaded; in.xexExists = xex;
    return PluginState_Diagnose(in);
}

static void TestDiagnose() {
    const char* listed = "[Plugins]\nplugin4 = Hdd:\\AnyLink360.xex\n";
    CHECK(Diagnose(listed, true, true, true) == PLUGIN_ACTIVE);
    CHECK(Diagnose(listed, false, true, true) == PLUGIN_NO_IPC);
    CHECK(Diagnose(listed, false, false, true) == PLUGIN_LISTED_NOT_LOADED);
    CHECK(Diagnose(listed, false, false, false) == PLUGIN_XEX_MISSING);
    CHECK(Diagnose("", false, false, false) == PLUGIN_NOT_LISTED);
    CHECK(Diagnose(kIni, false, false, false) == PLUGIN_NOT_LISTED);
    CHECK(Diagnose("[Plugins]\nplugin1=a.xex\nplugin2=b.xex\nplugin3=c.xex\nplugin4=d.xex\nplugin5=e.xex\n",
                   false, false, false) == PLUGIN_SLOTS_BUSY);
    char path[64];
    Install_ManagerPath("Hdd:\\AnyLink360.xex", path, sizeof(path));
    CHECK(strcmp(path, "Hdd1:\\AnyLink360.xex") == 0);
    Install_ManagerPath("usb:\\a.xex", path, sizeof(path));
    CHECK(strcmp(path, "Usb0:\\a.xex") == 0);
}

static void TestConfig() {
    const std::string real = Get("tests\\host\\data\\config_53_real.ini");
    CHECK(real.size() > 500u && real.find("saved_0_key=") != std::string::npos);

    static char out[16384];
    // Manager: cambia una clave y conserva el resto, mas claves desconocidas.
    const std::string old = real + "clave_futura=abc\r\n; nota del usuario\r\n[Otra]\r\nx=1\r\n";
    CHECK(ConfigMerge_Build(old.c_str(), "language=3\nsetup_done=1\n", NULL, out, sizeof(out)));
    std::string s = out;
    CHECK(ConfigMerge_IsComplete(out));
    CHECK(s.find("language=3\r\n") != std::string::npos && s.find("setup_done=1\r\n") != std::string::npos);
    CHECK(s.find("clave_futura=abc") != std::string::npos && s.find("; nota del usuario") != std::string::npos);
    CHECK(s.find("[Otra]") != std::string::npos);
    size_t pos = 0;
    int missing = 0;
    while (pos < old.size()) {
        size_t end = old.find('\n', pos);
        if (end == std::string::npos) end = old.size();
        std::string line = old.substr(pos, end - pos);
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        if (!line.empty() && line.compare(0, 9, "language=") != 0 && s.find(line) == std::string::npos) ++missing;
        pos = end + 1;
    }
    CHECK(missing == 0);
    // Idempotente.
    static char again[16384];
    CHECK(ConfigMerge_Build(out, "language=3\nsetup_done=1\n", NULL, again, sizeof(again)));
    CHECK(strcmp(out, again) == 0);
    // Plugin: un dispositivo olvidado desaparece, lo ajeno se queda.
    CHECK(ConfigMerge_Build(old.c_str(), "[AnyLink360]\naudio_volume=55\nsaved_count=0\n", "saved_", out, sizeof(out)));
    s = out;
    CHECK(s.find("saved_0_") == std::string::npos && s.find("saved_count=0") != std::string::npos);
    CHECK(s.find("clave_futura=abc") != std::string::npos && s.find("audio_volume=55") != std::string::npos);
    CHECK(s.find("[AnyLink360]") == s.rfind("[AnyLink360]"));
    // No cabe: no se escribe nada a medias.
    CHECK(!ConfigMerge_Build(old.c_str(), "language=3\n", NULL, again, 200));
    CHECK(!ConfigMerge_IsComplete("a=1\r\nb=2\r\n"));

    // Escritura de config.ini con fallo a mitad.
    const std::string cfg = P("config.ini");
    Put(cfg, real);
    FileTxnFs fs;
    { FaultFs f; f.failWrite = 1; CHECK(!FileTxn_WriteConfig(f, cfg.c_str(), "a=1\r\n", 5)); }
    CHECK(Get(cfg) == real && NoLeftovers());
    CHECK(FileTxn_WriteConfig(fs, cfg.c_str(), "a=1\r\n", 5));
    CHECK(Get(cfg) == "a=1\r\n" && NoLeftovers());

    // El plugin sigue leyendo un config.ini mezclado.
    AnyLinkConfig c;
    ResetDefaultConfig(c);
    CHECK(c.managerUpdateCheck);
}

int main(int argc, char** argv) {
    g_dir = argc > 1 ? argv[1] : ".";
    g_dir += "\\fs";
    CreateDirectoryA(g_dir.c_str(), NULL);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((g_dir + "\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { DeleteFileA(P(fd.cFileName).c_str()); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    TestReplace();
    TestInstall();
    TestDiagnose();
    TestConfig();
    printf("test_manager_install: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
