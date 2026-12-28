// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>

enum AnyLinkFirmwareState {
    ANYLINK_FIRMWARE_IDLE = 0,
    ANYLINK_FIRMWARE_CHECKING = 1,
    ANYLINK_FIRMWARE_DOWNLOADING = 2,
    ANYLINK_FIRMWARE_VERIFYING = 3,
    ANYLINK_FIRMWARE_INSTALLING = 4,
    ANYLINK_FIRMWARE_DONE_REBOOT = 5,
    ANYLINK_FIRMWARE_ERROR = 6
};

struct AnyLinkFirmwareSnapshot {
    unsigned long state;
    unsigned long progress;
    unsigned long fileCount;
    char versionText[32];
    char firmwareDir[260];
    char message[320];
};

void AnyLinkFirmware_Init();
void AnyLinkFirmware_GetSnapshot(AnyLinkFirmwareSnapshot& out);
bool AnyLinkFirmware_IsBusy();
// pluginPath es la ruta del plugin activo (puede ser NULL). Si es valida se usa
// su unidad para localizar Apps\AnyLink 360\firmware; si no, se deriva de la
// ruta del Manager.
bool AnyLinkFirmware_Start(const char* pluginPath);
// Resuelve la ruta exacta de firmware y cuenta los archivos canonicos en disco.
bool AnyLinkFirmware_VerifyLocal(const char* pluginPath, char* outFirmwareDir, size_t dirCap,
                                 char* outAppsDir, size_t appsCap,
                                 unsigned long* outFileCount, bool* outHasRtl8761bu);
