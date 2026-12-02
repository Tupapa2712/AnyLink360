#include "bt360_host.h"
#include "bt360_ipc.h"
#include "bt360_log.h"
#include "bt360_xinput.h"
#include "bt360_remap.h"
#include "bt360_audio.h"
#include "bt360_hid_parse.h"
#include "bt360_usb_hid.h"
#include "bt360_usb_audio.h"
#include "bt360_bt_fw.h"
#include "bt360_guide_ui.h"
#include "hci_transport_xb360.h"
#include "btstack_port_xb360.h"
#include "krnl_usbd.h"

#include "btstack_config.h"
#include "bluetooth_data_types.h"
#include "bluetooth_gatt.h"
#include "btstack_memory.h"
#include "btstack_run_loop.h"
#include "btstack_event.h"
#include "btstack_util.h"
#include "btstack_tlv.h"
#include "ad_parser.h"
#include "gap.h"
#include "hci.h"
#include "hci_dump.h"
#include "l2cap.h"
#include "classic/btstack_link_key_db_tlv.h"
#include "classic/sdp_client.h"
#include "classic/hid_host.h"
#include "ble/sm.h"
#include "ble/le_device_db_tlv.h"
#include "ble/gatt_client.h"
#include "ble/gatt-service/hids_host.h"
#include <string.h>

#define BT_HID_DESC_STORAGE_SIZE    4096u
#define BT_HIDS_DESC_STORAGE_SIZE   2048u
#define BT_IPC_CMD_QUEUE_CAP        8u
#define BT_FAIL_COOLDOWN_MAX        16u
#define BT_FAIL_COOLDOWN_MS         60000u

typedef struct _BT_FAILED_DEV {
    BOOL    inUse;
    uint8_t bdAddr[6];
    DWORD   expireTick;
} BT_FAILED_DEV;

typedef struct _BT_ACTIVE_PAD {
    BOOL           inUse;
    BOOL           isBle;
    int            xinputSlot;
    uint8_t        userIndex;
    bd_addr_t      bdAddr;
    bd_addr_type_t addrType;
    hci_con_handle_t conHandle;
    uint16_t       hidCid;     /* hid_host cid (Classic) or hids_host cid (BLE) */
    BT360_PAD_TYPE padType;
    uint8_t        switchCounter;
    BOOL           initReportSent;
    BOOL           descriptorReady;
    BOOL           ds3LedSent;
    BOOL           firstReportLogged;
    char           name[BT360_IPC_NAME_LEN];
} BT_ACTIVE_PAD;

typedef enum _BT_IPC_CMD_TYPE {
    IPC_CMD_NONE = 0,
    IPC_CMD_START_SCAN,
    IPC_CMD_STOP_SCAN,
    IPC_CMD_CONNECT,
    IPC_CMD_DISCONNECT,
    IPC_CMD_FORGET,
    IPC_CMD_CONNECT_AUDIO,
    IPC_CMD_DISCONNECT_AUDIO
} BT_IPC_CMD_TYPE;

typedef struct _BT_IPC_CMD {
    BT_IPC_CMD_TYPE type;
    DWORD           arg;
    uint8_t         addrType;
    uint8_t         bdAddr[6];
} BT_IPC_CMD;

/* Static HID descriptor storages (ZERO malloc!) */
static uint8_t g_hidDescriptorStorage[BT_HID_DESC_STORAGE_SIZE];
static uint8_t g_hidsDescriptorStorage[BT_HIDS_DESC_STORAGE_SIZE];
static uint8_t g_outReportBuf[96];

static BT_ACTIVE_PAD    g_activePads[BT360_MAX_VIRTUAL_PADS];
static BT360_IPC_DEVICE g_discovered[BT360_IPC_MAX_DEVICES];
static ULONG            g_discoveredCount = 0;

static ULONG            g_ipcLock = 0;
static BT_IPC_CMD       g_ipcCmdQ[BT_IPC_CMD_QUEUE_CAP];
static ULONG            g_ipcHead = 0;
static ULONG            g_ipcTail = 0;

static btstack_packet_callback_registration_t g_hciEventCb;
static btstack_packet_callback_registration_t g_smEventCb;

static BOOL     g_btstackInitialized = FALSE;
static BOOL     g_btstackPoweredOn   = FALSE;
static BOOL     g_btstackWorking     = FALSE;
static ULONG    g_lastAttachGen      = 0;
static uint8_t  g_localBdAddr[6];
static BOOL     g_localBdValid       = FALSE;

typedef enum _BT_SCAN_PHASE {
    SCAN_PHASE_GIAC = 0,
    SCAN_PHASE_LIAC,
    SCAN_PHASE_BLE
} BT_SCAN_PHASE;

typedef struct _BT_RNR_ITEM {
    BOOL     pending;
    uint8_t  bdAddr[6];
    uint8_t  pageScanRepMode;
    uint16_t clockOffset;
} BT_RNR_ITEM;

static BOOL          g_scanning            = FALSE;
static BOOL          g_autoConnectOnScan   = FALSE;
static BOOL          g_resumeScanOnFail    = FALSE;
static BOOL          g_ds3RecentlyPaired   = FALSE;
static BOOL          g_ds4PairedValid      = FALSE;
static uint8_t       g_ds4PairedAddr[6];
static BT_SCAN_PHASE g_scanPhase           = SCAN_PHASE_GIAC;
static DWORD         g_scanPhaseEndTick    = 0;
static DWORD         g_scanEndTick         = 0;
static BOOL          g_initialAutoScanDone = FALSE;
static BOOL          g_pageTimeoutSet      = FALSE;
static DWORD         g_a2dpVolume          = 80u;
static BT_FAILED_DEV g_failedDevs[BT_FAIL_COOLDOWN_MAX];
static BT_RNR_ITEM   g_rnrQueue[8];
static BOOL          g_rnrBusy             = FALSE;

/* ============================================================================
 * Persistent Paired Devices Registry (/Hdd1/bt360_paired.bin)
 * Stores up to 12 paired controllers & A2DP audio devices with FNV-1a checksum.
 * ============================================================================ */
#define BT_PAIRED_MAGIC   0x42543350u /* 'BT3P' */
#define BT_PAIRED_VERSION 1u
#define BT_PAIRED_MAX     12u

static const char* const BT_PAIRED_PATH = "\\Device\\Harddisk0\\Partition1\\bt360_paired.bin";

#pragma pack(push, 1)
typedef struct _BT_PAIRED_ENTRY {
    uint8_t  inUse;
    uint8_t  addrType;
    uint8_t  deviceClass;
    uint8_t  padType;
    uint8_t  bdAddr[6];
    uint16_t reserved;
    uint32_t lastUsedSeq;
    char     name[BT360_IPC_NAME_LEN];
} BT_PAIRED_ENTRY;

typedef struct _BT_PAIRED_FILE {
    uint32_t        magic;
    uint32_t        version;
    uint32_t        nextSeq;
    uint32_t        checksum;
    BT_PAIRED_ENTRY entries[BT_PAIRED_MAX];
} BT_PAIRED_FILE;
#pragma pack(pop)

static BT_PAIRED_FILE g_pairedFile;
static BOOL           g_pairedLoaded          = FALSE;
static BOOL           g_audioManualDisconnect = FALSE;
static uint8_t        g_prevAudioState        = BT360_AUDIO_STATE_IDLE;
static DWORD          g_nextAudioAutoConnTick = 0;
static ULONG          g_audioAutoConnIdx      = 0;
static BOOL           g_lastIncomingAudioValid = FALSE;
static uint8_t        g_lastIncomingAudioAddr[6];

static uint32_t paired_calc_checksum(const BT_PAIRED_FILE* f) {
    const uint8_t* p = (const uint8_t*)f->entries;
    size_t         n = sizeof(f->entries);
    uint32_t       h = 0x811C9DC5u;
    size_t         i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x01000193u;
    }
    return h;
}

static VOID paired_db_save(VOID) {
    ANSI_STRING       pathStr;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK   iosb;
    HANDLE            hFile = NULL;
    NTSTATUS          st;

    g_pairedFile.magic    = BT_PAIRED_MAGIC;
    g_pairedFile.version  = BT_PAIRED_VERSION;
    g_pairedFile.checksum = paired_calc_checksum(&g_pairedFile);

    pathStr.Length        = (USHORT)strlen(BT_PAIRED_PATH);
    pathStr.MaximumLength = (USHORT)(pathStr.Length + 1u);
    pathStr.Buffer        = (PCHAR)BT_PAIRED_PATH;
    oa.RootDirectory      = NULL;
    oa.ObjectName         = &pathStr;
    oa.Attributes         = OBJ_CASE_INSENSITIVE;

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
    if (NT_SUCCESS(st) && hFile != NULL) {
        NtWriteFile(hFile, NULL, NULL, NULL, &iosb, &g_pairedFile, (ULONG)sizeof(g_pairedFile), NULL);
        NtClose(hFile);
    }
}

static VOID paired_db_load(VOID) {
    ANSI_STRING       pathStr;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK   iosb;
    HANDLE            hFile = NULL;
    NTSTATUS          st;
    ULONG             count = 0;
    ULONG             i;

    memset(&g_pairedFile, 0, sizeof(g_pairedFile));
    g_pairedFile.magic   = BT_PAIRED_MAGIC;
    g_pairedFile.version = BT_PAIRED_VERSION;
    g_pairedFile.nextSeq = 1u;

    pathStr.Length        = (USHORT)strlen(BT_PAIRED_PATH);
    pathStr.MaximumLength = (USHORT)(pathStr.Length + 1u);
    pathStr.Buffer        = (PCHAR)BT_PAIRED_PATH;
    oa.RootDirectory      = NULL;
    oa.ObjectName         = &pathStr;
    oa.Attributes         = OBJ_CASE_INSENSITIVE;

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
    if (NT_SUCCESS(st) && hFile != NULL) {
        BT_PAIRED_FILE tmp;
        memset(&tmp, 0, sizeof(tmp));
        st = NtReadFile(hFile, NULL, NULL, NULL, &iosb, &tmp, (ULONG)sizeof(tmp), NULL);
        NtClose(hFile);
        if (NT_SUCCESS(st) && iosb.Information == sizeof(tmp) &&
            tmp.magic == BT_PAIRED_MAGIC && tmp.version == BT_PAIRED_VERSION &&
            tmp.checksum == paired_calc_checksum(&tmp)) {
            memcpy(&g_pairedFile, &tmp, sizeof(g_pairedFile));
            for (i = 0; i < BT_PAIRED_MAX; i++) {
                if (g_pairedFile.entries[i].inUse) count++;
            }
            BtLog_Printf("PAIRED: Cargados %lu dispositivos emparejados desde /Hdd1/bt360_paired.bin.", (unsigned long)count);
        }
    }
    g_pairedLoaded = TRUE;
}

static const BT_PAIRED_ENTRY* paired_db_find(const uint8_t addr[6]) {
    ULONG i;
    if (!g_pairedLoaded || addr == NULL) return NULL;
    for (i = 0; i < BT_PAIRED_MAX; i++) {
        if (g_pairedFile.entries[i].inUse && memcmp(g_pairedFile.entries[i].bdAddr, addr, 6u) == 0) {
            return &g_pairedFile.entries[i];
        }
    }
    return NULL;
}

static VOID paired_db_upsert(const uint8_t addr[6], uint8_t addrType, uint8_t deviceClass, uint8_t padType, const char* name) {
    ULONG i;
    ULONG slot = BT_PAIRED_MAX;
    uint32_t oldestSeq = 0xFFFFFFFFu;
    ULONG oldestSlot = 0;
    BOOL  changed = FALSE;

    if (!g_pairedLoaded || addr == NULL) return;
    if (addr[0] == 0 && addr[1] == 0 && addr[2] == 0 && addr[3] == 0 && addr[4] == 0 && addr[5] == 0) return;

    for (i = 0; i < BT_PAIRED_MAX; i++) {
        if (g_pairedFile.entries[i].inUse) {
            if (memcmp(g_pairedFile.entries[i].bdAddr, addr, 6u) == 0) {
                slot = i;
                break;
            }
            if (g_pairedFile.entries[i].lastUsedSeq < oldestSeq) {
                oldestSeq  = g_pairedFile.entries[i].lastUsedSeq;
                oldestSlot = i;
            }
        } else if (slot == BT_PAIRED_MAX) {
            slot = i;
        }
    }
    if (slot == BT_PAIRED_MAX) slot = oldestSlot;

    {
        BT_PAIRED_ENTRY* e = &g_pairedFile.entries[slot];
        if (!e->inUse || memcmp(e->bdAddr, addr, 6u) != 0) {
            memset(e, 0, sizeof(*e));
            e->inUse = 1u;
            memcpy(e->bdAddr, addr, 6u);
            changed = TRUE;
        }
        if (e->addrType != addrType) {
            e->addrType = addrType;
            changed = TRUE;
        }
        if (e->deviceClass != deviceClass) {
            e->deviceClass = deviceClass;
            changed = TRUE;
        }
        if (padType != (uint8_t)BT_PAD_UNKNOWN && e->padType != padType) {
            e->padType = padType;
            changed = TRUE;
        }
        if (name != NULL && name[0] != '\0') {
            char cleanName[BT360_IPC_NAME_LEN];
            size_t len = strlen(name);
            if (len >= BT360_IPC_NAME_LEN) len = BT360_IPC_NAME_LEN - 1u;
            memset(cleanName, 0, sizeof(cleanName));
            memcpy(cleanName, name, len);
            if (strcmp(e->name, cleanName) != 0) {
                memcpy(e->name, cleanName, BT360_IPC_NAME_LEN);
                changed = TRUE;
            }
        }
        if (e->name[0] == '\0') {
            RtlSnprintf(e->name, sizeof(e->name) - 1u, "%02X:%02X:%02X:%02X:%02X:%02X",
                        addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
            changed = TRUE;
        }
        e->lastUsedSeq = ++g_pairedFile.nextSeq;
    }

    if (changed) {
        paired_db_save();
        BtLog_Printf("PAIRED: Guardado %s (%02X:%02X:%02X:%02X:%02X:%02X, clase=%s) en bt360_paired.bin.",
                     g_pairedFile.entries[slot].name,
                     addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                     (deviceClass == BT360_DEV_CLASS_AUDIO) ? "AUDIO" : "MANDO");
    }
}

static VOID paired_db_remove(const uint8_t addr[6]) {
    ULONG i;
    BOOL  removed = FALSE;
    if (!g_pairedLoaded || addr == NULL) return;
    for (i = 0; i < BT_PAIRED_MAX; i++) {
        if (g_pairedFile.entries[i].inUse && memcmp(g_pairedFile.entries[i].bdAddr, addr, 6u) == 0) {
            memset(&g_pairedFile.entries[i], 0, sizeof(g_pairedFile.entries[i]));
            removed = TRUE;
        }
    }
    if (removed) {
        paired_db_save();
    }
}

static ULONG paired_db_count(VOID) {
    ULONG i, c = 0;
    if (!g_pairedLoaded) return 0;
    for (i = 0; i < BT_PAIRED_MAX; i++) {
        if (g_pairedFile.entries[i].inUse) c++;
    }
    return c;
}

static BOOL is_addr_in_cooldown(const uint8_t addr[6]) {
    DWORD now = GetTickCount();
    ULONG i;
    for (i = 0; i < BT_FAIL_COOLDOWN_MAX; i++) {
        if (g_failedDevs[i].inUse) {
            if ((int32_t)(now - g_failedDevs[i].expireTick) >= 0) {
                g_failedDevs[i].inUse = FALSE;
                continue;
            }
            if (memcmp(g_failedDevs[i].bdAddr, addr, 6) == 0) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

static VOID mark_addr_failed(const uint8_t addr[6]) {
    DWORD now = GetTickCount();
    ULONG i;
    ULONG slot = 0;
    for (i = 0; i < BT_FAIL_COOLDOWN_MAX; i++) {
        if (g_failedDevs[i].inUse && memcmp(g_failedDevs[i].bdAddr, addr, 6) == 0) {
            g_failedDevs[i].expireTick = now + BT_FAIL_COOLDOWN_MS;
            return;
        }
        if (!g_failedDevs[i].inUse) {
            slot = i;
        }
    }
    g_failedDevs[slot].inUse = TRUE;
    memcpy(g_failedDevs[slot].bdAddr, addr, 6);
    g_failedDevs[slot].expireTick = now + BT_FAIL_COOLDOWN_MS;
}

/* Forward declarations */
extern int bt360_hci_watchdog_tick(uint32_t now_ms);
static void hci_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size);
static void sm_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size);
static void hid_host_event_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size);
static void hids_host_event_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size);

