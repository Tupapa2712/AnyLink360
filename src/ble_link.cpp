#include "ble_link.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

static const u16 HCI_OP_LE_SET_SCAN_PARAMS = 0x200Bu;
static const u16 HCI_OP_LE_SET_SCAN_ENABLE = 0x200Cu;
static const u8  HCI_EVT_LE_META           = 0x3Eu;
static const u8  LE_SUBEVT_ADV_REPORT      = 0x02u;

static bool (*g_sendHciCmd)(u16, const u8*, u8) = 0;
static volatile bool g_scanning = false;

static BleAdvInfo g_found[8];
static int g_foundCount = 0;

void BleLink_SetTransport(bool (*sendHciCmd)(u16, const u8*, u8)) {
    g_sendHciCmd = sendHciCmd;
}

void BleLink_Reset() {
    g_foundCount = 0;
    memset(g_found, 0, sizeof(g_found));
}

void BleLink_StartScan() {
    if (!g_sendHciCmd) return;

    u8 params[7];
    params[0] = 0x01u; // active scan
    params[1] = 0x60u; // interval 60 ms (0x0060 * 0.625)
    params[2] = 0x00u;
    params[3] = 0x30u; // window 30 ms (0x0030)
    params[4] = 0x00u;
    params[5] = 0x00u; // public address
    params[6] = 0x00u; // accept all
    g_sendHciCmd(HCI_OP_LE_SET_SCAN_PARAMS, params, sizeof(params));

    u8 enable[2] = { 0x01u, 0x01u }; // enable, filter duplicates
    g_sendHciCmd(HCI_OP_LE_SET_SCAN_ENABLE, enable, sizeof(enable));
    g_scanning = true;
    BleLink_Reset();
    LogInfo("[BLE] Escaneo LE experimental activado.");
}

void BleLink_StopScan() {
    if (!g_sendHciCmd || !g_scanning) return;
    u8 enable[2] = { 0x00u, 0x00u };
    g_sendHciCmd(HCI_OP_LE_SET_SCAN_ENABLE, enable, sizeof(enable));
    g_scanning = false;
    LogInfo("[BLE] Escaneo LE detenido.");
}

bool BleLink_IsScanning() {
    return g_scanning;
}

int BleLink_GetFoundCount() {
    return g_foundCount;
}

const BleAdvInfo* BleLink_GetFound(int index) {
    if (index < 0 || index >= g_foundCount) return 0;
    return &g_found[index];
}

static void LogAdv(const BleAdvInfo& a) {
    if (a.hasHidService || (a.hasName && strstr(a.name, "Xbox") != 0)) {
        char mac[18];
        _snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                  a.addr[5], a.addr[4], a.addr[3], a.addr[2], a.addr[1], a.addr[0]);
        LogInfo("[BLE] Adv %s tipo=%u rssi=%d nombre='%s' HID=%u",
                mac, static_cast<unsigned>(a.addrType), static_cast<int>(a.rssi),
                a.hasName ? a.name : "", a.hasHidService ? 1u : 0u);
    }
}

bool BleLink_OnHciEvent(const u8* evt, u16 len) {
    if (!evt || len < 4 || evt[0] != HCI_EVT_LE_META) return false;
    const u8 sub = evt[2];
    if (sub != LE_SUBEVT_ADV_REPORT) return true;

    const u8 num = evt[3];
    u16 off = 4;
    for (u8 i = 0; i < num && off + 1 < len; ++i) {
        // [eventType][addrType][addr6][dataLen][data...][rssi]
        if (off + 9 > len) break;
        const u8 dataLen = evt[off + 8];
        if (off + 9u + dataLen + 1u > len) break;
        BleAdvInfo a;
        memset(&a, 0, sizeof(a));
        a.addrType = evt[off + 1];
        memcpy(a.addr, evt + off + 2, 6);
        if (Ble_ParseAdvData(evt + off + 9, dataLen, a)) {
            a.rssi = static_cast<signed char>(evt[off + 9 + dataLen]);
            if (g_foundCount < 8) {
                int existing = -1;
                for (int i = 0; i < g_foundCount; ++i) {
                    if (g_found[i].addrType == a.addrType &&
                        memcmp(g_found[i].addr, a.addr, 6) == 0) {
                        existing = i;
                        break;
                    }
                }
                if (existing >= 0) {
                    g_found[existing] = a;
                } else {
                    g_found[g_foundCount++] = a;
                }
            }
            LogAdv(a);
        }
        off = static_cast<u16>(off + 9u + dataLen + 1u);
    }
    return true;
}
