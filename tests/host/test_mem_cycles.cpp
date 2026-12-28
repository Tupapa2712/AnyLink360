// SPDX-License-Identifier: GPL-3.0-or-later
// Prueba larga de memoria con el audio USB de verdad (src\usb_audio.cpp) y un USBD de
// mentira: miles de conexiones y desconexiones, tambien a media configuracion, a media
// transferencia y sin memoria en cada reserva. Lo devuelto queda sin acceso: usarlo despues
// salta, y el modulo lo dejaria en lastStatus.
#include "x12a_test.h"
#include <windows.h>
#define _XBOX 1
#include "fake360/xtl.h"
#include "src/bt_chipset_db.h"

#include "fake360/pool.h"

// --- Reloj, avisos y ajustes -------------------------------------------------------------
static unsigned __int64 g_ms = 1000u;
unsigned __int64 FakeTimeBase() { return g_ms * 50000u; }
static void Background();
static void FakeSleep(DWORD ms) { g_ms += ms; Background(); }
#define Sleep FakeSleep

#include "src/usb_audio.cpp"
#undef Sleep

static int g_notes[LT_COUNT], g_errors = 0;
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) { ++g_errors; }
void ShowConsoleNotification(const wchar_t* t) { ++g_notes[t[0]]; }
const wchar_t* LT(LangText id) { static wchar_t s[LT_COUNT][2]; s[id][0] = static_cast<wchar_t>(id); return s[id]; }
extern "C" int AmpJack_IsIsochActive(void) { return 0; }
u8 Config_GetMicGainPercent() { return 100u; }
bool IsMemoryAddressValid(const void* p) { return p != NULL; }

// El freno de health.cpp con un contador de mentira.
static unsigned g_freeKb = 100000u, g_margin = kMemGuardDefaultKb;
bool Health_MayOpen(const char*, LangText notice, MemWait& w, unsigned need, bool) {
    const unsigned now = AnyLink_NowMs();
    if (!MemWait_Due(w, now)) return false;
    if (MemGuard_Ask(true, g_freeKb, need, g_margin) == MEMG_OPEN) { MemWait_Try(w); return true; }
    if (MemWait_Failed(w, now)) ShowConsoleNotification(LT(notice));
    return false;
}
void Health_NoMemory(const char*, LangText notice, MemWait& w, unsigned) {
    if (MemWait_Failed(w, AnyLink_NowMs())) ShowConsoleNotification(LT(notice));
}

// --- USBD -----------------------------------------------------------------------------------
static XBOX_KRNL_VERSION_BT g_version = { 2, 0, 17559, 0 };
extern "C" { PXBOX_KRNL_VERSION_BT XboxKrnlVersion = &g_version; }

static const u8 kConfig[] = {
    9,2, 0,0, 3,1,0,0x80,50,
    9,4,0,0,0,1,1,0,0,
    9,0x24,1,0,1,0,0,1,1,
    12,0x24,2,1,0x01,0x01,0,2,3,0,0,0,  9,0x24,3,2,0x01,0x03,0,1,0,
    12,0x24,2,3,0x01,0x02,0,1,0,0,0,0,  9,0x24,3,4,0x01,0x01,0,3,0,
    9,4,1,0,0,1,2,0,0,  9,4,1,1,1,1,2,0,0,
    7,0x24,1,1,1,1,0,  11,0x24,2,1,2,2,16,1,0x80,0xBB,0,  9,5,0x01,9,192,0,1,0,0,  7,0x25,1,1,0,0,0,
    9,4,2,0,0,1,2,0,0,  9,4,2,1,1,1,2,0,0,
    7,0x24,1,4,1,1,0,  11,0x24,2,1,1,2,16,1,0x80,0xBB,0,  9,5,0x82,5,96,0,1,0,0,  7,0x25,1,1,0,0,0
};
static UsbDeviceDescriptor g_dev;
static int g_node[4];
static int g_opened = 0, g_closed = 0, g_removed = 0, g_ctrl = 0;
static int g_removeAtCtrl = -1;     // el adaptador se va en la peticion N
static int g_failCtrl = -1;         // la peticion N falla
static UsbIsochTrb* g_iso[8];
static int g_isoCount = 0;
static u32 g_seed = 7u;
static u32 Rnd(u32 n) { g_seed = g_seed * 1664525u + 1013904223u; return (g_seed >> 8) % n; }

