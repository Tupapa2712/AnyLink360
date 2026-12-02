#include "bt360_guide_ui.h"
#include "bt360_audio.h"
#include "bt360_usb_audio.h"
#include "bt360_xinput.h"
#include "bt360_detour.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include <string.h>

/* =========================================================================
 * Minimal C-compatible XUI ABI definitions (verified against Xbox 360 SDK
 * xuibase.h / xuielement.h / xuimessage.h and xam.xex 17559 ordinals).
 * All xam.xex exports are resolved dynamically via XexGetProcedureAddress
 * so bt360.xex adds zero static XEX imports.
 * ========================================================================= */
typedef void* HXUIOBJ;

typedef struct _BT_XUI_MSG {
    DWORD  cbSize;
    DWORD  dwMessage;
    BOOL   bHandled;
    size_t cbData;
    void*  pvData;
} BT_XUI_MSG;

typedef struct _BT_XUI_NOTIFY {
    DWORD   dwNotify;
    HXUIOBJ hObjSource;
    size_t  cbData;
    void*   pvData;
} BT_XUI_NOTIFY;

typedef struct _BT_XUI_SOURCE_TEXT {
    int     iItem;
    int     iData;
    BOOL    bItemData;
    LPCWSTR szText;
    float   fPointSizeOverride;
    BOOL    bDisplay;
    float   fVScroll;
    DWORD   dwStyleFlags;
    int     nTextFormatInfo;
    void*   pTextFormatInfo;
} BT_XUI_SOURCE_TEXT;

typedef struct _BT_XUI_PROPVAL {
    DWORD type; /* XUI_EPT_STRING = 5 */
    union {
        BOOL         bVal;
        int          nVal;
        unsigned int uVal;
        float        fVal;
        LPCWSTR      szVal;
        float        quatVal[4];
    } u;
} BT_XUI_PROPVAL;

#define BT_XUI_EPT_STRING       5u
#define BT_XM_NOTIFY            14u
#define BT_XN_PRESS             1u
#define BT_XM_SET_SOURCE_TEXT   2016u
#define BT_XM_PRESS             2021u

/* xam.xex ordinal 714: XamShowMessageBoxUI */
typedef DWORD (*PFN_XAM_SHOW_MSGBOX_UI)(
    DWORD              dwUserIndex,
    LPCWSTR            wszTitle,
    LPCWSTR            wszText,
    DWORD              cButtons,
    LPCWSTR*           pwszButtons,
    DWORD              dwFocusButton,
    DWORD              dwFlags,
    PMESSAGEBOX_RESULT pResult,
    PXOVERLAPPED       pOverlapped
);

/* xam.xex XUI function pointer types */
typedef HRESULT (*PFN_XUI_ELEM_GET_ID)(HXUIOBJ hObj, LPCWSTR* pszId);
typedef HRESULT (*PFN_XUI_ELEM_GET_DESC_BY_ID)(HXUIOBJ hObj, LPCWSTR szId, HXUIOBJ* phDesc);
typedef HRESULT (*PFN_XUI_OBJ_GET_PROP_ID)(HXUIOBJ hObj, LPCWSTR szPropName, DWORD* pdwId);
typedef HRESULT (*PFN_XUI_OBJ_SET_PROP)(HXUIOBJ hObj, DWORD dwPropId, DWORD dwIndex, const BT_XUI_PROPVAL* pVal);
typedef HRESULT (*PFN_XUI_SCENE_CREATE)(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, HXUIOBJ* phScene);
typedef HRESULT (*PFN_XUI_SEND_MESSAGE)(HXUIOBJ hObj, BT_XUI_MSG* pMessage);

/* Dynamic xam.xex pointers */
static PFN_XAM_SHOW_MSGBOX_UI      g_fnShowMsgBox     = NULL;
static PFN_XUI_ELEM_GET_ID         g_fnXuiGetId       = NULL;
static PFN_XUI_ELEM_GET_DESC_BY_ID g_fnXuiGetDescById = NULL;
static PFN_XUI_OBJ_GET_PROP_ID     g_fnXuiGetPropId   = NULL;
static PFN_XUI_OBJ_SET_PROP        g_fnXuiSetProp     = NULL;
static PFN_XUI_SCENE_CREATE        g_fnXuiSceneCreate = NULL;
static PFN_XUI_SEND_MESSAGE        g_fnXuiSendMessage = NULL;

