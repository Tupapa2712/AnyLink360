#include "bt360_remap.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include <string.h>

/*
 * BT360 Persistent Controller Remapping Engine (100% static, ZERO CRT in hot path!)
 * - Up to 16 profiles persisted in /Hdd1/bt360_maps.bin (FILE_WRITE_THROUGH + FNV-1a checksum)
 * - Keyed by 6-byte BD_ADDR (Bluetooth) or {0xFE, 0xED, vidHi, vidLo, pidHi, pidLo} (USB)
 * - O(1) remap execution before XInputdReadState
 * - Interactive capture bypass mode via IPC
 */

#define BT_MAPS_MAGIC   0x4254334Du /* 'BT3M' */
#define BT_MAPS_VERSION 2u
#define BT_MAPS_PATH    "\\Device\\Harddisk0\\Partition1\\bt360_maps.bin"

#pragma pack(push, 1)
typedef struct _BT_MAPS_FILE {
    uint32_t            magic;
    uint32_t            version;
    uint32_t            count;
    uint32_t            checksum; /* FNV-1a over profiles[] */
    BT360_REMAP_PROFILE profiles[BT360_REMAP_MAX_PROFILES];
} BT_MAPS_FILE;
#pragma pack(pop)

static BT_MAPS_FILE  g_mapsFile;
static ULONG         g_remapLock = 0;
static volatile BOOL g_remapBypass = FALSE;

/* Lookup table mapping logical input index 0..13 -> XINPUT_GAMEPAD_* bitmask */
static const WORD g_inputToBtnMask[14] = {
    XINPUT_GAMEPAD_DPAD_UP,        /* 0  */
    XINPUT_GAMEPAD_DPAD_DOWN,      /* 1  */
    XINPUT_GAMEPAD_DPAD_LEFT,      /* 2  */
    XINPUT_GAMEPAD_DPAD_RIGHT,     /* 3  */
    XINPUT_GAMEPAD_START,          /* 4  */
    XINPUT_GAMEPAD_BACK,           /* 5  */
    XINPUT_GAMEPAD_LEFT_THUMB,     /* 6  */
    XINPUT_GAMEPAD_RIGHT_THUMB,    /* 7  */
    XINPUT_GAMEPAD_LEFT_SHOULDER,  /* 8  */
    XINPUT_GAMEPAD_RIGHT_SHOULDER, /* 9  */
    XINPUT_GAMEPAD_A,              /* 10 */
    XINPUT_GAMEPAD_B,              /* 11 */
    XINPUT_GAMEPAD_X,              /* 12 */
    XINPUT_GAMEPAD_Y               /* 13 */
};

static uint32_t fnv1a_32(const uint8_t* data, size_t len) {
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < len; i++) {
        h ^= (uint32_t)data[i];
        h *= 16777619u;
    }
    return h;
}

static BOOL id_is_zero(const uint8_t id[6]) {
    return (id[0] | id[1] | id[2] | id[3] | id[4] | id[5]) == 0u ? TRUE : FALSE;
}

static BOOL id_equal(const uint8_t a[6], const uint8_t b[6]) {
    return (a[0] == b[0] && a[1] == b[1] && a[2] == b[2] &&
            a[3] == b[3] && a[4] == b[4] && a[5] == b[5]) ? TRUE : FALSE;
}

VOID BtRemap_InitDefaultProfile(BT360_REMAP_PROFILE* prof, const uint8_t deviceId[6], uint8_t isUsb) {
    uint8_t i;
    if (prof == NULL) return;
    memset(prof, 0, sizeof(*prof));
    prof->inUse = 1u;
    prof->isUsb = isUsb;
    if (deviceId != NULL) {
        memcpy(prof->deviceId, deviceId, 6u);
    }
    for (i = 0; i < BT360_REMAP_INPUT_COUNT; i++) {
        prof->btnMap[i] = i;
    }
    prof->deadzonePct = 0u;
    prof->flags       = 0u;
}

