// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W1: cambio de modo (src/wifi/usb_modeswitch.cpp) y clave usb_modeswitch.
#include <stdio.h>
#include <string.h>

#include "../../src/config_store.h"
#include "../../src/wifi/usb_modeswitch.h"
#include "../../src/wifi/wifi_device_db.h"

static int g_checks = 0, g_fails = 0;

static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s\n", what); }
}

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static MswVerdict Disk(int setting, u16 vid, u16 pid) {
    return Msw_Decide(setting, vid, pid, 0x08, 0x06, 0x50, 0, 2);
}

static void TestDecide() {
    ck(Disk(1, 0xA69C, 0x5721) == MSW_CLAIM, "A69C:5721 se reclama");
    ck(Disk(1, 0xA69C, 0x5723) == MSW_CLAIM && Disk(1, 0xA69C, 0x5724) == MSW_CLAIM, "5723 y 5724");
    ck(Disk(1, 0x368B, 0x8D81) == MSW_CLAIM, "368B:8D81 con interfaz de almacenamiento");
    ck(Msw_Decide(1, 0x368B, 0x8D81, 0xFF, 0xFF, 0xFF, 0, 3) == MSW_IGNORE, "368B:8D81 con interfaz FF no");
    ck(Msw_Decide(1, 0x368B, 0x8D81, 0xE0, 0x01, 0x01, 0, 3) == MSW_IGNORE, "ni con interfaz Bluetooth");
    ck(Disk(1, 0x1111, 0x1111) == MSW_IGNORE, "1111:1111 no se toca por defecto");
    ck(Disk(2, 0x1111, 0x1111) == MSW_CLAIM_CHECK_PRODUCT, "con 2, 1111:1111 exige leer el producto");
    ck(Disk(2, 0xA69C, 0x5721) == MSW_CLAIM, "con 2, los de la tabla igual");
    ck(Disk(0, 0xA69C, 0x5721) == MSW_IGNORE && Disk(-1, 0xA69C, 0x5721) == MSW_IGNORE &&
       Disk(3, 0xA69C, 0x5721) == MSW_IGNORE, "0, sin leer o fuera de rango: apagado");
    ck(Msw_Decide(1, 0xA69C, 0x5721, 0x08, 0x06, 0x62, 0, 4) == MSW_IGNORE, "UAS no");
    ck(Msw_Decide(1, 0xA69C, 0x5721, 0x08, 0x06, 0x50, 1, 2) == MSW_IGNORE, "alt distinta de 0 no");
    ck(Msw_Decide(1, 0xA69C, 0x5721, 0x08, 0x06, 0x50, 0, 1) == MSW_IGNORE, "sin dos endpoints no");
    ck(Msw_Decide(1, 0xA69C, 0x5721, 0x08, 0x02, 0x50, 0, 2) == MSW_CLAIM, "CD-ROM por Bulk-Only si");

    // Memorias USB corrientes: SanDisk, Kingston, Toshiba, Samsung, lector
    // Realtek, disco JMicron y una de Microsoft.
    static const u16 kSticks[][2] = {
        {0x0781, 0x5567}, {0x0951, 0x1666}, {0x0930, 0x6545}, {0x090C, 0x1000},
        {0x0BDA, 0x0177}, {0x152D, 0x0578}, {0x045E, 0x02A7}
    };
    bool none = true;
    for (size_t i = 0; i < sizeof(kSticks) / sizeof(kSticks[0]); ++i) {
        for (int s = -1; s <= 3; ++s) none = none && Disk(s, kSticks[i][0], kSticks[i][1]) == MSW_IGNORE;
    }
    ck(none, "ninguna memoria USB corriente se reclama con ningun ajuste");

    // Barrido completo: solo se reclama lo que la tabla marca como almacenamiento.
    int claimed = 0, checked = 0, marked = 0, count = 0;
    const WifiDevice* t = Wifi_Table(&count);
    for (int i = 0; i < count; ++i) if (t[i].flags & WIFI_F_STORAGE) ++marked;
    static const u16 kVids[] = { 0xA69C, 0x368B, 0x1111, 0x0BDA, 0x0E8D, 0x0781, 0x0951 };
    for (size_t v = 0; v < sizeof(kVids) / sizeof(kVids[0]); ++v) {
        for (u32 p = 0; p <= 0xFFFFu; ++p) {
            const MswVerdict d = Disk(2, kVids[v], static_cast<u16>(p));
            if (d == MSW_CLAIM) ++claimed;
            if (d == MSW_CLAIM_CHECK_PRODUCT) ++checked;
        }
    }
    ck(claimed == 6 && checked == 1 && marked == 7 && !Msw_NeedsWifi(0x0BDA, 0x1A2B) && Msw_NeedsWifi(0x0E8D, 0x2870) && !Msw_NeedsWifi(0xA69C, 0x5721),
       "en 7 fabricantes enteros solo salen los 7 de la tabla; solo el CD de MediaTek (sin Bluetooth detras) pide wifi=1");

    ck(Msw_IsKnown88M80("88M80") && Msw_IsKnown88M80("88M80 WLAN"), "producto 88M80");
    ck(!Msw_IsKnown88M80("USB Flash Disk") && !Msw_IsKnown88M80("") && !Msw_IsKnown88M80(NULL) &&
       !Msw_IsKnown88M80("8M80"), "otro producto o ninguno: no");
}