static BT_DETOUR     g_detourXuiSceneCreate;
static BT_DETOUR     g_detourXuiSendMessage;
static BOOL          g_xuiReady       = FALSE;
static HXUIOBJ       g_hBtnMCX        = NULL; /* Native 4th row (Windows Media Center) repurposed cleanly */
static volatile LONG g_pendingOpenUi  = 0;

/* Interactive Guide MessageBox Mixer state */
static BOOL              g_uiOpen          = FALSE;
static BOOL              g_uiReopenPending = FALSE;
static DWORD             g_uiReopenAtTick  = 0;
static BYTE              g_uiReopenRetries = 0;
static DWORD             g_uiFocusBtn      = 0;
static BYTE              g_uiPage          = 0; /* 0=Main, 1=Output Vol/Mute, 2=Mic Vol/Mute */
static BYTE              g_uiLang          = 0; /* 0=EN, 1=ES, 2=PT, 3=FR */
static MESSAGEBOX_RESULT g_uiResult;
static XOVERLAPPED       g_uiOv;
static WCHAR             g_uiBody[256];
static WCHAR             g_uiBtn0[48];
static WCHAR             g_uiBtn1[48];
static WCHAR             g_uiBtn2[48];

/* =========================================================================
 * Wide-string helpers (zero CRT dependency)
 * ========================================================================= */
static VOID ascii_to_wide(const char* src, WCHAR* dst, size_t maxChars) {
    size_t i = 0;
    if (dst == NULL || maxChars == 0u) return;
    if (src != NULL) {
        while (src[i] != '\0' && (i + 1u) < maxChars) {
            dst[i] = (WCHAR)(unsigned char)src[i];
            i++;
        }
    }
    dst[i] = 0;
}

static WCHAR w_tolower(WCHAR c) {
    if (c >= L'A' && c <= L'Z') return (WCHAR)(c + (L'a' - L'A'));
    return c;
}

static BOOL w_contains_ci(LPCWSTR haystack, LPCWSTR needle) {
    size_t i, j;
    if (haystack == NULL || needle == NULL || needle[0] == 0) return FALSE;
    for (i = 0; haystack[i] != 0; i++) {
        j = 0;
        while (needle[j] != 0 && haystack[i + j] != 0 &&
               w_tolower(haystack[i + j]) == w_tolower(needle[j])) {
            j++;
        }
        if (needle[j] == 0) return TRUE;
    }
    return FALSE;
}

static LPCWSTR guide_audio_btn_label(VOID) {
    static const LPCWSTR kBtnLabels[4] = {
        L"Audio Devices",
        L"Dispositivos de audio",
        L"Dispositivos de audio",
        L"Peripheriques audio"
    };
    return kBtnLabels[g_uiLang & 3u];
}

/* =========================================================================
 * Native 4th-row (btnMCX) replacement in GuideMain.xur Media Tab
 * Reuses hud.xex's native Windows Media Center button (ID "btnMCX", language-
 * independent) -> 100% exact layout, D-Pad focus, and stability in 4:3 & 16:9!
 * ========================================================================= */
static VOID apply_bt360_label_to_mcx(HXUIOBJ hBtn) {
    PFN_XUI_SEND_MESSAGE origSend = (PFN_XUI_SEND_MESSAGE)(uintptr_t)g_detourXuiSendMessage.trampoline;
    LPCWSTR label = guide_audio_btn_label();
    DWORD propId = 0;

    if (hBtn == NULL || !g_xuiReady) return;

    /* 1. Standard XUI Text property */
    if (SUCCEEDED(g_fnXuiGetPropId(hBtn, L"Text", &propId))) {
        BT_XUI_PROPVAL pv;
        memset(&pv, 0, sizeof(pv));
        pv.type    = BT_XUI_EPT_STRING;
        pv.u.szVal = label;
        g_fnXuiSetProp(hBtn, propId, 0u, &pv);
    }

    /* 2. Exact XuiControlSetText (XM_SET_SOURCE_TEXT) via trampoline */
    if (origSend != NULL) {
        BT_XUI_MSG msg;
        BT_XUI_SOURCE_TEXT st;
        memset(&msg, 0, sizeof(msg));
        memset(&st, 0, sizeof(st));
        msg.cbSize            = sizeof(msg);
        msg.dwMessage         = BT_XM_SET_SOURCE_TEXT;
        msg.cbData            = sizeof(st);
        msg.pvData            = &st;
        st.szText             = label;
        st.fPointSizeOverride = -1.0f;
        origSend(hBtn, &msg);
    }
}