static int str_contains_ci_local(const char* haystack, const char* needle) {
    size_t i, j;
    if (!haystack || !needle || !*needle) return 0;
    for (i = 0; haystack[i]; i++) {
        for (j = 0; needle[j]; j++) {
            char a = haystack[i + j];
            char b = needle[j];
            if (!a) return 0;
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
        }
        if (!needle[j]) return 1;
    }
    return 0;
}

static BOOL is_gamepad_name(const char* name) {
    if (!name || !name[0]) return FALSE;
    if (str_contains_ci_local(name, "Controller"))  return TRUE;
    if (str_contains_ci_local(name, "DualSense"))   return TRUE;
    if (str_contains_ci_local(name, "Xbox"))        return TRUE;
    if (str_contains_ci_local(name, "8BitDo"))      return TRUE;
    if (str_contains_ci_local(name, "Gamepad"))     return TRUE;
    if (str_contains_ci_local(name, "GameSir"))     return TRUE;
    if (str_contains_ci_local(name, "Joy-Con"))     return TRUE;
    if (str_contains_ci_local(name, "PLAYSTATION")) return TRUE;
    if (str_contains_ci_local(name, "Pro Control")) return TRUE;
    if (str_contains_ci_local(name, "PG-"))         return TRUE;
    if (str_contains_ci_local(name, "Ipega"))       return TRUE;
    if (str_contains_ci_local(name, "Joystick"))    return TRUE;
    if (str_contains_ci_local(name, "Controller"))  return TRUE;
    if (str_contains_ci_local(name, "Mocute"))      return TRUE;
    if (str_contains_ci_local(name, "Terios"))      return TRUE;
    if (str_contains_ci_local(name, "Flydigi"))     return TRUE;
    if (str_contains_ci_local(name, "Gulikit"))     return TRUE;
    if (str_contains_ci_local(name, "EasySMX"))     return TRUE;
    return FALSE;
}

static BOOL is_audio_name(const char* name) {
    if (!name || !name[0]) return FALSE;
    if (str_contains_ci_local(name, "JBL"))         return TRUE;
    if (str_contains_ci_local(name, "Sony"))        return TRUE;
    if (str_contains_ci_local(name, "Bose"))        return TRUE;
    if (str_contains_ci_local(name, "Beats"))       return TRUE;
    if (str_contains_ci_local(name, "AirPod"))      return TRUE;
    if (str_contains_ci_local(name, "Buds"))        return TRUE;
    if (str_contains_ci_local(name, "Pods"))        return TRUE;
    if (str_contains_ci_local(name, "Speaker"))     return TRUE;
    if (str_contains_ci_local(name, "Audio"))       return TRUE;
    if (str_contains_ci_local(name, "Headset"))     return TRUE;
    if (str_contains_ci_local(name, "Headphone"))   return TRUE;
    if (str_contains_ci_local(name, "Sound"))       return TRUE;
    if (str_contains_ci_local(name, "Anker"))       return TRUE;
    if (str_contains_ci_local(name, "Redmi"))       return TRUE;
    if (str_contains_ci_local(name, "Xiaomi"))      return TRUE;
    if (str_contains_ci_local(name, "Marshall"))    return TRUE;
    if (str_contains_ci_local(name, "Skullcandy"))  return TRUE;
    if (str_contains_ci_local(name, "Haylou"))      return TRUE;
    if (str_contains_ci_local(name, "QCY"))         return TRUE;
    if (str_contains_ci_local(name, "Edifier"))     return TRUE;
    if (str_contains_ci_local(name, "Baseus"))      return TRUE;
    if (str_contains_ci_local(name, "FreeBuds"))    return TRUE;
    if (str_contains_ci_local(name, "Huawei"))      return TRUE;
    if (str_contains_ci_local(name, "Samsung"))     return TRUE;
    if (str_contains_ci_local(name, "Galaxy"))      return TRUE;
    if (str_contains_ci_local(name, "Lenovo"))      return TRUE;
    if (str_contains_ci_local(name, "TWS"))         return TRUE;
    if (str_contains_ci_local(name, "Ear"))         return TRUE;
    if (str_contains_ci_local(name, "Flip"))        return TRUE;
    if (str_contains_ci_local(name, "Charge"))      return TRUE;
    if (str_contains_ci_local(name, "Boom"))        return TRUE;
    if (str_contains_ci_local(name, "WH-"))         return TRUE;
    if (str_contains_ci_local(name, "WF-"))         return TRUE;
    if (str_contains_ci_local(name, "SRS-"))        return TRUE;
    if (str_contains_ci_local(name, "BT-"))         return TRUE;
    if (str_contains_ci_local(name, "A2DP"))        return TRUE;
    if (str_contains_ci_local(name, "Echo"))        return TRUE;
    if (str_contains_ci_local(name, "Harman"))      return TRUE;
    if (str_contains_ci_local(name, "Tronsmart"))   return TRUE;
    if (str_contains_ci_local(name, "Tribit"))      return TRUE;
    if (str_contains_ci_local(name, "Sennheiser"))  return TRUE;
    if (str_contains_ci_local(name, "Philips"))     return TRUE;
    if (str_contains_ci_local(name, "Enco"))        return TRUE;
    if (str_contains_ci_local(name, "Shokz"))       return TRUE;
    if (str_contains_ci_local(name, "Bocina"))      return TRUE;
    if (str_contains_ci_local(name, "Parlante"))    return TRUE;
    if (str_contains_ci_local(name, "Audifono"))    return TRUE;
    return FALSE;
}

static VOID enqueue_rnr(const uint8_t addr[6], uint8_t psrm, uint16_t clkOff) {
    ULONG i;
    for (i = 0; i < 8u; i++) {
        if (g_rnrQueue[i].pending && memcmp(g_rnrQueue[i].bdAddr, addr, 6u) == 0) {
            return;
        }
    }
    for (i = 0; i < 8u; i++) {
        if (!g_rnrQueue[i].pending) {
            g_rnrQueue[i].pending         = TRUE;
            memcpy(g_rnrQueue[i].bdAddr, addr, 6u);
            g_rnrQueue[i].pageScanRepMode = psrm;
            g_rnrQueue[i].clockOffset     = clkOff;
            return;
        }
    }
}

static BOOL pump_next_rnr(VOID) {
    ULONG i;
    if (g_rnrBusy || !g_btstackWorking) return FALSE;
    for (i = 0; i < 8u; i++) {
        if (g_rnrQueue[i].pending) {
            g_rnrQueue[i].pending = FALSE;
            g_rnrBusy = TRUE;
            gap_remote_name_request(g_rnrQueue[i].bdAddr,
                                    g_rnrQueue[i].pageScanRepMode,
                                    g_rnrQueue[i].clockOffset);
            return TRUE;
        }
    }
    return FALSE;
}

static BT_ACTIVE_PAD* find_pad_by_cid(uint16_t cid, BOOL isBle) {
    ULONG i;
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_activePads[i].inUse && g_activePads[i].isBle == isBle && g_activePads[i].hidCid == cid) {
            return &g_activePads[i];
        }
    }
    return NULL;
}

static BT_ACTIVE_PAD* find_pad_by_addr(const uint8_t addr[6]) {
    ULONG i;
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_activePads[i].inUse && memcmp(g_activePads[i].bdAddr, addr, 6) == 0) {
            return &g_activePads[i];
        }
    }
    return NULL;
}

static BT_ACTIVE_PAD* find_pad_by_con_handle(hci_con_handle_t handle) {
    ULONG i;
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_activePads[i].inUse && g_activePads[i].conHandle == handle) {
            return &g_activePads[i];
        }
    }
    return NULL;
}

static BT_ACTIVE_PAD* alloc_active_pad(void) {
    ULONG i;
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        if (!g_activePads[i].inUse) {
            memset(&g_activePads[i], 0, sizeof(g_activePads[i]));
            g_activePads[i].inUse      = TRUE;
            g_activePads[i].xinputSlot = -1;
            g_activePads[i].userIndex  = 0xFFu;
            return &g_activePads[i];
        }
    }
    return NULL;
}

static VOID free_active_pad(BT_ACTIVE_PAD* pad) {
    if (pad == NULL || !pad->inUse) {
        return;
    }
    if (pad->xinputSlot >= 0) {
        BtXInput_DetachSlot(pad->xinputSlot);
    }
    memset(pad, 0, sizeof(*pad));
    pad->xinputSlot = -1;
    pad->userIndex  = 0xFFu;
}

static VOID notify_pad_connected(uint8_t userIndex, BT360_PAD_TYPE padType) {
    WCHAR msg[96];
    const char* pName = BtHid_PadTypeName(padType);
    char  ascii[96];
    size_t i;

    RtlSnprintf(ascii, sizeof(ascii) - 1u, "BT360: %s connected (Player %u)",
                pName, (unsigned)(userIndex + 1u));
    ascii[sizeof(ascii) - 1u] = '\0';
    for (i = 0; i < 95u && ascii[i]; i++) {
        msg[i] = (WCHAR)(unsigned char)ascii[i];
    }
    msg[i] = L'\0';
    BtXInput_Notify(msg);
}

static BOOL upsert_discovered(const uint8_t addr[6], uint8_t addrType, int8_t rssi, const char* name, BT360_PAD_TYPE padType, uint8_t deviceClass) {
    KIRQL oldIrql;
    ULONG i;
    ULONG idx = BT360_IPC_MAX_DEVICES;
    BOOL  isNew = FALSE;

    oldIrql = KfAcquireSpinLock(&g_ipcLock);
    for (i = 0; i < g_discoveredCount; i++) {
        if (memcmp(g_discovered[i].bdAddr, addr, 6) == 0) {
            idx = i;
            break;
        }
    }
    if (idx == BT360_IPC_MAX_DEVICES && g_discoveredCount < BT360_IPC_MAX_DEVICES) {
        idx = g_discoveredCount++;
        memset(&g_discovered[idx], 0, sizeof(g_discovered[idx]));
        memcpy(g_discovered[idx].bdAddr, addr, 6);
        g_discovered[idx].userIndex = 0xFFu;
        g_discovered[idx].deviceClass = deviceClass;
        isNew = TRUE;
    }
    if (idx < BT360_IPC_MAX_DEVICES) {
        if (addrType == BT360_ADDR_CLASSIC || isNew) {
            g_discovered[idx].addrType = addrType;
        }
        if (rssi != 0 || isNew) {
            g_discovered[idx].rssi = rssi;
        }
        if (deviceClass == BT360_DEV_CLASS_AUDIO) {
            g_discovered[idx].deviceClass = BT360_DEV_CLASS_AUDIO;
        }
        if (padType != BT_PAD_UNKNOWN) {
            g_discovered[idx].padType = (uint8_t)padType;
        }
        if (name != NULL && name[0] != '\0') {
            size_t len = strlen(name);
            if (len >= BT360_IPC_NAME_LEN) len = BT360_IPC_NAME_LEN - 1u;
            memcpy(g_discovered[idx].name, name, len);
            g_discovered[idx].name[len] = '\0';
        }
    }
    KfReleaseSpinLock(&g_ipcLock, oldIrql);
    return isNew;
}

static VOID host_stop_scan_internal(VOID) {
    if (!g_scanning) {
        return;
    }
    g_scanning          = FALSE;
    g_autoConnectOnScan = FALSE;
    if (g_btstackWorking) {
        gap_inquiry_stop();
        gap_stop_scan();
        gap_discoverable_control(1);
    }
    BtLog_Printf("BT360: Escaneo detenido.");
}

/* Raw BLE scan diagnostic dedup table (logs unique BLE advertisers during manual scan) */
static uint8_t g_bleDiagAddrs[12][6];
static ULONG   g_bleDiagCount = 0;

