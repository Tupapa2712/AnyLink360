// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _XBOX
#include <xtl.h>
#else
#include <windows.h>
#endif
#include <stdio.h>
#include <string.h>

#include "wifi_store.h"
#include "wifi_crypto.h"
#include "wifi_thread.h"
#include "../file_txn.h"
#include "../firmware_store.h"
#include "../logger.h"
#include "../sys_mem.h"

namespace {

static const u32 kReadBytes = 8192u;
static const u32 kRetryWriteMs = 10000u;
static const int kListMax = 24;

struct Store {
    CRITICAL_SECTION lock;
    char    appsDir[260];
    bool    enabled;
    WifiIni ini;
    bool    have;               // hay archivo, o algo que guardar
    bool    loaded;             // se miro al menos una vez
    bool    seen;               // la ultima lectura encontro el archivo
    bool    dirty;
    bool    fileError;
    u32     rev;                // cambia con cada edicion en memoria

    u8   command;               // WifiLinkCommand pendiente
    u8   cmdSsid[32];
    u8   cmdLen;

    WifiSelBoot boot;
    WifiSelector sel;
    bool attached;
    u8   fixed;
    u8   startedMask;           // drivers que arrancaron desde Attach
    bool switchFail, switchUser;

    u32  caps;                  // del driver en marcha; 0: ninguno
    AnyLinkWifiNet list[kListMax];
    int  listCount;
    u32  listGen;
    bool linked;
    AnyLinkWifiNet cur;         // la red conectada
    u8   akm;
    s8   rssi;
    u16  rate;
    u32  ip, connectMs, dhcpMs;
    u8   reason;
    u16  detail;
};

Store g_st;
volatile LONG g_ready = 0;
volatile LONG g_wantRead = 0;

struct Guard {
    Guard() { EnterCriticalSection(&g_st.lock); }
    ~Guard() { LeaveCriticalSection(&g_st.lock); }
};

bool Ready() { return InterlockedCompareExchange(&g_ready, 0, 0) != 0; }

void Command(u8 cmd, const u8* ssid, u8 len) {
    // Releer no tapa una orden de la pantalla.
    if (cmd == WIFI_LC_RELOAD && g_st.command != WIFI_LC_NONE) return;
    g_st.command = cmd;
    g_st.cmdLen = len;
    if (len != 0u) memcpy(g_st.cmdSsid, ssid, len);
}

void Edited() {
    g_st.dirty = true;
    g_st.have = true;
    ++g_st.rev;
}

// --- Archivo (solo TickPassive) ------------------------------------------------

bool PathFor(const char* dir, const char* name, char* out, size_t cap) {
    if (dir[0] == '\0') return false;
    _snprintf(out, cap, "%s\\%s", dir, name);
    out[cap - 1u] = '\0';
    return true;
}

// Un corte entre borrar y renombrar deja solo wifi.ini.new, ya comprobado.
void Recover(FileTxnFs& fs, const char* dir, char* buf) {
    char path[320], fresh[320];
    if (!PathFor(dir, "wifi.ini", path, sizeof(path)) || !PathFor(dir, "wifi.ini.new", fresh, sizeof(fresh))) return;
    FILE* f = fopen(fresh, "rb");
    if (!f) return;
    const u32 n = static_cast<u32>(fread(buf, 1u, kReadBytes, f));
    fclose(f);
    const bool whole = WifiIni_IsComplete(buf, n);
    Wifi_SecureZero(buf, kReadBytes);
    if (whole && !fs.Exists(path) && fs.Rename(fresh, path)) {
        LogInfo("[WIFI] wifi.ini recuperado de una escritura interrumpida.");
        return;
    }
    fs.Remove(fresh);           // sobra, y lleva claves
}

void ReadFile_(const char* dir) {
    static bool recovered = false;
    char* buf = static_cast<char*>(SysMem_Alloc(kReadBytes));
    WifiIni* fresh = static_cast<WifiIni*>(SysMem_Alloc(sizeof(WifiIni)));
    u32 rev;
    { Guard g; rev = g_st.rev; }
    if (buf && fresh) {
        FileTxnFs fs;
        if (!recovered) Recover(fs, dir, buf);
        recovered = recovered || dir[0] != '\0';
        char path[320];
        bool have = false;
        memset(fresh, 0, sizeof(*fresh));
        FILE* f = FwStore_FindFileInApps(dir, "wifi.ini", path, sizeof(path)) ? fopen(path, "rb") : NULL;
        if (f) {
            const u32 n = static_cast<u32>(fread(buf, 1u, kReadBytes, f));
            fclose(f);
            WifiIni_Parse(buf, n, fresh);
            if (n == kReadBytes) fresh->lossy = true;
            have = true;
        }
        Guard g;
        // Lo editado mientras tanto en la pantalla manda.
        if (rev == g_st.rev && !g_st.dirty) {
            if (g_st.loaded && (have != g_st.have || !WifiIni_Same(fresh, &g_st.ini))) Command(WIFI_LC_RELOAD, NULL, 0u);
            g_st.ini = *fresh;
            g_st.have = have;
        }
        g_st.loaded = true;
        g_st.seen = have;
    }
    if (buf) Wifi_SecureZero(buf, kReadBytes);
    if (fresh) Wifi_SecureZero(fresh, sizeof(*fresh));
    SysMem_Free(buf);
    SysMem_Free(fresh);
}

bool WriteFile_(const char* dir) {
    char* buf = static_cast<char*>(SysMem_Alloc(WIFI_INI_MAX_BYTES));
    if (!buf) return false;
    u32 rev, len;
    bool lossy, seen;
    {
        Guard g;
        rev = g_st.rev;
        lossy = g_st.ini.lossy;
        seen = g_st.seen;
        len = WifiIni_Serialize(&g_st.ini, buf, WIFI_INI_MAX_BYTES);
    }
    char path[320], bak[320];
    bool ok = len != 0u && (FwStore_FindFileInApps(dir, "wifi.ini", path, sizeof(path)) ||
                            PathFor(dir, "wifi.ini", path, sizeof(path)));
    if (ok) {
        FileTxnFs fs;
        // El archivo traia algo que no se entiende, o no se pudo leer y si estaba:
        // se guarda tal cual al lado.
        if ((lossy || !seen) && FileTxn_Sidecar(path, ".bak", bak, sizeof(bak)) && fs.Exists(path)) {
            ok = FileTxn_Replace(fs, path, bak, false) == TXN_OK;
            if (ok) LogInfo("[WIFI] wifi.ini traia algo que no se pudo leer: copia del original en wifi.ini.bak.");
        }
        ok = ok && FileTxn_WriteConfig(fs, path, buf, len);
    }
    Wifi_SecureZero(buf, WIFI_INI_MAX_BYTES);
    SysMem_Free(buf);
    if (!ok) return false;
    Guard g;
    g_st.ini.lossy = false;
    g_st.seen = true;
    if (rev == g_st.rev) g_st.dirty = false;
    return true;
}

// --- Enlace -------------------------------------------------------------------

bool Load(void*, WifiIni* out) {
    InterlockedExchange(&g_wantRead, 1);
    Guard g;
    *out = g_st.ini;
    return g_st.have;
}

u8 TakeCommand(void*, u8 ssid[32], u8* ssidLen, bool* paused) {
    Guard g;
    *paused = !g_st.enabled;
    const u8 cmd = g_st.command;
    if (cmd == WIFI_LC_NONE) return cmd;
    memcpy(ssid, g_st.cmdSsid, 32u);
    *ssidLen = g_st.cmdLen;
    g_st.command = WIFI_LC_NONE;
    return cmd;
}

void Describe(AnyLinkWifiNet* out, const WifiBss& b, u32 caps) {
    memset(out, 0, sizeof(*out));
    memcpy(out->ssid, b.ssid, b.ssidLen);
    out->ssidLen = b.ssidLen;
    out->bands = static_cast<u8>(b.band == WIFI_BAND_5G ? ANYLINK_WIFI_BAND_5G : ANYLINK_WIFI_BAND_2G);
    out->channel = b.channel;
    out->rssi = b.rssi;
    out->security = Wifi_NetSecurity(&b);
    WifiSecChoice c;
    Wifi_ChooseSecurity(&b, caps, WIFI_POLICY_AUTO, true, &c);
    if (c.sec == WIFI_SEC_OPEN || c.sec == WIFI_SEC_WPA2_PSK || c.sec == WIFI_SEC_WPA3_SAE) {
        out->flags |= ANYLINK_WIFI_NET_USABLE;
    } else {
        out->block = static_cast<u8>(c.sec);
    }
}

// Un nombre, una linea; la senal, la del punto de acceso que mejor se oye.
void Publish(const WifiCore* core) {
    g_st.listCount = 0;
    for (int i = 0; i < core->table.count; ++i) {
        const WifiBss& b = core->table.e[i];
        if (b.ssidLen == 0u) continue;
        AnyLinkWifiNet n;
        Describe(&n, b, core->drv.info.caps);
        int at = 0;
        while (at < g_st.listCount && (g_st.list[at].ssidLen != n.ssidLen ||
                                       memcmp(g_st.list[at].ssid, n.ssid, n.ssidLen) != 0)) ++at;
        if (at < g_st.listCount) {
            AnyLinkWifiNet& old = g_st.list[at];
            n.bands |= old.bands;
            if (old.rssi >= n.rssi) { old.bands = n.bands; continue; }
            // Mas fuerte: se vuelve a colocar.
            --g_st.listCount;
            memmove(&g_st.list[at], &g_st.list[at + 1], static_cast<size_t>(g_st.listCount - at) * sizeof(n));
        }
        at = g_st.listCount;
        while (at > 0 && g_st.list[at - 1].rssi < n.rssi) --at;
        if (at >= kListMax) continue;
        const int keep = g_st.listCount < kListMax ? g_st.listCount : kListMax - 1;
        memmove(&g_st.list[at + 1], &g_st.list[at], static_cast<size_t>(keep - at) * sizeof(n));
        g_st.list[at] = n;
        g_st.listCount = keep + 1;
    }
    ++g_st.listGen;
}

void Unlinked() {
    g_st.linked = false;
    g_st.ip = 0u;
    g_st.rate = 0u;
    g_st.akm = 0u;
}

void Event(void*, const WifiLinkEvent* e) {
    Guard g;
    g_st.caps = e->core->drv.info.caps;
    bool other = false;
    switch (e->type) {
        case WIFI_LE_SCAN:
            Unlinked();
            Publish(e->core);
            other = WifiSel_NoteScan(&g_st.sel, &g_st.boot, e->core->table.count);
            break;
        case WIFI_LE_JOINED:
            Describe(&g_st.cur, e->core->bss, g_st.caps);
            // De una red oculta, el nombre es el que se pidio.
            memcpy(g_st.cur.ssid, e->core->ssid, 32u);
            g_st.cur.ssidLen = e->core->ssidLen;
            g_st.linked = true;
            g_st.akm = e->core->akm;
            g_st.rssi = e->rssi;
            g_st.connectMs = e->connectMs;
            g_st.dhcpMs = 0u;
            g_st.ip = 0u;
            g_st.reason = 0u;
            g_st.detail = 0u;
            WifiSel_NoteJoin(&g_st.sel, &g_st.boot, true, false);
            break;
        case WIFI_LE_FAILED:
            Unlinked();
            g_st.reason = e->reason;
            g_st.detail = e->detail;
            other = WifiSel_NoteJoin(&g_st.sel, &g_st.boot, false, e->wrongKey);
            break;
        case WIFI_LE_LOST:
            Unlinked();
            g_st.reason = e->reason;
            g_st.detail = e->detail;
            break;
        case WIFI_LE_ADDRESS: {
            g_st.ip = e->ip;
            g_st.dhcpMs = e->dhcpMs;
            if (!g_st.attached || g_st.sel.current == WIFI_DRV_NONE) break;
            // Con direccion fija no hay espera que medir.
            WifiIniAdapter* a = WifiIni_Adapter(&g_st.ini, g_st.sel.vid, g_st.sel.pid, true);
            if (WifiSel_Remember(a, g_st.sel.current, g_st.connectMs, e->dhcpMs != 0u ? e->dhcpMs : 1u, e->rssi)) {
                Edited();
            }
            break;
        }
        case WIFI_LE_SIGNAL:
            g_st.rssi = e->rssi;
            break;
        default:
            break;
    }
    if (other) g_st.switchFail = true;
}

void DropAdapter(WifiIniAdapter* a) {
    const int at = static_cast<int>(a - g_st.ini.adapter);
    --g_st.ini.adapterCount;
    memmove(a, a + 1, static_cast<size_t>(g_st.ini.adapterCount - at) * sizeof(*a));
}

// El driver recordado no ha servido: el proximo arranque empieza por la tabla.
void ForgetDriver(u8 driver) {
    WifiIniAdapter* a = WifiIni_Adapter(&g_st.ini, g_st.sel.vid, g_st.sel.pid, false);
    if (!a || a->manual || a->driver != driver) return;
    DropAdapter(a);
    Edited();
}

void BeginSelection() {
    WifiSel_Begin(&g_st.sel, g_st.sel.vid, g_st.sel.pid,
                  WifiIni_Adapter(&g_st.ini, g_st.sel.vid, g_st.sel.pid, false));
    if (g_st.fixed != WIFI_DRV_NONE) {
        g_st.sel.order[0] = g_st.fixed;
        g_st.sel.count = 1;
    }
}

u8 Mask() {
    if (!g_st.attached) return 0u;
    return g_st.fixed != WIFI_DRV_NONE ? static_cast<u8>(1u << g_st.fixed) : WifiSel_Mask(g_st.sel.vid, g_st.sel.pid);
}

u32 Save(const AnyLinkWifiRequest* r) {
    if (r->ssidLen == 0u || r->ssidLen > 32u || r->passLen > 64u || r->policy >= WIFI_POLICY_COUNT) return ANYLINK_WIFI_R_BAD;
    WifiIniNet n;
    memset(&n, 0, sizeof(n));
    const int old = WifiIni_Find(&g_st.ini, r->ssid, r->ssidLen);
    if (old >= 0) n = g_st.ini.net[old];
    memcpy(n.ssid, r->ssid, r->ssidLen);
    n.ssidLen = r->ssidLen;
    n.hidden = r->hidden != 0u;
    n.policy = r->policy;
    n.manual = r->autoConnect == 0u;
    if (r->passMode != ANYLINK_WIFI_PASS_KEEP) {
        const bool set = r->passMode == ANYLINK_WIFI_PASS_SET;
        Wifi_SecureZero(n.pass, sizeof(n.pass));
        n.badPass = false;
        n.hasPass = set;
        n.passLen = set ? r->passLen : static_cast<u8>(0);
        if (set) memcpy(n.pass, r->pass, r->passLen);
    }
    u32 res = ANYLINK_WIFI_R_OK;
    if (n.hasPass && (n.passLen == 0u || (n.policy == WIFI_POLICY_WPA2 &&
                                          WifiPmk_Classify(n.pass, n.passLen) == WIFI_PASS_INVALID))) {
        res = ANYLINK_WIFI_R_BAD_KEY;
    } else if (!n.hasPass && n.policy != WIFI_POLICY_AUTO) {
        res = ANYLINK_WIFI_R_BAD_KEY;
    } else if (!WifiIni_Put(&g_st.ini, &n)) {
        res = ANYLINK_WIFI_R_FULL;
    } else {
        Edited();
        Command(WIFI_LC_JOIN, n.ssid, n.ssidLen);
    }
    Wifi_SecureZero(&n, sizeof(n));
    return res;
}

u32 SetDriver(u32 driver) {
    if (!g_st.attached) return ANYLINK_WIFI_R_NO_ADAPTER;
    const u8 d = static_cast<u8>(driver);
    if (driver != WIFI_DRV_NONE && (driver > 7u || (Mask() & (1u << d)) == 0u)) return ANYLINK_WIFI_R_BAD;
    if (d != WIFI_DRV_NONE && d != g_st.sel.current && WifiSel_Failed(&g_st.boot, g_st.sel.vid, g_st.sel.pid, d)) {
        return ANYLINK_WIFI_R_TRIED;
    }
    WifiIniAdapter* a = WifiIni_Adapter(&g_st.ini, g_st.sel.vid, g_st.sel.pid, true);
    a->manual = d != WIFI_DRV_NONE;
    if (d != WIFI_DRV_NONE && a->driver != d) {
        a->driver = d;
        a->connectMs = a->dhcpMs = 0u;
        a->rssi = 0;
    }
    if (a->driver == WIFI_DRV_NONE) DropAdapter(a);     // automatico y sin nada que recordar
    Edited();
    if (g_st.sel.current == WIFI_DRV_NONE || (d != WIFI_DRV_NONE && d != g_st.sel.current)) {
        g_st.switchUser = true;
    } else {                                            // sigue el mismo
        const WifiSelector was = g_st.sel;
        BeginSelection();
        g_st.sel.current = was.current;
        g_st.sel.worked = was.worked;
    }
    return ANYLINK_WIFI_R_OK;
}

} // namespace

