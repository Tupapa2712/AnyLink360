// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W2: firmware y Bluetooth del AIC8800D80. El chip es un simulador que
// sigue docs/wifi/AIC8800_BT.md; los archivos son inventados. Con la variable
// ANYLINK_AIC_FW apuntando a una carpeta con los archivos reales tambien se
// recorre la secuencia con ellos (no van en el repositorio).
#include <direct.h>
#include <map>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <string.h>
#include <vector>

#include "../../manager/bt_status_label.h"
#include "../../src/bt_chipset.h"
#include "../../src/usb_filter.h"
#include "../../src/usb_hci_core.h"
#include "../../src/wifi/aic8800/aic_usb_boot.h"
#include "../../src/wifi/usb_combo_owner.h"

#if !ANYLINK_WIFI_AIC
#error Esta prueba necesita ANYLINK_WIFI_AIC=1
#endif

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s\n", what); }
}
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

typedef std::vector<u8> Bytes;
static void P16(Bytes& b, u32 v) { b.push_back((u8)v); b.push_back((u8)(v >> 8)); }
static void P32(Bytes& b, u32 v) { P16(b, v); P16(b, v >> 16); }
static u32 G16(const u8* p) { return p[0] | (p[1] << 8); }
static u32 G32(const u8* p) { return G16(p) | (G16(p + 2) << 16); }

// --- Chip simulado ----------------------------------------------------------
struct Chip {
    std::map<u32, u8> mem;
    std::vector<u32> writes;        // direcciones de WRITE sueltos, en orden
    std::vector<u32> blocks;        // direcciones de BLOCK_WRITE
    Bytes reply;
    int commands, failAt, dataPacketsFirst, sendsAfterFail;
    u32 bootAddr, bootType, delayed;
    size_t writesAtDelay;
    bool badFrame, started, silent, aborted;
    Chip() : commands(0), failAt(-1), dataPacketsFirst(0), sendsAfterFail(0), bootAddr(0), bootType(0),
             delayed(0), writesAtDelay(0), badFrame(false), started(false), silent(false), aborted(false) {}
    void Put32(u32 a, u32 v) { for (int i = 0; i < 4; ++i) mem[a + i] = (u8)(v >> (8 * i)); }
    u32 Get32(u32 a) { u32 v = 0; for (int i = 0; i < 4; ++i) v |= (u32)mem[a + i] << (8 * i); return v; }
    void Answer(u16 id, const Bytes& params) {
        reply.clear();
        for (int i = 0; i < dataPacketsFirst; ++i) {    // trafico Wi-Fi por delante
            P16(reply, 10); reply.push_back(0x01); reply.push_back(0);
            while (reply.size() % 70u) reply.push_back(0xEE);     // 60 + 10, sin relleno
        }
        P16(reply, 12 + (u32)params.size()); reply.push_back(0x11); reply.push_back(0);
        P16(reply, id); P16(reply, 100); P16(reply, 1); P16(reply, (u32)params.size()); P32(reply, 0xCAFE);
        reply.insert(reply.end(), params.begin(), params.end());
    }
};

static bool SimSend(void* user, const u8* d, u32 len) {
    Chip& c = *(Chip*)user;
    ++c.commands;
    if (c.failAt >= 0 && c.commands > c.failAt) { ++c.sendsAfterFail; return false; }
    const u32 plen = len >= 16 ? G16(d + 14) : 0;
    if (len < 16 || len % 512u == 0 || G16(d) != len - 4 || d[2] != 0x11 || d[3] != 0 || G32(d + 4) != 0 ||
        G16(d + 10) != 1 || G16(d + 12) != 100 || plen + 16 != len) { c.badFrame = true; return true; }
    const u8* p = d + 16;
    Bytes r;
    switch (G16(d + 8)) {
        case 0x400:
            if (plen != 4) c.badFrame = true;
            P32(r, G32(p)); P32(r, c.Get32(G32(p))); c.Answer(0x401, r); break;
        case 0x402:
            if (plen != 8) c.badFrame = true;
            c.writes.push_back(G32(p)); c.Put32(G32(p), G32(p + 4));
            P32(r, G32(p)); P32(r, G32(p + 4)); c.Answer(0x403, r); break;
        case 0x40B: {
            const u32 n = G32(p + 4);
            if (plen != 1032 || n == 0 || n > 1024) { c.badFrame = true; break; }
            for (u32 i = n; i < 1024; ++i) if (p[8 + i] != 0) c.badFrame = true;
            c.blocks.push_back(G32(p));
            for (u32 i = 0; i < n; ++i) c.mem[G32(p) + i] = p[8 + i];
            P32(r, 0); c.Answer(0x40C, r); break;
        }
        case 0x40D:
            c.started = true; c.bootAddr = G32(p); c.bootType = G32(p + 4); break;
        default: c.badFrame = true;
    }
    return true;
}
static int SimRecv(void* user, u8* d, u32 cap) {
    Chip& c = *(Chip*)user;
    if (c.silent || c.reply.empty() || c.reply.size() > cap) return -1;
    memcpy(d, &c.reply[0], c.reply.size());
    const int n = (int)c.reply.size();
    c.reply.clear();
    return n;
}
static void SimDelay(void* user, u32 ms) { Chip& c = *(Chip*)user; c.delayed += ms; c.writesAtDelay = c.writes.size(); }
static bool SimAborted(void* user) { return ((Chip*)user)->aborted; }

