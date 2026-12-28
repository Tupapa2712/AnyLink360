// SPDX-License-Identifier: GPL-3.0-or-later
// AnyLink 360 Fase E2 - pruebas host de logica pura USB Ethernet.
#include "src/usb_enet_logic.h"
#include "src/usb_cold_owner_policy.h"
#include "src/enet_nic_policy.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static int checks = 0, fails = 0;
static void ck(bool c, const char* m) {
    ++checks;
    if (!c) { ++fails; printf("FAIL %s\n", m); }
}

static void PutU32LE(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}
static void PutU64LE(uint8_t* p, uint64_t v) {
    PutU32LE(p, static_cast<uint32_t>(v & 0xFFFFFFFFull));
    PutU32LE(p + 4, static_cast<uint32_t>(v >> 32));
}
static void PutU16LE(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

// Copia exacta de WriteJump16 de xbox_hooks.cpp para probar el validador.
static void TestWriteJump16(uint32_t* a, uint32_t dest) {
    if (dest & 0x8000u) a[0] = 0x3D600000u + (((dest >> 16) & 0xFFFFu) + 1u);
    else a[0] = 0x3D600000u + ((dest >> 16) & 0xFFFFu);
    a[1] = 0x396B0000u + (dest & 0xFFFFu);
    a[2] = 0x7D6903A6u;
    a[3] = 0x4E800420u;
}

static void TestAllowlist() {
    ck(UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0100), "allow AX88179 0100");
    ck(UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0200), "allow AX88179A/B 0200");
    ck(UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0300), "allow AX88772D 0300");
    ck(UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0400), "allow AX88279 0400");
    ck(UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0150), "allow AX88179 rev range");
    ck(!UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0500), "reject AX88179 rev > 0400");
    ck(!UsbEnetLogic_IsAllowedId(0x0B95, 0x1790, 0x0000), "reject AX88179 rev 0");
    ck(UsbEnetLogic_IsAllowedId(0x0B95, 0x178A, 0x0100), "allow AX88178A");
    ck(UsbEnetLogic_IsAllowedId(0x0B95, 0x1780, 0x0100), "allow AX88178");
    ck(UsbEnetLogic_IsAllowedId(0x0BDA, 0x8153, 0x3000), "allow RTL8153");
    ck(UsbEnetLogic_IsAllowedId(0x2357, 0x0601, 0x0100), "allow TP-Link UE300");
    ck(!UsbEnetLogic_IsAllowedId(0x045E, 0x02FE, 0x0100), "reject Microsoft 045E");
    ck(!UsbEnetLogic_IsAllowedId(0x045E, 0x1790, 0x0100), "reject Microsoft disguised");
    ck(!UsbEnetLogic_IsAllowedId(0x1234, 0x5678, 0x0100), "reject unknown VID/PID");
    ck(!UsbEnetLogic_IsAllowedId(0x0BDA, 0x8152, 0x0100), "reject unsupported RTL");
    ck(!UsbEnetLogic_IsAllowedId(0x0B95, 0x1791, 0x0100), "reject unsupported ASIX PID");

    ck(UsbEnetLogic_ShouldClaim(0x0B95, 0x1790, 0x0100, 0x00, 0xFF, 0xFF), "claim ASIX FF/FF");
    ck(UsbEnetLogic_ShouldClaim(0x0BDA, 0x8153, 0x3000, 0x00, 0xFF, 0xFF), "claim RTL FF/FF");
    ck(UsbEnetLogic_ShouldClaim(0x2357, 0x0601, 0x0100, 0x00, 0xFF, 0xFF), "claim UE300 FF/FF");
    ck(!UsbEnetLogic_ShouldClaim(0x0B95, 0x1790, 0x0100, 0x08, 0xFF, 0xFF), "reject dev class 08");
    ck(!UsbEnetLogic_ShouldClaim(0x0B95, 0x1790, 0x0100, 0x09, 0xFF, 0xFF), "reject dev class 09");
    ck(!UsbEnetLogic_ShouldClaim(0x0B95, 0x1790, 0x0100, 0x00, 0x08, 0xFF), "reject if class 08");
    ck(!UsbEnetLogic_ShouldClaim(0x0B95, 0x1790, 0x0100, 0x00, 0x09, 0xFF), "reject if class 09");
    ck(!UsbEnetLogic_ShouldClaim(0x0B95, 0x1790, 0x0100, 0x00, 0x03, 0x00), "reject HID if class");
    ck(!UsbEnetLogic_ShouldClaim(0x0B95, 0x1790, 0x0100, 0x00, 0xFF, 0x00), "reject subclass not FF");
    ck(!UsbEnetLogic_ShouldClaim(0x045E, 0x02FE, 0x0100, 0x00, 0xFF, 0xFF), "reject 045E via claim");

    ck(strcmp(UsbEnetLogic_ChipsetName(0x0B95, 0x1790, 0x0100), "AX88179") == 0, "chip name AX88179");
    ck(strcmp(UsbEnetLogic_ChipsetName(0x0B95, 0x1790, 0x0200), "AX88179A/B") == 0, "chip name AX88179A/B");
    ck(strcmp(UsbEnetLogic_ChipsetName(0x0B95, 0x1790, 0x0300), "AX88772D") == 0, "chip name AX88772D");
    ck(strcmp(UsbEnetLogic_ChipsetName(0x0B95, 0x1790, 0x0400), "AX88279") == 0, "chip name AX88279");
    ck(strcmp(UsbEnetLogic_ChipsetName(0x0B95, 0x178A, 0x0000), "AX88178A") == 0, "chip name AX88178A");
    ck(strcmp(UsbEnetLogic_ChipsetName(0x0B95, 0x1780, 0x0000), "AX88178") == 0, "chip name AX88178");
    ck(strcmp(UsbEnetLogic_ChipsetName(0x0BDA, 0x8153, 0x0000), "RTL8153/B") == 0, "chip name RTL8153");
    ck(strcmp(UsbEnetLogic_ChipsetName(0x2357, 0x0601, 0x0000), "RTL8153/B") == 0, "chip name UE300");
    ck(UsbEnetLogic_ChipsetName(0x1111, 0x2222, 0x0000)[0] == '\0', "chip name unknown empty");
}

static void TestAx88179Parser() {
    uint8_t buf[160];
    memset(buf, 0, sizeof(buf));
    // frame 1: pktLen=64 (2 prefix + 62 frame), aligned 64
    // frame 2: pktLen=42 (2 prefix + 40 frame), aligned 48
    // metadata offset = 64+48 = 112, 2 descriptors = 8 bytes, trailer at 120
    memset(buf, 0x11, 64);
    buf[2] = 0xAA; buf[3] = 0xBB;
    memset(buf + 64, 0x22, 48);
    buf[64 + 2] = 0xCC;
    PutU32LE(buf + 112, (64u << 16) | 0x800u);
    PutU32LE(buf + 116, (42u << 16) | 0x800u);
    PutU32LE(buf + 120, (112u << 16) | 2u);

    UsbEnetRxFrame out[4];
    int n = 0;
    ck(UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 4, &n), "ax88179 parse ok");
    ck(n == 2, "ax88179 2 frames");
    ck(out[0].data == buf + 2 && out[0].length == 62, "ax88179 frame1 ptr/len");
    ck(out[0].data[0] == 0xAA && out[0].data[1] == 0xBB, "ax88179 frame1 data");
    ck(out[1].data == buf + 64 + 2 && out[1].length == 40, "ax88179 frame2 ptr/len");
    ck(out[1].data[0] == 0xCC, "ax88179 frame2 data");

    // Overflow: maxFrames=1 debe fallar en lugar de truncar silenciosamente.
    ck(!UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 1, &n), "ax88179 overflow rejects");

    // Descriptor con DROP_ERR se descarta pero el segundo sigue saliendo.
    PutU32LE(buf + 112, (64u << 16) | 0x80000000u);
    ck(UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 4, &n), "ax88179 drop parse ok");
    ck(n == 1 && out[0].length == 40 && out[0].data[0] == 0xCC, "ax88179 drop skips bad frame");

    // Paquete corto (pktLen 8 < 16) se descarta.
    PutU32LE(buf + 112, (8u << 16) | 0x800u);
    ck(UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 4, &n), "ax88179 short parse ok");
    ck(n == 1 && out[0].length == 40, "ax88179 short skipped");

    // uint32 pktLen 0 se ignora y no consume datos.
    PutU32LE(buf + 112, 0u);
    ck(UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 4, &n), "ax88179 zero len ok");
    ck(n == 1 && out[0].length == 40 && out[0].data == buf + 2, "ax88179 zero len skipped");

    // Trailer invalido: count=0.
    PutU32LE(buf + 120, (112u << 16));
    ck(!UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 4, &n), "ax88179 count 0 rejected");
    // Trailer con metadataOffset > offset final.
    PutU32LE(buf + 120, (200u << 16) | 2u);
    ck(!UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 4, &n), "ax88179 bad meta offset rejected");
    // Longitud demasiado corta para trailer.
    ck(!UsbEnetLogic_ParseAx88179Rx(buf, 3, out, 4, &n), "ax88179 short buffer rejected");
    // Descriptor se solapa con metadata: pktLen=200 -> aligned 200 > metaOff.
    PutU32LE(buf + 120, (112u << 16) | 2u);
    PutU32LE(buf + 112, (200u << 16) | 0x800u);
    ck(!UsbEnetLogic_ParseAx88179Rx(buf, 124, out, 4, &n), "ax88179 overlap rejected");
    ck(!UsbEnetLogic_ParseAx88179Rx(NULL, 124, out, 4, &n), "ax88179 null rejected");
}

static void TestRtl8153Parser() {
    uint8_t buf[200];
    memset(buf, 0, sizeof(buf));
    // rec1: pktLen=64 (incluye 4 FCS) -> frame 60; record=24+64=88, aligned 88
    // rec2: pktLen=46 -> frame 42; record=24+46=70, aligned 72
    PutU32LE(buf + 0, 64u);
    memset(buf + 24, 0x33, 64);
    buf[24] = 0xDE; buf[25] = 0xAD;
    PutU32LE(buf + 88, 46u);
    memset(buf + 88 + 24, 0x44, 46);
    buf[88 + 24] = 0xBE;
    // padding final (8 bytes < descriptor) permitido
    const uint32_t total = 88 + 72 + 4;

    UsbEnetRxFrame out[4];
    int n = 0;
    ck(UsbEnetLogic_ParseRtl8153Rx(buf, total, out, 4, &n), "rtl8153 parse ok");
    ck(n == 2, "rtl8153 2 frames");
    ck(out[0].data == buf + 24 && out[0].length == 60, "rtl8153 frame1 ptr/len");
    ck(out[0].data[0] == 0xDE && out[0].data[1] == 0xAD, "rtl8153 frame1 data");
    ck(out[1].data == buf + 88 + 24 && out[1].length == 42, "rtl8153 frame2 ptr/len");
    ck(out[1].data[0] == 0xBE, "rtl8153 frame2 data");

    ck(!UsbEnetLogic_ParseRtl8153Rx(buf, total, out, 1, &n), "rtl8153 overflow rejects");

    // pktLen == 0 termina limpiamente.
    PutU32LE(buf + 88, 0u);
    ck(UsbEnetLogic_ParseRtl8153Rx(buf, 112, out, 4, &n), "rtl8153 zero len stops");
    ck(n == 1 && out[0].length == 60, "rtl8153 zero len one frame");

    // FCS invalido (<=4) rechazado.
    PutU32LE(buf + 88, 4u);
    ck(!UsbEnetLogic_ParseRtl8153Rx(buf, total, out, 4, &n), "rtl8153 fcs-only rejected");
    // Longitud > 1522+4 rechazada.
    PutU32LE(buf + 88, 1527u);
    ck(!UsbEnetLogic_ParseRtl8153Rx(buf, 24 + 1527 + 24, out, 4, &n), "rtl8153 oversized rejected");
    // Registro truncado rechazado.
    PutU32LE(buf + 88, 46u);
    ck(!UsbEnetLogic_ParseRtl8153Rx(buf, 88 + 24 + 30, out, 4, &n), "rtl8153 truncated record rejected");
    ck(!UsbEnetLogic_ParseRtl8153Rx(NULL, 100, out, 4, &n), "rtl8153 null rejected");
}