static VOID save_maps_to_disk(VOID) {
    BT_MAPS_FILE      snapshot;
    KIRQL             oldIrql;
    ANSI_STRING       as;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK   iosb;
    HANDLE            hFile = NULL;
    NTSTATUS          st;
    ULONG             i;
    uint32_t          usedCount = 0;

    oldIrql = KfAcquireSpinLock(&g_remapLock);
    for (i = 0; i < BT360_REMAP_MAX_PROFILES; i++) {
        if (g_mapsFile.profiles[i].inUse) {
            usedCount++;
        }
    }
    g_mapsFile.magic    = BT_MAPS_MAGIC;
    g_mapsFile.version  = BT_MAPS_VERSION;
    g_mapsFile.count    = usedCount;
    g_mapsFile.checksum = fnv1a_32((const uint8_t*)g_mapsFile.profiles, sizeof(g_mapsFile.profiles));
    snapshot = g_mapsFile;
    KfReleaseSpinLock(&g_remapLock, oldIrql);

    RtlInitAnsiString(&as, BT_MAPS_PATH);
    oa.RootDirectory = NULL;
    oa.ObjectName    = &as;
    oa.Attributes    = OBJ_CASE_INSENSITIVE;

    st = NtCreateFile(
        &hFile,
        GENERIC_WRITE | SYNCHRONIZE,
        &oa,
        &iosb,
        NULL,
        FILE_ATTRIBUTE_NORMAL,
        FILE_SHARE_READ,
        FILE_OVERWRITE_IF,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE | FILE_WRITE_THROUGH
    );
    if (!NT_SUCCESS(st) || hFile == NULL) {
        BtLog_Printf("REMAP WARN: No se pudo guardar bt360_maps.bin (st=0x%08lX)", (unsigned long)st);
        return;
    }

    st = NtWriteFile(hFile, NULL, NULL, NULL, &iosb, &snapshot, (ULONG)sizeof(snapshot), NULL);
    NtClose(hFile);

    if (NT_SUCCESS(st)) {
        BtLog_Printf("REMAP: %u perfil(es) guardados en /Hdd1/bt360_maps.bin (FNV-1a=0x%08lX).",
                     (unsigned)snapshot.count, (unsigned long)snapshot.checksum);
    } else {
        BtLog_Printf("REMAP WARN: Error escribiendo bt360_maps.bin (st=0x%08lX)", (unsigned long)st);
    }
}

VOID BtRemap_Init(VOID) {
    ANSI_STRING       as;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK   iosb;
    HANDLE            hFile = NULL;
    NTSTATUS          st;
    BT_MAPS_FILE      loaded;

    memset(&g_mapsFile, 0, sizeof(g_mapsFile));
    g_mapsFile.magic   = BT_MAPS_MAGIC;
    g_mapsFile.version = BT_MAPS_VERSION;
    g_remapLock        = 0;
    g_remapBypass      = FALSE;

    RtlInitAnsiString(&as, BT_MAPS_PATH);
    oa.RootDirectory = NULL;
    oa.ObjectName    = &as;
    oa.Attributes    = OBJ_CASE_INSENSITIVE;

    st = NtCreateFile(
        &hFile,
        GENERIC_READ | SYNCHRONIZE,
        &oa,
        &iosb,
        NULL,
        FILE_ATTRIBUTE_NORMAL,
        FILE_SHARE_READ,
        FILE_OPEN,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE
    );
    if (!NT_SUCCESS(st) || hFile == NULL) {
        BtLog_Printf("REMAP: Sin /Hdd1/bt360_maps.bin previo; perfiles inicializados vacios.");
        return;
    }

    memset(&loaded, 0, sizeof(loaded));
    st = NtReadFile(hFile, NULL, NULL, NULL, &iosb, &loaded, (ULONG)sizeof(loaded), NULL);
    NtClose(hFile);

    if (NT_SUCCESS(st) && iosb.Information == sizeof(loaded) &&
        loaded.magic == BT_MAPS_MAGIC && loaded.version == BT_MAPS_VERSION) {
        uint32_t expected = fnv1a_32((const uint8_t*)loaded.profiles, sizeof(loaded.profiles));
        if (expected == loaded.checksum) {
            KIRQL oldIrql = KfAcquireSpinLock(&g_remapLock);
            g_mapsFile = loaded;
            KfReleaseSpinLock(&g_remapLock, oldIrql);
            BtLog_Printf("REMAP: Cargados %u perfil(es) desde /Hdd1/bt360_maps.bin (checksum OK).",
                         (unsigned)loaded.count);
            return;
        }
        BtLog_Printf("REMAP WARN: Checksum invalido en bt360_maps.bin; ignorando archivo.");
    }
}