// --- Archivos ---------------------------------------------------------------
struct Disk {
    std::map<std::string, Bytes> f;
    const Bytes* cur;
    int opens;
    u32 failReadFrom;
    std::string failName, curName;
    Disk() : cur(NULL), opens(0), failReadFrom(0) {}
};
static bool DOpen(void* u, const char* name, u32* size) {
    Disk& d = *(Disk*)u;
    std::map<std::string, Bytes>::iterator it = d.f.find(name);
    if (it == d.f.end()) return false;
    d.cur = &it->second; d.curName = name; ++d.opens; *size = (u32)it->second.size();
    return true;
}
static u32 DRead(void* u, u32 off, u8* dst, u32 len) {
    Disk& d = *(Disk*)u;
    if (!d.cur || off >= d.cur->size()) return 0;
    if (d.curName == d.failName && off >= d.failReadFrom) return 0;
    if (len > d.cur->size() - off) len = (u32)d.cur->size() - off;
    memcpy(dst, &(*d.cur)[off], len);
    return len;
}
static void DClose(void* u) { Disk& d = *(Disk*)u; if (d.cur) --d.opens; d.cur = NULL; }

static void Entry(Bytes& b, const char* name, u32 type, const u32* pairs, u32 count) {
    char n[16]; memset(n, 0, 16); strncpy(n, name, 15);
    b.insert(b.end(), n, n + 16);
    P32(b, type); P32(b, count);
    for (u32 i = 0; i < count * 2; ++i) P32(b, pairs[i]);
}
static Bytes MakeTable(u32 extCount = 1) {
    Bytes b;
    const char tag[16] = "AICBT_PT_TAG";
    b.insert(b.end(), tag, tag + 16);
    const u32 inf[] = { 0x1E7E9C, 0x201940, 0x1E7EA0, 0x1E0000, 0x40500150, 1, 0x40500150, 1,
                        0x1E7EA8, extCount, 0, 0x20B43C };
    Entry(b, "AICBT_PT_INF", 0, inf, 6);
    const u32 trap[] = { 0x1A0000, 0x11, 0x1A0004, 0x22 };
    Entry(b, "AICBT_PT_TRAP", 1, trap, 2);
    u32 mode[20];
    for (u32 i = 0; i < 10; ++i) { mode[2 * i] = 0x1B0000 + 4 * i; mode[2 * i + 1] = 0x7700 + i; }
    Entry(b, "AICBT_PT_MODE", 3, mode, 10);
    const u32 pwr[] = { 0x1C0000, 0x33 };
    Entry(b, "AICBT_PT_PWRON", 4, pwr, 1);
    const u32 af[] = { 0x1D0000, 0x44 };
    Entry(b, "AICBT_PT_AF", 5, af, 1);
    const u32 ver[] = { 0x31303032, 0x00000032 };
    Entry(b, "AICBT_PT_VER", 6, ver, 1);
    Entry(b, "RARA", 1000, NULL, 0);
    return b;
}
static Bytes Blob(u32 size, u32 seed) {
    Bytes b(size);
    for (u32 i = 0; i < size; ++i) b[i] = (u8)(i * 7 + seed + (i >> 8));
    b[0] = 0x01;
    return b;
}
static void Set32(Bytes& b, u32 off, u32 v) { for (int i = 0; i < 4; ++i) b[off + i] = (u8)(v >> (8 * i)); }
static Bytes MakeMain(u32 size, u32 version) {
    Bytes b = Blob(size, 3);
    Set32(b, 4, 0x1201AD); Set32(b, 0x1C, version);
    Set32(b, 0x198, 0x177158); Set32(b, 0x1A0, 0x177C00); Set32(b, 0x1A4, 0x17D318);
    return b;
}
static void Fill(Disk& d) {
    d.f[AIC_FW_TABLE] = MakeTable();
    d.f[AIC_FW_ADID] = Blob(1708, 1);
    d.f[AIC_FW_PATCH] = Blob(4096, 2);                  // multiplo exacto de 1024
    d.f["fw_patch_8800d80_u02_ext0.bin"] = Blob(1025, 4);
    d.f[AIC_FW_MAIN] = MakeMain(5000, 0x06090101);
}

// Juego de la MCU 1, con la forma del real: sin extras y sin version en la cabecera.
static void FillMcu1(Disk& d) {
    d.f[AIC_FW_TABLE_MCU1] = MakeTable(0);
    d.f[AIC_FW_ADID] = Blob(1708, 1);
    d.f[AIC_FW_PATCH_MCU1] = Blob(3000, 5);
    d.f[AIC_FW_MAIN_MCU1] = MakeMain(4000, 0);
}

static AicLoader g_l;
static AicResult Run(Chip& c, Disk& d) {
    AicIo io = { &c, SimSend, SimRecv, SimDelay, SimAborted };
    AicFiles f = { &d, DOpen, DRead, DClose };
    Aic_Init(&g_l, io, f);
    return Aic_Load(&g_l);
}
static bool Has(Chip& c, u32 addr, const Bytes& b) {
    for (u32 i = 0; i < b.size(); ++i) if (c.mem[addr + i] != b[i]) return false;
    return true;
}