static void TestAx179AParser() {
    uint8_t buf[160];
    memset(buf, 0, sizeof(buf));
    // IP alignment=true: prefix 2. frame1 stored=64 aligned 64, frame2 stored=42 aligned 48
    // metadata offset=112, 2 descriptors of 8 bytes (16), trailer at 128, len=136
    memset(buf, 0x55, 64);
    buf[2] = 0x77;
    memset(buf + 64, 0x66, 48);
    buf[64 + 2] = 0x88;
    PutU64LE(buf + 112, (uint64_t(64u) << 16) | 0x800ull);
    PutU64LE(buf + 120, (uint64_t(42u) << 16) | 0x800ull);
    PutU64LE(buf + 128, (uint64_t(112u) << 13) | 2ull);
    UsbEnetRxFrame out[4];
    int n = 0;
    ck(UsbEnetLogic_ParseAx179ARx(buf, 136, true, out, 4, &n), "ax179a parse ok");
    ck(n == 2, "ax179a 2 frames");
    ck(out[0].data == buf + 2 && out[0].length == 62 && out[0].data[0] == 0x77, "ax179a frame1");
    ck(out[1].data == buf + 64 + 2 && out[1].length == 40 && out[1].data[0] == 0x88, "ax179a frame2");
    // RX_OK ausente -> skip.
    PutU64LE(buf + 112, (uint64_t(64u) << 16));
    ck(UsbEnetLogic_ParseAx179ARx(buf, 136, true, out, 4, &n), "ax179a rxok-missing parse ok");
    ck(n == 1 && out[0].length == 40, "ax179a rxok-missing skips");
    // Trailer incorrecto.
    PutU64LE(buf + 128, (uint64_t(100u) << 13) | 2ull);
    ck(!UsbEnetLogic_ParseAx179ARx(buf, 136, true, out, 4, &n), "ax179a bad trailer rejected");
}

static void TestAx88178Parser() {
    uint8_t buf[80];
    memset(buf, 0, sizeof(buf));
    PutU16LE(buf, 62); PutU16LE(buf + 2, static_cast<uint16_t>(~62u));
    memset(buf + 4, 0x77, 62);
    // aligned 62 -> next offset 4+62=66
    PutU16LE(buf + 66, 10); PutU16LE(buf + 68, static_cast<uint16_t>(~10u));
    memset(buf + 70, 0x88, 10);
    UsbEnetRxFrame out[4];
    int n = 0;
    ck(UsbEnetLogic_ParseAx88178Rx(buf, 80, out, 4, &n), "ax88178 parse ok");
    ck(n == 2 && out[0].length == 62 && out[1].length == 10, "ax88178 frames");
    ck(out[1].data == buf + 70 && out[1].data[0] == 0x88, "ax88178 frame2 data");
    PutU16LE(buf + 2, 0);
    ck(!UsbEnetLogic_ParseAx88178Rx(buf, 80, out, 4, &n), "ax88178 bad complement rejected");
}

