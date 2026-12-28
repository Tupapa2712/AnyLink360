// SPDX-License-Identifier: GPL-3.0-or-later
#include <string.h>
#include "net_bridge_core.h"

namespace {

class Locked {
public:
    explicit Locked(NetBridgeCore* c) : c_(c), level_(c->host.lock(c->host.ctx)) {}
    ~Locked() { c_->host.unlock(c_->host.ctx, level_); }
private:
    NetBridgeCore* c_;
    u32 level_;
    Locked(const Locked&);
    Locked& operator=(const Locked&);
};

bool IsBroadcast(const u8* m) {
    return (m[0] & m[1] & m[2] & m[3] & m[4] & m[5]) == 0xFFu;
}

bool SameMac(const u8* a, const u8* b) { return memcmp(a, b, 6) == 0; }

int IndexOf(const NetBridgeCore* c, const void* client) {
    if (client) {
        for (int i = 0; i < NB_CLIENTS; ++i) {
            if (c->client[i].state != NB_FREE && c->client[i].id == client) return i;
        }
    }
    return -1;
}

void Adopt(NetBridgeCore* c, void* client, u32 filter) {
    if (!client || !c->active || IndexOf(c, client) >= 0) return;
    for (int i = 0; i < NB_CLIENTS; ++i) {
        NbClient& n = c->client[i];
        if (n.state != NB_FREE) continue;
        memset(&n, 0, sizeof(n));
        n.id = client;
        n.filter = filter;
        n.tellLink = true;
        n.state = NB_IN;
        c->host.mark(c->host.ctx, client, true);
        return;
    }
}

void StartLeaving(NetBridgeCore* c, int i) {
    NbClient& n = c->client[i];
    if (n.state != NB_IN) return;
    n.state = NB_GOING;
    n.tellLink = false;
    c->host.mark(c->host.ctx, n.id, false);
}

// La trama en entrega sigue siendo la primera de la cola hasta que termina.
void EmptyRx(NetBridgeCore* c) {
    const u32 keep = c->frameBusy ? 1u : 0u;
    if (c->rx.count > keep) {
        c->stats.rxDropped += c->rx.count - keep;
        c->rx.count = keep;
    }
}

void EmptyTx(NetBridgeCore* c) {
    c->stats.txDropped += c->tx.count;
    c->tx.count = 0u;
}

NbFrame* Push(NbFrameQueue* q) {
    if (q->count == NB_QUEUE) return NULL;
    NbFrame* f = &q->slot[(q->head + q->count) % NB_QUEUE];
    ++q->count;
    return f;
}

void Pop(NbFrameQueue* q) {
    q->head = (q->head + 1u) % NB_QUEUE;
    --q->count;
}

bool IsArp(const u8* f, u32 len) {
    // Ethernet + IPv4, la unica variante que usa la consola.
    static const u8 head[8] = { 0x08, 0x06, 0x00, 0x01, 0x08, 0x00, 6, 4 };
    return len >= 42u && memcmp(f + 12, head, sizeof(head)) == 0;
}

// Pide al servidor DHCP que conteste por difusion y corrige la suma UDP
// (RFC 2131 4.1 y RFC 1624).
void AskBroadcastReply(u8* f, u32 len) {
    if (len < 14u + 20u || WbBe16(f + 12) != 0x0800u || (f[14] >> 4) != 4u || f[23] != 17u) return;
    const u32 ihl = (f[14] & 15u) * 4u;
    if (ihl < 20u || len < 14u + ihl + 8u + 12u || (WbBe16(f + 20) & 0x3FFFu) != 0u) return;
    u8* udp = f + 14u + ihl;
    if (WbBe16(udp) != 68u || WbBe16(udp + 2) != 67u || udp[8] != 1u) return;
    const u32 before = WbBe16(udp + 18);
    if (before & 0x8000u) return;
    WbPutBe16(udp + 18, before | 0x8000u);
    const u32 sum = WbBe16(udp + 6);
    if (sum == 0u) return;                  // sin suma
    u32 s = (~sum & 0xFFFFu) + (~before & 0xFFFFu) + (before | 0x8000u);
    s = (s & 0xFFFFu) + (s >> 16);
    s = (s & 0xFFFFu) + (s >> 16);
    s = ~s & 0xFFFFu;
    WbPutBe16(udp + 6, s ? s : 0xFFFFu);
}

void ToAir(NetBridgeCore* c, u8* f, u32 len) {
    u8 own[6];
    memcpy(own, f + 6, 6);
    if (SameMac(own, c->stationMac)) return;
    if ((own[0] & 1u) == 0u) {
        memcpy(c->stackMac, own, 6);
        c->stackMacKnown = true;
    }
    memcpy(f + 6, c->stationMac, 6);
    if (IsArp(f, len)) {
        if (SameMac(f + 22, own)) memcpy(f + 22, c->stationMac, 6);
    } else {
        AskBroadcastReply(f, len);
    }
}

bool InGroup(NetBridgeCore* c, const u8* mac) {
    for (int i = 0; i < NB_GROUPS; ++i) {
        if (c->group[i].count != 0u && SameMac(c->group[i].mac, mac)) return true;
    }
    return c->host.joined(c->host.ctx, mac);
}

// Atiende un aviso de fin. Entra y sale con el candado tomado.
void FinishOne(NetBridgeCore* c, NbDone d, u32* level) {
    if (d.client == NB_NO_CLIENT) return;
    NbClient& n = c->client[d.client];
    void* id = n.id;
    --n.dones;
    ++n.busy;
    c->host.unlock(c->host.ctx, *level);
    c->host.done(c->host.ctx, id, d.cookie);
    *level = c->host.lock(c->host.ctx);
    --n.busy;
}

void HandOver(NetBridgeCore* c, NbFrame* f, u32* level) {
    c->frameBusy = true;
    for (int i = 0; i < NB_CLIENTS; ++i) {
        NbClient& n = c->client[i];
        if (n.state != NB_IN || (n.filter & (1u << f->cls)) == 0u) continue;
        void* id = n.id;
        ++n.busy;
        c->host.unlock(c->host.ctx, *level);
        c->host.frame(c->host.ctx, id, f->data, f->len, f->cls);
        *level = c->host.lock(c->host.ctx);
        --n.busy;
    }
    c->frameBusy = false;
}

bool RxReady(const NetBridgeCore* c) {
    return c->rx.count != 0u && c->active && c->linkUp && !c->linkBusy;
}

} // namespace

