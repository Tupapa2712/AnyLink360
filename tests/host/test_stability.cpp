// SPDX-License-Identifier: GPL-3.0-or-later
#include "hid_parse.h"
#include "usb_hci_core.h"
#include "dongle_ini.h"
#include "bt_scan_policy.h"
#include "bt_node_verify.h"
#include "bt_usbd_state.h"
#include "bt_recover_policy.h"
#include "bt_notify_policy.h"
#include "guide_open_policy.h"
#include "bt_xw_filter.h"
#include "bt_a2dp_policy.h"
#include "audio_capture_policy.h"
#include "audio_drift_policy.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <wchar.h>

// Stubs de enlace para compilar usb_hci_core.cpp en host (sin I/O de Xbox).
void DongleIni_ResetCache() {}
bool DongleIni_Reload(const char*) { return false; }
bool DongleIni_IsKnownCached(u16, u16) { return false; }
bool DongleIni_FindCached(u16, u16, DongleIniProfile*) { return false; }
int DongleIni_Count() { return 0; }
const DongleIniProfile* DongleIni_GetCached(int) { return NULL; }
bool IsKnownBtAdapter(u16, u16) { return false; }

static int checks = 0, fails = 0;
static void ck(bool c, const char* m) { ++checks; if (!c) { ++fails; printf("FAIL %s\n", m); } }

struct EmitCtx {
    int count;
    u16 lens[8];
    u8 first[8];
};

static void OnAcl(void* ctx, const u8* pkt, u16 len) {
    EmitCtx* c = static_cast<EmitCtx*>(ctx);
    if (c->count < 8) {
        c->lens[c->count] = len;
        c->first[c->count] = pkt[0];
    }
    ++c->count;
}
static void OnEvt(void* ctx, const u8* evt, u16 len) {
    EmitCtx* c = static_cast<EmitCtx*>(ctx);
    if (c->count < 8) {
        c->lens[c->count] = len;
        c->first[c->count] = evt[0];
    }
    ++c->count;
}

static void TestAclReassemblerZeroPadding() {
    HciUsbAclReassembler r;
    memset(&r, 0, sizeof(r));
    // Paquete A2DP de 640 B de payload (644 con cabecera) partido en 512+132;
    // USBD rellena hasta 512 con ceros en el segundo transfer.
    u8 chunk1[512];
    u8 chunk2[512];
    memset(chunk1, 0xAA, sizeof(chunk1));
    memset(chunk2, 0x00, sizeof(chunk2));
    chunk1[0] = 0x01; // handle 1, PB=0
    chunk1[1] = 0x20;
    chunk1[2] = 0x80; // 640 = 0x0280 LE
    chunk1[3] = 0x02;
    chunk2[0] = 0x11; chunk2[1] = 0x22; chunk2[2] = 0x33; chunk2[3] = 0x44;
    EmitCtx c; memset(&c, 0, sizeof(c));
    HciUsb_AclReasmFeed(&r, chunk1, sizeof(chunk1), OnAcl, &c);
    ck(c.count == 0, "acl split: waits for rest");
    HciUsb_AclReasmFeed(&r, chunk2, sizeof(chunk2), OnAcl, &c);
    ck(c.count == 1, "acl split: emits one packet");
    ck(c.lens[0] == 644, "acl split: len 644");
    ck(r.droppedBad == 0, "acl zero padding not counted bad");
    ck(r.len == 0, "acl zero padding consumed");

    // Paquete corto de 132 B reales + relleno de ceros en un unico transfer.
    memset(&r, 0, sizeof(r));
    memset(&c, 0, sizeof(c));
    memset(chunk1, 0, sizeof(chunk1));
    chunk1[0] = 0x02; chunk1[1] = 0x20; chunk1[2] = 0x80; chunk1[3] = 0x00; // payload 128
    chunk1[4] = 0x55;
    HciUsb_AclReasmFeed(&r, chunk1, sizeof(chunk1), OnAcl, &c);
    ck(c.count == 1 && c.lens[0] == 132, "acl short+padding emits 132");
    ck(r.droppedBad == 0, "acl short+padding no bad count");

    // Restos de 1..3 ceros no deben contaminar el siguiente paquete.
    memset(&r, 0, sizeof(r));
    memset(&c, 0, sizeof(c));
    u8 tiny[3] = { 0, 0, 0 };
    HciUsb_AclReasmFeed(&r, tiny, 3, OnAcl, &c);
    ck(r.len == 0 && r.droppedBad == 0, "acl trailing 3 zero bytes discarded");
    u8 realPkt[8] = { 0x01, 0x20, 0x04, 0x00, 0xDE, 0xAD, 0xBE, 0xEF };
    HciUsb_AclReasmFeed(&r, realPkt, sizeof(realPkt), OnAcl, &c);
    ck(c.count == 1 && c.lens[0] == 8, "acl packet after zeros parsed aligned");

    // Paquete corrupto real (cabecera no nula con len=0) si cuenta bad.
    memset(&r, 0, sizeof(r));
    memset(&c, 0, sizeof(c));
    u8 badPkt[4] = { 0x01, 0x20, 0x00, 0x00 };
    HciUsb_AclReasmFeed(&r, badPkt, 4, OnAcl, &c);
    ck(r.droppedBad == 1, "acl invalid nonzero header len0 counted bad");
}

static void TestEvtReassemblerPadding() {
    HciUsbEvtReassembler r;
    memset(&r, 0, sizeof(r));
    EmitCtx c; memset(&c, 0, sizeof(c));
    // Evento valido (6 bytes) + 1 byte de relleno 0x00.
    u8 chunk1[7] = { 0x0E, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00 };
    // Siguiente evento valido (4 bytes) en el siguiente transfer.
    u8 chunk2[4] = { 0x04, 0x02, 0xAA, 0xBB };
    HciUsb_EvtReasmFeed(&r, chunk1, sizeof(chunk1), OnEvt, &c);
    ck(c.count == 1 && c.lens[0] == 6, "evt first event emitted");
    HciUsb_EvtReasmFeed(&r, chunk2, sizeof(chunk2), OnEvt, &c);
    ck(c.count == 2, "evt second event after single zero padding");
    ck(c.lens[1] == 4 && c.first[1] == 0x04, "evt second event aligned");
    ck(r.droppedBad == 0, "evt zero padding not counted bad");

    // Multiples eventos en un transfer + cola de ceros.
    memset(&r, 0, sizeof(r));
    memset(&c, 0, sizeof(c));
    u8 multi[16] = { 0x0E, 0x04, 0x01, 0x00, 0x00, 0x00,
                     0x05, 0x04, 0x02, 0x00, 0x00, 0x00, 0, 0, 0, 0 };
    HciUsb_EvtReasmFeed(&r, multi, sizeof(multi), OnEvt, &c);
    ck(c.count == 2, "evt multi events with zero tail");
    ck(r.len == 0 && r.droppedBad == 0, "evt zero tail consumed");
}

static void TestHidIpegaHybrid() {
    // Descriptor hibrido: coleccion teclado + coleccion gamepad (iPega/clones).
    static const u8 kHybrid[] = {
        0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,
        0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,
        0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
        0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65,
        0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,
        0xC0,
        0x05, 0x01, 0x09, 0x05, 0xA1, 0x01,
        0x05, 0x09, 0x19, 0x01, 0x29, 0x10,
        0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x10, 0x81, 0x02,
        0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x39,
        0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x02,
        0xC0
    };
    HidDeviceInfo info;
    memset(&info, 0, sizeof(info));
    info.vid = 0x1949u; // iPega
    info.pid = 0x0C02u;
    ck(Hid_ParseReportDescriptor(kHybrid, sizeof(kHybrid), info), "ipega hybrid descriptor parses");
    ck(info.kind == HID_KIND_GAMEPAD, "ipega hybrid classified GAMEPAD not keyboard");
    ck(info.brand == HID_BRAND_IPEGA, "ipega brand");
    ck(info.protocol == HID_PROTO_ANDROID, "ipega protocol Android");
    ck(info.fieldCount > 0, "ipega fields present");

    // Mismo descriptor con VID GameSir (0x3537) / PID visto en el log.
    HidDeviceInfo gs;
    memset(&gs, 0, sizeof(gs));
    gs.vid = 0x3537u;
    gs.pid = 0x1040u;
    ck(Hid_ParseReportDescriptor(kHybrid, sizeof(kHybrid), gs), "gamesir hybrid parses");
    ck(gs.kind == HID_KIND_GAMEPAD, "gamesir hybrid promoted GAMEPAD");
    ck(gs.brand == HID_BRAND_GAMESIR, "gamesir brand");

    // Teclado puro sigue siendo teclado (no se sobreclasifica como gamepad).
    static const u8 kKeyboard[] = {
        0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,
        0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,
        0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
        0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65,
        0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,
        0xC0
    };
    HidDeviceInfo kb;
    memset(&kb, 0, sizeof(kb));
    kb.vid = 0x1234u;
    ck(Hid_ParseReportDescriptor(kKeyboard, sizeof(kKeyboard), kb), "keyboard descriptor parses");
    ck(kb.kind == HID_KIND_KEYBOARD, "keyboard-only stays KEYBOARD");
}