static void TestHooksLogic() {
    uint32_t a[4];
    TestWriteJump16(a, 0x80123456u);
    ck(UsbEnetLogic_IsJump16To(a, 0x80123456u), "jump16 valido low < 8000");
    ck(!UsbEnetLogic_IsJump16To(a, 0x80123457u), "jump16 destino distinto");
    TestWriteJump16(a, 0x80128000u);
    ck(UsbEnetLogic_IsJump16To(a, 0x80128000u), "jump16 valido carry hi+1");
    ck(a[0] == 0x3D610000u || (a[0] & 0xFFFFu) == (((0x80128000u >> 16) + 1u) & 0xFFFFu), "jump16 carry incrementa hi");
    TestWriteJump16(a, 0x80008000u);
    ck(UsbEnetLogic_IsJump16To(a, 0x80008000u), "jump16 valido limite carry");

    uint32_t thunk[4] = { 0x3D600000u | 0x1234u, 0x396B0000u | 0x5678u, 0x7D6903A6u, 0x4E800420u };
    UsbEnetHookEntryInfo info = UsbEnetLogic_ClassifyHookEntry(thunk);
    ck(info.kind == USBENET_HOOK_THUNK16 && info.chainable16 && !info.branch4, "classify thunk16 encadenable");
    uint32_t decoded = 0;
    ck(UsbEnetLogic_DecodeThunk16(thunk, &decoded) && decoded == 0x12345678u, "decode thunk16 ori");

    uint32_t thunkAddi[4] = { 0x3D600000u | 0x8000u, 0x396B0000u | 0xFFF0u, 0x7D6903A6u, 0x4E800420u };
    ck(UsbEnetLogic_DecodeThunk16(thunkAddi, &decoded) && decoded == 0x7FFFFFF0u, "decode thunk16 addi sign");

    uint32_t branch[4] = { 0x48000004u, 0x60000000u, 0x60000000u, 0x60000000u };
    info = UsbEnetLogic_ClassifyHookEntry(branch);
    ck(info.kind == USBENET_HOOK_BRANCH4 && info.branch4 && !info.chainable16, "classify branch4 fail-closed");

    uint32_t branchBl[4] = { 0x4BFFFFFDu, 0x60000000u, 0x60000000u, 0x60000000u };
    info = UsbEnetLogic_ClassifyHookEntry(branchBl);
    ck(info.kind == USBENET_HOOK_BRANCH4 && info.branch4, "classify bl fail-closed");

    uint32_t zeros[4] = { 0, 0, 0, 0 };
    info = UsbEnetLogic_ClassifyHookEntry(zeros);
    ck(info.kind == USBENET_HOOK_INVALID && !info.chainable16, "classify zeros invalid");

    uint32_t ones[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
    info = UsbEnetLogic_ClassifyHookEntry(ones);
    ck(info.kind == USBENET_HOOK_INVALID, "classify FFFFFFFF invalid");

    uint32_t blr[4] = { 0x4E800020u, 0x60000000u, 0x60000000u, 0x60000000u };
    info = UsbEnetLogic_ClassifyHookEntry(blr);
    ck(info.kind == USBENET_HOOK_INVALID, "classify blr invalid");

    uint32_t prologue[4] = { 0x7D8802A6u, 0x9421FFE0u, 0x7C0802A6u, 0x90010024u };
    info = UsbEnetLogic_ClassifyHookEntry(prologue);
    ck(info.kind == USBENET_HOOK_PROLOGUE && info.plausiblePrologue && !info.branch4, "classify prologue valido");
    ck(!UsbEnetLogic_ClassifyHookEntry(NULL).chainable16, "classify null invalid");

    ck(UsbEnetLogic_VerifyWord(0x7C0802A6u, 0x7C0802A6u, 0xFFFFFFFFu), "verifyWord exact ok");
    ck(!UsbEnetLogic_VerifyWord(0x7C0802A7u, 0x7C0802A6u, 0xFFFFFFFFu), "verifyWord exact fail");
    ck(UsbEnetLogic_VerifyWord(0x9421FFE0u, 0x94210000u, 0xFFFF0000u), "verifyWord mask ok");
}

static void TestLinkSpeed() {
    ck(UsbEnetLogic_LinkSpeedMbps(0u) == 0u, "link inactive 0");
    ck(UsbEnetLogic_LinkSpeedMbps(0x01u) == 0u, "link active unknown speed 0");
    ck(UsbEnetLogic_LinkSpeedMbps(0x01u | 0x40u) == 1000u, "link active 1G");
    ck(UsbEnetLogic_LinkSpeedMbps(0x01u | 0x02u) == 100u, "link active 100M");
    ck(UsbEnetLogic_LinkSpeedMbps(0x01u | 0x04u) == 10u, "link active 10M");
    ck(UsbEnetLogic_LinkSpeedMbps(0x01u | 0x08u | 0x40u) == 1000u, "link full 1G");
}

static void TestBootGate() {
    // Guard no configurado o activo: bloquea todo trabajo del motor.
    ck(UsbEnetLogic_BootGateBlocks(false, false), "boot gate unconfigured blocks");
    ck(UsbEnetLogic_BootGateBlocks(false, true), "boot gate unconfigured blocks even if flag");
    ck(UsbEnetLogic_BootGateBlocks(true, false), "boot gate active blocks");
    ck(!UsbEnetLogic_BootGateBlocks(true, true), "boot gate ready unblocks");

    // Arranque en frio: margen de 1.5 s tras liberar el guard.
    const uint32_t readyMs = 31000u;
    ck(!UsbEnetLogic_ColdWorkAllowed(true, true, true, readyMs, readyMs + 500u, 1500u,
                                     false, false, 0u, 2500u),
       "enet cold waits guard margin 500ms");
    ck(!UsbEnetLogic_ColdWorkAllowed(true, true, true, readyMs, readyMs + 1499u, 1500u,
                                     false, false, 0u, 2500u),
       "enet cold waits guard margin 1499ms");
    ck(UsbEnetLogic_ColdWorkAllowed(true, true, true, readyMs, readyMs + 1500u, 1500u,
                                    false, false, 0u, 2500u),
       "enet cold allowed at margin 1500ms");

    // Hooks de voz de AmpJack en curso o recien terminados: sigue bloqueado.
    ck(!UsbEnetLogic_ColdWorkAllowed(true, true, true, readyMs, readyMs + 5000u, 1500u,
                                     true, true, readyMs + 5000u, 2500u),
       "enet cold waits voice hooks busy");
    ck(!UsbEnetLogic_ColdWorkAllowed(true, true, true, readyMs, readyMs + 5000u, 1500u,
                                     false, true, readyMs + 4000u, 2500u),
       "enet cold waits voice hooks post margin");
    ck(UsbEnetLogic_ColdWorkAllowed(true, true, true, readyMs, readyMs + 6500u, 1500u,
                                    false, true, readyMs + 4000u, 2500u),
       "enet cold allowed after voice hooks margin");

    // Carga tardia desde dashboard: no aplica margen cold.
    ck(UsbEnetLogic_ColdWorkAllowed(true, true, false, 0u, 1000u, 1500u,
                                    false, false, 0u, 2500u),
       "enet late load immediate");
    // Guard sin configurar nunca permite trabajo aunque cold boot sea falso.
    ck(!UsbEnetLogic_ColdWorkAllowed(false, false, false, 0u, 100000u, 1500u,
                                     false, false, 0u, 2500u),
       "enet unconfigured guard always blocks");

    // Activacion de NicInterfaceFlags solo con guard liberado + motor + chipset.
    ck(!UsbEnetLogic_CanActivateInterface(false, true, true), "no activate before guard release");
    ck(!UsbEnetLogic_CanActivateInterface(true, false, true), "no activate without engine attach");
    ck(!UsbEnetLogic_CanActivateInterface(true, true, false), "no activate before chipset ready");
    ck(UsbEnetLogic_CanActivateInterface(true, true, true), "activate after guard+attach+chipset");

    // Simulacion arranque en frio:
    //  - guard activo: Match/Add solo se almacenan pendientes, worker no corre
    //    DriverEntry/AddDevice/chipset/USB ni rescan.
    //  - al liberar guard + margen: se procesa el Add pendiente y el chipset.
    //  - hotplug posterior al guard no sufre retraso cold.
    bool guardConfigured = true;
    bool guardReady = false;
    bool addPending = false;
    bool engineStarted = false;
    bool chipsetReady = false;
    bool interfaceActive = false;
    int guardBlockedIters = 0;
    for (int i = 0; i < 10; ++i) {
        if (i == 2) addPending = true; // AddDevice durante el logo
        const bool allowed = UsbEnetLogic_ColdWorkAllowed(
            guardConfigured, guardReady, true, 0u, 10000u + i * 100u, 1500u,
            false, false, 0u, 2500u);
        if (!allowed) {
            ++guardBlockedIters;
            continue; // no se ejecuta DriverEntry/AddDevice/chipset
        }
    }
    ck(guardBlockedIters == 10, "cold boot guard blocks all engine iterations");
    ck(addPending && !engineStarted && !interfaceActive, "cold boot Add pending stored without engine/USB work");

    // El guard se libera pero aun falta el margen.
    guardReady = true;
    const uint32_t releaseMs = 20000u;
    const bool allowedAtRelease = UsbEnetLogic_ColdWorkAllowed(
        guardConfigured, guardReady, true, releaseMs, releaseMs + 200u, 1500u,
        false, false, 0u, 2500u);
    ck(!allowedAtRelease && !engineStarted, "cold boot still gated during margin");

    // Margen cumplido: se inicia el motor y se procesa el Add diferido.
    const bool allowedAfter = UsbEnetLogic_ColdWorkAllowed(
        guardConfigured, guardReady, true, releaseMs, releaseMs + 1500u, 1500u,
        false, false, 0u, 2500u);
    ck(allowedAfter, "cold boot engine allowed after guard+margin");
    if (allowedAfter) {
        engineStarted = true;
        if (addPending) { addPending = false; chipsetReady = false; }
    }
    ck(engineStarted && !addPending, "cold boot processes deferred Add after guard");
    ck(!UsbEnetLogic_CanActivateInterface(allowedAfter, engineStarted, chipsetReady),
       "cold activation waits chipset readiness");
    chipsetReady = true;
    if (UsbEnetLogic_CanActivateInterface(allowedAfter, engineStarted, chipsetReady)) {
        interfaceActive = true;
    }
    ck(interfaceActive, "cold ENET interface activates after guard+margin+chipset");

    // [ENET-COLD] sonda pasiva unica: bloqueada durante guard, permitida una
    // sola vez tras guard, sin dispositivo activo/Add pendiente ni USBD.
    ck(!UsbEnetLogic_ShouldColdScanOnce(true, false, true, false, false, false),
       "cold scan blocked during guard");
    ck(UsbEnetLogic_ShouldColdScanOnce(true, true, true, false, false, false),
       "cold scan allowed once after guard");
    ck(!UsbEnetLogic_ShouldColdScanOnce(true, true, true, false, false, true),
       "cold scan never repeats after one pass (done)");
    ck(!UsbEnetLogic_ShouldColdScanOnce(true, true, true, true, false, false),
       "cold scan skips with active device");
    ck(!UsbEnetLogic_ShouldColdScanOnce(true, true, true, false, true, false),
       "cold scan skips with pending add");
    ck(!UsbEnetLogic_ShouldColdScanOnce(true, true, false, false, false, false),
       "cold scan needs usbd registered");
    ck(!UsbEnetLogic_ShouldColdScanOnce(true, false, true, false, false, false),
       "cold scan blocked at guard active");
    ck(!UsbEnetLogic_ShouldColdScanOnce(false, false, true, false, false, false),
       "cold scan blocked without guard configured");

    // Hotplug posterior: con guard ya liberado y coldStarted, no se retrasa.
    ck(UsbEnetLogic_ColdWorkAllowed(true, true, true, 0u, 90000u, 1500u,
                                    false, false, 0u, 2500u),
       "hotplug after released guard keeps working");
}

static void TestColdProbeGate() {
    // Gate estricto de [ENET-COLD]: boot guard + margen 1500 ms + voiceDone
    // + 2.5 s, y nunca si Match/Add ya entrego Ethernet. La exclusion BT/ENET
    // vive en el propietario atomico unico (TestColdOwnerSerialization).
    ck(UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 20000u, 25000u, 1500u,
                                     true, 22000u, 2500u, false),
       "enet cold probe allowed after guard+margin+voiceDone+voiceMargin");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 20000u, 25000u, 1500u,
                                      false, 0u, 2500u, false),
       "enet cold probe blocked until voiceDone known");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 20000u, 24499u, 1500u,
                                      true, 22000u, 2500u, false),
       "enet cold probe blocked at voiceDone+2499ms");
    ck(UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 20000u, 24500u, 1500u,
                                     true, 22000u, 2500u, false),
       "enet cold probe allowed at voiceDone+2500ms");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, true, false, 0u, 30000u, 1500u,
                                      true, 20000u, 2500u, false),
       "enet cold probe blocked without guard release stamp");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 20000u, 21499u, 1500u,
                                      true, 22000u, 2500u, false),
       "enet cold probe blocked at guard margin 1499ms");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 23000u, 24499u, 1500u,
                                      true, 20000u, 2500u, false),
       "enet cold probe blocked during guard margin even with voice done");
    ck(UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 23000u, 24500u, 1500u,
                                     true, 20000u, 2500u, false),
       "enet cold probe allowed at guard margin 1500ms");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, true, true, 20000u, 30000u, 1500u,
                                      true, 22000u, 2500u, true),
       "enet cold probe skipped when Match/Add already delivered adapter");
    ck(!UsbEnetLogic_ColdProbeAllowed(false, false, true, true, 20000u, 30000u, 1500u,
                                      true, 22000u, 2500u, false),
       "enet cold probe blocked while boot guard unconfigured");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, false, true, true, 20000u, 30000u, 1500u,
                                      true, 22000u, 2500u, false),
       "enet cold probe blocked while boot guard active");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, false, false, 0u, 10000u, 1500u,
                                      false, 0u, 2500u, false),
       "enet cold probe late load still waits voiceDone");
    ck(!UsbEnetLogic_ColdProbeAllowed(true, true, false, false, 0u, 12499u, 1500u,
                                      true, 10000u, 2500u, false),
       "enet cold probe late load blocked at voiceDone+2499ms");
    ck(UsbEnetLogic_ColdProbeAllowed(true, true, false, false, 0u, 12500u, 1500u,
                                     true, 10000u, 2500u, false),
       "enet cold probe late load allowed at voiceDone+2500ms");
}

static void TestColdScanCandidateSinglePass() {
    // Candidatos Ethernet allowlist verificados (sin VID 045E ni clases
    // 08/09/E0/01/03) y una sola pasada: 0 resets sin adaptador, 1 maximo con.
    ck(UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "cold scan accepts RTL8153 class 00");
    ck(UsbEnetLogic_IsColdScanCandidate(true, 0x0B95u, 0x1790u, 0x0100u, 0x00u, 0x00u, 0x00u),
       "cold scan accepts AX88179 bcd 0100");
    ck(UsbEnetLogic_IsColdScanCandidate(true, 0x0B95u, 0x1790u, 0x0400u, 0xFFu, 0x00u, 0x00u),
       "cold scan accepts AX88179 bcd 0400 vendor class");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x0B95u, 0x1790u, 0x0500u, 0x00u, 0x00u, 0x00u),
       "cold scan rejects AX88179 bcd outside allowlist range");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x08u, 0x06u, 0x50u),
       "cold scan excludes mass storage class 08");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x09u, 0x00u, 0x00u),
       "cold scan excludes hub class 09");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0xE0u, 0x01u, 0x01u),
       "cold scan excludes BT class E0");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x01u, 0x00u, 0x00u),
       "cold scan excludes audio class 01");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x03u, 0x00u, 0x00u),
       "cold scan excludes HID class 03");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x045Eu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "cold scan excludes Microsoft VID 045E");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x1234u, 0x5678u, 0x0100u, 0x00u, 0x00u, 0x00u),
       "cold scan rejects non allowlist Ethernet");
    ck(!UsbEnetLogic_IsColdScanCandidate(false, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "cold scan skips node without descriptor");

    // Sin adaptador: exactamente 1 pasada, 0 resets, sin repetir en 50 ticks.
    int scanPasses = 0, resets = 0;
    bool done = false;
    for (int tick = 0; tick < 50; ++tick) {
        if (UsbEnetLogic_ShouldColdScanOnce(true, true, true, false, false, done)) {
            ++scanPasses;
            const bool foundAdapter = false;
            if (foundAdapter) ++resets;
            done = true;
        }
    }
    ck(scanPasses == 1 && resets == 0 && done,
       "cold scan without adapter completes exactly one pass/0 resets");

    // Con adaptador allowlist: un unico reset quirurgico y nunca otra pasada.
    scanPasses = 0;
    resets = 0;
    done = false;
    for (int tick = 0; tick < 50; ++tick) {
        if (UsbEnetLogic_ShouldColdScanOnce(true, true, true, false, false, done)) {
            ++scanPasses;
            const bool candidate = UsbEnetLogic_IsColdScanCandidate(
                true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u);
            if (candidate) ++resets; // 1 reset quirurgico sobre el nodo aislado
            done = true;
        }
    }
    ck(scanPasses == 1 && resets == 1,
       "cold scan with adapter emits exactly one surgical reset then stops");
    // Guard/estado previo: nunca hay reset si ya hay dispositivo o Add pendiente.
    ck(!UsbEnetLogic_ShouldColdScanOnce(true, true, true, true, false, false) &&
       !UsbEnetLogic_ShouldColdScanOnce(true, true, true, false, true, false),
       "cold scan emits no reset when adapter/Add already present");
}

