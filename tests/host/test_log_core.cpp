// SPDX-License-Identifier: GPL-3.0-or-later
// Registro en memoria (src/log_core.h): tope por sesion, rotacion en marcha, disco que
// falla y corte de golpe. "viejo" quita el tope y la rotacion, como antes de X12a.
#include "x12a_test.h"
#include "src/log_core.h"
#include <windows.h>
#include <string>

static const unsigned int kRing = 65536u, kBatch = 8192u, kRotate = 262144u, kSession = 4u * 1024u * 1024u;

struct Disk {
    std::string now, old;
    unsigned int maxFile;
    unsigned int writes, rotations, failures;
    bool broken;
    bool insideLock;
};
static Disk g_disk;
static bool g_locked = false;
static int  g_ioLocked = 0;

static bool DiskAppend(void*, const char* d, unsigned int n, unsigned int* size) {
    if (g_locked) ++g_ioLocked;         // nunca se toca el disco con el cerrojo tomado
    if (g_disk.broken) { ++g_disk.failures; return false; }
    g_disk.now.append(d, n);
    ++g_disk.writes;
    if (g_disk.now.size() > g_disk.maxFile) g_disk.maxFile = static_cast<unsigned int>(g_disk.now.size());
    *size = static_cast<unsigned int>(g_disk.now.size());
    return true;
}
static void DiskRotate(void*) {
    g_disk.old.swap(g_disk.now);
    g_disk.now.clear();
    ++g_disk.rotations;
}
static void Lock(void*) { g_locked = true; }
static void Unlock(void*) { g_locked = false; }

struct Logger {
    LogRing ring;
    LogSession session;
    LogWriter writer;
    char mem[kRing + kBatch];
    LogSink sink;
    unsigned int noticed;
    void Init(unsigned int cap, unsigned int rotate) {
        ring.Init(mem, kRing);
        session.Init(cap);
        writer.Init(rotate);
        sink.ctx = NULL; sink.append = DiskAppend; sink.rotate = DiskRotate;
        sink.lock = Lock; sink.unlock = Unlock;
        noticed = 0u;
        g_disk = Disk();
    }
    void Line(bool error, unsigned int nowMs, const char* text) {
        char l[600];
        const int n = _snprintf(l, sizeof(l) - 1, "[%s] [%u] %s\r\n", error ? "ERROR" : "INFO", nowMs, text);
        const LogVerdict v = session.Decide(error, text, static_cast<unsigned int>(n), nowMs);
        if (v == LOG_DROP) return;
        if (v == LOG_KEEP_AND_NOTICE) ++noticed;
        ring.Push(l, static_cast<unsigned int>(n));
    }
    bool Service(unsigned int nowMs) { return writer.Service(ring, sink, mem + kRing, kBatch, nowMs); }
};
static Logger g_log;

static bool WholeLines(const std::string& s) {
    size_t at = 0;
    while (at < s.size()) {
        const size_t end = s.find("\r\n", at);
        if (end == std::string::npos || s[at] != '[') return false;
        at = end + 2;
    }
    return true;
}

// 100 horas de una averia que escribe 20 lineas por segundo.
static void TestCapAndRotation(bool old) {
    g_log.Init(old ? 0xFFFFFFFFu : kSession, old ? 0xFFFFFFFFu : kRotate);
    unsigned long long total = 0;
    unsigned int now = 0xFFFF0000u;     // el reloj da la vuelta al poco de empezar
    char text[160];
    const int seconds = old ? 40000 : 360000;
    unsigned int beats = 0u;
    for (int s = 0; s < seconds; ++s, now += 1000u) {
        for (int i = 0; i < 20; ++i) {
            _snprintf(text, sizeof(text) - 1, "[BT] averia repetida numero %d con algo de texto para que ocupe", s * 20 + i);
            g_log.Line(i == 0, now, text);
        }
        if (s % 60 == 0) { g_log.Line(false, now, "[BT] latido t=1 conn=0"); ++beats; }
        const size_t before = g_disk.now.size();
        g_log.Service(now);
        total += g_disk.now.size() > before ? g_disk.now.size() - before : 0;
        if (old && g_disk.now.size() > 64u * 1024u * 1024u) break;
    }
    CHECK(g_disk.maxFile <= kRotate + kBatch);
    CHECK(g_disk.now.size() + g_disk.old.size() <= 2u * (kRotate + kBatch));
    if (old) return;
    CHECK(g_log.noticed == 1u);
    // Tras el tope: 10 errores por minuto y el latido, unos 60 KB por hora como mucho.
    CHECK(total <= kSession + 100ull * 60ull * (11ull * 110ull));
    CHECK(g_log.ring.lost == 0u);
    CHECK(WholeLines(g_disk.now) && WholeLines(g_disk.old));
    CHECK(g_disk.now.find("[BT] latido") != std::string::npos);
    printf("100 h de averia: %u KB escritos, %u rotaciones, archivo mayor %u KB\n",
           static_cast<unsigned>(total / 1024u), g_disk.rotations, g_disk.maxFile / 1024u);
}

