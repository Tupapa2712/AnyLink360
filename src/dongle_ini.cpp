// SPDX-License-Identifier: GPL-3.0-or-later
#include "dongle_ini.h"
#include "firmware_store.h"
#include "logger.h"
#include "sys_mem.h"
#include "bt_chipset_db.h"

#include <stdio.h>
#ifdef _XBOX
#include <xtl.h>
#endif
#include <stdlib.h>
#include <string.h>

namespace {

DongleIniProfile g_profiles[kDongleIniMaxProfiles];
int g_profileCount = 0;
volatile LONG g_cacheSeq = 0;

void ClearProfile(DongleIniProfile& p) {
    memset(&p, 0, sizeof(p));
    p.interfaceNumber = 0xFFu;
    p.altSetting = 0xFFu;
}

void Trim(char* s) {
    if (!s) return;
    char* start = s;
    while (*start == ' ' || *start == '\t') ++start;
    if (start != s) memmove(s, start, strlen(start) + 1u);
    size_t len = strlen(s);
    while (len > 0u && (s[len - 1u] == ' ' || s[len - 1u] == '\t' ||
                        s[len - 1u] == '\r' || s[len - 1u] == '\n')) {
        s[--len] = '\0';
    }
}

bool EqualsNoCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = *a++; char cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return *a == '\0' && *b == '\0';
}

u32 ParseQuirkToken(const char* tok) {
    if (!tok || !tok[0]) return 0u;
    if (EqualsNoCase(tok, "CSR_CLONE") || EqualsNoCase(tok, "CSR_FAKE_CLONE") ||
        EqualsNoCase(tok, "CSR_FAKE_CLONE")) return BT_QUIRK_CSR_FAKE_CLONE;
    if (EqualsNoCase(tok, "FIXUP_BUFFER") || EqualsNoCase(tok, "FIXUP_BUFFER_SIZE")) return BT_QUIRK_FIXUP_BUFFER_SIZE;
    if (EqualsNoCase(tok, "NO_SUSPEND")) return BT_QUIRK_NO_SUSPEND;
    if (EqualsNoCase(tok, "HCI_CMD_BULK_OUT") || EqualsNoCase(tok, "BULK_OUT_CMD")) return BT_QUIRK_HCI_CMD_BULK_OUT;
    if (EqualsNoCase(tok, "HCI_CMD_VENDOR_REQ") || EqualsNoCase(tok, "VENDOR_REQ_CMD")) return BT_QUIRK_HCI_CMD_VENDOR_REQ;
    if (EqualsNoCase(tok, "SLOW_CMD")) return BT_QUIRK_SLOW_CMD;
    if (EqualsNoCase(tok, "NO_SET_INTERFACE")) return BT_QUIRK_NO_SET_INTERFACE;
    if (EqualsNoCase(tok, "STANDARD_INQUIRY")) return BT_QUIRK_STANDARD_INQUIRY;
    if (EqualsNoCase(tok, "ACTIONS_ATS2851")) return BT_QUIRK_ACTIONS_ATS2851;
    if (EqualsNoCase(tok, "BARROT")) return BT_QUIRK_BARROT_CLONE;
    if (EqualsNoCase(tok, "DISABLE_BLE")) return BT_QUIRK_DISABLE_BLE;
    if (EqualsNoCase(tok, "NEEDS_FIRMWARE")) return BT_QUIRK_NEEDS_FIRMWARE_UPLOAD;
    return 0u;
}

u32 ParseQuirks(const char* value) {
    if (!value || !value[0]) return 0u;
    // Numero directo (hex o decimal).
    const char* p = value;
    if ((p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) ||
        (p[0] >= '0' && p[0] <= '9')) {
        char* endp = NULL;
        unsigned long v = strtoul(p, &endp, 0);
        if (endp && (*endp == '\0' || *endp == ' ' || *endp == '\t')) {
            return static_cast<u32>(v);
        }
    }
    u32 mask = 0u;
    char tmp[128];
    _snprintf(tmp, sizeof(tmp), "%s", value);
    tmp[sizeof(tmp) - 1] = '\0';
    char* p2 = tmp;
    while (*p2) {
        while (*p2 == '|' || *p2 == ',' || *p2 == ';' || *p2 == ' ' || *p2 == '\t') *p2++ = '\0';
        if (!*p2) break;
        char* tok = p2;
        while (*p2 && *p2 != '|' && *p2 != ',' && *p2 != ';' && *p2 != ' ' && *p2 != '\t') ++p2;
        if (*p2) *p2++ = '\0';
        mask |= ParseQuirkToken(tok);
    }
    return mask;
}

void FinalizeProfile(DongleIniProfile& cur) {
    if (!cur.vid || !cur.pid) {
        ClearProfile(cur);
        return;
    }
    // Seguridad: nunca aceptar Microsoft 0x045E via dongle.ini.
    if (cur.vid == 0x045Eu) {
        LogError("[DONGLE-INI] Entrada VID 0x045E rechazada por seguridad (%04X:%04X).",
                 static_cast<unsigned>(cur.vid), static_cast<unsigned>(cur.pid));
        ClearProfile(cur);
        return;
    }
    if (g_profileCount < kDongleIniMaxProfiles) {
        cur.valid = true;
        g_profiles[g_profileCount++] = cur;
    }
    ClearProfile(cur);
}