static BOOL w_equals_ci(LPCWSTR a, LPCWSTR b) {
    size_t i = 0;
    if (a == NULL || b == NULL) return FALSE;
    while (a[i] != 0 && b[i] != 0) {
        if (w_tolower(a[i]) != w_tolower(b[i])) return FALSE;
        i++;
    }
    return (a[i] == 0 && b[i] == 0) ? TRUE : FALSE;
}

static BOOL is_btn_mcx(HXUIOBJ hObj) {
    LPCWSTR id = NULL;
    if (hObj == NULL) return FALSE;
    if (hObj == g_hBtnMCX) return TRUE;
    if (g_xuiReady && g_fnXuiGetId != NULL &&
        SUCCEEDED(g_fnXuiGetId(hObj, &id)) && id != NULL &&
        w_equals_ci(id, L"btnMCX")) {
        g_hBtnMCX = hObj;
        return TRUE;
    }
    return FALSE;
}

static HRESULT Hook_XuiSendMessage(HXUIOBJ hObj, BT_XUI_MSG* pMessage) {
    PFN_XUI_SEND_MESSAGE orig = (PFN_XUI_SEND_MESSAGE)(uintptr_t)g_detourXuiSendMessage.trampoline;

    if (pMessage != NULL) {
        /* Intercept A-button press notification from btnMCX before hud.xex launches Windows Media Center */
        if (pMessage->dwMessage == BT_XM_NOTIFY && pMessage->pvData != NULL) {
            BT_XUI_NOTIFY* pNotify = (BT_XUI_NOTIFY*)pMessage->pvData;
            if (pNotify->dwNotify == BT_XN_PRESS && is_btn_mcx(pNotify->hObjSource)) {
                pMessage->bHandled = TRUE;
                InterlockedExchange(&g_pendingOpenUi, 1);
                return S_OK;
            }
        } else if (pMessage->dwMessage == BT_XM_PRESS && is_btn_mcx(hObj)) {
            pMessage->bHandled = TRUE;
            InterlockedExchange(&g_pendingOpenUi, 1);
            return S_OK;
        } else if (pMessage->dwMessage == BT_XM_SET_SOURCE_TEXT && pMessage->pvData != NULL && is_btn_mcx(hObj)) {
            /* Keep our localized "Audio Devices" / "Dispositivos de audio" label if hud.xex refreshes text */
            BT_XUI_SOURCE_TEXT* pSt = (BT_XUI_SOURCE_TEXT*)pMessage->pvData;
            pSt->szText = guide_audio_btn_label();
        }
    }

    return (orig != NULL) ? orig(hObj, pMessage) : E_FAIL;
}

static HRESULT Hook_XuiSceneCreate(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, HXUIOBJ* phScene) {
    PFN_XUI_SCENE_CREATE orig = (PFN_XUI_SCENE_CREATE)(uintptr_t)g_detourXuiSceneCreate.trampoline;
    HRESULT hr = (orig != NULL) ? orig(szBasePath, szScenePath, pvInitData, phScene) : E_FAIL;

    if (SUCCEEDED(hr) && phScene != NULL && *phScene != NULL && szScenePath != NULL && g_xuiReady) {
        if (w_contains_ci(szScenePath, L"GuideMain") ||
            w_contains_ci(szScenePath, L"GuideMedia")) {
            HXUIOBJ hBtnMcx = NULL;
            if (SUCCEEDED(g_fnXuiGetDescById(*phScene, L"btnMCX", &hBtnMcx)) && hBtnMcx != NULL) {
                g_hBtnMCX = hBtnMcx;
                apply_bt360_label_to_mcx(hBtnMcx);
                BtLog_Printf("GUIDE XUI: boton nativo btnMCX reemplazado -> 'Dispositivos de audio' (hObj=%p).", hBtnMcx);
            }
        }
    }
    return hr;
}

/* =========================================================================
 * Native Guide Interactive Mixer (XamShowMessageBoxUI ord 714)
 * Accessible both from Guide Media -> "Audio Devices" AND via LB+RB+Y.
 * ========================================================================= */