static void TestCbw() {
    u8 b[31];
    static const u8 kEject[31] = {
        0x55,0x53,0x42,0x43, 0x78,0x56,0x34,0x12, 0,0,0,0, 0x00, 0x00, 0x06,
        0x1B,0x00,0x00,0x00,0x02,0x00, 0,0,0,0,0,0,0,0,0,0
    };
    static const u8 kAllow[31] = {
        0x55,0x53,0x42,0x43, 0x78,0x56,0x34,0x12, 0,0,0,0, 0x00, 0x00, 0x06,
        0x1E,0x00,0x00,0x00,0x00,0x00, 0,0,0,0,0,0,0,0,0,0
    };
    // El mensaje publicado por olamellberg/AIC8800D80, con su misma etiqueta.
    static const u8 k88M80[31] = {
        0x55,0x53,0x42,0x43, 0x12,0x34,0x56,0x78, 0,0,0,0, 0x00, 0x00, 0x10,
        0xFD,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0xF2
    };
    memset(b, 0xCC, sizeof(b));
    ck(Msw_BuildCbw(MSW_CMD_START_STOP, 0x12345678u, 0, b) && memcmp(b, kEject, 31) == 0,
       "CBW de START STOP UNIT (LoEj=1, Start=0)");
    memset(b, 0xCC, sizeof(b));
    ck(Msw_BuildCbw(MSW_CMD_ALLOW_REMOVAL, 0x12345678u, 0, b) && memcmp(b, kAllow, 31) == 0,
       "CBW de PREVENT ALLOW MEDIUM REMOVAL (Prevent=0)");
    memset(b, 0xCC, sizeof(b));
    ck(Msw_BuildCbw(MSW_CMD_AIC_88M80, 0x78563412u, 0, b) && memcmp(b, k88M80, 31) == 0,
       "CBW del clon 88M80 igual al publicado");
    ck(Msw_BuildCbw(MSW_CMD_START_STOP, 1, 3, b) && b[13] == 3, "LUN en su byte");
    ck(!Msw_BuildCbw(MSW_CMD_NONE, 1, 0, b) && !Msw_BuildCbw(99, 1, 0, b) &&
       !Msw_BuildCbw(MSW_CMD_START_STOP, 1, 16, b) && !Msw_BuildCbw(MSW_CMD_START_STOP, 1, 0, NULL),
       "comando o LUN no validos");
}

static void TestCsw() {
    u8 c[13] = { 'U','S','B','S', 0x04,0x03,0x02,0x01, 0,0,0,0, 0 };
    ck(Msw_CheckCsw(c, 13, 0x01020304u) == MSW_RES_OK, "CSW correcto");
    c[12] = 1;
    ck(Msw_CheckCsw(c, 13, 0x01020304u) == MSW_RES_FAILED, "CSW con comando rechazado");
    c[12] = 2;
    ck(Msw_CheckCsw(c, 13, 0x01020304u) == MSW_RES_NO_ANSWER, "error de fase: recuperar");
    c[12] = 0;
    ck(Msw_CheckCsw(c, 13, 0x01020305u) == MSW_RES_NO_ANSWER, "etiqueta ajena");
    ck(Msw_CheckCsw(c, 12, 0x01020304u) == MSW_RES_NO_ANSWER && Msw_CheckCsw(NULL, 13, 0) == MSW_RES_NO_ANSWER,
       "CSW corto o ausente");
    c[3] = 'C';
    ck(Msw_CheckCsw(c, 13, 0x01020304u) == MSW_RES_NO_ANSWER, "firma mala");
}

