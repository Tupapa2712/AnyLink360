// SPDX-License-Identifier: GPL-3.0-or-later
// Bluetooth del AIC8800D80 (Wi-Fi W2).
//
// Procedencia: codigo propio; que el Bluetooth ya arrancado es HCI estandar y
// no necesita otra descarga se sabe por aic_btusb de
// https://github.com/radxa-pkg/aic8800 (AICSemi / Radxa). Licencia sin aclarar,
// ver docs/LICENCIAS_v6.md. Solo se compila con ANYLINK_WIFI_AIC=1.
//
// El firmware se carga antes, con el chip en modo ROM, por su interfaz de
// fabricante: src/wifi/aic8800/. Aqui estan la carpeta de donde sale y el
// modulo de chipset para cuando ya habla HCI.
#if ANYLINK_WIFI_AIC

#include "bt_chipset.h"
#include "logger.h"
#include "wifi/aic8800/aic_usb_boot.h"

#include <stdio.h>
#include <string.h>

// Usb: es la primera unidad (Mass0). El propio adaptador, mientras estuvo en
// modo almacenamiento, puede haberse quedado ese numero: se miran las demas.
const char* const kAicFwDirs[] = {
    "Usb:\\AnyLink\\firmware\\aic8800",
    "Usb1:\\AnyLink\\firmware\\aic8800",
    "Usb2:\\AnyLink\\firmware\\aic8800",
    "Usb3:\\AnyLink\\firmware\\aic8800",
    "Hdd:\\AnyLink\\firmware\\aic8800",
    // Donde dejan el firmware el Manager y el instalador, con el resto. Van detras:
    // las carpetas puestas a mano mandan.
    "Usb:\\Apps\\AnyLink 360\\firmware",
    "Usb1:\\Apps\\AnyLink 360\\firmware",
    "Usb2:\\Apps\\AnyLink 360\\firmware",
    "Usb3:\\Apps\\AnyLink 360\\firmware",
    "Hdd:\\Apps\\AnyLink 360\\firmware"
};
const int kAicFwDirCount = static_cast<int>(sizeof(kAicFwDirs) / sizeof(kAicFwDirs[0]));

static char g_loadedFile[48];
static volatile bool g_loaded = false;

static bool Exists(const char* dir, const char* name) {
    char path[320];
    _snprintf(path, sizeof(path) - 1u, "%s\\%s", dir, name);
    path[sizeof(path) - 1u] = '\0';
    FwFile f;
    if (!FwStore_Open(path, &f)) return false;
    FwStore_Close(&f);
    return true;
}

int AicFw_PickFolder(const char* const* dirs, int count, u32 chipWord, AicFolder* out) {
    int best = 0;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < count && best < AIC_FOLDER_COMPLETE; ++i) {
        int n = 0;
        if (Exists(dirs[i], Aic_TableFileFor(chipWord))) ++n;
        if (Exists(dirs[i], AIC_FW_ADID)) ++n;
        if (Exists(dirs[i], Aic_PatchFileFor(chipWord))) ++n;
        if (Exists(dirs[i], Aic_MainFileFor(chipWord))) ++n;
        if (n <= best) continue;
        best = n;
        _snprintf(out->dir, sizeof(out->dir) - 1u, "%s", dirs[i]);
    }
    return best;
}

static void FolderClose(void* user) {
    FwStore_Close(&static_cast<AicFolder*>(user)->file);
}

static bool FolderOpen(void* user, const char* name, u32* size) {
    AicFolder* f = static_cast<AicFolder*>(user);
    FolderClose(user);
    char path[320];
    _snprintf(path, sizeof(path) - 1u, "%s\\%s", f->dir, name);
    path[sizeof(path) - 1u] = '\0';
    if (!FwStore_Open(path, &f->file)) return false;
    if (size) *size = f->file.size;
    return true;
}

static u32 FolderRead(void* user, u32 offset, u8* dst, u32 len) {
    return static_cast<u32>(FwStore_ReadAt(&static_cast<AicFolder*>(user)->file, offset, dst, len));
}

void AicFw_BindFiles(AicFolder* folder, AicFiles* out) {
    out->user = folder;
    out->open = FolderOpen;
    out->read = FolderRead;
    out->close = FolderClose;
}

void BtAic_NoteLoaded(const char* mainFile) {
    g_loaded = false;
    _snprintf(g_loadedFile, sizeof(g_loadedFile) - 1u, "%s", mainFile ? mainFile : "");
    g_loadedFile[sizeof(g_loadedFile) - 1u] = '\0';
    g_loaded = true;
}

// Solo las identidades del D80 en marcha. El resto de AICSemi (DC, D80N) carga
// parches por HCI y sigue con el modulo generico.
static bool AicMatch(const BtChipsetContext* ctx) {
    if (!ctx) return false;
    if (ctx->vendorId == 0xA69Cu) return ctx->productId == 0x8D81u || ctx->productId == 0x8D41u;
    return ctx->vendorId == 0x368Bu && ctx->productId == 0x8D81u;
}

static void AicQuirks(BtChipsetContext* ctx) {
    if (!ctx) return;
    ctx->familyId = BTCHIP_AIC;
    _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "AICSemi AIC8800D80");
    ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
    ctx->quirks |= BT_QUIRK_NO_SUSPEND;
}

static bool AicLoadFirmware(BtChipsetContext* ctx) {
    if (!ctx) return false;
    ctx->firmwareRequired = false;
    ctx->firmwareState = g_loaded ? BTC_FW_LOADED : BTC_FW_NOT_NEEDED;
    _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", g_loaded ? g_loadedFile : "");
    ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';
    _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "%s",
              g_loaded ? "Firmware cargado por USB antes de la pila HCI"
                       : "Firmware ya en marcha al conectarse");
    ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
    LogInfo("[BT-AIC] %04X:%04X: %s.", static_cast<unsigned>(ctx->vendorId),
            static_cast<unsigned>(ctx->productId), ctx->reason);
    return true;
}

static bool AicPostReset(BtChipsetContext* ctx) {
    if (!ctx) return false;
    return ctx->firmwareState == BTC_FW_LOADED ? BtChipset_VerifyPostReset(ctx) : true;
}

const BtChipsetOps kBtChipsetAic = { "aicsemi", AicMatch, AicQuirks, AicLoadFirmware, AicPostReset };

#endif // ANYLINK_WIFI_AIC
