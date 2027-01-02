// SPDX-License-Identifier: GPL-3.0-or-later
#include "manager_set.h"
#include "manager_https.h"
#include "manager_installer.h"
#include "manager_update.h"
#include "ui_msg.h"
#include "../src/anylink_ipc.h"
#include "../src/build_id.h"
#include "../src/common/set_release.h"
#include "inc/bearssl_hash.h"

#include <xtl.h>
#include <winsockx.h>
#include <new>

void ManagerLog(const char* fmt, ...);

extern "C" LONG __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);

#define RELEASES "https://github.com/Tupapa2712/AnyLink360/releases"
#define STAGED_MANAGER "AnyLink360_Manager_update.xex"
#define SET_RESULT SET_DIR_UPDATE "\\result.txt"

namespace {

// Una sola tarea a la vez cambia archivos de AnyLink (actualizador, asistente, imagenes del dash).
volatile LONG g_disk = 0;
struct DiskLock {
    bool held;
    explicit DiskLock(bool wait) : held(false) {
        while (InterlockedCompareExchange(&g_disk, 1, 0) != 0) {
            if (!wait) return;
            Sleep(20);
        }
        held = true;
    }
    ~DiskLock() { if (held) InterlockedExchange(&g_disk, 0); }
};

const char* const kRoots[] = { "Hdd1:", "Usb0:", "Usb1:", "Usb2:", "Usb3:", "IntMu:" };
const int kRootCount = sizeof(kRoots) / sizeof(kRoots[0]);

bool IsFile(const char* p) {
    const DWORD a = GetFileAttributesA(p);
    return a != 0xFFFFFFFFu && (a & FILE_ATTRIBUTE_DIRECTORY) == 0u;
}
bool IsDir(const char* p) {
    const DWORD a = GetFileAttributesA(p);
    return a != 0xFFFFFFFFu && (a & FILE_ATTRIBUTE_DIRECTORY) != 0u;
}

void Copy(char* out, size_t cap, const char* in) {
    _snprintf(out, cap - 1u, "%s", in);
    out[cap - 1u] = '\0';
}

class XboxFs : public SetFs {
public:
    virtual bool Exists(const char* p) { return IsFile(p); }
    virtual bool Remove(const char* p) {
        const DWORD a = GetFileAttributesA(p);
        if (a != 0xFFFFFFFFu && (a & FILE_ATTRIBUTE_READONLY) != 0u) SetFileAttributesA(p, a & ~FILE_ATTRIBUTE_READONLY);
        return DeleteFileA(p) != 0;
    }
    virtual bool MakeDir(const char* p) { return IsDir(p) || CreateDirectoryA(p, NULL) != 0 || IsDir(p); }
    virtual bool RemoveDir(const char* p) { return RemoveDirectoryA(p) != 0; }
    virtual bool Mounted(const char* path) {
        const char* colon = strchr(path, ':');
        char p[24];
        if (!colon || colon - path > 16) return false;
        _snprintf(p, sizeof(p) - 1u, "%.*s\\", static_cast<int>(colon - path) + 1, path);
        p[sizeof(p) - 1u] = '\0';
        AnyLinkInstaller_MountDrives();
        return IsDir(p);
    }
    virtual bool FreeKb(const char* root, unsigned long& kb) {
        char p[24];
        ULARGE_INTEGER avail, total, free;
        _snprintf(p, sizeof(p) - 1u, "%s\\", root);
        p[sizeof(p) - 1u] = '\0';
        if (!GetDiskFreeSpaceExA(p, &avail, &total, &free)) return false;
        const ULONGLONG k = avail.QuadPart / 1024u;
        kb = k > 0xFFFFFFFFull ? 0xFFFFFFFFul : static_cast<unsigned long>(k);
        return true;
    }
    virtual bool Sha256(const char* path, char hex[65]) {
        hex[0] = '\0';
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        br_sha256_context ctx;
        br_sha256_init(&ctx);
        unsigned char buf[16384], digest[32];
        for (size_t n; (n = fread(buf, 1u, sizeof(buf), f)) > 0u; ) br_sha256_update(&ctx, buf, n);
        const bool ok = !ferror(f);
        fclose(f);
        if (!ok) return false;
        br_sha256_out(&ctx, digest);
        for (int i = 0; i < 32; ++i) sprintf(hex + i * 2, "%02x", digest[i]);
        return true;
    }
};

// Progreso de una descarga dentro del total.
struct NetProgress { MsetProgress p; unsigned long base, span; int id; const char* name; };

void OnBytes(unsigned long long got, unsigned long long total, void* user) {
    const NetProgress* n = static_cast<const NetProgress*>(user);
    if (n && n->p.set && total) n->p.set(n->base + static_cast<unsigned long>(got * n->span / total), n->id, n->name, n->p.user);
}

class XboxNet : public SetNet {
public:
    NetProgress np;
    char err[256];
    XboxNet() { memset(&np, 0, sizeof(np)); err[0] = '\0'; }
    virtual int Get(const char* url, char* mem, size_t cap, size_t* len, const char* file, unsigned long maxBytes, char sha[65]) {
        FILE* f = NULL;
        err[0] = '\0';
        if (file && (f = fopen(file, "wb")) == NULL) { UiMsgSet(err, sizeof(err), MT_M_TEMP_CREATE); return 0; }
        bool ok = AnyLinkHttpsGet(url, mem, cap, len, f, maxBytes, sha, 65u, file ? OnBytes : NULL, &np, err, sizeof(err));
        if (f && fclose(f) != 0) { ok = false; UiMsgSet(err, sizeof(err), MT_M_TEMP_CLOSE); }
        if (ok) return 200;
        const int st = strncmp(err, "HTTP ", 5u) == 0 ? atoi(err + 5) : 0;
        if (st != 404) {
            char text[320];
            ManagerLog("[UPDATE] %s: %s", url, UiMsgLog(err, text, sizeof(text)));
        }
        return st == 200 ? 0 : st;
    }
};

// Ruta de set_rollback.h: sin la unidad si es la de AnyLink.
void Rel(const char* root, const char* full, char* out, size_t cap) {
    const size_t n = strlen(root);
    Copy(out, cap, _strnicmp(full, root, n) == 0 && full[n] == '\\' ? full + n : full);
}

void DriveOf(const char* path, char root[16]) {
    const char* colon = strchr(path, ':');
    if (!colon || colon - path > 13) { root[0] = '\0'; return; }
    memcpy(root, path, static_cast<size_t>(colon - path) + 1u);
    root[colon - path + 1] = '\0';
}

void DirOf(const char* path, char* out, size_t cap) {
    Copy(out, cap, path);
    char* cut = strrchr(out, '\\');
    if (cut) *cut = '\0';
}

bool Loaded(const char* name) {
    HANDLE h = NULL;
    return XexGetModuleHandle(name, &h) == 0 && h != NULL;
}

// Unidad cuyo \AnyLink\update tiene ese archivo.
bool FindRoot(const char* rel, char root[16]) {
    char p[kSetPathMax];
    for (int i = 0; i < kRootCount; ++i) {
        if (!Set_Join(kRoots[i], rel, p, sizeof(p))) continue;
        FILE* f = Set_Open(p);
        if (!f) continue;
        fclose(f);
        strcpy(root, kRoots[i]);
        return true;
    }
    return false;
}

void ScanDashes(int setting, DashList& l) {
    static const char* const kInis[] = { "Hdd1:\\launch.ini", "Usb0:\\launch.ini" };
    memset(&l, 0, sizeof(l));
    char* text = static_cast<char*>(malloc(16384u));
    if (!text) return;
    char dir[160];
    if (AnyLinkInstaller_ReadText("dashboard_path", dir, sizeof(dir)) && dir[0]) {
        char at[260];
        Install_ManagerPath(dir, at, sizeof(at));
        const int i = IsDir(at) ? Dash_Add(l, at, setting != DASH_AUTO ? setting : Dash_Classify(at), true) : -1;
        if (i >= 0) l.e[i].manual = true;
    }
    for (int i = 0; i < 2; ++i) {
        if (FileTxn_ReadText(kInis[i], text, 16384u) == TXN_READ_OK) Dash_ScanIni(text, l);
    }
    free(text);
    for (int r = 0; r < kRootCount; ++r) {
        for (int i = 0; i < kDashFolderCount; ++i) {
            _snprintf(dir, sizeof(dir) - 1u, "%s\\%s", kRoots[r], kDashFolders[i].dir);
            dir[sizeof(dir) - 1u] = '\0';
            if (IsDir(dir)) Dash_Add(l, dir, kDashFolders[i].kind, false);
        }
    }
}

// Carpetas GameData y, dentro, las que Aurora hizo para el Manager.
void AuroraDirs(const DashList& l, SetTarget& t) {
    for (int i = 0; i < l.count && t.gameDatas < 4; ++i) {
        char gd[200], pat[220];
        _snprintf(gd, sizeof(gd) - 1u, "%s\\Data\\GameData", l.e[i].dir);
        gd[sizeof(gd) - 1u] = '\0';
        if (!Dash_LookInside(l.e[i]) || strlen(gd) >= 140u || !IsDir(gd)) continue;
        strcpy(t.gameData[t.gameDatas++], gd);
        _snprintf(pat, sizeof(pat) - 1u, "%s\\FFFF3601_*", gd);
        pat[sizeof(pat) - 1u] = '\0';
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0u || !Dash_IsOurTitleDir(fd.cFileName) || t.auroras >= 8) continue;
            if (strlen(gd) + strlen(fd.cFileName) + 2u > sizeof(t.aurora[0])) continue;
            sprintf(t.aurora[t.auroras++], "%s\\%s", gd, fd.cFileName);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
}

// dongle.ini puede usar como firmware propio un archivo del paquete: ese no se toca.
void KeepDongleFw(SetTarget& t) {
    char path[kSetPathMax], line[320];
    static const char* const kWhere[] = { SET_APPS "\\dongle.ini", SET_APPS "\\firmware\\dongle.ini" };
    for (int i = 0; i < 2; ++i) {
        FILE* f = Set_Join(t.root, kWhere[i], path, sizeof(path)) ? fopen(path, "rb") : NULL;
        while (f && fgets(line, sizeof(line), f)) {
            char* v = strpbrk(line, "#;");
            if (v) *v = '\0';
            v = strchr(line, '=');
            if (!v || (!LaunchIni_ContainsNoCase(line, "firmware") && !LaunchIni_ContainsNoCase(line, "config"))) continue;
            ++v;
            for (char* p = v; *p; ++p) if (*p == '\\' || *p == '/') v = p + 1;
            v += strspn(v, " \t\"'");
            v[strcspn(v, "\"'\r\n\t ")] = '\0';
            if (v[0] && strlen(v) < sizeof(t.keepFw[0]) && t.keepFws < 16) strcpy(t.keepFw[t.keepFws++], v);
        }
        if (f) fclose(f);
    }
}

void BaseUrl(int channel, int source, const char* tag, char* out, size_t cap) {
    if (source == MSET_LATEST) Copy(out, cap, RELEASES "/latest/download/");
    else {
        _snprintf(out, cap - 1u, RELEASES "/download/%s%s/", source == MSET_OWN ? "v" : "",
                  source == MSET_OWN ? ANYLINK_RELEASE_VERSION_STR : tag);
        out[cap - 1u] = '\0';
    }
    (void)channel;
}

int RelMsg(RelResult r) {
    switch (r) {
        case REL_NO_MANIFEST: return MT_M_SET_NO_LIST;
        case REL_BAD_SIG:     return MT_M_SET_BAD_SIG;
        case REL_BAD_FILE:    return MT_M_SET_SOURCE;
        case REL_WRITE:       return MT_M_SET_WRITE;
        case REL_HACK:        return MT_M_UPD_NO_VARIANT;
        case REL_MEMORY:      return MT_M_UPD_INTERNAL;
        default:              return MT_M_SET_BAD_LIST;
    }
}

void RelError(RelResult r, const SetRelease& rel, const XboxNet& net, char* msg, size_t cap) {
    ManagerLog("[UPDATE] release %s: error=%d en %s firma=%d", rel.base, static_cast<int>(r), rel.failed, rel.sig);
    if (r == REL_NET) UiMsgSet(msg, cap, MT_M_DOWNLOAD_OF, rel.failed, net.err[0] ? net.err : "?");
    else UiMsgSet(msg, cap, RelMsg(r), rel.failed);
}

// La release de esa fuente. Con el canal de pruebas "la ultima" es el tag mas alto.
RelResult Fetch(XboxNet& net, int channel, int source, const char* tag, SetRelease& rel) {
    char base[200], best[40];
    if (source == MSET_LATEST && channel == UPD_CHANNEL_TEST) {
        ReleaseTags tags;
        char unused[320];
        if (ManagerSet_ListTags(channel, tags, unused, sizeof(unused))) {
            const int i = ReleaseTags_Best(tags, channel);
            if (i >= 0) { strcpy(best, tags.tag[i]); tag = best; source = MSET_TAG; }
        }
    }
    BaseUrl(channel, source, tag, base, sizeof(base));
    const RelResult r = Rel_Fetch(net, base, rel);
    if (r == REL_OK) {
        ManagerLog("[UPDATE] release %s: v%s build=%s firma=%s", base, rel.m.version, rel.m.build,
                   rel.sig == SIG_GOOD ? "correcta" : rel.sig == SIG_ABSENT ? "no lleva" : "sin clave con que comprobarla");
    }
    return r;
}

void FromInfo(const MsetInfo& in, const SetWork& w, SetPlan& plan) {
    // Lo que se guarda en la copia es lo que habia, no lo que hay en marcha.
    const bool rec = w.before.version[0] != '\0';
    if (!in.plugin[0]) return;
    Copy(plan.fromVersion, sizeof(plan.fromVersion), rec ? w.before.version : in.version);
    Copy(plan.fromBuild, sizeof(plan.fromBuild), rec ? w.before.build : in.build);
    Copy(plan.fromVariant, sizeof(plan.fromVariant), Hack_VariantKey(in.pluginHack));
}

struct StepUser { MsetProgress p; const char* version; };
void OnStep(int done, int total, void* user) {
    const StepUser* s = static_cast<const StepUser*>(user);
    if (s->p.set && total > 0) s->p.set(62ul + 37ul * static_cast<unsigned long>(done) / static_cast<unsigned long>(total),
                                        MT_M_SET_APPLYING, s->version, s->p.user);
}

int ResultMsg(SetResult r, const SetPlan& plan, const char* version, char* msg, size_t cap) {
    ManagerLog("[UPDATE] instalar v%s build=%s: resultado=%d %s copia=%s", version, plan.build, static_cast<int>(r),
               plan.failed, plan.backup);
    const char* what = plan.failed[0] ? plan.failed : plan.root;
    switch (r) {
        case SETR_OK:              UiMsgSet(msg, cap, MT_M_SET_DONE, version); return MSET_DONE;
        case SETR_NOTHING:         UiMsgSet(msg, cap, MT_M_UPD_LATEST, version); return MSET_SAME;
        case SETR_SOURCE:          UiMsgSet(msg, cap, MT_M_SET_SOURCE, what); break;
        case SETR_SPACE:           UiMsgSet(msg, cap, MT_M_SET_SPACE, plan.root); break;
        case SETR_BACKUP:
        case SETR_STAGE:           UiMsgSet(msg, cap, MT_M_SET_WRITE, what); break;
        case SETR_ROLLED_BACK:     UiMsgSet(msg, cap, MT_M_SET_UNDONE, what); break;
        default:                   UiMsgSet(msg, cap, MT_M_SET_BROKEN, what); break;
    }
    return MSET_FAILED;
}

void LogDeleted(const SetBuilder& b, const char* root) {
    char p[kSetPathMax];
    for (int i = 0; i < b.count; ++i) {
        const SetItem& it = b.item[i];
        if (it.kind != SK_DELETE || !it.change || !Set_Join(root, it.path, p, sizeof(p))) continue;
        ManagerLog("[UPDATE] sobraba: %s %s", p, IsFile(p) ? "(sigue ahi)" : "borrado; esta en la copia");
    }
}

// Copia temporal del Manager en marcha, al lado, para que pueda sustituirse al original.
bool StageSelf(XboxFs& fs, const char* self, char* staged, size_t cap, char sha[65]) {
    char dir[260], got[65];
    DirOf(self, dir, sizeof(dir));
    _snprintf(staged, cap - 1u, "%s\\" STAGED_MANAGER, dir);
    staged[cap - 1u] = '\0';
    if (_stricmp(self, staged) == 0) return fs.Sha256(self, sha);
    fs.Remove(staged);
    return fs.Sha256(self, sha) && fs.Copy(self, staged) && fs.Sha256(staged, got) && strcmp(sha, got) == 0;
}

// --- origen local -----------------------------------------------------------

struct LocalCtx { XboxFs* fs; const SetTarget* t; SetWork* w; int role; int files; };

bool AddLocal(LocalCtx& c, const char* src, const char* name) {
    char sha[65];
    FileDigest d;
    if (!c.fs->Digest(src, d) || !c.fs->Sha256(src, sha)) return Work_Fail(*c.w, name);
    const int was = c.w->now.count;
    if (d.size == 0ul) return true;
    // Repetido (firmware\ y firmware\wifi): vale el primero.
    char path[160];
    if (!Set_PackPath(c.role, name, path)) return true;
    for (int i = 0; i < was; ++i) if (Set_SameText(c.w->now.file[i].path, path)) return true;
    ++c.files;
    return Work_AddFile(*c.fs, *c.t, *c.w, c.role, name, src, sha, d.size, false);
}

bool AddLocalDir(LocalCtx& c, const char* dir, const char* prefix, int depth) {
    char pat[300], src[300], name[96];
    _snprintf(pat, sizeof(pat) - 1u, "%s\\*", dir);
    pat[sizeof(pat) - 1u] = '\0';
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return true;
    bool ok = true;
    do {
        if (fd.cFileName[0] == '.' || strlen(prefix) + strlen(fd.cFileName) + 2u > sizeof(name)) continue;
        _snprintf(src, sizeof(src) - 1u, "%s\\%s", dir, fd.cFileName);
        src[sizeof(src) - 1u] = '\0';
        sprintf(name, "%s%s", prefix, fd.cFileName);
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0u) ok = AddLocal(c, src, name);
        else if (depth > 0) { strcat(name, "/"); ok = AddLocalDir(c, src, name, depth - 1); }
    } while (ok && FindNextFileA(h, &fd));
    FindClose(h);
    return ok;
}

