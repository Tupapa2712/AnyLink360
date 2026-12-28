// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _XBOX

#include <xtl.h>
#include <stdio.h>

#include "mt_wifi.h"
#include "mt_wifi_usb.h"
#include "../../anylink_time.h"

namespace {

static const u32 kMaxFile = 1024u * 1024u;

// Todo en memoria del sistema: la imagen del plugin no tiene sitio de sobra.
struct Session {
    WifiRegDomain reg;
    u8 event[WIFI_PORT_CMD_BYTES];
    MtWifi w;
};
Session* g_x = NULL;

bool DrvControl(void*, u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len) {
    return WifiPort_Control(type, req, value, index, buf, len);
}
bool DrvBulkOut(void*, u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad, bool isData) {
    return WifiPort_BulkOut(ep, head, headLen, data, len, pad, isData);
}
bool DrvBulkIdle(void*, u32 ms) { return WifiPort_BulkIdle(ms); }

void PumpOne(u8* data, u32 len) { MtWifi_PumpedRx(&g_x->w, data, len); }

// El MT7921 manda los eventos por el endpoint de las tramas, pero solo desde que
// se lo pide su arranque; el otro se mira tambien. En el MT7612 ese lleva las
// respuestas que espera la orden en curso.
void DrvPump(void*) {
    WifiPort_PumpRx(PumpOne);
    if (g_x->w.files->chip != MT_CHIP_MT7921) return;
    const int n = WifiPort_ReadCmd(g_x->event, sizeof(g_x->event), 0u);
    if (n > 0) MtWifi_PumpedRx(&g_x->w, g_x->event, static_cast<u32>(n));
}

int DrvReadCmd(void*, u8* buf, u32 max, u32 ms) { return WifiPort_ReadCmd(buf, max, ms); }
bool DrvGone(void*) { return WifiPort_Gone(); }
u32 DrvNow(void*) { return AnyLink_NowMs(); }
// Desenchufado no hay nada que esperar: asi los sondeos acaban enseguida.
void DrvDelay(void*, u32 us) { if (!WifiPort_Gone()) WifiPort_DelayUs(us); }
void DrvLog(void*, bool error, const char* line) { WifiPort_Log(error, line); }

const mt76_io kIo = { NULL, DrvControl, DrvBulkOut, DrvBulkIdle, DrvPump, DrvReadCmd, DrvGone, DrvNow, DrvDelay,
                      DrvLog };

bool Match(u16 vid, u16 pid) { return MtWifi_FilesFor(vid, pid) != NULL; }

u8 Open(const WifiUsbDeviceInfo* dev, u8 mac[6]) {
    const MtChipFiles* files = MtWifi_FilesForDriver(dev->driver);
    if (dev->eps.outCount < MT_EP_OUT_COUNT || dev->eps.inCount < 2u) {
        WifiPort_Log(true, "La interfaz no tiene los endpoints de un MediaTek conocido.");
        return WIFI_UI_ADAPTER_ERROR;
    }
    u8 ui = WIFI_UI_ADAPTER_ERROR;
    u32 patchSize = 0u, ramSize = 0u;
    u8* patch = WifiPort_LoadFile(dev->appsDir, files->patch, kMaxFile, &patchSize, &ui);
    u8* ram = patch ? WifiPort_LoadFile(dev->appsDir, files->ram, kMaxFile, &ramSize, &ui) : NULL;
    if (ram) g_x = static_cast<Session*>(WifiPort_Alloc(sizeof(Session)));
    if (!g_x) {
        if (ram) WifiPort_Log(true, "Sin memoria para el driver MediaTek.");
        WifiPort_Free(patch);
        WifiPort_Free(ram);
        return ram ? static_cast<u8>(WIFI_UI_ADAPTER_ERROR) : ui;
    }
    memset(g_x, 0, sizeof(*g_x));
    g_x->reg = *dev->reg;
    u8 fallback[6];
    WifiPort_FallbackMac(fallback);
    bool badFile = false;
    const char* bad = MtWifi_Open(&g_x->w, &kIo, files, patch, patchSize, ram, ramSize, &g_x->reg, fallback,
                                  &badFile);
    WifiPort_Free(patch);
    WifiPort_Free(ram);
    if (!bad) {
        memcpy(mac, g_x->w.mac, 6u);
        return WIFI_UI_NONE;
    }
    if (WifiPort_Gone()) return WIFI_UI_ADAPTER_ERROR;
    char line[128];
    _snprintf(line, sizeof(line) - 1u, "%s: %s.", files->name, bad);
    line[sizeof(line) - 1u] = '\0';
    WifiPort_Log(true, line);
    return badFile ? static_cast<u8>(WIFI_UI_FW_REPAIR) : static_cast<u8>(WIFI_UI_ADAPTER_ERROR);
}

void Close() {
    if (g_x) MtWifi_Close(&g_x->w);
    WifiPort_Free(g_x);
    g_x = NULL;
}

bool Start(const WifiCoreHost* host, const WifiLinkHost* link, u32 now) {
    return MtWifi_StartNet(&g_x->w, host, link, &g_x->reg, now);
}
void Rx(u8* data, u32 len, u32) { MtWifi_OnRx(&g_x->w, data, len); }
void Tick(u32 now) { MtWifi_Tick(&g_x->w, now); }
bool Send(const u8* eth, u32 len, u32 now) { return MtWifi_SendEthernet(&g_x->w, eth, len, now); }
void Stop() { MtWifi_StopNet(&g_x->w); }
bool Failed() { return MtWifi_Failed(&g_x->w); }

u32 Rate() { return MtWifi_RateMbps(&g_x->w); }

void Stats() {
    const MtWifi& w = g_x->w;
    if (w.core.state != WIFI_ST_CONNECTED) return;
    char line[200];
    _snprintf(line, sizeof(line) - 1u, "Trafico: rx=%u tx=%u, senal %d dBm; descartes: rx sin sitio=%u, cola "
              "llena=%u fuera de plazo=%u, repetidas=%u, sin descifrar=%u.", w.stats.rxFrames, w.stats.txFrames,
              static_cast<int>(w.rssi), w.stats.rxLost, w.stats.txFull, w.stats.txLate, w.core.stats.rxReplays,
              w.core.stats.rxDecryptErrors);
    line[sizeof(line) - 1u] = '\0';
    WifiPort_Log(false, line);
}

u32 Memory(const WifiUsbDeviceInfo* dev) {
    const MtChipFiles* files = MtWifi_FilesForDriver(dev->driver);
    return sizeof(Session) + WifiPort_FileBytes(dev->appsDir, files->patch) +
           WifiPort_FileBytes(dev->appsDir, files->ram);
}

} // namespace

const WifiUsbClient g_mtWifiClient = { "MediaTek (mt76)", Match, Open, Close, Start, Rx, Tick, Send, Stop, Failed,
                                       Stats, Rate, 16u, MT_RX_BYTES, true, Memory };

#endif // _XBOX
