// SPDX-License-Identifier: GPL-3.0-or-later
// DHCP segun RFC 2131 y RFC 2132, ARP segun RFC 826, eco ICMP segun RFC 792.
#include <string.h>
#include "net_loopback.h"

const u8 kLoopStationMac[6] = { 0x02, 0x41, 0x4C, 0x33, 0x36, 0x01 };
const u8 kLoopRouterMac[6]  = { 0x02, 0x41, 0x4C, 0x33, 0x36, 0xFE };
const u8 kLoopRouterIp[4]   = { 10, 77, 0, 1 };
const u8 kLoopClientIp[4]   = { 10, 77, 0, 100 };

namespace {

static const u32 kEth = 14u;
static const u32 kIp = 20u;
static const u32 kUdp = 8u;
static const u32 kBootp = 240u;         // cabecera BOOTP y marca de opciones
static const u32 kLeaseSeconds = 3600u;

enum { DHCP_DISCOVER = 1, DHCP_OFFER = 2, DHCP_REQUEST = 3, DHCP_ACK = 5, DHCP_NAK = 6, DHCP_INFORM = 8 };

// Suma de complemento a uno de RFC 1071, sin invertir.
u32 Sum(const u8* p, u32 len, u32 s) {
    for (; len > 1u; p += 2, len -= 2u) s += WbBe16(p);
    if (len) s += static_cast<u32>(p[0]) << 8;
    while (s >> 16) s = (s & 0xFFFFu) + (s >> 16);
    return s;
}

struct DhcpAsk {
    u8 type;
    const u8* wanted;       // direccion que pide el cliente, o NULL
    const u8* server;       // servidor al que se dirige, o NULL
};

bool ReadOptions(const u8* o, u32 len, DhcpAsk* ask) {
    memset(ask, 0, sizeof(*ask));
    for (u32 i = 0; i < len;) {
        const u8 code = o[i];
        if (code == 255u) break;
        if (code == 0u) { ++i; continue; }
        if (i + 2u > len || i + 2u + o[i + 1] > len) return false;
        const u8 n = o[i + 1];
        const u8* v = o + i + 2;
        if (code == 53u && n == 1u) ask->type = v[0];
        else if (code == 50u && n == 4u) ask->wanted = v;
        else if (code == 54u && n == 4u) ask->server = v;
        i += 2u + n;
    }
    return ask->type != 0u;
}

u8* Option(u8* p, u8 code, const u8* v, u8 n) {
    p[0] = code;
    p[1] = n;
    memcpy(p + 2, v, n);
    return p + 2 + n;
}

void IpHeader(u8* ip, u8 proto, u32 total, const u8* dst) {
    memset(ip, 0, kIp);
    ip[0] = 0x45;
    WbPutBe16(ip + 2, total);
    ip[8] = 64;
    ip[9] = proto;
    memcpy(ip + 12, kLoopRouterIp, 4);
    memcpy(ip + 16, dst, 4);
    WbPutBe16(ip + 10, ~Sum(ip, kIp, 0u));
}

u32 AnswerDhcp(NetLoopback* n, const u8* b, u32 len, u8* out, u32 cap) {
    static const u8 kMagic[4] = { 99, 130, 83, 99 };
    static const u8 kZero[4] = { 0, 0, 0, 0 };
    static const u8 kAll[4] = { 255, 255, 255, 255 };
    DhcpAsk ask;
    if (len < kBootp || b[0] != 1u || b[1] != 1u || b[2] != 6u || memcmp(b + 236, kMagic, 4) != 0 ||
        !ReadOptions(b + kBootp, len - kBootp, &ask)) {
        ++n->others;
        return 0u;
    }
    n->lastDhcp = ask.type;
    u8 reply = 0u;
    if (ask.type == DHCP_DISCOVER) {
        ++n->discovers;
        reply = DHCP_OFFER;
    } else if (ask.type == DHCP_REQUEST) {
        ++n->requests;
        if (ask.server && memcmp(ask.server, kLoopRouterIp, 4) != 0) return 0u;    // eligio otro
        const u8* ip = ask.wanted ? ask.wanted : b + 12;
        reply = memcmp(ip, kLoopClientIp, 4) == 0 ? DHCP_ACK : DHCP_NAK;
    } else if (ask.type == DHCP_INFORM) {
        ++n->informs;
        reply = DHCP_ACK;
    } else {
        return 0u;                      // DECLINE y RELEASE no llevan respuesta
    }

    const u32 kMaxOut = kEth + kIp + kUdp + kBootp + 64u;
    if (cap < kMaxOut) return 0u;
    memset(out, 0, kMaxOut);
    u8* m = out + kEth + kIp + kUdp;
    m[0] = 2u; m[1] = 1u; m[2] = 6u;
    memcpy(m + 4, b + 4, 4);            // xid
    memcpy(m + 10, b + 10, 2);          // flags
    memcpy(m + 24, b + 24, 4);          // giaddr
    memcpy(m + 28, b + 28, 16);         // chaddr
    memcpy(m + 236, kMagic, 4);
    const bool lease = reply != DHCP_NAK && ask.type != DHCP_INFORM;
    if (ask.type == DHCP_INFORM) memcpy(m + 12, b + 12, 4);
    if (lease) memcpy(m + 16, kLoopClientIp, 4);
    if (reply != DHCP_NAK) memcpy(m + 20, kLoopRouterIp, 4);

    static const u8 kMask[4] = { 255, 255, 255, 0 };
    u8 secs[4];
    u8* o = Option(m + kBootp, 53u, &reply, 1u);
    o = Option(o, 54u, kLoopRouterIp, 4u);
    if (lease) {
        WbPutBe32(secs, kLeaseSeconds);
        o = Option(o, 51u, secs, 4u);
    }
    if (reply != DHCP_NAK) {
        o = Option(o, 1u, kMask, 4u);
        o = Option(o, 3u, kLoopRouterIp, 4u);
        o = Option(o, 6u, kLoopRouterIp, 4u);
    }
    *o++ = 255u;
    u32 bootp = static_cast<u32>(o - m);
    if (bootp < 300u) bootp = 300u;     // minimo historico de BOOTP

    // Quien ya tiene IP la recibe ahi; un NAK o quien pide difusion, por difusion.
    const bool has = memcmp(b + 12, kZero, 4) != 0 && reply != DHCP_NAK;
    const bool cast = !has && (reply == DHCP_NAK || (b[10] & 0x80u) != 0u);
    const u8* ip = cast ? kAll : (has ? b + 12 : kLoopClientIp);
    if (cast) memset(out, 0xFF, 6); else memcpy(out, b + 28, 6);
    memcpy(out + 6, kLoopRouterMac, 6);
    WbPutBe16(out + 12, 0x0800u);
    IpHeader(out + kEth, 17u, kIp + kUdp + bootp, ip);
    u8* udp = out + kEth + kIp;
    WbPutBe16(udp, 67u);
    WbPutBe16(udp + 2, 68u);
    WbPutBe16(udp + 4, kUdp + bootp);
    const u32 sum = Sum(out + kEth + 12, 8u, 17u + kUdp + bootp);     // pseudocabecera
    const u32 check = ~Sum(udp, kUdp + bootp, sum) & 0xFFFFu;
    WbPutBe16(udp + 6, check ? check : 0xFFFFu);
    if (reply == DHCP_OFFER) ++n->offers;
    else if (reply == DHCP_ACK) ++n->acks;
    else ++n->naks;
    return kEth + kIp + kUdp + bootp;
}

u32 AnswerArp(NetLoopback* n, const u8* eth, u32 len, u8* out, u32 cap) {
    static const u8 kAsk[8] = { 0x00, 0x01, 0x08, 0x00, 6, 4, 0x00, 0x01 };
    if (len < 42u || cap < 60u || memcmp(eth + 14, kAsk, 8) != 0 || memcmp(eth + 38, kLoopRouterIp, 4) != 0) return 0u;
    memset(out, 0, 60);
    memcpy(out, eth + 6, 6);
    memcpy(out + 6, kLoopRouterMac, 6);
    memcpy(out + 12, eth + 12, 10);
    out[21] = 2u;
    memcpy(out + 22, kLoopRouterMac, 6);
    memcpy(out + 28, kLoopRouterIp, 4);
    memcpy(out + 32, eth + 22, 10);
    ++n->arps;
    return 60u;
}

u32 AnswerPing(NetLoopback* n, const u8* eth, u32 ihl, u32 total, u8* out, u32 cap) {
    const u32 icmp = total - ihl;
    const u32 size = kEth + kIp + icmp;
    if (icmp < 8u || size > cap || eth[kEth + ihl] != 8u) return 0u;
    memcpy(out, eth + 6, 6);
    memcpy(out + 6, kLoopRouterMac, 6);
    WbPutBe16(out + 12, 0x0800u);
    IpHeader(out + kEth, 1u, kIp + icmp, eth + kEth + 12);
    u8* m = out + kEth + kIp;
    memcpy(m, eth + kEth + ihl, icmp);
    m[0] = 0u;
    m[2] = m[3] = 0u;
    WbPutBe16(m + 2, ~Sum(m, icmp, 0u));
    ++n->pings;
    return size;
}

} // namespace