// Las lineas llegan enteras y en orden aunque el anillo de la vuelta a 2^32.
static void TestOrderAndWrap() {
    g_log.Init(0xFFFFFFFFu, kRotate);
    g_log.ring.head = g_log.ring.tail = 0xFFFFF000u;
    std::string want;
    char text[300], l[400];
    srand(3);
    for (unsigned int i = 0; i < 3000u; ++i) {
        const int pad = rand() % 200;
        const int n = _snprintf(text, sizeof(text) - 1, "linea %u %.*s", i, pad,
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
        text[n] = 0;
        _snprintf(l, sizeof(l) - 1, "[INFO] [%u] %s\r\n", i, text);
        want += l;
        g_log.Line(false, i, text);
        if (rand() % 20 == 0) g_log.Service(i);
        if (g_disk.rotations) { CHECK(false); break; }
        if (want.size() > 200000u) break;
    }
    g_log.Service(1u);
    CHECK(g_disk.now == want);
}

// Disco lleno o USB retirado: se reintenta cada vez menos y no se pierde lo que cabe.
static void TestBrokenDisk() {
    g_log.Init(kSession, kRotate);
    g_disk.broken = true;
    unsigned int now = 0xFFFFF000u;
    g_log.Line(false, now, "antes del fallo");
    for (int s = 0; s < 600; ++s, now += 1000u) g_log.Service(now);
    CHECK(g_disk.failures <= 30u);
    CHECK(g_disk.failures >= 15u);
    g_disk.broken = false;
    g_log.Line(false, now, "despues");
    now += 31000u;
    CHECK(g_log.Service(now));
    CHECK(g_disk.now.find("antes del fallo") < g_disk.now.find("despues"));
    // Con el disco parado mucho tiempo el anillo se llena: se cuentan las perdidas.
    g_disk.broken = true;
    for (int i = 0; i < 5000; ++i) g_log.Line(false, now, "relleno relleno relleno relleno");
    CHECK(g_log.ring.lost > 0u);
    g_disk.broken = false;
    now += 60000u;
    g_log.Service(now);
    g_log.Service(now);
    CHECK(WholeLines(g_disk.now) && g_log.ring.Used() == 0u);
}

// Un corte de golpe solo pierde lo escrito desde la ultima pasada del hilo.
static void TestPowerCut() {
    g_log.Init(kSession, kRotate);
    for (unsigned int i = 0; i < 500u; ++i) {
        char t[64];
        _snprintf(t, sizeof(t) - 1, "evento %u", i);
        t[63] = 0;
        g_log.Line(false, i, t);
        g_log.Service(i);               // cada linea despierta al hilo
    }
    g_log.Line(false, 500u, "sin tiempo de escribirse");
    CHECK(g_disk.now.find("evento 499\r\n") != std::string::npos);
    CHECK(WholeLines(g_disk.now));
}

int main(int argc, char** argv) {
    const bool old = argc > 1 && strcmp(argv[1], "viejo") == 0;
    TestCapAndRotation(old);
    if (!old) {
        TestOrderAndWrap();
        TestBrokenDisk();
        TestPowerCut();
    }
    CHECK(g_ioLocked == 0);
    return Finish("test_log_core");
}
