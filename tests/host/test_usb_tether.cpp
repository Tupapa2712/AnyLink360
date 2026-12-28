// SPDX-License-Identifier: GPL-3.0-or-later
// Movil por USB: que se reclama, arranque con un movil simulado y tramas RNDIS, NCM y
// ECM, tambien cortadas y alteradas.
#include "wifi_test_util.h"
#include "../../src/usb_enet_logic.h"
#include "../../src/wifi/usb_tether_proto.h"
#include "../../src/wifi/wifi_thread.h"
#include <vector>

typedef std::vector<u8> Buf;
static void Le32To(u8* p, u32 v) { WbPutLe16(p, v); WbPutLe16(p + 2, v >> 16); }
static u32 Le32Of(const u8* p) { return WbLe16(p) | (static_cast<u32>(WbLe16(p + 2)) << 16); }

// --- Descriptores ------------------------------------------------------------------
static const char kRndisPhone[] =       // Android: RNDIS inalambrico
    "09 04 00 00 01 E0 01 03 05  05 24 00 10 01  05 24 01 00 01  04 24 02 00  05 24 06 00 01"
    "07 05 82 03 08 00 09  09 04 01 00 02 0A 00 00 06  07 05 81 02 00 02 00  07 05 01 02 00 02 00";
static const char kNcmPhone[] =         // Android reciente: NCM, datos en la alternativa 1
    "09 04 00 00 01 02 0D 00 05  05 24 00 10 01  05 24 06 00 01  0D 24 0F 09 00 00 00 00 EA 05 00 00 00"
    "06 24 1A 00 01 11  07 05 83 03 10 00 09  09 04 01 00 00 0A 00 01 00"
    "09 04 01 01 02 0A 00 01 07  07 05 81 02 00 02 00  07 05 02 02 00 02 00";
static const char kEcmPhone[] =
    "09 04 02 00 01 02 06 00 05  05 24 00 20 01  05 24 06 02 03  0D 24 0F 04 00 00 00 00 EA 05 00 00 00"
    "07 05 85 03 10 00 09  09 04 03 00 00 0A 00 00 00"
    "09 04 03 01 02 0A 00 00 07  07 05 84 02 00 02 00  07 05 03 02 00 02 00";

static bool Parse(const char* hex, TetherInfo* t) { Bytes b(hex); return Tether_ParseInterface(b.d, b.n, t); }