void WifiStore_Init() {
    if (Ready()) return;
    memset(&g_st, 0, sizeof(g_st));
    InitializeCriticalSection(&g_st.lock);
    InterlockedExchange(&g_ready, 1);
}

void WifiStore_SetAppsDir(const char* dir) {
    if (!Ready()) return;
    Guard g;
    _snprintf(g_st.appsDir, sizeof(g_st.appsDir) - 1u, "%s", dir ? dir : "");
    g_st.appsDir[sizeof(g_st.appsDir) - 1u] = '\0';
    g_st.loaded = false;
}

void WifiStore_SetEnabled(bool on) {
    if (!Ready()) return;
    Guard g;
    g_st.enabled = on;
}

void WifiStore_TickPassive(u32 nowMs) {
    if (!Ready()) return;
    static u32 lastWrite = 0u;
    char dir[260];
    bool dirty, loaded, failed;
    {
        Guard g;
        memcpy(dir, g_st.appsDir, sizeof(dir));
        dirty = g_st.dirty;
        loaded = g_st.loaded;
        failed = g_st.fileError;
    }
    const bool want = InterlockedExchange(&g_wantRead, 0) != 0;
    if (want || (!loaded && WifiThread_WantsDriver())) ReadFile_(dir);
    if (!dirty || (failed && nowMs - lastWrite < kRetryWriteMs)) return;
    lastWrite = nowMs;
    const bool ok = WriteFile_(dir);
    if (ok) LogInfo("[WIFI] wifi.ini guardado.");
    else if (!failed) LogError("[WIFI] No se pudo guardar wifi.ini: mira si la unidad tiene sitio.");
    Guard g;
    g_st.fileError = !ok;
}