int BtRemap_FindProfileIndex(const uint8_t deviceId[6]) {
    int i;
    if (deviceId == NULL || id_is_zero(deviceId)) return -1;
    for (i = 0; i < (int)BT360_REMAP_MAX_PROFILES; i++) {
        if (g_mapsFile.profiles[i].inUse && id_equal(g_mapsFile.profiles[i].deviceId, deviceId)) {
            return i;
        }
    }
    return -1;
}

BOOL BtRemap_GetProfile(const uint8_t deviceId[6], BT360_REMAP_PROFILE* outProfile) {
    KIRQL oldIrql;
    int   idx;
    if (deviceId == NULL || outProfile == NULL) return FALSE;

    oldIrql = KfAcquireSpinLock(&g_remapLock);
    idx = BtRemap_FindProfileIndex(deviceId);
    if (idx >= 0) {
        *outProfile = g_mapsFile.profiles[idx];
        KfReleaseSpinLock(&g_remapLock, oldIrql);
        return TRUE;
    }
    KfReleaseSpinLock(&g_remapLock, oldIrql);

    BtRemap_InitDefaultProfile(outProfile, deviceId, (deviceId[0] == 0xFEu && deviceId[1] == 0xEDu) ? 1u : 0u);
    outProfile->inUse = 0u; /* Signals default / unsaved */
    return TRUE;
}

BOOL BtRemap_SetProfile(const BT360_REMAP_PROFILE* profile) {
    BT360_REMAP_PROFILE clean;
    KIRQL oldIrql;
    int   idx;
    int   freeIdx = -1;
    int   i;

    if (profile == NULL || id_is_zero(profile->deviceId)) return FALSE;

    clean = *profile;
    clean.inUse = 1u;
    if (clean.deadzonePct > 30u) {
        clean.deadzonePct = 30u;
    }
    for (i = 0; i < (int)BT360_REMAP_INPUT_COUNT; i++) {
        if (clean.btnMap[i] >= BT360_REMAP_INPUT_COUNT && clean.btnMap[i] != BT360_IN_NONE) {
            clean.btnMap[i] = (uint8_t)i;
        }
    }

    oldIrql = KfAcquireSpinLock(&g_remapLock);
    idx = BtRemap_FindProfileIndex(clean.deviceId);
    if (idx < 0) {
        for (i = 0; i < (int)BT360_REMAP_MAX_PROFILES; i++) {
            if (!g_mapsFile.profiles[i].inUse) {
                freeIdx = i;
                break;
            }
        }
        idx = (freeIdx >= 0) ? freeIdx : (int)(BT360_REMAP_MAX_PROFILES - 1u);
    }
    g_mapsFile.profiles[idx] = clean;
    KfReleaseSpinLock(&g_remapLock, oldIrql);

    save_maps_to_disk();
    return TRUE;
}

BOOL BtRemap_ResetProfile(const uint8_t deviceId[6]) {
    KIRQL oldIrql;
    int   idx;
    BOOL  changed = FALSE;
    if (deviceId == NULL) return FALSE;

    oldIrql = KfAcquireSpinLock(&g_remapLock);
    idx = BtRemap_FindProfileIndex(deviceId);
    if (idx >= 0) {
        memset(&g_mapsFile.profiles[idx], 0, sizeof(g_mapsFile.profiles[idx]));
        changed = TRUE;
    }
    KfReleaseSpinLock(&g_remapLock, oldIrql);

    if (changed) {
        save_maps_to_disk();
    }
    return TRUE;
}