RelResult LocalSet(XboxFs& fs, const MsetInfo& in, const MsetInstall& rq, const SetTarget& t, SetWork& w) {
    char sha[65], dir[260], p[300];
    FileDigest d;
    strcpy(w.now.version, ANYLINK_RELEASE_VERSION_STR);
    Copy(w.now.build, sizeof(w.now.build), ANYLINK_BUILD_ID);
    strcpy(w.now.variant, Hack_VariantKey(t.hack));
    if (!fs.Digest(rq.localXex, d) || !fs.Sha256(rq.localXex, sha) ||
        !Work_AddXex(w, t, UR_PLUGIN, rq.localXex, sha, d.size, false)) return REL_BAD_FILE;
    if (!fs.Digest(in.self, d) || !fs.Sha256(in.self, sha) ||
        !Work_AddXex(w, t, UR_MANAGER, in.self, sha, d.size, false)) return REL_BAD_FILE;
    LocalCtx c = { &fs, &t, &w, UR_FIRMWARE, 0 };
    if (rq.localFw[0]) {
        if (!AddLocalDir(c, rq.localFw, "", 0)) return REL_BAD_FILE;
        _snprintf(p, sizeof(p) - 1u, "%s\\wifi", rq.localFw);
        p[sizeof(p) - 1u] = '\0';
        if (!AddLocalDir(c, p, "", 0)) return REL_BAD_FILE;
    }
    if (c.files == 0) w.missing |= 1 << UR_FIRMWARE;
    // Al lado del Manager (tienda de Omni 360) o en la estructura Apps\ del .zip.
    DirOf(in.self, dir, sizeof(dir));
    static const char* const kAssets[] = { "aurora_assets\\GCFFFF3601.asset", "aurora_assets\\BKFFFF3601.asset",
        "aurora_assets\\GLFFFF3601.asset", "nxeart", "xw.presets", "pads.db", "aurora_assets\\SSFFFF3601.asset" };
    c.role = UR_ASSETS;
    c.files = 0;
    int needed = 0;                                  // las capturas son opcionales: no cuentan
    for (int i = 0; i < 7; ++i) {
        if (i == 6) needed = c.files;
        const char* leaf = strrchr(kAssets[i], '\\');
        leaf = leaf ? leaf + 1 : kAssets[i];
        const char* const kFrom[2] = { "", "..\\AnyLink 360\\" };
        for (int k = 0; k < 2; ++k) {
            // FATX no resuelve "..": se quita a mano.
            char up[260];
            DirOf(dir, up, sizeof(up));
            _snprintf(p, sizeof(p) - 1u, "%s\\%s%s", k ? up : dir, k ? kFrom[1] + 3 : "", kAssets[i]);
            p[sizeof(p) - 1u] = '\0';
            if (IsFile(p)) { if (!AddLocal(c, p, leaf)) return REL_BAD_FILE; break; }
        }
    }
    if (needed < 5) w.missing |= 1 << UR_ASSETS;
    c.role = UR_LICENSES;
    c.files = 0;
    _snprintf(p, sizeof(p) - 1u, "%s\\licenses", dir);
    p[sizeof(p) - 1u] = '\0';
    if (!IsDir(p)) {
        char up[260];
        DirOf(dir, up, sizeof(up));
        _snprintf(p, sizeof(p) - 1u, "%s\\AnyLink 360", up);
        p[sizeof(p) - 1u] = '\0';
        strncat(p, "\\licenses", sizeof(p) - strlen(p) - 1u);
        p[sizeof(p) - 1u] = '\0';
    }
    if (!AddLocalDir(c, p, "", 1)) return REL_BAD_FILE;
    if (c.files == 0) w.missing |= 1 << UR_LICENSES;
    for (int r = UR_FIRMWARE; r < UR_COUNT; ++r) {
        if ((w.missing & (1 << r)) == 0) memset(w.now.pack[r], '0', 64u);     // entero, pero no de un paquete
    }
    return REL_OK;
}