static void TestClaim() {
    TetherInfo t;
    ck(Parse(kRndisPhone, &t) && t.kind == TETHER_RNDIS && t.ctrlIf == 0 && t.dataIf == 1 && t.dataAlt == 0 &&
       t.intrIn == 0x82 && t.bulkIn == 0x81 && t.bulkOut == 0x01 && t.maxPkt == 512, "RNDIS de Android");
    ck(Parse(kNcmPhone, &t) && t.kind == TETHER_NCM && t.dataAlt == 1 && t.macString == 9 && t.bulkOut == 2, "NCM");
    ck(Parse(kEcmPhone, &t) && t.kind == TETHER_ECM && t.ctrlIf == 2 && t.dataIf == 3 && t.dataAlt == 1 && t.macString == 4, "ECM");

    // Todas las combinaciones de clase, subclase y protocolo: solo las cuatro previstas.
    int taken = 0;
    for (int c = 0; c < 256; ++c) for (int s = 0; s < 256; ++s) for (int p = 0; p < 256; ++p) {
        taken += Tether_KindOf(static_cast<u8>(c), static_cast<u8>(s), static_cast<u8>(p)) != TETHER_NONE ? 1 : 0;
    }
    ck(taken == 4, "solo cuatro combinaciones exactas");
    static const struct { u8 c, s, p; const char* what; } kNo[] = {
        { 0x06, 0x01, 0x01, "MTP y PTP" }, { 0xFF, 0x42, 0x01, "ADB" }, { 0x08, 0x06, 0x50, "almacenamiento" },
        { 0x09, 0x00, 0x00, "hub" }, { 0xE0, 0x01, 0x01, "Bluetooth" }, { 0x03, 0x00, 0x00, "HID" },
        { 0x01, 0x01, 0x00, "audio" }, { 0x02, 0x02, 0x01, "modem serie" }, { 0x02, 0x0E, 0x00, "MBIM" },
        { 0x02, 0x02, 0xFF, "RNDIS antiguo, igual que un modem" }, { 0xFF, 0xFF, 0x00, "de fabricante" },
        { 0xFF, 0x5D, 0x01, "mando de 360" }, { 0xFF, 0x47, 0xD0, "mando de Xbox One" }, { 0x0A, 0x00, 0x00, "datos sueltos" }
    };
    for (size_t i = 0; i < sizeof(kNo) / sizeof(kNo[0]); ++i) {
        Bytes b(kRndisPhone);
        b.d[5] = kNo[i].c; b.d[6] = kNo[i].s; b.d[7] = kNo[i].p;
        ck(!Tether_ParseInterface(b.d, b.n, &t), kNo[i].what);
    }
    // Lo que le falta a una funcion de red para serlo.
    { Bytes b(kRndisPhone); b.d[3] = 1; ck(!Tether_ParseInterface(b.d, b.n, &t), "la oferta tiene que ser la alternativa 0"); }
    { Bytes b(kRndisPhone); b.d[4] = 3; ck(!Tether_ParseInterface(b.d, b.n, &t), "control con tres endpoints"); }
    { Bytes b(kRndisPhone); b.d[40] = 0xFF; ck(!Tether_ParseInterface(b.d, b.n, &t), "datos que no son CDC"); }
    { Bytes b(kRndisPhone); b.d[27] = 0; ck(!Tether_ParseInterface(b.d, b.n, &t), "control y datos en la misma interfaz"); }
    { Bytes b(kNcmPhone); b.d[22] = 0; ck(!Tether_ParseInterface(b.d, b.n, &t), "CDC sin MAC"); }
    ck(!Tether_ParseInterface(NULL, 60, &t), "sin descriptor");

    static Guarded page;
    static const char* const kAll[3] = { kRndisPhone, kNcmPhone, kEcmPhone };
    Rng rng(3);
    for (int k = 0; k < 3; ++k) {
        Bytes b(kAll[k]);
        for (u32 n = 0; n < b.n; ++n) ck(!Tether_ParseInterface(page.Put(b.d, n), n, &t) , "descriptor cortado: no se reclama");
        for (int i = 0; i < 40000; ++i) {
            Bytes x = b;
            for (int j = 0; j < 3; ++j) x.d[rng.Next() % x.n] = static_cast<u8>(rng.Next());
            if (Tether_ParseInterface(page.Put(x.d, x.n), x.n, &t)) {
                if (t.bulkIn == 0 || t.bulkOut == 0 || t.maxPkt == 0 || t.kind == TETHER_NONE) { ck(false, "reclamado a medias"); break; }
            }
        }
    }
    // Los adaptadores USB Ethernet conocidos tambien ofrecen ECM o NCM: los descarta el driver.
    ck(UsbEnetLogic_IsAllowedId(0x0BDA, 0x8153, 0x3000) && UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0200), "cable de red: de su driver");
}

// --- Movil simulado ------------------------------------------------------------------
struct Phone {
    u8 kind;
    std::vector<Buf> replies;
    int stalls, alt, naps, keepalives, asks;
    u32 filter, inputSize, maxTransfer, media, formats, inMax;
    bool dead, halted, noise, badMac, naping;
    Phone(u8 k) : kind(k), stalls(0), alt(0), naps(0), keepalives(0), asks(0), filter(0), inputSize(0), maxTransfer(16384), media(0),
                  formats(3), inMax(65536), dead(false), halted(false), noise(false), badMac(false), naping(true) {}

