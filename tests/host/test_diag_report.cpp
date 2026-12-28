// SPDX-License-Identifier: GPL-3.0-or-later
// Informe de dispositivo y lineas [DIAG-*] (6.0 fase 3).
#include <stdio.h>
#include <string.h>

#include "../../src/config_store.h"
#include "../../src/device_report_format.h"
#include "../../src/diag_policy.h"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static char g_out[300u * 1024u];
static size_t g_outLen = 0u;
static bool MemSink(void*, const char* text, size_t len) {
    if (g_outLen + len >= sizeof(g_out)) return false;
    memcpy(g_out + g_outLen, text, len);
    g_outLen += len;
    g_out[g_outLen] = '\0';
    return true;
}
static void Reset(DevReportWriter& w) {
    g_outLen = 0u;
    g_out[0] = '\0';
    DevReport_WriterInit(w, MemSink, 0);
}

int main() {
    AnyLinkConfig cfg;
    ResetDefaultConfig(cfg);
    CHECK(!cfg.hidSwitchMinimalInit);
    CHECK(!cfg.btWorkerEvent);

    DevReportWriter w;
    Reset(w);
    DevReport_Line(w, "a %u", 7u);
    CHECK(strcmp(g_out, "a 7\r\n") == 0 && w.written == 5u && !w.truncated);
    const unsigned char bytes[18] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0xAB, 0xFF };
    Reset(w);
    DevReport_Hex(w, bytes, sizeof(bytes));
    CHECK(strstr(g_out, "  0000: 00 01 02") == g_out && strstr(g_out, "  0010: AB FF\r\n") != 0);
    Reset(w);
    char big[200];
    memset(big, 'x', sizeof(big));
    big[sizeof(big) - 1u] = '\0';
    for (int i = 0; i < 2000; ++i) DevReport_Line(w, "%s", big);
    CHECK(w.truncated && g_outLen <= kDevReportMaxBytes && w.written == g_outLen);
    CHECK(strstr(g_out, "[recortado a 256 KB]") != 0);

    char s[96];
    DevReport_Sanitize("Pad AA:BB:CC:DD:EE:FF", s, sizeof(s));
    CHECK(strcmp(s, "Pad [oculto]") == 0);
    DevReport_Sanitize("sn=001122aabbcc\n", s, sizeof(s));
    CHECK(strcmp(s, "sn=[oculto]?") == 0);
    DevReport_Sanitize("8BitDo Ultimate 2C", s, sizeof(s));
    CHECK(strcmp(s, "8BitDo Ultimate 2C") == 0);
    DevReport_MaskAddress("11:22:33:44:55:66", s, sizeof(s));
    CHECK(strcmp(s, "xx:xx:xx:44:55:66") == 0);
    DevReport_MaskAddress("corto", s, sizeof(s));
    CHECK(s[0] == '\0');
    DevReport_FileName(0x20D6u, 0x576Du, s, sizeof(s));
    CHECK(strcmp(s, "device_report_20D6_576D.txt") == 0);

    static DevReportCapture cap;
    unsigned char rep[80];
    memset(rep, 0x5A, sizeof(rep));
    CHECK(DevReport_CaptureAt(cap, 0, 100u, rep, 80u) && cap.s[0].len == 80u && cap.s[0].data[63] == 0x5A);
    CHECK(!DevReport_CaptureAt(cap, kDevReportMaxReports, 1u, rep, 8u));
    CHECK(!DevReport_CaptureAt(cap, -1, 1u, rep, 8u));
    CHECK(!DevReport_CaptureAt(cap, 1, 1u, rep, 0u));
    CHECK(!DevReport_CaptureAt(cap, 1, 1u, 0, 8u));

    // Config(9) + interfaz HID(9) + HID(9, informe de 0x0141 bytes) + endpoint(7)
    // + interfaz no HID(9).
    const unsigned char cfgDesc[] = {
        9, 2, 43, 0, 2, 1, 0, 0x80, 50,
        9, 4, 0, 0, 1, 3, 0, 0, 0,
        9, 0x21, 0x11, 1, 0, 1, 0x22, 0x41, 0x01,
        7, 5, 0x81, 3, 64, 0, 8,
        9, 4, 1, 0, 0, 0xFF, 0x5D, 1, 0
    };
    size_t cursor = 0u;
    uint8_t ifNum = 0xFFu;
    uint16_t repLen = 0u;
    CHECK(DevReport_NextHidInterface(cfgDesc, sizeof(cfgDesc), cursor, ifNum, repLen) &&
          ifNum == 0u && repLen == 0x141u);
    CHECK(!DevReport_NextHidInterface(cfgDesc, sizeof(cfgDesc), cursor, ifNum, repLen));
    cursor = 0u;
    CHECK(!DevReport_NextHidInterface(cfgDesc, 20u, cursor, ifNum, repLen)); // recortado
    Reset(w);
    DevReport_Interfaces(w, cfgDesc, sizeof(cfgDesc));
    CHECK(strstr(g_out, "interfaz 0 alt 0 clase 03/00/00 endpoints 1") != 0);
    CHECK(strstr(g_out, "endpoint 0x81 atributos 0x03 maxPaquete 64 intervalo 8") != 0);
    CHECK(strstr(g_out, "interfaz 1 alt 0 clase FF/5D/01") != 0);

    DiagMemGate gate = { false, 0u };
    CHECK(!Diag_MemDue(gate, false, 0u) && !Diag_MemDue(gate, false, 120000u));
    CHECK(Diag_MemDue(gate, true, 1000u));
    CHECK(!Diag_MemDue(gate, true, 60999u));
    CHECK(Diag_MemDue(gate, true, 61000u));
    gate.lastMs = 0xFFFFFF00u;
    CHECK(!Diag_MemDue(gate, true, 100u) && Diag_MemDue(gate, true, 59800u));

    static DiagSnapshot snap;
    snap.titleId = 0x545407F2u;
    snap.audio = DIAG_AUDIO_BT_A2DP | DIAG_AUDIO_USB;
    snap.kernel = 17559u;
    snap.usbdDpc = true;
    snap.memOk = true;
    snap.titleFreeKb = 1000u;
    snap.systemFreeKb = 2000u;
    snap.systemPoolKb = 3000u;
    char line[500];
    Diag_FormatTitle(snap, line, sizeof(line));
    CHECK(strstr(line, "[DIAG-TITLE] 0x545407F2 audio=BT-A2DP+USB kernel=17559 usbd=dpc") == line);
    CHECK(strstr(line, "libreKB titulo=1000 sistema=2000 poolSistemaKB=3000") != 0);
    CHECK(strstr(line, " ninguno") != 0 && strchr(line, '\n') == 0);
    snap.audio = 0u;
    snap.memOk = false;
    snap.padCount = kDiagMaxPads;
    for (int i = 0; i < kDiagMaxPads; ++i) {
        DiagPad& p = snap.pads[i];
        p.transport = "USB";
        p.family = "SwitchPro";
        p.slot = i;
        p.connected = (i != 1);
        p.connects = (i == 0) ? 3u : 0u;
        p.dropped = p.errors = p.snapshotFails = 0u;
    }
    char guard[520];
    memset(guard, '#', sizeof(guard));
    Diag_FormatTitle(snap, guard, 500u);
    CHECK(strlen(guard) < 500u && guard[500] == '#');
    CHECK(strstr(guard, "audio=ninguna") != 0 && strstr(guard, "memoria=no disponible") != 0);
    CHECK(strstr(guard, "USB0 SwitchPro r=2 p=0 e=0 s=0;") != 0 && strstr(guard, "USB1 - r=0") != 0);
    Diag_FormatMem(snap, line, sizeof(line));
    CHECK(strcmp(line, "[DIAG-MEM] memoria=no disponible") == 0);

    // Ritmo de los mandos (#68).
    CHECK(Diag_Rate10(1000u, 16000u, 60000u) == 2500u && Diag_Rate10(500u, 100u, 10000u) == 100u && Diag_Rate10(0u, 9u, 0u) == 0u);
    CHECK(Diag_Rate10(0u, 0xFFFFFFFFu, 60000u) == 715827882u);
    DiagRates rates;
    memset(&rates, 0, sizeof(rates));
    memset(&snap, 0, sizeof(snap));
    snap.padCount = 2;
    snap.pads[0].transport = "USB"; snap.pads[0].connected = true; snap.pads[0].reports = 1000u;
    snap.pads[1].transport = "BT"; snap.pads[1].connected = false;
    Diag_FormatUsb(snap, rates, 5000u, line, sizeof(line));
    snap.pads[0].reports = 16000u; snap.pads[0].errors = 3u;
    Diag_FormatUsb(snap, rates, 65000u, line, sizeof(line));
    CHECK(strcmp(line, "[DIAG-USB] 60 s, usbd=directo, informes/s: USB0=250.0 (perdidos=0 errores=3);") == 0);
    snap.pads[0].errors = 1u; snap.pads[0].reports = 60u;       // reconectado: cuenta nueva
    Diag_FormatUsb(snap, rates, 125000u, line, sizeof(line));
    CHECK(strstr(line, "USB0=1.0 (perdidos=0 errores=1)") != 0);
    snap.pads[0].connected = false;
    Diag_FormatUsb(snap, rates, 185000u, line, sizeof(line));
    CHECK(strstr(line, "sin mandos") != 0);

    printf("test_diag_report: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