bool WriteResult(XboxFs& fs, const char* root, const char* msg, bool ok) {
    // El mensaje de ui_msg.h lleva \1 \2 \3: en una linea cabe igual.
    char path[kSetPathMax], text[420];
    if (strlen(msg) > 280u || strpbrk(msg, "\r\n")) return false;
    const int n = sprintf(text, "ok=%d\r\nmsg=%s\r\nend=1\r\n", ok ? 1 : 0, msg);
    return Set_Join(root, SET_RESULT, path, sizeof(path)) && FileTxn_WriteConfig(fs, path, text, static_cast<size_t>(n));
}

void DropJob(XboxFs& fs, const char* root) {
    char p[kSetPathMax];
    if (Set_Join(root, SET_JOB, p, sizeof(p))) Set_Forget(fs, p);
}

// Manager que hay que sustituir es el que esta abierto y cambia.
bool ReplacesSelf(XboxFs& fs, const SetBuilder& b, const char* root, const char* self) {
    char p[kSetPathMax], sha[65];
    for (int i = 0; i < b.count; ++i) {
        if (b.item[i].kind == SK_MANAGER && Set_Join(root, b.item[i].path, p, sizeof(p)) && _stricmp(p, self) == 0) {
            return !fs.Sha256(self, sha) || strcmp(sha, b.item[i].sha) != 0;
        }
    }
    return false;
}