void NbCore_Init(NetBridgeCore* c, const NetBridgeHost* host) {
    memset(c, 0, sizeof(*c));
    c->host = *host;
}

void NbCore_SetMacs(NetBridgeCore* c, const u8 station[6], const u8* stack) {
    Locked l(c);
    memcpy(c->stationMac, station, 6);
    if (stack) {
        memcpy(c->stackMac, stack, 6);
        c->stackMacKnown = true;
    }
}

void NbCore_Activate(NetBridgeCore* c) {
    Locked l(c);
    c->linkUp = false;
    c->active = true;
    EmptyRx(c);
    EmptyTx(c);
}

bool NbCore_ScanBegin(NetBridgeCore* c) {
    const u32 level = c->host.lock(c->host.ctx);
    if (!c->active || c->arriving != 0 || c->leaving != 0) {
        c->host.unlock(c->host.ctx, level);
        return false;
    }
    c->scanLevel = level;
    return true;
}

void NbCore_ScanAdd(NetBridgeCore* c, void* client, u32 filter) { Adopt(c, client, filter); }
void NbCore_ScanEnd(NetBridgeCore* c) { c->host.unlock(c->host.ctx, c->scanLevel); }

void NbCore_ArriveBegin(NetBridgeCore* c) {
    Locked l(c);
    ++c->arriving;
}

void NbCore_ArriveEnd(NetBridgeCore* c, void* client, u32 filter) {
    Locked l(c);
    --c->arriving;
    Adopt(c, client, filter);
}

void NbCore_LeaveBegin(NetBridgeCore* c, void* client) {
    Locked l(c);
    ++c->leaving;
    const int i = IndexOf(c, client);
    if (i >= 0) StartLeaving(c, i);
}

void NbCore_LeaveEnd(NetBridgeCore* c) {
    Locked l(c);
    --c->leaving;
}

void NbCore_DrainLeaving(NetBridgeCore* c, void* client) {
    u32 level = c->host.lock(c->host.ctx);
    for (;;) {
        const int i = IndexOf(c, client);
        if (i < 0 || c->client[i].state != NB_GOING || c->client[i].dones == 0u) break;
        u32 at = c->doneHead;
        while (c->done[at].client != i) at = (at + 1u) % NB_DONE_QUEUE;
        const NbDone d = c->done[at];
        c->done[at].client = NB_NO_CLIENT;
        FinishOne(c, d, &level);
    }
    c->host.unlock(c->host.ctx, level);
}

bool NbCore_Gone(NetBridgeCore* c, void* client, bool ownLink, bool ownDelivery) {
    Locked l(c);
    const int i = IndexOf(c, client);
    if (i < 0) return true;
    NbClient& n = c->client[i];
    if (n.state != NB_GOING || n.dones != 0u) return false;
    if (n.inLink && !ownLink) return false;
    if (n.busy != 0u && !ownDelivery) return false;
    // Con ownDelivery, `busy` baja a 0 cuando esa llamada vuelva: hasta entonces
    // el hueco no se puede reutilizar.
    if (n.busy != 0u || n.inLink) {
        n.id = NULL;
        return true;
    }
    n.state = NB_FREE;
    return true;
}