void ParseLine(char* line, DongleIniProfile& cur, bool& haveCur) {
    Trim(line);
    if (line[0] == '\0' || line[0] == '#' || line[0] == ';') return;
    if (line[0] == '[') {
        if (haveCur) FinalizeProfile(cur);
        ClearProfile(cur);
        haveCur = true;
        return;
    }
    char* eq = strchr(line, '=');
    if (!eq) return;
    *eq = '\0';
    char* key = line;
    char* val = eq + 1;
    Trim(key);
    Trim(val);
    if (!haveCur) haveCur = true;
    if (EqualsNoCase(key, "vid")) {
        cur.vid = static_cast<u16>(strtoul(val, NULL, 0));
    } else if (EqualsNoCase(key, "pid")) {
        cur.pid = static_cast<u16>(strtoul(val, NULL, 0));
    } else if (EqualsNoCase(key, "interface")) {
        cur.interfaceNumber = static_cast<u8>(strtoul(val, NULL, 0));
    } else if (EqualsNoCase(key, "alt_setting")) {
        cur.altSetting = static_cast<u8>(strtoul(val, NULL, 0));
    } else if (EqualsNoCase(key, "family")) {
        _snprintf(cur.family, sizeof(cur.family) - 1u, "%s", val);
        cur.family[sizeof(cur.family) - 1u] = '\0';
    } else if (EqualsNoCase(key, "firmware")) {
        _snprintf(cur.firmware, sizeof(cur.firmware) - 1u, "%s", val);
        cur.firmware[sizeof(cur.firmware) - 1u] = '\0';
    } else if (EqualsNoCase(key, "config")) {
        _snprintf(cur.config, sizeof(cur.config) - 1u, "%s", val);
        cur.config[sizeof(cur.config) - 1u] = '\0';
    } else if (EqualsNoCase(key, "quirks")) {
        cur.quirks = ParseQuirks(val);
    } else if (EqualsNoCase(key, "init_delay_ms")) {
        unsigned long v = strtoul(val, NULL, 0);
        if (v > 60000ul) v = 60000ul;
        cur.initDelayMs = static_cast<u16>(v);
    } else if (EqualsNoCase(key, "acl_mtu_override")) {
        unsigned long v = strtoul(val, NULL, 0);
        if (v > 2048ul) v = 2048ul;
        cur.aclMtuOverride = static_cast<u16>(v);
    }
}

} // namespace

void DongleIni_ResetCache() {
    InterlockedExchange(&g_cacheSeq, 0);
    memset(g_profiles, 0, sizeof(g_profiles));
    g_profileCount = 0;
}

bool DongleIni_Reload(const char* appsDir) {
    DongleIni_ResetCache();
    char path[320];
    if (!FwStore_FindFileInApps(appsDir, "dongle.ini", path, sizeof(path))) {
        InterlockedExchange(&g_cacheSeq, 1);
        return false;
    }
    FwFile f;
    if (!FwStore_Open(path, &f)) {
        InterlockedExchange(&g_cacheSeq, 1);
        return false;
    }
    const u32 kBuf = 4096u;
    char* const buf = static_cast<char*>(SysMem_Alloc(kBuf));
    if (!buf) {   // como si no hubiera dongle.ini: valen los adaptadores conocidos
        FwStore_Close(&f);
        LogError("[DONGLE-INI] Sin memoria para leer %s.", path);
        InterlockedExchange(&g_cacheSeq, 1);
        return false;
    }
    memset(buf, 0, kBuf);
    size_t n = FwStore_ReadAt(&f, 0u, reinterpret_cast<u8*>(buf), kBuf - 1u);
    FwStore_Close(&f);
    buf[n] = '\0';
    DongleIniProfile cur;
    ClearProfile(cur);
    bool haveCur = false;
    char* p = buf;
    while (*p) {
        char* nl = strchr(p, '\n');
        if (nl) *nl = '\0';
        ParseLine(p, cur, haveCur);
        if (!nl) break;
        p = nl + 1;
    }
    if (haveCur) FinalizeProfile(cur);
    SysMem_Free(buf);
    InterlockedExchange(&g_cacheSeq, 1);
    if (g_profileCount > 0) {
        LogInfo("[DONGLE-INI] Cargados %d perfil(es) desde %s.", g_profileCount, path);
    }
    return g_profileCount > 0;
}

bool DongleIni_IsKnownCached(u16 vid, u16 pid) {
    if (vid == 0x045Eu) return false;
    for (int i = 0; i < g_profileCount; ++i) {
        if (g_profiles[i].valid && g_profiles[i].vid == vid && g_profiles[i].pid == pid) return true;
    }
    return false;
}

bool DongleIni_FindCached(u16 vid, u16 pid, DongleIniProfile* out) {
    if (vid == 0x045Eu) return false;
    for (int i = 0; i < g_profileCount; ++i) {
        if (g_profiles[i].valid && g_profiles[i].vid == vid && g_profiles[i].pid == pid) {
            if (out) *out = g_profiles[i];
            return true;
        }
    }
    return false;
}

int DongleIni_Count() {
    return g_profileCount;
}

const DongleIniProfile* DongleIni_GetCached(int index) {
    if (index < 0 || index >= g_profileCount) return NULL;
    return &g_profiles[index];
}
