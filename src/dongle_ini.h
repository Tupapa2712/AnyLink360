// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// Perfil externo de respaldo Apps\AnyLink 360\dongle.ini (leido por ruta NT).
// Nunca puede saltarse las exclusiones de seguridad: VID 0x045E y clase 0x08
// se rechazan siempre en el parseo y en usb_hci_core.

static const int kDongleIniMaxProfiles = 16;

struct DongleIniProfile {
    bool   valid;
    u16    vid;
    u16    pid;
    u8     interfaceNumber;   // 0xFF = no especificada
    u8     altSetting;        // 0xFF = no especificado
    char   family[24];
    char   firmware[64];
    char   config[64];
    u32    quirks;
    u16    initDelayMs;
    u16    aclMtuOverride;
};

void DongleIni_ResetCache();
bool DongleIni_Reload(const char* appsDir);
bool DongleIni_IsKnownCached(u16 vid, u16 pid);
bool DongleIni_FindCached(u16 vid, u16 pid, DongleIniProfile* out);
int  DongleIni_Count();
const DongleIniProfile* DongleIni_GetCached(int index);
