// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_tether_proto.h"

#include <string.h>

namespace {

inline u32 Le32(const u8* p) {
    return p[0] | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24);
}
inline void PutLe32(u8* p, u32 v) {
    p[0] = static_cast<u8>(v); p[1] = static_cast<u8>(v >> 8);
    p[2] = static_cast<u8>(v >> 16); p[3] = static_cast<u8>(v >> 24);
}

static const u32 kSigNth16  = 0x484D434Eu;      // "NCMH"
static const u32 kSigNdp16  = 0x304D434Eu;      // "NCM0": sin CRC
static const u32 kSigNdp16C = 0x314D434Eu;      // "NCM1": con CRC de 4 bytes al final
static const u32 kRndisHeader = 44u;
static const u32 kNthLen = 12u;
static const u32 kNdpLen = 16u;                 // cabecera, una trama y el final
static const int kMaxNdps = 32;

bool FrameLen(u32 n) { return n >= 14u && n <= TETHER_MAX_FRAME; }

u32 UnpackRndis(const u8* p, u32 len, TetherFrameFn fn, void* ctx, u32* bad) {
    u32 frames = 0u;
    while (len >= 8u) {
        const u32 type = Le32(p);
        const u32 msg = Le32(p + 4);
        if (type == 0u && msg == 0u) break;     // relleno tras el ultimo mensaje
        if (type != 1u || msg < kRndisHeader || msg > len) { ++*bad; break; }
        // El desplazamiento se cuenta desde su propio campo, 8 bytes tras el principio.
        const u32 room = msg - 8u;
        const u32 off = Le32(p + 8);
        const u32 n = Le32(p + 12);
        if (off < kRndisHeader - 8u || off > room || n > room - off || !FrameLen(n)) {
            ++*bad;
        } else {
            fn(ctx, p + 8u + off, n);
            ++frames;
        }
        p += msg;
        len -= msg;
    }
    return frames;
}

u32 UnpackNcm(const u8* p, u32 len, TetherFrameFn fn, void* ctx, u32* bad) {
    if (len < kNthLen || Le32(p) != kSigNth16 || WbLe16(p + 4) != kNthLen) { ++*bad; return 0u; }
    u32 block = WbLe16(p + 8);
    if (block == 0u) block = len;               // sin longitud: hasta el paquete corto
    if (block > len || block < kNthLen) { ++*bad; return 0u; }
    u32 frames = 0u;
    u32 at = WbLe16(p + 10);
    u32 last = 0u;
    for (int i = 0; at != 0u && i < kMaxNdps; ++i) {
        // Siempre hacia delante: una lista en circulo se corta aqui.
        if (at <= last || (at & 3u) != 0u || at < kNthLen || at > block || block - at < kNdpLen) { ++*bad; break; }
        const u8* d = p + at;
        const u32 sig = Le32(d);
        const u32 dl = WbLe16(d + 4);
        if ((sig != kSigNdp16 && sig != kSigNdp16C) || dl < kNdpLen || dl > block - at) { ++*bad; break; }
        const u32 crc = sig == kSigNdp16C ? 4u : 0u;
        for (u32 e = 8u; dl - e >= 4u; e += 4u) {
            const u32 off = WbLe16(d + e);
            const u32 n = WbLe16(d + e + 2u);
            if (off == 0u || n == 0u) break;
            if (off < kNthLen || off > block || n > block - off || n < crc || !FrameLen(n - crc)) { ++*bad; continue; }
            fn(ctx, p + off, n - crc);
            ++frames;
        }
        last = at;
        at = WbLe16(d + 6);
    }
    return frames;
}

} // namespace

const char* Tether_KindName(u8 kind) {
    switch (kind) {
        case TETHER_RNDIS: return "RNDIS";
        case TETHER_NCM:   return "CDC-NCM";
        case TETHER_ECM:   return "CDC-ECM";
        default:           return "ninguno";
    }
}

u8 Tether_KindOf(u8 cls, u8 sub, u8 proto) {
    if (cls == 0xE0u && sub == 0x01u && proto == 0x03u) return TETHER_RNDIS;    // RNDIS inalambrico: Android
    if (cls == 0xEFu && sub == 0x04u && proto == 0x01u) return TETHER_RNDIS;    // RNDIS sobre Ethernet
    if (cls == 0x02u && sub == 0x0Du && proto == 0x00u) return TETHER_NCM;
    if (cls == 0x02u && sub == 0x06u && proto == 0x00u) return TETHER_ECM;
    return TETHER_NONE;
}