void WifiStore_FillLinkHost(WifiLinkHost* host, void (*log)(void* ctx, bool error, const char* line)) {
    host->ctx = NULL;
    host->load = Load;
    host->log = log;
    host->command = TakeCommand;
    host->event = Event;
}

void WifiStore_SetRate(u32 mbps) {
    Guard g;
    g_st.rate = g_st.linked ? static_cast<u16>(mbps) : static_cast<u16>(0);
}

void WifiStore_Attach(u16 vid, u16 pid, u8 fixed) {
    Guard g;
    g_st.sel.vid = vid;
    g_st.sel.pid = pid;
    g_st.fixed = fixed;
    BeginSelection();
    g_st.attached = true;
    g_st.startedMask = 0u;
    g_st.switchFail = g_st.switchUser = false;
    g_st.listCount = 0;
    ++g_st.listGen;
    g_st.reason = 0u;
    Unlinked();
}

void WifiStore_Detach() {
    Guard g;
    g_st.attached = false;
    g_st.caps = 0u;
    g_st.listCount = 0;
    ++g_st.listGen;
    Unlinked();
}

u8 WifiStore_NextDriver() {
    Guard g;
    return WifiSel_Next(&g_st.sel, &g_st.boot);
}

void WifiStore_DriverStarted() {
    Guard g;
    g_st.startedMask = static_cast<u8>(g_st.startedMask | (1u << g_st.sel.current));
}

