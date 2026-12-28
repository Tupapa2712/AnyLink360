// SPDX-License-Identifier: GPL-3.0-or-later
// Extra X12b: que cargador le toca a cada adaptador Bluetooth y carga del firmware
// MediaTek con un chip simulado (WMT por el endpoint 0) y los archivos del paquete.
#include <direct.h>
#include <set>
#include <stdio.h>
#include <string>
#include <string.h>
#include <vector>

#include "../../src/bt_chipset.h"
#include "../../src/usb_hci_core.h"
#include "../../src/wifi/usb_combo_owner.h"
#include "../../src/wifi/wifi_device_db.h"

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s\n", what); }
}
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

typedef std::vector<u8> Bytes;
static u32 G32(const u8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }

static Bytes ReadFileBytes(const char* path) {
    Bytes b;
    FILE* f = fopen(path, "rb");
    if (!f) return b;
    u8 tmp[4096];
    size_t n;
    while ((n = fread(tmp, 1, sizeof(tmp), f)) != 0) b.insert(b.end(), tmp, tmp + n);
    fclose(f);
    return b;
}

static void WriteFileBytes(const std::string& path, const Bytes& b) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    if (!b.empty()) fwrite(&b[0], 1, b.size(), f);
    fclose(f);
}

// --- Seleccion ----------------------------------------------------------------

static BtChipsetContext Id(u16 vid, u16 pid, u16 mfg) {
    BtChipsetContext c;
    memset(&c, 0, sizeof(c));
    c.vendorId = vid;
    c.productId = pid;
    c.manufacturerId = mfg;
    return c;
}

static const BtChipsetOps* Pick(u16 vid, u16 pid, u16 mfg) {
    const BtChipsetContext c = Id(vid, pid, mfg);
    return BtChipset_Select(&c, NULL);
}

// La seleccion de la 5.3, copiada de sus fuentes.
static const u16 kMtk53[][2] = {
    {0x0E8D,0x0608},{0x0E8D,0x7663},{0x0E8D,0x7668},{0x0E8D,0x7921},{0x0E8D,0x7922},{0x0E8D,0x0600},{0x0E8D,0x763F},
    {0x13D3,0x3560},{0x13D3,0x3563},{0x13D3,0x3564},{0x13D3,0x3567},{0x13D3,0x3568},{0x13D3,0x3578},{0x13D3,0x3583},
    {0x043E,0x310C},{0x043E,0x3109},{0x04CA,0x3801},{0x04CA,0x3802},{0x04CA,0x3804},{0x0489,0xE0C8},{0x0489,0xE0E0},
    {0x0489,0xE0F2},{0x0489,0xE0CD},{0x0489,0xE0D8},{0x0489,0xE0D9},{0x0489,0xE0E2},{0x0489,0xE0E4},{0x0489,0xE0F1},
    {0x0489,0xE0F5},{0x0489,0xE0F6},{0x0489,0xE102},{0x35F5,0x7922}
};
static const u16 kRtlVids[] = { 0x0BDA, 0x2357, 0x0B05, 0x2550, 0x2C4E, 0x37AD, 0x2B89, 0x6655, 0x7392 };

static bool IsRtlVid(u16 vid) {
    for (int i = 0; i < 9; ++i) if (kRtlVids[i] == vid) return true;
    return false;
}

static const BtChipsetOps* Pick53(u16 vid, u16 pid, u16 mfg) {
    if (mfg == 0x005D || IsRtlVid(vid)) return &kBtChipsetRealtek;
    if (mfg == 0x000F || vid == 0x0A5C) return &kBtChipsetBroadcom;
    if (mfg == 0x0002 || vid == 0x8087) return &kBtChipsetIntel;
    if (mfg == 0x0046) return &kBtChipsetMediatek;
    for (size_t i = 0; i < sizeof(kMtk53) / sizeof(kMtk53[0]); ++i)
        if (kMtk53[i][0] == vid && kMtk53[i][1] == pid) return &kBtChipsetMediatek;
    return &kBtChipsetGenericQuirks;
}