static void TestSequence() {
    MswSequence s;
    Msw_SequenceInit(&s, false);
    MswStep a = Msw_Next(&s, MSW_RES_START);
    ck(a.action == MSW_ACT_SEND && a.command == MSW_CMD_START_STOP, "primero, expulsar");
    a = Msw_Next(&s, MSW_RES_OK);
    ck(a.action == MSW_ACT_WAIT && a.waitMs == MSW_REENUM_WAIT_MS, "aceptado: esperar la reenumeracion");

    Msw_SequenceInit(&s, false);
    Msw_Next(&s, MSW_RES_START);
    a = Msw_Next(&s, MSW_RES_NO_ANSWER);
    ck(a.action == MSW_ACT_SEND && a.command == MSW_CMD_ALLOW_REMOVAL, "sin respuesta: permitir la extraccion");
    a = Msw_Next(&s, MSW_RES_OK);
    ck(a.action == MSW_ACT_SEND && a.command == MSW_CMD_START_STOP, "y expulsar otra vez");
    a = Msw_Next(&s, MSW_RES_NO_ANSWER);
    ck(a.action == MSW_ACT_WAIT, "aun sin CSW se espera: puede haberse ido");
    a = Msw_Next(&s, MSW_RES_WAIT_OVER);
    ck(a.action == MSW_ACT_GIVE_UP && s.sent == 3, "se rinde tras 3 envios");
    a = Msw_Next(&s, MSW_RES_OK);
    ck(a.action == MSW_ACT_GIVE_UP && s.sent == 3, "rendido, no vuelve a enviar");

    Msw_SequenceInit(&s, true);
    a = Msw_Next(&s, MSW_RES_START);
    ck(a.action == MSW_ACT_SEND && a.command == MSW_CMD_AIC_88M80, "clon 88M80: su comando");
    a = Msw_Next(&s, MSW_RES_OK);
    ck(a.action == MSW_ACT_WAIT, "y esperar");
    a = Msw_Next(&s, MSW_RES_WAIT_OVER);
    ck(a.action == MSW_ACT_GIVE_UP && s.sent == 1, "un solo envio");

    // Cualquier combinacion de respuestas acaba, con pocos envios, dentro del
    // tope de tiempo y sin mandar el comando del clon a los demas.
    bool ends = true, bounded = true, vendorClean = true;
    u32 worstMs = 0;
    for (int combo = 0; combo < 4096; ++combo) {
        int bits = combo;
        u32 ms = 0;
        Msw_SequenceInit(&s, false);
        u8 res = MSW_RES_START;
        int guard = 0;
        for (; guard < 12; ++guard) {
            a = Msw_Next(&s, res);
            if (a.action == MSW_ACT_GIVE_UP) break;
            if (a.action == MSW_ACT_WAIT) {
                ms += a.waitMs;
                res = MSW_RES_WAIT_OVER;
            } else {
                if (a.command == MSW_CMD_AIC_88M80) vendorClean = false;
                ms += MSW_CBW_TIMEOUT_MS + MSW_CSW_TIMEOUT_MS;
                res = static_cast<u8>(MSW_RES_OK + (bits & 3) % 3);
                bits >>= 2;
            }
        }
        if (guard >= 12) ends = false;
        if (s.sent > 3) bounded = false;
        if (ms > worstMs) worstMs = ms;
    }
    ck(ends, "siempre termina");
    ck(bounded, "nunca mas de 3 envios");
    ck(vendorClean, "el comando del clon no sale en la secuencia normal");
    ck(worstMs < MSW_TOTAL_LIMIT_MS, "el peor caso cabe en el tope de tiempo");
}

