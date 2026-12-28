// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W1: reparto de adaptadores combo (src/wifi/usb_combo_owner.cpp), volcado
// [WIFI-USB] y reparto de ancho de banda. Descriptores sinteticos.
#include <stdio.h>
#include <string.h>

#include "../../src/usb_hci_core.h"
#include "../../src/wifi/usb_bandwidth_policy.h"
#include "../../src/wifi/usb_combo_owner.h"
#include "../../src/wifi/usb_modeswitch.h"

static int g_checks = 0, g_fails = 0;

static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s\n", what); }
}

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

// --- Constructor de descriptores -------------------------------------------
struct Cfg {
    u8  b[512];
    u32 n;
    Cfg() : n(9) {
        memset(b, 0, sizeof(b));
        b[0] = 9; b[1] = 2; b[5] = 1; b[7] = 0x80; b[8] = 250;
        Fix();
    }
    void Fix() { b[2] = static_cast<u8>(n); b[3] = static_cast<u8>(n >> 8); }
    Cfg& Iad(u8 first, u8 count, u8 c, u8 s, u8 p) {
        const u8 d[8] = { 8, 0x0B, first, count, c, s, p, 0 };
        memcpy(b + n, d, 8); n += 8; Fix();
        return *this;
    }
    Cfg& If(u8 num, u8 alt, u8 eps, u8 c, u8 s, u8 p) {
        const u8 d[9] = { 9, 4, num, alt, eps, c, s, p, 0 };
        memcpy(b + n, d, 9); n += 9;
        if (alt == 0) ++b[4];
        Fix();
        return *this;
    }
    Cfg& Ep(u8 addr, u8 type, u16 mps, u8 interval) {
        const u8 d[7] = { 7, 5, addr, type, static_cast<u8>(mps), static_cast<u8>(mps >> 8), interval };
        memcpy(b + n, d, 7); n += 7; Fix();
        return *this;
    }
    Cfg& Hci(u8 num) {
        return If(num, 0, 3, 0xE0, 1, 1).Ep(0x81, 3, 16, 1).Ep(0x02, 2, 64, 0).Ep(0x82, 2, 64, 0);
    }
    Cfg& Sco(u8 num, int alts) {
        static const u16 kMps[6] = { 0, 9, 17, 25, 33, 49 };
        for (int a = 0; a < alts; ++a) {
            If(num, static_cast<u8>(a), 2, 0xE0, 1, 1).Ep(0x03, 1, kMps[a], 1).Ep(0x83, 1, kMps[a], 1);
        }
        return *this;
    }
};

static const UsbComboInterface* Find(const UsbComboInfo& i, u8 num) {
    for (int k = 0; k < i.ifCount; ++k) if (i.ifs[k].number == num) return &i.ifs[k];
    return NULL;
}

static u8 OwnerOf(const UsbComboInfo& i, u8 num) {
    const UsbComboInterface* f = Find(i, num);
    return f ? f->owner : 0xFFu;
}

// La interfaz que abre hoy el driver Bluetooth, sin pasar por el modulo nuevo.
static u8 DriverHciIf(const Cfg& c, u16 vid, u16 pid) {
    HciUsbIfInfo h;
    return HciUsb_ParseConfigDescriptor(c.b, static_cast<u16>(c.n), vid, pid, 0xFF, 0xFF, &h)
        ? h.interfaceNumber : 0xFFu;
}