static void TestScanPolicy() {
    // A2DP/AVDTP streaming: BLE no arranca y BR/EDR Inquiry se difiere.
    ck(!BtScanPolicy::ShouldStartBle(true, false, true, false, false, true, false, false, 60000u),
       "ble scan blocked during A2DP stream");
    ck(BtScanPolicy::ShouldDeferInquiry(true, true), "inquiry deferred during A2DP stream");
    // Inquiry BR/EDR activo: BLE nunca se solapa.
    ck(!BtScanPolicy::ShouldStartBle(true, false, false, true, false, false, false, false, 60000u),
       "ble scan blocked during BR inquiry");
    ck(!BtScanPolicy::ShouldDeferInquiry(false, false), "inquiry allowed when idle");
    // HFP/SCO o page HID en curso pausan BLE.
    ck(!BtScanPolicy::ShouldStartBle(true, false, false, false, true, false, false, false, 60000u),
       "ble blocked during SCO");
    ck(!BtScanPolicy::ShouldStartBle(true, false, false, false, false, false, true, false, 60000u),
       "ble blocked during HID page");
    // Radio libre: enfriamiento 5 s antes de reanudar BLE.
    ck(!BtScanPolicy::ShouldStartBle(true, false, false, false, false, false, false, false, 4999u),
       "ble retry cooldown active");
    ck(BtScanPolicy::ShouldStartBle(true, false, false, false, false, false, false, false, 5000u),
       "ble scan resumes after cooldown when idle");
    ck(!BtScanPolicy::ShouldStartBle(true, false, false, false, false, false, false, true, 60000u),
       "ble not restarted while already scanning");
}

static void TestBtNodeVerifyClassE0() {
    // Caso real del log: TP-Link UB500 2357:0604 clase 0xE0/0x01/0x01 debe
    // aceptarse para UsbdResetDevice quirurgico de recuperacion.
    BtNodeDescInfo tplink = { 0x2357u, 0x0604u, 0xE0u, 0x01u, 0x01u };
    ck(BtNodeVerify_IsBtHciClass(tplink), "bt node class E0/01/01 recognized");
    ck(BtNodeVerify_IsValidResetTarget(tplink, false, true, true, false),
       "bt node TP-Link 2357:0604 class E0 accepted in recovery");
    BtNodeDescInfo realtek = { 0x0BDAu, 0x8771u, 0xE0u, 0x01u, 0x01u };
    ck(BtNodeVerify_IsValidResetTarget(realtek, false, false, false, false),
       "bt node class E0 accepted without allowlist");

    // Exclusiones universales: 0x045E, Mass Storage 0x08 y hub 0x09.
    BtNodeDescInfo ms = { 0x045Eu, 0x02B8u, 0xE0u, 0x01u, 0x01u };
    ck(!BtNodeVerify_IsValidResetTarget(ms, true, true, true, true),
       "bt node rejects Microsoft 045E even with class E0/current/direct");
    BtNodeDescInfo storage = { 0x2357u, 0x0604u, 0x08u, 0x01u, 0x01u };
    ck(!BtNodeVerify_IsValidResetTarget(storage, true, true, true, true),
       "bt node rejects Mass Storage class 08");
    BtNodeDescInfo hub = { 0x2357u, 0x0604u, 0x09u, 0x00u, 0x00u };
    ck(!BtNodeVerify_IsValidResetTarget(hub, true, true, true, true),
       "bt node rejects hub class 09");

    // Allowlist BT con clase vendor/compuesta se acepta; un Ethernet no-BT no.
    BtNodeDescInfo allowVendor = { 0x1234u, 0x5678u, 0xFFu, 0x00u, 0x00u };
    ck(BtNodeVerify_IsValidResetTarget(allowVendor, true, false, false, false),
       "bt node allowlist accepted with vendor class");
    ck(!BtNodeVerify_IsValidResetTarget(allowVendor, false, false, false, false),
       "bt node unknown vendor class rejected without allowlist");
    BtNodeDescInfo eth = { 0x0BDAu, 0x8153u, 0x00u, 0x00u, 0x00u };
    ck(!BtNodeVerify_IsValidResetTarget(eth, false, false, false, false),
       "ethernet RTL8153 node not accepted as BT reset target");

    // Nunca rechazar nodos de AddDevice directo (nodo actual) ni cold-probe
    // ya validado, salvo exclusiones (probadas arriba).
    BtNodeDescInfo directOddClass = { 0x1A2Bu, 0x3C4Du, 0xFFu, 0x12u, 0x34u };
    ck(BtNodeVerify_IsValidResetTarget(directOddClass, false, false, true, false),
       "bt node direct AddDevice current node never rejected");
    ck(BtNodeVerify_IsValidResetTarget(directOddClass, false, false, false, true),
       "bt node cold-probe direct atttach never rejected");
    BtNodeDescInfo composite = { 0x0BDAu, 0x0A2Bu, 0x00u, 0x00u, 0x00u };
    ck(BtNodeVerify_IsValidResetTarget(composite, false, true, false, false),
       "bt node known adapter match accepted with class 00");
    BtNodeDescInfo partialClass = { 0x0BDAu, 0x8771u, 0xE0u, 0x00u, 0x00u };
    ck(!BtNodeVerify_IsValidResetTarget(partialClass, false, false, false, false),
       "bt node E0 without 01/01 is not BT class match");
    ck(BtNodeVerify_IsValidResetTarget(partialClass, true, false, false, false),
       "bt node E0/00/00 accepted when allowlisted");
}

static void TestInquiryAntiLoop() {
    // IDLE: 500 vueltas sin requested ni deferred -> nunca lanza Inquiry ni
    // activa flags (regresion del InterlockedExchange(scanDeferred,1) en else-if).
    {
        bool req = false, def = false;
        int launches = 0, defers = 0;
        for (int i = 0; i < 500; ++i) {
            const int act = BtScanPolicy::WorkerConsume(req, def, false, false, false, 1000);
            if (act == BT_SCAN_ACTION_RUN) ++launches;
            if (act == BT_SCAN_ACTION_DEFER) ++defers;
        }
        ck(launches == 0 && defers == 0 && !req && !def,
           "inquiry idle 500 loops: no auto-fire");
    }
    // Tras un escaneo con 0 resultados (y tras conexion fallida) los flags
    // quedan limpios: 500 vueltas IDLE no relanzan HCI_Inquiry.
    {
        bool req = true, def = false, scanning = false;
        ck(BtScanPolicy::WorkerConsume(req, def, scanning, false, false, 1000) == BT_SCAN_ACTION_RUN,
           "explicit scan request runs inquiry once");
        ck(!req && !def, "scan flags cleared when inquiry starts");
        scanning = true;
        // Mientras dura el escaneo no se consume nada ni se encola otro.
        ck(BtScanPolicy::WorkerConsume(req, def, scanning, false, false, 1000) == BT_SCAN_ACTION_NONE,
           "no inquiry while already scanning");
        scanning = false; // termino con 0 dispositivos / conexion fallida despues
        int launches = 0;
        for (int i = 0; i < 500; ++i) {
            const int act = BtScanPolicy::WorkerConsume(req, def, false, false, false, 1000);
            if (act == BT_SCAN_ACTION_RUN) ++launches;
        }
        ck(launches == 0 && !req && !def,
           "zero-result scan and failed connect do not auto-rearm inquiry");
    }
    // Peticion explicita diferida por audio: se promueve UNA vez y se limpia.
    {
        bool req = true, def = false;
        ck(BtScanPolicy::WorkerConsume(req, def, false, true, false, 1000) == BT_SCAN_ACTION_DEFER,
           "explicit request deferred during A2DP");
        ck(!req && def, "deferred flag stays set during audio");
        ck(BtScanPolicy::WorkerConsume(req, def, false, true, false, 1000) == BT_SCAN_ACTION_NONE,
           "no re-fire while audio still active");
        req = true; def = false;
        ck(BtScanPolicy::WorkerConsume(req, def, false, false, true, 1000) == BT_SCAN_ACTION_DEFER,
           "explicit request deferred during audio busy");
        ck(!req && def, "audio busy deferred flag set");
        ck(BtScanPolicy::WorkerConsume(req, def, false, false, false, 1000) == BT_SCAN_ACTION_REQUEUE,
           "deferred explicit request promoted once when radio free");
        ck(req && !def, "promotion requeues requested and clears deferred");
        ck(BtScanPolicy::WorkerConsume(req, def, false, false, false, 1000) == BT_SCAN_ACTION_RUN,
           "promoted explicit request runs once");
        int extra = 0;
        for (int i = 0; i < 500; ++i) {
            if (BtScanPolicy::WorkerConsume(req, def, false, false, false, 1000) == BT_SCAN_ACTION_RUN)
                ++extra;
        }
        ck(extra == 0, "promoted scan runs exactly once not in loop");
    }
    // Backoff: diferido hasta que vence, luego una sola vez.
    {
        bool req = true, def = false;
        ck(BtScanPolicy::WorkerConsume(req, def, false, false, false, -500) == BT_SCAN_ACTION_DEFER,
           "explicit request deferred by backoff");
        ck(BtScanPolicy::WorkerConsume(req, def, false, false, false, -1) == BT_SCAN_ACTION_NONE,
           "backoff still active keeps deferred");
        ck(BtScanPolicy::WorkerConsume(req, def, false, false, false, 0) == BT_SCAN_ACTION_REQUEUE,
           "backoff elapsed promotes deferred once");
        ck(BtScanPolicy::WorkerConsume(req, def, false, false, false, 0) == BT_SCAN_ACTION_RUN,
           "backoff-expired scan runs once");
        bool req2 = false, def2 = false;
        int extra = 0;
        for (int i = 0; i < 500; ++i) {
            if (BtScanPolicy::WorkerConsume(req2, def2, false, false, false, 0) == BT_SCAN_ACTION_RUN)
                ++extra;
        }
        ck(extra == 0, "no inquiry auto-fire after backoff elapsed");
    }
    // Peticion mientras ya hay scan: se descarta, no se re-encola.
    {
        bool req = true, def = false;
        ck(BtScanPolicy::WorkerConsume(req, def, true, false, false, 1000) == BT_SCAN_ACTION_NONE,
           "request while scanning dropped");
        ck(!req && !def, "dropped request leaves flags clean");
    }
}