static void TestSelection() {
    // Todos los fabricantes USB contra las respuestas posibles del chip.
    static const u16 kMfg[] = { 0x0000, 0x0002, 0x000A, 0x000F, 0x0046, 0x005D, 0x03E0, 0xFFFF };
    int other = 0, mtk = 0, yielded = 0;
    for (u32 vid = 0; vid <= 0xFFFFu; ++vid) {
        for (int m = 0; m < 8; ++m) {
            const u16 pid = 0x0001;
            const BtChipsetOps* now = Pick((u16)vid, pid, kMfg[m]);
            if (now == Pick53((u16)vid, pid, kMfg[m])) continue;
            if (vid == 0x0E8D && now == &kBtChipsetMediatek) ++mtk;
            else if (IsRtlVid((u16)vid) && ((kMfg[m] == 0x000F && now == &kBtChipsetBroadcom) ||
                                            (kMfg[m] == 0x0046 && now == &kBtChipsetMediatek))) ++yielded;
            else ++other;
        }
    }
    ck(other == 0 && yielded == 18 && mtk > 0,
       "frente a la 5.3 solo cambian 0E8D y las marcas de Realtek cuyo chip dice ser Broadcom o MediaTek");
    int bad = 0;
    for (size_t i = 0; i < sizeof(kMtk53) / sizeof(kMtk53[0]); ++i)
        bad += Pick(kMtk53[i][0], kMtk53[i][1], 0) != &kBtChipsetMediatek;
    ck(bad == 0, "los MediaTek de la 5.3 siguen con su cargador");

    // Adaptadores que ya funcionaban, con lo que contesta su chip.
    static const struct { u16 vid, pid, mfg; const BtChipsetOps* ops; } kKnown[] = {
        { 0x0A12, 0x0001, 0x000A, &kBtChipsetGenericQuirks }, { 0x0A12, 0x0001, 0x0BDA, &kBtChipsetGenericQuirks },
        { 0x0BDA, 0x8771, 0x005D, &kBtChipsetRealtek }, { 0x2357, 0x0604, 0x005D, &kBtChipsetRealtek },
        { 0x37AD, 0x0600, 0x005D, &kBtChipsetRealtek }, { 0x2B89, 0x6275, 0x005D, &kBtChipsetRealtek },
        { 0x0BDA, 0xC820, 0x005D, &kBtChipsetRealtek }, { 0x7392, 0xC811, 0x005D, &kBtChipsetRealtek },
        { 0x0A5C, 0x21E8, 0x000F, &kBtChipsetBroadcom }, { 0x8087, 0x0AAA, 0x0002, &kBtChipsetIntel },
        { 0x33FA, 0x0010, 0x0A5C, &kBtChipsetGenericQuirks },
        { 0x33FA, 0x0012, 0x0A5C, &kBtChipsetGenericQuirks }, { 0x10D7, 0xB012, 0x03E0, &kBtChipsetGenericQuirks },
        // Marca desconocida: manda lo que diga el chip, y si no dice nada, generico.
        { 0x1234, 0x5678, 0x005D, &kBtChipsetRealtek }, { 0x1234, 0x5678, 0x000F, &kBtChipsetBroadcom },
        { 0x1234, 0x5678, 0x0046, &kBtChipsetMediatek }, { 0x1234, 0x5678, 0x0000, &kBtChipsetGenericQuirks }
    };
    for (size_t i = 0; i < sizeof(kKnown) / sizeof(kKnown[0]); ++i) {
        char what[64];
        sprintf(what, "%04X:%04X con fabricante %04X", kKnown[i].vid, kKnown[i].pid, kKnown[i].mfg);
        ck(Pick(kKnown[i].vid, kKnown[i].pid, kKnown[i].mfg) == kKnown[i].ops, what);
    }
    const BtChipsetContext c = Id(0x0E8D, 0x7961, 0);
    ck(BtChipset_Select(&c, "realtek") == &kBtChipsetRealtek, "dongle.ini manda sobre todo lo demas");

    ck(BtChipset_LoadsBeforeReset(0x0E8D, 0x7961, NULL) && BtChipset_LoadsBeforeReset(0x1234, 1, "mediatek") &&
       !BtChipset_LoadsBeforeReset(0x0E8D, 0x7961, "generic"), "carga antes del reset: solo MediaTek");
    int early = 0;
    for (size_t i = 0; i < 12; ++i) early += BtChipset_LoadsBeforeReset(kKnown[i].vid, kKnown[i].pid, NULL);
    ck(early == 0, "a los demas no se les manda nada antes de HCI_Reset");
}

// Un VID:PID no puede ser de dos cargadores, ni un combo del Wi-Fi quedar fuera.
static void TestTables() {
    std::set<u32> seen;
    int repeated = 0, wrong = 0, count = 0, ids = 0;
    const WifiDevice* t = Wifi_Table(&count);
    for (int i = 0; i < count; ++i) {
        repeated += !seen.insert(((u32)t[i].vid << 16) | t[i].pid).second;
        if (t[i].ifClass != 0xFF) continue;
        const bool isMtk = BtMediatek_IsUsbId(t[i].vid, t[i].pid);
        if (t[i].chip == WIFI_CHIP_MT7921) { ++ids; wrong += !isMtk; }
        else if (t[i].family != WIFI_FAM_MEDIATEK) wrong += isMtk;
        // Una interfaz FF/FF/FF es del Wi-Fi: el Bluetooth no puede quedarsela.
        u8 src = 0;
        wrong += HciUsb_MatchesInterface(t[i].vid, t[i].pid, 0xFF, 0xFF, 0xFF, 0, &src);
        wrong += !HciUsb_MatchesInterface(t[i].vid, t[i].pid, 0xE0, 0x01, 0x01, 0, &src);
    }
    ck(repeated == 0 && wrong == 0 && ids >= 5, "tabla Wi-Fi y cargadores Bluetooth sin repetir ni contradecirse");

    int both = 0, mtk = 0;
    for (u32 vid = 0; vid <= 0xFFFFu; ++vid) {
        for (u32 pid = 0; pid <= 0xFFFFu; ++pid) {
            if (vid != 0x0489 && vid != 0x04CA && vid != 0x13D3 && vid != 0x043E && vid != 0x2C7C && vid != 0x35F5 &&
                vid != 0x3574 && vid != 0x0846 && vid != 0x35BC) break;
            if (!BtMediatek_IsUsbId((u16)vid, (u16)pid)) continue;
            ++mtk;
            both += Pick((u16)vid, (u16)pid, 0) != &kBtChipsetMediatek;
        }
    }
    ck(mtk == 85 && both == 0, "85 identificadores de marca MediaTek, ninguno de otro cargador");
    printf("  identificadores MediaTek de marca: %d\n", mtk);
    static const u16 kNew[][2] = { {0x0E8D,0x7961}, {0x3574,0x6211}, {0x0846,0x9060}, {0x0846,0x9065}, {0x35BC,0x0107} };
    int ok = 0;
    for (int i = 0; i < 5; ++i) ok += BtMediatek_IsUsbId(kNew[i][0], kNew[i][1]) && Wifi_FindDevice(kNew[i][0], kNew[i][1]);
    ck(ok == 5, "los cinco MT7921AU tienen Wi-Fi y Bluetooth");
}