static void TestBtOnly() {
    struct Dongle { u16 vid, pid; const char* name; };
    static const Dongle kDongles[] = {
        { 0x0BDA, 0x8771, "RTL8761BU" }, { 0x0A12, 0x0001, "CSR 4.0" }, { 0x0A5C, 0x21E8, "BCM20702" },
        { 0x2B89, 0x6275, "UGREEN" },    { 0x33FA, 0x0010, "Barrot" },  { 0x8087, 0x0A2B, "Intel" },
        { 0x0E8D, 0x0608, "MediaTek" },  { 0x10D7, 0xB012, "Actions" }, { 0x2357, 0x0604, "TP-Link UB500" }
    };
    for (size_t k = 0; k < sizeof(kDongles) / sizeof(kDongles[0]); ++k) {
        const Dongle& d = kDongles[k];
        Cfg c;
        c.Hci(0).Sco(1, 6);
        // Dongles reales anaden una interfaz de fabricante o DFU: no es Wi-Fi.
        if (k % 2 == 0) c.If(2, 0, 2, 0xFF, 0xFF, 0xFF).Ep(0x84, 2, 64, 0).Ep(0x04, 2, 64, 0);
        UsbComboInfo i;
        char what[96];
        _snprintf(what, sizeof(what) - 1, "%s: dongle Bluetooth, sin Wi-Fi", d.name);
        what[sizeof(what) - 1] = '\0';
        const bool ok = UsbCombo_Classify(d.vid, d.pid, c.b, c.n, &i) && i.kind == USB_COMBO_BT_ONLY &&
                        i.wifiIf == 0xFF && i.hciIf == 0 && i.hciIf == DriverHciIf(c, d.vid, d.pid);
        ck(ok, what);
        // Los cuatro repartos posibles dan lo mismo: todo del driver Bluetooth.
        bool same = true;
        for (int m = 0; m < 4; ++m) {
            UsbCombo_Assign(&i, (m & 1) != 0, (m & 2) != 0);
            same = same && OwnerOf(i, 0) == USB_IFOWNER_BLUETOOTH && OwnerOf(i, 1) == USB_IFOWNER_BLUETOOTH;
        }
        _snprintf(what, sizeof(what) - 1, "%s: mismo dueno con y sin wifi", d.name);
        ck(same, what);
        u8 src = 0;
        _snprintf(what, sizeof(what) - 1, "%s: MatchDevice sigue aceptando su HCI y el cambio de modo no", d.name);
        ck(HciUsb_MatchesInterface(d.vid, d.pid, 0xE0, 1, 1, 0, &src) && src == HCI_USB_MATCH_CLASS &&
           Msw_Decide(2, d.vid, d.pid, 0xE0, 1, 1, 0, 3) == MSW_IGNORE, what);
    }
    ck(!UsbCombo_IsWifiRelated(0x0BDA, 0x8771) && !UsbCombo_IsWifiRelated(0x0A12, 0x0001) &&
       !UsbCombo_IsWifiRelated(0x2357, 0x0604), "un dongle solo Bluetooth ni se copia ni se vuelca");
    ck(!UsbCombo_IsWifiRelated(0x0781, 0x5567) && !UsbCombo_IsWifiRelated(0x045E, 0x02FE) &&
       !UsbCombo_IsWifiRelated(0x054C, 0x0CE6), "ni memorias, ni el adaptador Xbox, ni mandos");
}

static void TestRealtekCombo() {
    Cfg c;
    c.Iad(0, 2, 0xE0, 1, 1).Hci(0).Sco(1, 6);
    c.If(2, 0, 5, 0xFF, 0xFF, 0xFF).Ep(0x84, 2, 512, 0).Ep(0x05, 2, 512, 0).Ep(0x06, 2, 512, 0)
        .Ep(0x87, 3, 64, 3).Ep(0x08, 2, 512, 0);
    UsbComboInfo i;
    ck(UsbCombo_Classify(0x0BDA, 0xC820, c.b, c.n, &i) && i.kind == USB_COMBO_BT_WIFI && i.ifCount == 3,
       "RTL8821CU: combo de 3 interfaces");
    ck(i.hciIf == 0 && i.hciIf == DriverHciIf(c, 0x0BDA, 0xC820) && i.wifiIf == 2, "HCI en 0 y Wi-Fi en 2");
    ck(Find(i, 1)->role == USB_ROLE_HCI_AUX && Find(i, 1)->altCount == 6, "SCO aparte, 6 alternativas");
    UsbCombo_Assign(&i, false, true);
    ck(OwnerOf(i, 0) == USB_IFOWNER_BLUETOOTH && OwnerOf(i, 1) == USB_IFOWNER_BLUETOOTH &&
       OwnerOf(i, 2) == USB_IFOWNER_NONE, "wifi=0: se comporta como dongle Bluetooth");
    UsbCombo_Assign(&i, true, false);
    ck(OwnerOf(i, 0) == USB_IFOWNER_BLUETOOTH && OwnerOf(i, 2) == USB_IFOWNER_NONE,
       "wifi=1 sin driver Wi-Fi: la interfaz queda sin reclamar");
    UsbCombo_Assign(&i, true, true);
    ck(OwnerOf(i, 0) == USB_IFOWNER_BLUETOOTH && OwnerOf(i, 2) == USB_IFOWNER_WIFI,
       "wifi=1 con driver: cada mitad a su dueno");
    // Lo que hace MatchDevice con la interfaz Wi-Fi, hoy y antes: nada.
    ck(!HciUsb_MatchesInterface(0x0BDA, 0xC820, 0xFF, 0xFF, 0xFF, 0, NULL),
       "el driver Bluetooth no acepta la interfaz Wi-Fi");
}