static void TestColdOwnerSerialization() {
    ck(UsbColdOwnerPolicy::IsValidOwner(USB_COLD_OWNER_BT) &&
       UsbColdOwnerPolicy::IsValidOwner(USB_COLD_OWNER_ENET) &&
       !UsbColdOwnerPolicy::IsValidOwner(USB_COLD_OWNER_NONE) &&
       !UsbColdOwnerPolicy::IsValidOwner(3),
       "cold owner enum valid BT/ENET only");
    ck(UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_BT, USB_COLD_OWNER_NONE,
                                      1000u, false, 0u),
       "BT can acquire free cold owner");
    ck(UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, USB_COLD_OWNER_NONE,
                                      1000u, false, 0u),
       "ENET can acquire free cold owner");
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, USB_COLD_OWNER_BT,
                                       1000u, false, 0u),
       "ENET blocked while BT owns cold turn");
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_BT, USB_COLD_OWNER_ENET,
                                       1000u, false, 0u),
       "BT blocked while ENET owns cold turn");
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_BT, USB_COLD_OWNER_BT,
                                       1000u, false, 0u),
       "cold owner is non reentrant single atomic state");
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_NONE, USB_COLD_OWNER_NONE,
                                       1000u, false, 0u),
       "invalid owner cannot acquire");

    // Un reset real arma una unica pausa de 1.5 s que bloquea al otro modulo.
    const uint32_t until = UsbColdOwnerPolicy::PauseUntilForRelease(true, 1000u, 1500u);
    ck(until == 2500u, "release after real reset arms 1500ms pause");
    ck(UsbColdOwnerPolicy::PauseActiveAfterRelease(true, 2499u, until),
       "pause active at 1499ms after reset");
    ck(!UsbColdOwnerPolicy::PauseActiveAfterRelease(true, 2500u, until),
       "pause ends exactly at 1500ms");
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, USB_COLD_OWNER_NONE,
                                       2499u, true, until),
       "ENET blocked inside 1.5s pause after BT reset");
    ck(UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, USB_COLD_OWNER_NONE,
                                      2500u, true, until),
       "ENET allowed at end of BT reset pause");
    ck(UsbColdOwnerPolicy::IsBlocked(USB_COLD_OWNER_BT, 1200u, false, 0u),
       "active BT owner blocks USBD rescan");
    ck(UsbColdOwnerPolicy::IsBlocked(USB_COLD_OWNER_NONE, 2499u, true, until),
       "active reset pause blocks USBD rescan");
    ck(!UsbColdOwnerPolicy::IsBlocked(USB_COLD_OWNER_NONE, 2500u, true, until),
       "USBD rescan unblocked at pause end");

    // ENET sin adaptador (0 resets): no arma pausa ni retiene/difiere a BT.
    const uint32_t noneUntil = UsbColdOwnerPolicy::PauseUntilForRelease(false, 1000u, 1500u);
    ck(noneUntil == 0u, "release with 0 resets arms no pause");
    ck(!UsbColdOwnerPolicy::PauseActiveAfterRelease(false, 1000u, noneUntil),
       "0 resets no pause active");
    ck(UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_BT, USB_COLD_OWNER_NONE,
                                      1000u, true, noneUntil),
       "BT allowed immediately after ENET 0-reset release (no defer loop)");
    ck(!UsbColdOwnerPolicy::IsBlocked(USB_COLD_OWNER_NONE, 1000u, true, noneUntil),
       "owner free immediately after ENET 0-reset release");

    // Simulacion de transiciones reales con un unico propietario atomico.
    int owner = USB_COLD_OWNER_BT;
    uint32_t pauseUntil = 0u;
    bool pauseKnown = false;
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, owner, 1000u,
                                       pauseKnown, pauseUntil),
       "sim ENET denied while BT owner active");
    owner = USB_COLD_OWNER_NONE;
    pauseUntil = UsbColdOwnerPolicy::PauseUntilForRelease(false, 1000u, 1500u);
    pauseKnown = (pauseUntil != 0u);
    ck(UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, owner, 1000u,
                                      pauseKnown, pauseUntil),
       "sim ENET acquires immediately after BT no-reset release");
    owner = USB_COLD_OWNER_ENET;
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_BT, owner, 1100u,
                                       pauseKnown, pauseUntil),
       "sim BT deferred only while ENET scan owns turn");
    owner = USB_COLD_OWNER_NONE;
    pauseUntil = UsbColdOwnerPolicy::PauseUntilForRelease(false, 1100u, 1500u);
    pauseKnown = (pauseUntil != 0u);
    ck(UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_BT, owner, 1100u,
                                      pauseKnown, pauseUntil),
       "sim BT acquires same ms after ENET 0-reset release");
}

static void TestLifecycleProgressionAndColdRetry() {
    // Progresion InitStage Ethernet: Add acoplado pero InitStage=0 no es valido;
    // solo cuenta cuando InitStage avanza (>0) y se diagnostica a los 2 s.
    ck(!UsbEnetLifecyclePolicy::InitAttached(0u, true),
       "InitStage=0 no cuenta como acoplado aunque DeviceAttached=1");
    ck(!UsbEnetLifecyclePolicy::InitAttached(0u, false) &&
       !UsbEnetLifecyclePolicy::InitAttached(1u, false),
       "InitStage sin DeviceAttached no es valido");
    ck(UsbEnetLifecyclePolicy::InitAttached(1u, true) &&
       UsbEnetLifecyclePolicy::InitAttached(5u, true),
       "InitStage>0 con DeviceAttached=1 es acoplado valido");
    ck(!UsbEnetLifecyclePolicy::NeedsStage0Diagnostic(0u, 1999u) &&
       UsbEnetLifecyclePolicy::NeedsStage0Diagnostic(0u, 2000u) &&
       !UsbEnetLifecyclePolicy::NeedsStage0Diagnostic(1u, 2000u),
       "diagnostico detallado si InitStage no avanza en 2 s");
    ck(UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(true, true, true) &&
        !UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(false, true, true) &&
        !UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(true, false, true) &&
        !UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(true, true, false),
        "AddDevice Ethernet exige PASSIVE_LEVEL + motor + runtime");
    const uint32_t key = UsbEnetLifecyclePolicy::MatchKey(0x0BDAu, 0x8153u);
    ck(UsbEnetLifecyclePolicy::AddCallbackQueued(key, 0x0BDAu, 0x8153u) &&
        !UsbEnetLifecyclePolicy::AddCallbackQueued(key, 0x0B95u, 0x1790u) &&
        !UsbEnetLifecyclePolicy::AddCallbackQueued(0u, 0x0BDAu, 0x8153u),
       "callback AddDevice empareja solo VID:PID del match pendiente");
    ck(UsbEnetLogic_CanActivateInterface(true, true, true) &&
        !UsbEnetLogic_CanActivateInterface(false, true, true) &&
        !UsbEnetLogic_CanActivateInterface(true, false, true) &&
        !UsbEnetLogic_CanActivateInterface(true, true, false),
       "interfaz NIC solo se activa con guard liberado + add + chipset listo");
    ck(UsbEnetLifecyclePolicy::ApplyNicInterfaceFlags(0x03u) == 0x0Bu,
       "NicInterfaceFlags 0x03 -> 0x0B solo al activar interfaz");

    // Reintento quirurgico acotado [ENET-COLD]: hasta 3 intentos totales
    // (inicial + 2 reintentos) espaciados exactamente 2500 ms.
    uint32_t attempts = 0u;
    uint32_t now = 1000u;
    uint32_t next = 0u;
    ck(UsbEnetColdRetryPolicy::NextAction(false, attempts, now, next) == USB_ENET_COLD_RETRY_NOW,
       "ENET-COLD intento inicial inmediato");
    ++attempts;
    next = UsbEnetColdRetryPolicy::NextRetryAt(now);
    ck(next == 3500u, "proximo reintento ENET-COLD a +2500 ms");
    ck(UsbEnetColdRetryPolicy::NextAction(false, attempts, now + 2499u, next) == USB_ENET_COLD_RETRY_WAIT,
       "reintento ENET-COLD espera hasta 2500 ms");
    ck(UsbEnetColdRetryPolicy::NextAction(false, attempts, now + 2500u, next) == USB_ENET_COLD_RETRY_NOW,
       "reintento 2/3 a los 2500 ms");
    ++attempts;
    now += 2500u;
    next = UsbEnetColdRetryPolicy::NextRetryAt(now);
    ck(UsbEnetColdRetryPolicy::NextAction(false, attempts, now + 2499u, next) == USB_ENET_COLD_RETRY_WAIT,
       "reintento 3/3 espera otros 2500 ms");
    ck(UsbEnetColdRetryPolicy::NextAction(false, attempts, now + 2500u, next) == USB_ENET_COLD_RETRY_NOW,
       "reintento 3/3 a los 5000 ms");
    ++attempts;
    ck(UsbEnetColdRetryPolicy::IsExhausted(attempts) &&
       UsbEnetColdRetryPolicy::NextAction(false, attempts, now + 5000u, next) == USB_ENET_COLD_RETRY_DONE,
       "3/3 intentos agotados: sin cuarto reintento ni bucle");
    ck(UsbEnetColdRetryPolicy::NextAction(true, 1u, now, next) == USB_ENET_COLD_RETRY_DONE,
       "si llega Match/Add se cancelan los reintentos ENET-COLD");

    // Exclusiones universales intactas: 0x045E y clases 08/09/E0 nunca entran.
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x045Eu, 0x02B8u, 0x0100u, 0x00u, 0x00u, 0x00u),
       "ENET-COLD excluye siempre Microsoft 0x045E");
    ck(!UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x08u, 0x00u, 0x00u) &&
       !UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x09u, 0x00u, 0x00u) &&
       !UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0xE0u, 0x01u, 0x01u),
       "ENET-COLD excluye clases 08 storage, 09 hub y E0 BT aun con VID allowlist");
    ck(UsbEnetLogic_IsColdScanCandidate(true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "ENET-COLD acepta adaptador allowlist no excluido");
    // Reintento solo sobre el mismo hub/puerto allowlist revalidado.
    ck(UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
           10u, 3u, 10u, 3u, true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u,
           0x0BDAu, 0x8153u),
       "reintento permitido sobre mismo hub/puerto con descriptor allowlist revalidado");
    ck(!UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
           10u, 3u, 10u, 4u, true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u,
           0x0BDAu, 0x8153u),
       "reintento rechazado si cambia el puerto");
    ck(!UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
           10u, 3u, 11u, 3u, true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u,
           0x0BDAu, 0x8153u),
       "reintento rechazado si cambia el hub");
    ck(!UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
           10u, 3u, 10u, 3u, false, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u,
           0x0BDAu, 0x8153u),
       "reintento rechazado si el descriptor no se puede revalidar");
    ck(!UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
           10u, 3u, 10u, 3u, true, 0x0B95u, 0x1790u, 0x0200u, 0x00u, 0x00u, 0x00u,
           0x0BDAu, 0x8153u),
       "reintento rechazado si cambia VID:PID del adaptador");
    ck(!UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
           10u, 3u, 10u, 3u, true, 0x0BDAu, 0x8153u, 0x3000u, 0xE0u, 0x01u, 0x01u,
           0x0BDAu, 0x8153u),
       "reintento rechazado si el nodo revalidado cae en clase excluida");
    // Sin adaptador: se mantiene exactamente 1 pasada pasiva / 0 resets.
    bool done = false;
    int passes = 0;
    for (int t = 0; t < 20; ++t) {
        if (UsbEnetLogic_ShouldColdScanOnce(true, true, true, false, false, done)) {
            ++passes;
            done = true;
        }
    }
    ck(passes == 1 && done, "sin adaptador ENET-COLD termina en 1 pasada y 0 resets");
}