static void TestUsbdStaleRemoveAndGeneration() {
    BtUsbdNodeIdentity st = BtUsbdNodeIdentity::Empty();
    ck(st.HandleAdd(0x1000u), "usbd add first node accepted");
    ck(st.attached && st.activeNode == 0x1000u && st.attachGen == 1u,
       "usbd first node attached with gen 1");
    // RemoveDevice de otro nodo (obsoleto) se ignora por completo.
    ck(!st.HandleRemove(0x2000u), "usbd stale remove other node ignored");
    ck(st.attached && st.activeNode == 0x1000u && st.attachGen == 1u &&
       st.staleRemovesIgnored == 1u,
       "usbd stale remove keeps attached/active/gen untouched");
    // RemoveDevice del nodo activo pero con generacion anterior se ignora.
    ck(!st.HandleRemove(0x1000u, 99u), "usbd stale remove old generation ignored");
    ck(st.attached && st.activeNode == 0x1000u && st.staleRemovesIgnored == 2u,
       "usbd old generation remove does not detach active node");
    // Replace limpio: nuevo Add incrementa attachGen; remove del anterior
    // (nodo viejo o gen vieja) no toca el nuevo.
    ck(st.HandleAdd(0x2000u), "usbd replacement add accepted");
    ck(st.attached && st.activeNode == 0x2000u && st.attachGen == 2u,
       "usbd replacement increments attachGen");
    ck(!st.HandleRemove(0x1000u), "usbd old node remove ignored after replacement");
    ck(!st.HandleRemove(0x2000u, 1u), "usbd old gen remove ignored after replacement");
    ck(st.attached && st.activeNode == 0x2000u && st.attachGen == 2u,
       "usbd replacement node survives stale removes");
    // Remove valido del nodo activo con su generacion si desacopla.
    ck(st.HandleRemove(0x2000u, 2u), "usbd active remove with current gen accepted");
    ck(!st.attached && st.activeNode == 0u, "usbd active remove clears attached");
    ck(!st.HandleRemove(0x2000u, 2u), "usbd remove after detach ignored");

    // Completados rezagados EP0/Intr/Bulk de generacion previa se ignoran.
    ck(BtUsbdCallbackPolicy::IsStaleCompletion(1u, 2u, true),
       "usbd stale completion old gen ignored");
    ck(!BtUsbdCallbackPolicy::IsStaleCompletion(2u, 2u, true),
       "usbd completion current gen accepted");
    ck(BtUsbdCallbackPolicy::IsStaleCompletion(2u, 2u, false),
       "usbd completion ignored when not attached");
    ck(!BtUsbdCallbackPolicy::IsStaleCompletion(0u, 2u, true),
       "usbd completion untagged not classified stale");

    // Clasificacion AddDevice universal.
    ck(BtUsbd_ClassifyAddDevice(false, 0u, 0x1111u, false) == BT_ADD_ACCEPT,
       "add device accept when no active");
    ck(BtUsbd_ClassifyAddDevice(true, 0x1111u, 0x2222u, false) == BT_ADD_DEFER_REPLACE,
       "add device defers clean replacement when old active differs");
    ck(BtUsbd_ClassifyAddDevice(true, 0x1111u, 0x1111u, false) == BT_ADD_IGNORE_DUPLICATE,
       "add device duplicate of active ignored");
    ck(BtUsbd_ClassifyAddDevice(false, 0u, 0u, false) == BT_ADD_INVALID,
       "add device null rejected");
    ck(BtUsbdCallbackPolicy::NextAttachGen(0xFFFFFFFFu) == 1u,
       "attachGen wrap skips zero");
}

static void TestReenumAddDeviceDpcDeferNoDeadlock() {
    // Fix 1: AddDevice en DPC solo clasifica/encola O(1); nunca acopla,
    // abre endpoints, bloquea ni llama a USBD. El worker pasivo acopla.
    ck(BtUsbd_ClassifyAddInDpc(false, 0u, 0x1000u, true, false, false) ==
       BT_ADD_DPC_ENQUEUE,
       "dpc AddDevice cold first attach only enqueues");
    ck(BtUsbd_ClassifyAddInDpc(true, 0x1000u, 0x1000u, false, false, true) ==
       BT_ADD_DPC_IGNORE,
       "dpc AddDevice duplicate active ignored");
    ck(BtUsbd_ClassifyAddInDpc(false, 0u, 0u, false, false, false) ==
       BT_ADD_DPC_IGNORE,
       "dpc AddDevice null ignored without USBD call");
    ck(BtUsbd_ClassifyAddInDpc(true, 0x1111u, 0x2222u, false, false, true) ==
       BT_ADD_DPC_REJECT,
       "dpc AddDevice second dongle rejected while active operational");
    ck(BtUsbd_ClassifyAddInDpc(true, 0x1111u, 0x2222u, true, false, true) ==
       BT_ADD_DPC_ENQUEUE,
       "dpc AddDevice reenum after reset enqueues even if old hciReady");
    ck(BtUsbd_ClassifyAddInDpc(true, 0x1111u, 0x2222u, false, true, true) ==
       BT_ADD_DPC_ENQUEUE,
       "dpc AddDevice while old removing enqueues clean transition");
    ck(BtUsbd_ClassifyAddInDpc(true, 0x1111u, 0x2222u, false, false, false) ==
       BT_ADD_DPC_ENQUEUE,
       "dpc AddDevice during old init enqueues transition without rejecting");

    // 1) Primer acople en frio (~130 ms tras UsbdResetDevice): el callback DPC
    // encola y vuelve; el worker acopla durante la ventana de espera de
    // re-enumeracion de 3500 ms sin locks bloqueantes ni deadlock.
    BtUsbdNodeIdentity cold = BtUsbdNodeIdentity::Empty();
    const uint32_t coldGenBefore = cold.attachGen;
    const int coldAction = BtUsbd_ClassifyAddInDpc(false, 0u, 0x1000u, true, false, false);
    bool coldPending = (coldAction == BT_ADD_DPC_ENQUEUE);
    const uint32_t coldPendingNode = 0x1000u;
    ck(coldPending && !cold.attached && cold.activeNode == 0u,
       "cold AddDevice returns to DPC with node only queued, no DPC attach");
    // Worker sigue sondeando la ventana (t=100 ms): sigue esperando.
    ck(BtRecover_KeepWaitingReenum(coldGenBefore, cold.attachGen, 100u),
       "cold wait loop still active before worker services pending");
    bool coldAttached = false;
    if (coldPending) {
        coldAttached = cold.HandleAdd(coldPendingNode);
        coldPending = false;
    }
    ck(coldAttached && cold.attached && cold.activeNode == 0x1000u && cold.attachGen == 1u,
       "worker passive attaches cold queued node and increments attachGen");
    ck(BtRecover_ReenumDetected(coldGenBefore, cold.attachGen) &&
       !BtRecover_KeepWaitingReenum(coldGenBefore, cold.attachGen, 200u),
       "cold reenum wait ends on attachGen at ~200 ms (no 3500 ms stall/deadlock)");

    // 2) Re-enumeracion runtime: reset sobre nodo viejo activo; AddDevice del
    // nodo nuevo durante la espera se encola (no rechazado); RemoveDevice del
    // viejo cierra y el worker acopla el nuevo con attachGen incrementada.
    BtUsbdNodeIdentity run = BtUsbdNodeIdentity::Empty();
    ck(run.HandleAdd(0x1111u) && run.attachGen == 1u, "runtime old dongle attached gen 1");
    ck(BtUsbd_ClassifyAddInDpc(true, run.activeNode, 0x2222u, true, false, true) ==
       BT_ADD_DPC_ENQUEUE,
       "runtime AddDevice new node during reset wait enqueued (no DPC attach)");
    // DPC solo encola; el nodo activo viejo sigue intacto hasta RemoveDevice.
    ck(run.attached && run.activeNode == 0x1111u && run.attachGen == 1u,
       "pending new node does not mutate active old node in DPC");
    ck(run.HandleRemove(0x1111u, 1u), "runtime RemoveDevice old node clean before attach");
    ck(!run.attached && run.activeNode == 0u, "runtime old node detached cleanly");
    ck(run.HandleAdd(0x2222u) && run.attached && run.activeNode == 0x2222u &&
       run.attachGen == 2u,
       "worker attaches reenumerated node with new attachGen");
    ck(!run.HandleRemove(0x1111u, 1u) && run.attached && run.activeNode == 0x2222u &&
       run.staleRemovesIgnored == 1u,
       "late RemoveDevice of old node ignored after new node attached");
}