static void TestMessages() {
    u8 out[AIC_MAX_TX];
    u8 p[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    ck(Aic_BuildMessage(out, sizeof(out), 0x402, p, 8) == 24 && out[0] == 20 && out[1] == 0 && out[2] == 0x11 &&
       G16(out + 8) == 0x402 && G16(out + 14) == 8 && memcmp(out + 16, p, 8) == 0, "trama de escritura");
    static u8 big[AIC_MAX_PARAMS + 1];
    ck(Aic_BuildMessage(out, sizeof(out), 0x40B, big, AIC_MAX_PARAMS) == 1048 && G16(out) == 1044, "trama de bloque");
    ck(Aic_BuildMessage(out, sizeof(out), 0x40B, big, AIC_MAX_PARAMS + 1) == 0 &&
       Aic_BuildMessage(out, 20, 0x402, p, 8) == 0 && Aic_BuildMessage(out, sizeof(out), 1, NULL, 4) == 0,
       "limites de la trama");
    Chip c; Bytes r; P32(r, 0xAABBCCDD); P32(r, 5);
    c.dataPacketsFirst = 2;
    c.Answer(0x401, r);
    const u8* q = NULL; u32 n = 0;
    ck(Aic_FindReply(&c.reply[0], (u32)c.reply.size(), 0x401, &q, &n) && n == 8 && G32(q) == 0xAABBCCDD,
       "respuesta detras de paquetes de datos");
    ck(!Aic_FindReply(&c.reply[0], (u32)c.reply.size(), 0x403, &q, &n), "otra confirmacion no vale");
    bool safe = true;
    for (u32 cut = 0; cut < c.reply.size(); ++cut) {
        Bytes t(c.reply.begin(), c.reply.begin() + cut);
        t.push_back(0);
        safe = safe && !Aic_FindReply(&t[0], cut, 0x401, &q, &n);
    }
    ck(safe, "respuesta cortada en cualquier punto");
    c.dataPacketsFirst = 0; c.Answer(0x401, r);
    c.reply[10] = 0xFF; // longitud de parametros mayor que el paquete
    ck(!Aic_FindReply(&c.reply[0], (u32)c.reply.size(), 0x401, &q, &n), "longitud de parametros falsa");
}

static void TestTable() {
    AicPatchTable t; const char* why = NULL;
    Bytes b = MakeTable();
    ck(Aic_ParseTable(&b[0], (u32)b.size(), &t, &why) && t.entryCount == 7 && t.adidAddr == 0x201940 &&
       t.patchAddr == 0x1E0000 && t.extCount == 1 && t.extId[0] == 0 && t.extAddr[0] == 0x20B43C &&
       t.entries[0].pairs == 4, "tabla correcta");
    int accepted = 0;
    for (u32 n = 0; n < b.size(); ++n) {
        Bytes c(b.begin(), b.begin() + n); c.push_back(0);
        // Solo puede valer si el corte cae justo entre dos entradas.
        if (Aic_ParseTable(&c[0], n, &t, &why)) ++accepted;
    }
    ck(accepted == 6, "tabla cortada: solo pasa entre dos entradas enteras");
    Bytes x = b; x[0] = 'X';
    ck(!Aic_ParseTable(&x[0], (u32)x.size(), &t, &why) && strstr(why, "firma"), "sin firma");
    x = b; Set32(x, 16 + 20, 0xFFFFFFFF);
    ck(!Aic_ParseTable(&x[0], (u32)x.size(), &t, &why), "contador desbordado");
    x = MakeTable(5);
    ck(!Aic_ParseTable(&x[0], (u32)x.size(), &t, &why), "mas parches extra de los que hay");
    x = b; Set32(x, 16 + 24 + 12, 0x08000000);
    ck(!Aic_ParseTable(&x[0], (u32)x.size(), &t, &why) && strstr(why, "RAM"), "direccion fuera de la RAM");
    x = b; Set32(x, 16 + 16, 1);
    ck(!Aic_ParseTable(&x[0], (u32)x.size(), &t, &why), "la primera entrada debe ser INF");
}

static void TestSequence() {
    Chip c; Disk d; Fill(d);
    c.Put32(0x40500000, 0x02030000);    // U02, con MCU normal
    ck(Run(c, d) == AIC_OK && !c.badFrame, "carga completa sin tramas incorrectas");
    ck(c.started && c.bootAddr == 0x120000 && c.bootType == 1, "arranque en 0x120000");
    ck(Has(c, 0x201940, d.f[AIC_FW_ADID]) && Has(c, 0x1E0000, d.f[AIC_FW_PATCH]) &&
       Has(c, 0x20B43C, d.f["fw_patch_8800d80_u02_ext0.bin"]) && Has(c, 0x120000, d.f[AIC_FW_MAIN]),
       "los cuatro archivos quedan enteros en su direccion");
    const u32 firsts[] = { 0x201940, 0x201D40, 0x1E0000, 0x1E0400, 0x1E0800, 0x1E0C00, 0x20B43C, 0x20B83C,
                           0x120000, 0x120400, 0x120800, 0x120C00, 0x121000 };
    ck(c.blocks == std::vector<u32>(firsts, firsts + 13), "orden y tamano de los bloques");
    // INF 4 + TRAP 2 + MODE 10 + PWRON 1 + AF 1 + ajustes 4 + 3*2 + 4
    ck(c.writes.size() == 32 && c.writes[0] == 0x1E7E9C && c.writes[4] == 0x1A0000 && c.writes[17] == 0x1D0000,
       "tabla escrita en orden, sin version ni contador de extras");
    ck(c.delayed == 100 && c.writesAtDelay == 17, "100 ms justo despues de PWRON");
    ck(c.Get32(0x1B0000) == 1 && c.Get32(0x1B0004) == 0xFFFFFFFF && c.Get32(0x1B000C) == 5 &&
       c.Get32(0x1B0010) == 1 && c.Get32(0x1B0014) == 1500000 && c.Get32(0x1B0020) == 0x6F2F &&
       c.Get32(0x1B0024) == 0x7709, "valores de modo Bluetooth");
    ck(c.Get32(0x177C00) == 0x48435450 && c.Get32(0x177C04) == 0x17D318 && c.Get32(0x177C08) == 0x50544348 &&
       c.Get32(0x177C0C) == 3 && c.Get32(0x17D318) == 0x177158 + 0xB4 && c.Get32(0x17D31C) == 0xF3010000 &&
       c.Get32(0x17D328) == 0x177158 + 0x188 && c.Get32(0x17D32C) == 1, "lista de ajustes del firmware");
    ck(d.opens == 0, "ningun archivo queda abierto");
    ck(g_l.bytesSent == 1708 + 4096 + 1025 + 5000 && g_l.fwVersion == 0x06090101, "resumen para el log");

    Chip o; Disk d2; Fill(d2); d2.f[AIC_FW_MAIN] = MakeMain(5000, 0x06090100);
    o.Put32(0x40500000, 0x02070000);
    ck(Run(o, d2) == AIC_OK && o.Get32(0x177C04) == 0x1D7000, "firmware antiguo: zona de ajustes fija");

    Chip h; Disk d3; Fill(d3);
    h.Put32(0x40500000, 0x02C70000);
    ck(Run(h, d3) == AIC_ERR_MISSING && strcmp(g_l.file, AIC_FW_MAIN_H) == 0 && h.writes.empty() && h.blocks.empty(),
       "chip H sin su archivo: lo nombra y no escribe");
    d3.f[AIC_FW_MAIN_H] = MakeMain(6000, 0x06090101);
    Chip h2; h2.Put32(0x40500000, 0x02C70000);
    ck(Run(h2, d3) == AIC_OK && Has(h2, 0x120000, d3.f[AIC_FW_MAIN_H]), "chip H con su archivo");

    Chip u1; Disk d4; Fill(d4); u1.Put32(0x40500000, 0x02010000);
    ck(Run(u1, d4) == AIC_ERR_CHIP && !g_l.touched && u1.commands == 1, "revision U01: no se toca");
    Chip w; w.Put32(0x40500000, 0x02030000); w.dataPacketsFirst = 1;
    ck(Run(w, d4) == AIC_OK, "con paquetes de datos intercalados");
}

static void TestMcu1() {
    ck(!Aic_IsMcu1(AIC_CHIP_UNKNOWN) && !Aic_IsMcu1(0x02070000) && !Aic_IsMcu1(0x02C70000) && Aic_IsMcu1(0x00078820) &&
       strcmp(Aic_MainFileFor(0x00C78820), AIC_FW_MAIN_MCU1) == 0, "bit 25: revision de la MCU");
    Disk d; Fill(d); FillMcu1(d);
    Chip c; c.Put32(0x40500000, 0x00070000); c.Put32(0x40100020, 0x10);
    ck(Run(c, d) == AIC_OK && !c.badFrame && c.started && Has(c, 0x120000, d.f[AIC_FW_MAIN_MCU1]) &&
       Has(c, 0x1E0000, d.f[AIC_FW_PATCH_MCU1]) && Has(c, 0x201940, d.f[AIC_FW_ADID]), "MCU 1: carga su juego");
    ck(c.Get32(0x40100020) == 0x11 && c.writes[0] == 0x40100020 && c.mem.find(0x40506024) == c.mem.end(),
       "MCU 1: cache antes de nada, y sin los ajustes del 0x8820");
    ck(c.Get32(0x177C0C) == 2 && c.Get32(0x177C04) == 0x1D7000 && c.Get32(0x1D7004) == 0xF3010000 &&
       c.Get32(0x1D7008) == 0x177158 + 0x170 && c.Get32(0x1D700C) == 2, "MCU 1: dos ajustes en la zona fija");
    Chip p; p.Put32(0x40500000, 0x00078820); p.Put32(0x40506024, 0xABCDEF12);
    ck(Run(p, d) == AIC_OK && p.Get32(0x40500010) == 2 && p.Get32(0x40506024) == 0xABCDEFDF, "producto 0x8820");
    Chip n; n.Put32(0x40500000, 0x02078820); n.Put32(0x40100020, 0x10);
    ck(Run(n, d) == AIC_OK && n.Get32(0x40100020) == 0x10 && n.Get32(0x40500010) == 0 &&
       Has(n, 0x120000, d.f[AIC_FW_MAIN]), "MCU normal: nada de eso");
    Disk old; Fill(old);
    Chip m; m.Put32(0x40500000, 0x00078820);
    ck(Run(m, old) == AIC_ERR_MISSING && strcmp(g_l.file, AIC_FW_TABLE_MCU1) == 0 && !g_l.touched,
       "MCU 1 con el paquete antiguo: dice cual falta y no escribe");
}

static void TestMissing() {
    static const char* const kNames[] = { AIC_FW_TABLE, AIC_FW_ADID, AIC_FW_PATCH,
                                          "fw_patch_8800d80_u02_ext0.bin", AIC_FW_MAIN };
    for (int i = 0; i < 5; ++i) {
        Chip c; Disk d; Fill(d); d.f.erase(kNames[i]);
        c.Put32(0x40500000, 0x02030000);
        char what[96]; _snprintf(what, sizeof(what), "falta %s: dice cual y no escribe nada", kNames[i]);
        ck(Run(c, d) == AIC_ERR_MISSING && strcmp(g_l.file, kNames[i]) == 0 && !g_l.touched && !c.started &&
           c.commands == 1, what);
    }
}

static bool Corrupt(const char* name, const Bytes& content, const char* why) {
    Chip c; Disk d; Fill(d); d.f[name] = content;
    c.Put32(0x40500000, 0x02030000);
    return Run(c, d) == AIC_ERR_BAD_FILE && strcmp(g_l.file, name) == 0 && strstr(g_l.error, why) &&
           !g_l.touched && c.commands == 1 && d.opens == 0;
}

static void TestCorrupt() {
    const char* html = "<!DOCTYPE html><html><body>404 not found, sorry about that</body></html>";
    Bytes h(html, html + strlen(html));
    Bytes t = MakeTable();
    ck(Corrupt(AIC_FW_TABLE, h, "html"), "pagina web en lugar de la tabla");
    ck(Corrupt(AIC_FW_PATCH, h, "html"), "pagina web en lugar del parche");
    ck(Corrupt(AIC_FW_TABLE, Bytes(t.begin(), t.end() - 60), "cortada"), "tabla cortada");
    ck(Corrupt(AIC_FW_ADID, Bytes(), "vacio"), "archivo vacio");
    ck(Corrupt(AIC_FW_MAIN, Blob(5000, 9), "D80"), "firmware de otro chip");
    ck(Corrupt(AIC_FW_MAIN, Blob(0x100, 9), "tamano"), "firmware demasiado corto");
    ck(Corrupt(AIC_FW_PATCH, Blob(AIC_MAX_PART_BYTES + 1, 9), "tamano"), "parche demasiado grande");
    ck(Corrupt(AIC_FW_TABLE, Blob(AIC_TABLE_MAX + 1, 9), "tamano"), "tabla demasiado grande");
    Chip c; Disk d; Fill(d); d.failName = AIC_FW_MAIN; d.failReadFrom = 4096;
    c.Put32(0x40500000, 0x02030000);
    ck(Run(c, d) == AIC_ERR_BAD_FILE && strstr(g_l.error, "lectura") && c.commands == 1,
       "disco que falla al final: se descubre antes de escribir");
}

static void TestFailures() {
    Disk d; Fill(d);
    Chip ref; ref.Put32(0x40500000, 0x02030000);
    Run(ref, d);
    bool stops = true, closed = true, noStart = true;
    for (int n = 0; n < ref.commands; ++n) {
        Chip c; c.Put32(0x40500000, 0x02030000); c.failAt = n;
        const AicResult r = Run(c, d);
        stops = stops && r == AIC_ERR_USB && c.sendsAfterFail == 1 && g_l.error[0] != '\0';
        closed = closed && d.opens == 0;
        noStart = noStart && !c.started;
    }
    ck(stops, "un fallo USB en cualquier comando para la carga sin reintentar");
    ck(closed && noStart, "y no deja archivos abiertos ni arranca a medias");
    Chip s; s.silent = true; s.Put32(0x40500000, 0x02030000);
    ck(Run(s, d) == AIC_ERR_USB && s.commands == 1 && !g_l.touched, "chip que no contesta");
    Chip a; a.aborted = true;
    ck(Run(a, d) == AIC_ERR_ABORTED && a.commands == 0, "retirado antes de empezar");

    AicBudget b; memset(&b, 0, sizeof(b));
    ck(Aic_BudgetTake(&b, 0) && Aic_BudgetTake(&b, 1) && Aic_BudgetTake(&b, 2) && !Aic_BudgetTake(&b, 3) &&
       !Aic_BudgetTake(&b, 9000000), "tres cargas fallidas y no mas hasta reiniciar");
    memset(&b, 0, sizeof(b));
    bool ok = true;
    for (int i = 0; i < 50; ++i) { ok = ok && Aic_BudgetTake(&b, i); Aic_BudgetRefund(&b); }
    ck(ok && b.failed == 0, "sin escribir en el chip no se gasta intento");
    int loads = 0;
    for (u32 t = 1000; t < 40000; t += 1000) if (Aic_BudgetTake(&b, t)) { ++loads; Aic_BudgetSuccess(&b, t); }
    ck(loads == 3, "cargas correctas seguidas: tope de tres");
    ck(Aic_BudgetTake(&b, 3000 + AIC_QUICK_WINDOW_MS + 1), "pasado un minuto se puede otra vez");
}

static void WriteFileTo(const std::string& path, const Bytes& b) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    if (!b.empty()) fwrite(&b[0], 1, b.size(), f);
    fclose(f);
}

