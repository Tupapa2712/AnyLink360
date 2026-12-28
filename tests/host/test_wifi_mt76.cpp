// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W7: drivers MediaTek portados de mt76 (MT7921AU y MT7612U), con un chip
// simulado al otro lado del USB. Los bytes esperados de descriptores y ordenes
// estan escritos aqui a mano a partir de las estructuras de mt76 (commit
// ddead0a725de), no calculados con el codigo que se prueba. Usa el firmware real de
// firmware\wifi. Comprueba lo que el driver manda; no que el chip real responda igual.
#include <deque>
#include <map>
#include <string>
#include <vector>
#include "wifi_sim_ap.h"
#include "../../src/wifi/mt76/mt_wifi.h"
#undef min
#undef max
#include "../../src/wifi/wifi_device_db.h"

typedef std::vector<u8> Frame;
static const u8 kMac[6] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };
static const u8 kSpare[6] = { 0x02, 0x77, 0x77, 0x77, 0x77, 0x77 };
static const u8 kAp[6]  = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const u8 kPc[6]  = { 0x02, 0x01, 0x02, 0x03, 0x04, 0x05 };
static const u8 kAll[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static const char kPass[] = "Zorro-Lunar_77";
static const u8 kRsne[22] = { 0x30, 20, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 2, 0, 0 };
static const u8 kWmm[24] = { 0x00, 0x50, 0xF2, 0x02, 0x01, 0x01 };

static void Add(Frame& f, const void* p, u32 n) { const u8* b = (const u8*)p; f.insert(f.end(), b, b + n); }
static void Add16(Frame& f, u32 v) { f.push_back((u8)v); f.push_back((u8)(v >> 8)); }
static void Add32(Frame& f, u32 v) { Add16(f, v); Add16(f, v >> 16); }
static void Ie(Frame& f, u8 id, const void* p, u32 n) { f.push_back(id); f.push_back((u8)n); Add(f, p, n); }
static u32 L16(const u8* p) { return p[0] | (p[1] << 8); }
static u32 L32(const u8* p) { return L16(p) | (L16(p + 2) << 16); }
static u32 B32(const u8* p) { return ((u32)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static Frame ReadAll(const std::string& path) {
    Frame f;
    FILE* h = fopen(path.c_str(), "rb");
    if (!h) return f;
    u8 b[4096];
    for (size_t n; (n = fread(b, 1, sizeof(b), h)) != 0;) Add(f, b, (u32)n);
    fclose(h);
    return f;
}
static std::string Z(int n) { return std::string(n * 2, '0'); }     // n bytes a cero

// Compara con el hexadecimal esperado y, si no cuadra, ensena los dos.
static void Hex(const Frame& f, const std::string& hex, const char* what) {
    const Bytes want(hex.c_str());
    const bool ok = f.size() == want.n && (want.n == 0 || memcmp(&f[0], want.d, want.n) == 0);
    ck(ok, what);
    if (ok) return;
    printf("  hay  ");
    for (size_t i = 0; i < f.size(); ++i) printf("%02x%s", f[i], i % 4 == 3 ? " " : "");
    printf("\n  toca ");
    for (u32 i = 0; i < want.n; ++i) printf("%02x%s", want.d[i], i % 4 == 3 ? " " : "");
    printf("\n");
}

struct Sent { u8 ep; Frame head, data; u32 pad; bool isData; Frame All() const { Frame f = head; Add(f, data.empty() ? NULL : &data[0], (u32)data.size()); f.resize(f.size() + pad, 0); return f; } };
struct Load { u32 addr, len, mode; Frame data; };
struct Req { u8 type, req; u16 value, index; Frame data; };
struct Mcu { u32 cmd; u8 seq; Frame body; };        // cmd: cid | ext << 8 | uni << 16

struct Rig {
    bool c2;                        // MT7921; si no, MT7612U
    MtWifi* w;
    u64 us;
    std::map<u32, u32> reg, uhw, cfg;   // MT7921; x2: reg y cfg
    std::vector<Req> writes;
    std::vector<Sent> sent;
    std::vector<Load> loads;
    std::vector<Mcu> mcu;
    std::deque<Frame> rx, cmdRx;
    std::vector<Frame> up;
    std::string log;
    Frame patch, ram, eeprom;
    u32 chip, dst;                  // x2: revision y destino de la carga
    bool started, unplugged, stall, badFw, mute, noGrant, fwHung;
    int refuse, resets, scans, semTaken, chanCmds;
    int tuned;                      // canal en el que escucha el chip
    u64 nextBeacon, scanEnd;
    int apChan;
    bool apVht;
    u32 pn[2];
    u16 seq;
    u8 ack;                         // x2: 1 acuse, 0 fallo, 2 sin datos
    SimAp ap;
    std::string ini;
    u8 pmk[32];

    explicit Rig(bool connac, int chan = 6, u32 rev = 0x76120044) : c2(connac), us(5000000), chip(rev), dst(0) {
        w = (MtWifi*)malloc(sizeof(MtWifi));
        memset(w, 0xCD, sizeof(*w));
        started = unplugged = stall = badFw = mute = noGrant = fwHung = false;
        refuse = resets = scans = semTaken = chanCmds = tuned = 0;
        nextBeacon = scanEnd = 0; apChan = chan; apVht = chan > 14;
        pn[0] = pn[1] = 0; seq = 1; ack = 2;
        ini = std::string("ssid=Casa\r\npassword=") + kPass + "\r\n";
        const MtChipFiles* f = Files();
        patch = ReadAll(std::string("firmware\\wifi\\") + f->patch);
        ram = ReadAll(std::string("firmware\\wifi\\") + f->ram);
        reg[0x70010200] = 0x7961; reg[0x70010204] = 0x8a10;
        if (!c2) {
            reg.clear();
            reg[0x0000] = rev; reg[0x1000] = 0x76120044; reg[0x1400] = 0x00015f97;
            reg[0x7bc] = 1;
            cfg[0x148] = (1u << 28) | (1u << 12) | (1u << 13);
            eeprom.assign(512, 0);
            memcpy(&eeprom[4], kMac, 6);
        }
    }
    ~Rig() { free(w); }
    const MtChipFiles* Files() const { return c2 ? MtWifi_FilesFor(0x0E8D, 0x7961) : MtWifi_FilesFor(0x0E8D, 0x7612); }
    u32 Now() const { return (u32)(us / 1000); }
    bool Logged(const char* s) const { return log.find(s) != std::string::npos; }

    // --- Peticiones de control ---
    static bool Control(void* u, u8 type, u8 req, u16 value, u16 index, u8* b, u16 len) {
        Rig* r = (Rig*)u;
        r->us += 125;
        if (r->unplugged) return false;
        if (r->stall) { r->us += 500000; return false; }
        return r->c2 ? r->Control7921(type, req, value, index, b, len) : r->Control76x2(type, req, value, index, b, len);
    }
    void Note(u8 type, u8 req, u16 value, u16 index, const u8* b, u16 len) {
        Req q = { type, req, value, index, b ? Frame(b, b + len) : Frame() };
        writes.push_back(q);
    }
    bool Control7921(u8 type, u8 req, u16 value, u16 index, u8* b, u16 len) {
        const u32 a = ((u32)value << 16) | index;
        if (type == 0x5F && req == 0x04 && value == 0 && index == 1 && len == 0) { reg[0x7c0600f0] |= 1; return true; }
        if (len != 4) return false;
        if ((type == 0xDF && req == 0x63) || (type == 0xDE && req == 0x01)) {
            WbPutLe32(b, type == 0xDF ? reg[a] : uhw[a]);
            return true;
        }
        Note(type, req, value, index, b, len);
        if (type == 0x5F && req == 0x66) { reg[a] = L32(b); return true; }
        if (type != 0x5E || req != 0x02) return false;
        if (a == 0x70002600) {
            if (L32(b) & 1) { ++resets; started = false; reg[0x7c0600f0] = 0; uhw[0x74000a20] = 0; }
            else if (uhw[a] & 1) uhw[0x74000a20] = 1u << 22;
        }
        uhw[a] = L32(b);
        return true;
    }
    bool Control76x2(u8 type, u8 req, u16 value, u16 index, u8* b, u16 len) {
        const u32 a = ((u32)value << 16) | index;
        if (type == 0xC0) {
            if (len != 4) return false;
            u32 v = 0;
            if (req == 0x07) {
                v = reg[a];
                if (a == 0x1718) v = ack == 2 ? 0 : 1u | (ack ? 1u << 5 : 0) | (1u << 8);
                if (a == 0x1798) v = (0x80u | (w->u.x2.rates.val[w->u.x2.rates.cur] & 0x1F)) << 8;
            }
            else if (req == 0x47) v = cfg[a];
            else if (req == 0x09) v = L32(&eeprom[a]);
            else return false;
            WbPutLe32(b, v);
            return true;
        }
        Note(type, req, value, index, b, len);
        if (type == 0x20) {                                     // ordenes que activan el parche
            if (req != 0x01 || value != 0x12) return false;
            if (len == 8 && !badFw) { if ((chip & 0xFFFF) >= 0x22) reg[0x708] |= 1; else reg[0x730] |= 2; }
            return true;
        }
        if (type != 0x40) return false;
        if (req == 0x01) { if (value == 0x12 && !badFw) { started = true; reg[0x730] |= 1; } return true; }
        if (req == 0x42) {
            if (index == 0x230) dst = (dst & 0xFFFF0000u) | value;
            if (index == 0x232) dst = (dst & 0xFFFF) | ((u32)value << 16);
            return true;
        }
        if (req == 0x46) { cfg[a] = L32(b); return true; }
        if (req != 0x06 || (len & 3)) return false;
        for (u16 i = 0; i < len; i += 4) reg[a + i] = L32(b + i);
        return true;
    }

    // --- Salida ---
    static bool BulkOut(void* u, u8 ep, const u8* h, u32 hn, const u8* d, u32 n, u32 pad, bool isData) {
        Rig* r = (Rig*)u;
        if (r->unplugged) return false;
        if (r->refuse && isData) { --r->refuse; return false; }
        Sent s;
        s.ep = ep; s.head.assign(h, h + hn); if (n) s.data.assign(d, d + n); s.pad = pad; s.isData = isData;
        if (r->c2) r->Out7921(s); else r->Out76x2(s);
        return true;
    }
    void Event(u8 eid, u8 sq, u8 option, u8 ext, const Frame& body) {
        Frame f(36, 0);
        WbPutLe32(&f[0], (u32)(36 + body.size()) | (7u << 27));
        WbPutLe16(&f[24], (u32)(12 + body.size()));
        f[28] = eid; f[29] = sq; f[30] = option; f[32] = ext;
        if (!body.empty()) Add(f, &body[0], (u32)body.size());
        while (f.size() & 3) f.push_back(0);
        rx.push_back(f);
    }
    void Out7921(const Sent& s) {
        if (s.ep == MT_EP_OUT_AC_BE && s.head.size() == 4) {
            if (!loads.empty()) Add(loads.back().data, &s.data[0], (u32)s.data.size());
            return;
        }
        sent.push_back(s);
        if (s.ep != MT_EP_OUT_INBAND_CMD) return;
        const u8* t = &s.head[4];
        const bool uni = s.head.size() == 52;
        Mcu m;
        m.cmd = uni ? 0x10000u | L16(t + 34) : t[36] | ((u32)t[41] << 8);
        m.seq = t[39];
        m.body = s.data;
        mcu.push_back(m);
        if (mute) return;
        if (uni) {
            if ((m.cmd & 0xFF) != 0x27) { Frame b(8, 0); b[0] = (u8)m.cmd; Event(1, m.seq, 2, 0, b); return; }
            if (L16(&m.body[4]) != 0 || noGrant) return;
            Frame b(24, 0);                                     // canal concedido
            WbPutLe16(&b[6], 20);
            b[9] = m.body[9]; b[11] = m.body[10];
            WbPutLe32(&b[20], L32(&m.body[20]));
            tuned = m.body[10]; ++chanCmds;
            Event(0x27, 0, 6, 0, b);
            return;
        }
        switch (m.cmd) {
            case 0x10: {                                        // semaforo del parche
                const bool get = m.body[0] != 0;
                semTaken += get ? 1 : -1;
                Event(4, m.seq, 0, get ? 2 : 3, Frame());
                return;
            }
            case 0x01: case 0x05: {
                Load l = { L32(&m.body[0]), L32(&m.body[4]), L32(&m.body[8]) };
                loads.push_back(l);
                break;
            }
            case 0x02: if (!badFw) { started = true; reg[0x7c0600f0] |= 3; } break;
            case 0x8A: {
                Frame b;
                Add16(b, 2); Add16(b, 0);
                Add32(b, 7); Add32(b, 8); Add(b, kMac, 6); Add16(b, 0);
                const u8 phy[12] = { 1, 1, 0, 2, 2, 0, 1, 1, 1, 1, 3, 0 };
                Add32(b, 8); Add32(b, 12); Add(b, phy, 12);
                Event(1, m.seq, 0, 0, b);
                return;
            }
            case 0x03: ++scans; scanEnd = us + 60000; tuned = -1; return;
            case 0x1B: scanEnd = 0; return;
            default: break;
        }
        Event(m.cmd > 0xFF ? 0xED : 1, m.seq, 0, (u8)(m.cmd >> 8), Frame(4, 0));
    }
    void Out76x2(const Sent& s) {
        if (s.ep == MT_EP_OUT_INBAND_CMD && !started) {
            if (loads.empty() || dst != loads.back().addr + loads.back().data.size()) { Load l = { dst, 0, 0 }; loads.push_back(l); }
            Add(loads.back().data, &s.data[0], (u32)s.data.size());
            return;
        }
        sent.push_back(s);
        if (s.ep != MT_EP_OUT_INBAND_CMD) return;
        const u32 info = L32(&s.head[0]);
        Mcu m = { info >> 20 & 0x7F, (u8)(info >> 16 & 0xF), s.data };
        mcu.push_back(m);
        if (m.cmd == 30) { tuned = m.body[0]; ++chanCmds; }
        if (m.seq == 0 || mute) return;
        Frame e;
        Add32(e, 8u | ((u32)((m.seq + 14) % 15 + 1) << 16) | (1u << 20));   // otro aviso: se salta
        Add32(e, 0);
        cmdRx.push_back(e);
        WbPutLe32(&e[0], 8u | ((u32)m.seq << 16));
        cmdRx.push_back(e);
    }
    static bool BulkIdle(void* u, u32) { return !((Rig*)u)->unplugged; }
    static void Pump(void* u) {
        Rig* r = (Rig*)u;
        std::deque<Frame> b;
        b.swap(r->rx);
        for (size_t i = 0; i < b.size(); ++i) MtWifi_PumpedRx(r->w, &b[i][0], (u32)b[i].size());
    }
    static int ReadCmd(void* u, u8* b, u32 max, u32 ms) {
        Rig* r = (Rig*)u;
        if (r->unplugged) return -1;
        if (r->cmdRx.empty()) { r->us += (u64)ms * 1000; return -1; }
        const Frame f = r->cmdRx.front();
        r->cmdRx.pop_front();
        const u32 n = (u32)f.size() < max ? (u32)f.size() : max;
        memcpy(b, &f[0], n);
        return (int)n;
    }
    static bool Gone(void* u) { return ((Rig*)u)->unplugged; }
    static u32 NowCb(void* u) { return ((Rig*)u)->Now(); }
    static void Delay(void* u, u32 us) { ((Rig*)u)->us += us; }
    static void LogCb(void* u, bool e, const char* s) { std::string& l = ((Rig*)u)->log; l += e ? "[ERROR] " : ""; l += s; l += '\n'; }

    bool bad;
    WifiRegDomain dom;
    const char* Open() {
        mt76_io io = { this, Control, BulkOut, BulkIdle, Pump, ReadCmd, Gone, NowCb, Delay, LogCb };
        WifiReg_Resolve(&dom, "MX", 0);         // el driver la sigue usando: tiene que durar
        bad = false;
        if (patch.empty() || ram.empty()) return "faltan archivos";
        return MtWifi_Open(w, &io, Files(), &patch[0], (u32)patch.size(), &ram[0], (u32)ram.size(), &dom, kSpare, &bad);
    }

    // --- Red ---
    static bool Random(void*, u8* o, u32 n) { for (u32 i = 0; i < n; ++i) o[i] = (u8)(i * 7 + 3); return true; }
    static void State(void*, u8, u8) {}
    static void RxEth(void* u, const u8* e, u32 n) { ((Rig*)u)->up.push_back(Frame(e, e + n)); }
    static bool LoadIni(void* u, WifiIni* o) { WifiIni_Parse(((Rig*)u)->ini.c_str(), (u32)((Rig*)u)->ini.size(), o); return true; }
    bool StartNet() {
        WifiCoreHost h;
        memset(&h, 0, sizeof(h));
        h.ctx = this; h.random = Random; h.state = State; h.rx_eth = RxEth;
        WifiLinkHost l = { this, LoadIni, LogCb };
        return MtWifi_StartNet(w, &h, &l, &dom, Now());
    }
    // enc: cifrada con CCMP; la trama llega con su cabecera CCMP y sin MIC. amsdu:
    // 0, o 3, 2 y 1 para la primera parte, las de en medio y la ultima.
    Frame Wrap(const Frame& mpdu, bool enc, u32 amsdu = 0) const {
        Frame f, m = mpdu;
        if (!c2) {
            const u32 hdr = (m[0] & 0x0C) == 8 ? 26 : 24;
            const u32 len = (u32)m.size();
            if (hdr & 2) m.insert(m.begin() + hdr, 2, 0x5A);
            while (m.size() & 3) m.push_back(0);
            Add32(f, (u32)m.size() + 32);
            Add32(f, 4u | (hdr & 2 ? 1u << 14 : 0) | (enc ? (1u << 16) | (2u << 19) : 0));
            Add32(f, 1u | (len << 16));
            Add32(f, 0);
            const u8 rssi[4] = { (u8)-40, (u8)-45, 0, 0 };
            Add(f, rssi, 4);
            f.resize(36, 0);
            Add(f, &m[0], (u32)m.size());
            Add32(f, 0);                                        // FCE
            return f;
        }
        u8 pnb[6] = { 0 };
        if (enc) {                                              // el PN va aparte
            pnb[0] = m[26]; pnb[1] = m[27]; memcpy(pnb + 2, &m[30], 4);
        }
        const u32 key = enc ? m[29] >> 6 : 0;
        if (enc) m.erase(m.begin() + 26, m.begin() + 34);
        if (amsdu) m.insert(m.begin() + 26, 2, 0x5A);
        const bool pad = !amsdu && (m[0] & 0x0C) == 8;          // hueco delante, para alinear
        f.assign(24, 0);
        if (enc) { Add(f, pnb, 6); f.resize(f.size() + 10, 0); }
        Add32(f, 0);
        const u8 rcpi[4] = { 220 - 2 * 60, 220 - 2 * 50, 0, 0 };
        Add(f, rcpi, 4);
        f.resize(f.size() + 24, 0);                             // C-RXV: ahi manda su propio RCPI
        Add(f, rcpi, 4);
        f.resize(f.size() + 44, 0);
        if (pad) f.resize(f.size() + 2, 0x5A);
        Add(f, &m[0], (u32)m.size());
        WbPutLe32(&f[0], (u32)f.size() | (2u << 27));
        WbPutLe32(&f[4], 1u | (1u << 13) | (1u << 15) | (enc ? (1u << 11) | (4u << 16) | (key << 21) : 0));
        WbPutLe32(&f[8], pad ? 1u << 14 : 0);
        WbPutLe32(&f[12], (u32)apChan << 8);
        WbPutLe32(&f[16], amsdu);
        while (f.size() & 3) f.push_back(0);
        Add32(f, 0);
        return f;
    }
    void Mgmt(u8 fc, const u8* da, const u8* body, u32 n) {
        Frame f;
        f.push_back(fc); f.push_back(0); Add16(f, 0);
        Add(f, da, 6); Add(f, kAp, 6); Add(f, kAp, 6); Add16(f, (seq++ & 0xFFF) << 4);
        Add(f, body, n);
        rx.push_back(Wrap(f, false));
    }
    void Caps(Frame& b) {
        if (!apVht) return;
        const u8 ch = (u8)apChan;
        u8 ht[26] = { 0x6F, 0x00, 0x17, 0xFF, 0xFF }, hto[22] = { ch, 0x05 }, vht[12] = { 0x32, 0, 0, 0, 0xFA, 0xFF, 0, 0, 0xFA, 0xFF };
        const u8 vhto[5] = { 1, (u8)(ch + 6), 0, 0, 0 };
        Ie(b, 45, ht, 26); Ie(b, 61, hto, 22); Ie(b, 191, vht, 12); Ie(b, 192, vhto, 5);
    }
    void Beacon() {
        const u8 r2[8] = { 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x18, 0x30, 0x48 }, r5[8] = { 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C };
        const u8 ch = (u8)apChan, tim[4] = { 0, 1, 0, 0 };
        Frame b(8, 0);
        Add16(b, 100); Add16(b, 0x11);
        Ie(b, 0, "Casa", 4);
        Ie(b, 1, apChan > 14 ? r5 : r2, 8);
        if (apChan <= 14) Ie(b, 3, &ch, 1);
        Ie(b, 5, tim, 4);
        Add(b, kRsne, 22);
        Caps(b);
        Ie(b, 221, kWmm, 24);
        Mgmt(0x80, kAll, &b[0], (u32)b.size());
    }
    // enc: 0 en claro, 1 a la consola, 2 a todos
    Frame Mpdu(const u8* da, const u8* sa, u16 type, const u8* p, u32 n, int enc) {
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
        return f;
    }
    void Data(const u8* da, const u8* sa, u16 type, const u8* p, u32 n, int enc) { rx.push_back(Wrap(Mpdu(da, sa, type, p, n, enc), enc != 0)); }
    // El canal que se oye: en 80 MHz el MT7612U se situa en el centro.
    bool Hears() const { return tuned == apChan || (!c2 && apVht && tuned == apChan + 6); }
    void Step() {
        us += 2000;
        if (scanEnd != 0 && us >= scanEnd) {
            scanEnd = 0;
            const Frame& q = mcu[LastMcu(3)].body;
            for (int i = 0; i < q[159]; ++i) if (q[161 + 2 * i] == apChan) Beacon();
            for (int i = 0; i < q[826]; ++i) if (q[831 + 2 * i] == apChan) Beacon();
            Event(0x0D, 0, 0, 0, Frame(8, 0));
        }
        if (Hears() && us >= nextBeacon && w->running) { Beacon(); nextBeacon = us + 102400; }
        std::deque<Frame> b;
        b.swap(rx);
        for (size_t i = 0; i < b.size(); ++i) MtWifi_OnRx(w, &b[i][0], (u32)b[i].size());
        MtWifi_Tick(w, Now());
    }
    void Run(u32 ms) { for (u64 t = us + (u64)ms * 1000; us < t;) Step(); }
    bool Until(u8 st, u32 ms) { for (u64 t = us + (u64)ms * 1000; us < t && w->core.state != st;) Step(); return w->core.state == st; }
    size_t LastMcu(u32 cmd, size_t before = (size_t)-1) const {
        for (size_t i = before < mcu.size() ? before : mcu.size(); i-- > 0;) if (mcu[i].cmd == cmd) return i;
        return (size_t)-1;
    }
    int Count(u32 cmd) const { int n = 0; for (size_t i = 0; i < mcu.size(); ++i) n += mcu[i].cmd == cmd; return n; }
    // Trama 802.11 de un envio, sin descriptores ni relleno.
    Frame Air(const Sent& s) const {
        Frame f = s.All();
        if (s.ep == MT_EP_OUT_INBAND_CMD) return Frame();
        if (c2) return Frame(f.begin() + 68, f.begin() + 4 + L32(&f[0]));
        const u32 len = L16(&f[10]);
        f.erase(f.begin(), f.begin() + 24);
        if ((f[0] & 0x0C) == 8) f.erase(f.begin() + 26, f.begin() + 28);
        f.resize(len);
        return f;
    }
    const Sent* Last(u8 fc) const {
        for (size_t i = sent.size(); i-- > 0;) { const Frame f = Air(sent[i]); if (!f.empty() && f[0] == fc) return &sent[i]; }
        return NULL;
    }
    u32 Eapol(u8* out) const {
        for (size_t i = sent.size(); i-- > 0;) {
            const Frame f = Air(sent[i]);
            if (f.size() < 34 + 4 || f[0] != 0x88 || f[32] != 0x88 || f[33] != 0x8E) continue;
            memcpy(out, &f[34], f.size() - 34);
            return (u32)f.size() - 34;
        }
        return 0;
    }
    bool Join() {
        if (!Until(WIFI_ST_AUTH, 20000)) return false;
        Run(10);
        if (!Last(0xB0)) return false;
        const u8 au[6] = { 0, 0, 2, 0, 0, 0 };
        Mgmt(0xB0, kMac, au, 6);
        if (!Until(WIFI_ST_ASSOC, 1000)) return false;
        Run(10);
        Frame b;
        Add16(b, 0x11); Add16(b, 0); Add16(b, 0xC005);
        const u8 rates[8] = { 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x18, 0x30, 0x48 }, r5[8] = { 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C };
        Ie(b, 1, apChan > 14 ? r5 : rates, 8);
        Caps(b);
        Ie(b, 221, kWmm, 24);
        Mgmt(0x10, kMac, &b[0], (u32)b.size());
        if (!Until(WIFI_ST_HANDSHAKE, 1000)) return false;
        WifiPbkdf2 j;
        Wifi_Pbkdf2Begin(&j, (const u8*)kPass, sizeof(kPass) - 1, (const u8*)"Casa", 4, 4096, 32);
        while (!Wifi_Pbkdf2Step(&j, 4096)) {}
        memcpy(pmk, j.out, 32);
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
    bool Written(u8 type, u8 rq, u16 value, u16 index, const char* hex) const {
        const Bytes b(hex);
        for (size_t i = 0; i < writes.size(); ++i) {
            const Req& q = writes[i];
            if (q.type == type && q.req == rq && q.value == value && q.index == index && q.data.size() == b.n &&
                (b.n == 0 || memcmp(&q.data[0], b.d, b.n) == 0)) return true;
        }
        return false;
    }
};

// --- Que chip es cada adaptador --------------------------------------------------------
static void TestPick() {
    int count = 0, c2 = 0, x2 = 0;
    const WifiDevice* t = Wifi_Table(&count);
    for (int i = 0; i < count; ++i) {
        const MtChipFiles* f = MtWifi_FilesFor(t[i].vid, t[i].pid);
        const bool ours = t[i].ifClass == 0xFF && (t[i].chip == WIFI_CHIP_MT7921 || t[i].chip == WIFI_CHIP_MT76X2);
        if ((f != NULL) != ours) { ck(false, "un adaptador de otro driver"); continue; }
        if (f) ++(f->chip == MT_CHIP_MT7921 ? c2 : x2);
    }
    ck(c2 == 5 && x2 == 14, "5 identificadores del MT7921AU y 14 del MT7612U");
    ck(!MtWifi_FilesFor(0x0E8D, 0x2870) && !MtWifi_FilesFor(0x045E, 0x02E6) && !MtWifi_FilesFor(0x045E, 0x02FE) &&
       !MtWifi_FilesFor(0x0E8D, 0xFFF0), "ni el CD, ni los adaptadores de mandos Xbox, ni uno desconocido");
    const WifiDevice* cd = Wifi_FindDevice(0x0E8D, 0x2870);
    ck(cd && (cd->flags & WIFI_F_STORAGE) && (cd->flags & WIFI_F_WIFI_ONLY) && cd->ifClass == 8 && cd->switchPid == 0x7612,
       "0E8D:2870 se cambia de modo, solo con wifi=1");
}

// --- MT7921AU: bytes exactos -------------------------------------------------------------

// Cabecera USB y descriptor de una orden: mt76_connac2_mcu_txd (64) y _uni_txd (48).
static std::string Cmd(const char* len4, const char* txd0, const char* len16, const char* tail) {
    return std::string(len4) + txd0 + "00000180" + Z(24) + len16 + tail;
}

static void TestBoot7921() {
    Rig r(true);
    const char* why = r.Open();
    ck(!why, "el MT7921 arranca");
    if (why) { printf("  %s\n%s", why, r.log.c_str()); return; }
    const std::vector<Sent>& s = r.sent;
    Hex(s[0].All(), Cmd("44000000", "44000041", "2400", "0080 10a00301 00000000") + Z(20) + "01000000" + Z(4), "PATCH_SEM_CONTROL tomar");
    ck(r.patch.size() == 92192 && r.ram.size() == 888788, "firmware de linux-firmware");

    // Parche y firmware llegan enteros, a su direccion y en orden.
    const u32 sections = B32(&r.patch[44]);
    const u8* trailer = &r.ram[r.ram.size() - 36];
    u32 at = 0, n = 0;
    bool same = true;
    for (u32 i = 0; i < sections; ++i, ++n) {
        const u8* h = &r.patch[96 + 64 * i];
        same = same && n < r.loads.size() && r.loads[n].addr == B32(h + 12) && r.loads[n].len == B32(h + 16) &&
               r.loads[n].data.size() == r.loads[n].len && memcmp(&r.loads[n].data[0], &r.patch[B32(h + 4)], r.loads[n].len) == 0;
    }
    ck(same && n != 0, "parche: secciones, direcciones y contenido");
    for (u32 i = 0; i < trailer[2]; ++i) {
        const u8* h = trailer - 40 * (trailer[2] - i);
        const u32 len = L32(h + 20);
        if (!(h[24] & 0x40)) {
            same = same && n < r.loads.size() && r.loads[n].addr == L32(h + 16) && r.loads[n].len == len && r.loads[n].data.size() == len &&
                   memcmp(&r.loads[n].data[0], &r.ram[at], len) == 0 && (r.loads[n].mode >> 31) == 1;
            ++n;
        }
        at += len;
    }
    ck(same && n == r.loads.size(), "firmware: regiones, direcciones y contenido");
    ck(r.semTaken == 0 && r.Count(0x10) == 2 && r.Count(7) == 1 && r.Count(2) == 1, "el semaforo del parche se devuelve al Bluetooth");
    ck(r.resets == 0, "en frio no se reinicia nada");
    for (size_t i = 0; i < r.writes.size(); ++i)
        if (r.writes[i].type == 0x5E) ck(r.writes[i].index == 0x1890 && r.writes[i].value == 0x7401, "arranque: del espacio USB solo EP_RST_OPT");

    // Puesta en marcha: valores de mt7921.
    ck(r.Written(0x5F, 0x66, 0x7c02, 0x6068, "44545555") && r.Written(0x5F, 0x66, 0x7c02, 0x6074, "98badcfe"), "reparto de colas DMASHDL");
    ck(r.w->u.c2.cnm && r.w->u.c2.nss == 2 && r.w->u.c2.ht && r.w->u.c2.vht && r.w->u.c2.has_2ghz && r.w->u.c2.has_5ghz &&
       memcmp(r.w->mac, kMac, 6) == 0, "lo que dice el firmware de si mismo");
    size_t i = r.LastMcu(0x10001);
    ck(i != (size_t)-1, "DEV_INFO_UPDATE enviado");
    Frame all;
    for (size_t k = 0; k < s.size(); ++k) if (s[k].head.size() == 52 && s[k].head[4 + 34] == 1) all = s[k].All();
    char sq[3];
    _snprintf(sq, 3, "%02x", r.mcu[i].seq);
    // 48 + 16 = 64 bytes: identificador, TLV 0 de 12 con la MAC
    Hex(all, Cmd("40000000", "40000041", "2000", "0100 00a000") + sq + "00000007 00000000" + "00000000 00000c00 0100 02aabbccddee" + Z(4), "DEV_INFO_UPDATE");
    i = r.LastMcu(0x0F);
    ck(i != (size_t)-1 && r.mcu[i].body[0] == 'M' && r.mcu[i].body[1] == 'X' && r.mcu[i].body[8] == 13 && r.mcu[i].body[9] == 25 && L16(&r.mcu[i].body[12]) == 1 &&
       r.mcu[i].body.size() == 12 + 8u * (r.mcu[i].body[8] + r.mcu[i].body[9]), "canales del pais");
    Hex(r.mcu[r.LastMcu(0x3EED)].body, "01000000 2b090000 02000000", "PROTECT_CTRL: umbral RTS");
    i = r.LastMcu(0x0A);
    Hex(r.mcu[i].body, "00000000 01000000 00000080" + Z(56), "SET_RX_FILTER");
    ck(r.Logged("MT7921AU (chip 7961") && !r.Logged("[ERROR]"), "registro del arranque");
    MtWifi_Close(r.w);
    ck(r.resets == 1 && r.Written(0x5E, 0x02, 0x7000, 0x2600, "01000000") && r.Written(0x5E, 0x02, 0x7000, 0x2600, "00000000"),
       "al cerrar se reinicia solo el subsistema Wi-Fi");
}

static void TestTx7921(Rig& r) {
    // Trama QoS cifrada a la red, en 5 GHz.
    mt7921_dev& d = r.w->u.c2;
    u8 t[64];
    u8 f[142] = { 0x88, 0x41 };
    memcpy(f + 4, kAp, 6);
    mt7921_write_txwi(&d, t, f, 142, true, true, false);
    Hex(Frame(t, t + 64), "ce008002 01680280 28000000 02780000 00000000 01000000 00000000 00000000 28000000" + Z(28), "TXD: datos cifrados, velocidad del firmware");
    f[24] = 5;
    mt7921_write_txwi(&d, t, f, 142, true, false, true);
    Hex(Frame(t, t + 64), "ce008002 01685280 28200080 00780010 00000000 01000000 04004b00 00c00000 28000000" + Z(28), "TXD: datos a 6 Mbps, TID 5");
    u8 m[30] = { 0xB0, 0 };
    memcpy(m + 4, kAp, 6);
    mt7921_write_txwi(&d, t, m, 30, false, false, true);
    Hex(Frame(t, t + 64), "5e008020 01607280 0b200080 00780010 00000000 01000000 04004b00 00c00000 0b000000" + Z(28), "TXD: autenticacion en 5 GHz");
    m[0] = 0x40;
    memset(m + 4, 0xFF, 6);
    const WifiChanDef keep = d.chan;
    d.chan.band = WIFI_BAND_2G;
    mt7921_write_txwi(&d, t, m, 30, false, false, true);
    Hex(Frame(t, t + 64), "5e008020 13607280 04240080 00780010 00000000 01000000 04000000 00c00000 04000000" + Z(28), "TXD: difusion a 1 Mbps en 2,4 GHz");
    d.chan = keep;
    // PMF: la despedida protegida la cifra el chip.
    m[0] = 0xC0; m[1] = 0x40;
    memcpy(m + 4, kAp, 6);
    mt7921_write_txwi(&d, t, m, 30, false, true, true);
    ck((L32(t + 12) & 2) != 0, "TXD: gestion protegida");
    mt7921_write_txwi(&d, t, m, 30, false, false, true);
    ck((L32(t + 12) & 2) == 0, "TXD: gestion sin proteger");
}

static void TestCmds7921(Rig& r, int chan) {
    // Claves: STA_REC_UPDATE con STA_REC_KEY_V2.
    size_t g = r.LastMcu(0x10003), p = r.LastMcu(0x10003, g);
    std::string ptk, gtk;
    for (int i = 0; i < 16; ++i) { char b[3]; _snprintf(b, 3, "%02x", r.ap.ptk[32 + i]); ptk += b; gtk += "61"; }
    if (r.mcu[g].body[1] == 1) { const size_t x = g; g = p; p = x; }
    Hex(r.mcu[p].body, "00010100 01000000 11002c00 00010000 05240010" + ptk + Z(16 + 36), "clave de pareja");
    Hex(r.mcu[g].body, "00130100 010e0000 11002c00 00010000 05240110" + gtk + Z(16 + 36), "clave de grupo");
    // PMF: la IGTK va en la misma orden, detras de la de grupo.
    u8 igtk[16];
    std::string ig;
    for (int i = 0; i < 16; ++i) { igtk[i] = (u8)(0xA0 + i); char b[3]; _snprintf(b, 3, "%02x", igtk[i]); ig += b; }
    const size_t had = r.mcu.size();
    ck(mt7921_set_igtk(&r.w->u.c2, igtk) && r.mcu.size() == had + 1, "IGTK al firmware");
    Hex(r.mcu.back().body, "00130100 010e0000 11005000 00020000 05240110" + gtk + Z(16) + "0a240010" + ig + Z(16), "clave de grupo con IGTK (BIP-CMAC-128)");
    ck(r.log.find(ptk) == std::string::npos && r.log.find(kPass) == std::string::npos, "sin claves en el registro");
    // Datos de la red
    for (size_t i = 0; i < r.mcu.size(); ++i) {
        const Frame& b = r.mcu[i].body;
        if (r.mcu[i].cmd != 0x10002 || L16(&b[4]) != 2) continue;
        Hex(b, chan == 36 ? "00000000 02001000 242a0002 02030104 01010000" : "00000000 02001000 06060000 02030100 00000000", "BSS_INFO_RLM");
        break;
    }
    if (chan != 36) return;
    // Reserva de canal: UNI_ROC_ACQUIRE a 80 MHz, 1000 ms
    size_t roc = (size_t)-1;
    for (size_t i = 0; i < r.mcu.size(); ++i) if (r.mcu[i].cmd == 0x10027 && L16(&r.mcu[i].body[4]) == 0) { roc = i; break; }
    ck(roc != (size_t)-1, "pide el canal");
    if (roc == (size_t)-1) return;
    Hex(r.mcu[roc].body, "00000000 00001800 00012401 02022a00 022a0000 e8030000 ff000000", "UNI_ROC_ACQUIRE");
    bool freed = false;
    for (size_t i = roc; i < r.mcu.size(); ++i) freed = freed || (r.mcu[i].cmd == 0x10027 && L16(&r.mcu[i].body[4]) == 1);
    ck(freed, "y lo suelta al terminar el saludo");
}

// --- MT7612U: bytes exactos ----------------------------------------------------------------
static void TestBoot76x2(u32 rev) {
    Rig r(false, 6, rev);
    const char* why = r.Open();
    ck(!why, "el MT7612U arranca");
    if (why) { printf("  %s\n%s", why, r.log.c_str()); return; }
    ck(r.patch.size() == 20686 && r.ram.size() == 91412, "firmware de linux-firmware");
    const u32 ilm = L32(&r.ram[0]), dlm = L32(&r.ram[4]);
    const u32 dlmAt = 0x110000 + ((rev & 0xFFFF) >= 0x22 ? 0x800 : 0);
    ck(r.loads.size() == 3 && r.loads[0].addr == 0x90000 && r.loads[0].data == Frame(r.patch.begin() + 30, r.patch.end()) &&
       r.loads[1].addr == 0x80000 && r.loads[1].data == Frame(r.ram.begin() + 32, r.ram.begin() + 32 + ilm) &&
       r.loads[2].addr == dlmAt && r.loads[2].data == Frame(r.ram.begin() + 32 + ilm, r.ram.end()) && r.loads[2].data.size() == dlm,
       "parche, ILM y DLM enteros y en su sitio");
    ck(r.Written(0x20, 0x01, 0x12, 0, "6ffc0801200400000009 00") && r.Written(0x20, 0x01, 0x12, 0, "6ffc050107010004"), "ordenes que activan el parche");
    ck(r.Written(0x40, 0x06, 0, 0x1008, "02aabbcc") && r.Written(0x40, 0x06, 0, 0x100c, "ddeeff00"), "MAC en el chip");
    // Q_SELECT, RADIO_ON y LOAD_CR: cabecera, datos y relleno
    ck(r.sent.size() >= 3, "ordenes de arranque");
    if (r.sent.size() < 3) return;
    Hex(r.sent[0].All(), "08001050 01000000 01000000 00000000", "CMD_FUN_SET_OP Q_SELECT");
    Hex(r.sent[1].All(), "08004051 31000000 00000000 00000000", "CMD_POWER_SAVING_OP RADIO_ON");
    Hex(r.sent[2].All(), "08002150 02000000 00000080 00000000", "CMD_LOAD_CR");
    ck((rev >> 16) == 0x7612 ? !r.Written(0x40, 0x06, 0, 0x7bc, "01000000") : r.Written(0x40, 0x06, 0, 0x7bc, "01000000"),
       "el semaforo del parche solo en los que llevan Bluetooth, y se suelta");
    ck(r.Logged("MT7612U/MT7632U (chip 76") && !r.Logged("[ERROR]") && memcmp(r.w->mac, kMac, 6) == 0, "registro del arranque");
    MtWifi_Close(r.w);
    Hex(r.sent.back().All(), "08004051 30000000 00000000 00000000", "CMD_POWER_SAVING_OP RADIO_OFF");
}

static void TestTx76x2(Rig& r) {
    mt76x2_dev& d = r.w->u.x2;
    const WifiChanDef keep = d.chan;
    u8 h[MT76X2_TX_HEAD_MAX];
    u8 f[134] = { 0x88, 0x41 };
    memcpy(f + 4, kAp, 6);
    u32 hdr, pad;
    d.rates.cur = (u8)(d.rates.count - 1);
    d.rates.val[d.rates.cur] = 0x8319;                          // VHT, 2 flujos, MCS 9, 80 MHz, intervalo corto
    u32 n = mt76x2_write_tx_head(&d, h, f, 134, true, true, false, &hdr, &pad);
    std::string mac = "8841000002112233445500000000000000000000000000000000";
    ck(MtWifi_RateMbps(r.w) == 866, "velocidad: VHT de 2 flujos, MCS 9, 80 MHz e intervalo corto");
    ck(hdr == 26 && pad == 4 && n == 52, "TX: cabecera de 26, 2 de relleno y 4 al final");
    Hex(Frame(h, h + n), "9c000804 00001983 01018600 00000000 00000000 00130099" + mac + "0000", "TXWI: datos cifrados a 80 MHz");
    d.rates.cur = 0;
    u8 m[30] = { 0xB0, 0 };
    memcpy(m + 4, kAp, 6);
    d.chan.band = WIFI_BAND_2G;
    n = mt76x2_write_tx_head(&d, h, m, 30, false, false, true, &hdr, &pad);
    Hex(Frame(h, h + n), "34000800 00000000 01011e00 00000000 00000000 00130080 b0000000 02112233 44550000" + Z(12), "TXWI: gestion a 1 Mbps, con clave en el chip");
    ck(hdr == 24 && pad == 6, "TX: relleno de la gestion");
    m[0] = 0x40;
    memset(m + 4, 0xFF, 6);
    d.chan.band = WIFI_BAND_5G;
    n = mt76x2_write_tx_head(&d, h, m, 30, false, false, true, &hdr, &pad);
    Hex(Frame(h, h + n), "34000801 00000020 00fe1e00 00000000 00000000 00130080 40000000 ffffffff ffff0000" + Z(12), "TXWI: difusion a 6 Mbps");
    // PMF: el nucleo numera (cabecera CCMP en iv y eiv) y el chip cifra; WIV puesto.
    const u8 iv[8] = { 1, 2, 0, 0x20, 3, 4, 5, 6 };
    d.rates.cur = (u8)(d.rates.count - 1);
    n = mt76x2_write_tx_head(&d, h, f, 134, true, true, false, &hdr, &pad, iv);
    Hex(Frame(h, h + n), "9c000805 00001983 01018600 0102002003040506 00130099" + mac + "0000", "TXWI: datos con la numeracion del nucleo");
    // Gestion que ya va cifrada: fuera de la tabla de claves, para no cifrarla dos veces.
    m[0] = 0xC0; m[1] = 0x40;
    memcpy(m + 4, kAp, 6);
    n = mt76x2_write_tx_head(&d, h, m, 30, false, false, true, &hdr, &pad);
    ck(h[4 + 5] == 0xFF && (L32(h) & (1u << 24)) != 0, "TXWI: gestion ya cifrada");
    d.rates.cur = 0;
    d.chan = keep;
}

static void TestRegs76x2(Rig& r, int chan) {
    std::string ptk, gtk;
    for (int i = 0; i < 16; ++i) { char b[3]; _snprintf(b, 3, "%02x", r.ap.ptk[32 + i]); ptk += b; gtk += "61"; }
    ck(r.Written(0x40, 0x06, 0, 0x8020, (ptk + Z(16)).c_str()) && r.Written(0x40, 0x06, 0, 0xa008, "0000002000000000") &&
       (r.reg[0xa804] & 0xF) == 9, "clave de pareja: WCID 1, AES-CCMP, PN a cero");
    ck(r.Written(0x40, 0x06, 0, 0xb420, (gtk + Z(16)).c_str()) && (r.reg[0xb3f0] & 0xF0) == 0x40 && r.Written(0x40, 0x06, 0, 0x9fc0, (gtk + Z(16)).c_str()),
       "clave de grupo: compartida 1 de la interfaz 8 y WCID 254");
    ck(r.reg[0x1808] == 0x33221102 && (r.reg[0x180c] & 0xFFFF) == 0x5544 && r.reg[0x1090] == 0x33221102 && (r.reg[0x1094] & 0xFFFF) == 0x5544,
       "direccion del punto de acceso en WCID y BSSID");
    ck((r.reg[0x106c] & 2) == 0, "la estacion no se descarta");
    ck(r.log.find(ptk) == std::string::npos && r.log.find(kPass) == std::string::npos, "sin claves en el registro");
    const size_t second = r.LastMcu(30), first = r.LastMcu(30, second);
    Hex(r.mcu[first].body, chan == 36 ? "2a000200 02020000" : "06000000 02020000", "SWITCH_CHANNEL");
    Hex(r.mcu[second].body, chan == 36 ? "2a000200 0202e000" : "06000000 0202e000", "SWITCH_CHANNEL con el secundario");
    ck((r.reg[0x132c] & 7) == (chan == 36 ? 2u : 4u) && (r.reg[0x141c] & 0xFFF) == 0x1e4, "banda y EXT_CCA");
    const u32 sys = r.reg[0x1004];
    ck((sys & 0xC) == 0xC && (r.reg[0x1400] & 0x3) == 3, "radio en marcha y con el filtro puesto");
}

// La velocidad sube con acuses y baja sin ellos.
static void TestRate(Rig& r) {
    mt76x2_rates& t = r.w->u.x2.rates;
    ck(t.count > 4, "lista de velocidades");
    for (u8 i = 1; i < t.count; ++i) ck(t.val[i] != t.val[i - 1], "velocidades distintas");
    r.ack = 1;
    r.Run(8000);
    ck(t.cur == t.count - 1, "con acuses llega a la mas alta");
    r.ack = 0;
    r.Run(8000);
    ck(t.cur == 0, "sin acuses baja a la mas segura");
    r.ack = 2;
    r.Run(500);
}

// --- La red, con los dos chips ----------------------------------------------------------------
static void TestNet(bool c2, int chan) {
    Rig r(c2, chan);
    ck(!r.Open() && r.StartNet(), "red en marcha");
    ck(r.w->drv.info.style == WIFI_HAL_SOFTMAC && r.w->drv.info.caps == (u32)(WIFI_CAP_2G | WIFI_CAP_5G | WIFI_CAP_HW_CCMP | WIFI_CAP_HW_CCMP_IV |
       WIFI_CAP_MFP | (c2 ? WIFI_CAP_HW_SCAN | WIFI_CAP_HW_MGMT : WIFI_CAP_MFP_HOST_IV)), "lo que anuncia el driver");
    const bool joined = r.Join();
    if (!joined) printf("  %s canal %d: estado %u\n%s", c2 ? "MT7921" : "MT7612U", chan, r.w->core.state, r.log.c_str());
    ck(joined, "busca, se asocia y termina el saludo WPA2");
    if (!joined) { MtWifi_Close(r.w); return; }
    r.Run(50);
    if (c2) { TestCmds7921(r, chan); if (chan == 36) TestTx7921(r); ck(r.scans > 0, "busca el firmware"); }
    else { TestRegs76x2(r, chan); if (chan == 36) TestTx76x2(r); }

    Frame e;
    Add(e, kPc, 6); Add(e, kMac, 6); e.push_back(8); e.push_back(0);
    e.resize(14 + 100, 0x42);
    r.sent.clear();
    ck(MtWifi_SendEthernet(r.w, &e[0], (u32)e.size(), r.Now()) && r.sent.size() == 1 && r.sent[0].isData && r.sent[0].ep == MT_EP_OUT_AC_BE, "datos al adaptador");
    if (r.sent.size() == 1) {
        const Frame a = r.Air(r.sent[0]);
        ck(a.size() == 26 + 8 + 100 && (a[1] & 0x43) == 0x41 && memcmp(&a[4], kAp, 6) == 0 && a[26] == 0xAA && a[133] == 0x42,
           "sin cabecera CCMP ni MIC: los pone el chip");
        ck((r.sent[0].head.size() + r.sent[0].data.size() + r.sent[0].pad) % 4 == 0 && r.sent[0].pad >= 4, "relleno del USB");
    }

    // Sin hueco en el USB: se guardan 32 y salen en orden.
    r.sent.clear();
    r.refuse = 1000000;
    int queued = 0;
    for (int i = 0; i < 40; ++i) queued += MtWifi_SendEthernet(r.w, &e[0], 114, r.Now());
    ck(queued == 32 && r.w->stats.txFull == 8, "cola llena: descarta y lo cuenta");
    r.refuse = 0;
    r.sent.clear();
    r.Run(10);
    std::vector<u32> order;
    for (size_t i = 0; i < r.sent.size(); ++i) { const Frame a = r.Air(r.sent[i]); if (!a.empty() && a[0] == 0x88) order.push_back(L16(&a[22]) >> 4); }
    bool inOrder = order.size() == 32;
    for (size_t i = 1; inOrder && i < order.size(); ++i) inOrder = order[i] == ((order[i - 1] + 1) & 0xFFF);
    ck(inOrder && r.w->txCount == 0, "al haber hueco salen todas y en orden");

    // Recepcion descifrada por el chip, repetida, danada y de grupo.
    u8 p[1400];
    memset(p, 0x37, sizeof(p));
    r.up.clear();
    r.Data(kMac, kPc, 0x0800, p, sizeof(p), 1);
    const Frame again = r.rx.back();
    r.Data(kAll, kPc, 0x0806, p, 28, 2);
    r.Run(4);
    ck(r.up.size() == 2 && r.up[0].size() == 14 + sizeof(p) && r.up[0][14 + 1399] == 0x37 && memcmp(&r.up[0][0], kMac, 6) == 0 &&
       memcmp(&r.up[0][6], kPc, 6) == 0 && r.up[1].size() >= 14 + 28, "llega sin descriptores ni cabecera CCMP");
    ck(r.w->rssi == (c2 ? -50 : -40), "potencia recibida");
    r.up.clear();
    r.rx.push_back(again);
    r.Data(kMac, kPc, 0x0800, p, 60, 1);
    r.rx.back()[c2 ? 7 : 5] |= c2 ? 0x08 : 0x01;                // FCS
    r.Data(kMac, kPc, 0x0800, p, 60, 1);
    r.rx.back()[c2 ? 7 : 5] |= c2 ? 0x02 : 0x04;                // MIC
    r.Data(kMac, kPc, 0x0800, p, 60, 1);
    r.rx.back()[6] &= (u8)(c2 ? 0xE0 : 0xFE);                   // sin descifrar
    if (!c2) {
        r.Data(kMac, kPc, 0x0800, p, 60, 1);
        r.rx.back()[6] &= (u8)~0x38;                            // sin numero de paquete
    }
    r.Run(8);
    ck(r.up.empty(), "repetida, danada o sin descifrar: fuera");

    if (c2) {
        // El chip entrega cada parte de un A-MSDU por separado, con el mismo PN.
        const u32 at = (u32)r.up.size();
        Frame m = r.Mpdu(kMac, kPc, 0x0800, p, 50, 1);
        m[24] |= 0x80;
        const u8 sub[14] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x02, 0x01, 0x02, 0x03, 0x04, 0x05, 0, 58 };
        m.insert(m.begin() + 34, sub, sub + 14);
        r.rx.push_back(r.Wrap(m, true, 3));
        r.rx.push_back(r.Wrap(m, true, 2));
        r.rx.push_back(r.Wrap(m, true, 1));
        r.rx.push_back(r.Wrap(m, true, 3));                     // el mismo otra vez: repetido
        r.rx.push_back(r.Wrap(m, true, 1));
        r.Run(4);
        ck(r.up.size() == at + 3 && r.up.back().size() == 14 + 50 && memcmp(&r.up.back()[0], kMac, 6) == 0, "A-MSDU: tres partes una vez");
    }

    // Basura del USB: nada de leer fuera del bufer.
    Rng rnd(0x76u + chan);
    static Guarded g;
    const size_t before = r.up.size();
    const u32 pnBefore = r.pn[0];
    for (int i = 0; i < 4000; ++i) {
        Frame x = again;
        for (int j = 0; j < 4; ++j) x[rnd.Next() % (c2 ? 130 : 64)] = (u8)rnd.Next();
        const u32 n = 1 + rnd.Next() % (u32)x.size();
        if (rnd.Next() & 1) { x[0] = (u8)n; x[1] = (u8)(n >> 8); }
        u8* q = g.Put(&x[0], n);
        u8* f;
        u32 fl;
        if (c2) { mt7921_rx i1; mt7921_rx_packet(&r.w->u.c2, q, n, false, &f, &fl, &i1); mt7921_rx_packet(&r.w->u.c2, q, n, true, &f, &fl, &i1); }
        else { mt76x2_rx i2; mt76x2_rx_packet(&r.w->u.x2, q, n, &f, &fl, &i2); }
    }
    if (c2) { r.w->u.c2.fw_crash = false; r.w->u.c2.scan_done = false; }
    ck(r.w->core.state == WIFI_ST_CONNECTED && r.up.size() == before && r.pn[0] == pnBefore, "descriptores al azar");

    // Un minuto conectado con trafico.
    r.log.clear();
    for (int i = 0; i < 60; ++i) { MtWifi_SendEthernet(r.w, &e[0], 114, r.Now()); r.Data(kMac, kPc, 0x0800, p, 500, 1); r.Run(1000); }
    ck(r.w->core.state == WIFI_ST_CONNECTED && !r.Logged("[ERROR]") && r.up.size() == before + 60, "un minuto conectado");
    if (!c2) TestRate(r);

    MtWifi_StopNet(r.w);
    if (c2) ck(r.w->u.c2.keys == 0 && !r.w->u.c2.sta && !r.w->u.c2.assoc && r.Last(0xC0) != NULL, "al parar se despide y borra las claves");
    else ck((r.reg[0xa804] & 0xE) == 0 && r.reg[0x8020] == 0 && r.reg[0xb420] == 0 && (r.reg[0x106c] & 2) != 0, "al parar se borran las claves");
    MtWifi_Close(r.w);
    ck(r.resets == (c2 ? 1 : 0), "un solo reinicio, al cerrar");
}

// Lo que llega mientras se espera al firmware no se pierde ni cambia de orden.
static void TestHeld() {
    Rig r(true, 6);
    ck(!r.Open() && r.StartNet() && r.Join(), "conectado");
    u8 p[100];
    memset(p, 0x11, sizeof(p));
    r.up.clear();
    for (int i = 0; i < 14; ++i) { p[0] = (u8)i; r.Data(kMac, kPc, 0x0800, p, sizeof(p), 1); }
    ck(mt7921_mcu_chan_info(&r.w->u.c2, MT_MCU_EXT(0x4e)) == 0, "una orden con tramas por medio");
    ck(r.w->heldCount == MT_RX_HELD && r.w->stats.rxLost == 2, "guarda 12 y cuenta las perdidas");
    r.Step();
    bool ok = r.up.size() == 12;
    for (size_t i = 0; ok && i < 12; ++i) ok = r.up[i][14] == i;
    ck(ok && r.w->heldCount == 0, "y las entrega en orden");
    MtWifi_Close(r.w);
}

// --- Fallos -----------------------------------------------------------------------------------
static void TestFailures(bool c2) {
    {
        Rig r(c2);
        if (c2) r.reg[0x7c0600f0] = 3;                          // firmware de un arranque anterior
        else memset(&r.eeprom[4], 0xFF, 6);
        ck(!r.Open(), "arranca");
        if (c2) ck(r.resets == 1 && r.semTaken == 0, "un firmware anterior se quita reiniciando solo el Wi-Fi");
        else ck(memcmp(r.w->mac, kSpare, 6) == 0 && r.Logged("no trae MAC propia"), "EEPROM sin MAC: una local");
        r.StartNet();
        r.Run(300);
        r.unplugged = true;                                     // desenchufado a media busqueda
        const u64 t0 = r.us;
        r.Run(20);
        MtWifi_StopNet(r.w);
        MtWifi_Close(r.w);
        ck(r.us - t0 < 300000, "desenchufar no deja esperas largas");
    }
    {
        Rig r(c2);
        ck(!r.Open() && r.StartNet() && r.Join(), "conectado");
        r.stall = r.mute = true;
        r.tuned = -1;                                           // tampoco llegan tramas
        const u64 t0 = r.us;
        for (int i = 0; i < 20000 && !MtWifi_Failed(r.w); ++i) r.Step();
        // Un MT7921 conectado no necesita ordenes: el nucleo nota antes que la red calla.
        ck(MtWifi_Failed(r.w) && r.us - t0 < 45000000 && (r.Logged("no contesta") || r.Logged("no responde")), "un USB mudo se da por perdido");
        r.stall = false;
        MtWifi_Close(r.w);
    }
    {
        Rig r(c2);
        r.badFw = true;
        const u64 t0 = r.us;
        ck(r.Open() != NULL && !r.bad && r.us - t0 < 30000000, "firmware que no arranca: error y plazo");
        if (c2) ck(r.resets == 3 && r.semTaken == 0, "tres intentos, sin retener el semaforo del parche");
        MtWifi_Close(r.w);
    }
    {
        Rig r(c2);
        r.mute = true;
        const u64 t0 = r.us;
        ck(r.Open() != NULL && r.us - t0 < 30000000, "firmware que no contesta: error y plazo");
        MtWifi_Close(r.w);
    }
    if (c2) {
        Rig r(true);
        ck(!r.Open() && r.StartNet(), "arranca");
        r.noGrant = true;
        r.Run(15000);
        ck(!MtWifi_Failed(r.w) && r.w->core.state != WIFI_ST_CONNECTED && !r.w->u.c2.roc, "sin permiso de canal no se cuelga");
        r.noGrant = false;
        ck(r.Join(), "y se conecta cuando lo hay");
        r.Event(0xF0, 0, 0, 0, Frame(8, 0));
        r.Step();
        ck(MtWifi_Failed(r.w), "volcado del firmware: hay que reiniciar");
        MtWifi_Close(r.w);
        Rig o(true);
        o.reg[0x70010200] = 0x7922;
        ck(o.Open() != NULL && o.loads.empty(), "un MT7922 no recibe el firmware del MT7921");
        MtWifi_Close(o.w);
    }
    // Archivos cortados o cambiados: ni una transferencia.
    for (int k = 0; k < 6; ++k) {
        Rig r(c2);
        if (k == 0) r.patch.resize(20);
        if (k == 1) r.ram.resize(20);
        if (k == 2) r.ram.resize(r.ram.size() / 2);
        if (k == 3) r.ram.assign(5000, 0xFF);
        if (k == 4) { if (!c2) continue; r.patch.assign(5000, 0xFF); }
        if (k == 5) { if (!c2) continue; r.patch.resize(r.patch.size() / 2); }
        ck(r.Open() != NULL && r.bad && r.sent.empty() && r.writes.empty(), "archivo de firmware malo: se dice y no se toca el chip");
        MtWifi_Close(r.w);
    }
    // Archivos mutados contra una pagina prohibida.
    Rig b(c2);
    Rng rnd(7);
    Frame ram = c2 ? Frame(b.ram.end() - 3000, b.ram.end()) : Frame(b.ram.begin(), b.ram.begin() + 3000);
    Frame patch(b.patch.begin(), b.patch.begin() + 1000);
    static Guarded gp, gr;
    for (int i = 0; i < 3000; ++i) {
        Frame x = ram, y = patch;
        for (int j = 0; j < 6; ++j) { x[c2 ? x.size() - 1 - rnd.Next() % 600 : rnd.Next() % 32] = (u8)rnd.Next(); y[rnd.Next() % 300] = (u8)rnd.Next(); }
        const u32 pn = rnd.Next() % 1001, rn = rnd.Next() % 3001;
        bool cnm;
        if (c2) { mt7921_fw f = { gp.Put(&y[0], pn), pn, gr.Put(&x[x.size() - rn], rn), rn }; mt7921_check_firmware(&f, &cnm); }
        else { mt76x2_fw f = { gp.Put(&y[0], pn), pn, gr.Put(&x[0], rn), rn }; mt76x2_check_firmware(&f); }
    }
}

int main() {
    TestPick();
    TestBoot7921();
    TestBoot76x2(0x76120044);
    TestBoot76x2(0x76320044);
    TestBoot76x2(0x76620022);
    for (int i = 0; i < 2; ++i) {
        TestNet(i == 0, 6);
        TestNet(i == 0, 36);
        TestFailures(i == 0);
    }
    TestHeld();
    printf("test_wifi_mt76: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