static void TestRecoverCyclesPersistentHardCap() {
    uint32_t cycles = 0u;
    uint32_t num = 0u;
    ck(BtRecoverCyclePolicy::TryBeginCycle(cycles, num) && cycles == 1u && num == 1u,
       "recover cycle 1/3");
    // Simula re-enumeracion: el contador NO se reinicia; siguiente ciclo 2/3.
    ck(BtRecoverCyclePolicy::TryBeginCycle(cycles, num) && cycles == 2u && num == 2u,
       "recover cycle persists across reenum -> 2/3");
    ck(BtRecoverCyclePolicy::TryBeginCycle(cycles, num) && cycles == 3u && num == 3u,
       "recover cycle 3/3");
    ck(BtRecoverCyclePolicy::IsExhausted(cycles), "recover 3/3 exhausted");
    ck(!BtRecoverCyclePolicy::TryBeginCycle(cycles, num), "recover 4th cycle hard-blocked");
    ck(cycles == 3u && num == 3u, "recover hard cap keeps 3/3 no infinite 1/3 loop");
    // No se reinicia por re-enumerar ni con init incompleta o <30 s estables.
    ck(!BtRecoverCyclePolicy::TryResetOnStable(cycles, false, 60000u),
       "recover cycles not reset without HCI init complete");
    ck(!BtRecoverCyclePolicy::TryResetOnStable(cycles, true, 29999u),
       "recover cycles not reset at 29.999 s");
    ck(cycles == 3u, "recover cycles stay 3/3 until full stability");
    ck(BtRecoverCyclePolicy::TryResetOnStable(cycles, true, 30000u) && cycles == 0u,
       "recover cycles reset after HCI complete + 30 s stable");
    ck(BtRecoverCyclePolicy::TryBeginCycle(cycles, num) && num == 1u,
       "recover cycle can start again after stable reset");
    // Espera de re-enumeracion 3500 ms con polling y deteccion de attachGen.
    ck(BtRecover_KeepWaitingReenum(5u, 5u, 3400u),
       "reenum wait still polling before 3500ms");
    ck(!BtRecover_KeepWaitingReenum(5u, 5u, 3500u),
       "reenum wait ends at 3500ms");
    ck(BtRecover_ReenumDetected(5u, 6u) && !BtRecover_KeepWaitingReenum(5u, 6u, 100u),
       "reenum detected immediately when attachGen increments");
}

static void TestBtNotifyPolicy() {
    BtNotifyPolicy p;
    ck(p.ShouldNotify(100000u), "notify first unusable event");
    ck(!p.ShouldNotify(100010u), "no repeat inside same episode");
    ck(!p.ShouldNotify(200000u), "still no repeat while same episode");
    p.OnReady();
    ck(!p.ShouldNotify(110000u), "30 s cooldown still applies after ready");
    ck(p.ShouldNotify(130000u), "rearmed after ready and 30 s cooldown");
    p.OnReady();
    ck(p.ShouldNotify(160000u), "new episode notifies after ready and cooldown");
    p.Reset();
    ck(p.ShouldNotify(0u), "reset allows first notification at time zero");
    ck(!p.ShouldNotify(1u), "one notification per episode after reset");
}

static void TestGuidePanelOpenPolicy() {
    using P = GuidePanelOpenPolicy;
    ck(P::Decide(true, false, false, false, 100u, 0u, 0u) == GUIDE_PANEL_OPEN_WAIT,
       "guide open waits for required launch");
    ck(P::Decide(true, false, false, false, GUIDE_PANEL_OPEN_TIMEOUT_MS, 0u, 0u)
           == GUIDE_PANEL_OPEN_NOW,
       "guide open has overall timeout fallback");
    ck(P::Decide(true, true, false, false, 200u, 100u, 0u) == GUIDE_PANEL_OPEN_WAIT,
       "guide open waits for hide/fallback after launch");
    ck(P::Decide(true, true, false, false, 200u, GUIDE_PANEL_LAUNCH_FALLBACK_MS, 0u)
           == GUIDE_PANEL_OPEN_NOW,
       "guide open uses launch fallback");
    ck(P::Decide(true, true, true, false, 200u, 100u, GUIDE_PANEL_HIDDEN_SETTLE_MS)
           == GUIDE_PANEL_OPEN_NOW,
       "guide open after hidden settle");
    ck(P::Decide(true, true, true, false, 200u, 100u, GUIDE_PANEL_HIDDEN_SETTLE_MS - 1u)
           == GUIDE_PANEL_OPEN_WAIT,
       "guide open waits hidden settle");
    ck(P::Decide(false, false, true, false, 100u, 0u, GUIDE_PANEL_HIDDEN_SETTLE_MS)
           == GUIDE_PANEL_OPEN_NOW,
       "guide open trusts hidden without launch for 863/802");
    ck(P::Decide(false, false, false, true, 100u, 0u, 100u)
           == GUIDE_PANEL_OPEN_CANCEL,
       "guide reopen cancels pending open");
    // Anti auto-intercepcion de 745/714: jamas interceptar nuestro propio dialogo
    // (causa del panel en blanco + timeout de 60 s cuando hud.xex atiende FE/2100D).
    ck(P::ShouldInterceptMessageBox(true, false, true),
       "guide 745/714 intercepts WMC prompt when our panel is not open");
    ck(!P::ShouldInterceptMessageBox(true, true, true),
       "guide 745/714 MUST pass through our own AnyLink 360 dialog (inOwnUi=1)");
    ck(!P::ShouldInterceptMessageBox(false, false, true) &&
       !P::ShouldInterceptMessageBox(true, false, false),
       "guide 745/714 passes through when disabled or non-WMC prompt");
    // Ruta directa (745 cancelado con 0x800704C7): asienta 150 ms y abre sobre la Guia.
    ck(P::DecideDirect(false, GUIDE_PANEL_DIRECT_SETTLE_MS - 1u) == GUIDE_PANEL_OPEN_WAIT,
       "guide direct route waits 150 ms settle after 745 cancel");
    ck(P::DecideDirect(false, GUIDE_PANEL_DIRECT_SETTLE_MS) == GUIDE_PANEL_OPEN_NOW,
       "guide direct route opens immediately at 150 ms without 2.5 s timeout");
    ck(P::DecideDirect(true, GUIDE_PANEL_DIRECT_SETTLE_MS) == GUIDE_PANEL_OPEN_CANCEL,
       "guide direct route cancels if guide reopened after hide");
}

static void TestXwMicrosoftOnlyFilter() {
    ck(BtXwRescanPolicy::IsMicrosoftVid(0x045Eu), "xw accepts Microsoft VID 045E");
    ck(!BtXwRescanPolicy::IsMicrosoftVid(0x1234u), "xw rejects generic vendor VID");
    ck(!BtXwRescanPolicy::IsMicrosoftVid(0xFFFFu), "xw rejects unknown VID");
    ck(!BtXwRescanPolicy::IsMicrosoftVid(0x0000u), "xw rejects zero VID");
    // Clases excluidas siempre (storage, hub, BT, audio, HID).
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0x045Eu, 0x08u), "xw never storage class 08");
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0x045Eu, 0x09u), "xw never hub class 09");
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0x045Eu, 0xE0u), "xw never BT class E0");
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0x045Eu, 0x01u), "xw never audio class 01");
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0x045Eu, 0x03u), "xw never HID class 03");
    ck(BtXwRescanPolicy::ShouldConsiderUnrecognized(0x045Eu, 0x00u), "xw considers Microsoft class 00");
    ck(BtXwRescanPolicy::ShouldConsiderUnrecognized(0x045Eu, 0xFFu), "xw considers Microsoft vendor class FF");
    // Cualquier VID no Microsoft se rechaza incluso con clase vendor/generica.
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0x1234u, 0x00u), "xw rejects non-MS class 00");
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0x1234u, 0xFFu), "xw rejects non-MS vendor class");
    // Si no hay 0x045E real esperando, jamas re-ofrece USBD.
    ck(!BtXwRescanPolicy::ShouldConsiderUnrecognized(0xABCDu, 0x00u),
       "xw passive when only non-Microsoft node waits");
    // Gate por actividad BT/ENET: solo permite re-oferta con todo inactivo.
    ck(BtXwRescanPolicy::MayReofferUsbd(false, false, false, false),
       "xw reoffer allowed only when BT/ENET inactive/idle");
    ck(!BtXwRescanPolicy::MayReofferUsbd(true, false, false, false),
       "xw reoffer blocked during BT-COLD/BT-RECOVER");
    ck(!BtXwRescanPolicy::MayReofferUsbd(false, true, false, false),
       "xw reoffer blocked during ENET-COLD");
    ck(!BtXwRescanPolicy::MayReofferUsbd(false, false, true, false),
       "xw reoffer blocked while BT managed");
    ck(!BtXwRescanPolicy::MayReofferUsbd(false, false, false, true),
       "xw reoffer blocked while ENET managed");
}

static void TestDirectAttachBulkOutAttachGen() {
    // 1) Instancia inicial (o Direct attach cold-boot) con attachGen=1.
    BtUsbdNodeIdentity id = BtUsbdNodeIdentity::Empty();
    ck(id.HandleAdd(0x1000u) && id.attached && id.attachGen == 1u,
       "attach inicial gen=1");
    // Bulk OUT preparado bajo gen=1.
    const uint32_t bulkOutTrbGen = id.attachGen;
    ck(!BtUsbdCallbackPolicy::IsStaleCompletion(bulkOutTrbGen, id.attachGen, id.attached),
       "Bulk OUT gen1 aceptado mientras gen1 activo");
    // Cierre limpio del nodo obsoleto + Direct attach sobre el nodo verificado.
    ck(id.HandleRemove(0x1000u, id.attachGen) && !id.attached,
       "cierre limpio previo a Direct attach");
    ck(id.HandleAdd(0x1000u) && id.attached && id.attachGen == 2u,
       "Direct attach del mismo nodo actualiza attachGen a 2");
    // El completado viejo del Bulk OUT gen1 se descarta y no toca el slot nuevo.
    ck(BtUsbdCallbackPolicy::IsStaleCompletion(1u, id.attachGen, true),
       "completado Bulk OUT gen1 obsoleto ignorado tras Direct attach gen2");
    // El nuevo Bulk OUT se etiqueta con la gen vigente (2) y se acepta.
    const uint32_t newTrbGen = id.attachGen;
    ck(newTrbGen == 2u &&
       !BtUsbdCallbackPolicy::IsStaleCompletion(newTrbGen, id.attachGen, id.attached),
       "Bulk OUT etiquetado gen2 aceptado tras Direct attach");
    // Camino Direct attach con nodo nuevo (re-enumeracion): gen 3.
    ck(id.HandleRemove(0x1000u, id.attachGen), "retirada nodo direct gen2");
    ck(id.HandleAdd(0x2000u) && id.activeNode == 0x2000u && id.attachGen == 3u,
       "Direct attach con nodo nuevo incrementa attachGen a 3");
    ck(BtUsbdCallbackPolicy::IsStaleCompletion(2u, id.attachGen, true) &&
       !BtUsbdCallbackPolicy::IsStaleCompletion(3u, id.attachGen, true),
       "solo completados de la gen vigente se aceptan en Bulk OUT");
    // Envolvente de generacion: nunca vuelve a 0 (reservado a sin generacion).
    ck(BtUsbdCallbackPolicy::NextAttachGen(0u) == 1u &&
       BtUsbdCallbackPolicy::NextAttachGen(0xFFFFFFFFu) == 1u,
       "NextAttachGen evita 0 y envuelve a 1");
    // Sin dispositivo activo o gen activa 0 todo completado es obsoleto.
    ck(BtUsbdCallbackPolicy::IsStaleCompletion(1u, 0u, true) &&
       BtUsbdCallbackPolicy::IsStaleCompletion(1u, 2u, false),
       "completado sin attach activo se considera obsoleto");
}