static void TestBroadcomInterfaces() {
    u8 src = 0;
    ck(HciUsb_MatchesInterface(0x0B05, 0x17CB, 0xFF, 0x01, 0x01, 0, &src) && src == HCI_USB_MATCH_ALLOWLIST,
       "marca conocida con HCI en FF/01/01");
    ck(!HciUsb_MatchesInterface(0x0B05, 0x17CB, 0xFF, 0xFF, 0xFF, 0, &src) &&
       !HciUsb_MatchesInterface(0x05AC, 0x8290, 0xFF, 0x01, 0x01, 0, &src) &&
       !HciUsb_MatchesInterface(0x1234, 0x5678, 0xFF, 0x01, 0x01, 0, &src), "otra interfaz, Apple u otra marca: no");
    // Configuracion con una interfaz FF/01/01, con y sin todos los endpoints.
    u8 cfg[] = { 9,2,39,0,1,1,0,0xE0,0, 9,4,0,0,3,0xFF,1,1,0, 7,5,0x81,3,16,0,1, 7,5,0x82,2,0,2,0, 7,5,0x02,2,0,2,0 };
    HciUsbIfInfo info;
    ck(HciUsb_ParseConfigDescriptor(cfg, sizeof(cfg), 0x413C, 0x8197, 0xFF, 0xFF, &info) && info.interfaceNumber == 0 &&
       HciUsb_ValidateAllowlistInterface(info, 0x413C, 0x8197), "se abre con sus tres endpoints");
    cfg[21] = 2;    // la entrada de interrupcion pasa a ser bulk
    ck(!HciUsb_ParseConfigDescriptor(cfg, sizeof(cfg), 0x413C, 0x8197, 0xFF, 0xFF, &info), "sin entrada de eventos no");
}

static void TestCsr() {
    ck(!BtChipset_IsCsrFake(0x000A, 6, 0x22BB, 0x22BB, 0x8891), "CSR8510 A10 original: nada cambia");
    ck(!BtChipset_IsCsrFake(0x000A, 4, 0x1899, 0x1899, 0x1915) && !BtChipset_IsCsrFake(0x000A, 3, 0x0C5C, 0x0C5C, 0x0100),
       "otros CSR originales");
    ck(BtChipset_IsCsrFake(0x000A, 6, 0x3120, 0x22BB, 0x8891), "revision que no coincide con la subversion");
    ck(BtChipset_IsCsrFake(0x000A, 6, 0x1899, 0x1899, 0x8891), "anuncia Bluetooth 4.0 con un chip de 2.1");
    ck(BtChipset_IsCsrFake(0x0BDA, 6, 0x22BB, 0x22BB, 0x8891), "otro fabricante");
    ck(BtChipset_IsCsrFake(0x000A, 3, 0x0C5C, 0x0C5C, 0x0134), "el de bcdDevice 0134");
}

// --- MediaTek -----------------------------------------------------------------