static const UsbDeviceDescriptor* GetDesc(void*) { return &g_dev; }
static NTSTATUS AddComplete(void*, NTSTATUS) { return 0; }
static NTSTATUS OpenDefault(void*, u32* ep) { *ep = 0x10u; ++g_opened; return 0; }
static NTSTATUS OpenEp(void*, int, int addr, int, int, u32* ep) { *ep = 0x100u + addr; ++g_opened; return 0; }
static NTSTATUS RemoveDone(void*) { ++g_removed; return 0; }
static void Nothing() {}
static void QueueIso(void*, UsbIsochTrb* t, const u16*) { CHECK(g_isoCount < 8); g_iso[g_isoCount++] = t; }
void* ResolveModuleExport(const char*, u32 ord) {
    switch (ord) {
        case 759u: return reinterpret_cast<void*>(GetDesc);
        case 740u: return reinterpret_cast<void*>(AddComplete);
        case 746u: return reinterpret_cast<void*>(OpenDefault);
        case 747u: return reinterpret_cast<void*>(OpenEp);
        case 751u: return reinterpret_cast<void*>(RemoveDone);
        case 895u: return reinterpret_cast<void*>(QueueIso);
        default:   return reinterpret_cast<void*>(Nothing);
    }
}
static void Unplug() { UsbAudioRemoveDevice(g_ua.device); }
bool UsbdDpc_QueueAsync(void* dev, void* p) {
    UsbControlTrb* const t = static_cast<UsbControlTrb*>(p);
    CHECK(dev == g_ua.device);
    const int n = g_ctrl++;
    if (n == g_removeAtCtrl) { Unplug(); OnAudioCtrlComplete(NULL, static_cast<LONG>(0xC0000001L)); return true; }
    if (n == g_failCtrl) { OnAudioCtrlComplete(NULL, static_cast<LONG>(0xC0000001L)); return true; }
    if (t->packet.bRequest == 6u) {
        u8 cfg[sizeof(kConfig)];
        memcpy(cfg, kConfig, sizeof(cfg));
        cfg[2] = static_cast<u8>(sizeof(cfg));
        cfg[3] = static_cast<u8>(sizeof(cfg) >> 8);
        CHECK(t->trb.length <= sizeof(cfg));
        memcpy(t->trb.buffer, cfg, t->trb.length);
    } else if (t->packet.bRequest == 8u) {
        *static_cast<u8*>(t->trb.buffer) = 1u;
    }
    OnAudioCtrlComplete(NULL, 0);
    return true;
}
void UsbdDpc_CancelAsync(void*) {}
void UsbdDpc_DrainFromDpc() {}
void UsbdDpc_CloseEndpoint(void*, void*, bool) { ++g_closed; OnAudioCloseComplete(NULL, 0); }
void UsbdDpc_RemoveComplete(void*) { ++g_removed; }
long UsbdDpc_OpenEndpoint(void* dev, u8 type, u8 addr, u16 maxPkt, u8 interval, u32* ep, unsigned) {
    CHECK(dev == g_ua.device && type == kUsbEpTypeIsoch && interval == 1u);
    CHECK(maxPkt == (addr == 0x82u ? 96u : 192u));
    return OpenEp(dev, type, addr, maxPkt, interval, ep);
}

// Lo que haria el DPC: terminar lo que hay en vuelo.
static void Background() {
    UsbIsochTrb* now[8];
    const int n = g_isoCount;
    memcpy(now, g_iso, sizeof(now));
    g_isoCount = 0;
    u16 len[kMicIsochFrames];
    for (int i = 0; i < kMicIsochFrames; ++i) len[i] = 96u;
    for (int i = 0; i < n; ++i) {
        const bool mic = now[i] == &g_ua.micTrb[0] || now[i] == &g_ua.micTrb[1];
        if (mic) {
            memset(now[i]->buffer, 0x11, now[i]->totalLength);
            OnMicIsochCompleteImpl(now[i], 0, len, NULL);
        } else {
            OnIsochCompleteImpl(now[i], 0, NULL, NULL);
        }
    }
}

