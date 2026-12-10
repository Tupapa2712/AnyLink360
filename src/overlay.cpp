#include "overlay.h"
#include "usb_hid.h"
#include "usb_audio.h"
#include "xinput_virtual.h"
#include "logger.h"
#include "lang.h"
#include "anylink_ipc.h"
#include "xbox_hooks.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>

extern "C" {
    VOID __cdecl XapiThreadStartup(VOID (__cdecl *StartRoutine)(VOID*), VOID* StartContext);
    DWORD __stdcall ExCreateThread(
        PHANDLE pHandle,
        DWORD dwStackSize,
        LPDWORD lpThreadId,
        PVOID apiThreadStartup,
        LPTHREAD_START_ROUTINE lpStartAddress,
        LPVOID lpParameter,
        DWORD dwCreationFlagsMod
    );
}

namespace {

typedef DWORD (*XamShowMessageBoxUI_t)(DWORD userIndex, LPCWSTR title, LPCWSTR text,
                                       DWORD buttonCount, LPCWSTR* buttons, DWORD focusButton,
                                       DWORD flags, MESSAGEBOX_RESULT* result, XOVERLAPPED* overlapped);
typedef DWORD (*XamInputGetState_t)(DWORD userIndex, DWORD flags, XINPUT_STATE* state);
typedef DWORD (*XamInputSetState_t)(DWORD userIndex, DWORD flags, XINPUT_VIBRATION* vib,
                                    BYTE amp, BYTE freq, BYTE off);

static XamShowMessageBoxUI_t g_pMsgBox = NULL;
static XamInputGetState_t    g_pGetState = NULL;
static XamInputSetState_t    g_pSetState = NULL;

static void OverlaySetVibration(DWORD userIndex, WORD leftMotor, WORD rightMotor) {
    if (!g_pSetState) return;
    XINPUT_VIBRATION vib;
    vib.wLeftMotorSpeed = leftMotor;
    vib.wRightMotorSpeed = rightMotor;
    g_pSetState(userIndex, 0u, &vib, 0u, 0u, 0u);
}

static volatile LONG g_enabled = 1;
static volatile LONG g_open = 0;
static volatile LONG g_openRequest = 0;
static volatile LONG g_workerRunning = 0;
static volatile LONG g_shuttingDown = 0;
static HANDLE g_thread = NULL;
static DWORD g_openUser = 0u;

static DWORD g_comboStartMs = 0;
// Arrancar desarmado: si un mando reporta LB+RB+BACK de forma espuria en el
// arranque, el overlay no debe abrirse solo. Se arma al soltar el combo.
static bool  g_comboArmed = false;

static const DWORD kComboHoldMs = 900;

// ---------------------------------------------------------------------------
// Dialogos XAM (se dibujan sobre juegos/Aurora, sin tocar D3D ni la Guia).
// ---------------------------------------------------------------------------
int ShowDialog(const wchar_t* title, const wchar_t* text, const wchar_t** buttons, DWORD count) {
    if (!g_pMsgBox) return -1;
    MESSAGEBOX_RESULT res;
    memset(&res, 0, sizeof(res));
    XOVERLAPPED ov;
    memset(&ov, 0, sizeof(ov));

    // XAM puede retener los punteros: copiar todo a buffers estaticos.
    static wchar_t s_title[128];
    static wchar_t s_text[1024];
    static wchar_t s_btnText[4][128];
    static const wchar_t* s_btnPtr[4];
    int i = 0;
    for (; i < 127 && title && title[i] != L'\0'; ++i) s_title[i] = title[i];
    s_title[i] = L'\0';
    i = 0;
    for (; i < 1023 && text && text[i] != L'\0'; ++i) s_text[i] = text[i];
    s_text[i] = L'\0';
    DWORD n = (count > 4u) ? 4u : count;
    for (DWORD b = 0; b < n; ++b) {
        int k = 0;
        const wchar_t* src = (buttons && buttons[b]) ? buttons[b] : L"";
        for (; k < 127 && src[k] != L'\0'; ++k) s_btnText[b][k] = src[k];
        s_btnText[b][k] = L'\0';
        s_btnPtr[b] = s_btnText[b];
    }

    DWORD hr = g_pMsgBox(g_openUser, s_title, s_text, n, const_cast<LPCWSTR*>(s_btnPtr), 0, 0, &res, &ov);
    if (hr != ERROR_IO_PENDING && hr != ERROR_SUCCESS) {
        return -1;
    }
    const DWORD start = GetTickCount();
    while (!XHasOverlappedIoCompleted(&ov)) {
        if (GetTickCount() - start > 45000u) {
            return -1;
        }
        Sleep(20);
    }
    DWORD r = XGetOverlappedResult(&ov, NULL, TRUE);
    if (r != ERROR_SUCCESS) return -1;
    return static_cast<int>(res.dwButtonPressed);
}

const wchar_t* RouteName(u8 mode) {
    switch (mode) {
        case 1: return LT(LT_ROUTE_BT);
        case 2: return LT(LT_ROUTE_USB);
        case 3: return LT(LT_ROUTE_OFF);
        default: return LT(LT_ROUTE_AUTO);
    }
}

void BuildDeviceText(wchar_t* out, int outCount) {
    HidUsbStatus hid;
    HidUsb_GetStatus(hid);

    wchar_t devLine[160];
    if (hid.attached) {
        wchar_t name[64];
        int ni = 0;
        for (; ni < 63 && hid.name[ni] != '\0'; ++ni) name[ni] = static_cast<wchar_t>(hid.name[ni]);
        name[ni] = L'\0';
        const wchar_t* kind = L"HID";
        if (hid.kind == 1) kind = L"Pad";
        else if (hid.kind == 2) kind = L"Kbd";
        else if (hid.kind == 3) kind = L"Mouse";
        _snwprintf(devLine, 159, L"%s: %s (%04X:%04X)", kind, name,
                   static_cast<unsigned>(hid.vid), static_cast<unsigned>(hid.pid));
    } else {
        _snwprintf(devLine, 159, L"%s", LT(LT_OVL_NO_HID));
    }
    devLine[159] = L'\0';

    wchar_t battLine[96];
    if (hid.attached && hid.battery != 0xFFu) {
        _snwprintf(battLine, 95, LT(LT_OVL_BATTERY), static_cast<unsigned>(hid.battery));
    } else {
        _snwprintf(battLine, 95, L"%s", LT(LT_OVL_BATTERY_NONE));
    }
    battLine[95] = L'\0';

    wchar_t injLine[96];
    if (!Xv_IsAvailable()) {
        _snwprintf(injLine, 95, L"%s", LT(LT_OVL_VIRTUAL_OFF));
    } else if (Xv_IsActive()) {
        _snwprintf(injLine, 95, LT(LT_OVL_VIRTUAL), static_cast<unsigned>(Xv_GetUserIndex()) + 1u);
    } else {
        _snwprintf(injLine, 95, L"%s", LT(LT_OVL_VIRTUAL_OFF));
    }
    injLine[95] = L'\0';

    UsbAudioRuntimeStatus ua;
    UsbAudio_GetStatus(ua);
    wchar_t audioLine[128];
    if (ua.attached) {
        _snwprintf(audioLine, 127, LT(LT_OVL_USB_AUDIO), ua.ready ? L"OK" : L"...",
                   static_cast<unsigned>(ua.channels));
    } else {
        _snwprintf(audioLine, 127, L"%s", LT(LT_OVL_NOT_CONNECTED));
    }
    audioLine[127] = L'\0';

    _snwprintf(out, outCount - 1, L"%s\n%s\n%s\n%s\n%s: %s",
               devLine, battLine, injLine, audioLine, LT(LT_OVL_ROUTE), RouteName(UsbAudio_GetOutputMode()));
    out[outCount - 1] = L'\0';
}

void ShowControlsMenu() {
    for (;;) {
        wchar_t body[600];
        BuildDeviceText(body, 600);

        const wchar_t* btnList[2] = { LT(LT_OVL_VIBRATE), LT(LT_OVL_BACK) };
        int r = ShowDialog(LT(LT_OVL_CONTROLS), body, btnList, 2);
        if (r != 0) return;

        bool sent = false;
        bool vibUser[4] = { false, false, false, false };
        for (DWORD u = 0; u < 4u; ++u) {
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            if (g_pGetState && g_pGetState(u, 0, &st) == ERROR_SUCCESS) {
                OverlaySetVibration(u, 0xFFFF, 0xFFFF);
                vibUser[u] = true;
                sent = true;
            }
        }
        if (sent) {
            Sleep(600);
            for (DWORD u = 0; u < 4u; ++u) {
                if (vibUser[u]) {
                    OverlaySetVibration(u, 0, 0);
                }
            }
        }
        const wchar_t* okBtn[1] = { LT(LT_OVL_OK) };
        ShowDialog(LT(LT_OVL_CONTROLS),
                   sent ? LT(LT_OVL_VIB_SENT) : LT(LT_OVL_NO_VIB),
                   okBtn, 1);
    }
}

void ShowAudioMenu() {
    for (;;) {
        wchar_t body[400];
        _snwprintf(body, 399, L"%s: %s\n\n%s",
                   LT(LT_OVL_ROUTE), RouteName(UsbAudio_GetOutputMode()),
                   LT(LT_OVL_CHANGED_SAVED));
        body[399] = L'\0';

        const wchar_t* btnList[2] = { LT(LT_OVL_CHANGE_ROUTE), LT(LT_OVL_BACK) };
        int r = ShowDialog(LT(LT_OVL_AUDIO), body, btnList, 2);
        if (r != 0) return;

        u8 mode = static_cast<u8>((UsbAudio_GetOutputMode() + 1u) % 4u);
        UsbAudio_SetOutputMode(mode);
        wchar_t msg[200];
        _snwprintf(msg, 199, LT(LT_OVL_ROUTE_CHANGED), RouteName(mode));
        msg[199] = L'\0';
        const wchar_t* okBtn[1] = { LT(LT_OVL_OK) };
        ShowDialog(LT(LT_OVL_AUDIO), msg, okBtn, 1);
    }
}

void RunQuickMenu() {
    g_openRequest = 0;
    InterlockedExchange(&g_open, 1);
    for (;;) {
        wchar_t body[700];
        BuildDeviceText(body, 700);

        wchar_t audioBtn[96];
        _snwprintf(audioBtn, 95, L"%s: %s", LT(LT_OVL_AUDIO), RouteName(UsbAudio_GetOutputMode()));
        audioBtn[95] = L'\0';

        const wchar_t* btnList[3] = { audioBtn, LT(LT_OVL_VIBRATE), LT(LT_OVL_CLOSE) };
        int r = ShowDialog(LT(LT_OVL_TITLE), body, btnList, 3);
        if (r == 0) {
            // Cambiar ruta de audio y guardarla en config.ini (sin submenus).
            u8 mode = static_cast<u8>((UsbAudio_GetOutputMode() + 1u) % 4u);
            UsbAudio_SetOutputMode(mode);
            AnyLink360_SetAudioOutputMode(static_cast<unsigned long>(mode));
        } else if (r == 1) {
            bool sent = false;
            bool vibUser[4] = { false, false, false, false };
            for (DWORD u = 0; u < 4u; ++u) {
                XINPUT_STATE st;
                memset(&st, 0, sizeof(st));
                if (g_pGetState && g_pGetState(u, 0, &st) == ERROR_SUCCESS) {
                    OverlaySetVibration(u, 0xFFFF, 0xFFFF);
                    vibUser[u] = true;
                    sent = true;
                }
            }
            if (sent) {
                Sleep(500);
                for (DWORD u = 0; u < 4u; ++u) {
                    if (vibUser[u]) {
                        OverlaySetVibration(u, 0, 0);
                    }
                }
            }
            const wchar_t* okBtn[1] = { LT(LT_OVL_OK) };
            ShowDialog(LT(LT_OVL_CONTROLS),
                       sent ? LT(LT_OVL_VIB_SENT) : LT(LT_OVL_NO_VIB),
                       okBtn, 1);
        } else {
            break;
        }
    }
    InterlockedExchange(&g_open, 0);
}

DWORD WINAPI OverlayThreadProc(LPVOID) {
    while (InterlockedCompareExchange(&g_workerRunning, 0, 0) != 0 &&
           InterlockedCompareExchange(&g_shuttingDown, 0, 0) == 0) {
        if (InterlockedCompareExchange(&g_openRequest, 0, 0) != 0) {
            __try {
                RunQuickMenu();
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                LogError("[OVL] Excepcion en overlay: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
                InterlockedExchange(&g_open, 0);
            }
        }
        Sleep(40);
    }
    InterlockedExchange(&g_workerRunning, 0);
    return 0;
}

} // namespace

bool Overlay_Initialize() {
    __try {
        g_pMsgBox = reinterpret_cast<XamShowMessageBoxUI_t>(ResolveModuleExport("xam.xex", 714u));
        g_pGetState = reinterpret_cast<XamInputGetState_t>(ResolveModuleExport("xam.xex", 401u));
        g_pSetState = reinterpret_cast<XamInputSetState_t>(ResolveModuleExport("xam.xex", 402u));
        if (!g_pMsgBox || !g_pGetState) {
            LogInfo("[OVL] No se pudo resolver XamShowMessageBoxUI; overlay deshabilitado.");
            return false;
        }

        InterlockedExchange(&g_workerRunning, 1);
        DWORD tid = 0;
        ExCreateThread(
            &g_thread,
            0x10000,
            &tid,
            (PVOID)XapiThreadStartup,
            OverlayThreadProc,
            NULL,
            0x02
        );
        if (!g_thread) {
            InterlockedExchange(&g_workerRunning, 0);
            LogInfo("[OVL] No se pudo crear el hilo del overlay.");
            return false;
        }
        ResumeThread(g_thread);
        LogInfo("[OVL] Overlay listo (LB+RB+BACK ~1s), independiente de la Guia.");
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogInfo("[OVL] Excepcion al inicializar: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
}

void Overlay_Shutdown() {
    __try {
        InterlockedExchange(&g_shuttingDown, 1);
        InterlockedExchange(&g_workerRunning, 0);
        if (g_thread) {
            WaitForSingleObject(g_thread, 1500);
            CloseHandle(g_thread);
            g_thread = NULL;
        }
        InterlockedExchange(&g_shuttingDown, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void Overlay_Tick() {
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_open, 0, 0) != 0) return;
    if (!g_pGetState) return;

    const WORD combo = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_BACK;
    bool held = false;
    DWORD triggerUser = g_openUser;
    for (DWORD u = 0; u < 4u; ++u) {
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (g_pGetState(u, 0, &st) == ERROR_SUCCESS) {
            if ((st.Gamepad.wButtons & combo) == combo) {
                held = true;
                triggerUser = u;
                break;
            }
        }
    }

    if (!held) {
        g_comboStartMs = 0;
        g_comboArmed = true;
        return;
    }
    if (!g_comboArmed) return;

    const DWORD now = GetTickCount();
    if (g_comboStartMs == 0) {
        g_comboStartMs = now;
    } else if (now - g_comboStartMs >= kComboHoldMs) {
        g_comboArmed = false;
        g_comboStartMs = 0;
        g_openUser = triggerUser;
        InterlockedExchange(&g_openRequest, 1);
    }
}

bool Overlay_IsOpen() {
    return InterlockedCompareExchange(&g_open, 0, 0) != 0;
}

void Overlay_SetEnabled(bool enabled) {
    InterlockedExchange(&g_enabled, enabled ? 1 : 0);
}

bool Overlay_IsEnabled() {
    return InterlockedCompareExchange(&g_enabled, 0, 0) != 0;
}

#else // !_XBOX

bool Overlay_Initialize() { return false; }
void Overlay_Shutdown() {}
void Overlay_Tick() {}
bool Overlay_IsOpen() { return false; }
void Overlay_SetEnabled(bool) {}
bool Overlay_IsEnabled() { return false; }

#endif