static VOID load_lang_cfg_passive(VOID) {
    ANSI_STRING as;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE hFile = NULL;
    BYTE b = 0;

    RtlInitAnsiString(&as, "\\Device\\Harddisk0\\Partition1\\bt360_lang.cfg");
    oa.RootDirectory = NULL;
    oa.ObjectName    = &as;
    oa.Attributes    = OBJ_CASE_INSENSITIVE;

    if (NT_SUCCESS(NtCreateFile(&hFile, 0x80100000u, &oa, &iosb, NULL, 0u, 3u, FILE_OPEN,
                                FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE)) && hFile != NULL) {
        if (NT_SUCCESS(NtReadFile(hFile, NULL, NULL, NULL, &iosb, &b, 1u, NULL)) && b < 4u) {
            g_uiLang = b;
        }
        NtClose(hFile);
    }
}

static const char* mode_label(uint8_t m) {
    static const char* const names[4][4] = {
        { "AUTO", "BLUETOOTH", "USB AUDIO", "OFF" },
        { "AUTO", "BLUETOOTH", "AUDIO USB", "APAGADO" },
        { "AUTO", "BLUETOOTH", "AUDIO USB", "DESLIGADO" },
        { "AUTO", "BLUETOOTH", "AUDIO USB", "DESACTIVE" }
    };
    return names[g_uiLang & 3u][m & 3u];
}

static VOID append_vol_bar_wide(WCHAR* dst, size_t maxChars, DWORD pct) {
    size_t len = 0;
    DWORD filled, i;
    if (dst == NULL || maxChars == 0u) return;
    while (len < maxChars && dst[len] != 0) len++;
    if (len + 16u >= maxChars) return;
    if (pct > 100u) pct = 100u;
    filled = (pct + 5u) / 10u;
    dst[len++] = L'\n';
    dst[len++] = L'[';
    for (i = 0; i < 10u; i++) {
        dst[len++] = (i < filled) ? (WCHAR)0x2588u : (WCHAR)0x2591u;
    }
    dst[len++] = L']';
    dst[len]   = 0;
}

static VOID schedule_reopen(DWORD delayMs) {
    g_uiReopenPending = TRUE;
    g_uiReopenAtTick  = GetTickCount() + delayMs;
    g_uiReopenRetries = 6u;
}