bool Tether_ParseInterface(const u8* p, u32 len, TetherInfo* out) {
    memset(out, 0, sizeof(*out));
    if (!p || len < 9u || p[0] < 9u || p[0] > len || p[1] != 0x04u || p[3] != 0u || p[4] != 1u) return false;
    TetherInfo t;
    memset(&t, 0, sizeof(t));
    t.kind = Tether_KindOf(p[5], p[6], p[7]);
    if (t.kind == TETHER_NONE || p[2] == 0xFFu) return false;
    t.ctrlIf = p[2];
    t.dataIf = static_cast<u8>(p[2] + 1u);
    bool inData = false, wrong = false;
    for (u32 off = p[0]; len - off >= 2u; ) {
        const u8* d = p + off;
        const u32 n = d[0];
        if (n < 2u || n > len - off) break;
        if (d[1] == 0x04u) {
            if (inData && !wrong && t.bulkIn != 0u && t.bulkOut != 0u) break;   // ya esta todo
            if (n < 9u || d[2] != t.dataIf || t.intrIn == 0u) return false;
            // Datos CDC. El protocolo 1 es el de los bloques NCM.
            if (d[5] != 0x0Au || d[6] != 0x00u || d[7] != (t.kind == TETHER_NCM ? 0x01u : 0x00u)) return false;
            inData = true;
            wrong = d[4] != 2u;
            t.dataAlt = d[3];
            t.bulkIn = t.bulkOut = 0u;
            t.maxPkt = 0u;
        } else if (d[1] == 0x05u && n >= 7u) {
            const u8 type = static_cast<u8>(d[3] & 3u);
            const u16 pkt = static_cast<u16>(WbLe16(d + 4) & 0x07FFu);
            if (!inData) {
                if (type == 3u && (d[2] & 0x80u) != 0u) t.intrIn = d[2];
            } else if (type != 2u || (t.maxPkt != 0u && t.maxPkt != pkt)) {
                wrong = true;
            } else {
                t.maxPkt = pkt;
                if ((d[2] & 0x80u) != 0u) t.bulkIn = d[2]; else t.bulkOut = d[2];
            }
        } else if (d[1] == 0x24u && !inData && n >= 3u) {
            if (d[2] == 0x06u && n >= 5u) {                             // union: control y datos
                if (d[3] != t.ctrlIf || d[4] == t.ctrlIf) return false;
                t.dataIf = d[4];
            } else if (d[2] == 0x0Fu && n >= 13u) {
                t.macString = d[3];
            }
        } else if (d[1] == 0x02u || d[1] == 0x0Bu) {
            break;                                                      // otra configuracion u otra funcion
        }
        off += n;
    }
    if (!inData || wrong || t.bulkIn == 0u || t.bulkOut == 0u || t.maxPkt == 0u) return false;
    if (t.kind != TETHER_RNDIS && t.macString == 0u) return false;
    *out = t;
    return true;
}

bool Tether_MacOk(const u8* mac) {
    return (mac[0] & 1u) == 0u && (mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5]) != 0u;
}