static void TestFolder(const char* dir) {
    std::string a = std::string(dir) + "\\aic_a", b = std::string(dir) + "\\aic_b", none = std::string(dir) + "\\aic_no";
    _mkdir(a.c_str()); _mkdir(b.c_str());
    Disk d; Fill(d);
    WriteFileTo(a + "\\" AIC_FW_TABLE, d.f[AIC_FW_TABLE]);
    for (std::map<std::string, Bytes>::iterator it = d.f.begin(); it != d.f.end(); ++it) WriteFileTo(b + "\\" + it->first, it->second);
    const char* dirs[3] = { none.c_str(), a.c_str(), b.c_str() };
    AicFolder f;
    ck(AicFw_PickFolder(dirs, 1, AIC_CHIP_UNKNOWN, &f) == 0 && f.dir[0] == '\0', "carpeta inexistente");
    ck(AicFw_PickFolder(dirs, 2, AIC_CHIP_UNKNOWN, &f) == 1 && f.dir == a, "carpeta a medias");
    // Una carpeta a mano con el juego antiguo no tapa la del Manager para una MCU 1.
    std::string m1 = std::string(dir) + "\\aic_m1"; _mkdir(m1.c_str());
    Disk dm; FillMcu1(dm);
    for (std::map<std::string, Bytes>::iterator it = dm.f.begin(); it != dm.f.end(); ++it) WriteFileTo(m1 + "\\" + it->first, it->second);
    const char* two[2] = { b.c_str(), m1.c_str() };
    ck(AicFw_PickFolder(two, 2, 0x00078820, &f) == AIC_FOLDER_COMPLETE && f.dir == m1 &&
       AicFw_PickFolder(two, 2, 0x02070000, &f) == AIC_FOLDER_COMPLETE && f.dir == b, "cada chip, su carpeta");
    ck(AicFw_PickFolder(dirs, 3, AIC_CHIP_UNKNOWN, &f) == AIC_FOLDER_COMPLETE && f.dir == b, "gana la carpeta completa");
    AicFiles files; AicFw_BindFiles(&f, &files);
    Chip c; c.Put32(0x40500000, 0x02030000);
    AicIo io = { &c, SimSend, SimRecv, SimDelay, SimAborted };
    Aic_Init(&g_l, io, files);
    ck(Aic_Load(&g_l) == AIC_OK && Has(c, 0x120000, d.f[AIC_FW_MAIN]) && !f.file.isOpen, "carga desde archivos de verdad");
    // Primero las de siempre (puestas a mano); despues donde instalan el Manager y el instalador.
    bool okDirs = kAicFwDirCount == 10;
    for (int i = 0; okDirs && i < 5; ++i) okDirs = strstr(kAicFwDirs[i], ":\\AnyLink\\firmware\\aic8800") != NULL;
    for (int i = 5; okDirs && i < 10; ++i) okDirs = strstr(kAicFwDirs[i], ":\\Apps\\AnyLink 360\\firmware") != NULL;
    ck(okDirs && strncmp(kAicFwDirs[0], "Usb:", 4) == 0 && strncmp(kAicFwDirs[4], "Hdd:", 4) == 0, "carpetas: Usb y luego Hdd");
    ck(okDirs && strcmp(kAicFwDirs[9], "Hdd:\\Apps\\AnyLink 360\\firmware") == 0 &&
       strcmp(kAicFwDirs[5], "Usb:\\Apps\\AnyLink 360\\firmware") == 0, "se busca donde se instala");
}