void NetLoopback_Init(NetLoopback* n) { memset(n, 0, sizeof(*n)); }

u32 NetLoopback_Handle(NetLoopback* n, const u8* eth, u32 len, u8* out, u32 cap) {
    if (len < kEth) return 0u;
    const u32 type = WbBe16(eth + 12);
    if (type == 0x0806u) return AnswerArp(n, eth, len, out, cap);
    if (type == 0x0800u && len >= kEth + kIp && (eth[kEth] >> 4) == 4u) {
        const u8* ip = eth + kEth;
        const u32 ihl = (ip[0] & 15u) * 4u;
        const u32 total = WbBe16(ip + 2);
        if (ihl >= kIp && total >= ihl && total <= len - kEth && (WbBe16(ip + 6) & 0x3FFFu) == 0u) {
            const u8* p = ip + ihl;
            const u32 rest = total - ihl;
            if (ip[9] == 17u && rest >= kUdp && WbBe16(p) == 68u && WbBe16(p + 2) == 67u) {
                const u32 udp = WbBe16(p + 4);
                if (udp >= kUdp && udp <= rest) return AnswerDhcp(n, p + kUdp, udp - kUdp, out, cap);
            }
            if (ip[9] == 1u && memcmp(ip + 16, kLoopRouterIp, 4) == 0) return AnswerPing(n, eth, ihl, total, out, cap);
        }
    }
    ++n->others;
    return 0u;
}