static void Plug(int k) {
    memset(&g_dev, 0, sizeof(g_dev));
    g_dev.bLength = sizeof(g_dev);
    g_dev.idVendor = Le16(0x0D8Cu);
    g_ctrl = 0;
    UsbAudioAddDevice(&g_node[k & 3]);
}
static void Ticks(int n) { for (int i = 0; i < n; ++i) { UsbAudio_TickPassive(); FakeSleep(100u); } }
static bool Idle() { return g_ua.attached == 0 && g_ua.device == NULL && g_ua.removing == 0; }
static void Play(int blocks) {
    short pcm[6 * 256];
    for (int i = 0; i < 6 * 256; ++i) pcm[i] = static_cast<short>(i * 37);
    for (int b = 0; b < blocks; ++b) {
        UsbAudio_PushSurround16(pcm, 256u);
        UsbAudio_PushStereo16(pcm, 128u);
        short mic[64];
        UsbAudio_ReadMic16(mic, 64u);
        Background();
    }
}
static void Release() {
    void* kept[2];
    const int n = UsbAudio_TakeMemory(kept);
    for (int i = 0; i < n; ++i) SysMem_Free(kept[i]);
}
static void NewBoot() {
    UsbAudio_Shutdown();
    Release();
    g_isoCount = 0;
    g_allocs = 0; g_failAt = -1; g_failLeft = 0; g_removeAtCtrl = g_failCtrl = -1;
    g_freeKb = 100000u;
    CHECK(g_liveBytes == 0u && g_blocks.empty());
    CHECK(UsbAudio_Initialize());
}

// Nada usa los anillos antes de que existan, y sin adaptador no se pide memoria.
static void TestBefore() {
    CHECK(UsbAudio_Initialize());
    Play(3);
    Ticks(5);
    CHECK(g_allocs == 0 && g_ua.lastStatus == 0);
    // Aunque un aviso llegara con las banderas puestas, el puntero nulo se mira al entrar.
    g_ua.ready = 1; g_ua.micReady = 1; g_ua.channels = 2; g_ua.bitDepth = 16; g_ua.isochHandle = 1; g_ua.device = &g_node[0];
    g_ua.micChannels = 1; g_ua.micBitDepth = 16;
    Play(2);
    PumpIsochSlot(0);
    u16 len[4] = { 96, 96, 96, 96 };
    g_ua.inFlight = 1;
    g_ua.micHandle = 0;
    OnMicIsochCompleteImpl(&g_ua.micTrb[0], 0, len, NULL);
    CHECK(g_ua.lastStatus == 0 && g_ua.head == 0 && g_ua.micHead == 0 && g_ua.isochBusy[0] == 0);
    g_ua.device = NULL;
}

static void TestNormal() {
    NewBoot();
    Plug(0); Ticks(1);
    CHECK(g_ua.ready == 1 && g_ua.micReady == 1 && g_ua.channels == 2 && g_ua.micMaxPacket == 96);
    CHECK(g_liveBytes == kRingBytes + kMicRingShorts * 2u && g_allocs == 2);
    const u8* const ring = static_cast<const u8*>(OnceBuffer_Get(g_ringMem));
    bool zero = true;
    for (u32 i = 0; i < kRingBytes; ++i) zero = zero && ring[i] == 0u;
    CHECK(zero);
    Play(20);
    CHECK(g_ua.packetsSent > 10 && g_ua.head != 0 && g_ua.micHead != 0 && g_ua.lastStatus == 0);
    Unplug(); Ticks(8);
    CHECK(Idle() && g_allocs == 2 && g_liveBytes == kRingBytes + kMicRingShorts * 2u);
}

