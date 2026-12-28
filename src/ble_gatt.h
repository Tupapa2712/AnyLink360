// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// BLE GATT experimental (HID over GATT / HOGP).
//
// Solo protocolo: no habla HCI ni toca el stack BR/EDR. Se usa desde
// ble_link.cpp y se prueba en host con tests/ble_gatt_host_test.cpp.
// ---------------------------------------------------------------------------

struct BleAdvInfo {
    u8  addr[6];
    u8  addrType;
    signed char rssi;
    bool hasName;
    char name[32];
    bool hasHidService; // UUID 0x1812
    bool heard;         // anunciado desde la ultima BleLink_TakeHeard
};

// Parsea los AD structures de un advertising report (sin cabecera HCI).
bool Ble_ParseAdvData(const u8* data, u8 len, BleAdvInfo& out);

// Parse de un LE Advertising Report (subevento 0x02) ya sin el byte 0x3E/len.
bool Ble_ParseLeAdvertisingReport(const u8* evt, u16 len, BleAdvInfo& out);

// ATT (little-endian).
enum BleAttOp {
    BLE_ATT_ERROR_RSP        = 0x01,
    BLE_ATT_MTU_REQ          = 0x02,
    BLE_ATT_MTU_RSP          = 0x03,
    BLE_ATT_FIND_INFO_REQ    = 0x04,
    BLE_ATT_FIND_INFO_RSP    = 0x05,
    BLE_ATT_READ_BY_TYPE_REQ = 0x08,
    BLE_ATT_READ_BY_TYPE_RSP = 0x09,
    BLE_ATT_READ_REQ         = 0x0A,
    BLE_ATT_READ_RSP         = 0x0B,
    BLE_ATT_READ_BY_GROUP_REQ= 0x10,
    BLE_ATT_READ_BY_GROUP_RSP= 0x11,
    BLE_ATT_WRITE_REQ        = 0x12,
    BLE_ATT_WRITE_RSP        = 0x13,
    BLE_ATT_NOTIFY           = 0x1B,
    BLE_ATT_INDICATE         = 0x1D,
    BLE_ATT_WRITE_CMD        = 0x52
};

u16  BleReadLe16(const u8* p);
void BleWriteLe16(u8* p, u16 v);

size_t Ble_AttBuildMtuReq(u8* out, u16 mtu);
size_t Ble_AttBuildReadByGroupType(u8* out, u16 start, u16 end, u16 uuid);
size_t Ble_AttBuildReadByType(u8* out, u16 start, u16 end, u16 uuid);
size_t Ble_AttBuildReadReq(u8* out, u16 handle);
size_t Ble_AttBuildWriteReq(u8* out, u16 handle, const u8* value, u16 len);
size_t Ble_AttBuildWriteCmd(u8* out, u16 handle, const u8* value, u16 len);

// Cliente GATT mínimo para el servicio HID (0x1812):
//   - MTU exchange
//   - descubrir servicio HID
//   - descubrir características (Report 0x2A4D / Report Map 0x2A4B)
//   - escribir CCCD de Report (asume valueHandle+1)
//   - leer Report Map y enganchar notificaciones
class BleGattClient {
public:
    typedef void (*SendFn)(const u8* pdu, u16 len);
    typedef void (*ReportMapFn)(const u8* map, u16 len);
    typedef void (*ReportFn)(const u8* report, u16 len);

    BleGattClient();

    void Reset();
    void SetCallbacks(SendFn send, ReportMapFn mapFn, ReportFn reportFn);
    void Start();
    // MTU que se ofrece si el periferico envia su propio Exchange MTU Request.
    void SetRxMtu(u16 mtu) { m_rxMtu = mtu; }

    void OnPdu(const u8* pdu, u16 len);

    bool IsReady() const { return m_ready; }
    u16  ReportHandle() const { return m_reportValue; }
    u16  ReportMapHandle() const { return m_reportMapValue; }
    // Handle legible para el keep-alive: Battery Level o, si no, Report Map.
    u16  ReadableHandle() const { return m_batteryValue ? m_batteryValue : m_reportMapValue; }
    u16  OutputHandle() const { return m_outputValue; }
    bool OutputWriteNoRsp() const { return m_outputWriteNoRsp; }
    u16  HidStart() const { return m_hidStart; }
    u16  HidEnd() const { return m_hidEnd; }

private:
    void Send(const u8* pdu, u16 len);
    void HandleReadByGroup(const u8* pdu, u16 len);
    void HandleReadByType(const u8* pdu, u16 len);
    void HandleReadRsp(const u8* pdu, u16 len);
    void HandleNotification(const u8* pdu, u16 len);
    void RequestChars(u16 start);
    void EnableNotifications();

    SendFn      m_send;
    ReportMapFn m_mapFn;
    ReportFn    m_reportFn;

    enum State {
        ST_IDLE = 0,
        ST_MTU,
        ST_FIND_HID,
        ST_FIND_CHARS,
        ST_FIND_CCCD,
        ST_READ_MAP,
        ST_READY
    } m_state;

    u16 m_mtu;
    u16 m_hidStart;
    u16 m_hidEnd;
    u16 m_reportValue;
    u16 m_reportMapValue;
    u16 m_batteryValue;
    u16 m_rxMtu;
    u16 m_outputValue;
    bool m_outputWriteNoRsp;
    u16 m_cccdHandle;
    u16 m_charSearchStart;
    bool m_cccdRetry;
    bool m_ready;
};