static void TestBtRecoverResetRelocation() {
    ck(!BtRecoverResetPolicy::ShouldRelocateBeforeReset(1u),
       "ciclo 1/3 usa nodo activo sin re-localizar");
    ck(BtRecoverResetPolicy::ShouldRelocateBeforeReset(2u) &&
       BtRecoverResetPolicy::ShouldRelocateBeforeReset(3u),
       "ciclos 2/3 y 3/3 re-localizan PortNode pasivamente antes de reset");
    ck(BtRecoverResetPolicy::ReenumWaitLimit(false) == 1000u &&
       BtRecoverResetPolicy::ReenumWaitLimit(true) == 3500u,
        "ventana de AddDevice depende de si se ejecuto el reset");
    ck(!BtRecoverResetPolicy::ShouldForceDetachAfterWait(false, false, 999u, false) &&
        BtRecoverResetPolicy::ShouldForceDetachAfterWait(false, false, 1000u, false),
        "reset omitido sin re-enumerar fuerza cierre+Direct attach exactamente a 1000 ms");
    ck(!BtRecoverResetPolicy::ShouldForceDetachAfterWait(true, false, 3500u, true) &&
       !BtRecoverResetPolicy::ShouldForceDetachAfterWait(false, true, 3500u, true),
        "si re-enumera o cambia el nodo activo no se fuerza detach");
    ck(!BtRecoverResetPolicy::ShouldForceDetachAfterWait(false, false, 1000u, true) &&
        BtRecoverResetPolicy::ShouldForceDetachAfterWait(false, false, 3500u, true),
        "ejecutar reset no confirma AddDevice: espera la ventana completa");

    // Modelo del ciclo 2/3: re-localiza PortNode vigente, sin reset ni re-enum,
    // cierre limpio + Direct attach con attachGen nuevo; sin bucle ni bloqueo.
    BtUsbdNodeIdentity id = BtUsbdNodeIdentity::Empty();
    ck(id.HandleAdd(0x1111u) && id.attachGen == 1u, "BT-RECOVER nodo inicial gen1");
    uint32_t cycles = 1u, num = 0u; // ciclo 1/3 consumido en frio
    ck(BtRecoverCyclePolicy::TryBeginCycle(cycles, num) && num == 2u,
       "BT-RECOVER ciclo 2/3");
    uint32_t relocatedNode = 0x2222u;
    ck(BtRecoverResetPolicy::ShouldRelocateBeforeReset(num) &&
       relocatedNode != id.activeNode,
       "ciclo 2/3 re-localiza un PortNode distinto al puntero previo");
    uint32_t waited = 0u;
    bool reenum = false;
    const uint32_t limit = BtRecoverResetPolicy::ReenumWaitLimit(false);
    while (waited < limit && !reenum) {
        waited += 100u;
        if (id.attachGen != 1u) reenum = true;
    }
    ck(!reenum && waited == 1000u &&
        BtRecoverResetPolicy::ShouldForceDetachAfterWait(false, false, waited, false),
        "reset omitido sin re-enumeracion termina en 1000 ms");
    // Cierre limpio del nodo obsoleto y Direct attach sobre nodo re-localizado.
    ck(id.HandleRemove(0x1111u, 1u) && !id.attached,
       "cierre limpio del nodo obsoleto");
    ck(id.HandleAdd(relocatedNode) && id.attachGen == 2u,
       "Direct attach validado sobre nodo re-localizado actualiza attachGen");
    // Tope estricto 3/3 persistente tras la re-enumeracion del Direct attach.
    ck(BtRecoverCyclePolicy::TryBeginCycle(cycles, num) && num == 3u,
       "ciclo 3/3 sigue disponible tras el Direct attach");
    ck(!BtRecoverCyclePolicy::TryBeginCycle(cycles, num) &&
       BtRecoverCyclePolicy::IsExhausted(cycles),
       "tope estricto 3/3: no hay cuarto ciclo ni bucle");
}

struct MecRingModel {
    static const uint32_t kRingShorts = 4096u;
    static const uint32_t kSafeShorts = kRingShorts - 512u;
    short ring[kRingShorts];
    uint32_t writePos;
    uint32_t cursor[AUDIO_READER_COUNT];
    uint32_t overruns[AUDIO_READER_COUNT];

    MecRingModel() : writePos(0u) {
        memset(ring, 0, sizeof(ring));
        memset(cursor, 0, sizeof(cursor));
        memset(overruns, 0, sizeof(overruns));
    }

    void WriteFrame(short baseValue) {
        // El productor escribe siempre en writePos (sin depender de cursores).
        if (!AudioCapturePolicy::ShouldWriteCaptureRing(true)) return;
        const uint32_t needed = 512u;
        for (uint32_t i = 0; i < needed; ++i) {
            ring[(writePos + i) & (kRingShorts - 1u)] =
                static_cast<short>(baseValue + static_cast<short>(i & 0x3FFu));
        }
        writePos += needed;
    }

    uint32_t Read(AudioReaderId id, short* dst, uint32_t wantShorts) {
        if (!AudioCapturePolicy::IsValidReader(static_cast<int>(id))) return 0u;
        const uint32_t r = cursor[static_cast<int>(id)];
        const uint32_t w = writePos;
        if (AudioCapturePolicy::ExceededCapacity(w, r, kSafeShorts)) {
            cursor[static_cast<int>(id)] = w;
            ++overruns[static_cast<int>(id)];
            return 0u;
        }
        const uint32_t toRead = AudioCapturePolicy::ToRead(w, r, wantShorts);
        if (toRead == 0u) return 0u;
        for (uint32_t i = 0; i < toRead; ++i) {
            dst[i] = ring[(r + i) & (kRingShorts - 1u)];
        }
        cursor[static_cast<int>(id)] = r + toRead;
        return toRead;
    }

    uint32_t BufferedFrames(AudioReaderId id) const {
        return AudioCapturePolicy::BufferedFrames(
            writePos, cursor[static_cast<int>(id)], kSafeShorts);
    }
};

static void TestSharedMecIndependentCursors() {
    MecRingModel ring;
    short buf[2048];
    uint32_t a2dpShorts = 0u;
    uint32_t a2dpZeroSamples = 0u;
    uint32_t a2dpEmptyReads = 0u;
    uint32_t ampShorts = 0u;
    uint32_t ampZeroSamples = 0u;
    uint32_t ds4BtShorts = 0u;
    uint32_t a2dpBufferedBeforeReadZero = 0u;
    bool ampFaultFrameExercised = false;

    for (uint32_t frame = 0u; frame < 300u; ++frame) {
        const short base = static_cast<short>(64 + static_cast<int>(frame * 3u));
        ring.WriteFrame(base);
        // A2DP debe ver su propio backlog inmediatamente tras escribir (nunca
        // el anillo global puesto a 0 por otro consumidor).
        if (ring.BufferedFrames(AUDIO_READER_A2DP) == 0u) {
            ++a2dpBufferedBeforeReadZero;
        }
        // AmpJack lee el mismo anillo con SU cursor independiente (cada frame).
        if (frame == 123u) {
            // Simula fallo aislado de AmpJack en un cambio de titulo: no lee,
            // pero el productor ya escribio y A2DP debe seguir recibiendo.
            ampFaultFrameExercised = true;
        } else {
            const uint32_t ampGot = ring.Read(AUDIO_READER_AMPJACK, buf, 512u);
            ampShorts += ampGot;
            for (uint32_t i = 0; i < ampGot; ++i) {
                if (buf[i] == 0) ++ampZeroSamples;
            }
        }
        // A2DP consume 2 paquetes de 7 tramas SBC (2 * 1792 shorts) cada 7
        // frames MEC (7 * 512 = 3584): ritmo real exacto de 96 kHz shorts.
        if ((frame % 7u) == 6u) {
            for (int pk = 0; pk < 2; ++pk) {
                const uint32_t got = ring.Read(AUDIO_READER_A2DP, buf, 1792u);
                if (got == 0u) {
                    ++a2dpEmptyReads;
                } else {
                    a2dpShorts += got;
                    for (uint32_t i = 0; i < got; ++i) {
                        if (buf[i] == 0) ++a2dpZeroSamples;
                    }
                }
            }
        }
        // DS4 por BT lee su propio jack (cursor independiente del de A2DP).
        {
            const uint32_t got = ring.Read(AUDIO_READER_DS4_BT, buf, 256u);
            ds4BtShorts += got;
        }
        // AUDIO_READER_DS4_USB permanece inactivo a proposito: no debe frenar
        // ni vaciar el anillo de A2DP/AmpJack.
    }

    ck(ampFaultFrameExercised, "frame con fallo AmpJack ejercitado durante captura compartida");
    ck(a2dpBufferedBeforeReadZero == 0u,
       "A2DP buffered > 0 tras cada frame MEC (nunca ring=0 por otro lector)");
    ck(a2dpEmptyReads == 0u, "A2DP nunca se queda sin PCM por culpa de AmpJack/DS4");
    ck(a2dpZeroSamples == 0u && a2dpShorts >= (300u * 512u - 8192u),
       "A2DP recibe PCM real y sin silencio (muestras no nulas)");
    ck(ampShorts >= (299u * 512u - 1024u) && ampZeroSamples == 0u,
       "AmpJack recibe su flujo completo con cursor independiente");
    ck(ds4BtShorts >= 256u, "DS4 BT recibe su audio con cursor independiente");
    // Lector inactivo: al volver detecta overrun y se resincroniza sin afectar
    // a los demas; tras un frame nuevo lee datos frescos.
    const uint32_t beforeA2dp = ring.BufferedFrames(AUDIO_READER_A2DP);
    const uint32_t gotInactive = ring.Read(AUDIO_READER_DS4_USB, buf, 256u);
    ck(gotInactive == 0u && ring.overruns[AUDIO_READER_DS4_USB] == 1u,
       "lector inactivo se resincroniza por overrun sin tocar otros cursores");
    ck(ring.BufferedFrames(AUDIO_READER_A2DP) == beforeA2dp &&
       ring.overruns[AUDIO_READER_A2DP] == 0u,
       "resync de DS4 USB no altera cursor/backlog de A2DP");
    ring.WriteFrame(2222);
    ck(ring.Read(AUDIO_READER_DS4_USB, buf, 256u) == 256u,
       "lector DS4 USB reanuda con datos frescos tras resync");
    ck(!AudioCapturePolicy::ShouldWriteCaptureRing(false),
       "sin captura activa no se escribe el anillo");
}