    void Reply(u32 type, u32 id, u32 status, const u8* data, u32 n) {
        const u32 head = type == 0x80000002u ? 52 : type == 0x80000004u ? 24 : 16;
        Buf b(head + n, 0);
        Le32To(&b[0], type); Le32To(&b[4], head + n); Le32To(&b[8], id); Le32To(&b[12], status);
        if (type == 0x80000002u) { Le32To(&b[16], 1); Le32To(&b[32], 1); Le32To(&b[36], maxTransfer); }
        if (type == 0x80000004u) { Le32To(&b[16], n); Le32To(&b[20], 16); }
        if (n) memcpy(&b[head], data, n);
        replies.push_back(b);
    }
    static bool Control(void* x, u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len) {
        Phone* p = static_cast<Phone*>(x);
        if (p->dead) return false;
        if (type == 0x21 && req == 0x00) {
            const u32 msg = Le32Of(buf), id = Le32Of(buf + 8);
            ck(p->kind == TETHER_RNDIS && index == 0 && len == Le32Of(buf + 4), "mensaje con su longitud");
            ++p->asks;
            if (p->noise) {                     // antes de contestar, otras cosas
                u8 k[12]; Le32To(k, 8); Le32To(k + 4, 12); Le32To(k + 8, 77);
                p->replies.push_back(Buf(k, k + 12));
                p->Reply(0x80000004u, id + 50, 0, NULL, 0);
                p->noise = false;
            }
            if (msg == 2) p->Reply(0x80000002u, id, 0, NULL, 0);
            else if (msg == 3) p->halted = true;
            else if (msg == 0x80000008u) ++p->keepalives;
            else if (msg == 5) { p->filter = Le32Of(buf + 28); p->Reply(0x80000005u, id, 0, NULL, 0); }
            else if (msg == 4 && Le32Of(buf + 12) == RNDIS_OID_PERMANENT_MAC) {
                u8 mac[6] = { 0x02, 1, 2, 3, 4, 5 };
                if (p->badMac) mac[0] = 3;
                p->Reply(0x80000004u, id, 0, mac, 6);
            } else if (msg == 4) { u8 v[4]; Le32To(v, p->media); p->Reply(0x80000004u, id, 0, v, 4); }
            return true;
        }
        if (type == 0xA1 && req == 0x01) {
            if (p->replies.empty()) { ++p->stalls; return false; }
            const Buf b = p->replies[0];
            p->replies.erase(p->replies.begin());
            memcpy(buf, &b[0], b.size() < len ? b.size() : len);
            return true;
        }
        if (type == 0xA1 && req == 0x80) {
            ck(p->alt == 0 && len == 28, "parametros con los datos apagados");
            WbPutLe16(buf, 28); WbPutLe16(buf + 2, p->formats); Le32To(buf + 4, p->inMax); WbPutLe16(buf + 8, 4);
            WbPutLe16(buf + 12, 4); Le32To(buf + 16, 16384); WbPutLe16(buf + 20, 4); WbPutLe16(buf + 24, 4);
            return true;
        }
        if (type == 0x21 && req == 0x84) return value == 0;
        if (type == 0x21 && req == 0x86) { p->inputSize = Le32Of(buf); return true; }
        if (type == 0x21 && req == 0x43) { p->filter = value; return true; }
        if (type == 0x01 && req == 0x0B) { p->alt = value; return true; }
        if (type == 0x80 && req == 0x06 && (value >> 8) == 3) {
            static const char k[] = "0211AAbb33cC";
            buf[0] = 26; buf[1] = 3;
            for (int i = 0; i < 12; ++i) buf[2 + 2 * i] = static_cast<u8>(k[i]);
            if (p->badMac) buf[4] = 'x';
            return true;
        }
        ck(false, "peticion inesperada");
        return false;
    }
    static bool Nap(void* x, u32) { Phone* p = static_cast<Phone*>(x); ++p->naps; return p->naping; }
};

static const char* Start(Phone& p, const char* desc, TetherLink* l) {
    TetherInfo t;
    ck(Parse(desc, &t), "descriptor");
    const TetherIo io = { &p, Phone::Control, Phone::Nap };
    static u8 s[TETHER_CTL_BYTES];
    return Tether_Start(l, &t, &io, s);
}

static void TestStart() {
    static u8 s[TETHER_CTL_BYTES];
    TetherLink l;
    {
        Phone p(TETHER_RNDIS); p.noise = true;
        ck(Start(p, kRndisPhone, &l) == NULL && l.up && l.mac[5] == 5 && p.filter == RNDIS_FILTER, "RNDIS arranca");
        ck(p.keepalives == 1, "contesta al movil aunque pregunte en medio");
        const TetherIo io = { &p, Phone::Control, Phone::Nap };
        p.media = 1; ck(Tether_Alive(&l, &io, s) && !l.up, "sin datos en el movil: enlace abajo");
        p.media = 0; ck(Tether_Alive(&l, &io, s) && l.up, "y arriba al volver");
        Tether_Stop(&l, &io, s); ck(p.halted && !l.up, "despedida");
        p.dead = true;
        ck(Tether_Alive(&l, &io, s) && Tether_Alive(&l, &io, s) && !Tether_Alive(&l, &io, s), "tres silencios y se da por perdido");
    }
    { Phone p(TETHER_RNDIS); p.maxTransfer = 1000; ck(Start(p, kRndisPhone, &l) != NULL, "transferencias demasiado cortas"); }
    { Phone p(TETHER_RNDIS); p.badMac = true; ck(Start(p, kRndisPhone, &l) != NULL, "MAC de grupo"); }
    { Phone p(TETHER_RNDIS); p.dead = true; ck(Start(p, kRndisPhone, &l) != NULL, "mudo"); }
    { Phone p(TETHER_RNDIS); p.naping = false; ck(Start(p, kRndisPhone, &l) != NULL && p.naps == 1, "desenchufado: sale enseguida"); }
    { Phone p(TETHER_NCM); ck(Start(p, kNcmPhone, &l) == NULL && p.alt == 1 && p.inputSize == TETHER_RX_BYTES && l.mac[0] == 2 && l.mac[5] == 0xCC, "NCM arranca");
      const TetherIo io = { &p, Phone::Control, Phone::Nap }; Tether_Stop(&l, &io, s); ck(p.alt == 0, "y apaga los datos al salir"); }
    { Phone p(TETHER_NCM); p.formats = 2; ck(Start(p, kNcmPhone, &l) != NULL, "NCM sin bloques de 16 bits"); }
    { Phone p(TETHER_NCM); p.inMax = 100; ck(Start(p, kNcmPhone, &l) != NULL, "NCM con un bloque ridiculo"); }
    { Phone p(TETHER_ECM); ck(Start(p, kEcmPhone, &l) == NULL && p.alt == 1, "ECM arranca"); }
    { Phone p(TETHER_ECM); p.badMac = true; ck(Start(p, kEcmPhone, &l) != NULL, "MAC que no es hexadecimal"); }
}