struct Chip {
    u32 oldId, devId, fwVer, flavor;
    bool rejectRegs, dropped, viaInterrupt, alreadyLoaded;
    int busy, latency, calls, dropAt, stallAt, polls;
    int refuseBlock;                // este bloque se contesta como "en curso"
    Bytes reply, got;
    std::vector<u32> sections;      // bytes recibidos de cada una
    int blocks, badFlags, wmt, hci;
    bool inSection, funcOn, epReset, whole, reset;
    Chip() : oldId(0), devId(0x7961), fwVer(0x1), flavor(0), rejectRegs(false), dropped(false), viaInterrupt(false),
             alreadyLoaded(false), busy(0), latency(1), calls(0), dropAt(-1), stallAt(-1), polls(0), refuseBlock(-1),
             blocks(0), badFlags(0), wmt(0), hci(0), inSection(false), funcOn(false), epReset(false), whole(false),
             reset(false) {}
    void Reply(u8 op, u8 flag, int status = -1) {
        reply.clear();
        const u8 n = status < 0 ? 5 : 7;
        const u8 head[7] = { 0xE4, n, 2, op, 1, 0, flag };
        reply.assign(head, head + 7);
        if (status >= 0) { reply.push_back((u8)(status >> 8)); reply.push_back((u8)status); }
        polls = latency;
    }
    void Command(const u8* p, u16 len) {
        ++wmt;
        if (len < 8 || p[0] != 0x6F || p[1] != 0xFC || p[2] != len - 3 || p[3] != 1 || p[5] + (p[6] << 8) != len - 7) {
            ++badFlags;
            return;
        }
        const u8 op = p[4], flag = p[7];
        const u8* data = p + 8;
        const u16 n = (u16)(len - 8);
        if (op == 0x01 && flag == 0) {
            if (busy > 0) { --busy; Reply(op, 1); return; }
            if (n != 53) ++badFlags;
            Reply(op, alreadyLoaded ? 2 : 0);
            inSection = false;
        } else if (op == 0x01) {
            if (flag == 1) { badFlags += inSection; inSection = true; sections.push_back(0); }
            else badFlags += !inSection;
            if (sections.empty()) sections.push_back(0);
            sections.back() += n;
            got.insert(got.end(), data, data + n);
            if (flag == 3) inSection = false;
            Reply(op, blocks++ == refuseBlock ? 1 : 2);
        } else if (op == 0x17) {
            Reply(op, alreadyLoaded ? 0 : 2);
        } else if (op == 0x07) {
            reset = true;
            Reply(op, 0);
        } else if (op == 0x06 && flag == 4) {
            Reply(op, 0, funcOn ? 0x0404 : 0x0000);
        } else if (op == 0x06) {
            if (flag == 0) funcOn = data[0] == 1;
            Reply(op, 0);
        } else ++badFlags;
    }
    bool Control(u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len) {
        const int n = calls++;
        if (dropAt >= 0 && n >= dropAt) { dropped = true; return false; }
        if (n == stallAt) return false;
        const u32 reg = ((u32)value << 16) | index;
        if (type == 0xC0 && req == 0x63) {
            if (rejectRegs) return false;
            const u32 v = reg == 0x80000008 ? oldId : reg == 0x70010200 ? devId : reg == 0x80021004 ? fwVer :
                          reg == 0x70010020 ? flavor : 0xDEADBEEF;
            for (int i = 0; i < 4; ++i) buf[i] = (u8)(v >> (8 * i));
            return len == 4;
        }
        if (type == 0x5E && req == 0x02) {
            epReset = reg == 0x74011890 && G32(buf) == 0x00010001 && !inSection;
            return true;
        }
        if (type == 0x20 && req == 0) { Command(buf, len); return true; }
        if (type == 0xC0 && req == 0x01 && value == 0x30) {
            memset(buf, 0, len);
            if (reply.empty() || viaInterrupt || polls-- > 0) return true;
            memcpy(buf, &reply[0], reply.size());
            reply.clear();
            return true;
        }
        ++badFlags;
        return false;
    }
};

static bool OnControl(void* u, u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len, u32) {
    return ((Chip*)u)->Control(type, req, value, index, buf, len);
}
static bool OnPop(void* u, u8 evt, u8* out, u16 cap) {
    Chip* c = (Chip*)u;
    if (!c->viaInterrupt || c->reply.empty() || evt != 0xE4) return false;
    memset(out, 0, cap);
    memcpy(out, &c->reply[0], c->reply.size());
    c->reply.clear();
    return true;
}
static u32 g_waited = 0;
static void OnDelay(void*, u32 ms) { g_waited += ms; }
static void OnDelayUs(void*, u32) {}
static bool OnHci(void* u, u16 op, const u8*, u8, u8* evt, u16, u16* len, u32) {
    Chip* c = (Chip*)u;
    ++c->hci;
    memset(evt, 0, 14);
    evt[0] = 0x0E; evt[1] = 12; evt[2] = 1; evt[3] = (u8)op; evt[4] = (u8)(op >> 8);
    evt[6] = 0x0C; evt[9] = 0x0C; evt[10] = 0x46; evt[12] = 0x61; evt[13] = 0x79;
    *len = 14;
    return c->funcOn;
}

static std::string g_apps = ".";
static bool Load(Chip* chip, BtChipsetContext* ctx, u16 vid = 0x0E8D, u16 pid = 0x7961, const char* forced = NULL) {
    *ctx = Id(vid, pid, 0);
    ctx->appsDir = g_apps.c_str();
    ctx->fwOverride = forced;
    ctx->user = chip;
    ctx->vendorControl = OnControl;
    ctx->popVendorEvent = OnPop;
    ctx->delayMs = OnDelay;
    ctx->delayUs = OnDelayUs;
    ctx->sendHciCmdWait = OnHci;
    kBtChipsetMediatek.apply_quirks(ctx);
    return kBtChipsetMediatek.load_firmware(ctx);
}

// Lo que tiene que llegarle al chip segun la cabecera del archivo.
static Bytes Expected(const Bytes& f) {
    Bytes out;
    for (u32 i = 0, n = G32(&f[44]); i < n; ++i) {
        const u8* m = &f[96 + 64 * i];
        out.insert(out.end(), f.begin() + G32(m + 4), f.begin() + G32(m + 4) + G32(m + 16));
    }
    return out;
}