bool WifiStore_DriverFailed() {
    Guard g;
    const u8 d = g_st.sel.current;
    Unlinked();
    if ((g_st.startedMask & (1u << d)) != 0u) return false;
    WifiSel_Fail(&g_st.sel, &g_st.boot);
    ForgetDriver(d);
    return true;
}

bool WifiStore_SwitchPending() {
    Guard g;
    return g_st.switchFail || g_st.switchUser;
}

void WifiStore_TakeSwitch() {
    Guard g;
    if (g_st.switchFail && !g_st.switchUser) {
        ForgetDriver(g_st.sel.current);
        WifiSel_Fail(&g_st.sel, &g_st.boot);
    }
    if (g_st.switchUser) BeginSelection();
    g_st.switchFail = g_st.switchUser = false;
    Unlinked();
}

bool WifiStore_Info(AnyLinkWifiInfo* out) {
    if (!Ready() || !out || out->cbSize < sizeof(*out)) return false;
    memset(out, 0, sizeof(*out));
    out->cbSize = sizeof(*out);
    Guard g;
    if (!g_st.loaded) InterlockedExchange(&g_wantRead, 1);
    out->running = WifiThread_WantsDriver() ? 1u : 0u;
    out->listGen = g_st.listGen;
    out->listCount = static_cast<u8>(g_st.listCount);
    out->savedCount = static_cast<u8>(g_st.ini.count);
    out->fileError = g_st.fileError ? 1u : 0u;
    out->wpa3 = (g_st.caps & WIFI_CAP_MFP) != 0u ? 1u : 0u;
    if (g_st.attached) {
        out->vid = g_st.sel.vid;
        out->pid = g_st.sel.pid;
        out->driver = g_st.sel.current;
        out->driverMask = Mask();
        out->driverManual = g_st.sel.manual ? 1u : 0u;
        for (u8 d = 1u; d < 8u; ++d) {
            if (WifiSel_Failed(&g_st.boot, g_st.sel.vid, g_st.sel.pid, d)) out->driverFailed |= static_cast<u8>(1u << d);
        }
    }
    out->reason = g_st.reason;
    out->detail = g_st.detail;
    if (!g_st.linked) return true;
    memcpy(out->ssid, g_st.cur.ssid, 32u);
    out->ssidLen = g_st.cur.ssidLen;
    out->bands = g_st.cur.bands;
    out->channel = g_st.cur.channel;
    out->security = g_st.cur.security;
    out->akm = g_st.akm;
    out->rssi = g_st.rssi;
    out->rateMbps = g_st.rate;
    out->ip = g_st.ip;
    out->connectMs = g_st.connectMs;
    out->dhcpMs = g_st.dhcpMs;
    return true;
}