static BOOL ble_diag_should_log(const uint8_t addr[6]) {
    ULONG i;
    for (i = 0; i < g_bleDiagCount; i++) {
        if (memcmp(g_bleDiagAddrs[i], addr, 6u) == 0) return FALSE;
    }
    if (g_bleDiagCount < 12u) {
        memcpy(g_bleDiagAddrs[g_bleDiagCount++], addr, 6u);
        return TRUE;
    }
    return FALSE;
}

static VOID host_start_scan_internal(DWORD durationSec, BOOL autoConnect) {
    if (!g_btstackWorking) {
        BtLog_Printf("BT360: No se puede escanear (BTstack aun no listo).");
        return;
    }
    if (durationSec < 5u)   durationSec = 5u;
    if (durationSec > 120u) durationSec = 120u;

    {
        KIRQL oldIrql = KfAcquireSpinLock(&g_ipcLock);
        g_discoveredCount = 0;
        KfReleaseSpinLock(&g_ipcLock, oldIrql);
    }

    g_scanning          = TRUE;
    g_autoConnectOnScan = autoConnect;
    g_resumeScanOnFail  = autoConnect;
    g_scanPhase         = SCAN_PHASE_GIAC;
    g_rnrBusy           = FALSE;
    g_bleDiagCount      = 0;
    memset(g_rnrQueue, 0, sizeof(g_rnrQueue));
    g_scanEndTick       = GetTickCount() + durationSec * 1000u;
    g_scanPhaseEndTick  = GetTickCount() + 13500u;

    /* Pause local discoverable scan so CSR8510 single-radio dedicates 100% RF to Classic GIAC Inquiry! */
    gap_discoverable_control(0);
    gap_stop_scan();
    gap_inquiry_set_lap(0x9E8B33u);
    gap_inquiry_start(10u); /* ~12.8 s pure Classic GIAC Inquiry (matches Windows/Android standard) */

    BtLog_Printf("BT360: Escaneo Classic GIAC(12.8s) + BLE(8s) iniciado (%lu s, autoConnect=%d).",
                 (unsigned long)durationSec, (int)autoConnect);
    BtXInput_Notify(L"BT360: Scanning for controllers & BT audio...");
}

static DWORD g_audioAutoConnPausedUntil = 0;

static VOID pause_audio_autoreconnect(DWORD ms) {
    DWORD until = GetTickCount() + ms;
    if ((int32_t)(until - g_audioAutoConnPausedUntil) > 0) {
        g_audioAutoConnPausedUntil = until;
    }
}

static VOID host_connect_device_internal(const uint8_t addr[6], uint8_t addrType, const char* name, BT360_PAD_TYPE padType) {
    BT_ACTIVE_PAD* pad;
    uint8_t        st;

    /* Pause background A2DP auto-reconnect for 25s so CSR8510 single radio gives 100% bandwidth to controller paging! */
    pause_audio_autoreconnect(25000u);

    if (!g_btstackWorking || find_pad_by_addr(addr) != NULL) {
        return;
    }

    pad = alloc_active_pad();
    if (pad == NULL) {
        BtLog_Printf("BT360: Ya hay 4 mandos conectados, ignorando nueva conexion.");
        return;
    }

    memcpy(pad->bdAddr, addr, 6);
    pad->padType = (padType != BT_PAD_UNKNOWN) ? padType
                 : BtHid_DetectPadType(name, 0, 0, (addrType != BT360_ADDR_CLASSIC));
    if (name != NULL && name[0]) {
        size_t l = strlen(name);
        if (l >= BT360_IPC_NAME_LEN) l = BT360_IPC_NAME_LEN - 1u;
        memcpy(pad->name, name, l);
        pad->name[l] = '\0';
    }

    if (addrType == BT360_ADDR_CLASSIC) {
        /* Pause background A2DP auto-reconnect so HCI radio & sdp_client stay 100% free for DS4 / Classic HID! */
        g_audioAutoConnPausedUntil = GetTickCount() + 25000u;
        pad->isBle    = FALSE;
        pad->addrType = BD_ADDR_TYPE_ACL;
        BtLog_Printf("BT360: Conectando Classic HID a %02X:%02X:%02X:%02X:%02X:%02X (%s)...",
                     addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                     BtHid_PadTypeName(pad->padType));
        st = hid_host_connect(pad->bdAddr, HID_PROTOCOL_MODE_REPORT, &pad->hidCid);
        if (st != ERROR_CODE_SUCCESS) {
            BtLog_Printf("BT360: hid_host_connect fallo status=0x%02X", (unsigned)st);
            free_active_pad(pad);
        }
    } else {
        pad->isBle    = TRUE;
        pad->addrType = (addrType == BT360_ADDR_LE_RANDOM) ? BD_ADDR_TYPE_LE_RANDOM : BD_ADDR_TYPE_LE_PUBLIC;
        BtLog_Printf("BT360: Conectando BLE HOGP a %02X:%02X:%02X:%02X:%02X:%02X (%s)...",
                     addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                     BtHid_PadTypeName(pad->padType));
        st = gap_connect(pad->bdAddr, pad->addrType);
        if (st != ERROR_CODE_SUCCESS) {
            BtLog_Printf("BT360: gap_connect(BLE) fallo status=0x%02X", (unsigned)st);
            free_active_pad(pad);
        }
    }
}

/* Send controller-specific post-connect handshake (DualSense 0x05, DS4 0x02, Switch Pro 0x03 0x30, DS3 0xF4) */
static VOID send_classic_pad_init(BT_ACTIVE_PAD* pad) {
    if (pad == NULL || pad->isBle || pad->initReportSent) {
        return;
    }

    if (pad->padType == BT_PAD_DUALSENSE) {
        pad->initReportSent = TRUE;
        BtLog_Printf("BT360: DualSense -> solicitando Feature Report 0x05 (modo reporte 0x31)...");
        hid_host_send_get_report(pad->hidCid, HID_REPORT_TYPE_FEATURE, 0x05u);
    } else if (pad->padType == BT_PAD_DS4) {
        uint8_t st = hid_host_send_get_report(pad->hidCid, HID_REPORT_TYPE_FEATURE, 0x02u);
        BtLog_Printf("BT360: DualShock 4 -> solicitando Feature Report 0x02 (modo reporte 0x11) st=0x%02X...", (unsigned)st);
        if (st == ERROR_CODE_SUCCESS) {
            pad->initReportSent = TRUE;
        }
    } else if (pad->padType == BT_PAD_SWITCH_PRO) {
        uint8_t modeArg = 0x30u;
        uint16_t len = BtHid_BuildSwitchProSubcmd(g_outReportBuf, sizeof(g_outReportBuf),
                                                  pad->switchCounter++, 0x03u, &modeArg, 1u);
        pad->initReportSent = TRUE;
        if (len > 1u) {
            BtLog_Printf("BT360: Switch Pro -> enviando subcomando 0x03 0x30 (Full Mode 60Hz)...");
            hid_host_send_report(pad->hidCid, g_outReportBuf[0], &g_outReportBuf[1], (uint8_t)(len - 1u));
        }
    } else if (pad->padType == BT_PAD_DS3) {
        static const uint8_t ds3Enable[4] = { 0x42u, 0x03u, 0x00u, 0x00u };
        uint8_t st = hid_host_send_set_report(pad->hidCid, HID_REPORT_TYPE_FEATURE, 0xF4u, ds3Enable, 4u);
        BtLog_Printf("BT360: DualShock 3 -> enviando Feature Report 0xF4 (42 03 00 00) st=0x%02X...", (unsigned)st);
        if (st == ERROR_CODE_SUCCESS) {
            pad->initReportSent = TRUE;
        }
    } else if (pad->padType == BT_PAD_WIIU_PRO) {
        static const uint8_t wiiuMode[2] = { 0x00u, 0x35u }; /* Report 0x12: continuous extension mode 0x35 */
        pad->initReportSent = TRUE;
        BtLog_Printf("BT360: Wii U Pro -> activando modo reporte 0x35...");
        hid_host_send_report(pad->hidCid, 0x12u, wiiuMode, 2u);
    }
}

