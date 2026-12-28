// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _XBOX

#include <xtl.h>
#include <stdarg.h>
#include <stdio.h>

#include "rtw_wifi.h"
#include "rtw_wifi_usb.h"
#include "rtw_reg.h"
#include "../../anylink_time.h"

namespace {

static const u32 kMaxFile = 1024u * 1024u;

RtwWifi* g_w = NULL;
u8* g_tables = NULL;
WifiRegDomain g_reg;

bool DrvControl(void*, bool in, u16 addr, u8* buf, u16 len) {
    return WifiPort_Control(in ? RTW_USB_CMD_READ : RTW_USB_CMD_WRITE, RTW_USB_CMD_REQ, addr, 0u, buf, len);
}
bool DrvBulkOut(void*, u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad, bool isData) {
    return WifiPort_BulkOut(ep, head, headLen, data, len, pad, isData);
}
void PeekOne(u8* data, u32 len) { RtwWifi_PeekRx(g_w, data, len); }
void DrvPeek(void*) { WifiPort_PeekRx(PeekOne); }
bool DrvGone(void*) { return WifiPort_Gone(); }
void DrvLog(void*, bool error, const char* line) { WifiPort_Log(error, line); }
bool DrvMac(void*, u8 mac[6]) { return WifiPort_FallbackMac(mac); }

bool Match(u16 vid, u16 pid) { return RtwWifi_FilesFor(vid, pid, NULL) != NULL; }

u8 Open(const WifiUsbDeviceInfo* dev, u8 mac[6]) {
    bool ambiguous = false;
    const RtwChipFiles* files = RtwWifi_FilesFor(dev->vid, dev->pid, &ambiguous);
    if (!files) {
        // Adaptador que no esta en la tabla: solo una lectura para saber que chip es.
        u8 id = 0u;
        if (DrvControl(NULL, true, REG_SYS_CFG2, &id, 1u)) files = RtwWifi_FilesForChipId(id);
        char line[96];
        _snprintf(line, sizeof(line) - 1u, "Realtek sin identificar; el registro dice 0x%02X: %s.",
                  static_cast<unsigned>(id), files ? files->name : "sin driver");
        line[sizeof(line) - 1u] = '\0';
        WifiPort_Log(files == NULL, line);
        if (!files) return WIFI_UI_NO_DRIVER;
    }
    if (ambiguous) {
        u8 id = 0u;
        const bool read = DrvControl(NULL, true, REG_SYS_CFG2, &id, 1u);
        const RtwChipFiles* real = read ? RtwWifi_FilesForChipId(id) : NULL;
        if (real) files = real;
        char line[96];
        _snprintf(line, sizeof(line) - 1u, "VID:PID de dos chips; el registro dice 0x%02X: %s.",
                  static_cast<unsigned>(id), files->name);
        line[sizeof(line) - 1u] = '\0';
        WifiPort_Log(false, line);
    }
    g_reg = *dev->reg;
    u8 ui = WIFI_UI_ADAPTER_ERROR;
    u32 fwSize = 0u, tablesSize = 0u;
    g_tables = WifiPort_LoadFile(dev->appsDir, files->tables, kMaxFile, &tablesSize, &ui);
    if (!g_tables) return ui;
    u8* fw = WifiPort_LoadFile(dev->appsDir, files->firmware, kMaxFile, &fwSize, &ui);
    if (!fw) return ui;
    g_w = static_cast<RtwWifi*>(WifiPort_Alloc(sizeof(RtwWifi)));
    if (!g_w) {
        WifiPort_Free(fw);
        WifiPort_Log(true, "Sin memoria para el driver Realtek.");
        return WIFI_UI_ADAPTER_ERROR;
    }
    RtwWifiIo io;
    io.user = NULL;
    io.control = DrvControl;
    io.bulkOut = DrvBulkOut;
    io.peekRx = DrvPeek;
    io.gone = DrvGone;
    io.log = DrvLog;
    io.fallbackMac = DrvMac;
    const char* bad = RtwWifi_Open(g_w, &io, files, fw, fwSize, g_tables, tablesSize, &g_reg, dev->eps.outCount);
    WifiPort_Free(fw);
    if (!bad) {
        memcpy(mac, g_w->mac, 6u);
        return WIFI_UI_NONE;
    }
    if (WifiPort_Gone()) return WIFI_UI_ADAPTER_ERROR;
    char line[128];
    _snprintf(line, sizeof(line) - 1u, "%s: %s.", files->name, bad);
    line[sizeof(line) - 1u] = '\0';
    WifiPort_Log(true, line);
    // Con el USB bien, un archivo malo no se arregla reintentando.
    return !g_w->dev.hci.io ? static_cast<u8>(WIFI_UI_FW_REPAIR) : static_cast<u8>(WIFI_UI_ADAPTER_ERROR);
}

void Close() {
    if (g_w) RtwWifi_Close(g_w);
    WifiPort_Free(g_w);
    WifiPort_Free(g_tables);
    g_w = NULL;
    g_tables = NULL;
}

bool Start(const WifiCoreHost* host, const WifiLinkHost* link, u32 now) {
    return RtwWifi_StartNet(g_w, host, link, &g_reg, now);
}
void Rx(u8* data, u32 len, u32) { RtwWifi_OnRx(g_w, data, len); }
void Tick(u32 now) { RtwWifi_Tick(g_w, now); }
bool Send(const u8* eth, u32 len, u32 now) { return RtwWifi_SendEthernet(g_w, eth, len, now); }
void Stop() { RtwWifi_StopNet(g_w); }
bool Failed() { return RtwWifi_Failed(g_w); }

u32 Rate() { return g_w->dev.peer.si.ra_report.bit_rate / 10u; }

void Stats() {
    if (g_w->core.state != WIFI_ST_CONNECTED) return;
    const RtwWifiStats& s = g_w->stats;
    const rtw_ra_report& ra = g_w->dev.peer.si.ra_report;
    char line[200];
    _snprintf(line, sizeof(line) - 1u, "Trafico: rx=%u tx=%u, senal %d dBm, envio a %u.%u Mb/s; descartes: rx "
              "malas=%u cola llena=%u fuera de plazo=%u, repetidas=%u, sin descifrar=%u.", s.rxFrames, s.txFrames,
              static_cast<int>(g_w->rssi), static_cast<unsigned>(ra.bit_rate / 10u),
              static_cast<unsigned>(ra.bit_rate % 10u), s.rxBad, s.txFull, s.txLate, g_w->core.stats.rxReplays,
              g_w->core.stats.rxDecryptErrors);
    line[sizeof(line) - 1u] = '\0';
    WifiPort_Log(false, line);
}

// Los de la tabla; con un adaptador sin identificar aun no se sabe que archivos son.
u32 Memory(const WifiUsbDeviceInfo* dev) {
    const RtwChipFiles* files = RtwWifi_FilesFor(dev->vid, dev->pid, NULL);
    return sizeof(RtwWifi) + (files ? WifiPort_FileBytes(dev->appsDir, files->tables) +
                                      WifiPort_FileBytes(dev->appsDir, files->firmware) : 0u);
}

} // namespace

const WifiUsbClient g_rtwWifiClient = { "Realtek (rtw88)", Match, Open, Close, Start, Rx, Tick, Send, Stop, Failed,
                                        Stats, Rate, 0u, 0u, false, Memory };

void* rtw_alloc(u32 size) { return WifiPort_Alloc(size); }
void rtw_free(void* p) { WifiPort_Free(p); }
u32 rtw_now_ms(void) { return AnyLink_NowMs(); }
// Desenchufado no hay nada que esperar: asi los sondeos acaban enseguida.
void rtw_delay_us(u32 us) { if (!WifiPort_Gone()) WifiPort_DelayUs(us); }

static void LogV(bool error, const char* fmt, va_list ap) {
    char line[200];
    _vsnprintf(line, sizeof(line) - 1u, fmt, ap);
    line[sizeof(line) - 1u] = '\0';
    u32 n = static_cast<u32>(strlen(line));
    while (n != 0u && line[n - 1u] == '\n') line[--n] = '\0';
    WifiPort_Log(error, line);
}

void rtw_log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    LogV(false, fmt, ap);
    va_end(ap);
}

void rtw_log_error(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    LogV(true, fmt, ap);
    va_end(ap);
}

#endif // _XBOX
