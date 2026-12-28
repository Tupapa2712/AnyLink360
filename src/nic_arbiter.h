// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Arbitro de los diez puntos de entrada de red del kernel (docs/wifi/NET_BRIDGE.md).
//
//   Modo directo (por defecto): no instala nada. USB Ethernet pone sus ganchos
//   como siempre y tiene siempre el turno.
//   Modo compartido (wifi=1): instala un solo gancho por punto y llama por orden
//   al Wi-Fi, a USB Ethernet si se apunto y al kernel.
//
// No depende de src/usb_enet* ni de src/wifi/.

#include "nic_turn.h"
#include "xbox_hooks.h"

// Lo que el Wi-Fi atiende. Solo actua si tiene el turno; si no, deja pasar.
// Puede llamarse en DISPATCH_LEVEL y desde cualquier hilo.
struct NicWifiOps {
    void (*attachBegin)();
    void (*attachEnd)(void* client, u32 interfaces);    // client puede ser NULL
    void (*detachBegin)(void* client);                  // vuelve cuando ya nadie lo usa
    void (*detachEnd)();
    bool (*xmit)(void* client, const u8* frame, u32 len, void* cookie);     // true: atendido
    void (*unicast)(const u8* mac, int index);
    void (*group)(const u8* mac, bool add);
    bool (*link)(u32* interfaces, u32* bits);           // true: bits es la respuesta
    void (*stats)(u32 interfaces, void* counters);      // suma a lo que ya haya
    bool (*getOpt)(void* client, u32 option, u8* value, u32* len, LONG* status);
};

// Una vez, antes de arrancar USB Ethernet y el Wi-Fi.
void NicArbiter_Configure(bool shared);
bool NicArbiter_IsShared();

// --- Turno
bool NicArbiter_MayRun(NicOwner who);
bool NicArbiter_Acquire(NicOwner who);
void NicArbiter_Release(NicOwner who);
void NicArbiter_SetWanted(NicOwner who);
NicOwner NicArbiter_Holder();
// Enlace de USB Ethernet, contado desde fuera (main.cpp).
void NicArbiter_ReportUsbCable(bool up);
bool NicArbiter_UsbCableUp();

// --- Ganchos, en PASSIVE_LEVEL. En modo directo, HookPoint es
// InstallChainedTrampoline; en compartido apunta el detour y deja en el registro
// la direccion del original.
bool NicArbiter_HookPoint(void* target, void* detour, void* stub, u32 stubWords,
                          TrampolineHookRecord& record);
bool NicArbiter_UnhookPoint(void* target);      // true: resuelto aqui, no hay nada que restaurar
void* NicArbiter_EntryDetour(void* target, void* detour);   // a donde debe saltar ese punto

// --- Lado del Wi-Fi (solo modo compartido)
bool NicArbiter_StartWifi(const NicWifiOps* ops);
bool NicArbiter_HooksIntact();
u32  NicArbiter_ConsoleLink(u32 interfaces);    // enlace propio de la consola

void NicArbiter_Shutdown();