u32 WifiStore_List(u32 kind, u32 index, AnyLinkWifiNet* out) {
    if (!Ready()) return 0u;
    Guard g;
    if (kind == ANYLINK_WIFI_LIST_SAVED) {
        if (!out || index >= static_cast<u32>(g_st.ini.count)) return static_cast<u32>(g_st.ini.count);
        const WifiIniNet& n = g_st.ini.net[index];
        memset(out, 0, sizeof(*out));
        for (int i = 0; i < g_st.listCount; ++i) {      // lo que se sabe de ella por la busqueda
            if (g_st.list[i].ssidLen == n.ssidLen && memcmp(g_st.list[i].ssid, n.ssid, n.ssidLen) == 0) *out = g_st.list[i];
        }
        memcpy(out->ssid, n.ssid, 32u);
        out->ssidLen = n.ssidLen;
        out->policy = n.policy;
        out->flags |= ANYLINK_WIFI_NET_SAVED;
        if (!n.manual) out->flags |= ANYLINK_WIFI_NET_AUTO;
        if (n.hidden) out->flags |= ANYLINK_WIFI_NET_HIDDEN;
        if (n.hasPass) out->flags |= ANYLINK_WIFI_NET_KEY;
    } else {
        if (kind != ANYLINK_WIFI_LIST_SEEN) return 0u;
        if (!out || index >= static_cast<u32>(g_st.listCount)) return static_cast<u32>(g_st.listCount);
        *out = g_st.list[index];
        const int at = WifiIni_Find(&g_st.ini, out->ssid, out->ssidLen);
        if (at >= 0) {
            out->flags |= ANYLINK_WIFI_NET_SAVED;
            out->policy = g_st.ini.net[at].policy;
            if (!g_st.ini.net[at].manual) out->flags |= ANYLINK_WIFI_NET_AUTO;
            if (g_st.ini.net[at].hasPass) out->flags |= ANYLINK_WIFI_NET_KEY;
        }
    }
    if (g_st.linked && out->ssidLen == g_st.cur.ssidLen && memcmp(out->ssid, g_st.cur.ssid, out->ssidLen) == 0) {
        out->flags |= ANYLINK_WIFI_NET_CURRENT;
        out->rssi = g_st.rssi;
    }
    return static_cast<u32>(kind == ANYLINK_WIFI_LIST_SAVED ? g_st.ini.count : g_st.listCount);
}