static Cfg AicStandard() {
    // Estructura de A69C:8D81 descrita en la guia de Olimex.
    Cfg c;
    c.If(0, 0, 3, 0xE0, 1, 1).Ep(0x84, 3, 64, 1).Ep(0x81, 2, 512, 0).Ep(0x02, 2, 512, 0).Sco(1, 6);
    c.If(2, 0, 3, 0xFF, 0xFF, 0xFF).Ep(0x01, 2, 512, 0).Ep(0x82, 2, 512, 0).Ep(0x04, 2, 512, 0);
    return c;
}

static void TestAicCombo() {
    Cfg c = AicStandard();
    UsbComboInfo i;
    ck(UsbCombo_Classify(0xA69C, 0x8D81, c.b, c.n, &i) && i.kind == USB_COMBO_BT_WIFI && i.hciIf == 0 &&
       i.wifiIf == 2 && i.hciVendorIf == 0xFF, "AIC8800 con HCI estandar");
    ck(i.hciIf == DriverHciIf(c, 0xA69C, 0x8D81), "misma interfaz que elige el driver Bluetooth");
    UsbCombo_Assign(&i, false, false);
    ck(OwnerOf(i, 0) == USB_IFOWNER_BLUETOOTH && OwnerOf(i, 2) == USB_IFOWNER_NONE, "AIC8800 con wifi=0");

    Cfg v;
    v.If(0, 0, 3, 0xFF, 0xFF, 0xFF).Ep(0x84, 3, 64, 1).Ep(0x81, 2, 512, 0).Ep(0x02, 2, 512, 0);
    v.If(1, 0, 3, 0xFF, 0xFF, 0xFF).Ep(0x01, 2, 512, 0).Ep(0x82, 2, 512, 0).Ep(0x04, 2, 512, 0);
    ck(UsbCombo_Classify(0xA69C, 0x88DC, v.b, v.n, &i) && i.kind == USB_COMBO_BT_WIFI && i.hciIf == 0xFF &&
       i.hciVendorIf == 0 && i.wifiIf == 1, "AIC8800 con HCI en interfaz de fabricante");
    UsbCombo_Assign(&i, true, true);
    ck(OwnerOf(i, 0) == USB_IFOWNER_NONE && OwnerOf(i, 1) == USB_IFOWNER_WIFI,
       "el HCI de fabricante solo se anota: nadie lo abre todavia");
    ck(DriverHciIf(v, 0xA69C, 0x88DC) == 0xFF, "el driver Bluetooth tampoco lo abria");
}

static void TestWifiOnly() {
    Cfg c;
    c.If(0, 0, 3, 0xFF, 0xFF, 0xFF).Ep(0x81, 2, 512, 0).Ep(0x02, 2, 512, 0).Ep(0x03, 2, 512, 0);
    UsbComboInfo i;
    ck(UsbCombo_Classify(0xA69C, 0x8D83, c.b, c.n, &i) && i.kind == USB_COMBO_WIFI_ONLY && i.wifiIf == 0 &&
       i.hciIf == 0xFF, "adaptador Wi-Fi sin Bluetooth");
    UsbCombo_Assign(&i, false, false);
    ck(OwnerOf(i, 0) == USB_IFOWNER_NONE, "sin reclamar");
    ck(UsbCombo_Classify(0x0BDA, 0xF00D, c.b, c.n, &i) && i.kind == USB_COMBO_WIFI_ONLY,
       "Realtek fuera de la tabla con interfaz FF: posible Wi-Fi");
    ck(UsbCombo_Classify(0x0781, 0x5567, c.b, c.n, &i) && i.kind == USB_COMBO_OTHER, "otro fabricante: nada");
    // Una interfaz con interrupcion pero sin otra de datos es el propio Wi-Fi.
    Cfg one;
    one.If(0, 0, 3, 0xFF, 0xFF, 0xFF).Ep(0x84, 3, 64, 1).Ep(0x81, 2, 512, 0).Ep(0x02, 2, 512, 0);
    ck(UsbCombo_Classify(0xA69C, 0x8D80, one.b, one.n, &i) && i.kind == USB_COMBO_WIFI_ONLY && i.wifiIf == 0,
       "una sola interfaz FF no se toma por Bluetooth");
}

