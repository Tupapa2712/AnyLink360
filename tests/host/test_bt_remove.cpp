// SPDX-License-Identifier: GPL-3.0-or-later
// Quitar el adaptador Bluetooth en cada etapa, con uno y con varios mandos. Compila el
// cierre de verdad (src/bt_remove.h) con bt_hid.cpp y ble_hogp.cpp; USBD es simulado.
#include "x12a_test.h"
#include <windows.h>
#include "src/anylink_time.h"
#include "src/bt_hid.cpp"
#include "src/ble_gatt.h"

// ble_hogp.cpp repite nombres internos de bt_hid.cpp: se incluye con otros.
#define PutLe16 BlePutLe16
#define GetLe16 BleGetLe16
#define g_state g_bleState
#define g_handle g_bleHandle
#define g_pad g_blePad
#define L2CAP_CID_ATT kBleCidAtt
#include "src/ble_hogp.cpp"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

// --- Lo que usb_bt_driver.cpp tiene antes de incluir bt_remove.h ---------------------
enum { USB_STAGE_NONE, USB_STAGE_SET_CONFIG, USB_STAGE_READ_CONFIG, USB_STAGE_SET_INTERFACE,
       USB_STAGE_HCI_INIT, USB_STAGE_READY, USB_STAGE_ERROR, USB_STAGE_REMOVING };
enum { BT_USBD_OP_CLOSE_BEGIN = 7, BT_USBD_TAG_NONE = 0 };
struct Trb { u32 endpoint, callback, savedEndpoint; u8 flags; };
struct FakeStack {
    int resets;
    void OnControllerReset() { ++resets; }
    void Reset() {}
    void ResetHidState() {}
};
struct Info { bool usbAttached, hciReady; u8 matchedInterface, firmwareState; char statusText[32], reasonText[32]; };
static struct Drv {
    volatile LONG stage, removing, removeCloseStarted, closeTrbGen, staleCompletionIgnored, ctrlPending, bulkOutPending,
        resetReenumPending, hciReadyStableSinceMs, intrArmed, intrDepth, intrAgain, intrArmPosted, bulkInArmed, bulkInArmPosted,
        bulkOutSlotBusy[2], deviceAttachLock, attachedViaColdBoot, lastInquiryTimedOut, pendingAttachFlag, transitionLogPending,
        detachLogPending, adapterChangedForUi;
    void* pendingAttachDevice;
    void* device;
    u32 bulkInHandle, bulkOutHandle;
    Trb bulkInTrb, bulkOutTrb[2], intrTrb, closeTrb;
    struct { Trb trb; } ctrlTrb;
    Info adapterInfo;
    FakeStack btStack;
    void (*p_CloseEndpoint)(void*, u32*);
    void (*p_CloseDefaultEndpoint)(void*, u32*);
    void (*p_RemoveDeviceComplete)(void*);
} g_drv;
#define BT_FW_NOT_ATTEMPTED 0
static LONG g_gen = 1;
static LONG BtCurrentAttachGen() { return g_gen; }
static void BtSetActiveDevice(void* d) { g_drv.device = d; }
static Trb* GetBulkOutTrb(int i) { return &g_drv.bulkOutTrb[i]; }
static void DrainBtUsbdCallsFromDpc() {}
static int g_aclResets = 0;
static void ResetAclTxQueues() { ++g_aclResets; }
static LONG OnCloseCompleteCb(void* trb, LONG status);

// Cola hacia el DPC: puede estar llena.
static int  g_full = 0;
static bool g_beginQueued = false;
static bool PostBtUsbdCall(u32 op, void*, void*, u32) {
    if (op == BT_USBD_OP_CLOSE_BEGIN) {
        if (g_full > 0) { --g_full; return false; }
        g_beginQueued = true;
    }
    return true;
}
#pragma warning(disable: 4311 4302)
#include "src/bt_remove.h"
static void CancelActiveBtTransfersFromWorker() { g_drv.ctrlPending = g_drv.bulkOutPending = 0; }

// --- USBD simulado: cada extremo se cierra una vez y el aviso final llega una vez ----
static int  g_closed[8], g_complete = 0, g_openAtComplete = 0, g_closesInFlight = 0;
static bool g_throwInComplete = false;
static int  g_dev;
static void CloseEp(void* d, u32* ep) { CHECK(d == &g_dev); ++g_closed[*ep]; ++g_closesInFlight; }
static void RemoveComplete(void* d) {
    CHECK(d == &g_dev);
    ++g_complete;
    for (int e = 1; e <= 4; ++e) if (g_closed[e] != 1) ++g_openAtComplete;
    if (g_throwInComplete) RaiseException(0xC0000005u, 0, 0, NULL);
}
static void RunDpc() {
    if (g_beginQueued) { g_beginQueued = false; if (g_drv.device) OnCloseCompleteCb(NULL, 0); }
    while (g_closesInFlight > 0) { --g_closesInFlight; OnCloseCompleteCb(&g_drv.closeTrb, 0); }
}
static void Worker() { if (BtRemoval_Stage() == USB_STAGE_REMOVING) BtRemoval_Service(); }
// Lo que hace UsbdRemoveDeviceCb cuando el nodo es el activo.
static void RemoveDpc() {
    if (InterlockedCompareExchange(&g_drv.removing, 1, 0) != 0) return;
    InterlockedExchange(&g_drv.stage, USB_STAGE_REMOVING);
}