/* --- BTstack Event Handlers (all run strictly at PASSIVE_LEVEL on worker thread!) --- */
static void hid_host_event_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    uint8_t  subevent;
    uint16_t cid;
    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET || hci_event_packet_get_type(packet) != HCI_EVENT_HID_META) {
        return;
    }

    subevent = hci_event_hid_meta_get_subevent_code(packet);

    switch (subevent) {
        case HID_SUBEVENT_INCOMING_CONNECTION: {
            bd_addr_t addr;
            BT_ACTIVE_PAD* pad;
            /* Pause background A2DP auto-reconnect while an incoming controller (DS4/DS3) completes L2CAP+SDP! */
            g_audioAutoConnPausedUntil = GetTickCount() + 20000u;
            cid = hid_subevent_incoming_connection_get_hid_cid(packet);
            hid_subevent_incoming_connection_get_address(packet, addr);
            BtLog_Printf("HID: Conexion entrante de %02X:%02X:%02X:%02X:%02X:%02X (cid=%u)",
                         addr[0], addr[1], addr[2], addr[3], addr[4], addr[5], (unsigned)cid);
            pad = find_pad_by_addr(addr);
            if (pad == NULL) {
                pad = alloc_active_pad();
                if (pad != NULL) {
                    const BT_PAIRED_ENTRY* pe = paired_db_find(addr);
                    memcpy(pad->bdAddr, addr, 6);
                    pad->isBle    = FALSE;
                    pad->addrType = BD_ADDR_TYPE_ACL;
                    if (pe != NULL && pe->padType != (uint8_t)BT_PAD_UNKNOWN) {
                        pad->padType = (BT360_PAD_TYPE)pe->padType;
                        memcpy(pad->name, pe->name, BT360_IPC_NAME_LEN);
                    } else if (g_ds4PairedValid && memcmp(addr, g_ds4PairedAddr, 6) == 0) {
                        pad->padType = BT_PAD_DS4;
                    } else if (g_ds3RecentlyPaired) {
                        pad->padType = BT_PAD_DS3;
                        g_ds3RecentlyPaired = FALSE;
                    } else {
                        pad->padType = BT_PAD_GENERIC_HID;
                    }
                }
            }
            if (pad != NULL) {
                pad->hidCid = cid;
                hid_host_accept_connection(cid, HID_PROTOCOL_MODE_REPORT);
                gap_remote_name_request(addr, 0, 0);
            } else {
                hid_host_decline_connection(cid);
            }
            break;
        }

        case HID_SUBEVENT_CONNECTION_OPENED: {
            uint8_t status = hid_subevent_connection_opened_get_status(packet);
            BT_ACTIVE_PAD* pad;
            cid = hid_subevent_connection_opened_get_hid_cid(packet);
            pad = find_pad_by_cid(cid, FALSE);

            if (status != ERROR_CODE_SUCCESS) {
                BtLog_Printf("HID: Conexion cid=%u fallo status=0x%02X", (unsigned)cid, (unsigned)status);
                if (pad != NULL) {
                    mark_addr_failed(pad->bdAddr);
                    free_active_pad(pad);
                }
                if (g_resumeScanOnFail && !g_scanning && g_btstackWorking) {
                    DWORD now = GetTickCount();
                    if ((int32_t)(g_scanEndTick - now) > 3000) {
                        DWORD remSec = (g_scanEndTick - now) / 1000u;
                        BtLog_Printf("BT360: Reanudando escaneo (%lu s restantes) tras fallo...", (unsigned long)remSec);
                        g_scanning          = TRUE;
                        g_autoConnectOnScan = TRUE;
                        gap_inquiry_start(8u);
                        gap_start_scan();
                    }
                }
                break;
            }

            if (pad != NULL) {
                hci_con_handle_t conHandle = hid_subevent_connection_opened_get_con_handle(packet);
                if (conHandle != HCI_CON_HANDLE_INVALID) {
                    pad->conHandle = conHandle;
                }
                g_resumeScanOnFail = FALSE;
                pad->xinputSlot = BtXInput_AttachSlot(&pad->userIndex);
                if (pad->xinputSlot >= 0) {
                    BtXInput_SetSlotMeta(pad->xinputSlot, pad->bdAddr, FALSE, (uint8_t)pad->padType,
                                         pad->name[0] ? pad->name : BtHid_PadTypeName(pad->padType));
                }
                BtLog_Printf("HID: Conectado cid=%u handle=0x%04X tipo=%s -> XInput Jugador %u",
                             (unsigned)cid, (unsigned)pad->conHandle, BtHid_PadTypeName(pad->padType),
                             (unsigned)(pad->userIndex + 1u));
                if (pad->name[0] == '\0') {
                    gap_remote_name_request(pad->bdAddr, 0, 0);
                }
                if (pad->xinputSlot >= 0) {
                    notify_pad_connected(pad->userIndex, pad->padType);
                }
                paired_db_upsert(pad->bdAddr, BT360_ADDR_CLASSIC, BT360_DEV_CLASS_GAMEPAD,
                                 (uint8_t)pad->padType, pad->name);
            }
            break;
        }

        case HID_SUBEVENT_DESCRIPTOR_AVAILABLE: {
            BT_ACTIVE_PAD* pad;
            const uint8_t* desc;
            uint16_t       descLen;
            cid = hid_subevent_descriptor_available_get_hid_cid(packet);
            pad = find_pad_by_cid(cid, FALSE);
            if (pad != NULL) {
                desc    = hid_descriptor_storage_get_descriptor_data(cid);
                descLen = hid_descriptor_storage_get_descriptor_len(cid);

                /* Exact 148-byte DualShock 3 / SIXAXIS HID descriptor fingerprint */
                if (pad->padType == BT_PAD_GENERIC_HID && desc != NULL && descLen == 148u &&
                    desc[0] == 0x05u && desc[1] == 0x01u && desc[2] == 0x09u && desc[3] == 0x04u &&
                    desc[8] == 0x85u && desc[9] == 0x01u) {
                    pad->padType = BT_PAD_DS3;
                    BtLog_Printf("HID: Huella de descriptor 148 B -> DualShock 3 detectado!");
                }
                /* DualShock 4 HID descriptor fingerprint (471/507 B, Usage Gamepad 0x05, Report 0x01) */
                if (pad->padType == BT_PAD_GENERIC_HID && desc != NULL && descLen >= 400u &&
                    desc[0] == 0x05u && desc[1] == 0x01u && desc[2] == 0x09u && desc[3] == 0x05u &&
                    desc[6] == 0x85u && desc[7] == 0x01u) {
                    pad->padType = BT_PAD_DS4;
                    BtLog_Printf("HID: Huella de descriptor %u B -> DualShock 4 detectado!", (unsigned)descLen);
                }

                BtLog_Printf("HID: Descriptor listo cid=%u (len=%u) tipo=%s",
                             (unsigned)cid, (unsigned)descLen,
                             BtHid_PadTypeName(pad->padType));
                pad->descriptorReady = TRUE;
                send_classic_pad_init(pad);
                /* DualShock 4 ONLY (never touch DS3!): send Output Report 0x11 (with CRC-32 0xA2)
                 * immediately once SDP is complete so DS4 switches lightbar to Xbox green and keeps
                 * the link alive. NEVER call gap_request_security_level(LEVEL_2) post-L2CAP: DS4
                 * rejects it with status 0x0D (Pairing Not Allowed) and stalls CSR8510 EP0! */
                if (pad->padType == BT_PAD_DS4 && !pad->ds3LedSent) {
                    uint16_t len = BtHid_BuildDs4Rumble(g_outReportBuf, sizeof(g_outReportBuf), 0u, 0u);
                    pad->ds3LedSent = TRUE;
                    if (len > 1u) {
                        BtLog_Printf("BT360: DualShock 4 -> enviando Output Report 0x11 (LED verde Xbox + CRC-32 0xA2)...");
                        hid_host_send_report(pad->hidCid, g_outReportBuf[0],
                                             &g_outReportBuf[1], (uint8_t)(len - 1u));
                    }
                }
            }
            break;
        }

        case HID_SUBEVENT_GET_REPORT_RESPONSE: {
            BT_ACTIVE_PAD* pad;
            cid = hid_subevent_get_report_response_get_hid_cid(packet);
            pad = find_pad_by_cid(cid, FALSE);
            BtLog_Printf("HID: GET_REPORT_RESPONSE cid=%u status=%u",
                         (unsigned)cid,
                         (unsigned)hid_subevent_get_report_response_get_handshake_status(packet));
            if (pad != NULL && pad->padType == BT_PAD_DS4 && !pad->ds3LedSent) {
                uint16_t len = BtHid_BuildDs4Rumble(g_outReportBuf, sizeof(g_outReportBuf), 0u, 0u);
                pad->ds3LedSent = TRUE;
                if (len > 1u) {
                    BtLog_Printf("BT360: DualShock 4 -> encendiendo barra LED verde Xbox (Output 0x11)...");
                    hid_host_send_report(pad->hidCid, g_outReportBuf[0],
                                         &g_outReportBuf[1], (uint8_t)(len - 1u));
                }
            }
            break;
        }

        case HID_SUBEVENT_SET_REPORT_RESPONSE: {
            BT_ACTIVE_PAD* pad;
            cid = hid_subevent_set_report_response_get_hid_cid(packet);
            pad = find_pad_by_cid(cid, FALSE);
            BtLog_Printf("HID: SET_REPORT_RESPONSE cid=%u status=%u",
                         (unsigned)cid,
                         (unsigned)hid_subevent_set_report_response_get_handshake_status(packet));
            if (pad != NULL && pad->padType == BT_PAD_DS3 && !pad->ds3LedSent) {
                uint16_t len = BtHid_BuildDs3LedRumble(g_outReportBuf, sizeof(g_outReportBuf),
                                                       pad->userIndex, 0u, 0u);
                pad->ds3LedSent = TRUE;
                if (len > 1u) {
                    BtLog_Printf("BT360: DualShock 3 -> activando LED Jugador %u...",
                                 (unsigned)(pad->userIndex + 1u));
                    hid_host_send_report(pad->hidCid, g_outReportBuf[0],
                                         &g_outReportBuf[1], (uint8_t)(len - 1u));
                }
            }
            break;
        }

        case HID_SUBEVENT_CONNECTION_CLOSED: {
            BT_ACTIVE_PAD* pad;
            cid = hid_subevent_connection_closed_get_hid_cid(packet);
            pad = find_pad_by_cid(cid, FALSE);
            if (pad != NULL) {
                BtLog_Printf("HID: Mando desconectado cid=%u (%s) -> manteniendo modo conectable para reconexion PS",
                             (unsigned)cid, BtHid_PadTypeName(pad->padType));
                free_active_pad(pad);
                gap_connectable_control(1);
                BtXInput_Notify(L"BT360: Bluetooth controller disconnected");
            }
            break;
        }

        case HID_SUBEVENT_REPORT: {
            const uint8_t* report    = hid_subevent_report_get_report(packet);
            uint16_t       reportLen = hid_subevent_report_get_report_len(packet);
            BT_ACTIVE_PAD* pad;
            cid = hid_subevent_report_get_hid_cid(packet);
            pad = find_pad_by_cid(cid, FALSE);
            if (pad != NULL && pad->xinputSlot >= 0 && report != NULL && reportLen > 0) {
                XINPUT_GAMEPAD gp;
                BOOL           guide = FALSE;
                const uint8_t* desc    = hid_descriptor_storage_get_descriptor_data(cid);
                uint16_t       descLen = hid_descriptor_storage_get_descriptor_len(cid);

                /* BTstack hid_host prepends 0xA1 (HID DATA | INPUT) header byte on Classic reports! */
                if (report[0] == 0xA1u && reportLen > 1u) {
                    report++;
                    reportLen--;
                }

                /* Auto-detect Sony/Switch from report ID if name was not yet resolved */
                if (pad->padType == BT_PAD_GENERIC_HID) {
                    if (report[0] == 0x31u && reportLen >= 70u)      pad->padType = BT_PAD_DUALSENSE;
                    else if (report[0] == 0x11u && reportLen >= 70u) pad->padType = BT_PAD_DS4;
                    else if (report[0] == 0x01u && reportLen == 10u) {
                        pad->padType = BT_PAD_DS4;
                        send_classic_pad_init(pad);
                    }
                    else if (report[0] == 0x30u && reportLen >= 48u) pad->padType = BT_PAD_SWITCH_PRO;
                    else if (report[0] == 0x01u && reportLen >= 49u) pad->padType = BT_PAD_DS3;
                }

                if (!pad->firstReportLogged) {
                    pad->firstReportLogged = TRUE;
                    BtLog_Printf("HID: Primer reporte cid=%u id=0x%02X len=%u tipo=%s -> J%u [%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X]",
                                 (unsigned)cid, (unsigned)report[0], (unsigned)reportLen,
                                 BtHid_PadTypeName(pad->padType), (unsigned)(pad->userIndex + 1u),
                                 (unsigned)(reportLen > 0  ? report[0]  : 0),
                                 (unsigned)(reportLen > 1  ? report[1]  : 0),
                                 (unsigned)(reportLen > 2  ? report[2]  : 0),
                                 (unsigned)(reportLen > 3  ? report[3]  : 0),
                                 (unsigned)(reportLen > 4  ? report[4]  : 0),
                                 (unsigned)(reportLen > 5  ? report[5]  : 0),
                                 (unsigned)(reportLen > 6  ? report[6]  : 0),
                                 (unsigned)(reportLen > 7  ? report[7]  : 0),
                                 (unsigned)(reportLen > 8  ? report[8]  : 0),
                                 (unsigned)(reportLen > 9  ? report[9]  : 0),
                                 (unsigned)(reportLen > 10 ? report[10] : 0));
                }

                if (BtHid_ParseReport(pad->padType, report, reportLen, desc, descLen, &gp, &guide)) {
                    BtXInput_UpdateState(pad->xinputSlot, &gp, guide);
                }
            }
            break;
        }

        default:
            break;
    }
}

static void hids_host_event_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    uint8_t  subevent;
    uint16_t hidsCid;
    (void)channel;
    (void)size;

    /* BTstack hids_host.c:686 passes packet_type == HCI_EVENT_GATTSERVICE_META for HID_REPORT! */
    if ((packet_type != HCI_EVENT_PACKET && packet_type != HCI_EVENT_GATTSERVICE_META) ||
        hci_event_packet_get_type(packet) != HCI_EVENT_GATTSERVICE_META) {
        return;
    }

    subevent = hci_event_gattservice_meta_get_subevent_code(packet);

    switch (subevent) {
        case GATTSERVICE_SUBEVENT_HID_SERVICE_CONNECTED: {
            uint8_t status = gattservice_subevent_hid_service_connected_get_status(packet);
            BT_ACTIVE_PAD* pad;
            hidsCid = gattservice_subevent_hid_service_connected_get_hids_cid(packet);
            pad = find_pad_by_cid(hidsCid, TRUE);

            if (status != ERROR_CODE_SUCCESS) {
                BtLog_Printf("HIDS BLE: Conexion cid=%u fallo status=0x%02X",
                             (unsigned)hidsCid, (unsigned)status);
                if (pad != NULL) {
                    free_active_pad(pad);
                }
                break;
            }

            if (pad != NULL) {
                g_resumeScanOnFail = FALSE;
                pad->xinputSlot = BtXInput_AttachSlot(&pad->userIndex);
                if (pad->xinputSlot >= 0) {
                    BtXInput_SetSlotMeta(pad->xinputSlot, pad->bdAddr, FALSE, (uint8_t)pad->padType,
                                         pad->name[0] ? pad->name : BtHid_PadTypeName(pad->padType));
                }
                /* NOTE: hids_host_connect() ALREADY enabled all report notifications; calling
                 * hids_host_enable_notifications() again creates a circular linked-list loop! */
                BtLog_Printf("HIDS BLE: Mando %s conectado cid=%u -> Jugador %u",
                             BtHid_PadTypeName(pad->padType),
                             (unsigned)hidsCid, (unsigned)(pad->userIndex + 1u));
                if (pad->xinputSlot >= 0) {
                    notify_pad_connected(pad->userIndex, pad->padType);
                }
                paired_db_upsert(pad->bdAddr,
                                 (pad->addrType == BD_ADDR_TYPE_LE_RANDOM) ? BT360_ADDR_LE_RANDOM : BT360_ADDR_LE_PUBLIC,
                                 BT360_DEV_CLASS_GAMEPAD, (uint8_t)pad->padType, pad->name);
            }
            break;
        }

        case GATTSERVICE_SUBEVENT_HID_REPORT: {
            const uint8_t* report    = gattservice_subevent_hid_report_get_report(packet);
            uint16_t       reportLen = gattservice_subevent_hid_report_get_report_len(packet);
            BT_ACTIVE_PAD* pad;
            hidsCid = gattservice_subevent_hid_report_get_hids_cid(packet);
            pad = find_pad_by_cid(hidsCid, TRUE);
            if (pad != NULL && pad->xinputSlot >= 0 && report != NULL && reportLen > 0) {
                XINPUT_GAMEPAD gp;
                BOOL           guide = FALSE;
                const uint8_t* desc    = hids_host_descriptor_storage_get_descriptor_data(hidsCid, 0);
                uint16_t       descLen = hids_host_descriptor_storage_get_descriptor_len(hidsCid, 0);
                if (!pad->firstReportLogged) {
                    pad->firstReportLogged = TRUE;
                    BtLog_Printf("HIDS BLE: Primer reporte cid=%u id=0x%02X len=%u desc=%u -> J%u [%02X %02X %02X %02X %02X %02X %02X %02X %02X %02X]",
                                 (unsigned)hidsCid, (unsigned)report[0], (unsigned)reportLen,
                                 (unsigned)descLen, (unsigned)(pad->userIndex + 1u),
                                 (unsigned)(reportLen > 0 ? report[0] : 0),
                                 (unsigned)(reportLen > 1 ? report[1] : 0),
                                 (unsigned)(reportLen > 2 ? report[2] : 0),
                                 (unsigned)(reportLen > 3 ? report[3] : 0),
                                 (unsigned)(reportLen > 4 ? report[4] : 0),
                                 (unsigned)(reportLen > 5 ? report[5] : 0),
                                 (unsigned)(reportLen > 6 ? report[6] : 0),
                                 (unsigned)(reportLen > 7 ? report[7] : 0),
                                 (unsigned)(reportLen > 8 ? report[8] : 0),
                                 (unsigned)(reportLen > 9 ? report[9] : 0));
                }

                if (BtHid_ParseReport(pad->padType, report, reportLen, desc, descLen, &gp, &guide)) {
                    BtXInput_UpdateState(pad->xinputSlot, &gp, guide);
                }
            }
            break;
        }

        default:
            break;
    }
}

static void sm_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    uint8_t event;
    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    event = hci_event_packet_get_type(packet);
    switch (event) {
        case SM_EVENT_JUST_WORKS_REQUEST:
            sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
            break;

        case SM_EVENT_NUMERIC_COMPARISON_REQUEST:
            sm_numeric_comparison_confirm(sm_event_numeric_comparison_request_get_handle(packet));
            break;

        case SM_EVENT_PAIRING_COMPLETE:
        case SM_EVENT_REENCRYPTION_COMPLETE: {
            hci_con_handle_t handle = (event == SM_EVENT_PAIRING_COMPLETE)
                                    ? sm_event_pairing_complete_get_handle(packet)
                                    : sm_event_reencryption_complete_get_handle(packet);
            uint8_t status = (event == SM_EVENT_PAIRING_COMPLETE)
                           ? sm_event_pairing_complete_get_status(packet)
                           : sm_event_reencryption_complete_get_status(packet);
            BT_ACTIVE_PAD* pad = find_pad_by_con_handle(handle);
            BtLog_Printf("BLE SM: %s handle=0x%04X status=0x%02X",
                         (event == SM_EVENT_PAIRING_COMPLETE) ? "Pairing" : "Reencryption",
                         (unsigned)handle, (unsigned)status);
            if (pad != NULL && pad->isBle && status == ERROR_CODE_PIN_OR_KEY_MISSING && pad->hidCid == 0) {
                BtLog_Printf("BLE SM: Llave obsoleta (0x06) -> borrando bonding y re-emparejando...");
                gap_delete_bonding(pad->addrType, pad->bdAddr);
                sm_request_pairing(handle);
                break;
            }
            if (pad != NULL && pad->isBle && status == ERROR_CODE_SUCCESS && pad->hidCid == 0) {
                uint8_t st = hids_host_connect(handle, hids_host_event_handler,
                                               HID_PROTOCOL_MODE_REPORT, &pad->hidCid);
                if (st != ERROR_CODE_SUCCESS) {
                    BtLog_Printf("BLE SM: hids_host_connect fallo 0x%02X", (unsigned)st);
                }
            }
            break;
        }

        default:
            break;
    }
}

