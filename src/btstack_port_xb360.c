#include "btstack_port_xb360.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include "btstack_run_loop_base.h"
#include <stdarg.h>
#include <string.h>

/* ============================================================================
 * 1. Custom BTstack assert (never crashes Xbox 360 kernel!)
 * ============================================================================ */
void bt360_btstack_assert_failed(const char* file, int line) {
    BtLog_Printf("BTSTACK ASSERT: %s:%d", file ? file : "?", line);
}

/* ============================================================================
 * 2. BTstack Run Loop (runs strictly on PASSIVE_LEVEL worker thread, HW Thread 4)
 * ============================================================================ */
static uint32_t xb360_rl_get_time_ms(void) {
    return (uint32_t)GetTickCount();
}

static void xb360_rl_set_timer(btstack_timer_source_t* ts, uint32_t timeout_in_ms) {
    ts->timeout = xb360_rl_get_time_ms() + timeout_in_ms + 1u;
}

static void xb360_rl_init(void) {
    btstack_run_loop_base_init();
}

static void xb360_rl_execute(void) {
    /* Driven explicitly by BtWorkerThread via BtPort_RunLoopTick() */
}

static void xb360_rl_trigger_exit(void) {
}

static void xb360_rl_execute_on_main_thread(btstack_context_callback_registration_t* cb) {
    btstack_run_loop_base_add_callback(cb);
}

static const btstack_run_loop_t g_xb360RunLoop = {
    xb360_rl_init,
    btstack_run_loop_base_add_data_source,
    btstack_run_loop_base_remove_data_source,
    btstack_run_loop_base_enable_data_source_callbacks,
    btstack_run_loop_base_disable_data_source_callbacks,
    xb360_rl_set_timer,
    btstack_run_loop_base_add_timer,
    btstack_run_loop_base_remove_timer,
    xb360_rl_execute,
    btstack_run_loop_base_dump_timer,
    xb360_rl_get_time_ms,
    NULL, /* poll_data_sources_from_irq */
    xb360_rl_execute_on_main_thread,
    xb360_rl_trigger_exit
};

const btstack_run_loop_t* BtPort_GetRunLoop(VOID) {
    return &g_xb360RunLoop;
}

VOID BtPort_RunLoopTick(VOID) {
    btstack_run_loop_base_process_timers(xb360_rl_get_time_ms());
    btstack_run_loop_base_execute_callbacks();
}

/* ============================================================================
 * 3. BTstack Log Dump -> kernel-safe BtLog_Printf (ZERO libcmt printf!)
 * ============================================================================ */
static void xb360_dump_packet(uint8_t packet_type, uint8_t in, uint8_t* packet, uint16_t len) {
    (void)packet_type;
    (void)in;
    (void)packet;
    (void)len;
}

static void xb360_dump_log_message(int log_level, const char* format, va_list argptr) {
    char msg[224];
    int  n;

    if (log_level < HCI_DUMP_LOG_LEVEL_INFO || format == NULL) {
        return;
    }
    n = RtlVsnprintf(msg, sizeof(msg) - 1u, format, argptr);
    if (n < 0 || n >= (int)(sizeof(msg) - 1u)) {
        msg[sizeof(msg) - 1u] = '\0';
    } else {
        msg[n] = '\0';
    }
    BtLog_Printf("BT[%s]: %s", (log_level >= HCI_DUMP_LOG_LEVEL_ERROR) ? "ERR" : "INF", msg);
}

static const hci_dump_t g_xb360Dump = {
    NULL, /* reset */
    xb360_dump_packet,
    xb360_dump_log_message
};

const hci_dump_t* BtDump_GetImpl(VOID) {
    return &g_xb360Dump;
}

/* ============================================================================
 * 4. Static Persistent TLV Store (/Hdd1/bt360_keys.bin with FILE_WRITE_THROUGH)
 *    Stores both Classic Link Keys and BLE SM Bonding / IRK / LTK entries.
 * ============================================================================ */
#define BT_TLV_MAGIC          0x4254334Bu /* 'BT3K' */
#define BT_TLV_VERSION        1u
#define BT_TLV_MAX_ENTRIES    48u
#define BT_TLV_MAX_VAL_BYTES  80u

static const char* const BT_KEYS_PATH = "\\Device\\Harddisk0\\Partition1\\bt360_keys.bin";