static void TestStorage() {
    Cfg c;
    c.If(0, 0, 2, 8, 6, 0x50).Ep(0x81, 2, 512, 0).Ep(0x02, 2, 512, 0);
    UsbComboInfo i;
    ck(UsbCombo_Classify(0xA69C, 0x5721, c.b, c.n, &i) && i.kind == USB_COMBO_STORAGE, "5721 en modo almacenamiento");
    UsbCombo_Assign(&i, false, false);
    ck(OwnerOf(i, 0) == USB_IFOWNER_MODESWITCH, "lo atiende el cambio de modo aun con wifi=0");
    ck(UsbCombo_Classify(0x0781, 0x5567, c.b, c.n, &i) && i.kind == USB_COMBO_OTHER, "una memoria USB no es nada nuestro");
    UsbCombo_Assign(&i, true, true);
    ck(OwnerOf(i, 0) == USB_IFOWNER_NONE, "y no tiene dueno en AnyLink");
}

static void TestMalformed() {
    UsbComboInfo i;
    ck(!UsbCombo_Classify(0xA69C, 0x8D81, NULL, 0, &i) && i.wifiIf == 0xFF, "sin descriptor");
    Cfg c = AicStandard();
    ck(UsbCombo_Classify(0xA69C, 0x8D81, c.b, 60, &i) && i.truncated && i.hciIf == 0 && i.wifiIf == 0xFF,
       "cortado: Bluetooth sigue y el Wi-Fi no se inventa");
    // Ningun corte ni ningun byte cambiado puede hacer leer fuera ni colgarse.
    bool ok = true;
    for (u32 n = 0; n <= c.n; ++n) {
        u8* exact = new u8[n + 1];
        memcpy(exact, c.b, n);
        UsbCombo_Classify(0xA69C, 0x8D81, exact, n, &i);
        delete[] exact;
        ok = ok && i.ifCount <= USB_COMBO_MAX_IFS;
    }
    for (u32 n = 9; n < c.n; ++n) {
        Cfg bad = c;
        bad.b[n] = 0;
        UsbCombo_Classify(0xA69C, 0x8D81, bad.b, bad.n, &i);
        bad.b[n] = 0xFF;
        UsbCombo_Classify(0xA69C, 0x8D81, bad.b, bad.n, &i);
        ok = ok && i.ifCount <= USB_COMBO_MAX_IFS;
    }
    ck(ok, "descriptores rotos sin desbordar");
    Cfg many;
    for (u8 k = 0; k < 20; ++k) many.If(k, 0, 0, 0xFF, 0, 0);
    ck(UsbCombo_Classify(0xA69C, 0x8D81, many.b, many.n, &i) && i.ifCount == USB_COMBO_MAX_IFS, "tope de interfaces");
}

static const u8* g_lo = NULL;
static const u8* g_hi = NULL;
static bool Readable(const void* p) {
    const u8* b = static_cast<const u8*>(p);
    return b >= g_lo && b < g_hi;
}

static void TestHeader() {
    Cfg a = AicStandard();
    g_lo = a.b; g_hi = a.b + a.n;
    ck(UsbCombo_HeaderDistance(a.b + 9, Readable) == 9, "cabecera justo antes de la primera interfaz");
    ck(UsbCombo_HeaderDistance(a.b + 9 + 9 + 21, Readable) == 0, "desde otra interfaz no se adivina");
    Cfg b;
    b.Iad(0, 2, 0xE0, 1, 1).Hci(0);
    g_lo = b.b; g_hi = b.b + b.n;
    ck(UsbCombo_HeaderDistance(b.b + 17, Readable) == 17, "cabecera detras de una asociacion");
    g_lo = b.b + 17;
    ck(UsbCombo_HeaderDistance(b.b + 17, Readable) == 0, "memoria no legible: nada");
    ck(UsbCombo_HeaderDistance(NULL, Readable) == 0, "sin interfaz");
}

struct Lines { char text[16384]; int n; size_t longest; };
static void Collect(void* ctx, const char* line) {
    Lines* l = static_cast<Lines*>(ctx);
    ++l->n;
    if (strlen(line) > l->longest) l->longest = strlen(line);
    strcat(l->text, line);
    strcat(l->text, "\n");
}