u32 WifiStore_Do(u32 op, u32 value, const AnyLinkWifiRequest* req) {
    if (!Ready()) return ANYLINK_WIFI_R_BAD;
    Guard g;
    // Editar antes de haber leido el archivo lo sustituiria por lo nuevo.
    if (op != ANYLINK_WIFI_DO_SCAN && !g_st.loaded) {
        InterlockedExchange(&g_wantRead, 1);
        return ANYLINK_WIFI_R_BUSY;
    }
    if (op == ANYLINK_WIFI_DO_SCAN) {
        if (g_st.caps == 0u) return ANYLINK_WIFI_R_NO_ADAPTER;
        Command(WIFI_LC_SCAN, NULL, 0u);
        return ANYLINK_WIFI_R_OK;
    }
    if (op == ANYLINK_WIFI_DO_DRIVER) return SetDriver(value);
    if (!req) return ANYLINK_WIFI_R_BAD;
    if (op == ANYLINK_WIFI_DO_SAVE) return Save(req);
    if (req->ssidLen == 0u || req->ssidLen > 32u) return ANYLINK_WIFI_R_BAD;
    const int at = WifiIni_Find(&g_st.ini, req->ssid, req->ssidLen);
    if (at < 0) return ANYLINK_WIFI_R_NOT_FOUND;
    switch (op) {
        case ANYLINK_WIFI_DO_FORGET:
            WifiIni_Forget(&g_st.ini, at);
            Edited();
            if (g_st.linked && g_st.cur.ssidLen == req->ssidLen && memcmp(g_st.cur.ssid, req->ssid, req->ssidLen) == 0) {
                Command(WIFI_LC_LEAVE, NULL, 0u);
            } else {
                Command(WIFI_LC_RELOAD, NULL, 0u);
            }
            return ANYLINK_WIFI_R_OK;
        case ANYLINK_WIFI_DO_JOIN:
            Command(WIFI_LC_JOIN, req->ssid, req->ssidLen);
            return ANYLINK_WIFI_R_OK;
        case ANYLINK_WIFI_DO_AUTO:
            g_st.ini.net[at].manual = value == 0u;
            Edited();
            Command(WIFI_LC_RELOAD, NULL, 0u);
            return ANYLINK_WIFI_R_OK;
        case ANYLINK_WIFI_DO_POLICY:
            if (value >= WIFI_POLICY_COUNT) return ANYLINK_WIFI_R_BAD;
            if (!g_st.ini.net[at].hasPass) return ANYLINK_WIFI_R_BAD_KEY;
            g_st.ini.net[at].policy = static_cast<u8>(value);
            Edited();
            Command(WIFI_LC_RELOAD, NULL, 0u);
            return ANYLINK_WIFI_R_OK;
        default:
            return ANYLINK_WIFI_R_BAD;
    }
}
