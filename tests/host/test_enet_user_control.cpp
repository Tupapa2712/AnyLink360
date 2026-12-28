// SPDX-License-Identifier: GPL-2.0-only
// Opciones PHY pedidas por un hilo ajeno (NicGetOpt/NicSetOpt sobre USB Ethernet).
// Compila el codigo real de UsbEnetUserControl.inl con un kernel simulado:
// el hilo que llama no puede quedarse esperando para siempre ni despertar
// cuando solo ha acabado la primera etapa de la operacion.
#include "x12a_test.h"

typedef long NTSTATUS;
typedef unsigned long DWORD;
typedef unsigned char BYTE;
typedef BYTE KIRQL;
typedef long long LONGLONG;
struct LARGE_INTEGER_T { LONGLONG QuadPart; };
#define LARGE_INTEGER LARGE_INTEGER_T
typedef LARGE_INTEGER* PLARGE_INTEGER;
#define VOID void
#define FALSE 0
#define TRUE 1
#define NT_SUCCESS(s) ((NTSTATUS)(s) >= 0)
#define STATUS_SUCCESS ((NTSTATUS)0)
#define STATUS_TIMEOUT ((NTSTATUS)0x102)
#define STATUS_DEVICE_BUSY ((NTSTATUS)0x80000011)
#define STATUS_DEVICE_REMOVED ((NTSTATUS)0xC00002B6)
#define USBENET_LOG(...) ((void)0)
#define DbgPrint(...) ((void)0)
#define TRAP_THREAD(x) ((void)0)
#define TRAP_ASSERT(x) ((void)0)
#define TRAP_IRQL(x) ((void)0)
#define NULL_OWNER_THREAD(x) ((void)0)
enum { Executive = 0, KernelMode = 0 };

enum {
    USBENET_STATE_RESETTING = 0x1, USBENET_STATE_STOPPING = 0x2,
    USBENET_STATE_CAN_USER_TRANSFER = 0x4,
    USBENET_STATE_PHY_WRITE_IN_PROGRESS = 0x01000000,
    USBENET_STATE_PHY_READ_IN_PROGRESS = 0x02000000,
    USBENET_STATE_ACTIVE = 0x08000000,
    USBENET_STATE_TRANSFER_IN_PROGRESS = 0x10000000
};

struct KEVENT { bool signaled; };
class CUsbEnet {
public:
    DWORD Flags, LockOwnerThread; int NicLock; KIRQL PreviousIrql; long DeviceAttached;
    unsigned short CurrentPhyRegister, CurrentPhyValue; KEVENT ControlEvent;
    NTSTATUS __fastcall PrepareForUserControlTransfer();
    NTSTATUS __fastcall WaitForUserControlTransferResult();
};

static CUsbEnet g_dev;
static DWORD g_now;
static int g_lock, g_critical, g_stages, g_hung, g_waits;
static int g_mode; // 0 nunca acaba, 1 por etapas, 2 desconexion, 3 ocupado sin fin
struct Hung {};

static DWORD AnyLink_NowMs() { return g_now; }
static void NicBaseTakeLock(CUsbEnet*) { CHECK(!g_lock); g_lock = 1; }
static void KfReleaseSpinLock(int*, KIRQL) { CHECK(g_lock); g_lock = 0; }
static void KeEnterCriticalRegion() { ++g_critical; }
static void KeLeaveCriticalRegion() { --g_critical; }
static NTSTATUS KeWaitForSingleObject(KEVENT* e, int, int, int, PLARGE_INTEGER t) {
    CHECK(!g_lock);
    if (++g_waits > 100000) throw Hung();
    if (e->signaled) { e->signaled = false; return STATUS_SUCCESS; }
    if (g_mode == 1 && g_stages > 0) {      // acaba una etapa cada 5 ms
        g_now += 5;
        if (--g_stages == 0) {
            g_dev.Flags &= ~(USBENET_STATE_PHY_READ_IN_PROGRESS | USBENET_STATE_PHY_WRITE_IN_PROGRESS | USBENET_STATE_CAN_USER_TRANSFER);
            g_dev.CurrentPhyValue = 0x796D;
        }
        return STATUS_SUCCESS;
    }
    if (g_mode == 2) { g_now += 5; g_dev.DeviceAttached = 0; g_dev.Flags |= USBENET_STATE_STOPPING; return STATUS_SUCCESS; }
    if (g_mode == 3) { g_now += 1; return STATUS_SUCCESS; }
    if (!t) throw Hung();                   // evento que nadie señalara
    CHECK(t->QuadPart < 0);
    g_now += (DWORD)(-t->QuadPart / 10000);
    return STATUS_TIMEOUT;
}