// --- Tramas --------------------------------------------------------------------------
static std::vector<Buf> g_got;
static void Take(void*, const u8* e, u32 n) {
    if (n < 14 || n > 1514) ck(false, "trama fuera de tamano");
    g_got.push_back(Buf(e, e + n));
}
static u32 Unpack(u8 kind, const u8* p, u32 n, u32* bad) { g_got.clear(); *bad = 0; return Tether_Unpack(kind, p, n, Take, NULL, bad); }

static void TestFrames() {
    static Guarded page;
    NcmParams ncm;
    memset(&ncm, 0, sizeof(ncm));
    ncm.divisor = 4; ncm.align = 4; ncm.outMax = 16384;
    u8 out[TETHER_TX_BYTES];
    u32 bad;
    for (u8 kind = TETHER_RNDIS; kind <= TETHER_ECM; ++kind) {
        bool same = true, zlp = false;
        for (u32 n = 14; n <= 1514; ++n) {
            Buf f(n);
            for (u32 i = 0; i < n; ++i) f[i] = static_cast<u8>(i * 7 + n);
            const u32 t = Tether_Pack(kind, &ncm, static_cast<u16>(n), &f[0], n, out, sizeof(out));
            zlp = zlp || t == 0 || t % 512 == 0;
            Unpack(kind, page.Put(out, t), t, &bad);
            same = same && bad == 0 && g_got.size() == 1 && g_got[0].size() >= n && memcmp(&g_got[0][0], &f[0], n) == 0 &&
                   (g_got[0].size() == n || (kind == TETHER_ECM && g_got[0].size() == n + 1 && n % 512 == 0));
        }
        ck(same, "ida y vuelta de todos los tamanos");
        ck(!zlp, "nunca un multiplo de 512");
        ck(Tether_Pack(kind, &ncm, 0, out, 13, out, sizeof(out)) == 0 && Tether_Pack(kind, &ncm, 0, out, 1515, out, sizeof(out)) == 0, "ni corta ni larga");
    }
    u8 tight[1500]; Buf big(1514, 1);
    for (u8 kind = TETHER_RNDIS; kind <= TETHER_ECM; ++kind) ck(Tether_Pack(kind, &ncm, 0, &big[0], 1514, tight, sizeof(tight)) == 0, "no cabe");
    ncm.divisor = 256; ncm.remainder = 14;
    ck(Tether_Pack(TETHER_NCM, &ncm, 0, &big[0], 1514, out, sizeof(out)) != 0 && WbLe16(out + 20) % 256 == 14, "alineacion pedida");

    // Varias tramas por transferencia.
    Buf two;
    for (int i = 0; i < 3; ++i) {
        Buf f(60 + i, static_cast<u8>(i));
        const u32 t = Tether_Pack(TETHER_RNDIS, NULL, 0, &f[0], static_cast<u32>(f.size()), out, sizeof(out));
        two.insert(two.end(), out, out + t);
    }
    ck(Unpack(TETHER_RNDIS, &two[0], static_cast<u32>(two.size()), &bad) == 3 && bad == 0 && g_got[2].size() == 62, "tres mensajes RNDIS seguidos");
    Bytes nc("4E434D48 0C00 0000 6000 0C00  4E434D30 1400 0000 2000 1000 3000 1000 0000 0000");
    nc.n = 0x60;
    ck(Unpack(TETHER_NCM, nc.d, nc.n, &bad) == 2 && bad == 0, "dos tramas NCM en un bloque");
    { Bytes c = nc; c.d[15] = 0x31; ck(Unpack(TETHER_NCM, c.d, c.n, &bad) == 0 && bad == 2, "con CRC quedan 12 bytes: no son tramas"); }
    { Bytes c = nc; c.d[8] = 0; ck(Unpack(TETHER_NCM, c.d, c.n, &bad) == 2, "bloque sin longitud declarada"); }
    { Bytes c = nc; c.d[18] = 0x0C; ck(Unpack(TETHER_NCM, c.d, c.n, &bad) == 2 && bad == 1, "lista en circulo: se corta"); }
    { Bytes c = nc; c.d[20] = 0xFF; c.d[21] = 0xFF; ck(Unpack(TETHER_NCM, c.d, c.n, &bad) == 1 && bad == 1, "desplazamiento fuera"); }

    // Valores de 32 bits que darian la vuelta al sumar.
    static const u32 kEvil[] = { 0, 1, 7, 8, 35, 36, 43, 44, 0x7FFFFFFF, 0x80000000, 0xFFFFFFC0, 0xFFFFFFF4, 0xFFFFFFF8, 0xFFFFFFFF };
    const int ne = sizeof(kEvil) / sizeof(kEvil[0]);
    const u32 t = Tether_Pack(TETHER_RNDIS, NULL, 0, &big[0], 100, out, sizeof(out));
    for (int field = 4; field <= 12; field += 4) for (int a = 0; a < ne; ++a) for (int b = 0; b < ne; ++b) {
        u8 x[TETHER_TX_BYTES]; memcpy(x, out, t);
        Le32To(x + field, kEvil[a]);
        if (field == 8) Le32To(x + 12, kEvil[b]);
        Unpack(TETHER_RNDIS, page.Put(x, t), t, &bad);
    }
    ck(true, "valores enormes: sin leer de mas");

    Rng rng(11);
    for (int i = 0; i < 200000; ++i) {
        const u8 kind = static_cast<u8>(TETHER_RNDIS + i % 3);
        Buf x;
        if (kind == TETHER_RNDIS) x = two; else x.assign(nc.d, nc.d + nc.n);
        for (int k = 0; k < 4; ++k) x[rng.Next() % (k < 2 ? 48 : x.size())] = static_cast<u8>(rng.Next());
        const u32 n = rng.Next() % (static_cast<u32>(x.size()) + 1);
        Unpack(kind, page.Put(&x[0], n), n, &bad);
    }
    ck(true, "tramas danadas y cortadas: sin leer de mas");

    // Respuestas de control danadas.
    RndisReply r;
    Phone p(TETHER_RNDIS); u8 v[4] = { 0 }; p.Reply(0x80000004u, 5, 0, v, 4);
    const Buf rep = p.replies[0];
    for (u32 n = 0; n <= rep.size(); ++n) Rndis_ParseReply(page.Put(&rep[0], n), n, 4, 5, &r);
    for (int i = 0; i < 100000; ++i) {
        Buf x = rep;
        for (int k = 0; k < 3; ++k) x[4 + rng.Next() % (x.size() - 4)] = (rng.Next() & 1) ? 0xFF : static_cast<u8>(rng.Next());
        const u8* q = page.Put(&x[0], static_cast<u32>(x.size()));
        if (Rndis_ParseReply(q, static_cast<u32>(x.size()), 4, 5, &r) == RNDIS_DONE && r.dataLen) {
            if (r.data < q || r.dataLen > x.size() || r.data + r.dataLen > q + x.size()) { ck(false, "dato fuera del mensaje"); break; }
        }
    }
    NcmParams np; u8 raw[28];
    for (int i = 0; i < 50000; ++i) {
        for (int k = 0; k < 28; ++k) raw[k] = static_cast<u8>(rng.Next() & (k & 1 ? 1 : 255));
        raw[0] = 28; raw[1] = 0;
        if (Ncm_ParseParams(raw, 28, &np)) {
            const u32 t2 = Tether_Pack(TETHER_NCM, &np, 1, &big[0], 1514, out, sizeof(out));
            if (t2 == 0 || Unpack(TETHER_NCM, out, t2, &bad) != 1) { ck(false, "parametros aceptados que no sirven"); break; }
        }
    }
}

static void TestSourceRule() {
    ck(WifiSource_MayReplace(false, false, false) && WifiSource_MayReplace(false, false, true), "sitio libre");
    ck(WifiSource_MayReplace(true, true, false), "un Wi-Fi aparta al movil");
    ck(!WifiSource_MayReplace(true, false, true) && !WifiSource_MayReplace(true, false, false) &&
       !WifiSource_MayReplace(true, true, true), "el movil no aparta a nadie");
}

int main() {
    TestClaim();
    TestStart();
    TestFrames();
    TestSourceRule();
    printf("%d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