static void TestDeferredHotplug() {
    const uint16_t ids[][3] = {
        {0x0B95u, 0x1790u, 0x0100u}, {0x0B95u, 0x1790u, 0x0200u},
        {0x0B95u, 0x1790u, 0x0300u}, {0x0B95u, 0x1790u, 0x0400u},
        {0x0B95u, 0x178Au, 0x0100u}, {0x0B95u, 0x1780u, 0x0100u},
        {0x0BDAu, 0x8153u, 0x3000u}, {0x2357u, 0x0601u, 0x3000u}
    };
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); ++i) {
        const uint16_t vid = ids[i][0], pid = ids[i][1], revision = ids[i][2];
        const bool mayMatch = UsbEnetLogic_ShouldClaim(vid, pid, revision, 0, 0xFFu, 0xFFu);
        const uint32_t pending = mayMatch ? UsbEnetLifecyclePolicy::MatchKey(vid, pid) : 0u;
        const bool queued = UsbEnetLifecyclePolicy::AddCallbackQueued(pending, vid, pid);
        ck(queued, "primera insercion: Match y Add aceptan sin DriverEntry");
        ck(!UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(false, true, true),
           "Add no puede entrar al motor en DPC ni siquiera si ya se inicializo");
        ck(!UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(true, false, true),
           "worker no llama al motor antes de DriverEntry");
        ck(queued && UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(true, true, true),
           "primer worker pasivo puede correr Add tras DriverEntry");
        ck(!UsbEnetLifecyclePolicy::AddCallbackQueued(0u, vid, pid),
           "Add duplicado no consume una reserva ya entregada");
        ck(!UsbEnetLifecyclePolicy::ShouldPrepareAdd(true, true) &&
           !UsbEnetLifecyclePolicy::ShouldPrepareAdd(false, false) &&
           UsbEnetLifecyclePolicy::ShouldPrepareAdd(true, false),
           "Remove pendiente o degradacion omiten DriverEntry y endpoints antes del acuse");
        ck(!UsbEnetLogic_CanActivateInterface(true, true, false),
           "DeviceAttached con InitStage=0 no publica flags");
        const bool active = UsbEnetLogic_CanActivateInterface(true, true, true);
        ck(active && UsbEnetLifecyclePolicy::ApplyNicInterfaceFlags(0x03u) == 0x0Bu,
           "completado ready permite publicar bit NIC");
        ck(!UsbEnetLogic_ShouldClaim(vid, pid, revision, 0xE0u, 0xFFu, 0xFFu),
           "Bluetooth nunca se reclama como Ethernet, aun con VID:PID allowlist");
    }
}

static void TestColdEnumerationWithBluetooth() {
    ck(!UsbEnetLogic_ColdWorkAllowed(true, false, true, 0, 1000, 1500, false, false, 0, 2500),
       "logo bloquea trabajo de Ethernet aunque el nodo ya exista");
    ck(!UsbEnetLogic_ColdWorkAllowed(true, true, false, 0, 1000, 1500, true, false, 0, 2500),
       "hooks de voz ocupados tambien bloquean la primera alta en caliente");
    const uint32_t now = 35000u;
    const uint32_t pause = UsbColdOwnerPolicy::PauseUntilForRelease(true, now, 1500u);
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, USB_COLD_OWNER_BT, now, false, 0u) &&
       !UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, USB_COLD_OWNER_NONE, pause - 1, true, pause) &&
       UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_ENET, USB_COLD_OWNER_NONE, pause, true, pause),
       "sonda espera turno y pausa de BT antes de emitir reset");
    ck(!UsbColdOwnerPolicy::CanAcquire(USB_COLD_OWNER_BT, USB_COLD_OWNER_ENET, pause, false, 0u),
       "BT no emite reset mientras ENET tiene el turno");
    const bool match = UsbEnetLogic_ShouldClaim(0x0BDAu, 0x8153u, 0x3000u, 0, 0xFFu, 0xFFu);
    const uint32_t key = match ? UsbEnetLifecyclePolicy::MatchKey(0x0BDAu, 0x8153u) : 0u;
    const bool delivered = UsbEnetLifecyclePolicy::AddCallbackQueued(key, 0x0BDAu, 0x8153u);
    ck(delivered && UsbEnetColdRetryPolicy::NextAction(delivered, 1, pause, 0) == USB_ENET_COLD_RETRY_DONE,
       "si USBD entrega Match/Add durante el turno de ENET, no se hace un segundo reset");
    ck(!UsbEnetLifecyclePolicy::AddCallbackQueued(key, 0x0A12u, 0x0001u),
       "el Add del dongle BT no consume el Match pendiente de Ethernet");
    ck(UsbEnetColdRetryPolicy::IsPortListed(0x100u, 3u, 0x100u, 0x88u),
       "reoferta solo el bit del puerto Ethernet ya localizado");
    ck(!UsbEnetColdRetryPolicy::IsPortListed(0x100u, 2u, 0x100u, 0x88u) &&
       !UsbEnetColdRetryPolicy::IsPortListed(0x100u, 3u, 0x200u, 0x88u) &&
       !UsbEnetColdRetryPolicy::IsPortListed(0x100u, 8u, 0x100u, 0xFFu),
       "no reoferta a otro puerto u otro hub ni usa un indice fuera de rango");

    // Politica multi-puerto de [ENET-COLD]: omitir nodos ya reclamados
    // (DriverObject != NULL) y seguir buscando un nodo allowlist libre; si todos
    // estan reclamados, terminar con 0 resets por seguridad.
    ck(!UsbEnetColdRetryPolicy::CanSelectColdScanNode(true, false),
       "nodo allowlist ya reclamado (DriverObject != NULL) nunca se selecciona");
    ck(!UsbEnetColdRetryPolicy::CanSelectColdScanNode(false, true),
       "nodo no allowlist aunque libre nunca se selecciona");
    ck(UsbEnetColdRetryPolicy::CanSelectColdScanNode(true, true),
       "nodo allowlist libre (DriverObject == NULL) se selecciona");
    {
        struct FakePort { uint16_t vid; uint16_t pid; uint16_t bcd; uint8_t cls; bool drvNull; };
        const FakePort hub1[] = {
            { 0x045Eu, 0x02AEu, 0x0100u, 0x00u, true  }, // MS excluido
            { 0x0BDAu, 0x8153u, 0x3000u, 0x00u, false }, // p=3 reclamado
            { 0x0BDAu, 0x8153u, 0x3000u, 0x00u, true  }  // p=4 libre
        };
        int chosen = -1;
        int skipped = 0;
        for (int i = 0; i < 3; ++i) {
            const bool cand = UsbEnetLogic_IsColdScanCandidate(true, hub1[i].vid, hub1[i].pid,
                                                               hub1[i].bcd, hub1[i].cls, 0u, 0u);
            if (!cand) continue;
            if (!UsbEnetColdRetryPolicy::CanSelectColdScanNode(cand, hub1[i].drvNull)) {
                ++skipped;
                continue;
            }
            chosen = i;
            break;
        }
        ck(skipped == 1 && chosen == 2,
           "escaneo cold salta nodo allowlist reclamado y elige el siguiente nodo allowlist libre");

        const FakePort hubAllClaimed[] = {
            { 0x0BDAu, 0x8153u, 0x3000u, 0x00u, false },
            { 0x0BDAu, 0x8153u, 0x3000u, 0x00u, false }
        };
        chosen = -1;
        skipped = 0;
        for (int i = 0; i < 2; ++i) {
            const bool cand = UsbEnetLogic_IsColdScanCandidate(true, hubAllClaimed[i].vid,
                                                               hubAllClaimed[i].pid,
                                                               hubAllClaimed[i].bcd,
                                                               hubAllClaimed[i].cls, 0u, 0u);
            if (!cand) continue;
            if (!UsbEnetColdRetryPolicy::CanSelectColdScanNode(cand, hubAllClaimed[i].drvNull)) {
                ++skipped;
                continue;
            }
            chosen = i;
            break;
        }
        ck(skipped == 2 && chosen == -1,
           "si todos los nodos allowlist estan reclamados, no se selecciona ninguno (0 resets)");
    }
}

