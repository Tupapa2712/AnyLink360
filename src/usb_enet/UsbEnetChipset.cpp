#include "stdafx.h"
#include "UsbEnetChipset.h"
#include "Ax88178.h"
#include "Ax88179x_178A_772D.h"
#include "Rtl8153.h"
#include "../usb_enet_logic.h"

CUsbEnetChipset* g_UsbEnetChipset = &g_Ax88178Chipset;

NTSTATUS CUsbEnetChipset::RequestFullReinitialize(CUsbEnet* Device, DWORD Reason) {
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Reason);
    return STATUS_NOT_SUPPORTED;
}

VOID CUsbEnetChipset::HandleTransportSubmission(CUsbEnet* Device, USBENET_TRANSPORT_PIPE Pipe) {
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Pipe);
}

VOID CUsbEnetChipset::HandleTransportCompletion(CUsbEnet* Device, USBENET_TRANSPORT_PIPE Pipe, NTSTATUS Status) {
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Pipe);
    UNREFERENCED_PARAMETER(Status);
}

BOOL CUsbEnetChipset::UsesInterruptLinkStatus() const {
    return FALSE;
}

BOOL CUsbEnetChipset::RecoversTransmit() const {
    return FALSE;
}

BOOL CUsbEnetChipset::RefillsParkedRequests() const {
    return FALSE;
}

BOOL CUsbEnetChipset::ProcessInterruptLinkStatus(CUsbEnet* Device, const BYTE* Data, DWORD Length) {
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Data);
    UNREFERENCED_PARAMETER(Length);
    return FALSE;
}

CUsbEnetChipset* UsbEnetFindChipset(USHORT VendorIdRaw, USHORT ProductIdRaw, USHORT DeviceRevision) {
    // Raw values are little-endian USB IDs stored as PPC big-endian USHORT.
    const uint16_t vid = _byteswap_ushort(VendorIdRaw);
    const uint16_t pid = _byteswap_ushort(ProductIdRaw);
    if (vid == 0x045Eu) return NULL; // Exclusion estricta Microsoft

    if (UsbEnetLogic_IsRtl8153FamilyId(vid, pid))
        return &g_Rtl8153Chipset;

    if (UsbEnetLogic_IsAx88179FamilyId(vid, pid)) {
        switch (UsbEnetLogic_Ax179MajorRevision(vid, DeviceRevision)) {
            case 0x0100u: return &g_Ax88179Chipset;
            case 0x0200u: return &g_Ax88179ABChipset;
            case 0x0300u: return &g_Ax88772DChipset;
            case 0x0400u: return &g_Ax88279Chipset;
            default: return NULL;
        }
    }

    if (vid == 0x0B95u && pid == 0x178Au)
        return &g_Ax88178AChipset;

    if (UsbEnetLogic_IsAx88178Id(vid, pid))
        return &g_Ax88178Chipset;

    return NULL;
}