void NbCore_Abandon(NetBridgeCore* c, void* client) {
    Locked l(c);
    const int i = IndexOf(c, client);
    if (i < 0) return;
    NbClient& n = c->client[i];
    StartLeaving(c, i);
    for (u32 k = 0; k < c->doneCount; ++k) {
        NbDone& d = c->done[(c->doneHead + k) % NB_DONE_QUEUE];
        if (d.client == i) d.client = NB_NO_CLIENT;
    }
    n.dones = 0u;
    n.id = NULL;
    if (n.busy == 0u && !n.inLink) n.state = NB_FREE;
}

int NbCore_LeavingList(NetBridgeCore* c, void** out, int cap) {
    Locked l(c);
    int count = 0;
    for (int i = 0; i < NB_CLIENTS && count < cap; ++i) {
        if (c->client[i].state == NB_GOING && c->client[i].id) out[count++] = c->client[i].id;
    }
    return count;
}

void NbCore_Deactivate(NetBridgeCore* c) {
    Locked l(c);
    c->active = false;
    c->linkUp = false;
    EmptyRx(c);
    EmptyTx(c);
    for (int i = 0; i < NB_CLIENTS; ++i) StartLeaving(c, i);
}

void NbCore_Group(NetBridgeCore* c, const u8 mac[6], bool add) {
    if ((mac[0] & 1u) == 0u) return;
    Locked l(c);
    int spare = -1;
    for (int i = 0; i < NB_GROUPS; ++i) {
        NbGroup& g = c->group[i];
        if (g.count == 0u) {
            if (spare < 0) spare = i;
        } else if (SameMac(g.mac, mac)) {
            if (!add) --g.count;
            else if (g.count != 0xFFFFu) ++g.count;
            return;
        }
    }
    if (add && spare >= 0) {
        memcpy(c->group[spare].mac, mac, 6);
        c->group[spare].count = 1u;
    }
}

bool NbCore_Xmit(NetBridgeCore* c, void* client, const u8* eth, u32 len, void* cookie) {
    bool queued = false;
    bool now = false;
    u32 level = c->host.lock(c->host.ctx);
    const int i = IndexOf(c, client);
    if (!c->active || !c->linkUp || i < 0 || c->client[i].state != NB_IN) {
        c->host.unlock(c->host.ctx, level);
        return false;
    }
    NbClient& n = c->client[i];
    if (!eth || len < NB_MIN_FRAME || len > NB_MAX_FRAME) {
        ++c->stats.txOversize;
    } else {
        NbFrame* f = Push(&c->tx);
        if (!f) {
            ++c->stats.txDropped;
        } else {
            memcpy(f->data, eth, len);
            f->len = static_cast<u16>(len);
            ToAir(c, f->data, len);
            ++c->stats.txFrames;
            c->stats.txBytes += len;
            queued = true;
        }
    }
    if (c->doneCount < NB_DONE_QUEUE) {
        NbDone& d = c->done[(c->doneHead + c->doneCount) % NB_DONE_QUEUE];
        d.cookie = cookie;
        d.client = static_cast<u8>(i);
        ++c->doneCount;
        ++n.dones;
    } else {
        ++c->stats.doneInline;
        ++n.busy;
        now = true;
    }
    c->host.unlock(c->host.ctx, level);
    if (now) {
        c->host.done(c->host.ctx, client, cookie);
        level = c->host.lock(c->host.ctx);
        --n.busy;
        if (n.busy == 0u && n.state == NB_GOING && !n.id && !n.inLink) n.state = NB_FREE;
        c->host.unlock(c->host.ctx, level);
    }
    c->host.kick(c->host.ctx);
    if (queued) c->host.wake(c->host.ctx);
    return true;
}

u32 NbCore_PopTx(NetBridgeCore* c, u8* out, u32 cap) {
    Locked l(c);
    if (c->tx.count == 0u) return 0u;
    const NbFrame& f = c->tx.slot[c->tx.head];
    const u32 len = f.len;
    if (len <= cap) memcpy(out, f.data, len);
    Pop(&c->tx);
    return len <= cap ? len : 0u;
}

