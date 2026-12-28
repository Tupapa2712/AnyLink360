// SPDX-License-Identifier: GPL-3.0-or-later
// Latidos, estado que sobrevive a un corte y esperas de reconexion, con relojes que dan
// la vuelta (src/health_policy.h, bt_audio_reconnect_policy.h).
#include "x12a_test.h"
#include "src/bt_audio_reconnect_policy.h"
#include "src/health_policy.h"

static HealthBeat g_b[HT_COUNT];
static void Beat(int t, unsigned int now, const char* step) { g_b[t].on = 1u; g_b[t].lastMs = now; g_b[t].step = step; }

// El hilo de Bluetooth se para a los 40 min; el resto sigue y despues se corta todo.
static void TestFirstSilent(unsigned int start) {
    memset(g_b, 0, sizeof(g_b));
    HealthWatch w;
    w.Init();
    HealthRecord disk[2];
    memset(disk, 0, sizeof(disk));
    unsigned int seq = 0xFFFFFFF0u, noticeAt = 0u;
    int notices = 0;
    const unsigned int stopAt = 2400000u, cutAt = 2470000u;
    for (unsigned int t = 0u; t <= cutAt; t += 1000u) {
        const unsigned int now = start + t;
        Beat(HT_MAIN, now, "bucle");
        Beat(HT_HID, now + 5u, "bucle");    // late despues de leer el reloj
        if (t <= stopAt) Beat(HT_BT, now, t == stopAt ? "recuperacion HCI" : "bucle");
        if (t < 60000u) Beat(HT_WIFI, now, "bucle"); else g_b[HT_WIFI].on = 0u;
        unsigned int back = 0u;
        const unsigned int gone = w.Scan(g_b, now, &back);
        if (gone) { ++notices; noticeAt = t; CHECK(gone == (1u << HT_BT)); }
        CHECK(back == 0u);
        if (t % 30000u == 0u || gone) {
            ++seq;
            Health_Fill(disk[seq & 1u], g_b, seq, false, true, start, now, "prueba");
        }
    }
    CHECK(notices == 1);
    CHECK(noticeAt >= stopAt + kHealthStallMs && noticeAt <= stopAt + kHealthStallMs + 1000u);
    const int pick = Health_PickCopy(disk[0], disk[1]);
    CHECK(pick >= 0 && disk[pick].seq == seq);
    CHECK(Health_FirstSilent(disk[pick]) == HT_BT);
    char line[400];
    Health_FormatPrevious(disk[pick], line, sizeof(line));
    CHECK(strstr(line, "bluetooth") && strstr(line, "recuperacion HCI") && strstr(line, "SIN apagado ordenado"));
    if (start == 0u) printf("%s\n", line);
}

static void TestCopies() {
    memset(g_b, 0, sizeof(g_b));
    Beat(HT_MAIN, 1000u, "bucle");
    HealthRecord a, b;
    Health_Fill(a, g_b, 6u, false, true, 0u, 60000u, "x");
    Health_Fill(b, g_b, 7u, true, true, 0u, 90000u, "x");
    CHECK(Health_PickCopy(a, b) == 1);
    char line[400];
    Health_FormatPrevious(b, line, sizeof(line));
    CHECK(strstr(line, "apagado ordenado a los 1 min 30 s") != NULL && strstr(line, "SIN") == NULL);
    // Corte a media escritura: vale la otra copia.
    memset(reinterpret_cast<char*>(&b) + 200, 0xFF, 100);
    CHECK(Health_PickCopy(a, b) == 0);
    memset(&a, 0, sizeof(a));
    CHECK(Health_PickCopy(a, b) == -1);
    // Numero de orden dando la vuelta.
    Health_Fill(a, g_b, 0xFFFFFFFFu, false, true, 0u, 1u, "x");
    Health_Fill(b, g_b, 0u, false, true, 0u, 1u, "x");
    CHECK(Health_PickCopy(a, b) == 1);
    // Todos latiendo: no se senala a nadie.
    Health_Fill(a, g_b, 1u, false, false, 0u, 2000u, "x");
    CHECK(Health_FirstSilent(a) == -1);
    Health_FormatPrevious(a, line, sizeof(line));
    CHECK(strstr(line, "todos los hilos latiendo") != NULL);
    char small[40];
    Health_FormatPrevious(a, small, sizeof(small));
    CHECK(strlen(small) < sizeof(small));
    char beats[60];
    for (int i = 0; i < HT_COUNT; ++i) Beat(i, 0u, "bucle");
    Health_FormatBeats(g_b, 4000000000u, beats, sizeof(beats));
    CHECK(strlen(beats) < sizeof(beats));
}

static void TestGuards() {
    CHECK(Health_PathAllowed("Hdd1:\\Apps\\AnyLink 360"));
    CHECK(Health_PathAllowed("Usb0:\\Apps\\AnyLink 360"));
    CHECK(!Health_PathAllowed("IntMu:\\Apps\\AnyLink 360"));
    CHECK(!Health_PathAllowed("\\Device\\BuiltInMuSfc\\Apps"));
    CHECK(!Health_PathAllowed("Flash:\\"));
    CHECK(!Health_PathAllowed("") && !Health_PathAllowed(NULL));
    CHECK(Health_MemPlausible(0x20000u, 1000u, 2000u, 500u));
    CHECK(!Health_MemPlausible(0u, 0u, 0u, 0u));
    CHECK(!Health_MemPlausible(0x20000u, 0xFFFFFFFFu, 0u, 0u));
}

// Aparato apagado durante 12 h: pocos intentos, y al volver el contador empieza de cero.
static void TestReconnectSpacing() {
    for (int hid = 0; hid < 2; ++hid) {
        unsigned int prev = 0u;
        for (int f = 0; f < 50; ++f) {
            const unsigned int ms = BtAudioReconnectPolicy_BackoffMs(f, hid != 0);
            CHECK(ms >= prev && ms <= 600000u);
            prev = ms;
        }
        int tries = 0;
        for (unsigned int t = 0u, f = 0u; t < 12u * 3600000u; ++f, ++tries) t += BtAudioReconnectPolicy_BackoffMs(static_cast<int>(f), hid != 0);
        CHECK(tries <= 76);
        CHECK(BtAudioReconnectPolicy_BackoffMs(0, hid != 0) <= 180000u);
    }
}

int main(int, char**) {
    TestFirstSilent(0u);
    TestFirstSilent(0xFFFFFFFFu - 2410000u);    // el reloj da la vuelta con el hilo ya parado
    TestFirstSilent(0x7FFFFFFFu - 1000000u);
    TestCopies();
    TestGuards();
    TestReconnectSpacing();
    return Finish("test_health");
}
