// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W6: drivers Realtek portados de rtw88, con un chip simulado al otro lado
// del USB: registros, efuse, carga de firmware, CAM de claves, canal de la radio
// y descriptores, todo leido byte a byte en el orden del cable. Usa las tablas y
// el firmware reales de firmware\wifi. Comprueba lo que el driver manda; no que
// el chip real responda igual.
#include <deque>
#include <map>
#include <string>
#include <vector>
#include "wifi_sim_ap.h"
#include "../../src/bt_chipset_db.h"
#include "../../src/wifi/rtw88/rtw_wifi.h"
#include "../../src/wifi/rtw88/rtw_reg.h"
#include "../../src/wifi/rtw88/rtw_tables.h"
#undef min
#undef max
#undef swap
#undef clamp
#include "../../src/wifi/wifi_device_db.h"
#include "../../src/wifi/wifi_usb_share.h"

typedef std::vector<u8> Frame;
static const u8 kMac[6] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };
static const u8 kAp[6]  = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const u8 kPc[6]  = { 0x02, 0x01, 0x02, 0x03, 0x04, 0x05 };
static const u8 kAll[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static const char kPass[] = "Zorro-Lunar_77";
static const u8 kRsne[22] = { 0x30, 20, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 2, 0, 0 };

static void Add(Frame& f, const void* p, u32 n) { const u8* b = (const u8*)p; f.insert(f.end(), b, b + n); }
static void Add16(Frame& f, u32 v) { f.push_back((u8)v); f.push_back((u8)(v >> 8)); }
static void Ie(Frame& f, u8 id, const void* p, u32 n) { f.push_back(id); f.push_back((u8)n); Add(f, p, n); }
static u32 L16(const u8* p) { return p[0] | (p[1] << 8); }
static u32 L32(const u8* p) { return L16(p) | (L16(p + 2) << 16); }
static Frame ReadAll(const char* path) {
    Frame f;
    FILE* h = fopen(path, "rb");
    if (!h) return f;
    u8 b[4096];
    for (size_t n; (n = fread(b, 1, sizeof(b), h)) != 0;) Add(f, b, (u32)n);
    fclose(h);
    return f;
}

// --- Lo que pone quien aloja el driver ------------------------------------------
static u64 g_us = 1000000u;
static int g_allocs = 0;
static int g_allocFail = -1;
static std::string g_log;
void* rtw_alloc(u32 n) {
    if (g_allocFail >= 0 && g_allocFail-- == 0) return NULL;
    ++g_allocs;
    void* p = malloc(n);
    memset(p, 0xCD, n);     // como en la consola: sin poner a cero
    return p;
}
void rtw_free(void* p) { if (p) { --g_allocs; free(p); } }
u32 rtw_now_ms(void) { return (u32)(g_us / 1000u); }
static bool g_gone = false;
void rtw_delay_us(u32 us) { if (!g_gone) g_us += us; }
static void LogV(const char* fmt, va_list ap) {
    char b[300];
    _vsnprintf(b, sizeof(b) - 1, fmt, ap);
    b[sizeof(b) - 1] = 0;
    g_log += b;
    g_log += '\n';
}
void rtw_log(const char* fmt, ...) { va_list ap; va_start(ap, fmt); LogV(fmt, ap); va_end(ap); }
void rtw_log_error(const char* fmt, ...) { va_list ap; va_start(ap, fmt); LogV(fmt, ap); va_end(ap); }

struct ChipCase { u8 chip; u8 id; u16 vid, pid; u8 rfe; u32 macOff, logSize, phySize; u8 outs; bool combo; };
static const ChipCase kChips[] = {
    { RTW_CHIP_TYPE_8821C, 0x09, 0x0BDA, 0xC820, 0, 0x107, 512, 512,  3, true },
    { RTW_CHIP_TYPE_8822B, 0x0A, 0x0BDA, 0xB82C, 2, 0x107, 768, 1024, 3, true },
    { RTW_CHIP_TYPE_8822C, 0x13, 0x0BDA, 0xC82C, 0, 0x157, 768, 512,  3, true },
    { RTW_CHIP_TYPE_8812A, 0x04, 0x0BDA, 0x8812, 0, 0x0D7, 512, 512,  4, false },
    { RTW_CHIP_TYPE_8821A, 0x05, 0x0BDA, 0x0811, 0, 0x107, 512, 512,  2, false },
};
static const int kChipCount = sizeof(kChips) / sizeof(kChips[0]);

struct Sent { u8 ep; Frame desc, data; u32 pad; bool isData; };

struct Rig {
    const ChipCase* c;
    bool legacy;
    bool wrongKey, eapolLost;       // el AP usa otra clave; las respuestas del saludo no le llegan
    int reports;                    // avisos de entrega pedidos al firmware
    RtwWifi* w;
    std::vector<u8> reg;
    Frame efuse;                // imagen fisica
    Frame tables, fw;
    Frame fwSeen;               // lo que llega al chip
    std::map<u32, u32> cam;
    std::vector<Frame> h2c;
    std::vector<Sent> sent;
    std::vector<int> tuned;
    std::deque<Frame> rx;
    std::vector<Frame> up;
    std::vector<u8> states;
    bool unplugged, stall, badFw, badMac, answerBt, btAsked;
    int refuse, calibrations;
    u8 bulkOuts;
    int radio;                  // canal escrito en el registro 0x18 de la radio
    u64 nextBeacon;
    u32 deafMs;                 // lo que tarda el AP en oir la autenticacion
    int apChan;
    bool apVht;
    u32 pn[2];
    u16 seq;
    SimAp ap;
    std::string ini;
    u8 pmk[32];

    explicit Rig(const ChipCase& k) : c(&k), reg(65536, 0) {
        legacy = k.chip == RTW_CHIP_TYPE_8812A || k.chip == RTW_CHIP_TYPE_8821A;
        w = (RtwWifi*)malloc(sizeof(RtwWifi));
        memset(w, 0xCD, sizeof(*w));
        unplugged = stall = badFw = badMac = btAsked = false;
        answerBt = true;
        wrongKey = eapolLost = false;
        refuse = calibrations = reports = 0;
        bulkOuts = k.outs;
        radio = 0; nextBeacon = 0; apChan = 6; apVht = false;
        pn[0] = pn[1] = 0; seq = 1;
        deafMs = 0;
        reg[0x100] = 0xEA;                                      // apagado
        const u32 cfg1 = (1u << 23) | (2u << 12) |
                         (k.chip == RTW_CHIP_TYPE_8822B || k.chip == RTW_CHIP_TYPE_8822C ? 1u << 27 : 0);
        for (int i = 0; i < 4; ++i) reg[0xF0 + i] = (u8)(cfg1 >> (8 * i));
        reg[0xFC] = k.id;
        g_log.clear();
        ini = std::string("ssid=Casa\r\npassword=") + kPass + "\r\n";
        MakeEfuse();
    }
    ~Rig() { free(w); }

    void MakeEfuse() {
        Frame log(c->logSize, 0xFF);
        for (u32 i = 0x10; i < 0x10 + 4 * 42; ++i) log[i] = 0x22;
        log[0xB8] = 0x7F; log[0xB9] = 0x21; log[0xBA] = 0x1A;
        log[0xBC] = 0; log[0xBD] = log[0xBE] = log[0xBF] = log[0xC0] = 0;
        log[0xC1] = c->combo ? 0x20 : 0x00;
        log[0xC3] = 0x00; log[0xC6] = log[0xC7] = 0; log[0xC9] = 0; log[0xCA] = c->rfe;
        log[0xD0] = log[0xD1] = 0x1A;
        if (!badMac) memcpy(&log[c->macOff], kMac, 6);
        efuse.assign(c->phySize, 0xFF);
        u32 n = 0;
        for (u32 b = 0; b * 8 < c->logSize; ++b) {
            bool used = false;
            for (int i = 0; i < 8; ++i) used = used || log[b * 8 + i] != 0xFF;
            if (!used) continue;
            efuse[n++] = (u8)(((b & 7) << 5) | 0x0F);
            efuse[n++] = (u8)((b >> 3) << 4);
            memcpy(&efuse[n], &log[b * 8], 8);
            n += 8;
        }
    }

    // --- Registros ---
    void OnWrite(u16 a, u32 len) {
        #define HIT(x) (a <= (x) && (x) < a + len)
        if (HIT(0x05)) {
            if (reg[5] & 1) reg[0x100] = 0;                     // encendido
            if (reg[5] & 2) { reg[0x100] = 0xEA; reg[0x81] = 0; }
            reg[5] &= (u8)~3;
        }
        if (HIT(0x30) && len == 4) {
            const u32 at = L32(&reg[0x30]) >> 8 & 0x3FF;
            if (!(reg[0x33] & 0x80)) { reg[0x30] = at < efuse.size() ? efuse[at] : 0xFF; reg[0x33] |= 0x80; }
        }
        if (HIT(0x03) && (reg[3] & 4)) {                        // arranca la CPU del chip
            if (!legacy && (reg[0x81] & 0x40) && !badFw) {
                reg[0x80] = 0x78; reg[0x81] = 0xC0;
                if (reg[0x1A0] == 0xFD) Feature();
            }
            if (legacy && (reg[0x80] & 2) && !badFw) reg[0x80] |= 0xC4;
        }
        if (HIT(0x205)) reg[0x205] &= 0x7F;
        if (legacy ? HIT(0x20A) : HIT(0x208)) reg[legacy ? 0x20A : 0x208] &= 0xFE;
        if (HIT(0x226)) reg[0x226] &= 0xFE;
        if (HIT(0x1E3)) reg[0x1E3] &= 0x3F;                     // LLT
        if (HIT(0x120B)) {
            reg[0x120B] &= 0x7F;
            reg[0x80] |= badFw ? 0x00 : 0x78;
        }
        if (HIT(0x670) && len == 4) cam[reg[0x670]] = L32(&reg[0x674]);
        for (u32 i = 0; i < 4; ++i) if (a == 0x1D0 + 4 * i && len == 4) {
            Frame m(&reg[a], &reg[a] + 4);
            Add(m, &reg[0x1F0 + 4 * i], 4);
            h2c.push_back(m);
            if (m[0] == 0x67 && answerBt) {                     // pregunta al Bluetooth y lo espera en el sitio
                const u8 a2[10] = { 0x0B, 0, 1, (u8)(m[1] >> 4), 0, 0, 0, 0, 0, 0 };
                rx.push_back(Wrap(Frame(a2, a2 + 10), false, 0, true));
                btAsked = true;
            }
        }
        if ((a == 0xC90 || (c->chip == RTW_CHIP_TYPE_8822C && a == 0x3C60)) && len == 4) {
            const u32 v = L32(&reg[a]);
            if (a == 0x3C60 || (v >> 20 & 0xFF) == 0x18) { radio = v & 0xFF; tuned.push_back(radio); }
        }
        if ((a == 0xC90 || a == 0xE90) && len == 4) {           // lectura directa de lo escrito
            const u32 v = L32(&reg[a]), at = (a == 0xC90 ? 0x2800 : 0x2C00) + (v >> 20 & 0xFF) * 4;
            for (int i = 0; i < 4; ++i) reg[at + i] = (u8)((v & 0xFFFFF) >> (8 * i));
        }
        if (legacy && HIT(REG_HSSI_READ)) {                     // aqui se lee pidiendo la direccion
            const u32 at = 0x2800 + reg[REG_HSSI_READ] * 4;
            memcpy(&reg[REG_SI_READ_A], &reg[at], 4); memcpy(&reg[REG_PI_READ_A], &reg[at], 4);
            memcpy(&reg[REG_SI_READ_B], &reg[at + 0x400], 4); memcpy(&reg[REG_PI_READ_B], &reg[at + 0x400], 4);
        }
        #undef HIT
    }
    void Feature() {
        reg[0x1A0] = 0x19;
        const bool two = c->chip != RTW_CHIP_TYPE_8821C;
        const u32 v = 0x4u | (7u << 16) | ((two ? 2u : 1u) << 19) | (3u << 26);
        for (int i = 0; i < 4; ++i) reg[0x1A6 + i] = (u8)(v >> (8 * i));
    }
    static bool Control(void* u, bool in, u16 a, u8* b, u16 len) {
        Rig* r = (Rig*)u;
        g_us += 125;
        if (r->unplugged) return false;
        if (r->stall) { g_us += 500000; return false; }
        if (a + len > 65536) return false;
        if (in) {
            r->reg[6] |= 2;
            r->reg[0x1703] |= 0x20;
            r->reg[0x1CC] = 0;
            memcpy(b, &r->reg[a], len);
            return true;
        }
        if (r->legacy && (r->reg[0x80] & 1) && a >= 0x1000 && a < 0x2000) {
            const u32 at = (r->reg[0x82] & 7) * 4096u + a - 0x1000;
            if (r->fwSeen.size() < at + len) r->fwSeen.resize(at + len);
            memcpy(&r->fwSeen[at], b, len);
            return true;
        }
        memcpy(&r->reg[a], b, len);
        r->OnWrite(a, len);
        return true;
    }
    static bool BulkOut(void* u, u8 ep, const u8* h, u32 hn, const u8* d, u32 n, u32 pad, bool isData) {
        Rig* r = (Rig*)u;
        if (r->unplugged) return false;
        if (r->refuse && isData) { --r->refuse; return false; }
        Sent s;
        s.ep = ep; s.desc.assign(h, h + hn); s.data.assign(d, d + n); s.pad = pad; s.isData = isData;
        const u32 qsel = L32(h + 4) >> 8 & 0x1F;
        if (qsel == 0x10) {
            r->reg[r->legacy ? 0x20A : 0x205] |= r->legacy ? 1 : 0x80;
            if (!r->legacy && (r->reg[0x80] & 1) && r->reg[0x81] != 0xC0) Add(r->fwSeen, d, n);
        }
        if (qsel == 0x13 && n > 3 && d[2] == 0x0E) {            // calibracion que hace el firmware
            const u32 done = 0xABCDE;
            for (int i = 0; i < 4; ++i) r->reg[0x2820 + i] = (u8)(done >> (8 * i));
            ++r->calibrations;
        }
        if (L32(h + 8) & (1u << 19)) {                          // pide aviso: el firmware dice si llego
            Frame c(12, 0);
            c[0] = r->legacy ? 0x03 : 0xFF;
            if (!r->legacy) c[2] = 0x0F;
            c[r->legacy ? 2 : 11] = r->eapolLost ? 0x80 : 0;
            c[r->legacy ? 8 : 10] = h[24];
            ++r->reports;
            r->rx.push_back(Wrap(c, false, 0, true));
        }
        r->sent.push_back(s);
        return true;
    }
    static void Peek(void* u) {
        Rig* r = (Rig*)u;
        for (size_t i = 0; i < r->rx.size(); ++i) RtwWifi_PeekRx(r->w, &r->rx[i][0], (u32)r->rx[i].size());
    }
    static bool Gone(void* u) { return ((Rig*)u)->unplugged; }
    static void Log(void*, bool e, const char* s) { g_log += e ? "[ERROR] " : ""; g_log += s; g_log += '\n'; }
    static bool Fallback(void*, u8 m[6]) { memcpy(m, kMac, 6); m[5] = 0x77; return true; }

    const char* Open() {
        const RtwChipFiles* f = RtwWifi_FilesFor(c->vid, c->pid, NULL);
        if (!f || f->chip != c->chip) return "archivos de otro chip";
        if (tables.empty()) tables = ReadAll((std::string("firmware\\wifi\\") + f->tables).c_str());
        if (fw.empty()) fw = ReadAll((std::string("firmware\\wifi\\") + f->firmware).c_str());
        if (tables.empty() || fw.empty()) return "faltan archivos";
        RtwWifiIo io = { this, Control, BulkOut, Peek, Gone, Log, Fallback };
        WifiRegDomain rd;
        WifiReg_Resolve(&rd, "MX", 0);
        return RtwWifi_Open(w, &io, f, &fw[0], (u32)fw.size(), &tables[0], (u32)tables.size(), &rd, bulkOuts);
    }

    // --- Red ---
    static bool Random(void*, u8* o, u32 n) { for (u32 i = 0; i < n; ++i) o[i] = (u8)(i * 7 + 3); return true; }
    static void State(void* u, u8 s, u8) { ((Rig*)u)->states.push_back(s); }
    static void RxEth(void* u, const u8* e, u32 n) { ((Rig*)u)->up.push_back(Frame(e, e + n)); }
    static bool Load(void* u, WifiIni* o) { WifiIni_Parse(((Rig*)u)->ini.c_str(), (u32)((Rig*)u)->ini.size(), o); return true; }
    bool StartNet() {
        WifiCoreHost h;
        memset(&h, 0, sizeof(h));
        h.ctx = this; h.random = Random; h.state = State; h.rx_eth = RxEth;
        WifiLinkHost l = { this, Load, Log };
        WifiRegDomain rd;
        WifiReg_Resolve(&rd, "MX", 0);
        return RtwWifi_StartNet(w, &h, &l, &rd, rtw_now_ms());
    }
    // Trama con el descriptor de recepcion de 24 bytes y los 32 de estado de la radio.
    static Frame Wrap(const Frame& mpdu, bool decrypted, u32 extra0 = 0, bool c2h = false) {
        const u32 len = (u32)mpdu.size() + (c2h ? 0 : 4);
        const u32 w0 = len | (c2h ? 0 : (4u << 16) | (1u << 26)) | (decrypted ? 4u << 20 : 0) | extra0;
        Frame f(24, 0);
        for (int i = 0; i < 4; ++i) f[i] = (u8)(w0 >> (8 * i));
        if (c2h) f[11] = 0x10;
        f[12] = 0x04;
        if (!c2h) { f.resize(24 + 32, 0); f[24] = 0x01; }
        f.resize(f.size() + (extra0 >> 24 & 3), 0x5A);          // hueco de alineacion
        Add(f, &mpdu[0], (u32)mpdu.size());
        if (!c2h) f.resize(f.size() + 4, 0xFC);
        while (f.size() & 7) f.push_back(0);
        return f;
    }
    void Mgmt(u8 fc, const u8* da, const u8* body, u32 n) {
        Frame f;
        f.push_back(fc); f.push_back(0); Add16(f, 0);
        Add(f, da, 6); Add(f, kAp, 6); Add(f, kAp, 6); Add16(f, (seq++ & 0xFFF) << 4);
        Add(f, body, n);
        rx.push_back(Wrap(f, false));
    }
    void Beacon() {
        const u8 r2[8] = { 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x18, 0x30, 0x48 }, r5[8] = { 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C };
        const u8 wmm[24] = { 0x00, 0x50, 0xF2, 0x02, 0x01, 0x01 }, ch = (u8)apChan, tim[4] = { 0, 1, 0, 0 };
        Frame b(8, 0);
        Add16(b, 100); Add16(b, 0x11);
        Ie(b, 0, "Casa", 4);
        Ie(b, 1, apChan > 14 ? r5 : r2, 8);
        if (apChan <= 14) Ie(b, 3, &ch, 1);
        Ie(b, 5, tim, 4);
        Add(b, kRsne, 22);
        if (apVht) {
            u8 ht[26] = { 0x6F, 0x00, 0x17, 0xFF, 0xFF }, hto[22] = { ch, 0x05 }, vht[12] = { 0x32, 0, 0, 0, 0xFA, 0xFF, 0, 0, 0xFA, 0xFF };
            const u8 vhto[5] = { 1, (u8)(ch + 6), 0, 0, 0 };
            Ie(b, 45, ht, 26); Ie(b, 61, hto, 22); Ie(b, 191, vht, 12); Ie(b, 192, vhto, 5);
        }
        Ie(b, 221, wmm, 24);
        Mgmt(0x80, kAll, &b[0], (u32)b.size());
    }
    // enc: 0 en claro, 1 a la consola, 2 a todos
    void Data(const u8* da, const u8* sa, u16 type, const u8* p, u32 n, int enc) {
        Frame f;
        f.push_back(0x88); f.push_back(enc ? 0x42 : 0x02); Add16(f, 0);
        Add(f, da, 6); Add(f, kAp, 6); Add(f, sa, 6); Add16(f, (seq++ & 0xFFF) << 4); Add16(f, 0);
        if (enc) {
            const u32 v = ++pn[enc - 1];
            const u8 h[8] = { (u8)v, (u8)(v >> 8), 0, (u8)(0x20 | (enc == 2 ? 0x40 : 0)), (u8)(v >> 16), 0, 0, 0 };
            Add(f, h, 8);
        }
        const u8 llc[8] = { 0xAA, 0xAA, 3, 0, 0, 0, (u8)(type >> 8), (u8)type };
        Add(f, llc, 8);
        Add(f, p, n);
        if (enc) f.resize(f.size() + 8, 0xEE);
        rx.push_back(Wrap(f, enc != 0));
    }
    void Step() {
        g_us += 2000;
        if (radio == apChan && g_us >= nextBeacon && w->running) { Beacon(); nextBeacon = g_us + 102400; }
        std::deque<Frame> b;
        b.swap(rx);
        // Agrupadas de dos en dos, como las entrega el chip.
        for (size_t i = 0; i < b.size(); ++i) {
            Frame x = b[i];
            if (i + 1 < b.size()) { ++i; Add(x, &b[i][0], (u32)b[i].size()); }
            RtwWifi_OnRx(w, &x[0], (u32)x.size());
        }
        RtwWifi_Tick(w, rtw_now_ms());
    }
    void Run(u32 ms) { for (u64 t = g_us + (u64)ms * 1000; g_us < t;) Step(); }
    bool Until(u8 st, u32 ms) { for (u64 t = g_us + (u64)ms * 1000; g_us < t && w->core.state != st;) Step(); return w->core.state == st; }
    // Ultima trama enviada con ese tipo (byte 0 de la cabecera 802.11).
    const Sent* Last(u8 fc) const {
        for (size_t i = sent.size(); i-- > 0;)
            if (!sent[i].data.empty() && sent[i].data[0] == fc && (L32(&sent[i].desc[4]) >> 8 & 0x1F) != 0x10) return &sent[i];
        return NULL;
    }
    u32 Eapol(u8* out) const {
        for (size_t i = sent.size(); i-- > 0;) {
            const Frame& f = sent[i].data;
            const u32 at = f.size() > 34 && (f[1] & 0x40) ? 34 : 26;
            if (f.size() < at + 12 || f[0] != 0x88 || f[at + 6] != 0x88 || f[at + 7] != 0x8E) continue;
            memcpy(out, &f[at + 8], f.size() - at - 8);
            return (u32)f.size() - at - 8;
        }
        return 0;
    }
    bool Join() {
        if (!Until(WIFI_ST_AUTH, 20000)) return false;
        Run(10 + deafMs);
        if (!Last(0xB0)) return false;
        const u8 au[6] = { 0, 0, 2, 0, 0, 0 };
        Mgmt(0xB0, kMac, au, 6);
        if (!Until(WIFI_ST_ASSOC, 1000)) return false;
        Run(10);
        Frame b;
        Add16(b, 0x11); Add16(b, 0); Add16(b, 0xC005);
        const u8 rates[2] = { 0x82, 0x84 };
        Ie(b, 1, rates, 2);
        if (apVht) {
            u8 ht[26] = { 0x6F, 0x00, 0x17, 0xFF, 0xFF }, hto[22] = { (u8)apChan, 0x05 }, vht[12] = { 0x32, 0, 0, 0, 0xFA, 0xFF, 0, 0, 0xFA, 0xFF };
            const u8 vhto[5] = { 1, (u8)(apChan + 6), 0, 0, 0 };
            Ie(b, 45, ht, 26); Ie(b, 61, hto, 22); Ie(b, 191, vht, 12); Ie(b, 192, vhto, 5);
        }
        const u8 wmm[24] = { 0x00, 0x50, 0xF2, 0x02, 0x01, 0x01 };
        Ie(b, 221, wmm, 24);
        Mgmt(0x10, kMac, &b[0], (u32)b.size());
        if (!Until(WIFI_ST_HANDSHAKE, 1000)) return false;
        WifiPbkdf2 j;
        Wifi_Pbkdf2Begin(&j, (const u8*)kPass, sizeof(kPass) - 1, (const u8*)"Casa", 4, 4096, 32);
        while (!Wifi_Pbkdf2Step(&j, 4096)) {}
        memcpy(pmk, j.out, 32);
        if (wrongKey) pmk[0] ^= 1;
        ap.Init(kAp, kMac, pmk, kRsne, 22);
        u8 m[600], e[2400];
        u32 n = ap.M1(m);
        Data(kMac, kAp, 0x888E, m, n, 0);
        Run(20);
        n = Eapol(e);
        if (!ap.TakeM2(e, n, w->core.rsne, w->core.rsneLen)) return false;
        n = ap.M3(m);
        Data(kMac, kAp, 0x888E, m, n, 0);
        Run(60);
        n = Eapol(e);
        return ap.TakeReply(e, n, 0x030A) && w->core.state == WIFI_ST_CONNECTED;
    }
    // El simulador no hace las calibraciones analogicas del RTL8822C.
    bool Trouble() const {
        std::string l = g_log;
        static const char* const skip[] = { "failed to wait for dack ready", "failed to write IQ vector to hardware" };
        for (int i = 0; i < 2; ++i) for (size_t at; (at = l.find(skip[i])) != std::string::npos;) l.erase(at, strlen(skip[i]));
        const bool bad = l.find("aviso interno") != std::string::npos || l.find("failed") != std::string::npos ||
                         l.find("fallido") != std::string::npos;
        while (l.find("\n\n") != std::string::npos) l.erase(l.find("\n\n"), 1);
        if (bad) printf("  chip %u:\n%s", c->chip, l.c_str());
        return bad;
    }
    bool Logged(const char* s) const { return g_log.find(s) != std::string::npos; }
};

// La suma cubre 32 bytes; en el RTL8822C, el descriptor entero.
static bool ChecksumOk(const ChipCase& k, const Frame& d) {
    u32 x = 0;
    const u32 n = k.chip == RTW_CHIP_TYPE_8822C ? (u32)d.size() : 32u;
    for (u32 i = 0; i + 1 < n; i += 2) x ^= L16(&d[i]);
    return x == 0;
}

// --- Eleccion del chip ------------------------------------------------------------
static void TestPick() {
    int count = 0, mine = 0, wrong = 0, files = 0;
    const WifiDevice* t = Wifi_Table(&count);
    static const struct { u8 db, chip; } map[] = {
        { WIFI_CHIP_RTL8821C, RTW_CHIP_TYPE_8821C }, { WIFI_CHIP_RTL8822B, RTW_CHIP_TYPE_8822B },
        { WIFI_CHIP_RTL8822C, RTW_CHIP_TYPE_8822C }, { WIFI_CHIP_RTL8812A, RTW_CHIP_TYPE_8812A },
        { WIFI_CHIP_RTL8821A, RTW_CHIP_TYPE_8821A } };
    int per[5] = { 0 };
    for (int i = 0; i < count; ++i) {
        bool amb = false;
        const RtwChipFiles* f = RtwWifi_FilesFor(t[i].vid, t[i].pid, &amb);
        const bool wifi = t[i].family == WIFI_FAM_REALTEK && t[i].ifClass == 0xFF;
        if (wifi != (f != NULL)) ++wrong;
        if (amb != (t[i].altChip != WIFI_CHIP_NONE)) ++wrong;
        if (!f) continue;
        ++mine;
        for (int k = 0; k < 5; ++k) if (map[k].db == t[i].chip) { ++per[k]; if (f->chip != map[k].chip) ++wrong; }
    }
    ck(wrong == 0 && mine > 60, "cada VID:PID de la tabla va a su chip");
    ck(per[0] && per[1] && per[2] && per[3] && per[4], "hay adaptadores de los cinco chips");
    ck(!RtwWifi_FilesFor(0x0BDA, 0x1A2B, NULL) && !RtwWifi_FilesFor(0x0BDA, 0xC822, NULL) && !RtwWifi_FilesFor(0x0BDA, 0x8771, NULL) &&
       !RtwWifi_FilesFor(0xA69C, 0x8D81, NULL) && !RtwWifi_FilesFor(0x0E8D, 0x7961, NULL) && !RtwWifi_FilesFor(0x0BDA, 0x1234, NULL),
       "ni el CD, ni los Bluetooth, ni otras marcas, ni desconocidos");
    bool amb = false;
    const RtwChipFiles* f = RtwWifi_FilesFor(0x13B1, 0x0043, &amb);
    ck(f && amb && RtwWifi_FilesForChipId(0x13)->chip == RTW_CHIP_TYPE_8822C && RtwWifi_FilesForChipId(0x0A)->chip == RTW_CHIP_TYPE_8822B,
       "13B1:0043 se decide por el registro del chip");
    ck(!RtwWifi_FilesForChipId(0x00) && !RtwWifi_FilesForChipId(0xFF) && !RtwWifi_FilesForChipId(0x08), "chip desconocido");
    for (int k = 0; k < kChipCount; ++k) {
        const RtwChipFiles* x = RtwWifi_FilesForChipId(kChips[k].id);
        const RtwChipFiles* y = RtwWifi_FilesFor(kChips[k].vid, kChips[k].pid, NULL);
        ck(x && x == y && x->chip == kChips[k].chip, "el registro y el VID:PID dicen el mismo chip");
        const Frame tb = ReadAll((std::string("firmware\\wifi\\") + x->tables).c_str());
        const Frame fw = ReadAll((std::string("firmware\\wifi\\") + x->firmware).c_str());
        files += tb.size() > 1000 && fw.size() > 10000;
        for (int j = 0; j < kChipCount; ++j) {
            Frame copy = tb;
            const char* bad = rtw_tables_load(kChips[j].chip, &copy[0], (u32)copy.size());
            ck((bad == NULL) == (j == k), "las tablas solo valen para su chip");
            rtw_tables_unload(kChips[j].chip);
        }
    }
    ck(files == 5, "estan los diez archivos");
}

static void TestTables() {
    const Frame good = ReadAll("firmware\\wifi\\rtw8821c_tables.bin");
    Rng r(0x8821u);
    int accepted = 0;
    for (int i = 0; i < 400; ++i) {
        Frame x = good;
        if (i & 1) x.resize(r.Next() % x.size());
        else x[r.Next() % x.size()] ^= (u8)(1 + r.Next() % 255);
        if (!rtw_tables_load(RTW_CHIP_TYPE_8821C, x.empty() ? NULL : &x[0], (u32)x.size())) ++accepted;
        rtw_tables_unload(RTW_CHIP_TYPE_8821C);
    }
    ck(accepted == 0, "tablas cortadas o cambiadas en un byte");
    const u32 lic = L32(&good[24]), licLen = L32(&good[28]);
    ck(lic + licLen <= good.size() && std::string((const char*)&good[lic], licLen).find("Realtek") != std::string::npos, "las tablas llevan su aviso de licencia");
}

// --- Arranque ---------------------------------------------------------------------
static void TestBoot(const ChipCase& k) {
    const int before = g_allocs;
    Rig r(k);
    const char* bad = r.Open();
    if (bad) printf("  chip %u: %s\n%s", k.chip, bad, g_log.c_str());
    ck(!bad && r.w->started, "arranca");
    if (bad) { RtwWifi_Close(r.w); return; }
    ck(memcmp(r.w->mac, kMac, 6) == 0 && memcmp(&r.reg[0x610], kMac, 6) == 0, "MAC del efuse, y escrita en el chip");
    ck(r.w->dev.efuse.rfe_option == k.rfe && r.w->dev.efuse.crystal_cap == 0x21, "efuse: tipo de radio y cristal");
    const u32 head = r.legacy ? 32 : 64;
    bool same = r.fwSeen.size() >= r.fw.size() - head;
    // Cada arranque carga el firmware dos veces: al leer el efuse y al encender.
    for (size_t i = 0; same && i < r.fwSeen.size(); ++i) same = r.fwSeen[i] == r.fw[head + i % (r.fw.size() - head)];
    ck(same && r.fwSeen.size() % (r.fw.size() - head) == 0, "el firmware llega entero y en orden");
    bool sums = true, extra = true, eps = true;
    for (size_t i = 0; i < r.sent.size(); ++i) {
        const Sent& s = r.sent[i];
        sums = sums && ChecksumOk(k, s.desc) && L16(&s.desc[0]) == s.data.size() + s.pad;
        extra = extra && (s.desc.size() + s.data.size() + s.pad) % 512 != 0 && s.pad <= 1;
        eps = eps && s.ep < k.outs;
    }
    ck(sums, "descriptores: longitud y suma en little-endian");
    ck(extra, "ninguna transferencia acaba justo en 512");
    ck(eps, "solo salidas que existen");
    ck((r.w->dev.efuse.btcoex != 0) == k.combo, "convivencia con Bluetooth solo en los combos");
    ck(!r.Trouble(), "sin errores en el log");
    RtwWifi_Close(r.w);
    ck(g_allocs == before && r.reg[0x100] == 0xEA, "al cerrar: apagado y sin memoria pendiente");
    RtwWifi_Close(r.w);
    ck(g_allocs == before, "cerrar dos veces no hace nada");
}

// --- Red ----------------------------------------------------------------------------
static void TestNet(const ChipCase& k, int chan) {
    const int before = g_allocs;
    Rig r(k);
    r.apChan = chan;
    r.apVht = chan > 14;
    ck(!r.Open() && r.StartNet(), "red en marcha");
    ck(r.w->drv.info.style == WIFI_HAL_SOFTMAC && r.w->drv.info.caps == (WIFI_CAP_2G | WIFI_CAP_5G | WIFI_CAP_HW_CCMP | WIFI_CAP_MFP), "lo que anuncia el driver");
    const bool joined = r.Join();
    if (!joined) printf("  chip %u canal %d: estado %u\n%s", k.chip, chan, r.w->core.state, g_log.c_str());
    ck(joined, "busca, se asocia y termina el saludo WPA2");
    if (!joined) { RtwWifi_Close(r.w); return; }
    bool had2 = false, had5 = false;
    for (size_t i = 0; i < r.tuned.size(); ++i) { had2 = had2 || r.tuned[i] == 1; had5 = had5 || r.tuned[i] == 36; }
    ck(had2 && had5, "la busqueda pasa por las dos bandas");
    ck(r.radio == (chan > 14 ? chan + 6 : chan), "la radio queda en el centro del canal");
    ck(memcmp(&r.reg[0x618], kAp, 6) == 0 && L16(&r.reg[0x6A8]) == 5 && (r.reg[0x102] & 3) == 2, "BSSID, AID y asociado en el chip");

    // El saludo sale con prioridad de voz, velocidad basica y aviso de entrega.
    int eapol = 0;
    bool prio = true, plain = true;
    for (size_t i = 0; i < r.sent.size(); ++i) {
        const Sent& s = r.sent[i];
        if (s.data.size() < 34 || (s.data[0] & 0x0C) != 0x08 || s.data[32] != 0x88 || s.data[33] != 0x8E) continue;
        ++eapol;
        prio = prio && (L32(&s.desc[4]) >> 8 & 0x1F) == 7 && s.data[24] == 7;
        // w5: ancho en 5-6, LDPC en 7 y STBC en 8-9; w4: 6 Mb/s
        plain = plain && (L32(&s.desc[20]) >> 5 & 0x1F) == 0 && (L32(&s.desc[16]) & 0x7F) == 4u &&
                (L32(&s.desc[12]) & (1u << 8)) && ChecksumOk(k, s.desc);
    }
    ck(eapol == 2 && r.reports == 2 && prio, "saludo: M2 y M4 en la cola de voz, con aviso");
    ck(plain, "saludo: velocidad basica, sin ajustes de los datos");
    ck(g_log.find("Saludo: respuesta recibida") != std::string::npos, "saludo: el aviso llega al log");

    // Claves en la CAM: 4.. la de la consola, 1 la de grupo.
    const u32 pw = 4 << 3, gr = 1 << 3;
    ck(r.cam[pw] == (0x8010u | (kAp[0] << 16) | ((u32)kAp[1] << 24)) && r.cam[pw + 1] == L32(kAp + 2), "CAM: direccion, AES y valida");
    ck((r.cam[gr] & 0xFFFF) == 0x8051u && r.cam[gr + 1] == 0xFFFFFFFFu, "CAM: clave de grupo");
    bool keys = true;
    for (u32 i = 0; i < 4; ++i) keys = keys && r.cam[pw + 2 + i] == L32(r.ap.ptk + 32 + 4 * i) && r.cam[gr + 2 + i] == 0x61616161u;
    ck(keys, "CAM: claves en el orden del chip");

    // Envio: descriptor y cabecera CCMP.
    Frame e;
    Add(e, kPc, 6); Add(e, kMac, 6); e.push_back(8); e.push_back(0);
    e.resize(14 + 100, 0x42);
    r.sent.clear();
    ck(RtwWifi_SendEthernet(r.w, &e[0], (u32)e.size(), rtw_now_ms()) && r.sent.size() == 1 && r.sent[0].isData, "datos al adaptador");
    if (r.sent.size() == 1) {
        const Sent& s = r.sent[0];
        const u32 w1 = L32(&s.desc[4]), w3 = L32(&s.desc[12]);
        ck(L16(&s.desc[0]) == s.data.size() && s.desc[2] == s.desc.size() && s.data.size() == 26 + 8 + 8 + 100, "descriptor: tamano y desplazamiento, sin MIC");
        ck((w1 >> 22 & 3) == 3 && (w1 >> 8 & 0x1F) == 0, "descriptor: AES y cola de datos");
        ck(!(w3 & (1 << 8)), "la velocidad la elige el firmware");
        ck((s.data[1] & 0x40) && (s.data[29] & 0x20) && s.data[26] != 0 && !s.data[27], "cabecera CCMP");
        ck(ChecksumOk(k, s.desc), "suma del descriptor");
        const u32 bw = L32(&s.desc[20]) >> 5 & 3;
        ck(bw == (chan > 14 ? 2u : 0u), "ancho: 80 MHz en 5 GHz, 20 en 2.4");
    }
    for (u32 pay = 400; pay < 440; ++pay) {
        e.resize(14 + pay, 0x42);
        RtwWifi_SendEthernet(r.w, &e[0], (u32)e.size(), rtw_now_ms());
    }
    int padded = 0;
    bool aligned = true, pnOk = true;
    for (size_t i = 0; i < r.sent.size(); ++i) {
        const Sent& s = r.sent[i];
        padded += s.pad;
        aligned = aligned && (s.desc.size() + s.data.size() + s.pad) % 512 != 0 && L16(&s.desc[0]) == s.data.size() + s.pad;
        pnOk = pnOk && s.data[26] == r.sent[0].data[26] + i;
    }
    ck(padded == 1 && aligned, "un byte de mas solo cuando tocaria un paquete vacio");
    ck(pnOk, "PN seguidos");

    // Sin hueco en el USB: se guardan 32 y salen en orden.
    r.sent.clear();
    r.refuse = 1000000;
    int queued = 0;
    for (int i = 0; i < 40; ++i) queued += RtwWifi_SendEthernet(r.w, &e[0], 114, rtw_now_ms());
    ck(r.sent.empty() && queued == 32 && r.w->stats.txFull == 8, "cola llena: descarta y lo cuenta");
    r.refuse = 0;
    r.Run(10);
    bool order = r.sent.size() >= 32;
    for (size_t i = 1; order && i < 32; ++i) order = L16(&r.sent[i].data[26]) > L16(&r.sent[i - 1].data[26]);
    ck(order && r.w->txCount == 0, "al haber hueco salen todas y en orden");

    // Recepcion descifrada por el chip, repetida, danada y de grupo.
    u8 p[1400];
    memset(p, 0x37, sizeof(p));
    r.up.clear();
    r.Data(kMac, kPc, 0x0800, p, sizeof(p), 1);
    const Frame again = r.rx.back();
    r.Data(kAll, kPc, 0x0806, p, 28, 2);
    r.Run(4);
    ck(r.up.size() == 2 && r.up[0].size() == 14 + sizeof(p) && r.up[0][14 + 1399] == 0x37 && memcmp(&r.up[0][0], kMac, 6) == 0 &&
       memcmp(&r.up[0][6], kPc, 6) == 0 && r.up[1].size() >= 14 + 28, "llega sin FCS, MIC ni cabecera CCMP");
    r.up.clear();
    r.rx.push_back(again);
    r.Data(kMac, kPc, 0x0800, p, 60, 1);
    r.rx.back()[1] |= 0x40;                                     // CRC malo
    r.Data(kMac, kPc, 0x0800, p, 60, 1);
    r.rx.back()[1] |= 0x80;                                     // MIC malo
    r.Data(kMac, kPc, 0x0800, p, 60, 1);
    r.rx.back()[3] |= 0x08;                                     // sin descifrar
    r.Run(8);
    ck(r.up.empty() && r.w->stats.rxBad == 2, "repetida, danada o sin descifrar: fuera");
    // Block Ack: se acepta, se ordena y un BAR salta la que falta.
    if (chan > 14) {
        r.sent.clear();
        r.up.clear();
        const u32 starts = r.w->core.stats.baStarts;
        const u8 ask[9] = { 3, 0, 7, 0x03, 0x10, 0, 0, 0, 0x50 };       // desde 0x500
        r.Mgmt(0xD0, kMac, ask, sizeof(ask));
        r.Run(4);
        bool yes = false;
        for (size_t i = 0; i < r.sent.size(); ++i) {
            const Frame& d = r.sent[i].data;
            yes = yes || (d.size() == 33 && d[0] == 0xD0 && d[24] == 3 && d[25] == 1 && d[26] == 7 && !d[27] && !d[28]);
        }
        ck(yes && r.w->core.stats.baStarts == starts + 1, "Block Ack aceptado");
        static const u16 order[4] = { 0x500, 0x503, 0x501, 0x504 };
        std::vector<Frame> made;
        for (int i = 0; i < 5; ++i) {
            r.Data(kMac, kPc, 0x0800, p, 60 + i, 1);
            Frame x = r.rx.back();
            r.rx.pop_back();
            x[56 + 22] = (u8)((0x500 + i) << 4);
            x[56 + 23] = (u8)((0x500 + i) >> 4);
            made.push_back(x);
        }
        for (int i = 0; i < 4; ++i) r.rx.push_back(made[order[i] - 0x500]);
        r.Run(4);
        ck(r.up.size() == 2, "Block Ack: las adelantadas esperan");
        Frame bar(20, 0);
        bar[0] = 0x84; bar[16] = 0x04; bar[18] = 0x30; bar[19] = 0x50;
        memcpy(&bar[4], kMac, 6);
        memcpy(&bar[10], kAp, 6);
        r.rx.push_back(Rig::Wrap(bar, false));
        r.Run(4);
        ck(r.up.size() == 4 && r.up[2].size() == 14 + 63 && r.up[3].size() == 14 + 64, "BAR del AP: salen en orden");
        const u8 end[6] = { 3, 2, 0, 0x08, 1, 0 };
        r.Mgmt(0xD0, kMac, end, sizeof(end));
        r.Run(4);
    }
    r.up.clear();
    r.Data(kMac, kPc, 0x0800, p, 60, 1);
    Frame shifted = r.rx.back();
    r.rx.back() = Rig::Wrap(Frame(shifted.begin() + 56, shifted.begin() + 56 + (L16(&shifted[0]) & 0x3FFF) - 4), true, 2u << 24);
    r.Run(4);
    ck(r.up.size() == 1, "hueco de alineacion del chip");

    // Basura del USB: nada de leer fuera del bufer.
    Rng rnd(0x88u + k.chip);
    static Guarded g;
    const u32 rxBefore = (u32)r.up.size();
    for (int i = 0; i < 3000; ++i) {
        Frame x = again;
        for (int j = 0; j < 4; ++j) x[rnd.Next() % 60] = (u8)rnd.Next();
        x[11] &= (u8)~0x10;
        const u32 n = rnd.Next() % x.size() & ~3u;
        RtwWifi_OnRx(r.w, g.Put(&x[0], n), n);
        RtwWifi_PeekRx(r.w, g.Put(&x[0], n), n);
    }
    ck(r.w->core.state == WIFI_ST_CONNECTED && r.up.size() == rxBefore, "descriptores al azar");

    // Un minuto conectado con trafico: los trabajos periodicos no fallan.
    g_log.clear();
    r.h2c.clear();
    for (int i = 0; i < 60; ++i) { RtwWifi_SendEthernet(r.w, &e[0], 114, rtw_now_ms()); r.Data(kMac, kPc, 0x0800, p, 500, 1); r.Run(1000); }
    ck(r.w->core.state == WIFI_ST_CONNECTED && !r.h2c.empty() && !r.Trouble(), "un minuto conectado");

    RtwWifi_StopNet(r.w);
    ck(!(r.cam[pw] & 0x8000) && !(r.cam[gr] & 0x8000), "al parar se borran las claves");
    RtwWifi_Close(r.w);
    ck(g_allocs == before, "sin memoria pendiente");
}

// Convivencia: el Bluetooth cuenta lo que hace y el driver reparte la radio.
// Clave mala, o respuesta que no llega al punto de acceso: no se dice lo mismo.
static void TestHandshake(const ChipCase& k, bool lost) {
    Rig r(k);
    r.apChan = 6;
    r.wrongKey = true;
    r.eapolLost = lost;
    ck(!r.Open() && r.StartNet() && !r.Join() && r.w->core.state == WIFI_ST_HANDSHAKE &&
       r.reports >= 1, "el M3 no llega");
    r.Run(9000);
    int slow = 0, ofdm = 0;
    for (size_t i = 0; i < r.sent.size(); ++i) {
        const Sent& s = r.sent[i];
        if ((L32(&s.desc[4]) >> 8 & 0x1F) != 7) continue;
        ++((L32(&s.desc[16]) & 0x7F) == 4 ? ofdm : slow);
    }
    ck(r.reports == (lost ? 13 : 1) && ofdm == r.reports && slow == 0, "perdida: se repite, a 6 Mb/s");
    ck(r.w->core.state != WIFI_ST_CONNECTED &&
       (g_log.find("clave incorrecta") == std::string::npos) == lost &&
       (g_log.find("el saludo WPA2 no termino") != std::string::npos) == lost, "motivo segun si el M2 llego");
    RtwWifi_Close(r.w);
}

static void TestCoex(const ChipCase& k) {
    Rig r(k);
    ck(!r.Open() && r.StartNet() && r.Join(), "conectado");
    rtw_coex_stat& st = r.w->dev.coex.stat;
    r.h2c.clear();
    // Musica por A2DP con el enlace ocupado, avisado por el propio Bluetooth.
    u8 info[9] = { 0x09, 0, 0x02, 0x49, 0x20, 0x30, 0x20, 0, 0 };
    for (int i = 0; i < 6; ++i) { r.rx.push_back(Rig::Wrap(Frame(info, info + 9), false, 0, true)); r.Run(100); }
    ck(st.bt_link_exist && st.bt_a2dp_exist && !st.bt_disabled, "ve el A2DP");
    int tdma = 0;
    for (size_t i = 0; i < r.h2c.size(); ++i) tdma += r.h2c[i][0] == 0x60;
    ck(tdma > 0, "reparte la radio (H2C 0x60)");
    // Otra pregunta: la respuesta se atiende en la espera y no se repite despues.
    r.btAsked = false;
    g_log.clear();
    for (int i = 0; i < 6; ++i) { info[5] ^= 1; r.rx.push_back(Rig::Wrap(Frame(info, info + 9), false, 0, true)); r.Run(50); }
    ck(r.btAsked && !r.Logged("time out"), "la respuesta del Bluetooth llega a tiempo");
    r.answerBt = false;
    const u64 t0 = g_us;
    for (int i = 0; i < 30; ++i) { info[5] ^= 1; r.rx.push_back(Rig::Wrap(Frame(info, info + 9), false, 0, true)); r.Run(50); }
    ck(g_us - t0 < 4000000 && r.w->core.state == WIFI_ST_CONNECTED, "sin respuesta sigue la red");
    RtwWifi_Close(r.w);
}

// Lo que va al punto de acceso para conectar sale a 6 Mb/s en las dos bandas, tambien al repetirlo.
static void TestJoinRate(const ChipCase& k, int chan, u32 lost) {
    Rig r(k);
    r.apChan = chan;
    r.apVht = chan > 14;
    r.deafMs = 250 * lost + 20;
    ck(!r.Open() && r.StartNet() && r.Join(), "conecta aunque se pierda alguna");
    u32 auths = 0, assocs = 0, probes = 0;
    bool fast = true, scan = true;
    for (size_t i = 0; i < r.sent.size(); ++i) {
        const Sent& s = r.sent[i];
        const u32 q = L32(&s.desc[4]) >> 8 & 0x1F, id = L32(&s.desc[4]) >> 16 & 0x1F, rate = L32(&s.desc[16]) & 0x7F;
        if (q != 0x12 || s.data.size() < 24) continue;
        if (s.data[4] == 0xFF) {
            ++probes;
            scan = scan && ((rate == 0 && id == RTW_RATEID_B_20M) || (rate == 4 && id == RTW_RATEID_G));
            continue;
        }
        if (s.data[0] == 0xB0) ++auths; else if (s.data[0] == 0x00) ++assocs;
        fast = fast && rate == 4 && id == RTW_RATEID_G;
    }
    ck(auths == lost + 1 && assocs == 1 && fast, "conexion: a 6 Mb/s");
    ck(probes != 0 && scan, "busqueda: como antes");
    RtwWifi_Close(r.w);
}

// --- Fallos ---------------------------------------------------------------------------
static void TestFailures(const ChipCase& k) {
    const int before = g_allocs;
    {
        Rig r(k);
        r.badMac = true;
        r.MakeEfuse();
        ck(!r.Open() && r.w->mac[5] == 0x77 && r.Logged("no trae MAC propia"), "efuse sin MAC: una local");
        r.StartNet();
        r.Run(300);
        // Desenchufado a media busqueda.
        r.unplugged = g_gone = true;
        const u64 t0 = g_us;
        r.Run(20);
        RtwWifi_StopNet(r.w);
        RtwWifi_Close(r.w);
        g_gone = false;
        ck(g_us - t0 < 300000, "desenchufar no deja esperas largas");
    }
    {
        Rig r(k);
        ck(!r.Open() && r.StartNet(), "arranca");
        r.stall = true;
        const u64 t0 = g_us;
        for (int i = 0; i < 2000 && !RtwWifi_Failed(r.w); ++i) r.Step();
        ck(RtwWifi_Failed(r.w) && g_us - t0 < 15000000 && r.Logged("no contesta"), "un USB mudo se da por perdido pronto");
        RtwWifi_Close(r.w);
    }
    {
        Rig r(k);
        r.badFw = true;
        const u64 t0 = g_us;
        ck(r.Open() != NULL && g_us - t0 < 60000000, "firmware que no arranca: error y plazo");
        RtwWifi_Close(r.w);
    }
    {
        Rig r(k);
        r.fw = ReadAll((std::string("firmware\\wifi\\") + RtwWifi_FilesForChip(k.chip)->firmware).c_str());
        r.fw.resize(40);
        ck(r.Open() != NULL, "firmware cortado");
        RtwWifi_Close(r.w);
        Rig x(k);
        x.tables.assign(100, 0);
        ck(x.Open() != NULL, "tablas que no lo son");
        RtwWifi_Close(x.w);
        Rig o(k);
        o.bulkOuts = 0;
        ck(o.Open() != NULL, "sin salidas USB");
        RtwWifi_Close(o.w);
    }
    for (int n = 0; n < 6; ++n) {
        Rig r(k);
        g_allocFail = n;
        const char* bad = r.Open();
        g_allocFail = -1;
        (void)bad;
        RtwWifi_Close(r.w);
    }
    ck(g_allocs == before, "ningun fallo deja memoria pendiente");
}

// Reparto de interfaces de un combo: 0 y 1 Bluetooth, 2 Wi-Fi.
static void TestUsb() {
    const u8 wifi[] = { 9, 4, 2, 0, 5, 0xFF, 0xFF, 0xFF, 0, 7, 5, 0x84, 2, 0, 2, 0, 7, 5, 0x05, 2, 0, 2, 0,
                        7, 5, 0x06, 2, 0, 2, 0, 7, 5, 0x87, 3, 0x40, 0, 3, 7, 5, 0x08, 2, 0, 2, 0 };
    WifiUsbEndpoints e;
    ck(WifiUsb_ParseInterface(wifi, sizeof(wifi), &e) && e.ifNum == 2 && e.in[0] == 0x84 && e.outCount == 3 && e.out[0] == 5 &&
       e.out[1] == 6 && e.out[2] == 8, "endpoints en el orden del descriptor");
    int ok = 0;
    for (u32 n = 0; n < sizeof(wifi); ++n) {
        static Guarded g;
        ok += WifiUsb_ParseInterface(g.Put(wifi, n), n, &e) && e.outCount > 3;
    }
    ck(ok == 0, "descriptor cortado");
    const WifiDevice* cd = Wifi_FindDevice(0x0BDA, 0x1A2B);
    ck(cd && (cd->flags & WIFI_F_STORAGE) && !(cd->flags & WIFI_F_WIFI_ONLY) && cd->ifClass == 8 && !Wifi_FindDevice(0x0BDA, 0xA192),
       "0BDA:1A2B se cambia de modo tambien con wifi=0; A192 (RTL8192FU) no");
}

int main() {
    TestPick();
    TestTables();
    TestUsb();
    for (int i = 0; i < kChipCount; ++i) {
        TestBoot(kChips[i]);
        TestNet(kChips[i], 6);
        TestNet(kChips[i], 36);
        TestHandshake(kChips[i], false);
        TestHandshake(kChips[i], true);
        if (kChips[i].combo) TestCoex(kChips[i]);
        TestFailures(kChips[i]);
        TestJoinRate(kChips[i], 6, 0);
        TestJoinRate(kChips[i], 6, 3);
        TestJoinRate(kChips[i], 36, 1);
    }
    printf("test_wifi_rtw88: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