static void TestA2dpDelayAndBitpool() {
    // En vuelo: los adaptadores normales no notan el tope; uno de 64 buffers, si.
    ck(A2dpInFlightPolicy::MaxPackets(13333u) == 18u && A2dpInFlightPolicy::MaxPackets(18666u) == 13u,
       "A2DP: tope de 250 ms en vuelo por encima de los 6 paquetes del UB500");
    ck(A2dpInFlightPolicy::MaxPackets(0u) == 0xFFFFu && A2dpInFlightPolicy::MaxPackets(200000u) == 4u,
       "A2DP: sin duracion conocida no limita, y nunca baja de 4 paquetes");
    ck(64u * 13333u > 850000u && A2dpInFlightPolicy::MaxPackets(13333u) * 13333u <= A2DP_MAX_IN_FLIGHT_US,
       "A2DP: 64 buffers eran mas de 0,8 s; ahora 250 ms como mucho");

    A2dpBitpoolPolicy p;
    p.Start(1000u, 53u, 2u);
    ck(!p.Step(5999u, 500u) && !p.Step(6000u, 500u) && p.current == 53u, "bitpool: una ventana mala no basta");
    ck(!p.Step(11000u, 520u) && p.current == 53u, "bitpool: una ventana buena borra la mala");
    ck(!p.Step(16000u, 600u) && p.Step(21000u, 700u) && p.current == 47u, "bitpool: dos seguidas bajan un paso");
    u32 now = 21000u, stalls = 700u;
    for (int i = 0; i < 40; ++i) { now += 5000u; stalls += 60u; p.Step(now, stalls); }
    ck(p.current == 24u, "bitpool: no baja de 24");
    for (int i = 0; i < 40; ++i) { now += 5000u; p.Step(now, stalls); }
    ck(p.current == 24u, "bitpool: no sube en la misma conexion");
    p.Start(0u, 53u, 48u);
    now = stalls = 0u;
    for (int i = 0; i < 10; ++i) { now += 5000u; stalls += 60u; p.Step(now, stalls); }
    ck(p.current == 48u, "bitpool: respeta el minimo del receptor");
    p.Start(0u, 20u, 2u);
    now = stalls = 0u;
    for (int i = 0; i < 10; ++i) { now += 5000u; stalls += 60u; p.Step(now, stalls); }
    ck(p.current == 20u, "bitpool: un negociado por debajo del suelo no se toca");

    A2dpDiag a, b;
    memset(&a, 0, sizeof(a));
    a.bitpool = 47u; a.negotiated = 53u; a.minimum = 2u; a.mtu = 895u; a.maxAcl = 1021u; a.framesPerPacket = 5u;
    a.creditsFree = 1u; a.creditsMax = 6u; a.credStalls = 30u; a.captureFrames = 2048u; a.stageShorts = 1280u; a.rate = 48000u;
    b = a;
    b.credStalls = 10u;
    char line[320];
    A2dpDiag_Format(a, b, line, sizeof(line));
    ck(strcmp(line, "[DIAG-A2DP] bitpool=47 (negociado=53 minimo=2) mtu=895 acl=1021 tramas=5 creditos=1/6 | esperas=20 "
              "sinPcm=0 recortes=0 deriva=0 fallos=0 | retraso ms: captura=42 mezcla=13 adaptador=66 total=121") == 0,
       "[DIAG-A2DP] con el retraso de cada buffer");
}

static void TestA2dpTransitionAndDuplicateGuard() {
    ck(A2dpDuplicateConnectPolicy::ShouldBlock(true, false, false, false),
       "bloquea HCI_Create_Connection a MAC con ACL/AVDTP activo");
    ck(A2dpDuplicateConnectPolicy::ShouldBlock(false, true, false, false),
       "bloquea page duplicado con ACL pendiente mismo MAC");
    ck(A2dpDuplicateConnectPolicy::ShouldBlock(false, false, true, false),
       "bloquea page HID duplicado en curso al mismo MAC");
    ck(A2dpDuplicateConnectPolicy::ShouldBlock(false, false, false, true),
       "bloquea page a MAC ya conectado como HID");
    ck(!A2dpDuplicateConnectPolicy::ShouldBlock(false, false, false, false),
       "permite conexion a MAC distinto/sin enlace activo");

    ck(A2dpTitleTransitionPolicy::ShouldStartPause(true, false, 0x10u, 0x20u),
       "cambio de titulo con stream activo inicia pausa de transicion");
    ck(!A2dpTitleTransitionPolicy::ShouldStartPause(false, false, 0x10u, 0x20u) &&
       !A2dpTitleTransitionPolicy::ShouldStartPause(true, true, 0x10u, 0x20u) &&
       !A2dpTitleTransitionPolicy::ShouldStartPause(true, false, 0x10u, 0x10u),
       "no inicia pausa sin stream, si ya esta activa o sin cambio de titulo");
    ck(A2dpTitleTransitionPolicy::IsPauseActive(1000u, 5500u, true) &&
       A2dpTitleTransitionPolicy::IsPauseActive(5500u, 5500u, false) &&
       !A2dpTitleTransitionPolicy::IsPauseActive(5500u, 5500u, true) &&
       !A2dpTitleTransitionPolicy::IsPauseActive(1000u, 0u, true),
       "pausa activa hasta 4500 ms o hasta que el titulo cargue");
    ck(A2dpTitleTransitionPolicy::UseSilenceSbc(true) &&
       !A2dpTitleTransitionPolicy::UseSilenceSbc(false),
       "durante transicion se envia silencio SBC valido en vez de cortar AVDTP");
    // RTP/timestamp continuo: 250 paquetes de 7 tramas (4.5 s) avanzan seq y
    // timestamp sin resetear al reanudar.
    uint16_t seq = 10u;
    uint32_t ts = 4800u;
    const uint32_t delta = A2dpTitleTransitionPolicy::PacketTimestampDelta(7u);
    ck(delta == 896u, "delta timestamp = 7 tramas * 128 muestras = 896");
    for (int p = 0; p < 250; ++p) {
        ++seq;
        ts += delta;
    }
    ck(seq == 260u && ts == 4800u + 250u * 896u,
       "RTP seq/timestamp continuos durante toda la pausa de titulo");
    ck(A2dpTelemetryPolicy::IsDue(1000u, 0u) &&
       !A2dpTelemetryPolicy::IsDue(5999u, 1000u) &&
       A2dpTelemetryPolicy::IsDue(6000u, 1000u),
       "telemetria ligera A2DP cada 5 s mientras stream=1");
}