// Las secciones vacias no se piden.
static size_t WithData(const Bytes& f) {
    size_t k = 0;
    for (u32 i = 0, n = G32(&f[44]); i < n; ++i) k += G32(&f[96 + 64 * i + 16]) != 0;
    return k;
}

static void TestNames() {
    static const struct { u32 id, ver; bool flavor; const char* name; } kNames[] = {
        { 0x7961, 0x00000001, false, "BT_RAM_CODE_MT7961_1_2_hdr.bin" },
        { 0x7961, 0x8A108A01, true, "BT_RAM_CODE_MT7961_1a_2_hdr.bin" },
        { 0x7922, 0x00000000, true, "BT_RAM_CODE_MT7922_1_1_hdr.bin" },
        { 0x7902, 0, false, "BT_RAM_CODE_MT7902_1_1_hdr.bin" }, { 0x7925, 0, false, "BT_RAM_CODE_MT7925_1_1_hdr.bin" },
        { 0x6639, 0, false, "BT_RAM_CODE_MT6639_2_1_hdr.bin" },
        { 0x7663, 0, false, "mt7663pr2h.bin" }, { 0x7668, 9, true, "mt7668pr2h.bin" }
    };
    char n[64];
    for (size_t i = 0; i < sizeof(kNames) / sizeof(kNames[0]); ++i)
        ck(BtMediatek_FirmwareName(kNames[i].id, kNames[i].ver, kNames[i].flavor, n, sizeof(n)) &&
           strcmp(n, kNames[i].name) == 0, kNames[i].name);
    ck(!BtMediatek_FirmwareName(0x7935, 0, false, n, sizeof(n)) && n[0] == 0 &&
       !BtMediatek_FirmwareName(0, 0, false, n, sizeof(n)) && !BtMediatek_FirmwareName(0xFFFFFFFF, 0, false, n, sizeof(n)),
       "chip sin archivo conocido: ninguno");
}

static void TestLoad() {
    static const struct { u32 id, ver, flavor; const char* file; } kAll[] = {
        { 0x7961, 1, 0, "firmware\\BT_RAM_CODE_MT7961_1_2_hdr.bin" }, { 0x7961, 1, 0x80, "firmware\\BT_RAM_CODE_MT7961_1a_2_hdr.bin" },
        { 0x7922, 0, 0, "firmware\\BT_RAM_CODE_MT7922_1_1_hdr.bin" }, { 0x7902, 0, 0, "firmware\\BT_RAM_CODE_MT7902_1_1_hdr.bin" },
        { 0x7925, 0, 0, "firmware\\BT_RAM_CODE_MT7925_1_1_hdr.bin" }
    };
    BtChipsetContext ctx;
    for (size_t i = 0; i < sizeof(kAll) / sizeof(kAll[0]); ++i) {
        const Bytes f = ReadFileBytes(kAll[i].file);
        Chip c;
        c.devId = kAll[i].id; c.fwVer = kAll[i].ver; c.flavor = kAll[i].flavor;
        c.busy = 2;
        const bool ok = Load(&c, &ctx);
        ck(!f.empty() && ok && ctx.firmwareState == BTC_FW_LOADED && c.got == Expected(f) && c.badFlags == 0 &&
           c.epReset && c.funcOn && c.sections.size() == WithData(f), kAll[i].file);
        ck(strcmp(ctx.firmwareFile, kAll[i].file + 9) == 0 && ctx.reason[0] == 0, "nombre del archivo cargado");
        if (i == 0) {
            printf("  MT7961: %d bloques, %d peticiones de control\n", c.blocks, c.calls);
            ck(kBtChipsetMediatek.post_reset(&ctx) && ctx.postManufacturerId == 0x0046 && c.hci == 2,
               "tras cargar contesta a HCI");
        }
    }
    static const char* const kOld[] = { "mt7663pr2h.bin", "mt7668pr2h.bin" };
    for (int i = 0; i < 2; ++i) {
        const Bytes f = ReadFileBytes((std::string("firmware\\") + kOld[i]).c_str());
        Chip c;
        c.oldId = i == 0 ? 0x7663 : 0x7668;
        const bool ok = Load(&c, &ctx, 0x043E, 0x310C);
        ck(ok && c.badFlags == 0 && c.reset && c.funcOn && c.got.size() + 30 == f.size() &&
           memcmp(&c.got[0], &f[30], c.got.size()) == 0, kOld[i]);
    }

    Chip again;
    again.alreadyLoaded = true;
    ck(Load(&again, &ctx) && again.blocks == 0 && again.funcOn, "firmware ya cargado: no se repite");
    Chip intr;
    intr.viaInterrupt = true;
    ck(Load(&intr, &ctx) && intr.funcOn, "respuestas por la entrada de eventos");
    Chip slow;
    slow.latency = 60;
    ck(Load(&slow, &ctx) && slow.funcOn, "chip lento en contestar");
    Chip hiccup;
    hiccup.stallAt = 40;
    const bool ok = Load(&hiccup, &ctx);
    ck(ok || ctx.firmwareState == BTC_FW_FAILED, "un tropiezo suelto termina bien o con error, no colgado");
}