static void TestDump() {
    static const u8 kDev[18] = { 18,1, 0x00,0x02, 0xEF,2,1, 64, 0x9C,0xA6, 0x81,0x8D, 0x00,0x01, 1,2,3, 1 };
    Cfg c = AicStandard();
    static Lines l;
    memset(&l, 0, sizeof(l));
    const int n = UsbCombo_FormatDescriptors(kDev, c.b, c.n, Collect, &l);
    ck(n == l.n && l.longest < 180, "una llamada por linea, sin lineas cortadas");
    ck(strstr(l.text, "dispositivo A69C:8D81 USB=2.00 clase=EF/02/01 EP0=64") != NULL, "descriptor de dispositivo");
    ck(strstr(l.text, "configuracion 1: 3 interfaces") != NULL && strstr(l.text, "500 mA") != NULL, "configuracion");
    ck(strstr(l.text, "interfaz 2 alt 0: clase=FF/FF/FF, 3 endpoints") != NULL, "interfaces y clases");
    ck(strstr(l.text, "endpoint 84 IN interrupcion, paquete=64, intervalo=1") != NULL &&
       strstr(l.text, "endpoint 04 OUT bulk, paquete=512") != NULL &&
       strstr(l.text, "endpoint 83 IN isoc, paquete=49") != NULL, "endpoints");
    // El hexadecimal permite rehacer el descriptor entero desde el log.
    u8 back[512];
    u32 got = 0;
    const char* p = l.text;
    while ((p = strstr(p, "hex ")) != NULL) {
        p = strchr(p, ':') + 2;
        unsigned v = 0;
        while (*p != '\n' && sscanf(p, "%2x", &v) == 1) { back[got++] = static_cast<u8>(v); p += 2; }
    }
    ck(got == c.n && memcmp(back, c.b, got) == 0, "el volcado hexadecimal esta completo");
    memset(&l, 0, sizeof(l));
    UsbCombo_FormatDescriptors(kDev, c.b, 40, Collect, &l);
    ck(strstr(l.text, "(incompleta)") != NULL, "avisa si esta cortado");
    memset(&l, 0, sizeof(l));
    UsbCombo_FormatDescriptors(kDev, NULL, 0, Collect, &l);
    ck(strstr(l.text, "configuracion no disponible") != NULL, "sin configuracion lo dice");
}

static void TestBandwidth() {
    UsbBwState s;
    UsbBwLoad idle = { true, false, false, false, 0 };
    UsbBwLoad hid = { true, true, false, false, 1 };
    UsbBwLoad hci = { true, false, true, false, 1 };
    UsbBwLoad audio = { true, false, false, true, 2 };
    UsbBwLoad slow = { false, false, false, true, 4 };
    UsbBw_Init(&s, 1000);
    ck(UsbBw_Request(&s, idle, 1000, 1600, 0) == 1600, "bus libre: pasa");
    ck(UsbBw_Request(&s, hid, 1001, 1600, 0) == 0, "con HID esperando, el Wi-Fi espera");
    ck(UsbBw_Request(&s, hci, 1002, 1600, 0) == 0, "con HCI esperando, tambien");
    ck(UsbBw_Request(&s, idle, 1003, 1600, 0) == 1600, "al vaciarse, sigue");
    UsbBw_Init(&s, 0);
    u32 sent = 0;
    for (u32 t = 0; t < 1000; ++t) sent += UsbBw_Request(&s, hid, t, 16000, 0);
    ck(sent > 0 && sent <= 1600u * 1000u / USB_BW_STARVE_MS, "con HID siempre ocupado: una trama cada 20 ms, no cero");
    ck(UsbBw_WindowBudget(audio) < UsbBw_WindowBudget(idle), "con audio Bluetooth el Wi-Fi tiene menos");
    UsbBw_Init(&s, 0);
    sent = 0;
    for (u32 t = 0; t < 1000; ++t) for (int k = 0; k < 8; ++k) sent += UsbBw_Request(&s, idle, t, 1600, 0);
    ck(sent <= 700u * USB_BW_HIGH_BYTES_PER_MS, "nunca mas del 70 % del bus");
    ck(UsbBw_WindowBudget(slow) == USB_BW_MIN_GRANT, "a 12 Mbit/s con audio y 4 mandos: una trama por ventana");
    ck(UsbBw_Request(&s, idle, 5000, 1600, 4) == 0 && UsbBw_MaxWifiInFlight(audio) == 2 &&
       UsbBw_MaxWifiInFlight(hid) == 1, "limite de transferencias en vuelo");
    ck(UsbBw_Request(&s, idle, 5000, 0, 0) == 0, "nada que enviar");
    UsbBw_Init(&s, 0xFFFFFFFEu);
    ck(UsbBw_Request(&s, idle, 0xFFFFFFFEu, 100000, 0) != 0 && UsbBw_Request(&s, idle, 3, 1600, 0) == 1600,
       "el contador de ms puede dar la vuelta");
}

int main() {
    TestBtOnly();
    TestRealtekCombo();
    TestAicCombo();
    TestWifiOnly();
    TestStorage();
    TestMalformed();
    TestHeader();
    TestDump();
    TestBandwidth();
    printf("test_usb_combo_owner: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