static void TestAttempts() {
    MswAttempts a;
    Msw_AttemptsInit(&a);
    int ok = 0;
    for (int i = 0; i < 50; ++i) if (Msw_TakeAttempt(&a, 0xA69C, 0x5721)) ++ok;
    ck(ok == MSW_MAX_ATTEMPTS, "un adaptador que vuelve siempre en modo disco: 3 intentos y basta");
    ck(!Msw_AttemptsLeft(&a, 0xA69C, 0x5721), "agotado");
    ck(Msw_AttemptsLeft(&a, 0xA69C, 0x5723) && Msw_TakeAttempt(&a, 0xA69C, 0x5723), "otro VID:PID cuenta aparte");
    Msw_BlockForBoot(&a, 0x1111, 0x1111);
    ck(!Msw_AttemptsLeft(&a, 0x1111, 0x1111) && !Msw_TakeAttempt(&a, 0x1111, 0x1111),
       "una unidad devuelta no se vuelve a reclamar");
    for (u16 p = 1; p < 20; ++p) Msw_TakeAttempt(&a, 0x2222, p);
    ck(!Msw_AttemptsLeft(&a, 0x3333, 1) && !Msw_TakeAttempt(&a, 0x3333, 1), "sin sitio para contar: no se intenta");
}

static void TestEndpoints() {
    static const u8 kCfg[] = {
        9,2,32,0,1,1,0,0x80,250,
        9,4,0,0,2,8,6,0x50,0,
        7,5,0x81,2,0x00,0x02,0,
        7,5,0x02,2,0x00,0x02,0
    };
    MswBulkEndpoints e;
    ck(Msw_FindBulkEndpoints(kCfg, sizeof(kCfg), 0, &e) && e.inAddr == 0x81 && e.outAddr == 0x02 &&
       e.inMaxPkt == 512 && e.outMaxPkt == 512 && e.configValue == 1, "endpoints bulk de la unidad");
    ck(!Msw_FindBulkEndpoints(kCfg, sizeof(kCfg), 1, &e), "interfaz que no existe");
    ck(!Msw_FindBulkEndpoints(kCfg, 26, 0, &e), "descriptor cortado");
    ck(!Msw_FindBulkEndpoints(NULL, 0, 0, &e), "sin descriptor");
    u8 bad[sizeof(kCfg)];
    memcpy(bad, kCfg, sizeof(bad));
    bad[18] = 0;
    ck(!Msw_FindBulkEndpoints(bad, sizeof(bad), 0, &e), "longitud 0: sin bucle");
}

static void Node(u8* pool, u8 at, u32 drv, u8 addr, u8 type, u8 parent, u8 child, u8 next) {
    u8* n = pool + at * 16;
    memset(n, 0, 16);
    n[4] = (u8)(drv >> 24); n[5] = (u8)(drv >> 16); n[6] = (u8)(drv >> 8); n[7] = (u8)drv;
    n[10] = addr; n[11] = type; n[12] = 0xFF; n[13] = parent; n[14] = child; n[15] = next;
}