// Deja el trabajo escrito y devuelve en launch la copia que lo hara.
bool PrepareJob(XboxFs& fs, const MsetInfo& in, const char* op, const char* version, const char* build,
                const SetPlan& plan, const SetBuilder& b, char* launch, size_t launchCap) {
    SetJobInfo* j = new (std::nothrow) SetJobInfo;
    if (!j) return false;
    memset(j, 0, sizeof(*j));
    strcpy(j->op, op);
    j->tries = 1;
    Copy(j->manager, sizeof(j->manager), in.self);
    Copy(j->version, sizeof(j->version), version);
    Copy(j->build, sizeof(j->build), build);
    strcpy(j->fromVersion, plan.fromVersion);
    strcpy(j->fromBuild, plan.fromBuild);
    strcpy(j->fromVariant, plan.fromVariant);
    char dir[kSetPathMax];
    const bool ok = StageSelf(fs, in.self, j->staged, sizeof(j->staged), j->stagedSha) && strlen(j->staged) < launchCap &&
                    Set_Join(in.root, SET_JOB, dir, sizeof(dir)) && Set_MakeParents(fs, dir) &&
                    SetJob_Write(fs, in.root, *j, b);
    if (ok) strcpy(launch, j->staged);
    else { fs.Remove(j->staged); DropJob(fs, in.root); }
    delete j;
    return ok;
}

} // namespace

void ManagerSet_SignalText(unsigned int s, char* out, size_t cap) {
    static const struct { unsigned int bit; const char* text; } kText[] = {
        { HS_PLUGIN_RGH, "plugin RGH" }, { HS_PLUGIN_XE, "plugin XE" }, { HS_PLUGIN_PP, "plugin PP" },
        { HS_MODULE_PPLOADER, "pploader" }, { HS_MODULE_XEUNSHACKLE, "XeUnshackle" }, { HS_MODULE_DASHLAUNCH, "DashLaunch" },
        { HS_FILE_PPLOADER, "pploader.ini" }, { HS_FILE_XEUNSHACKLE, "XeUnshackle USB" },
        { HS_INI_HDD, "Hdd:\\launch.ini" }, { HS_INI_USB, "Usb:\\launch.ini" },
        { HS_DISK_RGH, "AnyLink RGH" }, { HS_DISK_XE, "AnyLink XE" }, { HS_DISK_PP, "AnyLink PP" }
    };
    size_t n = 0u;
    out[0] = '\0';
    for (size_t i = 0u; i < sizeof(kText) / sizeof(kText[0]); ++i) {
        if ((s & kText[i].bit) == 0u) continue;
        const size_t t = strlen(kText[i].text);
        if (n + t + 3u > cap) break;
        n += static_cast<size_t>(sprintf(out + n, "%s%s", n ? ", " : "", kText[i].text));
    }
    if (n == 0u && cap > 1u) strcpy(out, "-");
}

