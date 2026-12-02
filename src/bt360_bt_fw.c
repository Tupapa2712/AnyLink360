#include "bt360_bt_fw.h"
#include "bt360_log.h"
#include <string.h>

typedef struct _BT_VENDOR_DONGLE {
    USHORT      vid;
    USHORT      pid;
    const char* chipName;
    const char* fwFile; /* NULL if onboard ROM/flash firmware (plug-and-play) */
} BT_VENDOR_DONGLE;

static const BT_VENDOR_DONGLE g_vendorDongles[] = {
    /* CSR 4.0 (onboard ROM) */
    { 0x0A12u, 0x0001u, "CSR8510 A10 (BT 4.0)",         NULL },
    { 0x0A12u, 0x0010u, "CSR8510 Variant",              NULL },
    /* Realtek RTL8761B / BUV / BW (BT 5.0 / 5.1 / 5.3) */
    { 0x0BDAu, 0x8771u, "Realtek RTL8761B (BT 5.0)",    "rtl8761b_fw.bin" },
    { 0x0BDAu, 0xA729u, "Realtek RTL8761BUV (BT 5.3)",  "rtl8761bu_fw.bin" },
    { 0x0BDAu, 0x877Bu, "Realtek RTL8761BW (BT 5.3)",   "rtl8761bu_fw.bin" },
    { 0x0BDAu, 0xB85Bu, "Realtek RTL8852BE/BT",         "rtl8852bu_fw.bin" },
    { 0x0BDAu, 0x8761u, "Realtek RTL8761A",             "rtl8761a_fw.bin" },
    /* Broadcom BCM20702 / BCM20703 (BT 4.0) */
    { 0x0A5Cu, 0x21E8u, "Broadcom BCM20702A0",          "bcm20702a1.hcd" },
    { 0x0A5Cu, 0x21E6u, "Broadcom BCM20702",            "bcm20702a1.hcd" },
    { 0x0A5Cu, 0x21ECu, "Broadcom BCM20702B0",          "bcm20702a1.hcd" },
    { 0x0B05u, 0x17CBu, "ASUS USB-BT400 (BCM20702)",    "bcm20702a1.hcd" },
    /* Barrot BR8041 / BR8651 (BT 5.1 / 5.3 / 5.4 / 6.0 — common in UGREEN/generic dongles) */
    { 0x33FAu, 0x0001u, "Barrot BR8041 (BT 5.1/5.3)",   NULL },
    { 0x33FAu, 0x0010u, "Barrot BR8651 (BT 5.3/5.4)",   NULL },
    { 0x33FAu, 0x0012u, "Barrot BT 5.4/6.0",            NULL },
    /* Actions ATS2851 (BT 5.3 / 5.4 — common in UGREEN) */
    { 0x10D7u, 0xB012u, "Actions ATS2851 (BT 5.3)",     NULL },
    { 0x2B89u, 0x8761u, "UGREEN / Actions BT 5.3",      NULL },
    { 0x2B89u, 0x8510u, "UGREEN / Barrot BT 5.x/6.0",   NULL },
};

static const BT_VENDOR_DONGLE* find_vendor_dongle(USHORT vid, USHORT pid) {
    size_t i;
    for (i = 0; i < sizeof(g_vendorDongles) / sizeof(g_vendorDongles[0]); i++) {
        if (g_vendorDongles[i].vid == vid && g_vendorDongles[i].pid == pid) {
            return &g_vendorDongles[i];
        }
    }
    return NULL;
}

BOOL BtFw_IsKnownVendorDongle(USHORT vid, USHORT pid) {
    return (find_vendor_dongle(vid, pid) != NULL) ? TRUE : FALSE;
}

const char* BtFw_GetExpectedFile(USHORT vid, USHORT pid) {
    const BT_VENDOR_DONGLE* d = find_vendor_dongle(vid, pid);
    return (d != NULL) ? d->fwFile : NULL;
}

VOID BtFw_CheckAndLogPassive(USHORT vid, USHORT pid) {
    const BT_VENDOR_DONGLE* d = find_vendor_dongle(vid, pid);
    char              pathBuf[128];
    ANSI_STRING       pathStr;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK   iosb;
    HANDLE            hFile = NULL;
    NTSTATUS          st;

    if (d == NULL) {
        return;
    }

    if (d->fwFile == NULL) {
        BtLog_Printf("BT FW: Dongle %04X:%04X (%s) usa firmware interno ROM/Flash (Plug & Play).",
                     (unsigned)vid, (unsigned)pid, d->chipName);
        return;
    }

    RtlSnprintf(pathBuf, sizeof(pathBuf) - 1u, "\\Device\\Harddisk0\\Partition1\\bt360_fw\\%s", d->fwFile);
    pathBuf[sizeof(pathBuf) - 1u] = '\0';

    RtlInitAnsiString(&pathStr, pathBuf);
    oa.RootDirectory = NULL;
    oa.ObjectName    = &pathStr;
    oa.Attributes    = OBJ_CASE_INSENSITIVE;
    memset(&iosb, 0, sizeof(iosb));

    st = NtCreateFile(&hFile, FILE_READ_DATA | SYNCHRONIZE, &oa, &iosb, NULL,
                      FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN,
                      FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE);
    if (NT_SUCCESS(st) && hFile != NULL) {
        NtClose(hFile);
        BtLog_Printf("BT FW: Archivo Hdd1:\\bt360_fw\\%s encontrado para %04X:%04X (%s).",
                     d->fwFile, (unsigned)vid, (unsigned)pid, d->chipName);
    } else {
        BtLog_Printf("BT FW WARN: Dongle %04X:%04X (%s) requiere Hdd1:\\bt360_fw\\%s (no encontrado; intentando inicio directo).",
                     (unsigned)vid, (unsigned)pid, d->chipName, d->fwFile);
    }
}