static void TestRetry() {
    ck(Aic_RetryDelayMs(AIC_ERR_USB, false, 1) == 250u && Aic_RetryDelayMs(AIC_ERR_USB, false, 2) == 500u &&
       Aic_RetryDelayMs(AIC_ERR_USB, false, 3) == 0u, "fallo USB sin escribir nada: tres intentos");
    bool none = true;
    for (int t = 0; t < 5; ++t) {
        none = none && Aic_RetryDelayMs(AIC_ERR_USB, true, t) == 0u;
        for (int r = AIC_OK; r <= AIC_ERR_ABORTED; ++r)
            if (r != AIC_ERR_USB) none = none && Aic_RetryDelayMs((AicResult)r, false, t) == 0u;
    }
    ck(none, "con el chip a medias u otro error no se repite");
}

static void TestUsb() {
    ck(Aic_ShouldClaim(1, 0xA69C, 0x8D80, 0xFF, 0, 2) && Aic_ShouldClaim(2, 0xA69C, 0x8D40, 0xFF, 0, 3), "ROM reclamada");
    ck(!Aic_ShouldClaim(0, 0xA69C, 0x8D80, 0xFF, 0, 2) && !Aic_ShouldClaim(-1, 0xA69C, 0x8D80, 0xFF, 0, 2),
       "usb_modeswitch=0 o sin leer: no se toca");
    int n = 0;
    static const u16 vids[] = { 0xA69C, 0x368B, 0x0BDA, 0x0E8D, 0x0A12, 0x045E };
    for (int v = 0; v < 6; ++v) for (u32 p = 0; p < 0x10000; ++p) for (int cl = 0; cl < 3; ++cl) {
        static const u8 cls[] = { 0xFF, 0xE0, 0x08 };
        if (Aic_ShouldClaim(1, vids[v], (u16)p, cls[cl], 0, 3)) ++n;
    }
    ck(n == 2, "solo las dos identidades de la ROM y solo su interfaz de fabricante");
    const u8 cfg[] = { 9, 2, 39, 0, 1, 1, 0, 0x80, 250, 9, 4, 0, 0, 3, 0xFF, 0xFF, 0xFF, 0,
                       7, 5, 0x81, 2, 0, 2, 0, 7, 5, 0x02, 2, 0, 2, 0, 7, 5, 0x03, 2, 0, 2, 0 };
    AicEndpoints e;
    ck(Aic_FindEndpoints(cfg, sizeof(cfg), 0, &e) && e.inAddr == 0x81 && e.outAddr == 0x02 && e.inMaxPkt == 512 &&
       e.configValue == 1, "primer bulk de cada sentido");
    ck(!Aic_FindEndpoints(cfg, sizeof(cfg), 1, &e) && !Aic_FindEndpoints(cfg, 26, 0, &e) &&
       !Aic_FindEndpoints(cfg, 0, 0, &e), "otra interfaz o descriptor cortado");

    // 368B:8D81: unidad USB o AIC en marcha, segun la interfaz.
    ck(!UsbCombo_IsRunningAic(0x368B, 0x8D81, 0x08, 0x06, 0x50) && UsbCombo_IsRunningAic(0x368B, 0x8D81, 0xE0, 1, 1) &&
       UsbCombo_IsRunningAic(0x368B, 0x8D81, 0xFF, 0xFF, 0xFF) && !UsbCombo_IsRunningAic(0x368B, 0x8D81, 0xE0, 1, 4),
       "368B:8D81: Bluetooth si, almacenamiento no");
    ck(!UsbCombo_IsRunningAic(0xA69C, 0x5721, 0xFF, 0xFF, 0xFF) && !UsbCombo_IsRunningAic(0x0BDA, 0x8D81, 0xE0, 1, 1) &&
       UsbFilter_IsAicSemiStorage(0x368B, 0x8D81, 0xEF), "la excepcion no afloja el filtro general");
    const u8 run[] = { 9, 2, 78, 0, 2, 1, 0, 0x80, 250,
                       9, 4, 0, 0, 3, 0xE0, 1, 1, 0, 7, 5, 0x81, 3, 64, 0, 4, 7, 5, 0x82, 2, 0, 2, 0, 7, 5, 0x02, 2, 0, 2, 0,
                       9, 4, 2, 0, 3, 0xFF, 0xFF, 0xFF, 0, 7, 5, 0x83, 2, 0, 2, 0, 7, 5, 0x03, 2, 0, 2, 0, 7, 5, 0x04, 2, 0, 2, 0 };
    static const u16 ids[2][2] = { { 0xA69C, 0x8D81 }, { 0x368B, 0x8D81 } };
    for (int i = 0; i < 2; ++i) {
        for (int wifi = 0; wifi < 2; ++wifi) {
            UsbComboInfo info;
            const bool ok = UsbCombo_Classify(ids[i][0], ids[i][1], run, sizeof(run), &info);
            UsbCombo_Assign(&info, wifi != 0, wifi != 0);
            char what[96];
            _snprintf(what, sizeof(what), "%04X:8D81 en marcha, wifi=%d: el Bluetooth es del driver HCI", ids[i][0], wifi);
            ck(ok && info.kind == USB_COMBO_BT_WIFI && info.hciIf == 0 && info.wifiIf == 2 &&
               info.ifs[0].owner == USB_IFOWNER_BLUETOOTH &&
               info.ifs[1].owner == (wifi ? USB_IFOWNER_WIFI : USB_IFOWNER_NONE), what);
        }
    }
}