unsigned int ManagerSet_HackSignals(unsigned long variant) {
    unsigned int s = 0u;
    if (variant == ANYLINK_BUILD_VARIANT_RGH) s |= HS_PLUGIN_RGH;
    if (variant == ANYLINK_BUILD_VARIANT_XE) s |= HS_PLUGIN_XE;
    if (variant == ANYLINK_BUILD_VARIANT_PEERPRESSURE) s |= HS_PLUGIN_PP;
    if (Loaded("pploader.xex")) s |= HS_MODULE_PPLOADER;
    if (Loaded("XeUnshackle.xex")) s |= HS_MODULE_XEUNSHACKLE;
    if (Loaded("launch.xex")) s |= HS_MODULE_DASHLAUNCH;
    if (IsFile(kPpLoaderIniHdd) || IsFile(kPpLoaderIniUsb) || IsFile(kPpLoaderIniLegacy) ||
        IsFile("Hdd1:\\PeerPressure\\pploader.xex")) s |= HS_FILE_PPLOADER;
    if (IsFile("Usb0:\\XeUnshackle.xex") || IsDir("Usb0:\\BadUpdatePayload") || IsDir("Usb0:\\ABadAvatar")) s |= HS_FILE_XEUNSHACKLE;
    if (IsFile("Hdd1:\\launch.ini")) s |= HS_INI_HDD;
    if (IsFile("Usb0:\\launch.ini")) s |= HS_INI_USB;
    char path[260], ver[32], build[48];
    int hack = HACK_UNKNOWN;
    if (AnyLinkUpdate_FindPlugin(path, sizeof(path), (s & HS_FILE_PPLOADER) != 0u) &&
        AnyLinkUpdate_ReadMarkers(path, hack, ver, sizeof(ver), build, sizeof(build))) {
        if (hack == HACK_RGH) s |= HS_DISK_RGH;
        if (hack == HACK_ABADAVATAR) s |= HS_DISK_XE;
        if (hack == HACK_PEERPRESSURE) s |= HS_DISK_PP;
    }
    return s;
}

void ManagerSet_Scan(const char* activePath, unsigned long activeVariant, MsetInfo& o) {
    char value[40], build[48], ver[32];
    memset(&o, 0, sizeof(o));
    o.pluginHack = HACK_UNKNOWN;
    AnyLinkUpdate_GetManagerPath(o.self, sizeof(o.self));
    AnyLinkInstaller_ReadText("hack_type", value, sizeof(value));
    o.hackSetting = Hack_ParseSetting(value);
    AnyLinkInstaller_ReadText("update_channel", value, sizeof(value));
    o.channel = strcmp(value, "test") == 0 ? UPD_CHANNEL_TEST : UPD_CHANNEL_STABLE;
    AnyLinkInstaller_ReadText("dashboard", value, sizeof(value));
    o.dashSetting = Dash_ParseSetting(value);
    ScanDashes(o.dashSetting, o.dashes);
    o.dash = Dash_Primary(o.dashes, o.dashSetting);

    o.found = Hack_Detect(ManagerSet_HackSignals(activeVariant));
    o.choice = Hack_Choose(o.found, o.hackSetting);
    Install_ManagerPath(activePath ? activePath : "", o.plugin, sizeof(o.plugin));
    AnyLinkUpdate_NormalizePath(o.plugin, o.plugin, sizeof(o.plugin));
    const int likely = o.choice.kind != HACK_UNKNOWN ? o.choice.kind : o.found.kind;
    if (!IsFile(o.plugin) && !AnyLinkUpdate_FindPlugin(o.plugin, sizeof(o.plugin), likely == HACK_PEERPRESSURE)) o.plugin[0] = '\0';

    strcpy(o.version, ANYLINK_RELEASE_VERSION_STR);
    Copy(o.build, sizeof(o.build), ANYLINK_BUILD_ID);
    DriveOf(o.plugin[0] ? o.plugin : o.self, o.root);
    if (!o.root[0]) strcpy(o.root, "Hdd1:");
    bool same = false;
    if (o.plugin[0] && AnyLinkUpdate_ReadMarkers(o.plugin, o.pluginHack, ver, sizeof(ver), build, sizeof(build)) && ver[0]) {
        same = strcmp(build, ANYLINK_BUILD_ID) == 0;
        SemVer a, b;
        if (SemVer_Parse(ver, a) && SemVer_Parse(o.version, b)) {
            const int c = SemVer_Compare(a, b);
            if (c > 0 || (c == 0 && BuildId_Compare(build, o.build) > 0)) {
                strcpy(o.version, ver);
                strcpy(o.build, build);
            }
        }
    }
    SetRecord* r = new (std::nothrow) SetRecord;
    XboxFs fs;
    o.whole = same && r && SetRecord_Read(o.root, *r) && SetRecord_Whole(fs, o.root, *r, ANYLINK_RELEASE_VERSION_STR, ANYLINK_BUILD_ID);
    char name[kSetNameMax], now[48];
    // La copia se compara con lo que dice el registro; sin el, con el plugin.
    Copy(now, sizeof(now), r && r->build[0] ? r->build : o.build);
    if (Set_Previous(o.root, now, name)) Set_BackupValue(o.root, name, "version", o.backVersion, sizeof(o.backVersion));
    delete r;
}

bool ManagerSet_ListTags(int channel, ReleaseTags& tags, char* msg, size_t cap) {
    const size_t kMax = 512u * 1024u;
    char* text = static_cast<char*>(malloc(kMax + 1u));
    XboxNet net;
    char sha[65];
    size_t len = 0u;
    tags.count = 0;
    const int st = text ? net.Get(RELEASES ".atom", text, kMax, &len, NULL, static_cast<unsigned long>(kMax), sha) : 0;
    if (st == 200) {
        text[len] = '\0';
        ReleaseTags_Parse(text, tags);
        int n = 0;
        for (int i = 0; i < tags.count; ++i) {
            SemVer v;
            if (SemVer_Parse(tags.tag[i], v) && (!v.pre[0] || channel == UPD_CHANNEL_TEST)) {
                if (n != i) strcpy(tags.tag[n], tags.tag[i]);
                ++n;
            }
        }
        tags.count = n;
    }
    free(text);
    if (st != 200) UiMsgSet(msg, cap, MT_M_DOWNLOAD_OF, "releases.atom", net.err[0] ? net.err : "?");
    return st == 200;
}