bool Tether_ParseMacString(const u8* d, u32 len, u8 mac[6]) {
    if (!d || len < 26u || d[0] < 26u || d[1] != 0x03u) return false;
    u8 m[6];
    for (int i = 0; i < 12; ++i) {
        const u8 c = d[2 + 2 * i];
        if (d[3 + 2 * i] != 0u) return false;
        u8 v;
        if (c >= '0' && c <= '9') v = static_cast<u8>(c - '0');
        else if (c >= 'A' && c <= 'F') v = static_cast<u8>(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') v = static_cast<u8>(c - 'a' + 10);
        else return false;
        m[i / 2] = static_cast<u8>((i & 1) ? (m[i / 2] | v) : (v << 4));
    }
    if (!Tether_MacOk(m)) return false;
    memcpy(mac, m, 6u);
    return true;
}

// --- RNDIS ---------------------------------------------------------------------

u32 Rndis_BuildInitialize(u8* out, u32 cap, u32 id) {
    if (cap < 24u) return 0u;
    PutLe32(out, 2u);
    PutLe32(out + 4, 24u);
    PutLe32(out + 8, id);
    PutLe32(out + 12, 1u);                      // version 1.0
    PutLe32(out + 16, 0u);
    PutLe32(out + 20, TETHER_RX_BYTES);
    return 24u;
}

u32 Rndis_BuildQuery(u8* out, u32 cap, u32 id, u32 oid) {
    if (cap < 28u) return 0u;
    memset(out, 0, 28u);
    PutLe32(out, 4u);
    PutLe32(out + 4, 28u);
    PutLe32(out + 8, id);
    PutLe32(out + 12, oid);
    return 28u;
}

u32 Rndis_BuildSet32(u8* out, u32 cap, u32 id, u32 oid, u32 value) {
    if (cap < 32u) return 0u;
    memset(out, 0, 32u);
    PutLe32(out, 5u);
    PutLe32(out + 4, 32u);
    PutLe32(out + 8, id);
    PutLe32(out + 12, oid);
    PutLe32(out + 16, 4u);
    PutLe32(out + 20, 20u);                     // desde el numero de peticion
    PutLe32(out + 28, value);
    return 32u;
}

u32 Rndis_BuildHalt(u8* out, u32 cap, u32 id) {
    if (cap < 12u) return 0u;
    PutLe32(out, 3u);
    PutLe32(out + 4, 12u);
    PutLe32(out + 8, id);
    return 12u;
}

u32 Rndis_BuildKeepaliveAnswer(u8* out, u32 cap, u32 id) {
    if (cap < 16u) return 0u;
    PutLe32(out, 0x80000008u);
    PutLe32(out + 4, 16u);
    PutLe32(out + 8, id);
    PutLe32(out + 12, 0u);
    return 16u;
}

u8 Rndis_ParseReply(const u8* p, u32 len, u32 sent, u32 id, RndisReply* out) {
    memset(out, 0, sizeof(*out));
    if (!p || len < 12u) return RNDIS_NOTHING;
    const u32 type = Le32(p);
    const u32 msg = Le32(p + 4);
    if (msg < 12u || msg > len) return RNDIS_NOTHING;
    if (type == 8u) {
        out->id = Le32(p + 8);
        return RNDIS_KEEPALIVE;
    }
    if (type == 7u) {
        out->status = Le32(p + 8);
        if (out->status == 0x4001000Bu) return RNDIS_LINK_UP;
        return out->status == 0x4001000Cu ? RNDIS_LINK_DOWN : RNDIS_NOTHING;
    }
    if (type != (0x80000000u | sent) || msg < 16u || Le32(p + 8) != id) return RNDIS_NOTHING;
    out->id = id;
    out->status = Le32(p + 12);
    if (out->status != 0u) return RNDIS_REFUSED;
    if (sent == 2u) {
        if (msg < 40u) return RNDIS_REFUSED;
        out->maxTransfer = Le32(p + 36);
    } else if (sent == 4u) {
        if (msg < 24u) return RNDIS_REFUSED;
        const u32 room = msg - 8u;
        const u32 n = Le32(p + 16);
        const u32 off = Le32(p + 20);
        if (n != 0u && (off < 16u || off > room || n > room - off)) return RNDIS_REFUSED;
        out->data = n != 0u ? p + 8u + off : NULL;
        out->dataLen = n;
    }
    return RNDIS_DONE;
}

// --- NCM -----------------------------------------------------------------------

bool Ncm_ParseParams(const u8* p, u32 len, NcmParams* out) {
    memset(out, 0, sizeof(*out));
    if (!p || len < 28u || WbLe16(p) < 28u) return false;
    const u16 formats = WbLe16(p + 2);
    NcmParams n;
    n.inMax = Le32(p + 4);
    n.outMax = Le32(p + 16);
    n.divisor = WbLe16(p + 20);
    n.remainder = WbLe16(p + 22);
    n.align = WbLe16(p + 24);
    n.has32 = (formats & 2u) != 0u;
    if ((formats & 1u) == 0u || n.inMax < 2048u) return false;
    if (n.align < 4u) n.align = 4u;
    if (n.divisor == 0u) { n.divisor = 1u; n.remainder = 0u; }
    // Con mas relleno que esto una trama no cabria en el buffer de envio.
    if (n.align > 256u || (n.align & (n.align - 1u)) != 0u || n.divisor > 256u || n.remainder >= n.divisor) return false;
    if (n.outMax < kNthLen + kNdpLen + 512u + TETHER_MAX_FRAME) return false;
    *out = n;
    return true;
}

// --- Tramas --------------------------------------------------------------------

u32 Tether_Unpack(u8 kind, const u8* p, u32 len, TetherFrameFn fn, void* ctx, u32* bad) {
    if (!p || len == 0u) return 0u;
    if (kind == TETHER_RNDIS) return UnpackRndis(p, len, fn, ctx, bad);
    if (kind == TETHER_NCM) return UnpackNcm(p, len, fn, ctx, bad);
    if (kind != TETHER_ECM) return 0u;
    if (!FrameLen(len)) { ++*bad; return 0u; }
    fn(ctx, p, len);
    return 1u;
}

u32 Tether_Pack(u8 kind, const NcmParams* ncm, u16 seq, const u8* eth, u32 len, u8* out, u32 cap) {
    if (!eth || !out || !FrameLen(len)) return 0u;
    u32 head = 0u;
    if (kind == TETHER_RNDIS) {
        head = kRndisHeader;
    } else if (kind == TETHER_NCM) {
        if (!ncm || ncm->divisor == 0u || ncm->align < 4u) return 0u;
        const u32 ndp = (kNthLen + ncm->align - 1u) / ncm->align * ncm->align;
        head = ndp + kNdpLen;
        while (head % ncm->divisor != ncm->remainder) {
            if (++head > cap) return 0u;
        }
        if (head > cap) return 0u;
        memset(out, 0, head);
        PutLe32(out, kSigNth16);
        WbPutLe16(out + 4, kNthLen);
        WbPutLe16(out + 6, seq);
        WbPutLe16(out + 10, ndp);
        PutLe32(out + ndp, kSigNdp16);
        WbPutLe16(out + ndp + 4, kNdpLen);
        WbPutLe16(out + ndp + 8, head);
        WbPutLe16(out + ndp + 10, len);
    } else if (kind != TETHER_ECM) {
        return 0u;
    }
    if (head > cap || len > cap - head) return 0u;
    u32 total = head + len;
    if (kind == TETHER_RNDIS) {
        memset(out, 0, head);
        PutLe32(out, 1u);
        PutLe32(out + 4, total);
        PutLe32(out + 8, kRndisHeader - 8u);
        PutLe32(out + 12, len);
    }
    memcpy(out + head, eth, len);
    if (total % TETHER_BULK_PKT == 0u) {
        if (total == cap) return 0u;
        out[total++] = 0u;
    }
    if (kind == TETHER_NCM) WbPutLe16(out + 8, total);
    return total;
}

// --- Arranque -------------------------------------------------------------------

static const int kReplyTries = 20;
static const int kMaxMisses = 3;

// Envia el mensaje que hay en scratch y espera su respuesta.
static u8 RndisAsk(TetherLink* l, const TetherIo* io, u8* scratch, u32 len, u32 sent, u32 id, RndisReply* r) {
    memset(r, 0, sizeof(*r));
    if (len == 0u || !io->control(io->ctx, 0x21u, 0x00u, 0u, l->info.ctrlIf, scratch, static_cast<u16>(len))) {
        return RNDIS_NOTHING;
    }
    for (int i = 0; i < kReplyTries; ++i) {
        // Preguntar antes de tiempo hace que algunos rechacen la peticion.
        if (!io->nap(io->ctx, i < 4 ? 20u : 100u)) return RNDIS_NOTHING;
        memset(scratch, 0, TETHER_CTL_BYTES);
        if (!io->control(io->ctx, 0xA1u, 0x01u, 0u, l->info.ctrlIf, scratch, static_cast<u16>(TETHER_CTL_BYTES))) continue;
        const u8 k = Rndis_ParseReply(scratch, TETHER_CTL_BYTES, sent, id, r);
        if (k == RNDIS_DONE || k == RNDIS_REFUSED) return k;
        if (k == RNDIS_LINK_UP) l->up = true;
        if (k == RNDIS_LINK_DOWN) l->up = false;
        if (k == RNDIS_KEEPALIVE) {
            const u32 n = Rndis_BuildKeepaliveAnswer(scratch, TETHER_CTL_BYTES, r->id);
            io->control(io->ctx, 0x21u, 0x00u, 0u, l->info.ctrlIf, scratch, static_cast<u16>(n));
        }
    }
    return RNDIS_NOTHING;
}

static const char* StartRndis(TetherLink* l, const TetherIo* io, u8* s) {
    RndisReply r;
    u32 id = l->nextId++;
    if (RndisAsk(l, io, s, Rndis_BuildInitialize(s, TETHER_CTL_BYTES, id), 2u, id, &r) != RNDIS_DONE) {
        return "el movil no contesta al inicio de RNDIS";
    }
    l->txMax = r.maxTransfer;
    if (l->txMax < kRndisHeader + TETHER_MAX_FRAME) return "el movil no admite tramas de tamano normal";
    id = l->nextId++;
    if (RndisAsk(l, io, s, Rndis_BuildQuery(s, TETHER_CTL_BYTES, id, RNDIS_OID_PERMANENT_MAC), 4u, id, &r) != RNDIS_DONE ||
        r.dataLen < 6u || !Tether_MacOk(r.data)) {
        return "el movil no da una direccion de red";
    }
    memcpy(l->mac, r.data, 6u);
    id = l->nextId++;
    if (RndisAsk(l, io, s, Rndis_BuildSet32(s, TETHER_CTL_BYTES, id, RNDIS_OID_PACKET_FILTER, RNDIS_FILTER), 5u, id, &r) !=
        RNDIS_DONE) {
        return "el movil no abre el paso de datos";
    }
    l->up = true;
    return NULL;
}

static const char* StartCdc(TetherLink* l, const TetherIo* io, u8* s) {
    const u16 ctrl = l->info.ctrlIf, data = l->info.dataIf;
    // Los datos, apagados mientras se ajusta: la alternativa 0 no tiene endpoints.
    if (l->info.dataAlt != 0u) io->control(io->ctx, 0x01u, 0x0Bu, 0u, data, NULL, 0u);
    if (l->info.kind == TETHER_NCM) {
        memset(s, 0, 28u);
        if (!io->control(io->ctx, 0xA1u, 0x80u, 0u, ctrl, s, 28u) || !Ncm_ParseParams(s, 28u, &l->ncm)) {
            return "parametros NCM no validos";
        }
        if (l->ncm.has32 && !io->control(io->ctx, 0x21u, 0x84u, 0u, ctrl, NULL, 0u)) return "no acepta bloques NCM de 16 bits";
        if (l->ncm.inMax > TETHER_RX_BYTES) {
            PutLe32(s, TETHER_RX_BYTES);
            if (!io->control(io->ctx, 0x21u, 0x86u, 0u, ctrl, s, 4u)) return "no acepta el tamano de bloque NCM";
        }
        l->txMax = l->ncm.outMax;
    }
    memset(s, 0, 64u);
    if (!io->control(io->ctx, 0x80u, 0x06u, static_cast<u16>(0x0300u | l->info.macString), 0x0409u, s, 64u) ||
        !Tether_ParseMacString(s, 64u, l->mac)) {
        return "el movil no da una direccion de red";
    }
    if (!io->control(io->ctx, 0x01u, 0x0Bu, l->info.dataAlt, data, NULL, 0u) && l->info.dataAlt != 0u) {
        return "no se pudo abrir la interfaz de datos";
    }
    // Multicast, dirigidas y broadcast. Es opcional: sin ella pasa lo que decida el movil.
    io->control(io->ctx, 0x21u, 0x43u, 0x000Eu, ctrl, NULL, 0u);
    l->up = true;
    return NULL;
}

const char* Tether_Start(TetherLink* l, const TetherInfo* info, const TetherIo* io, u8* scratch) {
    memset(l, 0, sizeof(*l));
    l->info = *info;
    l->nextId = 1u;
    l->txMax = TETHER_TX_BYTES;
    if (info->kind == TETHER_RNDIS) return StartRndis(l, io, scratch);
    return info->kind == TETHER_NONE ? "interfaz desconocida" : StartCdc(l, io, scratch);
}

bool Tether_Alive(TetherLink* l, const TetherIo* io, u8* scratch) {
    if (l->info.kind != TETHER_RNDIS) return true;
    RndisReply r;
    const u32 id = l->nextId++;
    const u8 k = RndisAsk(l, io, scratch, Rndis_BuildQuery(scratch, TETHER_CTL_BYTES, id, RNDIS_OID_MEDIA_STATUS), 4u, id, &r);
    if (k == RNDIS_NOTHING) return ++l->misses < kMaxMisses;
    l->misses = 0;
    if (k == RNDIS_DONE && r.dataLen >= 4u) l->up = Le32(r.data) == 0u;     // 0: conectado
    return true;
}

void Tether_Stop(TetherLink* l, const TetherIo* io, u8* scratch) {
    if (l->info.kind == TETHER_RNDIS) {
        const u32 n = Rndis_BuildHalt(scratch, TETHER_CTL_BYTES, l->nextId++);
        io->control(io->ctx, 0x21u, 0x00u, 0u, l->info.ctrlIf, scratch, static_cast<u16>(n));
    } else if (l->info.dataAlt != 0u) {
        io->control(io->ctx, 0x01u, 0x0Bu, 0u, l->info.dataIf, NULL, 0u);
    }
    l->up = false;
}