static void Attach(LONG stage, int pads, bool ble) {
    memset(&g_drv, 0, sizeof(g_drv));
    memset(g_closed, 0, sizeof(g_closed));
    g_complete = g_openAtComplete = g_closesInFlight = g_full = 0;
    g_beginQueued = g_throwInComplete = false;
    g_drv.device = &g_dev;
    g_drv.stage = stage;
    g_drv.bulkInHandle = g_drv.bulkInTrb.endpoint = 1;
    g_drv.bulkOutHandle = 2;
    g_drv.intrTrb.endpoint = 3;
    g_drv.ctrlTrb.trb.endpoint = 4;
    g_drv.intrArmed = g_drv.bulkInArmed = g_drv.ctrlPending = g_drv.bulkOutPending = 1;
    g_drv.p_CloseEndpoint = CloseEp;
    g_drv.p_CloseDefaultEndpoint = CloseEp;
    g_drv.p_RemoveDeviceComplete = RemoveComplete;
    BtHid_Reset();
    BleHogp_Reset();
    for (int i = 0; i < pads; ++i) {
        BtHidSlot& s = g_slots[i];
        s.active = 1; s.ready = 1; s.reports = 5; s.stage = BTHID_STAGE_READY;
        s.info.kind = HID_KIND_GAMEPAD; s.aclHandle = static_cast<u16>(0x40 + i);
        CHECK(BtHid_IsSlotReadyWithData(i));
    }
    if (ble) { g_bleState = BLE_READY; g_bleHandle = 0x50; g_padReady = true; }
}
static void Expect(const char* what) {
    const int before = g_fails;
    CHECK(g_complete == 1);
    CHECK(g_openAtComplete == 0);
    CHECK(g_drv.device == NULL && g_drv.stage == USB_STAGE_NONE);
    CHECK(g_drv.removing == 0 && g_drv.removeCloseStarted == 0);
    // Lo que mira Xv_Tick para desligar los mandos virtuales.
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) CHECK(!BtHid_IsSlotReadyWithData(i));
    CHECK(!BleHogp_IsPadReady() && !BleHogp_IsConnecting());
    if (g_fails != before) printf("  en: %s\n", what);
}

int main() {
    char name[96];
    static const int kPads[] = { 0, 1, 4 };
    for (LONG st = USB_STAGE_SET_CONFIG; st <= USB_STAGE_ERROR; ++st) {
        for (int p = 0; p < 3; ++p) for (int ble = 0; ble < 2; ++ble) {
            // La etapa que el worker escribe al terminar lo que tenia a medias.
            for (LONG late = 0; late <= USB_STAGE_ERROR; ++late) {
                Attach(st, kPads[p], ble != 0);
                RemoveDpc();
                if (late != 0) InterlockedExchange(&g_drv.stage, late);
                for (int i = 0; i < 4; ++i) { Worker(); RunDpc(); }
                _snprintf(name, sizeof(name), "etapa %ld, %d mandos, ble=%d, el worker escribe %ld", st, kPads[p], ble, late);
                Expect(name);
            }
        }
    }
    // Cola llena al pedir el cierre: se vuelve a pedir.
    Attach(USB_STAGE_READY, 2, true);
    g_full = 2;
    RemoveDpc();
    for (int i = 0; i < 6; ++i) { Worker(); RunDpc(); }
    Expect("cola llena");
    // El worker da vueltas mientras el cierre sigue en marcha: nada se cierra dos veces.
    Attach(USB_STAGE_READY, 1, false);
    RemoveDpc();
    Worker();
    CHECK(g_beginQueued);
    for (int i = 0; i < 5; ++i) { Worker(); RemoveDpc(); }
    RunDpc();
    Expect("vueltas durante el cierre");
    // USBD falla dentro del aviso final: no se le avisa otra vez.
    Attach(USB_STAGE_READY, 1, false);
    g_throwInComplete = true;
    RemoveDpc();
    Worker();
    RunDpc();
    Expect("excepcion en RemoveDeviceComplete");
    // La retirada llega cuando el acople ya habia fallado.
    Attach(USB_STAGE_ERROR, 0, false);
    RemoveDpc();
    g_drv.device = NULL;
    Worker();
    CHECK(g_drv.removing == 0 && g_drv.stage == USB_STAGE_NONE && g_drv.removeCloseStarted == 0 && g_complete == 0);
    // Un cierre de un adaptador anterior no toca el nuevo.
    Attach(USB_STAGE_READY, 1, true);
    g_drv.closeTrbGen = 1; g_gen = 2;
    OnCloseCompleteCb(&g_drv.closeTrb, 0);
    CHECK(g_drv.device == &g_dev && g_drv.bulkInHandle == 1 && g_complete == 0 && BleHogp_IsPadReady());
    return Finish("test_bt_remove");
}