static int g_hci = 0;
static bool g_hciOk = true;
static bool Hci(void*, u16 op, const u8*, u8, u8* evt, u16 cap, u16* len, u32) {
    ++g_hci;
    if (!g_hciOk) return false;
    u8 e[14] = { 0x0E, 12, 1, (u8)op, (u8)(op >> 8), 0, 0x0C, 0x34, 0x12, 0x0C, 0x5A, 0x0B, 0x78, 0x56 };
    const u16 n = op == 0x1001 ? 14 : 6;
    memcpy(evt, e, n < cap ? n : cap); *len = n;
    return true;
}
static void Dly(void*, u32) {}

static void TestChipset() {
    BtChipsetContext x; memset(&x, 0, sizeof(x));
    x.sendHciCmdWait = Hci; x.delayMs = Dly;
    x.vendorId = 0xA69C; x.productId = 0x8D81;
    const BtChipsetOps* o = BtChipset_Select(&x, NULL);
    ck(o == &kBtChipsetAic, "A69C:8D81 usa el modulo aicsemi");
    o->apply_quirks(&x);
    ck(x.familyId == BTCHIP_AIC && BtChipset_ByFamilyId(BTCHIP_AIC) == &kBtChipsetAic, "familia");
    ck(o->load_firmware(&x) && x.firmwareState == BTC_FW_NOT_NEEDED && g_hci == 0 && o->post_reset(&x) && g_hci == 0,
       "ya en marcha: directo a la pila HCI");
    BtAic_NoteLoaded(AIC_FW_MAIN);
    ck(o->load_firmware(&x) && x.firmwareState == BTC_FW_LOADED && strcmp(x.firmwareFile, AIC_FW_MAIN) == 0 &&
       o->post_reset(&x) && g_hci == 2 && x.postManufacturerId == 0x0B5A, "cargado por AnyLink: reset y version");
    g_hciOk = false;
    ck(!o->post_reset(&x), "si no contesta al reset, falla como los demas modulos");
    g_hciOk = true;
    x.vendorId = 0x368B; ck(BtChipset_Select(&x, NULL) == &kBtChipsetAic, "368B:8D81 tambien");
    static const u16 other[][2] = { {0xA69C,0x88DC}, {0xA69C,0x8D80}, {0x368B,0x8D45}, {0x0A12,0x0001}, {0x33FA,0x0001} };
    bool generic = true;
    for (int i = 0; i < 5; ++i) { x.vendorId = other[i][0]; x.productId = other[i][1]; generic = generic && BtChipset_Select(&x, NULL) == &kBtChipsetGenericQuirks; }
    ck(generic, "el resto sigue con su modulo");
    x.vendorId = 0x0BDA; x.productId = 0x8771;
    ck(BtChipset_Select(&x, NULL) == &kBtChipsetRealtek, "Realtek intacto");
}