static void TestColdEp0OwnershipAndWarmRebootPolicy() {
    // Seguridad EP0 en [BT-COLD]: nunca abrir EP0 en nodos con driver ajeno o ya gestionados.
    ck(BtNodeVerify_CanProbeColdEp0(true, false, 0u, 0u, false),
       "BT-COLD puede leer EP0 en nodo libre (DriverObject == NULL)");
    ck(BtNodeVerify_CanProbeColdEp0(false, true, 2u, 0u, false),
       "BT-COLD puede leer EP0 en padre compuesto sin hijos reclamados");
    ck(!BtNodeVerify_CanProbeColdEp0(false, false, 0u, 0u, false),
       "BT-COLD jamas abre EP0 en nodo con driver ajeno (ej. p=3 0x8017C2E8)");
    ck(!BtNodeVerify_CanProbeColdEp0(false, true, 2u, 1u, false),
       "BT-COLD jamas abre EP0 en padre compuesto con algun hijo reclamado");
    ck(!BtNodeVerify_CanProbeColdEp0(false, true, 0u, 0u, false),
       "BT-COLD jamas abre EP0 en padre compuesto sin hijos validos");
    ck(!BtNodeVerify_CanProbeColdEp0(true, false, 0u, 0u, true),
       "BT-COLD jamas abre EP0 en dispositivo ya gestionado por AnyLink");

    // Asentamiento ampliado en ciclos >= 2 (warm reboot / re-enumeracion):
    ck(BtRecover_PostAddExtraSettleMs(0u) == BT_RECOVER_BASE_SETTLE_MS &&
       BtRecover_PostAddExtraSettleMs(1u) == BT_RECOVER_BASE_SETTLE_MS,
       "ciclos 0-1 usan asentamiento base de 800 ms");
    ck(BtRecover_PostAddExtraSettleMs(2u) == BT_RECOVER_LATE_CYCLE_SETTLE_MS &&
       BtRecover_PostAddExtraSettleMs(3u) == BT_RECOVER_LATE_CYCLE_SETTLE_MS,
       "ciclos >= 2 amplian asentamiento a 1200 ms");

    // Politica Realtek drop_fw (0xFC66) tras warm reboot (1 sola vez, solo Realtek):
    ck(BtRecover_ShouldTryRealtekDropFw(true, true, false),
       "Realtek tras SET_CONFIGURATION(0->1) intenta 0xFC66 una vez");
    ck(!BtRecover_ShouldTryRealtekDropFw(true, false, false),
       "Realtek no intenta 0xFC66 antes de SET_CONFIGURATION(0->1)");
    ck(!BtRecover_ShouldTryRealtekDropFw(true, true, true),
       "Realtek no repite 0xFC66 mas de una vez por pasada");
    ck(!BtRecover_ShouldTryRealtekDropFw(false, true, false),
       "dongles no-Realtek (CSR/Broadcom) jamas envian 0xFC66");
}

static void TestGuideSubmenuRetryAndBtColdUnrecAndBleDuty() {
    // 1) Reintento de submenus del Panel Guia (ERROR_ACCESS_DENIED 0x5 / ERROR_BUSY 0xAA):
    ck(GUIDE_PANEL_RESUME_DELAY_MS == 260u &&
       GUIDE_PANEL_DIALOG_RETRY_DELAY_MS == 100u &&
       GUIDE_PANEL_DIALOG_MAX_RETRIES == 16u,
       "constantes de asentamiento y reintento del Panel Guia");
    ck(GuidePanelDialogRetryPolicy::IsTransientOpenError(0x00000005u) &&
       GuidePanelDialogRetryPolicy::IsTransientOpenError(0x80070005u) &&
       GuidePanelDialogRetryPolicy::IsTransientOpenError(0x000000AAu) &&
       GuidePanelDialogRetryPolicy::IsTransientOpenError(0x800700AAu),
       "detecta errores transitorios 0x5 / 0xAA al encadenar XamShowMessageBoxUI");
    ck(!GuidePanelDialogRetryPolicy::IsTransientOpenError(0x00000000u) &&
       !GuidePanelDialogRetryPolicy::IsTransientOpenError(0x0000065Bu) &&
       !GuidePanelDialogRetryPolicy::IsTransientOpenError(0x80004005u),
       "errores no transitorios no disparan reintento ciego");
    ck(GuidePanelDialogRetryPolicy::ShouldRetryOpen(0x00000005u, 0u, false, true) &&
       GuidePanelDialogRetryPolicy::ShouldRetryOpen(0x80070005u, 15u, false, true),
       "reintenta subpanel hasta 16 veces en ERROR_ACCESS_DENIED");
    ck(!GuidePanelDialogRetryPolicy::ShouldRetryOpen(0x00000005u, 16u, false, true) &&
       !GuidePanelDialogRetryPolicy::ShouldRetryOpen(0x00000005u, 0u, true, true) &&
       !GuidePanelDialogRetryPolicy::ShouldRetryOpen(0x00000005u, 0u, false, false) &&
       !GuidePanelDialogRetryPolicy::ShouldRetryOpen(0x0000065Bu, 0u, false, true),
       "detiene reintentos al llegar al tope, en shutdown, deshabilitado o error fatal");
    ck(GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(-1) &&
       !GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(0) &&
       !GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(1) &&
       !GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(-5),
       "pulsar B (-1) en subpanel regresa al panel principal de AnyLink");

    // 2) Politica BT-COLD: preferir UsbdReportDeviceConnect en UnrecognizedPort (0 resets):
    ck(BtColdReenumPolicy::ChooseColdReenumOp(true, true, false, true) == BT_COLD_OP_REPORT_CONNECT,
       "BT-COLD elige ReportDeviceConnect (sin reset) si el puerto esta en UnrecognizedPort");
    ck(BtColdReenumPolicy::ChooseColdReenumOp(true, true, true, true) == BT_COLD_OP_RESET_DEVICE,
       "BT-COLD cae a UsbdResetDevice solo si ReportDeviceConnect ya se probo para ese puerto");
    ck(BtColdReenumPolicy::ChooseColdReenumOp(false, true, false, true) == BT_COLD_OP_RESET_DEVICE &&
       BtColdReenumPolicy::ChooseColdReenumOp(true, false, false, true) == BT_COLD_OP_RESET_DEVICE,
       "BT-COLD cae a UsbdResetDevice si no esta en UnrecognizedPort o kernel != 17559");
    ck(BtColdReenumPolicy::ChooseColdReenumOp(true, true, true, false) == BT_COLD_OP_NONE &&
       BtColdReenumPolicy::ChooseColdReenumOp(false, false, false, false) == BT_COLD_OP_NONE,
       "BT-COLD es fail-closed (NONE) cuando no hay operacion segura disponible");
    ck(BtColdReenumPolicy::ShouldSkipEp0ProbeOnUnrecognized(true, true, true),
       "BT-COLD omite sondeo EP0 redundante en dongle BT estandar/allowlist listado en UnrecognizedPort");
    ck(!BtColdReenumPolicy::ShouldSkipEp0ProbeOnUnrecognized(false, true, true) &&
       !BtColdReenumPolicy::ShouldSkipEp0ProbeOnUnrecognized(true, false, true) &&
       !BtColdReenumPolicy::ShouldSkipEp0ProbeOnUnrecognized(true, true, false),
       "BT-COLD no omite EP0 fuera de UnrecognizedPort o sin descriptor/clase BT validos");
    // #73: tabla con mask=0x10 en c=3; p=0 contesta (045E:02A9) y p=4 no.
    {
        BtColdUnknownPorts unk = { { 0u, 0u, 0u, 0u } };
        ck(!unk.ShouldReoffer(3u, 0, 0u, false, true) && unk.ShouldReoffer(3u, 0, 4u, true, false),
           "#73: solo se reoferta el puerto aparcado que no contesta");
        ck(!unk.ShouldReoffer(3u, 0, 4u, true, true) && !unk.ShouldReoffer(3u, 0, 4u, false, false),
           "#73: ni el que contesta por EP0 ni el que no esta en la tabla");
        unk.MarkTried(3u, 0, 4u);
        ck(!unk.ShouldReoffer(3u, 0, 4u, true, false), "#73: una sola vez por puerto");
        ck(unk.ShouldReoffer(2u, 0, 4u, true, false) && unk.ShouldReoffer(3u, 1, 4u, true, false) &&
           unk.ShouldReoffer(3u, 0, 5u, true, false), "#73: los demas puertos siguen pendientes");
        unk.MarkTried(3u, 3, 7u);
        ck(!unk.ShouldReoffer(3u, 3, 7u, true, false) && !unk.ShouldReoffer(4u, 0, 0u, true, false) &&
           !unk.ShouldReoffer(0u, 4, 0u, true, false) && !unk.ShouldReoffer(0u, 0, 8u, true, false), "#73: limites");
    }

    ck(BtNodeVerify_IsParkedUnclaimed(true, true, true, 0u) && !BtNodeVerify_IsParkedUnclaimed(false, true, true, 0u) &&
       !BtNodeVerify_IsParkedUnclaimed(true, false, true, 0u) && !BtNodeVerify_IsParkedUnclaimed(true, true, false, 0u) &&
       !BtNodeVerify_IsParkedUnclaimed(true, true, true, 1u),
       "USB-COLD: aparcado sin interfaces ni driver propio cuenta como libre");
    // El bit del puerto sigue puesto despues de que un driver reclame el aparato.
    ck(BtNodeVerify_ColdPortAction(true, false, false, false, true) == BT_COLD_PORT_SKIP &&
       BtNodeVerify_ColdPortAction(false, false, false, false, true) == BT_COLD_PORT_SKIP,
       "USB-COLD: un aparato con driver no se vuelve a ofrecer aunque su puerto siga aparcado");
    ck(BtNodeVerify_ColdPortAction(true, false, true, false, false) == BT_COLD_PORT_REPORT &&
       BtNodeVerify_ColdPortAction(true, false, true, true, true) != BT_COLD_PORT_REPORT,
       "USB-COLD: aparcado y libre se ofrece una sola vez");
    ck(BtNodeVerify_ColdPortAction(false, false, true, false, true) == BT_COLD_PORT_RESET &&
       BtNodeVerify_ColdPortAction(false, false, true, false, false) == BT_COLD_PORT_SKIP,
       "USB-COLD: sin aparcar, solo se reinicia lo que AnyLink maneja");
    ck(BtNodeVerify_ColdPortAction(true, true, false, false, false) == BT_COLD_PORT_DESCEND &&
       BtNodeVerify_ColdPortAction(false, true, true, false, false) == BT_COLD_PORT_DESCEND,
       "USB-COLD: en los hubs se miran sus puertos");

    // 3) Ciclo de trabajo BLE en reposo (4 s ON / 5 s OFF):
    ck(BT_BLE_IDLE_SCAN_WINDOW_MS == 4000u, "ventana BLE en reposo es de 4000 ms");
    ck(!BtScanPolicy::ShouldStopIdleBleScan(false, 10000u) &&
       !BtScanPolicy::ShouldStopIdleBleScan(true, 3999u),
       "BLE scan no se detiene si no esta activo o antes de 4000 ms");
    ck(BtScanPolicy::ShouldStopIdleBleScan(true, 4000u) &&
       BtScanPolicy::ShouldStopIdleBleScan(true, 6500u),
       "BLE scan en reposo pausa al cumplir 4000 ms para no saturar chips Realtek");
}