bool NbCore_Receive(NetBridgeCore* c, const u8* eth, u32 len) {
    if (!eth || len < NB_MIN_FRAME || len > NB_MAX_FRAME) return false;
    {
        Locked l(c);
        if (!c->active || !c->linkUp) return false;
        u8 cls = NB_PROMISCUOUS;
        if (WbBe16(eth + 12) < 0x0600u || SameMac(eth + 6, c->stationMac)) {
            // Sin tipo Ethernet II, o nuestra propia difusion que vuelve del AP.
        } else if (IsBroadcast(eth)) {
            cls = NB_BROADCAST;
        } else if (eth[0] & 1u) {
            if (InGroup(c, eth)) cls = NB_MULTICAST;
        } else if (SameMac(eth, c->stationMac)) {
            cls = NB_UNICAST;
        }
        if (cls == NB_PROMISCUOUS) {
            ++c->stats.rxIgnored;
            return false;
        }
        NbFrame* f = Push(&c->rx);
        if (!f) {
            ++c->stats.rxDropped;
            return false;
        }
        memcpy(f->data, eth, len);
        f->cls = cls;
        f->len = static_cast<u16>(len);
        if (len < NB_PAD_FRAME) {
            memset(f->data + len, 0, NB_PAD_FRAME - len);
            f->len = static_cast<u16>(NB_PAD_FRAME);
        }
        if (c->stackMacKnown) {
            if (cls == NB_UNICAST) memcpy(f->data, c->stackMac, 6);
            if (IsArp(f->data, len) && SameMac(f->data + 32, c->stationMac)) memcpy(f->data + 32, c->stackMac, 6);
        }
        ++c->stats.rxFrames[cls];
        c->stats.rxBytes[cls] += len;
    }
    c->host.kick(c->host.ctx);
    return true;
}

bool NbCore_Deliver(NetBridgeCore* c, u32 budget) {
    u32 level = c->host.lock(c->host.ctx);
    if (c->delivering) {
        c->host.unlock(c->host.ctx, level);
        return false;
    }
    c->delivering = true;
    for (; budget != 0u; --budget) {
        if (c->doneCount != 0u) {
            const NbDone d = c->done[c->doneHead];
            c->doneHead = (c->doneHead + 1u) % NB_DONE_QUEUE;
            --c->doneCount;
            FinishOne(c, d, &level);
        } else if (RxReady(c)) {
            HandOver(c, &c->rx.slot[c->rx.head], &level);
            Pop(&c->rx);
        } else {
            break;
        }
    }
    // Huecos de clientes que se fueron desde dentro de su propia llamada.
    for (int i = 0; i < NB_CLIENTS; ++i) {
        NbClient& n = c->client[i];
        if (n.state == NB_GOING && !n.id && n.busy == 0u && !n.inLink) n.state = NB_FREE;
    }
    const bool more = c->doneCount != 0u || RxReady(c);
    c->delivering = false;
    c->host.unlock(c->host.ctx, level);
    return more;
}

void NbCore_SetLink(NetBridgeCore* c, bool up) {
    Locked l(c);
    if (!c->active || c->linkUp == up) return;
    c->linkUp = up;
    if (!up) {
        EmptyRx(c);
        EmptyTx(c);
    }
    for (int i = 0; i < NB_CLIENTS; ++i) {
        if (c->client[i].state == NB_IN) c->client[i].tellLink = true;
    }
}

NbNotify NbCore_NotifyNext(NetBridgeCore* c) {
    void* id = NULL;
    int at = -1;
    {
        Locked l(c);
        for (int i = 0; i < NB_CLIENTS && at < 0; ++i) {
            if (c->client[i].state == NB_IN && c->client[i].tellLink) at = i;
        }
        if (at < 0) return NB_NOTIFY_NONE;
        if (c->frameBusy) return NB_NOTIFY_LATER;
        c->client[at].tellLink = false;
        c->client[at].inLink = true;
        c->linkBusy = true;
        id = c->client[at].id;
    }
    c->host.link(c->host.ctx, id);
    bool more = false;
    {
        Locked l(c);
        NbClient& n = c->client[at];
        n.inLink = false;
        c->linkBusy = false;
        if (n.state == NB_GOING && !n.id && n.busy == 0u) n.state = NB_FREE;
        more = RxReady(c);
    }
    if (more) c->host.kick(c->host.ctx);
    return NB_NOTIFY_DONE;
}

void NbCore_GetStats(NetBridgeCore* c, NbStats* out) {
    Locked l(c);
    *out = c->stats;
}

int NbCore_ClientCount(NetBridgeCore* c) {
    Locked l(c);
    int n = 0;
    for (int i = 0; i < NB_CLIENTS; ++i) n += c->client[i].state == NB_IN ? 1 : 0;
    return n;
}

bool NbCore_HasClient(NetBridgeCore* c, void* client) {
    Locked l(c);
    const int i = IndexOf(c, client);
    return i >= 0 && c->client[i].state == NB_IN;
}
