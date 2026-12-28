// SPDX-License-Identifier: GPL-3.0-or-later
// Fase 7: el informe con QR solo lleva campos permitidos. X0: el QR se lee de verdad en
// una tele SD simulada, y ningun ajuste nuevo se queda fuera sin decidirlo.
#include <windows.h>
#include "manager/report_qr.h"
#include "manager/manager_layout.h"
#include "src/config_store.h"
#include "src/safe_boot.h"
#include "src/wifi/wifi_device_db.h"
#include "qr_read.h"
#include <stdio.h>
#include <string>

void LogInfo(const char*, ...) {}       // de config_store
void LogError(const char*, ...) {}

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static std::string Clean(const char* s) {
    char out[256];
    Report_SanitizeLine(s, strlen(s), out, sizeof(out));
    return out;
}
static bool Has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

static std::string Load(const std::string& path) {
    std::string s;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}

// Lado que queda para el QR en RenderSubReport (manager_app.cpp).
static int QrSide(int w, int h, bool wide) {
    const ManagerLayoutInfo l = Manager_ComputeLayout(w, h, wide);
    const float u = l.uiScale, safeW = w - 2 * l.safeMarginX, safeH = h - 2 * l.safeMarginY;
    const float pw = safeW - safeW * (l.is4x3 ? 0.28f : 0.33f) - safeW * 0.025f;
    const float availH = safeH - 54 * u - (66 + 24 + 28 + 8) * u, boxW = pw - 40 * u;
    return static_cast<int>(availH < boxW ? availH : boxW);
}

// Pantalla con el QR a pixel entero, como lo dibuja el Manager; luego la tele la emborrona
// (y en SD ancho la estira) y el movil la fotografia con otra escala, algo girada y con
// menos contraste.
static bool PhotographAndRead(const unsigned char* qr, int w, int h, int side, double stretch, std::string& text, int& version) {
    const int total = qrcodegen_getSize(qr) + 2 * kReportQrQuiet;
    const int px = side / total;
    GrayImage screen(w, h, 40);
    const int x0 = w - side - 20, y0 = h - side - 40;
    for (int y = 0; y < total * px; ++y) for (int x = 0; x < total * px; ++x)
        screen.at(x0 + x, y0 + y) = qrcodegen_getModule(qr, x / px - kReportQrQuiet, y / px - kReportQrQuiet) ? 0 : 255;
    GrayImage soft = screen;
    for (int pass = 0; pass < 2; ++pass) {
        const GrayImage from = soft;
        const int dx = pass == 0 ? 1 : 0, dy = 1 - dx;
        for (int y = 1; y < h - 1; ++y) for (int x = 1; x < w - 1; ++x)
            soft.at(x, y) = static_cast<unsigned char>((from.p[(y - dy) * w + x - dx] + 2 * from.p[y * w + x] +
                                                        from.p[(y + dy) * w + x + dx]) / 4);
    }
    const double zoom = 1.7, a = 0.03;      // radianes
    GrayImage photo(static_cast<int>(w * zoom * stretch), static_cast<int>(h * zoom), 60);
    const double cx = photo.w / 2.0, cy = photo.h / 2.0;
    for (int y = 0; y < photo.h; ++y) for (int x = 0; x < photo.w; ++x) {
        const double rx = (x - cx) * cos(a) + (y - cy) * sin(a) + cx, ry = -(x - cx) * sin(a) + (y - cy) * cos(a) + cy;
        const double v = soft.Sample(rx / (zoom * stretch), ry / zoom);
        photo.at(x, y) = static_cast<unsigned char>(60 + v * 0.5 + 20.0 * x / photo.w);
    }
    std::string why;
    const bool ok = ReadQr(photo, text, version, why);
    if (!ok) printf("  no se lee a %dx%d: %s\n", w, h, why.c_str());
    return ok;
}

