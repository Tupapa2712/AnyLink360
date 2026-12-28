// SPDX-License-Identifier: GPL-3.0-or-later
// El juego lee el mando mientras el hilo que lo atiende esta a medio escribir. Antes
// contestaba "mando desconectado" y un juego de Xbox clasica lo daba por retirado (#70
// es compatible con esto; no esta demostrado que sea la causa).
#include "x12a_test.h"
#include <windows.h>
#include "src/anylink_time.h"
#include "src/bt_hid.cpp"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

static volatile LONG g_stop = 0;
static DWORD WINAPI Writer(LPVOID) {
    BtHidSlot& s = g_slots[0];
    HidPadState st;
    memset(&st, 0, sizeof(st));
    st.valid = 1;
    for (LONG n = 1; !g_stop; ++n) {
        st.leftX = st.rightX = static_cast<short>(n);
        InterlockedIncrement(&s.padSeq);
        memcpy(&s.pad, &st, sizeof(st));
        if ((n & 0x3FF) == 0) Sleep(1);   // desalojado a medio escribir
        InterlockedIncrement(&s.padSeq);
    }
    return 0;
}

int main() {
    BtHid_Reset();
    BtHidSlot& s = g_slots[0];
    s.active = 1; s.ready = 1; s.reports = 3; s.info.kind = HID_KIND_GAMEPAD;
    s.pad.valid = 1; s.pad.leftX = 1234; s.pad.buttons = 0x1000;
    HidPadState out;
    CHECK(BtHid_GetSlotGamepadState(0, out) && out.leftX == 1234);
    // El que escribe se quedo a medias.
    s.padSeq = 7;
    CHECK(BtHid_GetSlotGamepadState(0, out));
    CHECK(out.valid && out.leftX == 1234 && out.buttons == 0x1000);
    CHECK(g_diagSnapFails[0] == 1);
    // Sin ningun reporte valido o ya retirado sigue sin haber mando.
    s.pad.valid = 0;
    CHECK(!BtHid_GetSlotGamepadState(0, out));
    s.pad.valid = 1; s.ready = 0;
    CHECK(!BtHid_GetSlotGamepadState(0, out));
    s.ready = 1; s.padSeq = 8;
    // Con el hilo escribiendo sin parar, ninguna lectura pierde el mando.
    HANDLE t = CreateThread(NULL, 0, Writer, NULL, 0, NULL);
    int lost = 0, mixed = 0;
    for (int i = 0; i < 400000; ++i) {
        if (!BtHid_GetSlotGamepadState(0, out)) ++lost;
        HidPadState exact;
        if (PadSnapshot_Read(&s.padSeq, &s.pad, &exact) && exact.valid && exact.leftX != exact.rightX && exact.leftX != 1234) ++mixed;
    }
    g_stop = 1;
    WaitForSingleObject(t, INFINITE);
    CHECK(lost == 0);
    CHECK(mixed == 0);
    printf("  lecturas perdidas: %d, a medio escribir: %ld\n", lost, g_diagSnapFails[0]);
    return Finish("test_pad_snapshot");
}
