// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Estado "FALTA FIRMWARE" del adaptador Bluetooth (#48). Logica pura.
#include <stdio.h>
#include <string.h>

static const unsigned char kBtDiagFwMissing = 3u; // AnyLinkIpcStatus::btDiagFirmwareState

static inline bool ManagerBt_FirmwareMissing(bool diagValid, bool hciReady,
                                             unsigned char fwState, const char* statusText) {
    if (!diagValid || hciReady) return false;
    if (fwState == kBtDiagFwMissing) return true;
    return statusText && strncmp(statusText, "FIRMWARE MISSING", 16) == 0;
}

// "<texto>: <archivo>". Sin nombre conocido se deja solo el texto.
static inline void ManagerBt_FormatFirmwareMissing(const char* label, const char* file,
                                                   char* out, size_t cap) {
    if (!out || cap == 0u) return;
    if (file && file[0] != '\0') {
        _snprintf(out, cap, "%s: %s", label, file);
    } else {
        _snprintf(out, cap, "%s", label);
    }
    out[cap - 1u] = '\0';
}

// AIC8800D80 en modo ROM (src/usb_bt_driver.cpp, ServiceAicBootStatus): no hay
// adaptador Bluetooth acoplado y su firmware lo copia el usuario a mano.
enum BtAicFwState { BT_AIC_FW_NONE = 0, BT_AIC_FW_MISSING, BT_AIC_FW_CORRUPT, BT_AIC_FW_FAILED };

static inline BtAicFwState ManagerBt_AicFirmware(bool diagValid, bool dongleConnected,
                                                 const char* family, const char* statusText) {
    if (!diagValid || dongleConnected || !family || !statusText) return BT_AIC_FW_NONE;
    if (strcmp(family, "AIC8800D80 ROM") != 0) return BT_AIC_FW_NONE;
    if (strncmp(statusText, "FIRMWARE MISSING", 16) == 0) return BT_AIC_FW_MISSING;
    if (strncmp(statusText, "FIRMWARE CORRUPT", 16) == 0) return BT_AIC_FW_CORRUPT;
    if (strncmp(statusText, "FIRMWARE FAILED", 15) == 0) return BT_AIC_FW_FAILED;
    return BT_AIC_FW_NONE;
}

// "<texto con las carpetas> (<archivo>)": si no cabe, se corta el archivo.
static inline void ManagerBt_FormatAicFirmware(const char* label, const char* file,
                                               char* out, size_t cap) {
    if (!out || cap == 0u) return;
    if (file && file[0] != '\0') _snprintf(out, cap, "%s (%s)", label, file);
    else _snprintf(out, cap, "%s", label);
    out[cap - 1u] = '\0';
}