#pragma pack(push, 1)
typedef struct _BT_TLV_ENTRY {
    uint32_t tag;
    uint16_t len;
    uint8_t  inUse;
    uint8_t  reserved;
    uint8_t  data[BT_TLV_MAX_VAL_BYTES];
} BT_TLV_ENTRY;

typedef struct _BT_TLV_FILE {
    uint32_t     magic;
    uint32_t     version;
    uint32_t     entryCount;
    uint32_t     checksum;
    BT_TLV_ENTRY entries[BT_TLV_MAX_ENTRIES];
} BT_TLV_FILE;
#pragma pack(pop)

static BT_TLV_FILE g_tlvFile;

static uint32_t tlv_calc_checksum(const BT_TLV_FILE* f) {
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

static VOID tlv_save_to_disk(VOID) {
    ANSI_STRING       pathStr;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK   iosb;
    HANDLE            hFile = NULL;
    NTSTATUS          st;
    LARGE_INTEGER_K   off;
    ULONG             active = 0;
    ULONG             i;

    for (i = 0; i < BT_TLV_MAX_ENTRIES; i++) {
        if (g_tlvFile.entries[i].inUse) {
            active++;
        }
    }

    g_tlvFile.magic      = BT_TLV_MAGIC;
    g_tlvFile.version    = BT_TLV_VERSION;
    g_tlvFile.entryCount = active;
    g_tlvFile.checksum   = tlv_calc_checksum(&g_tlvFile);

    RtlInitAnsiString(&pathStr, BT_KEYS_PATH);
    oa.RootDirectory = NULL;
    oa.ObjectName    = &pathStr;
    oa.Attributes    = OBJ_CASE_INSENSITIVE;
    memset(&iosb, 0, sizeof(iosb));

    st = NtCreateFile(
        &hFile,
        FILE_GENERIC_WRITE | SYNCHRONIZE,
        &oa,
        &iosb,
        NULL,
        FILE_ATTRIBUTE_NORMAL,
        FILE_SHARE_READ,
        FILE_OVERWRITE_IF,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE | FILE_WRITE_THROUGH
    );

    if (!NT_SUCCESS(st) || hFile == NULL) {
        BtLog_Printf("TLV: Error abriendo bt360_keys.bin para escritura (0x%08lX)", (unsigned long)st);
        return;
    }

    off.QuadPart = 0;
    memset(&iosb, 0, sizeof(iosb));
    st = NtWriteFile(hFile, NULL, NULL, NULL, &iosb, &g_tlvFile, (ULONG)sizeof(g_tlvFile), &off);
    NtClose(hFile);

    if (NT_SUCCESS(st)) {
        BtLog_Printf("TLV: Guardadas %lu entradas en /Hdd1/bt360_keys.bin (WRITE_THROUGH OK)",
                     (unsigned long)active);
    } else {
        BtLog_Printf("TLV: Error escribiendo bt360_keys.bin (0x%08lX)", (unsigned long)st);
    }
}

static VOID tlv_load_from_disk(VOID) {
    ANSI_STRING       pathStr;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK   iosb;
    HANDLE            hFile = NULL;
    NTSTATUS          st;
    LARGE_INTEGER_K   off;

    memset(&g_tlvFile, 0, sizeof(g_tlvFile));

    RtlInitAnsiString(&pathStr, BT_KEYS_PATH);
    oa.RootDirectory = NULL;
    oa.ObjectName    = &pathStr;
    oa.Attributes    = OBJ_CASE_INSENSITIVE;
    memset(&iosb, 0, sizeof(iosb));

    st = NtCreateFile(
        &hFile,
        FILE_GENERIC_READ | SYNCHRONIZE,
        &oa,
        &iosb,
        NULL,
        FILE_ATTRIBUTE_NORMAL,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        FILE_OPEN,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE
    );

    if (!NT_SUCCESS(st) || hFile == NULL) {
        BtLog_Printf("TLV: /Hdd1/bt360_keys.bin no existe aun (base de llaves vacia).");
        return;
    }

    off.QuadPart = 0;
    memset(&iosb, 0, sizeof(iosb));
    st = NtReadFile(hFile, NULL, NULL, NULL, &iosb, &g_tlvFile, (ULONG)sizeof(g_tlvFile), &off);
    NtClose(hFile);

    if (!NT_SUCCESS(st) || iosb.Information != sizeof(g_tlvFile) ||
        g_tlvFile.magic != BT_TLV_MAGIC || g_tlvFile.version != BT_TLV_VERSION ||
        g_tlvFile.checksum != tlv_calc_checksum(&g_tlvFile)) {
        BtLog_Printf("TLV: bt360_keys.bin invalido o corrupto, reiniciando tabla vacia.");
        memset(&g_tlvFile, 0, sizeof(g_tlvFile));
        return;
    }

    BtLog_Printf("TLV: Cargadas %lu entradas vinculadas desde /Hdd1/bt360_keys.bin.",
                 (unsigned long)g_tlvFile.entryCount);
}

static int tlv_get_tag(void* context, uint32_t tag, uint8_t* buffer, uint32_t buffer_size) {
    ULONG i;
    (void)context;
    for (i = 0; i < BT_TLV_MAX_ENTRIES; i++) {
        if (g_tlvFile.entries[i].inUse && g_tlvFile.entries[i].tag == tag) {
            uint32_t len = g_tlvFile.entries[i].len;
            if (buffer == NULL) {
                return (int)len;
            }
            if (buffer_size < len) {
                len = buffer_size;
            }
            memcpy(buffer, g_tlvFile.entries[i].data, len);
            return (int)len;
        }
    }
    return 0;
}

static int tlv_store_tag(void* context, uint32_t tag, const uint8_t* data, uint32_t data_size) {
    ULONG i;
    ULONG freeIdx = BT_TLV_MAX_ENTRIES;
    (void)context;

    if (data == NULL || data_size > BT_TLV_MAX_VAL_BYTES) {
        BtLog_Printf("TLV WARN: tag 0x%08lX excede max (%lu > %u)",
                     (unsigned long)tag, (unsigned long)data_size, (unsigned)BT_TLV_MAX_VAL_BYTES);
        return -1;
    }

    for (i = 0; i < BT_TLV_MAX_ENTRIES; i++) {
        if (g_tlvFile.entries[i].inUse && g_tlvFile.entries[i].tag == tag) {
            g_tlvFile.entries[i].len = (uint16_t)data_size;
            memcpy(g_tlvFile.entries[i].data, data, data_size);
            tlv_save_to_disk();
            return 0;
        }
        if (!g_tlvFile.entries[i].inUse && freeIdx == BT_TLV_MAX_ENTRIES) {
            freeIdx = i;
        }
    }

    if (freeIdx == BT_TLV_MAX_ENTRIES) {
        /* Evict oldest slot 0 if completely full */
        freeIdx = 0;
    }

    g_tlvFile.entries[freeIdx].inUse = 1;
    g_tlvFile.entries[freeIdx].tag   = tag;
    g_tlvFile.entries[freeIdx].len   = (uint16_t)data_size;
    memcpy(g_tlvFile.entries[freeIdx].data, data, data_size);
    tlv_save_to_disk();
    return 0;
}

static void tlv_delete_tag(void* context, uint32_t tag) {
    ULONG i;
    (void)context;
    for (i = 0; i < BT_TLV_MAX_ENTRIES; i++) {
        if (g_tlvFile.entries[i].inUse && g_tlvFile.entries[i].tag == tag) {
            memset(&g_tlvFile.entries[i], 0, sizeof(g_tlvFile.entries[i]));
            tlv_save_to_disk();
            return;
        }
    }
}

static const btstack_tlv_t g_xb360Tlv = {
    tlv_get_tag,
    tlv_store_tag,
    tlv_delete_tag
};

const btstack_tlv_t* BtTlv_InitAndLoad(PVOID* OutContext) {
    tlv_load_from_disk();
    if (OutContext) {
        *OutContext = &g_tlvFile;
    }
    return &g_xb360Tlv;
}

BOOL BtTlv_IsEmpty(VOID) {
    ULONG i;
    for (i = 0; i < BT_TLV_MAX_ENTRIES; i++) {
        if (g_tlvFile.entries[i].inUse) {
            uint32_t tag = g_tlvFile.entries[i].tag;
            /* Ignore BTstack SM local identity keys ('SMER', 'SMIR') — only count real paired devices */
            if (tag == 0x534D4552u || tag == 0x534D4952u) {
                continue;
            }
            return FALSE;
        }
    }
    return TRUE;
}

ULONG BtTlv_GetEntryCount(VOID) {
    ULONG i;
    ULONG count = 0;
    for (i = 0; i < BT_TLV_MAX_ENTRIES; i++) {
        if (g_tlvFile.entries[i].inUse) {
            count++;
        }
    }
    return count;
}

VOID BtTlv_DeleteAll(VOID) {
    memset(&g_tlvFile, 0, sizeof(g_tlvFile));
    tlv_save_to_disk();
}