static void TestCold() {
    const u32 HUB = 0x801721EC, MSC = 0x80172258, WLAN = 0x8017C2E8;
    static u8 pool[MSW_POOL_NODES * 16];
    MswColdView v;
    // Lo leido en una consola: hub (1) y otro aparato (2) en la raiz, el adaptador (3) en el hub.
    Node(pool, 0, 0, 0, 0, 0xFF, 1, 0xFF);
    Node(pool, 1, HUB, 1, 0x0A, 0, 6, 2);
    Node(pool, 2, WLAN, 2, 0x0C, 0, 0xFF, 0xFF);
    Node(pool, 6, MSC, 3, 0x0C, 1, 0xFF, 0xFF);
    ck(Msw_LastDevice(pool, 0, &v) && v.node == 6 && v.sure && v.owned == 1 && v.parts == 0 && v.driver == MSC,
       "en frio detras de un hub: el ultimo enumerado");
    ck(Msw_CanColdReset(1, 0xA69C, 0x5721, v, MSW_DRIVER_STORAGE), "lo tiene el driver de almacenamiento: si");
    ck(!Msw_CanColdReset(1, 0xA69C, 0x5721, v, MSW_DRIVER_HUB), "un hub nunca");
    ck(!Msw_CanColdReset(1, 0xA69C, 0x5721, v, 0), "driver sin identificar: no");
    ck(!Msw_CanColdReset(2, 0x1111, 0x1111, v, MSW_DRIVER_STORAGE), "1111:1111 nunca en frio");
    ck(!Msw_CanColdReset(1, 0x0781, 0x5567, v, MSW_DRIVER_STORAGE), "una memoria USB nunca");
    ck(!Msw_CanColdReset(0, 0xA69C, 0x5721, v, MSW_DRIVER_STORAGE), "apagado: no");
    // Una memoria al lado, enumerada antes: se elige el adaptador.
    Node(pool, 6, MSC, 3, 0x0C, 1, 0xFF, 7);
    Node(pool, 7, 0, 4, 0x0B, 1, 8, 0xFF);
    Node(pool, 8, MSC, 4, 0x05, 7, 0xFF, 0xFF);
    ck(Msw_LastDevice(pool, 0, &v) && v.node == 7 && v.parts == 1 && v.owned == 1 && v.driver == MSC &&
       Msw_CanColdReset(1, 0xA69C, 0x5721, v, MSW_DRIVER_STORAGE), "repartido por interfaces y con una memoria al lado");
    Node(pool, 8, MSC, 4, 0x05, 7, 0xFF, 9);
    Node(pool, 9, 0, 4, 0x05, 7, 0xFF, 0xFF);
    ck(Msw_LastDevice(pool, 0, &v) && v.parts == 2 && !Msw_CanColdReset(1, 0xA69C, 0x5721, v, MSW_DRIVER_STORAGE),
       "con mas de una interfaz: no");
    Node(pool, 7, 0, 4, 0x0B, 1, 0xFF, 0xFF);
    ck(Msw_LastDevice(pool, 0, &v) && v.node == 7 && v.owned == 0 && !Msw_CanColdReset(1, 0xA69C, 0x5721, v, 0), "sin dueno: no es un disco montado");
    pool[7 * 16 + 8] = 0x80;
    ck(Msw_LastDevice(pool, 0, &v) && v.node == 6, "el que se esta yendo no cuenta");
    Node(pool, 7, MSC, 3, 0x0C, 1, 0xFF, 0xFF);
    ck(Msw_LastDevice(pool, 0, &v) && !v.sure && !Msw_CanColdReset(1, 0xA69C, 0x5721, v, MSW_DRIVER_STORAGE), "dos con la misma direccion: no");
    Node(pool, 7, MSC, 4, 0x0C, 1, 0xFF, 6);
    ck(!Msw_LastDevice(pool, 0, &v), "bucle de hermanos: no");
    Node(pool, 7, MSC, 4, 0x0C, 2, 0xFF, 0xFF);
    ck(!Msw_LastDevice(pool, 0, &v), "padre que no cuadra: no");
    Node(pool, 1, HUB, 1, 0x0A, 0, 200, 2);
    ck(!Msw_LastDevice(pool, 0, &v), "indice fuera de la reserva: no");
    Node(pool, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF);
    ck(!Msw_LastDevice(pool, 0, &v), "controlador vacio");
}

static bool LoadText(const char* dir, const char* text, AnyLinkConfig& cfg) {
    char path[512];
    _snprintf(path, sizeof(path) - 1, "%s/config.ini", dir);
    path[sizeof(path) - 1] = '\0';
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    return LoadAnyLinkConfig(dir, cfg);
}

static void TestConfig(const char* dir) {
    static AnyLinkConfig cfg;
    cfg.usbModeSwitch = 9;
    ResetDefaultConfig(cfg);
    ck(cfg.usbModeSwitch == 1 && !cfg.wifiEnabled, "por defecto 1, con wifi=0");
    ck(LoadText(dir, "usb_modeswitch=0\nconfig_end=1\n", cfg) && cfg.usbModeSwitch == 0, "0 lo apaga");
    ck(LoadText(dir, "usb_modeswitch=2\nconfig_end=1\n", cfg) && cfg.usbModeSwitch == 2, "2 leido");
    LoadText(dir, "usb_modeswitch=7\nconfig_end=1\n", cfg);
    ck(cfg.usbModeSwitch == 0, "valor no valido: apagado");
    LoadText(dir, "wifi=1\nconfig_end=1\n", cfg);
    ck(cfg.usbModeSwitch == 1 && cfg.wifiEnabled, "config.ini antiguo: 1");
}

int main(int argc, char** argv) {
    TestDecide();
    TestCbw();
    TestCsw();
    TestSequence();
    TestAttempts();
    TestEndpoints();
    TestCold();
    TestConfig(argc > 1 ? argv[1] : ".");
    printf("test_usb_modeswitch: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