bool ManagerSet_Check(const MsetInfo& in, int source, const char* tag, MsetOffer& o, char* msg, size_t cap) {
    memset(&o, 0, sizeof(o));
    SetRelease* rel = new (std::nothrow) SetRelease;
    SetRecord* rec = new (std::nothrow) SetRecord;
    XboxNet net;
    bool ok = false;
    if (rel && rec) {
        RelResult r = Fetch(net, in.channel, source, tag, *rel);
        if (r == REL_NO_MANIFEST && source != MSET_OWN) {
            char base[200];
            strcpy(base, rel->base);
            r = Rel_FetchOld(net, base, *rel);
        }
        if (r != REL_OK) RelError(r, *rel, net, msg, cap);
        else {
            ok = true;
            SetTarget* t = new (std::nothrow) SetTarget;
            Copy(o.version, sizeof(o.version), rel->m.version);
            Copy(o.build, sizeof(o.build), rel->m.build);
            o.old = rel->old;
            o.verdict = Update_Decide(in.version, in.build, o.version, o.build, rel->m.minVersion, in.channel);
            // Sin manifiesto no hay conjunto que ofrecer aunque el numero sea mayor.
            if (o.old && o.verdict == UPD_NEWER) o.verdict = UPD_INVALID;
            if (t) {
                memset(t, 0, sizeof(*t));
                t->hack = in.choice.kind;
                SetRecord_Read(in.root, *rec);
                o.kb = Rel_Size(*rel, *t, *rec) / 1024ul;
            }
            delete t;
            ManagerLog("[UPDATE] instalado v%s build=%s | ofrecido v%s build=%s canal=%d: veredicto=%d entero=%d", in.version,
                       in.build, o.version, o.build, in.channel, o.verdict, in.whole ? 1 : 0);
        }
    } else UiMsgSet(msg, cap, MT_M_UPD_INTERNAL);
    delete rel;
    delete rec;
    return ok;
}

int ManagerSet_Install(const MsetInfo& in, const MsetInstall& rq, MsetProgress p, char* msg, size_t cap,
                       char* launch, size_t launchCap, int* missing) {
    const DiskLock lock(true);
    XboxFs fs;
    XboxNet net;
    net.np.p = p;
    net.np.id = MT_M_SET_DOWNLOADING;
    if (missing) *missing = 0;
    launch[0] = '\0';
    int out = MSET_FAILED;
    SetRelease* rel = new (std::nothrow) SetRelease;
    SetWork* w = new (std::nothrow) SetWork;
    SetTarget* t = new (std::nothrow) SetTarget;
    if (!rel || !w || !t) {
        UiMsgSet(msg, cap, MT_M_UPD_INTERNAL);
    } else {
        memset(t, 0, sizeof(*t));
        memset(rel, 0, sizeof(*rel));
        strcpy(t->root, rq.root);
        t->hack = rq.hack;
        Rel(rq.root, rq.plugin, t->plugin, sizeof(t->plugin));
        char canonical[260];
        _snprintf(canonical, sizeof(canonical) - 1u, "%s" SET_MANAGER "\\default.xex", rq.root);
        canonical[sizeof(canonical) - 1u] = '\0';
        if (!rq.toCanonical) Rel(rq.root, in.self, t->manager[t->managers++], sizeof(t->manager[0]));
        if (_stricmp(canonical, in.self) != 0 || rq.toCanonical) {
            if (rq.toCanonical || IsFile(canonical)) Rel(rq.root, canonical, t->manager[t->managers++], sizeof(t->manager[0]));
        }
        AuroraDirs(in.dashes, *t);
        KeepDongleFw(*t);
        char tmp[kSetPathMax];
        // Lo que quedara a medias, primero.
        Set_Recover(fs, rq.root);
        DropJob(fs, rq.root);
        Work_DropDl(fs, rq.root);
        SetWork_Init(*w, *t);
        RelResult r = REL_OK;
        if (!Work_DlDir(fs, rq.root, tmp)) r = Rel_Fail(*rel, REL_WRITE, rq.root);
        if (r == REL_OK && rq.ini[0]) {
            Rel(rq.root, rq.ini, t->iniPath, sizeof(t->iniPath));
            _snprintf(t->iniSrc, sizeof(t->iniSrc) - 1u, "%s\\loader.ini", tmp);
            t->iniSrc[sizeof(t->iniSrc) - 1u] = '\0';
            if (!fs.Write(t->iniSrc, rq.iniText, strlen(rq.iniText))) r = Rel_Fail(*rel, REL_WRITE, t->iniSrc);
        }
        if (r == REL_OK && rq.source == MSET_LOCAL) {
            r = LocalSet(fs, in, rq, *t, *w);
            if (r != REL_OK) Rel_Fail(*rel, r, w->failed[0] ? w->failed : rq.localXex);
            if (missing) *missing = w->missing;
        } else if (r == REL_OK) {
            r = Fetch(net, in.channel, rq.source, rq.tag, *rel);
            if (r == REL_NO_MANIFEST && rq.source == MSET_TAG) {
                char base[200];
                strcpy(base, rel->base);
                r = Rel_FetchOld(net, base, *rel);
            }
            if (r == REL_OK && rq.expectBuild[0] && strcmp(rq.expectBuild, rel->m.build) != 0) r = Rel_Fail(*rel, REL_BAD_LIST, "build");
            if (r == REL_OK) {
                // Cada paso avanza la barra; el paquete de firmware es casi todo.
                struct Step {
                    static void Go(const char* name, void* user) {
                        XboxNet* n = static_cast<XboxNet*>(user);
                        n->np.name = name;
                        n->np.base = n->np.base ? n->np.base + n->np.span : 8ul;
                        n->np.span = strstr(name, "firmware") ? 24ul : 7ul;
                    }
                };
                const RelProgress rp = { Step::Go, &net };
                r = Rel_Download(net, fs, *rel, *t, *w, rp);
            }
        }
        if (r != REL_OK) RelError(r, *rel, net, msg, cap);
        else if (!Work_Finish(fs, *t, *w)) UiMsgSet(msg, cap, MT_M_SET_WRITE, w->failed);
        else {
            SetPlan plan;
            memset(&plan, 0, sizeof(plan));
            plan.item = w->b.item;
            plan.count = w->b.count;
            plan.root = rq.root;
            Copy(plan.build, sizeof(plan.build), w->now.build);
            FromInfo(in, *w, plan);
            if (ReplacesSelf(fs, w->b, rq.root, in.self)) {
                MsetInfo at = in;
                strcpy(at.root, rq.root);
                if (PrepareJob(fs, at, "install", w->now.version, w->now.build, plan, w->b, launch, launchCap)) {
                    UiMsgSet(msg, cap, MT_M_SET_RELAUNCH);
                    out = MSET_RELAUNCH;
                } else UiMsgSet(msg, cap, MT_M_SET_WRITE, STAGED_MANAGER);
            } else {
                StepUser su = { p, w->now.version };
                plan.progress = OnStep;
                plan.user = &su;
                out = ResultMsg(Set_Install(fs, plan), plan, w->now.version, msg, cap);
                if (out == MSET_DONE) { LogDeleted(w->b, rq.root); Work_DropTemps(fs, *t); }
            }
        }
        if (out != MSET_RELAUNCH) Work_DropDl(fs, rq.root);
        SetBuilder_Free(w->b);
    }
    delete rel;
    delete w;
    delete t;
    return out;
}