#include "../../src/usb_enet/UsbEnetUserControl.inl"

static void Reset(int mode, DWORD flags) {
    memset(&g_dev, 0, sizeof g_dev);
    g_dev.DeviceAttached = 1; g_dev.Flags = flags;
    g_mode = mode; g_lock = 1; g_critical = 0; g_stages = 0; g_hung = 0; g_waits = 0;
    g_now = 0xFFFFFF00UL;                   // el contador da la vuelta durante la espera
}
static NTSTATUS Run(bool prepare) {
    try { return prepare ? g_dev.PrepareForUserControlTransfer() : g_dev.WaitForUserControlTransferResult(); }
    catch (Hung&) { g_hung = 1; g_lock = 1; return STATUS_SUCCESS; }
}

int main() {
    const DWORD phy = USBENET_STATE_PHY_READ_IN_PROGRESS | USBENET_STATE_CAN_USER_TRANSFER;
    NTSTATUS s;

    // libre: entra sin esperar
    Reset(0, 0); s = Run(true);
    CHECK(s == STATUS_SUCCESS && g_waits == 0 && g_dev.Flags == USBENET_STATE_ACTIVE);

    // la transferencia de otro no termina nunca
    Reset(0, USBENET_STATE_CAN_USER_TRANSFER); s = Run(true);
    CHECK(!g_hung); CHECK(!NT_SUCCESS(s)); CHECK(g_lock == 1 && g_critical == 0);
    CHECK(g_dev.Flags == USBENET_STATE_CAN_USER_TRANSFER);
    CHECK((DWORD)(g_now - 0xFFFFFF00UL) <= 2100);

    // siempre hay otra transferencia: tampoco puede girar sin fin
    Reset(3, USBENET_STATE_CAN_USER_TRANSFER); s = Run(true);
    CHECK(!g_hung); CHECK(!NT_SUCCESS(s)); CHECK((DWORD)(g_now - 0xFFFFFF00UL) <= 2100);

    // la nuestra no termina: vuelve con error y el TRB sigue marcado como ocupado
    Reset(0, phy | USBENET_STATE_ACTIVE); s = Run(false);
    CHECK(!g_hung); CHECK(!NT_SUCCESS(s)); CHECK(g_dev.Flags == phy);
    CHECK(g_lock == 1 && g_critical == 0);

    // tres etapas: no vuelve hasta la ultima
    Reset(1, phy | USBENET_STATE_ACTIVE); g_stages = 3; s = Run(false);
    CHECK(s == STATUS_SUCCESS); CHECK(g_stages == 0); CHECK(g_dev.CurrentPhyValue == 0x796D);
    CHECK((g_dev.Flags & USBENET_STATE_ACTIVE) == 0);

    // desconexion a mitad
    Reset(2, phy | USBENET_STATE_ACTIVE); s = Run(false);
    CHECK(!g_hung); CHECK(!NT_SUCCESS(s)); CHECK((g_dev.Flags & USBENET_STATE_ACTIVE) == 0);
    Reset(2, USBENET_STATE_CAN_USER_TRANSFER); s = Run(true);
    CHECK(!g_hung); CHECK(!NT_SUCCESS(s));

    // ningun KeWait de USB Ethernet se queda sin limite
    const char* files[] = { "src/usb_enet/CUsbEnet.cpp", "src/usb_enet/UsbEnetUserControl.inl",
                            "src/usb_enet/CNicBase.cpp", "src/usb_enet_hooks.cpp" };
    for (int i = 0; i < 4; ++i) {
        FILE* f = fopen(files[i], "rb"); CHECK(f != NULL); if (!f) continue;
        static char line[8192];
        while (fgets(line, sizeof line, f)) {
            if (!strstr(line, "KeWaitForSingleObject(")) continue;
            CHECK(!strstr(line, "NULL)") && !strstr(line, "nullptr)"));
        }
        fclose(f);
    }
    return Finish("test_enet_user_control");
}