static void TestLong() {
    NewBoot();
    int ready = 0;
    for (int i = 0; i < 20000; ++i) {
        const u32 how = Rnd(4u);
        g_removeAtCtrl = how == 0u ? static_cast<int>(Rnd(12u)) : -1;
        g_failCtrl = how == 1u ? static_cast<int>(Rnd(12u)) : -1;
        Plug(i);
        if (how == 2u && Rnd(8u) == 0u) Unplug();       // se va antes del primer repaso
        Ticks(1);
        ready += g_ua.ready;
        Play(static_cast<int>(Rnd(3u)));
        if (g_ua.device && g_ua.removeRequestedByUsbd == 0) Unplug();
        Play(1);        // el juego sigue mandando sonido mientras se cierra
        Ticks(8);
        if (g_ua.device) { Unplug(); Ticks(8); }
        if (!Idle()) { CHECK(!"no se ha soltado"); break; }
        if (g_liveBytes > kRingBytes + kMicRingShorts * 2u || g_ua.inFlight != 0) { CHECK(!"memoria o transferencias de mas"); break; }
        if (i % 1000 == 999) NewBoot();
    }
    CHECK(ready > 8000 && g_ua.lastStatus == 0);
    CHECK(g_opened == g_closed);
    printf("  audio USB: 20000 conexiones, %d llegaron a sonar\n", ready);
}

static void TestFailures() {
    // Cada reserva, una y varias veces.
    for (int at = 0; at < 2; ++at) {
        for (int times = 1; times <= 3; ++times) {
            NewBoot();
            memset(g_notes, 0, sizeof(g_notes));
            g_failAt = at; g_failLeft = times;
            Plug(0); Ticks(1);
            if (at == 0) {      // sin anillo: acoplado y quieto, un solo aviso, y se arregla solo
                CHECK(g_ua.ready == 0 && g_ua.needInit == 1 && g_notes[LT_MEM_LOW_AUDIO] == 1 && g_ctrl == 0);
                Play(2);
                Ticks(200);
                CHECK(g_ua.ready == 1 && g_ua.micReady == 1 && g_notes[LT_MEM_LOW_AUDIO] == 1);
            } else {            // sin microfono: suena igual
                CHECK(g_ua.ready == 1 && g_ua.micReady == 0);
            }
            Play(3);
            Unplug(); Ticks(8);
            CHECK(Idle() && g_ua.lastStatus == 0);
        }
    }
    // Desenchufar mientras espera memoria.
    for (int i = 0; i < 500; ++i) {
        NewBoot();
        g_failAt = 0; g_failLeft = 1000000;
        Plug(i); Ticks(static_cast<int>(Rnd(80u)));
        CHECK(g_ua.ready == 0);
        Unplug(); Ticks(8);
        CHECK(Idle() && g_ua.needInit == 0 && g_liveBytes == 0u);
    }
    // Freno: con poca libre no se abre; al volver el sitio, si. Con 0 se abre siempre.
    NewBoot();
    memset(g_notes, 0, sizeof(g_notes));
    g_freeKb = 100u;
    Plug(0); Ticks(300);
    CHECK(g_ua.ready == 0 && g_allocs == 0 && g_notes[LT_MEM_LOW_AUDIO] == 1);
    g_freeKb = 48u + g_margin;
    Ticks(60);
    CHECK(g_ua.ready == 1);
    Unplug(); Ticks(8);
    NewBoot();
    g_freeKb = 1u; g_margin = 0u;
    Plug(0); Ticks(1);
    CHECK(g_ua.ready == 1);
    g_margin = kMemGuardDefaultKb;
}

// Cerrar el plugin con el sonido en marcha: nadie toca lo devuelto.
static void TestUnload() {
    for (int i = 0; i < 300; ++i) {
        NewBoot();
        Plug(i); Ticks(1); Play(2);
        UsbAudio_Shutdown();
        Release();
        CHECK(g_liveBytes == 0u);
        Play(2);        // llamadas tardias
        Background();
        CHECK(g_ua.lastStatus == 0);
        g_isoCount = 0;
    }
}

int main() {
    TestBefore(); TestNormal(); TestLong(); TestFailures(); TestUnload();
    UsbAudio_Shutdown(); Release();
    CHECK(g_blocks.empty());
    return Finish("test_mem_cycles");
}