static void TestLoadErrors() {
    BtChipsetContext ctx;
    Chip regs;
    regs.rejectRegs = true;
    ck(Load(&regs, &ctx) && ctx.firmwareState == BTC_FW_NOT_NEEDED && regs.wmt == 0,
       "si no deja leer sus registros no se le manda nada y sigue como generico");
    Chip unknown;
    unknown.devId = 0x7935;
    ck(Load(&unknown, &ctx) && ctx.firmwareState == BTC_FW_NOT_NEEDED && unknown.wmt == 0 && strstr(ctx.reason, "00007935"),
       "chip sin soporte: lo dice y no envia firmware");
    Chip missing;
    missing.devId = 0x6639;
    ck(!Load(&missing, &ctx) && ctx.firmwareState == BTC_FW_MISSING && missing.wmt == 0 &&
       strcmp(ctx.firmwareFile, "BT_RAM_CODE_MT6639_2_2_hdr.bin") == 0, "falta el archivo: por su nombre y sin tocar el chip");
    Chip busy;
    busy.busy = 1000;
    ck(!Load(&busy, &ctx) && ctx.firmwareState == BTC_FW_FAILED && busy.blocks == 0, "seccion siempre ocupada: error, no espera eterna");
    Chip refuse;
    refuse.refuseBlock = 5;
    ck(!Load(&refuse, &ctx) && ctx.firmwareState == BTC_FW_FAILED && refuse.blocks == 6, "bloque rechazado: se para ahi");
    Chip mute;
    mute.latency = 1 << 30;
    ck(!Load(&mute, &ctx) && ctx.firmwareState == BTC_FW_FAILED && mute.calls < 3000, "chip que nunca contesta: con limite");

    // Desenchufado en cada paso: los primeros uno a uno y el resto repartido.
    Chip full;
    Load(&full, &ctx);
    int bad = 0, tried = 0;
    for (int n = 0; n < full.calls; n += n < 60 ? 1 : 97) {
        Chip c;
        c.dropAt = n;
        const bool ok = Load(&c, &ctx);
        ++tried;
        // Antes de saber el chip no hay nada que cargar; despues, siempre error.
        if (n < 4 ? !(ok && ctx.firmwareState == BTC_FW_NOT_NEEDED) : (ok || ctx.firmwareState != BTC_FW_FAILED)) ++bad;
        if (c.calls > n + 6) ++bad;     // no insiste con un adaptador que ya no esta
    }
    ck(bad == 0 && tried > 80, "desenchufado en cualquier paso: acaba enseguida y con error");
    printf("  cortes probados: %d de %d peticiones\n", tried, full.calls);
}

// Archivos danados, en una carpeta de la prueba.
static void TestBadFiles(const std::string& out) {
    const std::string dir = out + "\\fw_malo";
    _mkdir(dir.c_str());
    _mkdir((dir + "\\firmware").c_str());
    const std::string path = dir + "\\firmware\\BT_RAM_CODE_MT7961_1_2_hdr.bin";
    const Bytes good = ReadFileBytes("firmware\\BT_RAM_CODE_MT7961_1_2_hdr.bin");
    g_apps = dir;
    BtChipsetContext ctx;
    static const char* const kWhat[] = { "cortado", "seccion fuera del archivo", "tamano enorme", "sin secciones", "tabla imposible" };
    for (int i = 0; i < 5; ++i) {
        Bytes f = good;
        if (i == 0) f.resize(f.size() / 2);
        if (i == 1) f[96 + 7] = 0x7F;
        if (i == 2) f[96 + 19] = 0xFF;
        if (i == 3) f[44] = f[45] = f[46] = f[47] = 0;
        if (i == 4) f[45] = 0x40;
        WriteFileBytes(path, f);
        Chip c;
        ck(!Load(&c, &ctx) && ctx.firmwareState == BTC_FW_FAILED && !c.funcOn, kWhat[i]);
    }
    // Eleccion de dongle.ini, y nombre antiguo del instalador.
    WriteFileBytes(dir + "\\firmware\\elegido.bin", good);
    Chip chosen;
    ck(Load(&chosen, &ctx, 0x0E8D, 0x7961, "elegido.bin") && strcmp(ctx.firmwareFile, "elegido.bin") == 0, "archivo de dongle.ini");
    remove(path.c_str());
    WriteFileBytes(dir + "\\firmware\\bt_0e8d_7961_fw.bin", good);
    Chip legacy;
    ck(Load(&legacy, &ctx) && strcmp(ctx.firmwareFile, "bt_0e8d_7961_fw.bin") == 0, "nombre antiguo como respaldo");
    remove((dir + "\\firmware\\bt_0e8d_7961_fw.bin").c_str());
    remove((dir + "\\firmware\\elegido.bin").c_str());

    // Broadcom sin parche: con marca de otro sigue con la ROM; 0A5C avisa, como en la 5.3.
    ctx = Id(0x0B05, 0x17CB, 0x000F);
    ctx.appsDir = g_apps.c_str();
    ck(kBtChipsetBroadcom.load_firmware(&ctx) && ctx.firmwareState == BTC_FW_NOT_NEEDED, "Broadcom de marca sin .hcd: sigue");
    ctx = Id(0x0A5C, 0x21E8, 0x000F);
    ctx.appsDir = g_apps.c_str();
    ck(!kBtChipsetBroadcom.load_firmware(&ctx) && ctx.firmwareState == BTC_FW_MISSING, "0A5C sin .hcd: avisa de lo que falta");
    g_apps = ".";
}