BOOL BtRemap_ApplyPreset(const uint8_t deviceId[6], uint8_t isUsb, DWORD presetId) {
    BT360_REMAP_PROFILE prof;
    if (deviceId == NULL || id_is_zero(deviceId)) return FALSE;

    if (presetId == BT360_PRESET_STANDARD) {
        return BtRemap_ResetProfile(deviceId);
    }

    BtRemap_InitDefaultProfile(&prof, deviceId, isUsb);
    if (presetId == BT360_PRESET_SWITCH_ABXY) {
        prof.btnMap[BT360_IN_A] = BT360_IN_B;
        prof.btnMap[BT360_IN_B] = BT360_IN_A;
        prof.btnMap[BT360_IN_X] = BT360_IN_Y;
        prof.btnMap[BT360_IN_Y] = BT360_IN_X;
    } else if (presetId == BT360_PRESET_SWAP_SHOULDERS) {
        prof.btnMap[BT360_IN_LB] = BT360_IN_LT;
        prof.btnMap[BT360_IN_LT] = BT360_IN_LB;
        prof.btnMap[BT360_IN_RB] = BT360_IN_RT;
        prof.btnMap[BT360_IN_RT] = BT360_IN_RB;
    } else {
        return FALSE;
    }

    return BtRemap_SetProfile(&prof);
}

VOID BtRemap_SetBypass(BOOL enable) {
    g_remapBypass = enable ? TRUE : FALSE;
}

BOOL BtRemap_GetBypass(VOID) {
    return g_remapBypass;
}

static SHORT apply_axis_deadzone_and_invert(SHORT val, int32_t dzThresh, BOOL invert) {
    int32_t v = (int32_t)val;
    int32_t absV = (v < 0) ? -v : v;
    if (dzThresh > 0) {
        if (absV <= dzThresh) {
            v = 0;
        } else {
            /* Rescale smoothly from [dzThresh..32767] -> [0..32767] */
            int32_t range = 32767 - dzThresh;
            int32_t scaled = ((absV - dzThresh) * 32767) / range;
            if (scaled > 32767) scaled = 32767;
            v = (v < 0) ? -scaled : scaled;
        }
    }
    if (invert) {
        v = -v;
        if (v > 32767)  v = 32767;
        if (v < -32768) v = -32768;
    }
    return (SHORT)v;
}