static BOOL show_current_page(VOID) {
    BT360_IPC_AUDIO_STATUS     ast;
    BT360_IPC_USB_AUDIO_STATUS ust;
    char bodyA[256];
    const WCHAR* btns[3];
    LPCWSTR title;
    DWORD st;

    static const WCHAR* const kTitles[4] = {
        L"BT360 Audio & Mic Control",
        L"BT360 Dispositivos de Audio y Mic",
        L"BT360 Dispositivos de Audio e Mic",
        L"BT360 Peripheriques Audio & Micro"
    };

    if (g_fnShowMsgBox == NULL) {
        g_uiOpen = FALSE;
        return FALSE;
    }

    BtAudio_GetStatus(&ast);
    BtUsbAudio_GetStatus(&ust);

    {
        const char* btStr  = (ast.state == BT360_AUDIO_STATE_STREAMING) ? ast.deviceName : "--";
        const char* usbStr = ust.attached ? ust.deviceName : "--";
        const char* outM   = ast.muted ? "MUTE" : "ON";
        const char* micS   = BtUsbAudio_HasMic() ? (BtUsbAudio_GetMicMuted() ? "MUTE" : "ON") : "--";
        DWORD micVol       = BtUsbAudio_GetMicVolume();

        if (g_uiPage == 1u) {
            if (g_uiLang == 1u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "Volumen Salida: %u%% (%s)\nSalida: %s",
                            (unsigned)ast.volume, outM, mode_label(ust.outputMode));
            } else if (g_uiLang == 2u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "Volume Saida: %u%% (%s)\nSaida: %s",
                            (unsigned)ast.volume, outM, mode_label(ust.outputMode));
            } else if (g_uiLang == 3u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "Volume Sortie: %u%% (%s)\nSortie: %s",
                            (unsigned)ast.volume, outM, mode_label(ust.outputMode));
            } else {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "Output Volume: %u%% (%s)\nOutput: %s",
                            (unsigned)ast.volume, outM, mode_label(ust.outputMode));
            }
        } else if (g_uiPage == 2u) {
            if (g_uiLang == 1u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "Microfono USB: %lu%% (%s)\nDispositivo: %.22s",
                            (unsigned long)micVol, micS, usbStr);
            } else if (g_uiLang == 2u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "Microfone USB: %lu%% (%s)\nDispositivo: %.22s",
                            (unsigned long)micVol, micS, usbStr);
            } else if (g_uiLang == 3u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "Micro USB: %lu%% (%s)\nAppareil: %.22s",
                            (unsigned long)micVol, micS, usbStr);
            } else {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u, "USB Microphone: %lu%% (%s)\nDevice: %.22s",
                            (unsigned long)micVol, micS, usbStr);
            }
        } else {
            if (g_uiLang == 1u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u,
                            "Salida: %s\nBT: %.22s | USB: %.22s\nVolumen Salida: %u%% (%s)\nMicrofono USB: %lu%% (%s)",
                            mode_label(ust.outputMode), btStr, usbStr,
                            (unsigned)ast.volume, outM, (unsigned long)micVol, micS);
            } else if (g_uiLang == 2u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u,
                            "Saida: %s\nBT: %.22s | USB: %.22s\nVolume Saida: %u%% (%s)\nMicrofone USB: %lu%% (%s)",
                            mode_label(ust.outputMode), btStr, usbStr,
                            (unsigned)ast.volume, outM, (unsigned long)micVol, micS);
            } else if (g_uiLang == 3u) {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u,
                            "Sortie: %s\nBT: %.22s | USB: %.22s\nVolume Sortie: %u%% (%s)\nMicro USB: %lu%% (%s)",
                            mode_label(ust.outputMode), btStr, usbStr,
                            (unsigned)ast.volume, outM, (unsigned long)micVol, micS);
            } else {
                RtlSnprintf(bodyA, sizeof(bodyA) - 1u,
                            "Output: %s\nBT: %.22s | USB: %.22s\nOutput Volume: %u%% (%s)\nUSB Mic: %lu%% (%s)",
                            mode_label(ust.outputMode), btStr, usbStr,
                            (unsigned)ast.volume, outM, (unsigned long)micVol, micS);
            }
        }
        bodyA[sizeof(bodyA) - 1u] = '\0';
        ascii_to_wide(bodyA, g_uiBody, 256u);
        if (g_uiPage == 1u) {
            append_vol_bar_wide(g_uiBody, 256u, ast.muted ? 0u : (DWORD)ast.volume);
        } else if (g_uiPage == 2u) {
            append_vol_bar_wide(g_uiBody, 256u, BtUsbAudio_GetMicMuted() ? 0u : micVol);
        }
    }

    if (g_uiPage == 0u) {
        if (g_uiLang == 1u) {
            ascii_to_wide("Cambiar Salida (Auto/BT/USB)", g_uiBtn0, 48u);
            ascii_to_wide("Volumen / Silenciar Salida",   g_uiBtn1, 48u);
            ascii_to_wide("Volumen / Silenciar Microfono",g_uiBtn2, 48u);
        } else if (g_uiLang == 2u) {
            ascii_to_wide("Trocar Saida (Auto/BT/USB)",   g_uiBtn0, 48u);
            ascii_to_wide("Volume / Mudo Saida",          g_uiBtn1, 48u);
            ascii_to_wide("Volume / Mudo Microfone",      g_uiBtn2, 48u);
        } else if (g_uiLang == 3u) {
            ascii_to_wide("Sortie (Auto/BT/USB)",         g_uiBtn0, 48u);
            ascii_to_wide("Volume / Muet Sortie",         g_uiBtn1, 48u);
            ascii_to_wide("Volume / Muet Micro",          g_uiBtn2, 48u);
        } else {
            ascii_to_wide("Switch Output (Auto/BT/USB)",  g_uiBtn0, 48u);
            ascii_to_wide("Output Volume / Mute",         g_uiBtn1, 48u);
            ascii_to_wide("Microphone Volume / Mute",     g_uiBtn2, 48u);
        }
    } else if (g_uiPage == 1u) {
        if (g_uiLang == 1u) {
            ascii_to_wide("Subir Volumen (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Bajar Volumen (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(ast.muted ? "Activar Salida" : "Silenciar Salida", g_uiBtn2, 48u);
        } else if (g_uiLang == 2u) {
            ascii_to_wide("Aumentar Volume (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Diminuir Volume (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(ast.muted ? "Ativar Saida" : "Silenciar Saida", g_uiBtn2, 48u);
        } else if (g_uiLang == 3u) {
            ascii_to_wide("Monter Volume (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Baisser Volume (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(ast.muted ? "Activer le Son" : "Couper le Son", g_uiBtn2, 48u);
        } else {
            ascii_to_wide("Volume Up (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Volume Down (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(ast.muted ? "Unmute Output" : "Mute Output", g_uiBtn2, 48u);
        }
    } else {
        BOOL mm = BtUsbAudio_GetMicMuted();
        if (g_uiLang == 1u) {
            ascii_to_wide("Subir Microfono (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Bajar Microfono (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(mm ? "Activar Microfono" : "Silenciar Microfono", g_uiBtn2, 48u);
        } else if (g_uiLang == 2u) {
            ascii_to_wide("Aumentar Microfone (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Diminuir Microfone (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(mm ? "Ativar Microfone" : "Silenciar Microfone", g_uiBtn2, 48u);
        } else if (g_uiLang == 3u) {
            ascii_to_wide("Monter Micro (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Baisser Micro (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(mm ? "Activer Micro" : "Couper Micro", g_uiBtn2, 48u);
        } else {
            ascii_to_wide("Mic Up (+10%)", g_uiBtn0, 48u);
            ascii_to_wide("Mic Down (-10%)", g_uiBtn1, 48u);
            ascii_to_wide(mm ? "Unmute Mic" : "Mute Mic", g_uiBtn2, 48u);
        }
    }

    btns[0] = g_uiBtn0;
    btns[1] = g_uiBtn1;
    btns[2] = g_uiBtn2;
    title   = kTitles[g_uiLang & 3u];

    memset(&g_uiResult, 0, sizeof(g_uiResult));
    memset(&g_uiOv, 0, sizeof(g_uiOv));
    st = g_fnShowMsgBox(0u, title, g_uiBody, 3u, btns, (g_uiFocusBtn < 3u) ? g_uiFocusBtn : 0u,
                        0u, &g_uiResult, &g_uiOv);
    if (st != ERROR_IO_PENDING && st != ERROR_SUCCESS) {
        g_uiOpen = FALSE;
        return FALSE;
    }
    g_uiOpen = TRUE;
    return TRUE;
}

VOID BtGuideUi_Init(VOID) {
    HANDLE hXam = NULL;

    g_fnShowMsgBox = NULL;
    g_xuiReady     = FALSE;
    g_hBtnMCX      = NULL;
    g_uiOpen       = FALSE;
    g_uiPage       = 0;
    memset(&g_detourXuiSceneCreate, 0, sizeof(g_detourXuiSceneCreate));
    memset(&g_detourXuiSendMessage, 0, sizeof(g_detourXuiSendMessage));

    load_lang_cfg_passive();

    if (NT_SUCCESS(XexGetModuleHandle("xam.xex", &hXam)) && hXam != NULL) {
        XexGetProcedureAddress(hXam, 714u,  (PVOID*)&g_fnShowMsgBox);
        XexGetProcedureAddress(hXam, 814u,  (PVOID*)&g_fnXuiGetId);
        XexGetProcedureAddress(hXam, 840u,  (PVOID*)&g_fnXuiGetPropId);
        XexGetProcedureAddress(hXam, 855u,  (PVOID*)&g_fnXuiSceneCreate);
        XexGetProcedureAddress(hXam, 863u,  (PVOID*)&g_fnXuiSendMessage);
        XexGetProcedureAddress(hXam, 892u,  (PVOID*)&g_fnXuiSetProp);
        XexGetProcedureAddress(hXam, 2111u, (PVOID*)&g_fnXuiGetDescById);
    }

    if (g_fnXuiGetId       != NULL && g_fnXuiGetPropId   != NULL &&
        g_fnXuiSceneCreate != NULL && g_fnXuiSendMessage != NULL &&
        g_fnXuiSetProp     != NULL && g_fnXuiGetDescById != NULL) {
        g_xuiReady = TRUE;
        if (BtDetour_Install(&g_detourXuiSendMessage,
                             (void*)(uintptr_t)g_fnXuiSendMessage,
                             (void*)(uintptr_t)Hook_XuiSendMessage) &&
            BtDetour_Install(&g_detourXuiSceneCreate,
                             (void*)(uintptr_t)g_fnXuiSceneCreate,
                             (void*)(uintptr_t)Hook_XuiSceneCreate)) {
            BtLog_Printf("GUIDE UI: hooks XuiSceneCreate(855)+XuiSendMessage(863) instalados (btnMCX -> Audio Devices).");
            return;
        }
    }

    BtLog_Printf("GUIDE UI: XamShowMessageBoxUI(714)=%p listo (atajo LB+RB+Y; XUI=%d).",
                 g_fnShowMsgBox, g_xuiReady ? 1 : 0);
}

VOID BtGuideUi_Open(VOID) {
    if (g_fnShowMsgBox == NULL) return;
    if (g_uiOpen && !XHasOverlappedIoCompleted(&g_uiOv)) return;
    g_uiOpen          = FALSE;
    g_uiReopenPending = FALSE;
    load_lang_cfg_passive();
    g_uiPage          = 0u;
    g_uiFocusBtn      = 0u;
    if (!show_current_page()) {
        schedule_reopen(250u);
    }
}

VOID BtGuideUi_TickPassive(VOID) {
    DWORD res;

    if (InterlockedExchange(&g_pendingOpenUi, 0) != 0) {
        BtGuideUi_Open();
    }

    /* Non-blocking safe delay & retry between consecutive XamShowMessageBoxUI dialogs */
    if (!g_uiOpen && g_uiReopenPending) {
        if ((int32_t)(GetTickCount() - g_uiReopenAtTick) >= 0) {
            if (show_current_page()) {
                g_uiReopenPending = FALSE;
                g_uiReopenRetries = 0u;
            } else if (g_uiReopenRetries > 0u) {
                g_uiReopenRetries--;
                g_uiReopenAtTick = GetTickCount() + 160u;
            } else {
                g_uiReopenPending = FALSE;
            }
        }
        return;
    }

    if (!g_uiOpen) return;
    if (!XHasOverlappedIoCompleted(&g_uiOv)) return;

    res = XGetOverlappedResult(&g_uiOv, NULL, FALSE);
    g_uiOpen = FALSE;
    if (res != ERROR_SUCCESS) {
        /* User pressed B: return to main Audio & Mic menu from submenus */
        if (g_uiPage != 0u) {
            g_uiFocusBtn = (g_uiPage == 1u) ? 1u : 2u;
            g_uiPage     = 0u;
            schedule_reopen(260u);
        }
        return;
    }

    if (g_uiPage == 0u) {
        if (g_uiResult.dwButtonPressed == 0u) {
            DWORD nextMode = ((DWORD)BtUsbAudio_GetOutputMode() + 1u) & 3u;
            BtUsbAudio_SetOutputMode(nextMode);
            g_uiFocusBtn = 0u;
            schedule_reopen(260u);
        } else if (g_uiResult.dwButtonPressed == 1u) {
            g_uiPage     = 1u;
            g_uiFocusBtn = 0u;
            schedule_reopen(260u);
        } else if (g_uiResult.dwButtonPressed == 2u) {
            g_uiPage     = 2u;
            g_uiFocusBtn = 0u;
            schedule_reopen(260u);
        }
    } else if (g_uiPage == 1u) {
        BT360_IPC_AUDIO_STATUS ast;
        BtAudio_GetStatus(&ast);
        g_uiFocusBtn = g_uiResult.dwButtonPressed;
        if (g_uiResult.dwButtonPressed == 0u) {
            DWORD nv = (ast.volume <= 90u) ? ((DWORD)ast.volume + 10u) : 100u;
            BtAudio_SetVolume(nv);
        } else if (g_uiResult.dwButtonPressed == 1u) {
            DWORD nv = (ast.volume >= 10u) ? ((DWORD)ast.volume - 10u) : 0u;
            BtAudio_SetVolume(nv);
        } else if (g_uiResult.dwButtonPressed == 2u) {
            BtAudio_SetMute(ast.muted ? FALSE : TRUE);
        }
        schedule_reopen(260u);
    } else if (g_uiPage == 2u) {
        DWORD mv = BtUsbAudio_GetMicVolume();
        g_uiFocusBtn = g_uiResult.dwButtonPressed;
        if (g_uiResult.dwButtonPressed == 0u) {
            BtUsbAudio_SetMicVolume((mv <= 90u) ? (mv + 10u) : 100u);
        } else if (g_uiResult.dwButtonPressed == 1u) {
            BtUsbAudio_SetMicVolume((mv >= 10u) ? (mv - 10u) : 0u);
        } else if (g_uiResult.dwButtonPressed == 2u) {
            BtUsbAudio_SetMicMute(BtUsbAudio_GetMicMuted() ? FALSE : TRUE);
        }
        schedule_reopen(260u);
    }
}