static void hci_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    uint8_t event;
    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    event = hci_event_packet_get_type(packet);

    switch (event) {
        case BTSTACK_EVENT_STATE: {
            uint8_t state = btstack_event_state_get_state(packet);
            if (state == HCI_STATE_WORKING) {
                g_btstackWorking = TRUE;
                gap_local_bd_addr(g_localBdAddr);
                g_localBdValid = TRUE;
                BtUsb_SetLocalBdAddr(g_localBdAddr);
                BtAudio_OnBtStackReady();

                BtLog_Printf("============================================================");
                BtLog_Printf("BTSTACK OPERATIVO! Local BD_ADDR = %02X:%02X:%02X:%02X:%02X:%02X",
                             g_localBdAddr[0], g_localBdAddr[1], g_localBdAddr[2],
                             g_localBdAddr[3], g_localBdAddr[4], g_localBdAddr[5]);
                BtLog_Printf("============================================================");

                BtXInput_Notify(L"BT360: Bluetooth dongle ready");
                g_pageTimeoutSet = FALSE; /* Applied safely in TickPassive once HCI command slot is free */

                /* Only run initial boot scan if NO devices are paired yet; otherwise stay immediately connectable! */
                if (!g_initialAutoScanDone) {
                    g_initialAutoScanDone = TRUE;
                    if (paired_db_count() == 0u) {
                        BtLog_Printf("BT360: Sin dispositivos guardados -> auto-escaneo inicial (30 s)...");
                        host_start_scan_internal(30u, TRUE);
                    } else {
                        gap_connectable_control(1);
                        gap_discoverable_control(1);
                        BtLog_Printf("BT360: %lu dispositivos guardados -> modo conectable/reconexion inmediata activo.",
                                     (unsigned long)paired_db_count());
                    }
                }
            } else if (state == HCI_STATE_OFF) {
                g_btstackWorking = FALSE;
            }
            break;
        }

        case GAP_EVENT_INQUIRY_RESULT: {
            bd_addr_t addr;
            uint32_t  cod;
            int8_t    rssi = 0;
            uint8_t   psrm = 0;
            uint16_t  clkOff = 0;
            char      name[BT360_IPC_NAME_LEN];
            BOOL      isPeripheral;
            BT360_PAD_TYPE padType;

            gap_event_inquiry_result_get_bd_addr(packet, addr);
            cod    = gap_event_inquiry_result_get_class_of_device(packet);
            psrm   = gap_event_inquiry_result_get_page_scan_repetition_mode(packet);
            clkOff = gap_event_inquiry_result_get_clock_offset(packet);
            if (gap_event_inquiry_result_get_rssi_available(packet)) {
                rssi = (int8_t)gap_event_inquiry_result_get_rssi(packet);
            }
            memset(name, 0, sizeof(name));
            if (gap_event_inquiry_result_get_name_available(packet)) {
                uint8_t nl = gap_event_inquiry_result_get_name_len(packet);
                if (nl >= sizeof(name)) nl = (uint8_t)(sizeof(name) - 1u);
                memcpy(name, gap_event_inquiry_result_get_name(packet), nl);
            }

            isPeripheral = (((cod >> 8) & 0x1Fu) == 0x05u) ? TRUE : FALSE; /* Major Class: Peripheral */
            {
                BOOL isAudio = ((((cod >> 8) & 0x1Fu) == 0x04u) ||
                                ((cod & 0x200000u) != 0u) ||
                                ((cod & 0x040000u) != 0u) ||
                                is_audio_name(name)) ? TRUE : FALSE;
                BOOL isNew;
                padType = isAudio ? BT_PAD_UNKNOWN : BtHid_DetectPadType(name, 0, 0, FALSE);
                isNew = upsert_discovered(addr, BT360_ADDR_CLASSIC, rssi, name, padType,
                                          isAudio ? BT360_DEV_CLASS_AUDIO : BT360_DEV_CLASS_GAMEPAD);

                if (isNew) {
                    BtLog_Printf("SCAN Classic %s: %02X:%02X:%02X:%02X:%02X:%02X CoD=0x%06lX RSSI=%d '%s'",
                                 isAudio ? "[AUDIO]" : "[MANDO]",
                                 addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                                 (unsigned long)cod, (int)rssi, name);
                    if (name[0] == '\0') {
                        enqueue_rnr(addr, psrm, clkOff);
                    }
                }

                /* NEVER open Audio/Video devices as HID! Only auto-connect Gamepads/Peripherals. */
                if (!isAudio && g_scanning && g_autoConnectOnScan && (isPeripheral || is_gamepad_name(name))) {
                    if (is_addr_in_cooldown(addr)) {
                        BtLog_Printf("SCAN Classic: Omitiendo %02X:%02X:%02X:%02X:%02X:%02X (en cooldown tras fallo previo)",
                                     addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
                    } else {
                        BtLog_Printf("SCAN Classic: Mando detectado %02X:%02X:%02X:%02X:%02X:%02X CoD=0x%06lX '%s'",
                                     addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                                     (unsigned long)cod, name);
                        host_stop_scan_internal();
                        host_connect_device_internal(addr, BT360_ADDR_CLASSIC, name, padType);
                    }
                }
            }
            break;
        }

        case GAP_EVENT_INQUIRY_COMPLETE: {
            if (g_scanning && g_btstackWorking && g_scanPhase != SCAN_PHASE_BLE) {
                DWORD now = GetTickCount();
                if ((int32_t)(g_scanEndTick - now) > 1500) {
                    g_scanPhase        = SCAN_PHASE_BLE;
                    g_scanPhaseEndTick = now + 8000u;
                    BtLog_Printf("SCAN: Fase Classic GIAC terminada -> iniciando fase BLE 100%% + RNR (8 s)...");
                    gap_set_scan_duplicate_filter(false);
                    gap_set_scan_params(1, 0x0060, 0x0060, 0);
                    gap_start_scan();
                    pump_next_rnr();
                }
            }
            break;
        }

        case GAP_EVENT_ADVERTISING_REPORT: {
            bd_addr_t      addr;
            uint8_t        addrType;
            int8_t         rssi;
            uint8_t        dataLen;
            const uint8_t* data;
            ad_context_t   ctx;
            char           name[BT360_IPC_NAME_LEN];
            const char*    mfgAudioLabel = NULL;
            uint8_t        adFlags       = 0;
            BOOL           hasFlags      = FALSE;
            BOOL           hasHidService = FALSE;
            BOOL           isGamepadApp  = FALSE;
            BOOL           hasAudioUuid  = FALSE;
            BOOL           isAudioApp    = FALSE;

            gap_event_advertising_report_get_address(packet, addr);
            addrType = gap_event_advertising_report_get_address_type(packet);
            rssi     = (int8_t)gap_event_advertising_report_get_rssi(packet);
            dataLen  = gap_event_advertising_report_get_data_length(packet);
            data     = gap_event_advertising_report_get_data(packet);
            memset(name, 0, sizeof(name));

            for (ad_iterator_init(&ctx, dataLen, data); ad_iterator_has_more(&ctx); ad_iterator_next(&ctx)) {
                uint8_t adType = ad_iterator_get_data_type(&ctx);
                uint8_t adLen  = ad_iterator_get_data_len(&ctx);
                const uint8_t* adData = ad_iterator_get_data(&ctx);

                if (adType == BLUETOOTH_DATA_TYPE_FLAGS && adLen >= 1u) {
                    adFlags  = adData[0];
                    hasFlags = TRUE;
                } else if (adType == BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME ||
                           adType == BLUETOOTH_DATA_TYPE_SHORTENED_LOCAL_NAME) {
                    uint8_t nl = (adLen >= sizeof(name)) ? (uint8_t)(sizeof(name) - 1u) : adLen;
                    memcpy(name, adData, nl);
                    name[nl] = '\0';
                } else if (adType == BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS ||
                           adType == BLUETOOTH_DATA_TYPE_INCOMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS) {
                    uint8_t off;
                    for (off = 0; (uint8_t)(off + 1u) < adLen; off = (uint8_t)(off + 2u)) {
                        uint16_t uuid16 = little_endian_read_16(adData, off);
                        if (uuid16 == ORG_BLUETOOTH_SERVICE_HUMAN_INTERFACE_DEVICE) {
                            hasHidService = TRUE;
                        } else if (uuid16 == 0x110Bu || uuid16 == 0x110Du || uuid16 == 0x111Eu ||
                                   uuid16 == 0x1108u || uuid16 == 0xFE2Cu || uuid16 == 0xFDDFu ||
                                   uuid16 == 0x184Eu || uuid16 == 0x1853u || uuid16 == 0xFE03u ||
                                   uuid16 == 0xFDE2u) {
                            hasAudioUuid = TRUE;
                        }
                    }
                } else if (adType == BLUETOOTH_DATA_TYPE_SERVICE_DATA_16_BIT_UUID && adLen >= 2u) {
                    uint16_t uuid16 = little_endian_read_16(adData, 0);
                    if (uuid16 == 0xFE2Cu || uuid16 == 0xFDDFu || uuid16 == 0x110Bu ||
                        uuid16 == 0x110Du || uuid16 == 0x184Eu || uuid16 == 0x1853u) {
                        hasAudioUuid = TRUE;
                        if (uuid16 == 0xFE2Cu && mfgAudioLabel == NULL) {
                            mfgAudioLabel = "Audio Bluetooth (Fast Pair)";
                        }
                    }
                } else if (adType == BLUETOOTH_DATA_TYPE_MANUFACTURER_SPECIFIC_DATA && adLen >= 2u) {
                    uint16_t compId = little_endian_read_16(adData, 0);
                    if (compId == 0x004Cu && adLen >= 4u && adData[2] == 0x07u) {
                        /* Apple Proximity Pairing (AirPods / Beats) */
                        hasAudioUuid  = TRUE;
                        mfgAudioLabel = "Apple Audio / AirPods";
                    } else if (compId == 0x0057u) {
                        hasAudioUuid  = TRUE;
                        mfgAudioLabel = "JBL / Harman Audio";
                    } else if (compId == 0x012Du) {
                        hasAudioUuid  = TRUE;
                        mfgAudioLabel = "Sony Audio";
                    } else if (compId == 0x009Eu) {
                        hasAudioUuid  = TRUE;
                        mfgAudioLabel = "Bose Audio";
                    } else if (compId == 0x038Fu) {
                        hasAudioUuid  = TRUE;
                        mfgAudioLabel = "Xiaomi / Redmi Audio";
                    } else if (compId == 0x08B7u) {
                        hasAudioUuid  = TRUE;
                        mfgAudioLabel = "Soundcore / Anker Audio";
                    }
                } else if (adType == BLUETOOTH_DATA_TYPE_APPEARANCE && adLen >= 2u) {
                    uint16_t app = little_endian_read_16(adData, 0);
                    if (app == 0x03C4u || app == 0x03C3u) { /* Gamepad / Joystick */
                        isGamepadApp = TRUE;
                    } else if ((app >= 0x0840u && app <= 0x0845u) || (app >= 0x0940u && app <= 0x0945u)) {
                        isAudioApp = TRUE;
                    }
                }
            }

            if (!g_autoConnectOnScan && ble_diag_should_log(addr)) {
                BtLog_Printf("SCAN BLE RAW: %02X:%02X:%02X:%02X:%02X:%02X type=%u flags=0x%02X len=%u name='%s' ad=[%02X %02X %02X %02X %02X %02X %02X %02X]",
                             addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                             (unsigned)addrType, (unsigned)adFlags, (unsigned)dataLen, name,
                             (unsigned)(dataLen > 0 ? data[0] : 0), (unsigned)(dataLen > 1 ? data[1] : 0),
                             (unsigned)(dataLen > 2 ? data[2] : 0), (unsigned)(dataLen > 3 ? data[3] : 0),
                             (unsigned)(dataLen > 4 ? data[4] : 0), (unsigned)(dataLen > 5 ? data[5] : 0),
                             (unsigned)(dataLen > 6 ? data[6] : 0), (unsigned)(dataLen > 7 ? data[7] : 0));
            }

            if (hasHidService || isGamepadApp || is_gamepad_name(name)) {
                uint8_t ipcType = (addrType == BD_ADDR_TYPE_LE_RANDOM) ? BT360_ADDR_LE_RANDOM : BT360_ADDR_LE_PUBLIC;
                BT360_PAD_TYPE padType = BtHid_DetectPadType(name, 0, 0, TRUE);
                BOOL isNew = upsert_discovered(addr, ipcType, rssi, name, padType, BT360_DEV_CLASS_GAMEPAD);
                if (isNew) {
                    BtLog_Printf("SCAN BLE [MANDO]: %02X:%02X:%02X:%02X:%02X:%02X type=%u RSSI=%d '%s'",
                                 addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                                 (unsigned)addrType, (int)rssi, name);
                }

                /* Only auto-connect BLE devices that explicitly advertise Gamepad appearance or a gamepad name */
                if (g_scanning && g_autoConnectOnScan && (isGamepadApp || is_gamepad_name(name))) {
                    if (!is_addr_in_cooldown(addr)) {
                        BtLog_Printf("SCAN BLE: Mando HOGP detectado %02X:%02X:%02X:%02X:%02X:%02X '%s'",
                                     addr[0], addr[1], addr[2], addr[3], addr[4], addr[5], name);
                        host_stop_scan_internal();
                        host_connect_device_internal(addr, ipcType, name, padType);
                    }
                }
            } else {
                BOOL brEdrSupported = (!hasFlags || ((adFlags & 0x04u) == 0u)) ? TRUE : FALSE;
                BOOL looksLikeAudio = (hasAudioUuid || isAudioApp || is_audio_name(name)) ? TRUE : FALSE;
                const char* finalName = (name[0] != '\0') ? name : mfgAudioLabel;
                /* Show dual-mode audio AND any named BLE device during manual scan!
                 * Named non-audio BLE devices (e.g. Ipega 9067 / generic BLE pads) show up as [BLE] pads! */
                if (looksLikeAudio || (name[0] != '\0' && (brEdrSupported || addrType == BD_ADDR_TYPE_LE_PUBLIC || !g_autoConnectOnScan))) {
                    char taggedName[BT360_IPC_NAME_LEN];
                    uint8_t devCls = looksLikeAudio ? BT360_DEV_CLASS_AUDIO : BT360_DEV_CLASS_GAMEPAD;
                    uint8_t ipcType = looksLikeAudio
                                        ? ((addrType == BD_ADDR_TYPE_LE_PUBLIC || brEdrSupported) ? BT360_ADDR_CLASSIC : BT360_ADDR_LE_RANDOM)
                                        : ((addrType == BD_ADDR_TYPE_LE_RANDOM) ? BT360_ADDR_LE_RANDOM : BT360_ADDR_LE_PUBLIC);
                    if (!looksLikeAudio && !brEdrSupported && finalName != NULL && finalName[0] != '\0') {
                        RtlSnprintf(taggedName, sizeof(taggedName) - 1u, "[BLE] %s", finalName);
                        taggedName[sizeof(taggedName) - 1u] = '\0';
                        finalName = taggedName;
                    }
                    {
                        BOOL isNew = upsert_discovered(addr, ipcType, rssi, finalName,
                                                       looksLikeAudio ? BT_PAD_UNKNOWN : BtHid_DetectPadType(finalName, 0, 0, TRUE),
                                                       devCls);
                        if (isNew) {
                            BtLog_Printf("SCAN BLE [%s]: %02X:%02X:%02X:%02X:%02X:%02X type=%u flags=0x%02X RSSI=%d '%s'",
                                         looksLikeAudio ? "AUDIO" : "MANDO-BLE",
                                         addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                                         (unsigned)addrType, (unsigned)adFlags, (int)rssi, finalName ? finalName : "");
                        }
                    }
                }
            }
            break;
        }

        case HCI_EVENT_CONNECTION_COMPLETE: {
            uint8_t status = hci_event_connection_complete_get_status(packet);
            bd_addr_t addr;
            hci_event_connection_complete_get_bd_addr(packet, addr);
            if (status == ERROR_CODE_SUCCESS) {
                hci_con_handle_t h = hci_event_connection_complete_get_connection_handle(packet);
                BT_ACTIVE_PAD* pad = find_pad_by_addr(addr);
                const BT_PAIRED_ENTRY* pe = paired_db_find(addr);
                if (pad != NULL) {
                    pad->conHandle = h;
                }
                if (pe != NULL && pe->deviceClass == BT360_DEV_CLASS_AUDIO) {
                    memcpy(g_lastIncomingAudioAddr, addr, 6u);
                    g_lastIncomingAudioValid = TRUE;
                }
            }
            break;
        }

        case HCI_EVENT_SIMPLE_PAIRING_COMPLETE: {
            uint8_t st = packet[2];
            bd_addr_t addr;
            reverse_bd_addr(&packet[3], addr);
            BtLog_Printf("BT360: SSP Simple Pairing Complete %02X:%02X:%02X:%02X:%02X:%02X status=0x%02X",
                         addr[0], addr[1], addr[2], addr[3], addr[4], addr[5], (unsigned)st);
            if (st == 0x0Du || st == 0x05u) {
                /* Status 0x0D (Pairing Not Allowed) happens when a DS4 tries PS-button reconnect without a saved Link Key */
                BtXInput_Notify(L"BT360: Hold SHARE+PS on DualShock 4 to pair once");
            }
            break;
        }

        case HCI_EVENT_LINK_KEY_NOTIFICATION: {
            bd_addr_t addr;
            reverse_bd_addr(&packet[2], addr);
            BtLog_Printf("BT360: Link Key guardada en bt360_keys.bin para %02X:%02X:%02X:%02X:%02X:%02X (listo para reconexion automatica)!",
                         addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
            break;
        }

        case HCI_EVENT_LINK_KEY_REQUEST: {
            bd_addr_t addr;
            reverse_bd_addr(&packet[2], addr);
            BtLog_Printf("BT360: Link Key solicitada por %02X:%02X:%02X:%02X:%02X:%02X (respondiendo desde bt360_keys.bin)...",
                         addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
            break;
        }

        case HCI_EVENT_PIN_CODE_REQUEST: {
            bd_addr_t addr;
            hci_event_pin_code_request_get_bd_addr(packet, addr);
            BtLog_Printf("BT360: PIN Code solicitado por %02X:%02X:%02X:%02X:%02X:%02X -> respondiendo '0000'",
                         addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
            gap_pin_code_response(addr, "0000");
            break;
        }

        case HCI_EVENT_REMOTE_NAME_REQUEST_COMPLETE: {
            g_rnrBusy = FALSE;
            if (packet[2] == 0x00u) {
                bd_addr_t addr;
                BT_ACTIVE_PAD* pad;
                const char* rname = (const char*)&packet[9];
                reverse_bd_addr(&packet[3], addr);

                /* Update discovered list name & audio classification */
                {
                    BOOL isAudio = is_audio_name(rname);
                    upsert_discovered(addr, BT360_ADDR_CLASSIC, 0, rname,
                                      isAudio ? BT_PAD_UNKNOWN : BtHid_DetectPadType(rname, 0, 0, FALSE),
                                      isAudio ? BT360_DEV_CLASS_AUDIO : BT360_DEV_CLASS_GAMEPAD);
                    BtLog_Printf("BT360: Nombre remoto %02X:%02X:%02X:%02X:%02X:%02X = '%s' %s",
                                 addr[0], addr[1], addr[2], addr[3], addr[4], addr[5],
                                 rname, isAudio ? "[AUDIO]" : "");
                }

                pad = find_pad_by_addr(addr);
                if (pad != NULL) {
                    size_t nl = strlen(rname);
                    if (nl >= BT360_IPC_NAME_LEN) nl = BT360_IPC_NAME_LEN - 1u;
                    memcpy(pad->name, rname, nl);
                    pad->name[nl] = '\0';
                    pad->padType = BtHid_DetectPadType(pad->name, 0, 0, pad->isBle);
                    if (pad->xinputSlot >= 0) {
                        BtXInput_SetSlotMeta(pad->xinputSlot, pad->bdAddr, FALSE, (uint8_t)pad->padType, pad->name);
                        paired_db_upsert(pad->bdAddr,
                                         pad->isBle ? BT360_ADDR_LE_PUBLIC : BT360_ADDR_CLASSIC,
                                         BT360_DEV_CLASS_GAMEPAD, (uint8_t)pad->padType, pad->name);
                    }
                    /* ONLY send Classic HID init (DS3 0xF4 / DS4 0x02 / Switch 0x03) AFTER SDP/Descriptor is ready!
                     * BTstack hid_host rejects hid_host_send_set_report before HID_HOST_CONNECTION_ESTABLISHED. */
                    if (!pad->isBle && pad->hidCid != 0 && pad->descriptorReady && !pad->initReportSent) {
                        send_classic_pad_init(pad);
                    }
                }
            }
            if (g_scanning && g_scanPhase == SCAN_PHASE_BLE) {
                pump_next_rnr();
            }
            break;
        }

        case HCI_EVENT_LE_META: {
            if (hci_event_le_meta_get_subevent_code(packet) == HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
                uint8_t status = hci_subevent_le_connection_complete_get_status(packet);
                bd_addr_t addr;
                hci_con_handle_t handle = hci_subevent_le_connection_complete_get_connection_handle(packet);
                BT_ACTIVE_PAD* pad;
                hci_subevent_le_connection_complete_get_peer_address(packet, addr);
                pad = find_pad_by_addr(addr);
                if (status == ERROR_CODE_SUCCESS && pad != NULL) {
                    pad->conHandle = handle;
                    BtLog_Printf("BLE: Conectado handle=0x%04X, iniciando SM pairing...", (unsigned)handle);
                    sm_request_pairing(handle);
                } else if (pad != NULL) {
                    BtLog_Printf("BLE: Conexion fallo status=0x%02X", (unsigned)status);
                    free_active_pad(pad);
                }
            }
            break;
        }

        case HCI_EVENT_DISCONNECTION_COMPLETE: {
            hci_con_handle_t handle = hci_event_disconnection_complete_get_connection_handle(packet);
            BT_ACTIVE_PAD* pad = find_pad_by_con_handle(handle);
            if (pad != NULL && pad->isBle) {
                BtLog_Printf("BLE: Mando desconectado handle=0x%04X", (unsigned)handle);
                free_active_pad(pad);
                BtXInput_Notify(L"BT360: BLE controller disconnected");
            }
            if (g_lastIncomingAudioValid && BtAudio_GetState() == BT360_AUDIO_STATE_IDLE && !g_audioManualDisconnect) {
                ULONG k;
                g_lastIncomingAudioValid = FALSE;
                for (k = 0; k < BT_PAIRED_MAX; k++) {
                    if (g_pairedFile.entries[k].inUse &&
                        g_pairedFile.entries[k].deviceClass == BT360_DEV_CLASS_AUDIO &&
                        memcmp(g_pairedFile.entries[k].bdAddr, g_lastIncomingAudioAddr, 6u) == 0) {
                        g_audioAutoConnIdx      = k;
                        g_nextAudioAutoConnTick = GetTickCount() + 800u;
                        BtLog_Printf("AUTO-RECONNECT: '%s' detectado al encender -> conectando en 0.8s!",
                                     g_pairedFile.entries[k].name);
                        break;
                    }
                }
            }
            break;
        }

        default:
            break;
    }
}

static VOID start_btstack_once(VOID) {
    PVOID                 tlvCtx = NULL;
    const btstack_tlv_t*  tlvImpl;

    if (!g_btstackInitialized) {
        btstack_memory_init();
        btstack_run_loop_init(BtPort_GetRunLoop());
        hci_dump_init(BtDump_GetImpl());

        /* Initialize HCI with our Xbox 360 USBD transport (ZERO CSR BCCMD chipset driver!) */
        hci_init(BtUsb_GetTransport(), NULL);

        /* Persistent Link Keys + BLE Bonding stored in /Hdd1/bt360_keys.bin */
        tlvImpl = BtTlv_InitAndLoad(&tlvCtx);
        btstack_tlv_set_instance(tlvImpl, tlvCtx);
        hci_set_link_key_db(btstack_link_key_db_tlv_get_instance(tlvImpl, tlvCtx));
        le_device_db_tlv_configure(tlvImpl, tlvCtx);

        /* Classic L2CAP + HID Host (LEVEL_0 required so DualShock 3 / non-encrypted HID connect!) */
        gap_set_security_level(LEVEL_0);
        l2cap_init();
        hid_host_init(g_hidDescriptorStorage, sizeof(g_hidDescriptorStorage));
        hid_host_register_packet_handler(hid_host_event_handler);

        /* Phase 3: A2DP Source + SDP Server + SBC Encoder + Kernel MEC Audio Capture */
        BtAudio_Init();

        /* BLE Security Manager + GATT Client + HIDS Host (Xbox One S / Series X|S HOGP) */
        sm_init();
        sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
        sm_set_authentication_requirements(SM_AUTHREQ_BONDING);
        gatt_client_init();
        hids_host_init(g_hidsDescriptorStorage, sizeof(g_hidsDescriptorStorage));

        /* GAP settings: INQUIRY_MODE_RSSI_AND_EIR (mode 2 = 257 B EIR packets, now safely fitting in evtAsm[320]!) */
        hci_set_inquiry_mode(INQUIRY_MODE_RSSI_AND_EIR);
        gap_set_local_name("Xbox360-BT360");
        gap_set_class_of_device(0x200508u);
        gap_set_bondable_mode(1);
        gap_ssp_set_io_capability(SSP_IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
        gap_ssp_set_auto_accept(1);
        gap_discoverable_control(1);
        gap_connectable_control(1);

        g_hciEventCb.callback = hci_packet_handler;
        hci_add_event_handler(&g_hciEventCb);

        g_smEventCb.callback = sm_packet_handler;
        sm_add_event_handler(&g_smEventCb);

        g_btstackInitialized = TRUE;
        BtLog_Printf("BTSTACK: Pila inicializada (Classic HID + BLE HOGP + TLV keys).");
    }

    if (!g_btstackPoweredOn) {
        g_btstackPoweredOn = TRUE;
        BtLog_Printf("BTSTACK: Encendiendo controlador (HCI_POWER_ON)...");
        hci_power_control(HCI_POWER_ON);
    }
}

static VOID pump_ipc_commands(VOID) {
    BT_IPC_CMD cmd;
    BOOL       hasCmd;
    KIRQL      oldIrql;

    memset(&cmd, 0, sizeof(cmd));
    for (;;) {
        hasCmd = FALSE;
        oldIrql = KfAcquireSpinLock(&g_ipcLock);
        if (g_ipcTail != g_ipcHead) {
            cmd = g_ipcCmdQ[g_ipcTail];
            g_ipcTail = (g_ipcTail + 1u) % BT_IPC_CMD_QUEUE_CAP;
            hasCmd = TRUE;
        }
        KfReleaseSpinLock(&g_ipcLock, oldIrql);

        if (!hasCmd) {
            break;
        }

        switch (cmd.type) {
            case IPC_CMD_START_SCAN:
                host_start_scan_internal(cmd.arg, FALSE);
                break;
            case IPC_CMD_STOP_SCAN:
                host_stop_scan_internal();
                break;
            case IPC_CMD_CONNECT: {
                BOOL  isAudio = FALSE;
                char  devName[BT360_IPC_NAME_LEN];
                ULONG k;
                memset(devName, 0, sizeof(devName));
                oldIrql = KfAcquireSpinLock(&g_ipcLock);
                for (k = 0; k < g_discoveredCount; k++) {
                    if (memcmp(g_discovered[k].bdAddr, cmd.bdAddr, 6) == 0) {
                        isAudio = (g_discovered[k].deviceClass == BT360_DEV_CLASS_AUDIO) ? TRUE : FALSE;
                        memcpy(devName, g_discovered[k].name, BT360_IPC_NAME_LEN);
                        break;
                    }
                }
                KfReleaseSpinLock(&g_ipcLock, oldIrql);
                if (devName[0] == '\0') {
                    const BT_PAIRED_ENTRY* pe = paired_db_find(cmd.bdAddr);
                    if (pe != NULL) {
                        memcpy(devName, pe->name, BT360_IPC_NAME_LEN);
                        if (pe->deviceClass == BT360_DEV_CLASS_AUDIO) isAudio = TRUE;
                    }
                }
                host_stop_scan_internal();
                if (isAudio) {
                    g_audioManualDisconnect = FALSE;
                    BtAudio_Connect(cmd.bdAddr, devName);
                } else {
                    host_connect_device_internal(cmd.bdAddr, cmd.addrType, devName[0] ? devName : NULL, BT_PAD_UNKNOWN);
                }
                break;
            }
            case IPC_CMD_CONNECT_AUDIO: {
                char  devName[BT360_IPC_NAME_LEN];
                ULONG k;
                memset(devName, 0, sizeof(devName));
                oldIrql = KfAcquireSpinLock(&g_ipcLock);
                for (k = 0; k < g_discoveredCount; k++) {
                    if (memcmp(g_discovered[k].bdAddr, cmd.bdAddr, 6) == 0) {
                        memcpy(devName, g_discovered[k].name, BT360_IPC_NAME_LEN);
                        break;
                    }
                }
                KfReleaseSpinLock(&g_ipcLock, oldIrql);
                if (devName[0] == '\0') {
                    const BT_PAIRED_ENTRY* pe = paired_db_find(cmd.bdAddr);
                    if (pe != NULL) memcpy(devName, pe->name, BT360_IPC_NAME_LEN);
                }
                host_stop_scan_internal();
                g_audioManualDisconnect = FALSE;
                BtAudio_Connect(cmd.bdAddr, devName);
                break;
            }
            case IPC_CMD_DISCONNECT_AUDIO:
                g_audioManualDisconnect = TRUE;
                BtAudio_Disconnect();
                break;
            case IPC_CMD_DISCONNECT: {
                BT_ACTIVE_PAD* pad = find_pad_by_addr(cmd.bdAddr);
                if (pad != NULL) {
                    if (pad->isBle) {
                        if (pad->hidCid) hids_host_disconnect(pad->hidCid);
                        if (pad->conHandle) gap_disconnect(pad->conHandle);
                    } else if (pad->hidCid) {
                        hid_host_disconnect(pad->hidCid);
                    }
                    free_active_pad(pad);
                }
                break;
            }
            case IPC_CMD_FORGET: {
                BT_ACTIVE_PAD* pad = find_pad_by_addr(cmd.bdAddr);
                BT360_IPC_AUDIO_STATUS ast;
                if (pad != NULL) {
                    if (pad->isBle) {
                        if (pad->hidCid) hids_host_disconnect(pad->hidCid);
                        if (pad->conHandle) gap_disconnect(pad->conHandle);
                    } else if (pad->hidCid) {
                        hid_host_disconnect(pad->hidCid);
                    }
                    free_active_pad(pad);
                }
                BtAudio_GetStatus(&ast);
                if (ast.state != BT360_AUDIO_STATE_IDLE && memcmp(ast.bdAddr, cmd.bdAddr, 6u) == 0) {
                    g_audioManualDisconnect = TRUE;
                    BtAudio_Disconnect();
                }
                paired_db_remove(cmd.bdAddr);
                gap_drop_link_key_for_bd_addr(cmd.bdAddr);
                BtLog_Printf("BT360: Dispositivo %02X:%02X:%02X:%02X:%02X:%02X olvidado.",
                             cmd.bdAddr[0], cmd.bdAddr[1], cmd.bdAddr[2],
                             cmd.bdAddr[3], cmd.bdAddr[4], cmd.bdAddr[5]);
                break;
            }
            default:
                break;
        }
    }
}

static VOID pump_rumble_feedback(VOID) {
    ULONG i;
    if (!g_btstackWorking) {
        return;
    }
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        uint8_t left = 0, right = 0;
        if (!g_activePads[i].inUse || g_activePads[i].xinputSlot < 0) {
            continue;
        }
        if (BtXInput_ConsumeRumble(g_activePads[i].xinputSlot, &left, &right)) {
            uint16_t len = 0;
            if (!g_activePads[i].isBle && g_activePads[i].hidCid != 0) {
                if (g_activePads[i].padType == BT_PAD_DS4) {
                    len = BtHid_BuildDs4Rumble(g_outReportBuf, sizeof(g_outReportBuf), left, right);
                } else if (g_activePads[i].padType == BT_PAD_DUALSENSE) {
                    len = BtHid_BuildDualSenseRumble(g_outReportBuf, sizeof(g_outReportBuf), left, right);
                } else if (g_activePads[i].padType == BT_PAD_DS3) {
                    len = BtHid_BuildDs3LedRumble(g_outReportBuf, sizeof(g_outReportBuf),
                                                  g_activePads[i].userIndex, left, right);
                } else if (g_activePads[i].padType == BT_PAD_SWITCH_PRO) {
                    len = BtHid_BuildSwitchProRumble(g_outReportBuf, sizeof(g_outReportBuf),
                                                     g_activePads[i].switchCounter++, left, right);
                }
                if (len > 1u) {
                    hid_host_send_report(g_activePads[i].hidCid, g_outReportBuf[0],
                                         &g_outReportBuf[1], (uint8_t)(len - 1u));
                }
            } else if (g_activePads[i].isBle && g_activePads[i].hidCid != 0 &&
                       g_activePads[i].padType == BT_PAD_XBOX_BLE) {
                len = BtHid_BuildXboxBleRumble(g_outReportBuf, sizeof(g_outReportBuf), left, right);
                if (len > 0) {
                    hids_host_send_write_report(g_activePads[i].hidCid, 0x03u,
                                                HID_REPORT_TYPE_OUTPUT, g_outReportBuf, (uint8_t)len);
                }
            }
        }
    }
}

/* --- Public Host Lifecycle --- */
VOID BtHost_Init(VOID) {
    ULONG i;
    memset(g_activePads, 0, sizeof(g_activePads));
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        g_activePads[i].xinputSlot = -1;
        g_activePads[i].userIndex  = 0xFFu;
    }
    memset(g_discovered, 0, sizeof(g_discovered));
    g_discoveredCount = 0;
    g_ipcLock = 0;
    paired_db_load();
    BtGuideUi_Init();
}

VOID BtHost_TickPassive(VOID) {
    BOOL  dongleReady = BtUsb_IsDongleReady();
    ULONG gen         = BtUsb_GetAttachGeneration();

    /* Deferred 5s selective power-cycle retry if cold-boot BT dongle did not reach HCI_STATE_WORKING */
    BtUsb_TryDeferredBootRetry(g_btstackWorking);

    /* Handle dongle hot-plug attach / detach (with 300 ms settle delay so CSR8510 drains stale boot traffic) */
    if (dongleReady && (!g_btstackPoweredOn || gen != g_lastAttachGen)) {
        static DWORD g_dongleReadySince = 0;
        static ULONG g_dongleReadyGen   = 0xFFFFFFFFu;
        DWORD now = GetTickCount();
        if (g_dongleReadyGen != gen) {
            g_dongleReadyGen   = gen;
            g_dongleReadySince = now ? now : 1u;
        }
        if ((now - g_dongleReadySince) >= 300u) {
            USHORT dVid = 0, dPid = 0;
            g_lastAttachGen = gen;
            BtUsb_GetDongleInfo(&dVid, &dPid, NULL, NULL, NULL, NULL);
            BtFw_CheckAndLogPassive(dVid, dPid);
            start_btstack_once();
        }
    } else if (!dongleReady && g_btstackPoweredOn) {
        ULONG i;
        BtLog_Printf("BT360: Dongle retirado -> apagando BTstack y liberando mandos virtuales.");
        host_stop_scan_internal();
        BtAudio_Disconnect();
        for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
            free_active_pad(&g_activePads[i]);
        }
        g_btstackPoweredOn = FALSE;
        g_btstackWorking   = FALSE;
        hci_power_control(HCI_POWER_OFF);
        BtXInput_Notify(L"BT360: Bluetooth dongle disconnected");
    }

    /* Check DualShock 3 / DualShock 4 USB Bluetooth pairing completions */
    if (BtUsb_ConsumeDs3PairedFlag()) {
        g_ds3RecentlyPaired = TRUE;
        BtXInput_Notify(L"BT360: DualShock 3 paired! Unplug USB & press PS");
    }
    {
        uint8_t ds4Addr[6];
        uint8_t ds4Key[16];
        if (g_btstackWorking && BtUsbHid_ConsumeDs4PairedKey(ds4Addr, ds4Key)) {
            memcpy(g_ds4PairedAddr, ds4Addr, 6);
            g_ds4PairedValid = TRUE;
            gap_store_link_key_for_bd_addr(ds4Addr, ds4Key, COMBINATION_KEY);
            BtLog_Printf("BT360: Link Key de DualShock 4 (%02X:%02X:%02X:%02X:%02X:%02X) guardada en bt360_keys.bin!",
                         ds4Addr[0], ds4Addr[1], ds4Addr[2], ds4Addr[3], ds4Addr[4], ds4Addr[5]);
            BtXInput_Notify(L"BT360: DualShock 4 paired! Unplug USB & press PS");
        }
    }

    /* Quick-scan combo on any Xbox 360 controller: hold LB + RB + BACK for 2 s */
    if (g_btstackWorking && BtXInput_PollQuickScanCombo()) {
        if (g_scanning) {
            host_stop_scan_internal();
            BtXInput_Notify(L"BT360: Scan stopped");
        } else {
            host_start_scan_internal(30u, TRUE);
        }
    }

    /* Global in-game / in-app audio volume hotkeys (LB + RB + D-Pad Up/Down/Left/Right) */
    {
        int hk = BtXInput_PollAudioHotkey();
        if (hk != 0) {
            BT360_IPC_AUDIO_STATUS ast;
            WCHAR msg[64];
            char  ascii[64];
            size_t k;
            BtAudio_GetStatus(&ast);
            if (hk == 4) {
                BtGuideUi_Open();
            } else if (hk == 3) {
                BOOL mm = BtUsbAudio_GetMicMuted() ? FALSE : TRUE;
                BtUsbAudio_SetMicMute(mm);
                RtlSnprintf(ascii, sizeof(ascii) - 1u, mm ? "BT360 Mic: Muted" : "BT360 Mic: Active");
                ascii[sizeof(ascii) - 1u] = '\0';
                for (k = 0; k < 63u && ascii[k]; k++) msg[k] = (WCHAR)(unsigned char)ascii[k];
                msg[k] = L'\0';
                BtXInput_Notify(msg);
            } else {
                if (hk == 1) {
                    DWORD nv = (ast.volume <= 90u) ? ((DWORD)ast.volume + 10u) : 100u;
                    BtAudio_SetVolume(nv);
                    g_a2dpVolume = nv;
                    RtlSnprintf(ascii, sizeof(ascii) - 1u, "BT360 Audio: Volume %lu%%", (unsigned long)nv);
                } else if (hk == -1) {
                    DWORD nv = (ast.volume >= 10u) ? ((DWORD)ast.volume - 10u) : 0u;
                    BtAudio_SetVolume(nv);
                    g_a2dpVolume = nv;
                    RtlSnprintf(ascii, sizeof(ascii) - 1u, "BT360 Audio: Volume %lu%%", (unsigned long)nv);
                } else {
                    BOOL nm = ast.muted ? FALSE : TRUE;
                    BtAudio_SetMute(nm);
                    RtlSnprintf(ascii, sizeof(ascii) - 1u, nm ? "BT360 Audio: Muted" : "BT360 Audio: Sound active");
                }
                ascii[sizeof(ascii) - 1u] = '\0';
                for (k = 0; k < 63u && ascii[k]; k++) msg[k] = (WCHAR)(unsigned char)ascii[k];
                msg[k] = L'\0';
                BtXInput_Notify(msg);
            }
        }
    }

    /* Time-sliced 3-phase scan (GIAC -> LIAC -> BLE -> GIAC) + auto-stop timer */
    if (g_scanning) {
        DWORD now = GetTickCount();
        if ((int32_t)(now - g_scanEndTick) >= 0) {
            host_stop_scan_internal();
        } else if (g_scanPhase == SCAN_PHASE_BLE && (int32_t)(now - g_scanPhaseEndTick) >= 0) {
            g_scanPhase        = SCAN_PHASE_GIAC;
            g_scanPhaseEndTick = now + 13500u;
            gap_stop_scan();
            BtLog_Printf("SCAN: Fase BLE terminada -> reiniciando fase Classic GIAC (12.8 s)...");
            gap_inquiry_set_lap(0x9E8B33u);
            gap_inquiry_start(10u);
        }
    }

    /* Execute queued IPC commands, HCI watchdog, TestRumble auto-stop, BT rumble, A2DP SBC audio, and wired USB HID */
    if (g_btstackWorking && !g_pageTimeoutSet && hci_can_send_command_packet_now()) {
        g_pageTimeoutSet = TRUE;
        hci_send_cmd(&hci_write_page_timeout, 0x2000u); /* 5.12 s Classic Page Timeout (reliable for iPega & DS4!) */
    }
    if (g_btstackWorking && bt360_hci_watchdog_tick(GetTickCount())) {
        BtLog_Printf("HCI WATCHDOG: num_cmd_packets recuperado automaticamente!");
    }
    pump_ipc_commands();
    BtXInput_TickTestRumble();
    pump_rumble_feedback();
    BtAudio_TickPassive();
    BtUsbHid_TickPassive();
    BtGuideUi_TickPassive();

    /* Auto-save newly connected A2DP audio device + background auto-reconnect for saved audio devices */
    if (g_btstackWorking) {
        uint8_t curAudioState = BtAudio_GetState();
        DWORD   nowTick       = GetTickCount();

        if (curAudioState == BT360_AUDIO_STATE_STREAMING && g_prevAudioState != BT360_AUDIO_STATE_STREAMING) {
            BT360_IPC_AUDIO_STATUS ast;
            BtAudio_GetStatus(&ast);
            g_audioManualDisconnect = FALSE;
            paired_db_upsert(ast.bdAddr, BT360_ADDR_CLASSIC, BT360_DEV_CLASS_AUDIO, BT_PAD_UNKNOWN, ast.deviceName);
        }
        g_prevAudioState = curAudioState;

        /* Never let background BT audio auto-reconnect starve HCI/SDP or interfere with USB Audio / DS4! */
        if (!g_scanning && !g_audioManualDisconnect && !BtUsbAudio_ShouldStream() &&
            curAudioState == BT360_AUDIO_STATE_IDLE &&
            (int32_t)(nowTick - g_audioAutoConnPausedUntil) >= 0) {
            static DWORD s_audioAutoFails = 0u;
            if (g_nextAudioAutoConnTick == 0u) {
                g_nextAudioAutoConnTick = nowTick + 5000u; /* First check 5s after boot */
            } else if ((int32_t)(nowTick - g_nextAudioAutoConnTick) >= 0) {
                ULONG attempt;
                /* Back off to 60s after 3 misses so the BT radio & sdp_client stay free for DS4/PS3 reconnects! */
                s_audioAutoFails++;
                g_nextAudioAutoConnTick = nowTick + ((s_audioAutoFails <= 3u) ? 25000u : 60000u);
                for (attempt = 0; attempt < BT_PAIRED_MAX; attempt++) {
                    ULONG idx = (g_audioAutoConnIdx + attempt) % BT_PAIRED_MAX;
                    const BT_PAIRED_ENTRY* pe = &g_pairedFile.entries[idx];
                    if (pe->inUse && pe->deviceClass == BT360_DEV_CLASS_AUDIO) {
                        g_audioAutoConnIdx = (idx + 1u) % BT_PAIRED_MAX;
                        BtLog_Printf("AUTO-RECONNECT: Buscando audio emparejado '%s' (%02X:%02X:%02X:%02X:%02X:%02X)...",
                                     pe->name, pe->bdAddr[0], pe->bdAddr[1], pe->bdAddr[2],
                                     pe->bdAddr[3], pe->bdAddr[4], pe->bdAddr[5]);
                        BtAudio_Connect(pe->bdAddr, pe->name);
                        break;
                    }
                }
            }
        } else if (curAudioState == BT360_AUDIO_STATE_STREAMING) {
            g_lastIncomingAudioValid = FALSE;
            g_nextAudioAutoConnTick  = nowTick + 8000u; /* If headset turns off and back on, reconnect quickly! */
        }
    }
}

BOOL BtHost_HasConnectedBtPad(VOID) {
    ULONG i;
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_activePads[i].inUse && g_activePads[i].xinputSlot >= 0) {
            return TRUE;
        }
    }
    return FALSE;
}