// --- Broadcom e Intel: el archivo se elige por lo que contesta el chip -----------
struct HciChip {
    u8 version[9];                  // respuesta a 0xFC05 desde hw_platform
    u16 bootRevid;
    std::vector<u16> ops;
    Bytes ddc;
};
static bool OnHciChip(void* u, u16 op, const u8* p, u8 n, u8* evt, u16, u16* len, u32) {
    HciChip* c = (HciChip*)u;
    c->ops.push_back(op);
    if (op == 0xFC8B) c->ddc.insert(c->ddc.end(), p, p + n);
    memset(evt, 0, 32);
    evt[0] = 0x0E; evt[1] = 30; evt[2] = 1; evt[3] = (u8)op; evt[4] = (u8)(op >> 8);
    if (op == 0xFC05) memcpy(evt + 6, c->version, 9);
    if (op == 0xFC0D) { evt[10] = (u8)c->bootRevid; evt[11] = (u8)(c->bootRevid >> 8); }
    *len = 32;
    return true;
}
static bool LoadHci(const BtChipsetOps& ops, HciChip* chip, BtChipsetContext* ctx, u16 vid, u16 pid, u16 mfg, u16 lmpSub) {
    *ctx = Id(vid, pid, mfg);
    ctx->appsDir = g_apps.c_str();
    ctx->lmpSubversion = lmpSub;
    ctx->user = chip;
    ctx->sendHciCmdWait = OnHciChip;
    ctx->delayMs = OnDelay;
    return ops.load_firmware(ctx);
}

static void TestByRevision(const std::string& out) {
    BtChipsetContext ctx;
    // Intel de arranque: el .ddc es el del mismo .sfi, tambien desde la variante 11.
    static const struct { u8 hw, rev, fw; u16 boot; const char* name; } kSfi[] = {
        { 0x0B, 0, 0, 5, "ibt-11-5" }, { 0x0C, 0, 0, 16, "ibt-12-16" }, { 0x11, 16, 1, 0, "ibt-17-16-1" },
        { 0x12, 16, 1, 0, "ibt-18-16-1" }, { 0x14, 1, 4, 0, "ibt-20-1-4" }
    };
    for (size_t i = 0; i < sizeof(kSfi) / sizeof(kSfi[0]); ++i) {
        HciChip c;
        const u8 v[9] = { 0x37, kSfi[i].hw, kSfi[i].rev, 0x06, kSfi[i].fw, 0, 0, 0, 0 };
        memcpy(c.version, v, 9);
        c.bootRevid = kSfi[i].boot;
        const std::string n = kSfi[i].name;
        const bool ok = LoadHci(kBtChipsetIntel, &c, &ctx, 0x8087, 0x0029, 2, 0);
        ck(ok && n + ".sfi" == ctx.firmwareFile && n + ".ddc" == ctx.firmwareConfigFile &&
           c.ddc == ReadFileBytes(("firmware\\" + n + ".ddc").c_str()) && !c.ddc.empty(), kSfi[i].name);
    }
    // Intel con ROM: cada revision con su .bseq, y el general si no hay otro. Sin .ddc.
    static const struct { u8 v[9]; const char* name; } kRom[] = {
        { { 0x37, 7, 0x10, 1, 0x80, 0x02, 0x03, 0x0D, 0 }, "ibt-hw-37.7.10-fw-1.80.2.3.d.bseq" },
        { { 0x37, 7, 0x10, 1, 0x80, 0x01, 0x2D, 0x0D, 0 }, "ibt-hw-37.7.10-fw-1.80.1.2d.d.bseq" },
        { { 0x37, 7, 0x10, 1, 0x00, 0x01, 0x2D, 0x0D, 0 }, "ibt-hw-37.7.10-fw-1.0.1.2d.d.bseq" },
        { { 0x37, 7, 0x10, 1, 0x00, 0x02, 0x03, 0x0D, 0 }, "ibt-hw-37.7.10-fw-1.0.2.3.d.bseq" },
        { { 0x37, 8, 0x10, 1, 0x10, 0x03, 0x11, 0x0E, 0 }, "ibt-hw-37.8.10-fw-1.10.3.11.e.bseq" },
        { { 0x37, 8, 0x10, 1, 0x10, 0x02, 0x27, 0x0D, 0 }, "ibt-hw-37.8.10-fw-1.10.2.27.d.bseq" },
        { { 0x37, 8, 0x10, 0x22, 0x50, 0x19, 0x14, 0x0F, 0 }, "ibt-hw-37.8.10-fw-22.50.19.14.f.bseq" },
        { { 0x37, 7, 0x10, 1, 0x99, 0x02, 0x03, 0x0D, 0 }, "ibt-hw-37.7.bseq" }
    };
    for (size_t i = 0; i < sizeof(kRom) / sizeof(kRom[0]); ++i) {
        HciChip c;
        memcpy(c.version, kRom[i].v, 9);
        c.bootRevid = 0;
        ck(LoadHci(kBtChipsetIntel, &c, &ctx, 0x8087, 0x07DC, 2, 0) && strcmp(ctx.firmwareFile, kRom[i].name) == 0 &&
           ctx.firmwareConfigFile[0] == 0, kRom[i].name);
    }

    // Broadcom: mismo VID:PID con dos chips distintos.
    const std::string dir = out + "\\fw_bcm";
    _mkdir(dir.c_str());
    _mkdir((dir + "\\firmware").c_str());
    Bytes hcd(19, 0);
    hcd[0] = 0x4C; hcd[1] = 0xFC; hcd[2] = 16;
    static const struct { u16 sub; const char* name; } kBcm[] = {
        { 0x6109, "BCM4335C0-0b05-17cb.hcd" }, { 0x220E, "BCM20702A1-0b05-17cb.hcd" },
        { 0x9999, "BCM20702A1-0b05-17cb.hcd" }, { 0, "BCM20702A1-0b05-17cb.hcd" }
    };
    for (int i = 0; i < 2; ++i) WriteFileBytes(dir + "\\firmware\\" + kBcm[i].name, hcd);
    g_apps = dir;
    for (int i = 0; i < 4; ++i) {
        HciChip c;
        ck(LoadHci(kBtChipsetBroadcom, &c, &ctx, 0x0B05, 0x17CB, 0x000F, kBcm[i].sub) &&
           strcmp(ctx.firmwareFile, kBcm[i].name) == 0, kBcm[i].name);
    }
    for (int i = 0; i < 2; ++i) remove((dir + "\\firmware\\" + kBcm[i].name).c_str());
    g_apps = ".";
    static const struct { u16 pid, sub; const char* name; } kOwn[] = {
        { 0x21E8, 0x220E, "BCM20702A1-0a5c-21e8.hcd" }, { 0x21E8, 0x2118, "BCM20702A1-0a5c-21e8.hcd" },
        { 0x21E6, 0x220E, "BCM20702A1-0a5c-21e6.hcd" }, { 0x21D7, 0x210B, "BCM43142A0-0a5c-21d7.hcd" }
    };
    for (int i = 0; i < 4; ++i) {
        HciChip c;
        ck(LoadHci(kBtChipsetBroadcom, &c, &ctx, 0x0A5C, kOwn[i].pid, 0x000F, kOwn[i].sub) &&
           strcmp(ctx.firmwareFile, kOwn[i].name) == 0, "los del paquete, como hasta ahora");
    }
}