int ManagerSet_GoBack(const MsetInfo& in, char* msg, size_t cap, char* launch, size_t launchCap) {
    const DiskLock lock(true);
    XboxFs fs;
    launch[0] = '\0';
    Set_Recover(fs, in.root);
    SetRecord* r = new (std::nothrow) SetRecord;
    char now[48], name[kSetNameMax], version[32];
    if (!r) { UiMsgSet(msg, cap, MT_M_UPD_INTERNAL); return MSET_FAILED; }
    SetRecord_Read(in.root, *r);
    Copy(now, sizeof(now), r->build[0] ? r->build : in.build);
    delete r;
    if (!Set_Previous(in.root, now, name)) { UiMsgSet(msg, cap, MT_M_SET_NO_BACK); return MSET_FAILED; }
    Set_BackupValue(in.root, name, "version", version, sizeof(version));
    // Siempre desde la copia temporal: casi siempre cambia tambien el Manager.
    SetPlan plan;
    SetBuilder none;
    memset(&plan, 0, sizeof(plan));
    SetBuilder_Init(none);
    if (!PrepareJob(fs, in, "goback", version, now, plan, none, launch, launchCap)) {
        UiMsgSet(msg, cap, MT_M_SET_WRITE, STAGED_MANAGER);
        return MSET_FAILED;
    }
    UiMsgSet(msg, cap, MT_M_SET_RELAUNCH);
    return MSET_RELAUNCH;
}

bool ManagerSet_TryLock() { return InterlockedCompareExchange(&g_disk, 1, 0) == 0; }
void ManagerSet_Unlock() { InterlockedExchange(&g_disk, 0); }

bool ManagerSet_HasPending(const char* self) {
    char root[16], backup[kSetNameMax];
    if (FindRoot(SET_JOB, root) || FindRoot(SET_RESULT, root)) return true;
    for (int i = 0; i < kRootCount; ++i) {
        const SetState st = Set_ReadState(kRoots[i], backup, sizeof(backup));
        if (st != SET_NONE && st != SET_CLEAN) return true;
    }
    const char* leaf = strrchr(self, '\\');
    return leaf && _stricmp(leaf + 1, STAGED_MANAGER) == 0;
}

int ManagerSet_Resume(const char* self, MsetProgress p, char* msg, size_t cap, char* launch, size_t launchCap) {
    const DiskLock lock(true);
    XboxFs fs;
    char root[16], path[kSetPathMax], backup[kSetNameMax];
    launch[0] = msg[0] = '\0';
    // 1) Una instalacion cortada. El plugin tambien la deshace al arrancar: se le deja terminar.
    for (int i = 0; i < kRootCount; ++i) {
        if (Set_ReadState(kRoots[i], backup, sizeof(backup)) == SET_NONE) continue;
        for (int s = 0; s < 40 && Loaded("AnyLink360.xex"); ++s) {
            const SetState st = Set_ReadState(kRoots[i], backup, sizeof(backup));
            if (st != SET_APPLY && st != SET_ROLLBACK) break;
            Sleep(500);
        }
        const SetRecover rv = Set_Recover(fs, kRoots[i]);
        ManagerLog("[UPDATE] instalacion a medias en %s: %d", kRoots[i], static_cast<int>(rv));
        if (rv == SETV_RESTORED) UiMsgSet(msg, cap, MT_M_SET_UNDONE, "-");
        if (rv == SETV_BROKEN) { UiMsgSet(msg, cap, MT_M_SET_BROKEN, kRoots[i]); return MSET_FAILED; }
    }
    // 2) Un trabajo escrito.
    if (FindRoot(SET_JOB, root)) {
        SetJobInfo* j = new (std::nothrow) SetJobInfo;
        SetBuilder b;
        SetBuilder_Init(b);
        int out = MSET_FAILED;
        if (!j || !SetJob_Read(root, *j, b)) {
            DropJob(fs, root);
            UiMsgSet(msg, cap, MT_M_SET_JOB_FAIL);
        } else if (_stricmp(self, j->staged) != 0) {
            // Este es el Manager de siempre: la copia no llego a hacer su parte.
            char sha[65];
            if (j->tries < kJobTriesMax && strlen(j->staged) < launchCap && fs.Sha256(j->staged, sha) && strcmp(sha, j->stagedSha) == 0) {
                ++j->tries;
                if (SetJob_Write(fs, root, *j, b)) {
                    strcpy(launch, j->staged);
                    UiMsgSet(msg, cap, MT_M_SET_RELAUNCH);
                    out = MSET_RELAUNCH;
                }
            }
            if (out != MSET_RELAUNCH) {
                ManagerLog("[UPDATE] trabajo abandonado tras %d intentos", j->tries);
                DropJob(fs, root);
                fs.Remove(j->staged);
                Work_DropDl(fs, root);
                if (!msg[0]) UiMsgSet(msg, cap, MT_M_SET_JOB_FAIL);
            }
        } else {
            char done[320];
            if (strcmp(j->op, "goback") == 0) {
                if (p.set) p.set(50ul, MT_M_SET_APPLYING, j->version, p.user);
                int inis = 0;
                const RollbackResult rb = Set_GoBack(fs, root, j->build, inis);
                ManagerLog("[UPDATE] volver a v%s: %d", j->version, static_cast<int>(rb));
                if (inis != 0) {
                    ManagerLog("[UPDATE] ini de plugins cambiado despues de instalar:%s%s%s",
                               (inis & SETI_KEPT) ? " se conserva;" : "",
                               (inis & SETI_POINTED) ? " solo cambia la linea de AnyLink;" : "",
                               (inis & SETI_SAVED) ? " el del usuario queda como .bak y vuelve el de antes" : "");
                }
                if (rb == RB_OK) {
                    UiMsgSet(done, sizeof(done), (inis & SETI_SAVED) ? MT_M_SET_BACK_SAVED : (inis & SETI_KEPT) ? MT_M_SET_BACK_KEPT
                             : MT_M_SET_WENT_BACK, j->version);
                    out = MSET_DONE;
                } else UiMsgSet(done, sizeof(done), rb == RB_FAILED ? MT_M_SET_BROKEN : rb == RB_DRIVE ? MT_M_SET_NO_DRIVE
                                : MT_M_SET_NO_BACK, root);
            } else {
                SetPlan plan;
                memset(&plan, 0, sizeof(plan));
                plan.item = b.item;
                plan.count = b.count;
                plan.root = root;
                strcpy(plan.fromVersion, j->fromVersion);
                strcpy(plan.fromBuild, j->fromBuild);
                strcpy(plan.fromVariant, j->fromVariant);
                strcpy(plan.build, j->build);
                StepUser su = { p, j->version };
                plan.progress = OnStep;
                plan.user = &su;
                out = ResultMsg(Set_Install(fs, plan), plan, j->version, done, sizeof(done));
                if (out == MSET_DONE) LogDeleted(b, root);
            }
            Work_DropDl(fs, root);
            WriteResult(fs, root, done, out != MSET_FAILED);
            DropJob(fs, root);
            Copy(msg, cap, done);
            if (IsFile(j->manager) && strlen(j->manager) < launchCap) { strcpy(launch, j->manager); out = MSET_RELAUNCH; }
        }
        SetBuilder_Free(b);
        delete j;
        return out;
    }
    // 3) Ya esta hecho: se ensena y se quita la copia temporal.
    const char* leaf = strrchr(self, '\\');
    if (leaf && _stricmp(leaf + 1, STAGED_MANAGER) != 0) {
        char dir[260];
        DirOf(self, dir, sizeof(dir));
        _snprintf(path, sizeof(path) - 1u, "%s\\" STAGED_MANAGER, dir);
        path[sizeof(path) - 1u] = '\0';
        fs.Remove(path);
    }
    if (FindRoot(SET_RESULT, root) && Set_Join(root, SET_RESULT, path, sizeof(path))) {
        char ok[4], text[320];
        Set_Value(path, "ok", ok, sizeof(ok));
        if (Set_Value(path, "msg", text, sizeof(text))) Copy(msg, cap, text);
        Set_Forget(fs, path);
        return ok[0] == '1' ? MSET_DONE : MSET_FAILED;
    }
    return msg[0] ? MSET_FAILED : MSET_SAME;
}

