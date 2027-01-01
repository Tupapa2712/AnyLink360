// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Fase 2: nucleo modular de transporte USB-HCI.
// Sin dependencias de USBD/XDK: se puede revisar y probar por separado.
// Incluye allowlist de adaptadores, parser de configuration descriptor,
// validacion de interfaces/endpoints, reensamblado ACL/eventos y timeouts.
// ---------------------------------------------------------------------------

static const int HCI_USB_MAX_ACL_PACKET_BYTES = 1024 + 4; // payload ACL + cabecera HCI
static const int HCI_USB_MAX_CFG_DESC_BYTES   = 512;
static const int HCI_USB_EVT_ACCUM_BYTES      = 300;

enum HciUsbMatchSource {
    HCI_USB_MATCH_NONE      = 0,
    HCI_USB_MATCH_CLASS     = 1,
    HCI_USB_MATCH_ALLOWLIST = 2
};

enum HciUsbEndpointType {
    HCI_USB_EP_CONTROL     = 0,
    HCI_USB_EP_BULK        = 2,
    HCI_USB_EP_INTERRUPT   = 3
};

struct HciUsbIfInfo {
    u8  valid;
    u8  interfaceNumber;
    u8  alternateSetting;
    u8  interfaceClass;
    u8  interfaceSubClass;
    u8  interfaceProtocol;
    u8  matchedBy;          // HciUsbMatchSource
    u8  hasIntrIn;
    u8  hasBulkIn;
    u8  hasBulkOut;
    u8  intrInAddr;
    u8  intrInInterval;
    u16 intrInMaxPkt;
    u8  bulkInAddr;
    u16 bulkInMaxPkt;
    u8  bulkOutAddr;
    u16 bulkOutMaxPkt;
};

struct HciUsbAclReassembler {
    u8  buf[HCI_USB_MAX_ACL_PACKET_BYTES];
    u16 len;
    u32 skipBytes;
    u32 packets;
    u32 droppedOversize;
    u32 droppedBad;
    u32 resets;
};

struct HciUsbEvtReassembler {
    u8  buf[HCI_USB_EVT_ACCUM_BYTES];
    u16 len;
    u32 droppedBad;
};

typedef void (*HciUsbAclEmitFn)(void* ctx, const u8* packet, u16 len);
typedef void (*HciUsbEvtEmitFn)(void* ctx, const u8* evt, u16 len);

struct HciAclBufferSize {
    u16 len;
    u16 count;
};

enum HciLeAclMode {
    HCI_LE_ACL_UNAVAILABLE = 0,
    HCI_LE_ACL_SHARED,
    HCI_LE_ACL_DEDICATED
};

struct HciLeAclProbe {
    HciLeAclMode mode;
    HciAclBufferSize reported;
    bool read;
    const char* error;
    int status;
};

typedef bool (*HciUsbCommandWaitFn)(u16 opcode, const u8* params, u8 paramLen,
                                    u8* evt, u16 cap, u16* len, unsigned int timeoutMs);
HciLeAclProbe HciUsb_ProbeLeAclBuffers(u8 hciVersion, u32 quirks,
                                      HciAclBufferSize classic, HciUsbCommandWaitFn send);

// True si VID/PID esta en la allowlist de dongles (tabla conocida + extra).
void HciUsb_InitIfInfo(HciUsbIfInfo* info);
bool HciUsb_IsAllowlistedAdapter(u16 vid, u16 pid);
// Quirks extra de allowlist (se combinan con el perfil de bt_chipset_db).
u32  HciUsb_AllowlistQuirks(u16 vid, u16 pid);

// Exclusiones obligatorias: 0x045E (salvo allowMicrosoftHidOrXid), Mass
// Storage 0x08, hubs 0x09, HID 0x03 y Audio 0x01 nunca se reclaman como HCI.
bool HciUsb_IsExcludedInterface(u16 vid, u16 pid, u8 devClass, u8 devSub, u8 devProto,
                                u8 ifClass, u8 ifSub, u8 ifProto,
                                bool allowMicrosoftHidOrXid);

// Match de una interfaz HCI: clase estandar E0/01/01 o allowlist VID/PID.
bool HciUsb_MatchesInterface(u16 vid, u16 pid, u8 ifClass, u8 ifSub, u8 ifProto,
                             u8 altSetting, u8* outSource);

// Parser del configuration descriptor completo. wantIf = 0xFF busca cualquier
// interfaz; wantAlt = 0xFF prefiere la alt que mejor encaje. Valida endpoints.
bool HciUsb_ParseConfigDescriptor(const u8* cfg, u16 len, u16 vid, u16 pid,
                                  u8 wantIf, u8 wantAlt, HciUsbIfInfo* out);
// Verificacion extra para allowlist: Interrupt IN + Bulk IN + Bulk OUT.
bool HciUsb_ValidateAllowlistInterface(const HciUsbIfInfo& info, u16 vid, u16 pid);

// Timeout configurable por opcode/quirk (overrideMs > 0 tiene prioridad salvo
// comandos de firmware/reset que conservan su margen minimo).
u32 HciUsb_CommandTimeoutMs(u16 opcode, u32 quirks, u32 overrideMs);

void HciUsb_AclReasmReset(HciUsbAclReassembler* r);
void HciUsb_AclReasmFeed(HciUsbAclReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbAclEmitFn emit, void* ctx);

void HciUsb_EvtReasmReset(HciUsbEvtReassembler* r);
void HciUsb_EvtReasmFeed(HciUsbEvtReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbEvtEmitFn emit, void* ctx);