static void TestColdOwnershipConfigAndBtDefer() {
    // Propiedad universal de nodos compuestos (UsbdInterfaceLevelDriverObject):
    ck(UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(true, true, false, 0u, 0u),
       "nodo allowlist con DriverObject==NULL es elegible");
    ck(UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(true, false, true, 1u, 0u),
       "padre UsbdInterfaceLevelDriverObject con 1 hijo valido y 0 reclamados es elegible (RTL8153/AX88179)");
    ck(!UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(true, false, true, 0u, 0u),
       "padre UsbdInterfaceLevelDriverObject sin hijos validos rechazado (fail-closed)");
    ck(!UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(true, false, true, 2u, 1u),
       "padre UsbdInterfaceLevelDriverObject con algun hijo reclamado rechazado");
    ck(!UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(true, false, false, 1u, 0u),
       "nodo reclamado por driver ajeno (ej. p=3 0x8017C2E8) rechazado");
    ck(!UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(false, true, false, 0u, 0u),
       "descriptor no candidato rechazado incluso con DriverObject==NULL");
    ck(!UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(false, false, true, 1u, 0u),
       "descriptor no candidato rechazado en padre compuesto");

    // Validacion de Configuration Descriptor leido por EP0 HW:
    const uint8_t rtl8153Cfg[] = {
        9, 2, 18, 0, 1, 1, 0, 0xA0, 50,
        9, 4, 0, 0, 3, 0xFF, 0xFF, 0x00, 0
    };
    ck(UsbEnetLogic_ValidateConfigDescriptor(rtl8153Cfg, sizeof(rtl8153Cfg)),
       "config descriptor RTL8153 vendor 0xFF/0xFF aceptado");

    const uint8_t cdcEcmCfg[] = {
        9, 2, 27, 0, 2, 1, 0, 0xA0, 50,
        9, 4, 0, 0, 1, 0x02, 0x06, 0x00, 0,
        9, 4, 1, 0, 2, 0x0A, 0x00, 0x00, 0
    };
    ck(UsbEnetLogic_ValidateConfigDescriptor(cdcEcmCfg, sizeof(cdcEcmCfg)),
       "config descriptor CDC-ECM 0x02/0x0A aceptado");

    const uint8_t mscCfg[] = {
        9, 2, 18, 0, 1, 1, 0, 0x80, 50,
        9, 4, 0, 0, 2, 0x08, 0x06, 0x50, 0
    };
    ck(!UsbEnetLogic_ValidateConfigDescriptor(mscCfg, sizeof(mscCfg)),
       "config descriptor Mass Storage 0x08 rechazado");

    const uint8_t mixedMscEnetCfg[] = {
        9, 2, 27, 0, 2, 1, 0, 0x80, 50,
        9, 4, 0, 0, 3, 0xFF, 0xFF, 0x00, 0,
        9, 4, 1, 0, 2, 0x08, 0x06, 0x50, 0
    };
    ck(!UsbEnetLogic_ValidateConfigDescriptor(mixedMscEnetCfg, sizeof(mixedMscEnetCfg)),
       "dispositivo mixto con interfaz Mass Storage 0x08 rechazado");

    const uint8_t btCfg[] = {
        9, 2, 18, 0, 1, 1, 0, 0xE0, 50,
        9, 4, 0, 0, 3, 0xE0, 0x01, 0x01, 0
    };
    const uint8_t hidCfg[] = {
        9, 2, 18, 0, 1, 1, 0, 0xA0, 50,
        9, 4, 0, 0, 1, 0x03, 0x01, 0x01, 0
    };
    const uint8_t audioCfg[] = {
        9, 2, 18, 0, 1, 1, 0, 0xA0, 50,
        9, 4, 0, 0, 0, 0x01, 0x01, 0x00, 0
    };
    ck(!UsbEnetLogic_ValidateConfigDescriptor(btCfg, sizeof(btCfg)) &&
       !UsbEnetLogic_ValidateConfigDescriptor(hidCfg, sizeof(hidCfg)) &&
       !UsbEnetLogic_ValidateConfigDescriptor(audioCfg, sizeof(audioCfg)),
       "configs BT 0xE0, HID 0x03 y Audio 0x01 rechazados para Ethernet");
    ck(!UsbEnetLogic_ValidateConfigDescriptor(NULL, 18u) &&
       !UsbEnetLogic_ValidateConfigDescriptor(rtl8153Cfg, 8u),
       "config nulo o truncado rechazado");

    // Defer de ENET-COLD mientras BT-COLD/HCI init esta activo (tope 12 s):
    ck(!UsbEnetColdRetryPolicy::ShouldDeferForBt(false, 40000u, 40500u, 12000u),
       "sin actividad BT no se difiere ENET-COLD");
    ck(UsbEnetColdRetryPolicy::ShouldDeferForBt(true, 0u, 40500u, 12000u),
       "con BT activo y marca inicial pendiente se difiere ENET-COLD");
    ck(UsbEnetColdRetryPolicy::ShouldDeferForBt(true, 40000u, 51999u, 12000u),
       "con BT activo antes de 12 s se difiere ENET-COLD");
    ck(!UsbEnetColdRetryPolicy::ShouldDeferForBt(true, 40000u, 52000u, 12000u),
       "al cumplir tope de 12 s ENET-COLD deja de diferirse (sin starvation)");
}

static void TestUnrecognizedCacheFallbackAndTxStability() {
    // 1) Fallback acotado para puertos en UnrecognizedPort (0x801A7FA0) cuando EP0 falla:
    ck(UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
           true, true, true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "RTL8153 sin reclamar en UnrecognizedPort permite fallback cache acotado");
    ck(UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
           true, true, true, 0x2357u, 0x0601u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "TP-Link UE300 sin reclamar en UnrecognizedPort permite fallback cache acotado");
    ck(UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
           true, true, true, 0x0B95u, 0x1790u, 0x0100u, 0x00u, 0x00u, 0x00u),
       "AX88179 sin reclamar en UnrecognizedPort permite fallback cache acotado");
    ck(!UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
            false, true, true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "nodo reclamado nunca permite fallback cache");
    ck(!UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
            true, false, true, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "puerto fuera de UnrecognizedPort nunca permite fallback cache");
    ck(!UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
            true, true, false, 0x0BDAu, 0x8153u, 0x3000u, 0x00u, 0x00u, 0x00u),
       "sin descriptor cache valido nunca permite fallback cache");
    ck(!UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
            true, true, true, 0x045Eu, 0x028Eu, 0x0100u, 0xFFu, 0x5Du, 0x01u) &&
       !UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
            true, true, true, 0x0BDAu, 0x8153u, 0x3000u, 0x08u, 0x06u, 0x50u) &&
       !UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
            true, true, true, 0x0BDAu, 0x8153u, 0x3000u, 0x09u, 0x00u, 0x00u) &&
       !UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
            true, true, true, 0x2357u, 0x0604u, 0x0200u, 0xE0u, 0x01u, 0x01u),
       "exclusiones 045E/MassStorage/Hub/BT se mantienen en fallback cache");

    // 2) Seleccion segura de operacion de reenumeracion (fail-closed):
    ck(UsbEnetColdRetryPolicy::ChooseColdReenumOp(false, true, true) == USB_ENET_COLD_OP_REPORT_CONNECT,
       "fallback cache en UnrecognizedPort solo usa UsbdReportDeviceConnect");
    ck(UsbEnetColdRetryPolicy::ChooseColdReenumOp(true, true, true) == USB_ENET_COLD_OP_REPORT_CONNECT,
       "HW EP0 verificado en UnrecognizedPort prioriza UsbdReportDeviceConnect");
    ck(UsbEnetColdRetryPolicy::ChooseColdReenumOp(false, true, false) == USB_ENET_COLD_OP_NONE,
       "sin HW EP0 y sin ReportConnect falla cerrado (nunca UsbdResetDevice)");
    ck(UsbEnetColdRetryPolicy::ChooseColdReenumOp(false, false, true) == USB_ENET_COLD_OP_NONE,
       "sin HW EP0 y fuera de UnrecognizedPort falla cerrado (nunca UsbdResetDevice)");
    ck(UsbEnetColdRetryPolicy::ChooseColdReenumOp(true, false, true) == USB_ENET_COLD_OP_RESET_DEVICE,
       "con HW EP0 verificado fuera de UnrecognizedPort permite UsbdResetDevice quirurgico");

    // 3) RTL8153 TX FramedLength: la suma de paquetes debe cuadrar exacto con BufferLength:
    {
        const uint32_t frames[] = { 60u, 61u, 1514u, 73u, 1472u };
        uint32_t totalBytes = 0u;
        uint32_t pktLens[5] = { 0, 0, 0, 0, 0 };
        for (int i = 0; i < 5; ++i) {
            pktLens[i] = UsbEnetLogic_Rtl8153TxFramedLength(totalBytes, frames[i]);
            totalBytes += pktLens[i];
        }
        ck(pktLens[0] == 68u && pktLens[1] == 69u && pktLens[2] == 1525u,
           "RTL8153 TX FramedLength incluye padding de alineacion a 4B + descriptor de 8B + trama");
        uint32_t remaining = totalBytes;
        int counted = 0;
        for (int i = 0; i < 5 && remaining != 0u; ++i) {
            ck(pktLens[i] <= remaining, "RTL8153 CountXmitTrackerFrames nunca subdesborda Remaining");
            remaining -= pktLens[i];
            ++counted;
        }
        ck(remaining == 0u && counted == 5,
           "RTL8153 CountXmitTrackerFrames cierra exacto a 0 tras los 5 frames agregados");
    }

    // 4) AX88179 terminador de 1 byte en limites exactos de maxPacket (512B):
    ck(UsbEnetLogic_Ax88179TxTerminatorLength(512u, 512u) == 1u &&
       UsbEnetLogic_Ax88179TxTerminatorLength(1024u, 512u) == 1u &&
       UsbEnetLogic_Ax88179TxTerminatorLength(1536u, 512u) == 1u,
       "AX88179 añade 1 byte terminador en multiplos exactos de 512B");
    ck(UsbEnetLogic_Ax88179TxTerminatorLength(1522u, 512u) == 0u &&
       UsbEnetLogic_Ax88179TxTerminatorLength(510u, 512u) == 0u &&
       UsbEnetLogic_Ax88179TxTerminatorLength(512u, 0u) == 0u,
       "AX88179 no añade terminador fuera de limite o con maxPacket=0");

    // 5) Politica de recuperacion acotada de pipes para RTL8153:
    ck(!UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0x00000000u, 5000u, 0u, 1000u),
       "STATUS_SUCCESS no programa reset de endpoint");
    ck(!UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(true, 0xC0051011u, 5000u, 0u, 1000u),
       "durante parada/reset no programa reset de endpoint");
    ck(!UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0xC0000120u, 5000u, 0u, 1000u) &&
       !UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0xC00002B6u, 5000u, 0u, 1000u) &&
       !UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0xC000009Du, 5000u, 0u, 1000u),
       "STATUS_CANCELLED y desconexion fisica no disparan reset de endpoint");
    ck(UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0xC0051011u, 5000u, 0u, 1000u) &&
       UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0xC000003Cu, 5000u, 0u, 1000u),
       "error real de pipe (STALL/overrun) programa reset acotado del endpoint");
    ck(!UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0xC0051011u, 5999u, 5000u, 1000u) &&
       UsbEnetRtl8153ErrorPolicy::ShouldSchedulePipeReset(false, 0xC0051011u, 6000u, 5000u, 1000u),
       "cooldown de 1000 ms impide tormenta de resets de endpoint");
}