/* ============================================================================
 * Exported IPC API (ordinals @1..@10 in src/bt360.def for bt360_manager.xex)
 * ============================================================================ */
static BOOL enqueue_ipc_cmd(BT_IPC_CMD_TYPE type, DWORD arg, const BYTE* bdAddr, BYTE addrType) {
    KIRQL oldIrql;
    ULONG nextHead;
    BOOL  ok = FALSE;

    oldIrql = KfAcquireSpinLock(&g_ipcLock);
    nextHead = (g_ipcHead + 1u) % BT_IPC_CMD_QUEUE_CAP;
    if (nextHead != g_ipcTail) {
        memset(&g_ipcCmdQ[g_ipcHead], 0, sizeof(g_ipcCmdQ[g_ipcHead]));
        g_ipcCmdQ[g_ipcHead].type     = type;
        g_ipcCmdQ[g_ipcHead].arg      = arg;
        g_ipcCmdQ[g_ipcHead].addrType = addrType;
        if (bdAddr != NULL) {
            memcpy(g_ipcCmdQ[g_ipcHead].bdAddr, bdAddr, 6);
        }
        g_ipcHead = nextHead;
        ok = TRUE;
    }
    KfReleaseSpinLock(&g_ipcLock, oldIrql);
    return ok;
}