static void TestStatus() {
    AicBootStatus s; memset(&s, 0, sizeof(s));
    char t[96];
    s.state = AIC_BOOT_MISSING; strcpy(s.file, AIC_FW_ADID);
    Aic_FormatStatus(s, t, sizeof(t));
    ck(strcmp(t, "FIRMWARE MISSING: " AIC_FW_ADID) == 0 &&
       ManagerBt_AicFirmware(true, false, "AIC8800D80 ROM", t) == BT_AIC_FW_MISSING, "falta: lo reconoce el Manager");
    s.state = AIC_BOOT_CORRUPT; Aic_FormatStatus(s, t, sizeof(t));
    ck(ManagerBt_AicFirmware(true, false, "AIC8800D80 ROM", t) == BT_AIC_FW_CORRUPT, "danado");
    s.state = AIC_BOOT_FAILED; Aic_FormatStatus(s, t, sizeof(t));
    ck(ManagerBt_AicFirmware(true, false, "AIC8800D80 ROM", t) == BT_AIC_FW_FAILED, "carga fallida");
    s.state = AIC_BOOT_LOADING; Aic_FormatStatus(s, t, sizeof(t));
    ck(ManagerBt_AicFirmware(true, false, "AIC8800D80 ROM", t) == BT_AIC_FW_NONE, "cargando no es un error");
    ck(ManagerBt_AicFirmware(true, true, "AIC8800D80 ROM", "FIRMWARE MISSING: x") == BT_AIC_FW_NONE &&
       ManagerBt_AicFirmware(true, false, "Realtek", "FIRMWARE MISSING: rtl.bin") == BT_AIC_FW_NONE, "otros adaptadores igual que antes");
    char l[40]; ManagerBt_FormatAicFirmware("COPIALO EN Usb:\\AnyLink", "archivo_muy_largo_que_no_cabe.bin", l, sizeof(l));
    ck(strlen(l) == 39 && strncmp(l, "COPIALO EN Usb:\\AnyLink (", 25) == 0, "al cortar se pierde el archivo, no la carpeta");
}