int main() {
    // Vocabulario ordenado (busqueda binaria).
    bool sorted = true;
    for (int i = 1; i < kReportVocabCount; ++i) sorted = sorted && strcmp(kReportVocab[i - 1], kReportVocab[i]) < 0;
    CHECK(sorted && kReportVocabCount > 100);

    const char* secrets[] = {
        "link key AABBCCDDEEFF00112233445566778899 for device",
        "key=AA BB CC DD EE FF 00 11 22 33",
        "de ad be ef de ad",
        "connect 00:11:22:33:44:55 failed",
        "addr 00-11-22-33-44-55 and 001122334455",
        "server 192.168.1.77:8080 unreachable",
        "ssid MiCasaWifi password hunter2secreto",
        "token eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxIn0.c2ln",
        "load Hdd1:\\Content\\E000012345ABCDEF\\FernandaGamer\\save.bin",
        "profile 'FernandaGamer' XUID 0009000001234567",
        "mail fernanda@example.com"
    };
    const char* banned[] = {
        "AABBCCDDEEFF", "8899", "AA BB", "de ad", "00:11", "22:33", "00-11", "001122334455",
        "192.168", "1.77", "MiCasa", "hunter2", "eyJ", "Fernanda", "E000012345", "000900000", "example"
    };
    std::string all;
    for (size_t i = 0; i < sizeof(secrets) / sizeof(secrets[0]); ++i) all += Clean(secrets[i]) + "\n";
    for (size_t i = 0; i < sizeof(banned) / sizeof(banned[0]); ++i) {
        const bool leaked = Has(all, banned[i]);
        CHECK(!leaked);
        if (leaked) printf("  fuga: %s\n", banned[i]);
    }
    // Lo util se conserva.
    CHECK(Has(Clean("USB device 054C:0CE6 failed status=0xC0000001"), "054C:0CE6"));
    CHECK(Has(Clean("USB device 054C:0CE6 failed status=0xC0000001"), "0xC0000001"));
    CHECK(Has(Clean("failed 12345"), "failed 12345"));
    CHECK(!Has(Clean("id 1234567890"), "1234567890"));

    const char* cfg =
        "[AnyLink360]\r\naudio_volume=80\r\nsafe_mode=1\r\nble_keepalive=0\r\nlast_device=00:11:22:33:44:55\r\n"
        "saved_0_mac=00:11:22:33:44:55\r\nsaved_0_name=Mando de Fernanda\r\nsaved_0_key=00112233445566778899AABBCCDDEEFF\r\n"
        "token=abcdef\r\nssid=MiCasaWifi\r\ntheme=texto\r\nvibration_scale=999999999\r\n";
    std::string log = "[INFO] [1] nada\r\n[ERROR] [2] mas vieja que no entra 4242\r\n";
    for (int i = 0; i < 10; ++i) {
        char line[128];
        sprintf(line, "[ERROR] [%d] error %d connect 00:11:22:33:44:55 Fernanda\r\n", 100 + i, i);
        log += line;
    }
    ReportInput in;
    memset(&in, 0, sizeof(in));
    in.build = "20261224-2326+129a4cfd";
    in.managerVersion = "6.0.0";
    in.pluginVersion = 600;
    in.variant = 1;
    in.kernel = 17559;
    in.devices[0].kind = "BT"; in.devices[0].vid = 0x054C; in.devices[0].pid = 0x0CE6;
    in.deviceCount = 1;
    in.configText = cfg;
    in.logText = log.c_str();
    in.hardwareKnown = true;
    in.hardwareFlags = 0x50000227ul;
    in.safeBoot = 0x2ul | (SBP_USB << 8) | (SBW_FAILED_BOOTS << 16) | (1ul << 20);
    char out[4001];
    const size_t n = Report_Build(in, kReportQr, out, sizeof(out));
    const std::string r = out;
    CHECK(n == r.size() && n <= kReportQr.bytes);
    CHECK(Has(r, "console=Corona") && Has(r, "hack=RGH/JTAG") && Has(r, "boot=minimal failed=2 last=usb"));
    CHECK(!Has(r, "cut:"));
    CHECK(Has(r, "build 20261224-2326+129a4cfd") && Has(r, "variant=RGH") && Has(r, "kernel=17559"));
    CHECK(Has(r, "BT 054C:0CE6"));
    CHECK(Has(r, "safe_mode=1") && Has(r, "ble_keepalive=0") && !Has(r, "audio_volume"));
    CHECK(!Has(r, "saved_") && !Has(r, "last_device") && !Has(r, "token") && !Has(r, "ssid"));
    CHECK(!Has(r, "Fernanda") && !Has(r, "00:11") && !Has(r, "MiCasa") && !Has(r, "999999999"));
    CHECK(Has(r, "errors=10 info=0") && !Has(r, "4242") && Has(r, "error 9"));
    CHECK(kReportBootPhases == SBP_COUNT);
    CHECK(strcmp(Report_WifiKind(WIFI_DRV_MT7921), "WIFI-MT7921") == 0 && strcmp(Report_WifiKind(WIFI_DRV_AIC8800), "WIFI-AIC8800") == 0 && strcmp(Report_WifiKind(99u), "WIFI") == 0);
    CHECK(strcmp(Report_ConsoleName(true, 0ul), "Xenon") == 0 && strcmp(Report_ConsoleName(false, 0ul), "?") == 0 &&
          strcmp(Report_ConsoleName(true, 0x80000000ul), "?") == 0);

    // Lineas de estado: van las utiles, sin tapar los errores ni colar datos.
    {
        ReportInput e = in;
        const std::string lines =
            "[INFO] [5] [CLOUD-BC] 0x05AB81F0 -> 0xF5D10000 latch=1->0 guia=0\r\n"
            "[INFO] [6] [CLOUD-BC] vivo 1000 ms despues de salir de Cloud.\r\n"
            "[ERROR] [7] failed 7777\r\n"
            "[INFO] [8] [WIFI] MiCasaWifi 192.168.1.77\r\n"
            "[INFO] [9] [DIAG-EXIT] sale 0x05AB81F0 cloud=1 irql=0 ganchos: mec=0 guia=0 xinput=1 nic=1 red=1 "
            "usuariosXNet=1 pausa=1 | cerrando=0 retirandoUsbEth=0 | ms sin latir: principal=40 Fernanda\r\n";
        e.logText = lines.c_str();
        Report_Build(e, kReportQr, out, sizeof(out));
        const std::string s = out;
        CHECK(Has(s, "errors=1 info=2") && Has(s, "failed 7777") && Has(s, "0x05AB81F0 -> 0xF5D10000"));
        CHECK(Has(s, "[DIAG-EXIT] sale 0x05AB81F0 cloud=1 irql=0 ganchos: mec=0 guia=0 xinput=1 nic=1 red=1 usuariosXNet=1 pausa=1"));
        CHECK(!Has(s, "vivo") && !Has(s, "WIFI") && !Has(s, "MiCasa") && !Has(s, "192.168") && !Has(s, "Fernanda"));
        CHECK(s.find("DIAG-EXIT") < s.find("7777") && s.find("7777") < s.find("CLOUD-BC"));   // lo nuevo, primero
        std::string many = lines;
        e.logText = "[INFO] [9] [DIAG-NEWDEV] 1234:5678 rev=0x0105 clase=0x00/0x00/0x00; interfaz 0.0 0x03/0x00/0x00 0x81/int/32 "
            "0x02/bulk/512 ... - HID sin reclamar: si es un mando, prueba hid_generic=1\r\n"
            "[INFO] [9] [DIAG-NEWDEV] 33FA:0012 Bluetooth: chip=Barrot fabricante=0x0A5C version=0x0E lmp=0x1234 "
            "firmware=rtl8761bu_fw.bin (falta) resultado=no arranca\r\n";
        Report_Build(e, kReportQr, out, sizeof(out));
        CHECK(Has(out, "[DIAG-NEWDEV] 1234:5678 rev=0x0105 clase=0x00/0x00/0x00; interfaz 0.0 0x03/0x00/0x00 0x81/int/32 0x02/bulk/512"));
        Report_Build(e, kReportFile, out, sizeof(out));      // el archivo la lleva entera
        CHECK(Has(out, "HID sin reclamar: si es un mando, prueba hid_generic=1"));
        CHECK(Has(out, "[DIAG-NEWDEV] 33FA:0012 Bluetooth: chip=Barrot fabricante=0x0A5C version=0x0E lmp=0x1234 "
                     "firmware=rtl8761bu_fw.bin (falta) resultado=no arranca"));
        for (int i = 0; i < 50; ++i) many += "[INFO] [9] [ARRANQUE] Estable a los 15 s.\r\n";
        e.logText = many.c_str();
        Report_Build(e, kReportQr, out, sizeof(out));
        CHECK(Has(out, "errors=1 info=4") && Has(out, "failed 7777"));
    }

    // Los valores por defecto del informe son los del plugin. Y toda clave que se guarda
    // esta en una de las listas.
    {
        AnyLinkConfig fresh;
        ResetDefaultConfig(fresh);
        CHECK(fresh.cloudExit.safe && !fresh.cloudExit.all && !fresh.wifiEnabled && fresh.netPrefer == 0u);
        CHECK(fresh.usbModeSwitch == 1u && !fresh.netLoopback && fresh.safeBoot == 1u && !fresh.diagVerbose);
        ReportInput d;
        memset(&d, 0, sizeof(d));
        d.configText = "wifi=0\ncloud_exit_safe=1\nusb_modeswitch=1\nsafe_boot=1\nnet_prefer=enet\nguitar_pickup=auto\n";
        Report_Build(d, kReportFile, out, sizeof(out));
        CHECK(Has(out, "cfg:\n"));
        d.configText = "wifi=1\r\nnet_prefer=wifi\r\ncloud_exit_safe=0\r\nguitar_subtype=7";
        Report_Build(d, kReportFile, out, sizeof(out));
        CHECK(Has(out, "cfg: wifi=1 cloud_exit_safe=0 net_prefer=wifi guitar_subtype=7\n"));
        d.configText = "net_prefer=MiCasaWifi\nguitar_pickup=lt2\n";
        Report_Build(d, kReportFile, out, sizeof(out));
        CHECK(!Has(out, "MiCasa") && !Has(out, "guitar_pickup"));

        const std::string src = Load("src\\config_store.cpp");
        CHECK(Has(src, "\"cloud_exit_safe=%d\", &val"));
        int keys = 0;
        for (size_t p = src.find("CFG_APPEND( \""); p != std::string::npos; p = src.find("CFG_APPEND( \"", p + 1)) {
            const size_t a = p + 13, z = src.find_first_of("=%\"", a);
            const std::string key = src.substr(a, z - a);
            if (src[z] != '=') continue;            // saved_%d_*, comentarios
            ++keys;
            bool listed = false;
            for (size_t i = 0; i < sizeof(kReportSettings) / sizeof(kReportSettings[0]); ++i) listed = listed || key == kReportSettings[i].key;
            for (size_t i = 0; i < sizeof(kReportWords) / sizeof(kReportWords[0]); ++i) listed = listed || key == kReportWords[i].key;
            for (size_t i = 0; i < sizeof(kReportNever) / sizeof(kReportNever[0]); ++i) listed = listed || key == kReportNever[i];
            CHECK(listed);
            if (!listed) printf("  ajuste sin decidir en report_builder.h: %s\n", key.c_str());
        }
        CHECK(keys > 60);
    }

    // Lleno hasta el limite sigue cabiendo y generando QR.
    in.deviceCount = kReportMaxDevices;
    for (int i = 0; i < kReportMaxDevices; ++i) { in.devices[i].kind = "BT-DONGLE"; in.devices[i].vid = i + 1; }
    std::string huge;
    for (int i = 0; i < 40; ++i) huge += "[ERROR] [1] " + std::string(200, '1') + " failed failed failed failed failed failed failed failed\r\n";
    in.logText = huge.c_str();
    CHECK(Report_Build(in, kReportFile, out, sizeof(out)) <= kReportFile.bytes);
    static unsigned char qr[qrcodegen_BUFFER_LEN_MAX], tmp[qrcodegen_BUFFER_LEN_MAX];

    // Orden de recorte: log viejo, log, ajustes, dispositivos; la cabecera nunca.
    std::string busy = "[INFO] [1] [DIAG-EXIT] sale 0x05AB81F0 cloud=1 irql=0 ganchos: mec=0 guia=0 xinput=1\r\n";
    for (int i = 0; i < 40; ++i) {
        char l[96];
        sprintf(l, "[ERROR] [%d] failed %d status=0xC0000001 timeout\r\n", i, 5000 + i);
        busy += l;
    }
    std::string cfgAll;
    for (size_t i = 0; i < sizeof(kReportSettings) / sizeof(kReportSettings[0]); ++i) {
        char l[64];
        sprintf(l, "%s=%ld\n", kReportSettings[i].key, kReportSettings[i].def + 1);
        cfgAll += l;
    }
    in.logText = busy.c_str();
    in.configText = "safe_mode=1\n";
    ReportLimits tight = kReportQr;
    tight.bytes = 560u;
    Report_Build(in, tight, out, sizeof(out));
    CHECK(Has(out, "failed 5039") && !Has(out, "failed 5030") && Has(out, "safe_mode=1") && Has(out, "BT-DONGLE 000C:"));
    CHECK(Has(out, "cut: log=") && Has(out, " cfg=0 dev=0, see report.txt\n"));
    in.configText = cfgAll.c_str();
    Report_Build(in, tight, out, sizeof(out));
    CHECK(!Has(out, "failed 50") && Has(out, "safe_boot=2") && Has(out, "BT-DONGLE 000C:") && !Has(out, "cfg=0 ") && Has(out, "dev=0"));
    tight.bytes = 300u;
    Report_Build(in, tight, out, sizeof(out));
    CHECK(Has(out, "kernel=17559") && Has(out, "boot=minimal") && Has(out, "BT-DONGLE 0001:") && !Has(out, "BT-DONGLE 000C:") &&
          !Has(out, "safe_boot=2"));
    for (size_t b = 0; b < 700u; b += 7u) {         // nunca se pasa del limite ni del bufer
        tight.bytes = b;
        memset(out, '#', sizeof(out));
        const size_t got = Report_Build(in, tight, out, 500u);
        CHECK(got <= b && got < 500u && out[got] == '\0' && out[500] == '#');
    }

    // El QR que se ve en cada pantalla se lee entero y da el mismo texto.
    struct Mode { int w, h; bool wide; double stretch; };
    static const Mode kModes[] = {
        {640, 480, false, 1.0}, {640, 480, true, 1.333}, {848, 480, true, 1.0}, {1024, 768, false, 1.0},
        {1280, 720, true, 1.0}, {1920, 1080, true, 1.0}
    };
    for (int full = 0; full < 2; ++full) {
        in.configText = full ? cfgAll.c_str() : cfg;
        for (size_t m = 0; m < sizeof(kModes) / sizeof(kModes[0]); ++m) {
            const Mode& v = kModes[m];
            const int side = QrSide(v.w, v.h, v.wide);
            const int modules = Report_MakeQr(in, side, out, sizeof(out), tmp, qr);
            CHECK(modules > 0 && (modules + 2 * kReportQrQuiet) * kReportQrModulePx <= side);
            if (modules == 0) continue;
            std::string text;
            int version = 0;
            CHECK(PhotographAndRead(qr, v.w, v.h, side, v.stretch, text, version));
            CHECK(text == out && version == (modules - 17) / 4);
            CHECK(Has(text, "AnyLink360 6.0.0 build 20261224-2326+129a4cfd") && Has(text, "BT-DONGLE 0001:"));
            printf("  %dx%d%s: sitio %d px, QR v%d, %d px por modulo, %d bytes\n", v.w, v.h, v.wide ? " ancho" : " 4:3",
                   side, version, side / (modules + 2 * kReportQrQuiet), static_cast<int>(text.size()));
        }
    }
    CHECK(Report_QrVersion(100) == 0 && Report_QrVersion(100000) == qrcodegen_VERSION_MAX);

    // Entradas vacias.
    memset(&in, 0, sizeof(in));
    CHECK(Report_Build(in, kReportQr, out, sizeof(out)) > 0);
    printf("test_report: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