static void TestAudioDriftPolicy() {
    const uint32_t soft = AudioDriftPolicy::SoftMark(2048u); // calidad
    const uint32_t hard = 6144u;
    ck(soft == 3072u, "marca suave = objetivo + 1024 tramas");
    ck(AudioDriftPolicy::BaseStepQ16(48000) == AUDIO_DRIFT_Q16_ONE &&
       AudioDriftPolicy::BaseStepQ16(44100) == AUDIO_DRIFT_Q16_48_TO_44 &&
       AudioDriftPolicy::BaseStepQ16(32000) == AUDIO_DRIFT_Q16_48_TO_32,
       "pasos base Q16 exactos para 48/44.1/32 kHz");
    ck(AudioDriftPolicy::DriftStepQ16(48000, 2000u, soft, hard) == AUDIO_DRIFT_Q16_ONE &&
       AudioDriftPolicy::DriftStepQ16(48000, soft, soft, hard) == AUDIO_DRIFT_Q16_ONE,
       "sin deriva el paso es exactamente 1.0 (copia bit-exacta)");
    ck(AudioDriftPolicy::DriftStepQ16(48000, soft + 1u, soft, hard) ==
           AUDIO_DRIFT_Q16_ONE + AUDIO_DRIFT_MIN_DELTA_Q16,
       "exceso minimo activa micro-remuestreo minimo (+0.024%)");
    ck(AudioDriftPolicy::DriftStepQ16(48000, hard, soft, hard) ==
           AUDIO_DRIFT_Q16_ONE + AUDIO_DRIFT_MAX_DELTA_Q16,
       "nunca supera +0.586% (< 10 cents, inaudible)");
    ck(AudioDriftPolicy::DriftStepQ16(48000, hard + 1u, soft, hard) == AUDIO_DRIFT_Q16_ONE,
       "sobre la marca alta lo resuelve el recorte por bloques");

    // Simulacion real de 60 s con deriva sostenida (+4.5 tramas/paquete ~= +240 tramas/s)
    // usando el remuestreador Q16 real: 0 recortes por bloques y onda 440 Hz 100% continua
    // (sin saltos periodicos a 53.6 Hz).
    uint32_t ring = 2048u;
    uint32_t bulk = 0u;
    uint32_t phase = AUDIO_DRIFT_Q16_ONE;
    short prevL = 0, prevR = 0;
    short inBuf[2048];
    short outBuf[2048];
    double srcIdx = 0.0;
    const double omega = 2.0 * 3.14159265358979323846 * 440.0 / 48000.0;
    // Maximo salto teorico muestra-a-muestra de seno 440 Hz ampl 20000 a paso 1.006:
    // 20000 * omega * 1.01 ~= 1164. Un salto crudo de 4 muestras saltaria ~4600+.
    int maxJump = 0;
    bool havePrevOut = false;
    short lastOutL = 0;
    for (int pkt = 0; pkt < 60 * 53; ++pkt) {
        const uint32_t step = AudioDriftPolicy::DriftStepQ16(48000, ring, soft, hard);
        const int needIn = AudioDriftPolicy::InputFramesNeeded(896, phase, step);
        ck(needIn >= 896 && needIn <= 910, "InputFramesNeeded acotado para 896 tramas");
        for (int i = 0; i < needIn; ++i) {
            const short s = static_cast<short>(20000.0 * sin(srcIdx * omega));
            inBuf[i * 2] = s;
            inBuf[i * 2 + 1] = s;
            srcIdx += 1.0;
        }
        const int got = AudioDriftPolicy::ResampleLinearQ16(
            inBuf, needIn, outBuf, 896, step, phase, prevL, prevR);
        if (got != 896) {
            ck(false, "ResampleLinearQ16 produce exactamente 896 tramas");
            break;
        }
        for (int i = 0; i < got; ++i) {
            if (havePrevOut) {
                int diff = static_cast<int>(outBuf[i * 2]) - static_cast<int>(lastOutL);
                if (diff < 0) diff = -diff;
                if (diff > maxJump) maxJump = diff;
            }
            lastOutL = outBuf[i * 2];
            havePrevOut = true;
        }
        // Simulacion de llegada de 900 tramas del reloj MEC por cada paquete de 896 tramas (+214 tramas/s)
        ring += 900u;
        ring = (ring > static_cast<uint32_t>(needIn)) ? (ring - static_cast<uint32_t>(needIn)) : 0u;
        if (ring > hard) { bulk++; ring = 2048u; }
    }
    ck(bulk == 0u && ring <= hard, "deriva sostenida (+214 tramas/s) no provoca recortes por bloques");
    ck(maxJump < 1300, "onda 440 Hz remuestreada sin saltos de fase ni zumbido periodico a 53 Hz");

    ck(AudioDriftPolicy::ShouldPrebuffer(0u, AUDIO_PREBUF_TARGET_FRAMES, 0u, AUDIO_PREBUF_MAX_WAIT_MS) &&
       AudioDriftPolicy::ShouldPrebuffer(512u, AUDIO_PREBUF_TARGET_FRAMES, 100u, AUDIO_PREBUF_MAX_WAIT_MS),
       "pre-buffer A2DP espera mientras el anillo esta por debajo de 1024 tramas dentro del limite");
    ck(!AudioDriftPolicy::ShouldPrebuffer(AUDIO_PREBUF_TARGET_FRAMES, AUDIO_PREBUF_TARGET_FRAMES, 20u, AUDIO_PREBUF_MAX_WAIT_MS) &&
       !AudioDriftPolicy::ShouldPrebuffer(0u, AUDIO_PREBUF_TARGET_FRAMES, AUDIO_PREBUF_MAX_WAIT_MS, AUDIO_PREBUF_MAX_WAIT_MS),
       "pre-buffer A2DP termina al alcanzar 1024 tramas o vencer 250 ms");
}

static void TestGuideVolumeBarPolicy() {
    ck(GuideVolumeBarPolicy::ApplyDelta(0u, -5) == 0u, "volumen minimo acotado en 0");
    ck(GuideVolumeBarPolicy::ApplyDelta(98u, 5) == 100u, "volumen maximo acotado en 100");
    ck(GuideVolumeBarPolicy::ApplyDelta(50u, -5) == 45u &&
       GuideVolumeBarPolicy::ApplyDelta(50u, 10) == 60u, "pasos +-5 y +-10 exactos");
    ck(GuideVolumeBarPolicy::KeyCodeToDelta(0x5812u) == -5 &&
       GuideVolumeBarPolicy::KeyCodeToDelta(0x5823u) == -5 &&
       GuideVolumeBarPolicy::KeyCodeToDelta(0x5813u) == 5 &&
       GuideVolumeBarPolicy::KeyCodeToDelta(0x5822u) == 5 &&
       GuideVolumeBarPolicy::KeyCodeToDelta(0x5805u) == -10 &&
       GuideVolumeBarPolicy::KeyCodeToDelta(0x5804u) == 10 &&
       GuideVolumeBarPolicy::KeyCodeToDelta(0x5800u) == 0,
       "mapeo VK_PAD izquierda/derecha/LB/RB correcto");

    wchar_t bar[32];
    GuideVolumeBarPolicy::FormatBar(0u, bar, 32u);
    ck(wcscmp(bar, L"[|-------------------]") == 0, "barra visual 0%");
    GuideVolumeBarPolicy::FormatBar(50u, bar, 32u);
    ck(wcscmp(bar, L"[==========|---------]") == 0, "barra visual 50%");
    GuideVolumeBarPolicy::FormatBar(80u, bar, 32u);
    ck(wcscmp(bar, L"[================|---]") == 0, "barra visual 80%");
    GuideVolumeBarPolicy::FormatBar(100u, bar, 32u);
    ck(wcscmp(bar, L"[====================]") == 0, "barra visual 100%");
}

int main() {
    TestAclReassemblerZeroPadding();
    TestEvtReassemblerPadding();
    TestHidIpegaHybrid();
    TestScanPolicy();
    TestBtNodeVerifyClassE0();
    TestInquiryAntiLoop();
    TestUsbdStaleRemoveAndGeneration();
    TestReenumAddDeviceDpcDeferNoDeadlock();
    TestRecoverCyclesPersistentHardCap();
    TestBtNotifyPolicy();
    TestGuidePanelOpenPolicy();
    TestXwMicrosoftOnlyFilter();
    TestDirectAttachBulkOutAttachGen();
    TestBtRecoverResetRelocation();
    TestSharedMecIndependentCursors();
    TestA2dpTransitionAndDuplicateGuard();
    TestA2dpDelayAndBitpool();
    TestColdEp0OwnershipAndWarmRebootPolicy();
    TestGuideSubmenuRetryAndBtColdUnrecAndBleDuty();
    TestAudioDriftPolicy();
    TestGuideVolumeBarPolicy();
    printf("checks=%d fails=%d\n", checks, fails);
    return fails ? 1 : 0;
}