static void TestAx88179Rev0200AndExpandedAdapters() {
    // 1) AX88179 rev 0200 y sub-revisiones (0201), mas fail-closed en >= 0500:
    ck(UsbEnetLogic_IsAllowedId(0x0B95u, 0x1790u, 0x0200u),
       "AX88179A/B 0B95:1790 rev 0200 permitido");
    ck(UsbEnetLogic_IsAllowedId(0x0B95u, 0x1790u, 0x0201u),
       "AX88179A/B 0B95:1790 sub-revision 0201 normalizada a 0200");
    ck(UsbEnetLogic_Ax179MajorRevision(0x0B95u, 0x0200u) == 0x0200u &&
       UsbEnetLogic_Ax179MajorRevision(0x0B95u, 0x0201u) == 0x0200u &&
       strcmp(UsbEnetLogic_ChipsetName(0x0B95u, 0x1790u, 0x0200u), "AX88179A/B") == 0,
       "AX88179 rev 0200/0201 mapea a AX88179A/B");
    ck(UsbEnetLogic_SupportsDualConfigSwitch(0x0B95u, 0x1790u, 0x0200u) &&
       UsbEnetLogic_SupportsDualConfigSwitch(0x0B95u, 0x1790u, 0x0201u) &&
       UsbEnetLogic_SupportsDualConfigSwitch(0x0B95u, 0x1790u, 0x0300u) &&
       UsbEnetLogic_SupportsDualConfigSwitch(0x0B95u, 0x1790u, 0x0400u) &&
       !UsbEnetLogic_SupportsDualConfigSwitch(0x0B95u, 0x1790u, 0x0100u),
       "solo AX88179A/B/772D/279 (rev 0200..0400) activan cambio CDC->Vendor");
    ck(!UsbEnetLogic_IsAllowedId(0x0B95u, 0x1790u, 0x0500u) &&
       !UsbEnetLogic_IsAllowedId(0x0B95u, 0x1790u, 0x0000u),
       "AX88179 revisiones desconocidas (0000 / 0500) rechazadas fail-closed");

    // 2) Adaptadores OEM verificados en Linux (AX88179, AX88178, RTL8153/B):
    const uint16_t oemAx179[][3] = {
        {0x04B4u, 0x3610u, 0x0100u}, {0x2001u, 0x4A00u, 0x0100u},
        {0x0DF6u, 0x0072u, 0x0100u}, {0x04E8u, 0xA100u, 0x0100u},
        {0x17EFu, 0x304Bu, 0x0100u}, {0x050Du, 0x0128u, 0x0200u},
        {0x0930u, 0x0A13u, 0x0100u}, {0x0711u, 0x0179u, 0x0001u},
        {0x07C9u, 0x000Eu, 0x0200u}, {0x07C9u, 0x000Fu, 0x0200u},
        {0x07C9u, 0x0010u, 0x0200u}
    };
    for (size_t i = 0; i < sizeof(oemAx179) / sizeof(oemAx179[0]); ++i) {
        ck(UsbEnetLogic_IsAllowedId(oemAx179[i][0], oemAx179[i][1], oemAx179[i][2]),
           "OEM AX88179/A verificado permitido");
    }

    const uint16_t oemAx178[][2] = {
        {0x08DDu, 0x0114u}, {0x0411u, 0x006Eu}, {0x0DF6u, 0x0056u},
        {0x0DF6u, 0x061Cu}, {0x0789u, 0x0160u}, {0x1737u, 0x0039u},
        {0x04BBu, 0x0930u}, {0x050Du, 0x5055u}, {0x14EAu, 0xAB11u}
    };
    for (size_t i = 0; i < sizeof(oemAx178) / sizeof(oemAx178[0]); ++i) {
        ck(UsbEnetLogic_IsAllowedId(oemAx178[i][0], oemAx178[i][1], 0x0100u) &&
           strcmp(UsbEnetLogic_ChipsetName(oemAx178[i][0], oemAx178[i][1], 0x0100u), "AX88178") == 0,
           "OEM AX88178 verificado permitido");
    }

    const uint16_t oemRtl[][2] = {
        {0x2357u, 0x0602u}, {0x04E8u, 0xA101u}, {0x13B1u, 0x0041u},
        {0x0955u, 0x09FFu}, {0x2001u, 0xB301u}, {0x413Cu, 0xB097u},
        {0x0B05u, 0x1976u}, {0x20F4u, 0xE02Bu}, {0x20F4u, 0xE02Cu},
        {0x17EFu, 0x304Fu}, {0x17EFu, 0x721Eu}, {0x17EFu, 0xA387u}
    };
    for (size_t i = 0; i < sizeof(oemRtl) / sizeof(oemRtl[0]); ++i) {
        ck(UsbEnetLogic_IsAllowedId(oemRtl[i][0], oemRtl[i][1], 0x3000u) &&
           UsbEnetLogic_SupportsDualConfigSwitch(oemRtl[i][0], oemRtl[i][1], 0x3000u) &&
           strcmp(UsbEnetLogic_ChipsetName(oemRtl[i][0], oemRtl[i][1], 0x3000u), "RTL8153/B") == 0,
           "OEM RTL8153/B verificado permitido");
    }

    // 3) Exclusiones absolutas de Microsoft (0x045E) intactas:
    bool sw = false;
    ck(!UsbEnetLogic_IsAllowedId(0x045Eu, 0x07ABu, 0x3000u) &&
       !UsbEnetLogic_IsAllowedId(0x045Eu, 0x0C5Eu, 0x3000u) &&
       !UsbEnetLogic_SupportsDualConfigSwitch(0x045Eu, 0x07ABu, 0x3000u) &&
       !UsbEnetLogic_ShouldClaimEx(0x045Eu, 0x07ABu, 0x3000u, 0x00u, 2u, 0u, 0x02u, 0x0Du, &sw) &&
       !UsbEnetLogic_IsColdScanCandidate(true, 0x045Eu, 0x07ABu, 0x3000u, 0x00u, 0x00u, 0x00u),
       "Microsoft 0x045E sigue estrictamente excluido en allowlist, dual-config y cold scan");

    // 4) UsbEnetLogic_ShouldClaimEx para CDC-NCM / CDC-ECM en Config 1 -> Vendor Config 2:
    sw = false;
    ck(UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0200u, 0x00u, 2u, 0u, 0x02u, 0x0Du, &sw) && sw,
       "AX88179A rev 0200 con numConfigs=2 y CDC-NCM 02/0D en if=0 activa cambio de configuracion");
    sw = false;
    ck(UsbEnetLogic_ShouldClaimEx(0x0BDAu, 0x8153u, 0x3100u, 0x00u, 2u, 0u, 0x02u, 0x06u, &sw) && sw,
       "RTL8153B con numConfigs=2 y CDC-ECM 02/06 en if=0 activa cambio de configuracion");
    sw = true;
    ck(UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0200u, 0x00u, 1u, 0u, 0xFFu, 0xFFu, &sw) && !sw,
       "AX88179A en modo Vendor FF/FF directo no requiere cambio de configuracion");
    ck(!UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0200u, 0x00u, 1u, 0u, 0x02u, 0x0Du, &sw),
       "CDC-NCM con numConfigs=1 (sin configuracion Vendor) rechazado");
    ck(!UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0200u, 0x00u, 2u, 1u, 0x02u, 0x0Du, &sw),
       "CDC-NCM en interfaz secundaria (if=1) rechazado");
    ck(!UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0100u, 0x00u, 2u, 0u, 0x02u, 0x0Du, &sw),
       "AX88179 rev 0100 no reclama CDC-NCM");
    ck(!UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0200u, 0x08u, 2u, 0u, 0x02u, 0x0Du, &sw) &&
       !UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0200u, 0x09u, 2u, 0u, 0x02u, 0x0Du, &sw) &&
       !UsbEnetLogic_ShouldClaimEx(0x0B95u, 0x1790u, 0x0200u, 0xE0u, 2u, 0u, 0x02u, 0x0Du, &sw),
       "clases prohibidas a nivel dispositivo rechazadas en ShouldClaimEx");

    // 5) Parser puro de Configuration Descriptor Vendor (Config 2):
    const uint8_t ax179aVendorCfg2[] = {
        9, 2, 39, 0, 1, 2, 0, 0xA0, 100,        // Config 2, 1 interface, total 39 bytes
        9, 4, 0, 0, 3, 0xFF, 0xFF, 0x00, 0,     // Interface 0 alt 0: Vendor FF/FF/00
        7, 5, 0x81, 0x03, 8, 0, 11,             // EP Interrupt IN 0x81
        7, 5, 0x82, 0x02, 0, 2, 0,              // EP Bulk IN 0x82 (512B)
        7, 5, 0x03, 0x02, 0, 2, 0               // EP Bulk OUT 0x03 (512B)
    };
    UsbEnetVendorConfigInfo vinfo;
    ck(UsbEnetLogic_ParseVendorConfig(ax179aVendorCfg2, sizeof(ax179aVendorCfg2), &vinfo) &&
       vinfo.configValue == 2u && vinfo.hasIntEp == 1u && vinfo.hasRxEp == 1u && vinfo.hasTxEp == 1u &&
       vinfo.intEpDesc[2] == 0x81u && vinfo.rxEpDesc[2] == 0x82u && vinfo.txEpDesc[2] == 0x03u,
       "ParseVendorConfig extrae configValue=2 y los 3 endpoints (Int/Rx/Tx) de AX88179A rev 0200");

    const uint8_t cdcNcmCfg1[] = {
        9, 2, 25, 0, 2, 1, 0, 0xA0, 100,
        9, 4, 0, 0, 1, 0x02, 0x0D, 0x00, 0,
        7, 5, 0x81, 0x03, 16, 0, 9
    };
    ck(!UsbEnetLogic_ParseVendorConfig(cdcNcmCfg1, sizeof(cdcNcmCfg1), &vinfo),
       "ParseVendorConfig rechaza Config 1 CDC-NCM");

    const uint8_t vendorWithStorageCfg[] = {
        9, 2, 48, 0, 2, 2, 0, 0xA0, 100,
        9, 4, 0, 0, 3, 0xFF, 0xFF, 0x00, 0,
        7, 5, 0x81, 0x03, 8, 0, 11,
        7, 5, 0x82, 0x02, 0, 2, 0,
        7, 5, 0x03, 0x02, 0, 2, 0,
        9, 4, 1, 0, 0, 0x08, 0x06, 0x50, 0      // Mass Storage oculto en if=1
    };
    ck(!UsbEnetLogic_ParseVendorConfig(vendorWithStorageCfg, sizeof(vendorWithStorageCfg), &vinfo),
       "ParseVendorConfig rechaza configuracion mixta con Mass Storage 0x08");

    const uint8_t vendorMissingTxCfg[] = {
        9, 2, 25, 0, 1, 2, 0, 0xA0, 100,
        9, 4, 0, 0, 1, 0xFF, 0xFF, 0x00, 0,
        7, 5, 0x82, 0x02, 0, 2, 0
    };
    ck(!UsbEnetLogic_ParseVendorConfig(vendorMissingTxCfg, sizeof(vendorMissingTxCfg), &vinfo) &&
       !UsbEnetLogic_ParseVendorConfig(NULL, 39u, &vinfo),
       "ParseVendorConfig rechaza configuracion sin Bulk OUT o puntero nulo");
}