// --- Volcado breve --------------------------------------------------------------
static std::string g_text;
static void OnLine(void*, const char* line) { g_text += line; g_text += "\n"; }

static void TestBrief() {
    static const u8 dev[18] = { 18,1,0,2, 0xEF,2,1,64, 0x34,0x12,0x78,0x56, 0,1, 1,2,3, 1 };
    static const u8 cfg[] = { 9,2,39,0,1,1,0,0xE0,250, 9,4,0,0,3,0xFF,2,3,0, 7,5,0x81,3,16,0,1, 7,5,0x82,2,0,2,0, 7,5,0x02,2,0,2,0 };
    ck(UsbCombo_FormatBrief(dev, cfg, sizeof(cfg), OnLine, NULL) == 2, "dos lineas");
    ck(g_text == "1234:5678 clase=EF/02/01\n  interfaz 0 alt 0: clase=FF/02/03, 81 int 16, 82 bulk 512, 02 bulk 512\n",
       "identidad, clase, interfaces y endpoints, y nada mas");
    int lines = 0;
    for (u32 n = 0; n < sizeof(cfg); ++n) lines += UsbCombo_FormatBrief(dev, cfg, n, OnLine, NULL);
    ck(lines > 0 && UsbCombo_FormatBrief(NULL, cfg, sizeof(cfg), OnLine, NULL) == 0, "descriptor cortado");
    ck(UsbCombo_WorthReporting(0x1234, 0xFF, 2) && UsbCombo_WorthReporting(0x1234, 0xE0, 1) &&
       !UsbCombo_WorthReporting(0x045E, 0xFF, 2) && !UsbCombo_WorthReporting(0x0E6F, 0xFF, 0x5D) &&
       !UsbCombo_WorthReporting(0x1234, 0x03, 1) && !UsbCombo_WorthReporting(0x1234, 0x08, 6), "mandos, teclados y memorias no");
}

int main(int argc, char** argv) {
    TestSelection();
    TestTables();
    TestBroadcomInterfaces();
    TestCsr();
    TestNames();
    TestLoad();
    TestLoadErrors();
    TestBadFiles(argc > 1 ? argv[1] : "build\\host_msvc\\test_bt_loaders");
    TestByRevision(argc > 1 ? argv[1] : "build\\host_msvc\\test_bt_loaders");
    TestBrief();
    printf("Cargadores Bluetooth: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