static void TestRealFiles() {
    const char* dir = getenv("ANYLINK_AIC_FW");
    if (!dir || !dir[0]) return;
    AicFolder f; AicFiles files;
    printf("archivos reales: %d de 4\n", AicFw_PickFolder(&dir, 1, AIC_CHIP_UNKNOWN, &f));
    AicFw_BindFiles(&f, &files);
    static const u32 kChips[] = { 0x02070000, 0x02C70000, 0x00078820 };
    for (int h = 0; h < 3; ++h) {
        Chip c; c.Put32(0x40500000, kChips[h]);
        AicIo io = { &c, SimSend, SimRecv, SimDelay, SimAborted };
        Aic_Init(&g_l, io, files);
        const AicResult r = Aic_Load(&g_l);
        printf("reales chip%s: resultado=%d archivo=%s error='%s' comandos=%d bytes=%u version=%08X arranque=%d tramas_mal=%d\n",
               h == 2 ? " MCU 1" : h ? " H" : "", r, g_l.file, g_l.error, c.commands, g_l.bytesSent, g_l.fwVersion, c.started, c.badFrame);
        if (r != AIC_OK || c.badFrame || !c.started) ++g_fails;
    }
}

int main(int argc, char** argv) {
    TestMessages();
    TestTable();
    TestSequence();
    TestMcu1();
    TestMissing();
    TestCorrupt();
    TestFailures();
    TestFolder(argc > 1 ? argv[1] : ".");
    TestRetry();
    TestUsb();
    TestChipset();
    TestStatus();
    TestRealFiles();
    printf("test_bt_chipset_aic: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