static void TestEnetColdFastBtDeferAndLateHubRecheck() {
    // 1) Defer acotado de ENET-COLD solo durante reenumeracion USB BT (tope 4 s):
    ck(USB_ENET_COLD_BT_DEFER_MAX_MS == 4000u &&
       USB_ENET_COLD_LATE_RECHECK_MAX == 2u &&
       USB_ENET_COLD_LATE_RECHECK_MS == 5000u,
       "constantes de espera BT (4 s) y re-comprobacion pasiva de hub lento (max 2 x 5 s)");
    ck(!UsbEnetColdRetryPolicy::ShouldDeferForBt(false, 35000u, 35001u, USB_ENET_COLD_BT_DEFER_MAX_MS),
       "sin reenumeracion USB BT activa ENET-COLD arranca sin demora");
    ck(UsbEnetColdRetryPolicy::ShouldDeferForBt(true, 35000u, 38999u, USB_ENET_COLD_BT_DEFER_MAX_MS),
       "con reenumeracion USB BT activa ENET-COLD espera hasta 4 s");
    ck(!UsbEnetColdRetryPolicy::ShouldDeferForBt(true, 35000u, 39000u, USB_ENET_COLD_BT_DEFER_MAX_MS),
       "al cumplir tope de 4 s ENET-COLD avanza sin quedar bloqueado por firmware BT");

    // 2) Re-comprobacion pasiva acotada (0 resets) para hubs externos lentos:
    ck(UsbEnetColdRetryPolicy::ShouldScheduleLateHubRecheck(false, 0u, 0u) &&
       UsbEnetColdRetryPolicy::ShouldScheduleLateHubRecheck(false, 0u, 1u),
       "programa hasta 2 re-comprobaciones pasivas cuando no se vio ningun candidato ni nodo reclamado");
    ck(!UsbEnetColdRetryPolicy::ShouldScheduleLateHubRecheck(false, 0u, 2u) &&
       !UsbEnetColdRetryPolicy::ShouldScheduleLateHubRecheck(false, 0u, 3u),
       "no supera el limite de 2 re-comprobaciones pasivas (sin bucle)");
    ck(!UsbEnetColdRetryPolicy::ShouldScheduleLateHubRecheck(true, 0u, 0u),
       "si se hallo candidato no programa re-comprobacion de hub lento");
    ck(!UsbEnetColdRetryPolicy::ShouldScheduleLateHubRecheck(false, 1u, 0u),
       "si se hallaron nodos allowlist ya reclamados no re-escanea (fail-closed)");

    // 3) Temporizador wrap-safe de re-comprobacion pasiva:
    ck(UsbEnetColdRetryPolicy::LateHubRecheckReady(false, 1000u, 99999u),
       "sin re-comprobacion programada siempre esta listo");
    ck(!UsbEnetColdRetryPolicy::LateHubRecheckReady(true, 42999u, 43000u) &&
       UsbEnetColdRetryPolicy::LateHubRecheckReady(true, 43000u, 43000u) &&
       UsbEnetColdRetryPolicy::LateHubRecheckReady(true, 45000u, 43000u),
       "espera exactamente los 5000 ms antes de la re-comprobacion pasiva");
    ck(!UsbEnetColdRetryPolicy::LateHubRecheckReady(true, 0xFFFFFF00u, 0x00000100u) &&
       UsbEnetColdRetryPolicy::LateHubRecheckReady(true, 0x00000100u, 0x00000100u),
       "LateHubRecheckReady maneja wrap de 32 bits correctamente");

    // 4) Fallback de ENET-COLD cuando un dashboard custom difiere los hooks de voz:
    ck(UsbEnetLogic_VoiceDeferredFallbackReady(false, true, true, 1000u, 1100u, 6000u),
       "si voiceDone ya es conocido, fallback devuelve true de inmediato");
    ck(!UsbEnetLogic_VoiceDeferredFallbackReady(true, false, true, 1000u, 9000u, 6000u),
       "mientras voiceBusy=true nunca dispara el fallback");
    ck(!UsbEnetLogic_VoiceDeferredFallbackReady(false, false, false, 0u, 9000u, 6000u),
       "sin guardReleaseKnown el fallback permanece fail-closed");
    ck(!UsbEnetLogic_VoiceDeferredFallbackReady(false, false, true, 10000u, 15999u, 6000u) &&
       UsbEnetLogic_VoiceDeferredFallbackReady(false, false, true, 10000u, 16000u, 6000u),
       "tras 6000 ms sin voiceBusy en dash custom, ENET-COLD se desbloquea");
}

// #59: errores seguidos en RX/interrupcion no pueden reenviarse sin limite.
static void TestErrorResubmitPolicy() {
    typedef UsbEnetErrorResubmitPolicy P;
    const uint32_t kErr = 0xC0000001u, kCancelled = 0xC0000120u;
    uint32_t errors = 0u;
    ck(P::AllowImmediate(errors, 0u) && errors == 0u, "RX correcto se reenvia siempre");
    for (uint32_t i = 0u; i < P::kMaxImmediateErrors; ++i)
        ck(P::AllowImmediate(errors, kErr), "un error aislado se reenvia al momento");
    ck(!P::AllowImmediate(errors, kErr), "tras 8 errores seguidos la peticion se aparca");
    ck(P::AllowImmediate(errors, kCancelled) && !P::AllowImmediate(errors, kErr),
       "una cancelacion se reenvia y no reinicia la cuenta");
    ck(!P::AllowImmediate(errors, 0xC000009Du), "dispositivo desconectado tambien se aparca");
    ck(P::AllowImmediate(errors, 0u) && P::AllowImmediate(errors, kErr) && errors == 1u,
       "un RX correcto reinicia la cuenta");

    // Endpoint parado: 48 peticiones que siempre fallan. Los completados por
    // ronda del temporizador quedan acotados.
    errors = 0u;
    uint32_t inFlight = 48u, completions = 0u;
    while (inFlight != 0u && completions < 100000u) {
        ++completions;
        if (!P::AllowImmediate(errors, kErr)) --inFlight;
    }
    ck(completions == 48u + P::kMaxImmediateErrors, "endpoint parado: 56 completados y se detiene");
    inFlight = 48u; completions = 0u; // el temporizador repone las 48
    while (inFlight != 0u && completions < 100000u) {
        ++completions;
        if (!P::AllowImmediate(errors, kErr)) --inFlight;
    }
    ck(completions == 48u, "cada reposicion de 1 s da como mucho 48 completados");
}

static void TestTransferTrace() {
    typedef UsbEnetTransferTrace T;
    T t;
    memset(&t, 0, sizeof(t));
    T::Event e;
    t.Record(true, T::TxSubmit, 60u, 0u, 0xA0001000u, 0u, 5u);
    ck(!t.Pop(e), "sin enlace no registra nada");
    t.ObserveLink(true);
    for (uint32_t i = 0u; i < 20u; ++i) {
        t.Record(true, T::TxSubmit, 60u + i, 0u, 0xA0001000u, 0u, i);
        t.Record(true, T::TxComplete, 60u + i, 60u + i, 0xA0001000u, 0u, i);
        t.Record(true, T::RxComplete, 0x6000u, 100u + i, 0xA0002000u, i == 0u ? 0xC0000001u : 0u, i);
    }
    uint32_t n[3] = { 0u, 0u, 0u };
    bool order = true, first = true;
    while (t.Pop(e)) {
        ++n[e.kind];
        if (e.seq != n[e.kind]) order = false;
        if (e.kind == T::RxComplete && e.seq == 1u)
            first = e.length == 0x6000u && e.transferred == 100u && e.buffer == 0xA0002000u && e.status == 0xC0000001u;
    }
    ck(n[0] == 5u && n[1] == 5u && n[2] == 5u, "solo las 5 primeras de cada tipo");
    ck(order && first, "eventos en orden y con sus datos");
    t.ObserveLink(true);
    t.Record(true, T::RxComplete, 1u, 1u, 1u, 0u, 1u);
    ck(!t.Pending(), "sin bajada de enlace no se rearma");
    t.ObserveLink(false);
    t.ObserveLink(true);
    t.Record(true, T::RxComplete, 1u, 1u, 1u, 0u, 1u);
    ck(t.Pop(e) && e.seq == 1u, "se rearma al volver a subir el enlace");
    t.ObserveLink(false);
    t.ObserveLink(true);
    for (uint32_t i = 0u; i < 5u; ++i) t.Record(false, T::TxSubmit, 1u, 0u, 1u, 0u, 1u);
    t.Record(true, T::TxSubmit, 1u, 0u, 1u, 0u, 1u);
    ck(!t.Pending(), "con diag_verbose=0 no guarda; al activarlo tarde no numera mal");
}

static void TestDetachGate() {
    EnetDetachGate g = { 0u, 0u };
    unsigned int scan = g.generation;
    ck(g.AllowsScanAttach(scan), "sin NicDetach el escaneo puede adjuntar");
    g.Begin();
    ck(!g.AllowsScanAttach(scan) && !g.AllowsScanAttach(g.generation),
       "durante NicDetach el escaneo no adjunta a nadie");
    g.Begin();
    g.End();
    ck(!g.AllowsScanAttach(g.generation), "con dos NicDetach a la vez espera a los dos");
    g.End();
    ck(!g.AllowsScanAttach(scan), "un escaneo anterior al NicDetach queda invalidado");
    ck(g.AllowsScanAttach(g.generation), "el escaneo siguiente vuelve a adjuntar");
    g.End();
    ck(g.active == 0u, "End de mas no desborda");
}

static void TestTxStall() {
    UsbEnetTxStall s = { 0u, 0u, 0u, false };
    bool any = false;
    for (uint32_t t = 0u; t < 60000u; t += 500u) any = s.Step(t, true, 2u, t / 500u) || any;
    for (uint32_t t = 60000u; t < 90000u; t += 500u) any = s.Step(t, true, 0u, 119u) || any;
    for (uint32_t t = 90000u; t < 120000u; t += 500u) any = s.Step(t, false, 4u, 119u) || any;
    ck(!any, "atasco TX: ni con trafico, ni en reposo, ni sin enlace");
    uint32_t first = 0u, count = 0u;
    for (uint32_t t = 120000u; t < 200000u; t += 500u) {
        if (!s.Step(t, true, 4u, 119u)) continue;
        if (count++ == 0u) first = t;
    }
    ck(first == 128000u && count == 3u, "atasco TX: a los 8 s y como mucho tres veces");
    UsbEnetTxStall own = { 0u, 0u, 0u, false };
    first = 0u;
    for (uint32_t t = 500u; t < 60000u && first == 0u; t += 500u) if (own.Step(t, true, 4u, 7u, true)) first = t;
    ck(first == 40500u, "atasco TX: un chipset que se recupera solo va primero");
    UsbEnetTxStall w = { 0u, 0u, 0u, false };
    w.Step(0xFFFFF000u, true, 1u, 5u);
    ck(!w.Step(0xFFFFFF00u, true, 1u, 5u) && w.Step(0x00001000u, true, 1u, 5u), "atasco TX: vuelta del reloj");
}

int main() {
    TestTxStall();
    TestAllowlist();
    TestAx88179Parser();
    TestRtl8153Parser();
    TestAx179AParser();
    TestAx88178Parser();
    TestHooksLogic();
    TestLinkSpeed();
    TestBootGate();
    TestColdProbeGate();
    TestColdScanCandidateSinglePass();
    TestColdOwnerSerialization();
    TestLifecycleProgressionAndColdRetry();
    TestDeferredHotplug();
    TestColdEnumerationWithBluetooth();
    TestColdOwnershipConfigAndBtDefer();
    TestUnrecognizedCacheFallbackAndTxStability();
    TestAx88179Rev0200AndExpandedAdapters();
    TestEnetColdFastBtDeferAndLateHubRecheck();
    TestErrorResubmitPolicy();
    TestTransferTrace();
    TestDetachGate();
    printf("checks=%d fails=%d\n", checks, fails);
    return fails ? 1 : 0;
}