void ManagerSet_DropTemps(const MsetInfo& in) {
    const DiskLock lock(true);
    XboxFs fs;
    SetTarget* t = new (std::nothrow) SetTarget;
    if (!t) return;
    memset(t, 0, sizeof(*t));
    strcpy(t->root, in.root);
    Rel(in.root, in.plugin, t->plugin, sizeof(t->plugin));
    AuroraDirs(in.dashes, *t);
    Work_DropTemps(fs, *t);
    delete t;
}

void ManagerSet_FindDashes(DashPaths& out) {
    char value[40];
    DashList l;
    memset(&out, 0, sizeof(out));
    AnyLinkInstaller_ReadText("dashboard", value, sizeof(value));
    ScanDashes(Dash_ParseSetting(value), l);
    for (int i = 0; i < l.count; ++i) {
        const int kind = l.e[i].kind;
        if (out.xex[kind][0]) continue;
        for (int n = 0; const char* exe = Dash_Exe(kind, n); ++n) {
            char path[200];
            _snprintf(path, sizeof(path) - 1u, "%s\\%s", l.e[i].dir, exe);
            path[sizeof(path) - 1u] = '\0';
            if (!IsFile(path)) continue;
            strcpy(out.xex[kind], path);
            break;
        }
    }
}

int ManagerSet_SyncDash() {
    const DiskLock lock(false);
    if (!lock.held) return 0;
    char root[16], value[40], src[300], dst[300];
    char self[260];
    static const char* const kNames[] = { "GCFFFF3601.asset", "BKFFFF3601.asset", "GLFFFF3601.asset", kDashShots };
    DashList dashes;
    int changed = 0;
    SetTarget* t = new (std::nothrow) SetTarget;
    if (!t) return 0;
    memset(t, 0, sizeof(*t));
    AnyLinkInstaller_ReadText("dashboard", value, sizeof(value));
    ScanDashes(Dash_ParseSetting(value), dashes);
    AuroraDirs(dashes, *t);
    AnyLinkUpdate_GetManagerPath(self, sizeof(self));
    DriveOf(self, root);
    char dir[260];
    DirOf(self, dir, sizeof(dir));
    XboxFs fs;
    for (int a = 0; a < 4 && t->auroras > 0; ++a) {
        FileDigest d;
        const char* const kFrom[2] = { dir, root };
        bool have = false;
        for (int k = 0; k < 2 && !have; ++k) {
            _snprintf(src, sizeof(src) - 1u, "%s%s\\aurora_assets\\%s", kFrom[k], k ? SET_MANAGER : "", kNames[a]);
            src[sizeof(src) - 1u] = '\0';
            have = IsFile(src) && fs.Digest(src, d) && d.size > 2048ul;
        }
        for (int i = 0; have && i < t->auroras; ++i) {
            _snprintf(dst, sizeof(dst) - 1u, "%s\\%s", t->aurora[i], kNames[a]);
            dst[sizeof(dst) - 1u] = '\0';
            // Por contenido: las portadas de todas las versiones miden lo mismo.
            if (FileTxn_SameDigest(fs, dst, d)) continue;
            // Las capturas que ya haya pueden ser del usuario; cambiar las nuestras es cosa del instalador.
            FileDigest old;
            if (kNames[a] == kDashShots && fs.Exists(dst) && (!fs.Digest(dst, old) || old.size > kDashNoShots)) continue;
            if (FileTxn_Replace(fs, src, dst, false) == TXN_OK) ++changed;
        }
    }
    ManagerLog("[DASH] dashboards=%d carpetas del Manager en Aurora=%d imagenes cambiadas=%d", dashes.count, t->auroras, changed);
    delete t;
    return changed;
}

bool ManagerSet_WaitLink(unsigned long maxMs) {
    const DWORD start = GetTickCount();
    DWORD upSince = 0u;
    while (GetTickCount() - start < maxMs) {
        XNADDR a;
        const bool up = XNetGetEthernetLinkStatus() != 0 &&
                        (XNetGetTitleXnAddr(&a) & (XNET_GET_XNADDR_DHCP | XNET_GET_XNADDR_STATIC | XNET_GET_XNADDR_ETHERNET)) != 0u &&
                        a.ina.s_addr != 0u;
        const DWORD now = GetTickCount();
        if (!up) upSince = 0u;
        else if (upSince == 0u) upSince = now ? now : 1u;
        else if (now - upSince >= 5000u) return true;
        Sleep(250);
    }
    return false;
}