BOOL Bt360Ipc_GetStatus(BT360_IPC_STATUS* outStatus) {
    ULONG  i;
    uint8_t connected = 0;
    USHORT vid = 0, pid = 0, rev = 0;

    if (outStatus == NULL) {
        return FALSE;
    }

    memset(outStatus, 0, sizeof(*outStatus));
    outStatus->abiVersion     = BT360_IPC_ABI_VERSION;
    outStatus->structSize     = (uint32_t)sizeof(BT360_IPC_STATUS);
    outStatus->dongleReady    = BtUsb_IsDongleReady() ? 1u : 0u;
    outStatus->btStackWorking = g_btstackWorking ? 1u : 0u;
    outStatus->scanning       = g_scanning ? 1u : 0u;
    if (g_scanning) {
        int32_t remMs = (int32_t)(g_scanEndTick - GetTickCount());
        outStatus->scanRemainingSec = (remMs > 0) ? (uint8_t)(remMs / 1000) : 0u;
    }

    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_activePads[i].inUse && g_activePads[i].xinputSlot >= 0) {
            connected++;
        }
    }
    outStatus->connectedPads = connected;
    outStatus->pairedCount   = (uint8_t)paired_db_count();
    outStatus->a2dpVolume    = (uint8_t)BtAudio_GetVolume();
    outStatus->a2dpState     = BtAudio_GetState();

    BtUsb_GetDongleInfo(&vid, &pid, &rev, NULL, NULL, NULL);
    outStatus->dongleVid = vid;
    outStatus->donglePid = pid;
    outStatus->dongleRev = rev;

    if (g_localBdValid) {
        memcpy(outStatus->localBdAddr, g_localBdAddr, 6);
    }
    return TRUE;
}