VOID BtRemap_Apply(
    const uint8_t         deviceId[6],
    const XINPUT_GAMEPAD* inRaw,
    BOOL                  inGuide,
    XINPUT_GAMEPAD*       outMapped,
    BOOL*                 outGuide
) {
    BT360_REMAP_PROFILE prof;
    KIRQL   oldIrql;
    int     idx;
    WORD    outButtons = 0;
    BYTE    outLT = 0;
    BYTE    outRT = 0;
    BOOL    mappedGuide = FALSE;
    uint8_t i;
    int32_t dzThresh;
    SHORT   lx, ly, rx, ry;

    if (inRaw == NULL || outMapped == NULL) return;

    if (g_remapBypass || deviceId == NULL || id_is_zero(deviceId)) {
        *outMapped = *inRaw;
        if (outGuide != NULL) *outGuide = inGuide;
        return;
    }

    oldIrql = KfAcquireSpinLock(&g_remapLock);
    idx = BtRemap_FindProfileIndex(deviceId);
    if (idx < 0) {
        KfReleaseSpinLock(&g_remapLock, oldIrql);
        *outMapped = *inRaw;
        if (outGuide != NULL) *outGuide = inGuide;
        return;
    }
    prof = g_mapsFile.profiles[idx];
    KfReleaseSpinLock(&g_remapLock, oldIrql);

    /* O(1) 17-input digital + trigger + Guide remapping */
    for (i = 0; i < 14u; i++) {
        if ((inRaw->wButtons & g_inputToBtnMask[i]) != 0u) {
            uint8_t dst = prof.btnMap[i];
            if (dst < 14u) {
                outButtons |= g_inputToBtnMask[dst];
            } else if (dst == BT360_IN_LT) {
                outLT = 255u;
            } else if (dst == BT360_IN_RT) {
                outRT = 255u;
            } else if (dst == BT360_IN_GUIDE) {
                mappedGuide = TRUE;
            }
        }
    }

    /* Left Trigger -> target */
    if (inRaw->bLeftTrigger > 0u) {
        uint8_t dst = prof.btnMap[BT360_IN_LT];
        if (dst == BT360_IN_LT) {
            if (inRaw->bLeftTrigger > outLT) outLT = inRaw->bLeftTrigger;
        } else if (dst == BT360_IN_RT) {
            if (inRaw->bLeftTrigger > outRT) outRT = inRaw->bLeftTrigger;
        } else if (dst < 14u && inRaw->bLeftTrigger >= 64u) {
            outButtons |= g_inputToBtnMask[dst];
        } else if (dst == BT360_IN_GUIDE && inRaw->bLeftTrigger >= 64u) {
            mappedGuide = TRUE;
        }
    }

    /* Right Trigger -> target */
    if (inRaw->bRightTrigger > 0u) {
        uint8_t dst = prof.btnMap[BT360_IN_RT];
        if (dst == BT360_IN_RT) {
            if (inRaw->bRightTrigger > outRT) outRT = inRaw->bRightTrigger;
        } else if (dst == BT360_IN_LT) {
            if (inRaw->bRightTrigger > outLT) outLT = inRaw->bRightTrigger;
        } else if (dst < 14u && inRaw->bRightTrigger >= 64u) {
            outButtons |= g_inputToBtnMask[dst];
        } else if (dst == BT360_IN_GUIDE && inRaw->bRightTrigger >= 64u) {
            mappedGuide = TRUE;
        }
    }

    /* Physical Guide / Home button -> target (0..16 or 0xFF=disabled!) */
    if (inGuide) {
        uint8_t dst = prof.btnMap[BT360_IN_GUIDE];
        if (dst < 14u) {
            outButtons |= g_inputToBtnMask[dst];
        } else if (dst == BT360_IN_LT) {
            outLT = 255u;
        } else if (dst == BT360_IN_RT) {
            outRT = 255u;
        } else if (dst == BT360_IN_GUIDE) {
            mappedGuide = TRUE;
        }
    }

    /* Sticks: optional swap + deadzone + invert */
    if ((prof.flags & BT360_REMAP_FLAG_SWAP_STICKS) != 0u) {
        lx = inRaw->sThumbRX;
        ly = inRaw->sThumbRY;
        rx = inRaw->sThumbLX;
        ry = inRaw->sThumbLY;
    } else {
        lx = inRaw->sThumbLX;
        ly = inRaw->sThumbLY;
        rx = inRaw->sThumbRX;
        ry = inRaw->sThumbRY;
    }

    dzThresh = ((int32_t)prof.deadzonePct * 32767) / 100;

    outMapped->wButtons      = outButtons;
    outMapped->bLeftTrigger  = outLT;
    outMapped->bRightTrigger = outRT;
    outMapped->sThumbLX      = apply_axis_deadzone_and_invert(lx, dzThresh, (prof.flags & BT360_REMAP_FLAG_INVERT_LX) != 0u);
    outMapped->sThumbLY      = apply_axis_deadzone_and_invert(ly, dzThresh, (prof.flags & BT360_REMAP_FLAG_INVERT_LY) != 0u);
    outMapped->sThumbRX      = apply_axis_deadzone_and_invert(rx, dzThresh, (prof.flags & BT360_REMAP_FLAG_INVERT_RX) != 0u);
    outMapped->sThumbRY      = apply_axis_deadzone_and_invert(ry, dzThresh, (prof.flags & BT360_REMAP_FLAG_INVERT_RY) != 0u);
    if (outGuide != NULL) {
        *outGuide = mappedGuide;
    }
}