BOOL Bt360Ipc_StartScan(DWORD durationSec) {
    return enqueue_ipc_cmd(IPC_CMD_START_SCAN, durationSec, NULL, 0);
}

BOOL Bt360Ipc_StopScan(VOID) {
    return enqueue_ipc_cmd(IPC_CMD_STOP_SCAN, 0, NULL, 0);
}

BOOL Bt360Ipc_GetDiscoveredDevices(BT360_IPC_DEVICE* outList, DWORD maxCount, DWORD* outCount) {
    KIRQL oldIrql;
    DWORD n;

    if (outCount == NULL) {
        return FALSE;
    }
    oldIrql = KfAcquireSpinLock(&g_ipcLock);
    n = g_discoveredCount;
    if (outList != NULL && maxCount > 0) {
        if (n > maxCount) n = maxCount;
        memcpy(outList, g_discovered, n * sizeof(BT360_IPC_DEVICE));
    }
    KfReleaseSpinLock(&g_ipcLock, oldIrql);
    *outCount = n;
    return TRUE;
}

BOOL Bt360Ipc_GetPairedDevices(BT360_IPC_DEVICE* outList, DWORD maxCount, DWORD* outCount) {
    ULONG i;
    DWORD count = 0;
    BT360_IPC_AUDIO_STATUS ast;

    if (outCount == NULL) {
        return FALSE;
    }

    BtAudio_GetStatus(&ast);

    /* 1. Return all persistently saved paired devices (controllers & audio) with live connection state */
    if (g_pairedLoaded) {
        for (i = 0; i < BT_PAIRED_MAX; i++) {
            const BT_PAIRED_ENTRY* pe = &g_pairedFile.entries[i];
            if (!pe->inUse) continue;
            if (outList != NULL && count < maxCount) {
                BT_ACTIVE_PAD* pad = find_pad_by_addr(pe->bdAddr);
                BOOL audioConn = (pe->deviceClass == BT360_DEV_CLASS_AUDIO &&
                                  ast.state != BT360_AUDIO_STATE_IDLE &&
                                  memcmp(ast.bdAddr, pe->bdAddr, 6u) == 0);
                memset(&outList[count], 0, sizeof(BT360_IPC_DEVICE));
                memcpy(outList[count].bdAddr, pe->bdAddr, 6u);
                outList[count].addrType    = pe->addrType;
                outList[count].deviceClass = pe->deviceClass;
                outList[count].padType     = pe->padType;
                outList[count].isPaired    = 1u;
                outList[count].isConnected = ((pad != NULL && pad->xinputSlot >= 0) || audioConn) ? 1u : 0u;
                outList[count].userIndex   = (pad != NULL) ? pad->userIndex : 0xFFu;
                memcpy(outList[count].name, pe->name, BT360_IPC_NAME_LEN);
            }
            count++;
        }
    }

    /* 2. Append any currently active pad not yet in persistent DB */
    for (i = 0; i < BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_activePads[i].inUse && paired_db_find(g_activePads[i].bdAddr) == NULL) {
            if (outList != NULL && count < maxCount) {
                memset(&outList[count], 0, sizeof(BT360_IPC_DEVICE));
                memcpy(outList[count].bdAddr, g_activePads[i].bdAddr, 6u);
                outList[count].addrType    = g_activePads[i].isBle ? BT360_ADDR_LE_PUBLIC : BT360_ADDR_CLASSIC;
                outList[count].deviceClass = BT360_DEV_CLASS_GAMEPAD;
                outList[count].padType     = (uint8_t)g_activePads[i].padType;
                outList[count].isConnected = (g_activePads[i].xinputSlot >= 0) ? 1u : 0u;
                outList[count].isPaired    = 1u;
                outList[count].userIndex   = g_activePads[i].userIndex;
                memcpy(outList[count].name, g_activePads[i].name, BT360_IPC_NAME_LEN);
            }
            count++;
        }
    }

    *outCount = count;
    return TRUE;
}

BOOL Bt360Ipc_ConnectDevice(const BYTE bdAddr[6], BYTE addrType) {
    if (bdAddr == NULL) return FALSE;
    return enqueue_ipc_cmd(IPC_CMD_CONNECT, 0, bdAddr, addrType);
}

BOOL Bt360Ipc_DisconnectDevice(const BYTE bdAddr[6]) {
    if (bdAddr == NULL) return FALSE;
    return enqueue_ipc_cmd(IPC_CMD_DISCONNECT, 0, bdAddr, 0);
}

BOOL Bt360Ipc_ForgetDevice(const BYTE bdAddr[6]) {
    if (bdAddr == NULL) return FALSE;
    return enqueue_ipc_cmd(IPC_CMD_FORGET, 0, bdAddr, 0);
}

DWORD Bt360Ipc_GetVolume(VOID) {
    return BtAudio_GetVolume();
}

BOOL Bt360Ipc_SetVolume(DWORD volume0to100) {
    g_a2dpVolume = (volume0to100 > 100u) ? 100u : volume0to100;
    return BtAudio_SetVolume(g_a2dpVolume);
}

BOOL Bt360Ipc_GetActivePorts(BT360_IPC_PORT_INFO outPorts[4]) {
    if (outPorts == NULL) return FALSE;
    BtXInput_GetActivePorts(outPorts);
    return TRUE;
}

BOOL Bt360Ipc_TestRumble(DWORD userIndex, BYTE leftMotor, BYTE rightMotor, DWORD durationMs) {
    return BtXInput_TriggerTestRumble(userIndex, leftMotor, rightMotor, durationMs);
}

BOOL Bt360Ipc_GetRemapProfile(const BYTE deviceId[6], BT360_REMAP_PROFILE* outProfile) {
    return BtRemap_GetProfile(deviceId, outProfile);
}

BOOL Bt360Ipc_SetRemapProfile(const BT360_REMAP_PROFILE* profile) {
    return BtRemap_SetProfile(profile);
}

BOOL Bt360Ipc_ResetRemapProfile(const BYTE deviceId[6]) {
    return BtRemap_ResetProfile(deviceId);
}

BOOL Bt360Ipc_ApplyRemapPreset(const BYTE deviceId[6], BYTE isUsb, DWORD presetId) {
    return BtRemap_ApplyPreset(deviceId, isUsb, presetId);
}

BOOL Bt360Ipc_SetRemapBypass(BOOL enable) {
    BtRemap_SetBypass(enable);
    return TRUE;
}

BOOL Bt360Ipc_GetRawPortState(DWORD userIndex, XINPUT_GAMEPAD* outRaw, XINPUT_GAMEPAD* outMapped) {
    return BtXInput_GetRawPortState(userIndex, outRaw, outMapped);
}

BOOL Bt360Ipc_GetAudioStatus(BT360_IPC_AUDIO_STATUS* outStatus) {
    if (outStatus == NULL) return FALSE;
    BtAudio_GetStatus(outStatus);
    return TRUE;
}

BOOL Bt360Ipc_ConnectAudio(const BYTE bdAddr[6]) {
    if (bdAddr == NULL) return FALSE;
    return enqueue_ipc_cmd(IPC_CMD_CONNECT_AUDIO, 0, bdAddr, BT360_ADDR_CLASSIC);
}

BOOL Bt360Ipc_DisconnectAudio(VOID) {
    return enqueue_ipc_cmd(IPC_CMD_DISCONNECT_AUDIO, 0, NULL, 0);
}

BOOL Bt360Ipc_SetMute(BOOL mute) {
    return BtAudio_SetMute(mute);
}

BOOL Bt360Ipc_SetAudioCapture(BOOL enable) {
    return BtAudio_SetCaptureEnabled(enable);
}

BOOL Bt360Ipc_PlayTestTone(VOID) {
    return BtAudio_PlayTestTone();
}

BOOL Bt360Ipc_GetUsbAudioStatus(BT360_IPC_USB_AUDIO_STATUS* outStatus) {
    if (outStatus == NULL) return FALSE;
    BtUsbAudio_GetStatus(outStatus);
    return TRUE;
}

BOOL Bt360Ipc_SetAudioOutputMode(DWORD mode) {
    return BtUsbAudio_SetOutputMode(mode);
}
