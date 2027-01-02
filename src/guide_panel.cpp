// SPDX-License-Identifier: GPL-3.0-or-later
#include "guide_panel.h"
#include "guide_tabs.h"
#include "anylink_time.h"
#include "anylink_ipc.h"
#include "config_store.h"
#include "health.h"
#include "logger.h"
#include "xbox_hooks.h"
#include "xinput_virtual.h"
#include "guide_open_policy.h"
#include "guide_hook_policy.h"
#include "lang.h"
#include "utf8_wide.h"

#include <stdio.h>
#include <string.h>

volatile long g_inAnyLinkUi = 0;

#ifdef _XBOX

#include <xtl.h>
#include "ampjack/xbox360/hud_360.h"
#include "ampjack/xbox360/hud_visibility_policy.h"
#pragma optimize("s", on) // interfaz: que ocupe poco

extern "C" {
    DWORD __stdcall KeGetCurrentProcessType(VOID);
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

// ---------------------------------------------------------------------------
// XUI / XAM minimos (solo lo necesario para renombrar la pestana Multimedia).
// ---------------------------------------------------------------------------
static const DWORD XUI_XM_NOTIFY          = 14;
static const DWORD XUI_XM_SET_SHOWSTATE   = 18;
static const DWORD XUI_XM_KEYDOWN         = 36;
static const DWORD XUI_XN_PRESS           = 1;
static const DWORD XUI_XN_SELCHANGED      = 4;
static const DWORD XUI_XM_GET_CURSEL      = 2007;
static const DWORD XUI_XM_GET_SOURCE_TEXT = 2015;
static const DWORD XUI_XM_SET_SOURCE_TEXT = 2016;
static const DWORD XUI_XM_PRESS           = 2021;
static const DWORD XUI_XM_ENTER_TAB       = 2032;

struct XUIMessageInput_Min {
    DWORD dwKeyCode;
    WCHAR wch;
    DWORD dwFlags;
    BYTE  UserIndex;
};

struct XUIMessage_Min {
    DWORD  cbSize;
    DWORD  dwMessage;
    BOOL   bHandled;
    size_t cbData;
    void*  pvData;
};

struct XUINotify_Min {
    DWORD  dwNotify;
    void*  hObjSource;
    size_t cbData;
    void*  pvData;
};

struct XUINotifySelChanged_Min {
    int iItem;
    int iOldItem;
};

struct XUIMessageGetCurSel_Min {
    int   iItem;
    void* hItem;
};

struct XUIMessageShowstate_Min {
    BOOL bShow;
};

struct XUIMessageSourceText_Min {
    int     iItem;
    int     iData;
    BOOL    bItemData;
    LPCWSTR szText;
    float   fPointSizeOverride;
    BOOL    bDisplay;
};

typedef DWORD (*XamShowMessageBoxUI_t)(
    DWORD dwUserIndex, LPCWSTR wszTitle, LPCWSTR wszText, DWORD cButtons,
    LPCWSTR* pwszButtons, DWORD dwFocusButton, DWORD dwFlags,
    MESSAGEBOX_RESULT* pResult, XOVERLAPPED* pOverlapped);
typedef HRESULT (*XuiTextElementSetText_t)(void* hObj, LPCWSTR szText);
typedef LPCWSTR (*XuiTextElementGetText_t)(void* hObj);
typedef HRESULT (*XuiElementGetId_t)(void* hObj, LPCWSTR* ppszId);
typedef HRESULT (*XuiElementGetFirstChild_t)(void* hObj, void** phFirstChild);
typedef HRESULT (*XuiElementGetNext_t)(void* hObj, void** phNext);
typedef HRESULT (*XuiElementGetParent_t)(void* hObj, void** phParent);
typedef HRESULT (*XuiSendMessage_t)(void* hObj, XUIMessage_Min* pMessage);
typedef HRESULT (*XuiSceneCreate_t)(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, void** phScene);
typedef HRESULT (*XuiSceneNavigateFirst_t)(void* hParent, void* hFirst, BYTE userIndex);
typedef HRESULT (*XuiSceneNavigateForward_t)(void* hCur, BOOL bStayVisible, void* hFwd, BYTE userIndex);
typedef LONG    (*XamLoaderLaunchTitleEx_t)(LPCSTR szLaunchPath, LPCSTR szMountPath, LPCSTR szCmdLine, DWORD dwFlags);
typedef DWORD   (*XamShowMessageBoxUIEx_t)(HANDLE hOuter, LPCWSTR wszTitle, LPCWSTR wszText,
                                           DWORD cButtons, LPCWSTR* pwszButtons,
                                           DWORD dwFocusButton, void* resFun, DWORD dwFlags);
typedef DWORD   (*XamHudGetUserIndex_t)(void);

// Etiqueta visible en la pestana Multimedia de la Guia Xbox.
static const wchar_t* const kReplacedLabel = L"AnyLink 360";

// ---------------------------------------------------------------------------
// Estado de hooks. La IAT de hud.xex solo puede enganchar 714/745 (ver
// guide_hook_policy.h); el renombrado usa un trampolin aparte sobre xam@855.
// ---------------------------------------------------------------------------
enum HookIdx {
    H_SCENE_CREATE = 0,
    H_SCENE_NAV_FIRST,
    H_SCENE_NAV_FWD,
    H_XUI_SET_TEXT,
    H_XUI_SEND_MSG,
    H_XUI_BUBBLE,
    H_MSGBOX,
    H_MSGBOX_XUI,
    H_LAUNCH_TITLE_EX,
    H_COUNT
};

static IatHookRecord g_hooks[H_COUNT];
static u32            g_origAddr[H_COUNT];
// Otro plugin engancho encima del nuestro: no se reinstala (haria un bucle) y su cadena
// sigue necesitando g_origAddr.
static bool           g_stranded[H_COUNT];
static bool           g_hooksInstalled = false;
static bool           g_lastInstallFailedLogged = false;
static bool           g_iatHooksLogged = false;
static DWORD          g_lastInstallTryMs = 0u;
static bool           g_sceneTrampolineTried = false;
static TrampolineHookRecord g_sceneCreateTrampoline;
static bool           g_launchTrampolineTried = false;
static TrampolineHookRecord g_launchTitleTrampoline;

// Stub ejecutable .text de 32 words. InstallChainedTrampoline construye aqui el
// trampolin a xam.xex@855; primer opcode unico para evitar ICF.
static __declspec(naked) void Stub_GuideXuiSceneCreate() {
    __emit(0x60000051); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

// #66: stub de entrada del detour 855. El XDK no trae <intrin.h>, asi que LR se
// copia a r7 (5.o parametro) antes de saltar a Hook_XuiSceneCreate. Se genera en
// BuildSceneCreateEntry; primer opcode distinto de los otros stubs (ICF).
static __declspec(naked) void Stub_GuideSceneCreateEntry() {
    __emit(0x60000053); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

// mflr r7; lis r12,hi; ori r12,r12,lo; mtctr r12; bctr. No toca r3-r6 ni LR.
// Devuelve false si no se pudo escribir o verificar: entonces no se instala el
// trampolin de 855 (fail-closed) y la Guide sigue por 714/745.
static bool BuildSceneCreateEntry(u32 hookAddress) {
    u32* code = reinterpret_cast<u32*>(Stub_GuideSceneCreateEntry);
    if (hookAddress == 0u || !IsMemoryAddressValid(code) || !IsMemoryAddressValid(code + 4)) {
        return false;
    }
    __try {
        code[0] = 0x7CE802A6u;
        code[1] = 0x3D800000u | (hookAddress >> 16);
        code[2] = 0x618C0000u | (hookAddress & 0xFFFFu);
        code[3] = 0x7D8903A6u;
        code[4] = 0x4E800420u;
        FlushPowerPCCache(code, 5u * sizeof(u32));
        return code[0] == 0x7CE802A6u && code[4] == 0x4E800420u &&
               ((code[1] & 0xFFFFu) << 16 | (code[2] & 0xFFFFu)) == hookAddress;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[GUIDE] Excepcion al generar el stub de entrada de 855: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
}

// #62: red de seguridad para XeUnShackle/XB Guard: si el clic de WMC no pasa
// por la IAT 745/714, interceptar el lanzamiento real del titulo por xam@421.
// Primer opcode distinto del stub 855 para evitar ICF.
static __declspec(naked) void Stub_GuideLaunchTitleEx() {
    __emit(0x60000052); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

// Estado UI / control.
static XamShowMessageBoxUI_t g_pMsgBox = NULL;
static volatile LONG g_enabled = 0;
static volatile LONG g_inited = 0;
static volatile LONG g_shuttingDown = 0;
static volatile LONG g_openRequest = 0;
static volatile LONG g_workerRunning = 0;
static HANDLE        g_thread = NULL;
static DWORD         g_cooldownUntilMs = 0u;
static volatile LONG g_lastWmcInterceptMs = 0;
static volatile LONG g_lastOpenTriggerMs = 0;
static volatile LONG g_openStartMs = 0;
static volatile LONG g_panelOpened = 0;
static int           g_panelDevIndex = 0;
static volatile LONG g_guideLaunchAtMs = 0;
static volatile LONG g_guideHiddenAtMs = 0;
static volatile LONG g_guideReopenedAtMs = 0;
static volatile LONG g_guideSceneVisible = -1; // -1 desconocido, 0 oculta, 1 visible
static volatile LONG g_openRequireLaunch = 0;
static volatile LONG g_openUser = 0xFF;
static volatile LONG g_openViaId = 0;

enum GuideViaId {
    GUIDE_VIA_NONE = 0,
    GUIDE_VIA_745,
    GUIDE_VIA_714,
    GUIDE_VIA_421,
    GUIDE_VIA_863,
    GUIDE_VIA_802,
    GUIDE_VIA_OTHER
};

// Estado de renombrado XUI.
static volatile bool g_inTreeWalk = false;
static bool          g_loggedTextDetour = false;
static bool          g_loggedTreeRename = false;
static bool          g_loggedClickIntercept = false;
static void*         g_wmcElementObj = NULL;
static void*         g_wmcParentObj = NULL;
static void*         g_wmcGrandParentObj = NULL;
static void*         g_wmcListObj = NULL;
static int           g_wmcItemIndex = -1;
static int           g_wmcCurrentSel = -1;

enum TabPanelResult { TABS_UNAVAILABLE = 0, TABS_CLOSED, TABS_OPEN_MANAGER };

// Abre el panel de pestanas (guide_tabs.cpp) en la ultima pestana, o en tab si no es -1. Se
// dibuja con el HUD de siempre; si no se confirma que se ve, los dialogos clasicos.
static TabPanelResult RunTabPanel(int tab) {
    if (!hud_is_ready()) {
        struct hud_diag hd;
        memset(&hd, 0, sizeof(hd));
        hud_get_diag(&hd);
        LogInfo("[GUIDE] Overlay HUD verde Xbox no listo; usando los dialogos clasicos "
                "(inited=%u mem=%u stage=%u hooked=%u sig_ok=%u draws=%u vis=%u ens=%u src=%u).",
                static_cast<unsigned>(hd.inited), static_cast<unsigned>(hd.mem),
                static_cast<unsigned>(hd.stage), static_cast<unsigned>(hd.hooked),
                static_cast<unsigned>(hd.sig_ok), static_cast<unsigned>(hd.draws),
                static_cast<unsigned>(hd.vis_draws), static_cast<unsigned>(hd.ens_draws),
                static_cast<unsigned>(hd.src_control));
        return TABS_UNAVAILABLE;
    }

    // Dejar ~160 ms para que el dialogo de la Guia se cierre antes de dibujar.
    Sleep(160);
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
        return TABS_CLOSED;
    }

    struct hud_diag diagBefore;
    memset(&diagBefore, 0, sizeof(diagBefore));
    hud_get_diag(&diagBefore);

    GuideTabs tabs;
    struct hud_state shown, next;
    tabs.Open(AnyLink_NowMs(), tab);
    tabs.Compose(&shown);
    Xv_SetOverlayInputCapture(true);
    hud_publish_overlay(&shown);
    LogInfo("[GUIDE] Panel de pestanas abierto (pestana=%u, fila=%u, dispositivos=%d, draws=%u, "
            "vis=%u, ens=%u, scan=%u/%u, src=%u).",
            static_cast<unsigned>(shown.al.tab), static_cast<unsigned>(shown.al.sel), tabs.devCount,
            static_cast<unsigned>(diagBefore.draws),
            static_cast<unsigned>(diagBefore.vis_draws), static_cast<unsigned>(diagBefore.ens_draws),
            static_cast<unsigned>(diagBefore.scan_agree), static_cast<unsigned>(diagBefore.scan_differ),
            static_cast<unsigned>(diagBefore.src_control));

    // No confiar en que "draws" signifique visible: verificar que el HUD haya
    // pintado o reconocido la superficie de scan-out. Si no lo confirma, los
    // dialogos nativos mantienen las mismas opciones.
    Sleep(280);
    struct hud_diag diagProbe;
    memset(&diagProbe, 0, sizeof(diagProbe));
    hud_get_diag(&diagProbe);
    if (!HudVisibilityPolicy_Confirmed(
            diagBefore.pres_yes, diagBefore.pres_no, diagBefore.ens_draws, diagBefore.scan_agree,
            diagProbe.pres_yes, diagProbe.pres_no, diagProbe.ens_draws, diagProbe.scan_agree)) {
        LogInfo("[GUIDE] Panel de pestanas no confirmado en scan-out (vis=%u->%u, ens=%u->%u, "
                "pres=%u/%u, scan=%u/%u, skips=%u, spitch=%u); usando los dialogos clasicos.",
                static_cast<unsigned>(diagBefore.vis_draws), static_cast<unsigned>(diagProbe.vis_draws),
                static_cast<unsigned>(diagBefore.ens_draws), static_cast<unsigned>(diagProbe.ens_draws),
                static_cast<unsigned>(diagProbe.pres_yes), static_cast<unsigned>(diagProbe.pres_no),
                static_cast<unsigned>(diagProbe.scan_agree), static_cast<unsigned>(diagProbe.scan_differ),
                static_cast<unsigned>(diagProbe.ens_skips), static_cast<unsigned>(diagProbe.scan_pitch));
        hud_publish_overlay(NULL);
        Xv_SetOverlayInputCapture(false);
        return TABS_UNAVAILABLE;
    }
    LogInfo("[GUIDE] Panel de pestanas confirmado visible (vis=%u, ens=%u, pres=%u/%u, scan=%u/%u).",
            static_cast<unsigned>(diagProbe.vis_draws), static_cast<unsigned>(diagProbe.ens_draws),
            static_cast<unsigned>(diagProbe.pres_yes), static_cast<unsigned>(diagProbe.pres_no),
            static_cast<unsigned>(diagProbe.scan_agree), static_cast<unsigned>(diagProbe.scan_differ));

    GpResult result = GP_STAY;
    __try {
        while (result == GP_STAY &&
               InterlockedCompareExchange(&g_enabled, 0, 0) != 0 &&
               InterlockedCompareExchange(&g_shuttingDown, 0, 0) == 0) {
            u16 btns = 0u;
            short lx = 0;
            Xv_PollOverlayInput(btns, lx);
            result = tabs.Frame(btns, lx, AnyLink_NowMs());
            tabs.Compose(&next);
            if (memcmp(&next, &shown, sizeof(shown)) != 0) {
                shown = next;
                hud_publish_overlay(&shown);
            }
            Sleep(16);
        }
    } __finally {
        hud_publish_overlay(NULL);
        Xv_SetOverlayInputCapture(false);
        tabs.Close();
    }

    struct hud_diag diagAfter;
    memset(&diagAfter, 0, sizeof(diagAfter));
    hud_get_diag(&diagAfter);
    LogInfo("[GUIDE] Panel de pestanas cerrado (pestana=%u, manager=%d, draws=%u->%u, vis=%u->%u, "
            "ens=%u->%u, src=%u).",
            static_cast<unsigned>(shown.al.tab), result == GP_MANAGER ? 1 : 0,
            static_cast<unsigned>(diagBefore.draws), static_cast<unsigned>(diagAfter.draws),
            static_cast<unsigned>(diagBefore.vis_draws), static_cast<unsigned>(diagAfter.vis_draws),
            static_cast<unsigned>(diagBefore.ens_draws), static_cast<unsigned>(diagAfter.ens_draws),
            static_cast<unsigned>(diagAfter.src_control));
    return result == GP_MANAGER ? TABS_OPEN_MANAGER : TABS_CLOSED;
}

static bool ContainsCaseInsensitiveA(LPCSTR haystack, LPCSTR needle) {
    if (!haystack || !needle || !IsMemoryAddressValid(haystack)) return false;
    const size_t needleLen = strlen(needle);
    if (needleLen == 0u) return false;
    for (const char* p = haystack; *p != '\0'; ++p) {
        if (_strnicmp(p, needle, needleLen) == 0) return true;
    }
    return false;
}

static bool ContainsCaseInsensitiveW(LPCWSTR haystack, LPCWSTR needle) {
    if (!haystack || !needle || !IsMemoryAddressValid(haystack)) return false;
    const size_t needleLen = wcslen(needle);
    if (needleLen == 0u) return false;
    for (const wchar_t* p = haystack; *p != L'\0'; ++p) {
        if (_wcsnicmp(p, needle, needleLen) == 0) return true;
    }
    return false;
}

static bool IsWindowsMediaCenterText(LPCWSTR szText) {
    if (!szText || !IsMemoryAddressValid(szText)) return false;
    return ContainsCaseInsensitiveW(szText, L"Windows Media Center") ||
           ContainsCaseInsensitiveW(szText, L"Media Center");
}

static bool IsAnyLinkReplacedText(LPCWSTR szText) {
    if (!szText || !IsMemoryAddressValid(szText)) return false;
    return ContainsCaseInsensitiveW(szText, kReplacedLabel);
}

static bool IsWindowsMediaCenterPath(LPCSTR szPath) {
    if (!szPath || !IsMemoryAddressValid(szPath)) return false;
    return ContainsCaseInsensitiveA(szPath, "mcenter") ||
           ContainsCaseInsensitiveA(szPath, "ehshell") ||
           ContainsCaseInsensitiveA(szPath, "MediaCenter") ||
           ContainsCaseInsensitiveA(szPath, "FFFE07D1");
}

static void MarkWmcActivity() {
    InterlockedExchange(&g_lastWmcInterceptMs, static_cast<LONG>(AnyLink_NowMs()));
}

static bool HasRecentWmcActivity() {
    const DWORD last = static_cast<DWORD>(InterlockedCompareExchange(&g_lastWmcInterceptMs, 0, 0));
    if (last == 0u) return false;
    return (AnyLink_NowMs() - last) < 3000u;
}

static int GuideViaIdFromName(const char* via) {
    if (!via) return GUIDE_VIA_NONE;
    if (_stricmp(via, "745") == 0) return GUIDE_VIA_745;
    if (_stricmp(via, "714") == 0) return GUIDE_VIA_714;
    if (_stricmp(via, "421") == 0) return GUIDE_VIA_421;
    if (_stricmp(via, "863") == 0) return GUIDE_VIA_863;
    if (_stricmp(via, "802") == 0) return GUIDE_VIA_802;
    return GUIDE_VIA_OTHER;
}

static const char* GuideViaName(int id) {
    switch (id) {
        case GUIDE_VIA_745: return "745";
        case GUIDE_VIA_714: return "714";
        case GUIDE_VIA_421: return "421";
        case GUIDE_VIA_863: return "863";
        case GUIDE_VIA_802: return "802";
        case GUIDE_VIA_OTHER: return "other";
        default: return "none";
    }
}

static void ResetGuideOpenSignals() {
    InterlockedExchange(&g_guideLaunchAtMs, 0);
    InterlockedExchange(&g_guideHiddenAtMs, 0);
    InterlockedExchange(&g_guideReopenedAtMs, 0);
}

static bool IsWmcPrompt(LPCWSTR title, LPCWSTR text) {
    return IsWindowsMediaCenterText(title) || IsAnyLinkReplacedText(title) ||
           IsWindowsMediaCenterText(text) || IsAnyLinkReplacedText(text);
}

static void* SafeXuiGetParent(void* hObj) {
    if (!hObj || !IsMemoryAddressValid(hObj)) return NULL;
    XuiElementGetParent_t pfn = reinterpret_cast<XuiElementGetParent_t>(
        ResolveModuleExport("xam.xex", 817u));
    if (!pfn || !IsMemoryAddressValid(reinterpret_cast<void*>(pfn))) return NULL;
    void* parent = NULL;
    __try {
        if (SUCCEEDED(pfn(hObj, &parent)) && parent != NULL &&
            IsMemoryAddressValid(parent) && parent != hObj) {
            return parent;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return NULL;
}

// Guarda el hObj del texto renombrado y su cadena de ancestros (padre y
// abuelo) porque XN_PRESS/XM_PRESS puede llegar al boton/contenedor y no al
// elemento de texto que se renombro en el arbol XUI.
static void RememberWmcElement(void* hObj) {
    if (!hObj || !IsMemoryAddressValid(hObj)) return;
    g_wmcElementObj = hObj;
    void* parent = SafeXuiGetParent(hObj);
    void* grand  = parent ? SafeXuiGetParent(parent) : NULL;
    g_wmcParentObj = parent;
    g_wmcGrandParentObj = grand;
}

static bool MatchesRememberedWmc(void* hObj) {
    if (!hObj) return false;
    if (g_wmcElementObj != NULL && hObj == g_wmcElementObj) return true;
    if (g_wmcParentObj != NULL && hObj == g_wmcParentObj) return true;
    if (g_wmcGrandParentObj != NULL && hObj == g_wmcGrandParentObj) return true;
    return false;
}

static bool IsWmcSceneObject(void* hObj) {
    if (!hObj) return false;
    if (MatchesRememberedWmc(hObj) || hObj == g_wmcListObj) return true;
    void* cur = g_wmcListObj;
    for (int i = 0; i < 12 && cur != NULL; ++i) {
        cur = SafeXuiGetParent(cur);
        if (cur == hObj) return true;
    }
    cur = g_wmcElementObj;
    for (int i = 0; i < 12 && cur != NULL; ++i) {
        cur = SafeXuiGetParent(cur);
        if (cur == hObj) return true;
    }
    return false;
}

static void NotifyGuideSceneShowState(void* hObj, bool visible) {
    if (!IsWmcSceneObject(hObj)) return;
    InterlockedExchange(&g_guideSceneVisible, visible ? 1 : 0);
    const DWORD now = AnyLink_NowMs();
    if (!visible) {
        InterlockedExchange(&g_guideHiddenAtMs, static_cast<LONG>(now ? now : 1u));
        if (InterlockedCompareExchange(&g_openRequest, 0, 0) != 0) {
            const DWORD start = static_cast<DWORD>(
                InterlockedCompareExchange(&g_openStartMs, 0, 0));
            LogInfo("[GUIDE] Escena Guia oculta (hObj=0x%08X, ms_desde_clic=%u).",
                    reinterpret_cast<unsigned>(hObj),
                    static_cast<unsigned>(start ? (now - start) : 0u));
        }
        return;
    }
    if (InterlockedCompareExchange(&g_openRequest, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_guideHiddenAtMs, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_guideReopenedAtMs, 0, 0) == 0) {
        if (InterlockedCompareExchange(&g_openRequireLaunch, 0, 0) != 0 &&
            InterlockedCompareExchange(&g_guideLaunchAtMs, 0, 0) == 0) {
            return;
        }
        InterlockedExchange(&g_guideReopenedAtMs, static_cast<LONG>(now ? now : 1u));
        const DWORD start = static_cast<DWORD>(
            InterlockedCompareExchange(&g_openStartMs, 0, 0));
        LogInfo("[GUIDE] Guia reabierta durante la espera (showstate=true hObj=0x%08X, ms_desde_clic=%u).",
                reinterpret_cast<unsigned>(hObj),
                static_cast<unsigned>(start ? (now - start) : 0u));
    }
}

static void NotifyGuideNavigation(const char* source) {
    if (InterlockedCompareExchange(&g_openRequest, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_guideHiddenAtMs, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_guideReopenedAtMs, 0, 0) != 0) return;
    if (InterlockedCompareExchange(&g_openRequireLaunch, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_guideLaunchAtMs, 0, 0) == 0) {
        return;
    }
    const DWORD now = AnyLink_NowMs();
    InterlockedExchange(&g_guideReopenedAtMs, static_cast<LONG>(now ? now : 1u));
    const DWORD start = static_cast<DWORD>(
        InterlockedCompareExchange(&g_openStartMs, 0, 0));
    LogInfo("[GUIDE] Guia reabierta durante la espera (%s, ms_desde_clic=%u).",
            source ? source : "nav",
            static_cast<unsigned>(start ? (now - start) : 0u));
}

static void NotifyGuideLaunchAttempt() {
    const DWORD now = AnyLink_NowMs();
    if (InterlockedCompareExchange(&g_openRequest, 0, 0) != 0) {
        // La ocultacion previa al lanzamiento suele ser el aviso de WMC; solo
        // cuenta la que ocurra despues de interceptar el lanzamiento.
        InterlockedExchange(&g_guideHiddenAtMs, 0);
    }
    InterlockedExchange(&g_guideLaunchAtMs, static_cast<LONG>(now ? now : 1u));
    const DWORD start = static_cast<DWORD>(
        InterlockedCompareExchange(&g_openStartMs, 0, 0));
    LogInfo("[GUIDE] Lanzamiento WMC interceptado via 421 (launch=1, ms_desde_clic=%u).",
            static_cast<unsigned>(start ? (now - start) : 0u));
}

static DWORD ResolveGuideUserIndex() {
    XamHudGetUserIndex_t pfnHudUser = reinterpret_cast<XamHudGetUserIndex_t>(
        ResolveModuleExport("xam.xex", 969u));
    if (pfnHudUser && IsMemoryAddressValid(reinterpret_cast<void*>(pfnHudUser))) {
        __try {
            const DWORD hudUser = pfnHudUser();
            if (hudUser < 4u) return hudUser;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    const u8 xvUser = Xv_GetUserIndex();
    if (xvUser < 4u) return static_cast<DWORD>(xvUser);
    return 0u;
}

static void WideToSafeAscii(LPCWSTR src, char* dst, size_t cap) {
    if (!dst || cap == 0u) return;
    size_t n = 0u;
    if (src && IsMemoryAddressValid(src)) {
        __try {
            while (src[n] != L'\0' && n + 1u < cap) {
                const wchar_t c = src[n];
                dst[n] = (c >= 32 && c < 127) ? static_cast<char>(c) : '?';
                ++n;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    dst[n] = '\0';
}

static bool RequestOpenMenuVia(const char* via) {
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_inAnyLinkUi, 0, 0) != 0) {
        return false;
    }
    const DWORD now = AnyLink_NowMs();
    const DWORD last = static_cast<DWORD>(InterlockedCompareExchange(&g_lastOpenTriggerMs, 0, 0));
    const bool debounced = (last != 0u && (now - last) < 500u);
    const bool pending = (InterlockedCompareExchange(&g_openRequest, 0, 0) != 0);
    const DWORD pendingStart = static_cast<DWORD>(
        InterlockedCompareExchange(&g_openStartMs, 0, 0));
    const DWORD user = ResolveGuideUserIndex();
    const int viaId = GuideViaIdFromName(via);

    MarkWmcActivity();
    LogInfo("[GUIDE] Clic AnyLink interceptado via %s (user=%u, pendiente=%d, debounce=%d, "
            "ms_desde_ultimo_clic=%u, ms_desde_primer_clic=%u, scene=%ld).",
            via ? via : "802", static_cast<unsigned>(user), pending ? 1 : 0,
            debounced ? 1 : 0, static_cast<unsigned>(last ? (now - last) : 0u),
            static_cast<unsigned>(pendingStart ? (now - pendingStart) : 0u),
            static_cast<long>(InterlockedCompareExchange(&g_guideSceneVisible, 0, 0)));

    if (debounced) {
        return false;
    }
    InterlockedExchange(&g_lastOpenTriggerMs, static_cast<LONG>(now ? now : 1u));
    if (!pending) {
        ResetGuideOpenSignals();
        InterlockedExchange(&g_openViaId, static_cast<LONG>(viaId));
        // 745/714 cancelan limpiamente el aviso WMC (0x800704C7) y abren el
        // panel directo tras asentamiento corto sin esperar 421.
        InterlockedExchange(&g_openRequireLaunch, 0);
        InterlockedExchange(&g_openUser, static_cast<LONG>(user));
        InterlockedExchange(&g_openStartMs, static_cast<LONG>(now ? now : 1u));
        InterlockedExchange(&g_openRequest, 1);
        LogInfo("[GUIDE] Apertura planificada via %s (user=%u, scene=%ld, modo=%s).",
                GuideViaName(viaId), static_cast<unsigned>(user),
                static_cast<long>(InterlockedCompareExchange(&g_guideSceneVisible, 0, 0)),
                (viaId == GUIDE_VIA_421) ? "esperar_cierre" : "directo_150ms");
    }
    return true;
}

static void RequestOpenMenu() {
    (void)RequestOpenMenuVia("802");
}

static void LogTextDetourOnce(const char* sourceFn, void* hObj, int itemIdx) {
    if (!g_loggedTextDetour) {
        g_loggedTextDetour = true;
        LogInfo("[GUIDE] Texto renombrado (%s): Windows Media Center -> AnyLink 360 (hObj=0x%08X, item=%d).",
                sourceFn, reinterpret_cast<unsigned>(hObj), itemIdx);
    }
}

static void LogClickInterceptOnce(const char* sourceFn) {
    if (!g_loggedClickIntercept) {
        g_loggedClickIntercept = true;
        LogInfo("[GUIDE] Acceso AnyLink interceptado (%s); abriendo panel rapido.", sourceFn);
    }
}

static LPCWSTR SafeXuiControlGetText(void* hObj) {
    XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(
        ResolveModuleExport("xam.xex", 863u));
    if (!hObj || !origFn) {
        return NULL;
    }
    XUIMessageSourceText_Min msgExt;
    memset(&msgExt, 0, sizeof(msgExt));
    XUIMessage_Min msg;
    memset(&msg, 0, sizeof(msg));
    msg.cbSize = sizeof(msg);
    msg.dwMessage = XUI_XM_GET_SOURCE_TEXT;
    msg.cbData = sizeof(msgExt);
    msg.pvData = &msgExt;
    if (SUCCEEDED(origFn(hObj, &msg)) && msgExt.szText && IsMemoryAddressValid(msgExt.szText)) {
        return msgExt.szText;
    }
    return NULL;
}

static void SafeXuiControlSetText(void* hObj, LPCWSTR szText) {
    XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(
        ResolveModuleExport("xam.xex", 863u));
    if (!hObj || !szText || !origFn) {
        return;
    }
    XUIMessageSourceText_Min msgExt;
    memset(&msgExt, 0, sizeof(msgExt));
    msgExt.szText = szText;
    msgExt.bDisplay = TRUE;
    XUIMessage_Min msg;
    memset(&msg, 0, sizeof(msg));
    msg.cbSize = sizeof(msg);
    msg.dwMessage = XUI_XM_SET_SOURCE_TEXT;
    msg.cbData = sizeof(msgExt);
    msg.pvData = &msgExt;
    origFn(hObj, &msg);
}

static void RenameWmcInSubtree(
    void* hNode, int depth, int& visitedCount,
    XuiElementGetFirstChild_t pfnFirstChild,
    XuiElementGetNext_t pfnNext,
    XuiTextElementGetText_t pfnGetText) {
    if (!hNode || depth > 8 || visitedCount >= 128) return;
    ++visitedCount;
    LPCWSTR ctrlText = SafeXuiControlGetText(hNode);
    LPCWSTR elemText = pfnGetText ? pfnGetText(hNode) : NULL;
    const bool matchedCtrl = IsWindowsMediaCenterText(ctrlText);
    const bool matchedElem = IsWindowsMediaCenterText(elemText);
    if (matchedCtrl || matchedElem) {
        RememberWmcElement(hNode);
        if (matchedCtrl) SafeXuiControlSetText(hNode, kReplacedLabel);
        if (matchedElem) {
            XuiTextElementSetText_t origSetText =
                reinterpret_cast<XuiTextElementSetText_t>(
                    ResolveModuleExport("xam.xex", 867u));
            if (origSetText) origSetText(hNode, kReplacedLabel);
        }
        if (!g_loggedTreeRename) {
            g_loggedTreeRename = true;
            LogInfo("[GUIDE] Boton Windows Media Center renombrado en arbol XUI (hObj=0x%08X, depth=%d).",
                    reinterpret_cast<unsigned>(hNode), depth);
        }
    }
    if (pfnFirstChild && pfnNext) {
        void* child = NULL;
        if (SUCCEEDED(pfnFirstChild(hNode, &child)) && child != NULL) {
            int siblingGuard = 0;
            while (child != NULL && visitedCount < 128 && siblingGuard < 64) {
                RenameWmcInSubtree(child, depth + 1, visitedCount, pfnFirstChild, pfnNext, pfnGetText);
                void* nextChild = NULL;
                if (FAILED(pfnNext(child, &nextChild))) break;
                child = nextChild;
                ++siblingGuard;
            }
        }
    }
}

static void WalkSceneForWmc(void* hScene) {
    if (!hScene || g_inTreeWalk) return;
    g_inTreeWalk = true;
    __try {
        XuiElementGetFirstChild_t pfnFirstChild = reinterpret_cast<XuiElementGetFirstChild_t>(
            ResolveModuleExport("xam.xex", 811));
        XuiElementGetNext_t pfnNext = reinterpret_cast<XuiElementGetNext_t>(
            ResolveModuleExport("xam.xex", 816));
        XuiTextElementGetText_t pfnGetText = reinterpret_cast<XuiTextElementGetText_t>(
            ResolveModuleExport("xam.xex", 870));
        int visited = 0;
        RenameWmcInSubtree(hScene, 0, visited, pfnFirstChild, pfnNext, pfnGetText);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[GUIDE] Excepcion controlada en WalkSceneForWmc: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }
    g_inTreeWalk = false;
}

static int GetListSelectedItem(void* hListObj) {
    XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(
        ResolveModuleExport("xam.xex", 863u));
    if (origFn) {
        XUIMessageGetCurSel_Min selData;
        memset(&selData, 0, sizeof(selData));
        selData.iItem = -1;
        XUIMessage_Min msg;
        memset(&msg, 0, sizeof(msg));
        msg.cbSize = sizeof(msg);
        msg.dwMessage = XUI_XM_GET_CURSEL;
        msg.cbData = sizeof(selData);
        msg.pvData = &selData;
        if (SUCCEEDED(origFn(hListObj, &msg))) return selData.iItem;
    }
    return g_wmcCurrentSel;
}

static bool IsTargetWmcElement(void* hObj) {
    if (!hObj) return false;
    // Coincidencia directa con el hObj renombrado, su padre o abuelo (un
    // XN_PRESS/XM_PRESS suele llegar al boton/contenedor, no al texto hijo).
    if (MatchesRememberedWmc(hObj)) return true;
    // Tambien si el objetivo es un hijo de alguno de los elementos guardados.
    void* ancestor = hObj;
    for (int depth = 0; depth < 3 && ancestor != NULL; ++depth) {
        ancestor = SafeXuiGetParent(ancestor);
        if (ancestor == NULL) break;
        if (MatchesRememberedWmc(ancestor)) return true;
    }
    XuiTextElementGetText_t pfnGetText = reinterpret_cast<XuiTextElementGetText_t>(
        ResolveModuleExport("xam.xex", 870));
    if (pfnGetText) {
        LPCWSTR txt = pfnGetText(hObj);
        if (IsWindowsMediaCenterText(txt) || IsAnyLinkReplacedText(txt)) {
            RememberWmcElement(hObj);
            return true;
        }
    }
    XuiElementGetId_t pfnGetId = reinterpret_cast<XuiElementGetId_t>(
        ResolveModuleExport("xam.xex", 814));
    if (pfnGetId) {
        LPCWSTR elemId = NULL;
        if (pfnGetId(hObj, &elemId) == 0 && elemId != NULL && IsMemoryAddressValid(elemId)) {
            if (ContainsCaseInsensitiveW(elemId, L"MediaCenter") ||
                ContainsCaseInsensitiveW(elemId, L"WMC")) {
                RememberWmcElement(hObj);
                return true;
            }
        }
    }
    return false;
}

static bool IsPressedWmcControl(void* hTarget) {
    if (!hTarget) return false;
    if (g_wmcListObj != NULL && hTarget == g_wmcListObj && g_wmcItemIndex >= 0) {
        if (GetListSelectedItem(hTarget) == g_wmcItemIndex) return true;
    }
    return IsTargetWmcElement(hTarget);
}

// ---------------------------------------------------------------------------
// Detours. Todos pasan de largo si el panel esta deshabilitado.
// ---------------------------------------------------------------------------
static DWORD Hook_XamShowMessageBoxUI(
    DWORD dwUserIndex, LPCWSTR wszTitle, LPCWSTR wszText, DWORD cButtons,
    LPCWSTR* pwszButtons, DWORD dwFocusButton, DWORD dwFlags,
    MESSAGEBOX_RESULT* pResult, XOVERLAPPED* pOverlapped) {
    __try {
        const bool enabled = (InterlockedCompareExchange(&g_enabled, 0, 0) != 0);
        const bool inOwnUi = (InterlockedCompareExchange(&g_inAnyLinkUi, 0, 0) != 0);
        if (GuidePanelOpenPolicy::ShouldInterceptMessageBox(
                enabled, inOwnUi, IsWmcPrompt(wszTitle, wszText))) {
            MarkWmcActivity();
            if (pResult && IsMemoryAddressValid(pResult)) {
                pResult->dwButtonPressed = 1u;
            }
            RequestOpenMenuVia("714");
            if (pOverlapped && IsMemoryAddressValid(pOverlapped)) {
                pOverlapped->InternalLow = ERROR_CANCELLED;
                pOverlapped->InternalHigh = 0;
                return ERROR_IO_PENDING;
            }
            return ERROR_CANCELLED;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[GUIDE] Excepcion en Hook_XamShowMessageBoxUI: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }
    if (g_origAddr[H_MSGBOX] != 0u && IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_MSGBOX]))) {
        XamShowMessageBoxUI_t origFn = reinterpret_cast<XamShowMessageBoxUI_t>(g_origAddr[H_MSGBOX]);
        return origFn(dwUserIndex, wszTitle, wszText, cButtons, pwszButtons,
                      dwFocusButton, dwFlags, pResult, pOverlapped);
    }
    return ERROR_CANCELLED;
}

// xam.xex@745 XamShowMessageBox: variante XUI usada por hud.xex tanto para el
// aviso de salida de Windows Media Center como para renderizar los dialogos
// FE/2100D enviados por XamShowMessageBoxUI@714.
// CRITICO:
// 1) Si g_inAnyLinkUi != 0, es NUESTRO propio dialogo AnyLink 360: DEBE pasar
//    directo a origFn sin interceptarse (interceptarlo dejaba el panel en
//    blanco y el overlapped de 714 colgado 60 s).
// 2) Al interceptar el aviso de WMC (g_inAnyLinkUi == 0), devolver
//    0x800704C7 (ERROR_CANCELLED), NUNCA ERROR_SUCCESS: devolver 0 sin invocar
//    resFun deja a hud.xex esperando un callback que nunca llega y no dispara 421.
static DWORD Hook_XamShowMessageBox(
    HANDLE hOuter, LPCWSTR wszTitle, LPCWSTR wszText, DWORD cButtons,
    LPCWSTR* pwszButtons, DWORD dwFocusButton, void* resFun, DWORD dwFlags) {
    __try {
        const bool enabled = (InterlockedCompareExchange(&g_enabled, 0, 0) != 0);
        const bool inOwnUi = (InterlockedCompareExchange(&g_inAnyLinkUi, 0, 0) != 0);
        if (enabled && inOwnUi) {
            char titleAsc[48];
            WideToSafeAscii(wszTitle, titleAsc, sizeof(titleAsc));
            LogInfo("[GUIDE] Ruta 745: paso directo al dialogo propio de AnyLink (title='%s', botones=%u).",
                    titleAsc, static_cast<unsigned>(cButtons));
        } else if (GuidePanelOpenPolicy::ShouldInterceptMessageBox(
                       enabled, inOwnUi, IsWmcPrompt(wszTitle, wszText))) {
            char titleAsc[48];
            WideToSafeAscii(wszTitle, titleAsc, sizeof(titleAsc));
            MarkWmcActivity();
            RequestOpenMenuVia("745");
            LogInfo("[GUIDE] Ruta 745: aviso WMC cancelado (0x800704C7, title='%s', botones=%u); abriendo panel AnyLink.",
                    titleAsc, static_cast<unsigned>(cButtons));
            return static_cast<DWORD>(0x800704C7u); // HRESULT_FROM_WIN32(ERROR_CANCELLED)
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[GUIDE] Excepcion en Hook_XamShowMessageBox: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }
    if (g_origAddr[H_MSGBOX_XUI] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_MSGBOX_XUI]))) {
        XamShowMessageBoxUIEx_t origFn =
            reinterpret_cast<XamShowMessageBoxUIEx_t>(g_origAddr[H_MSGBOX_XUI]);
        return origFn(hOuter, wszTitle, wszText, cButtons, pwszButtons,
                      dwFocusButton, resFun, dwFlags);
    }
    return static_cast<DWORD>(0x800704C7u);
}

// #66: clasifica quien llamo a XuiSceneCreate (export global xam@855).
// El trampolin entra con bctr (sin link), asi que la direccion de retorno de
// este hook es la del llamador real, salvo que otro plugin encadenado delante
// llame con bl (entonces sale UNKNOWN y decide la ruta de la escena).
static GuideSceneCaller ClassifySceneCaller(u32 retAddr) {
    u32 base = 0u, size = 0u;
    if (retAddr != 0u && GetModuleImageRange("hud.xex", &base, &size) &&
        retAddr >= base && retAddr - base < size) {
        return GUIDE_SCENE_CALLER_HUD;
    }
    if (retAddr != 0u && GetModuleImageRange("vk.xex", &base, &size) &&
        retAddr >= base && retAddr - base < size) {
        return GUIDE_SCENE_CALLER_DENY;
    }
    return GUIDE_SCENE_CALLER_UNKNOWN;
}

static void LogSceneSkipOnce(LPCWSTR szBasePath, GuideSceneCaller caller, u32 retAddr) {
    static LONG s_logged = 0;
    if (InterlockedCompareExchange(&s_logged, 0, 0) >= 8) return;
    InterlockedIncrement(&s_logged);
    char base[96];
    base[0] = '\0';
    __try {
        if (szBasePath && IsMemoryAddressValid(szBasePath)) {
            int i = 0;
            for (; i < 95 && szBasePath[i] != 0; ++i)
                base[i] = (szBasePath[i] < 0x80) ? static_cast<char>(szBasePath[i]) : '?';
            base[i] = '\0';
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        base[0] = '\0';
    }
    LogInfo("[GUIDE] SceneCreate ajena sin recorrer (#66): caller=%d ret=0x%08X base=%s",
            static_cast<int>(caller), static_cast<unsigned>(retAddr), base);
}

// retAddr llega en r7 desde Stub_GuideSceneCreateEntry (#66).
static HRESULT Hook_XuiSceneCreate(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, void** phScene,
                                   u32 retAddr) {
    HRESULT hr = E_FAIL;
    if (g_origAddr[H_SCENE_CREATE] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_SCENE_CREATE]))) {
        XuiSceneCreate_t origFn = reinterpret_cast<XuiSceneCreate_t>(g_origAddr[H_SCENE_CREATE]);
        hr = origFn(szBasePath, szScenePath, pvInitData, phScene);
    }
    if (!SUCCEEDED(hr) || !phScene || !IsMemoryAddressValid(phScene) || *phScene == NULL) {
        return hr;
    }
    const GuideSceneCaller caller = ClassifySceneCaller(retAddr);
    bool walk = false;
    __try {
        walk = GuideScene_ShouldWalk(caller, szBasePath, szScenePath,
                                     InterlockedCompareExchange(&g_enabled, 0, 0) != 0,
                                     Config_GetCloudGamingMode(),
                                     KeGetCurrentProcessType());
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        walk = false;
    }
    if (walk) {
        WalkSceneForWmc(*phScene);
    } else if (Config_GetDiagVerbose()) {
        LogSceneSkipOnce(szBasePath, caller, retAddr);
    }
    return hr;
}

static HRESULT Hook_XuiSceneNavigateFirst(void* hParent, void* hFirst, BYTE userIndex) {
    HRESULT hr = E_FAIL;
    if (g_origAddr[H_SCENE_NAV_FIRST] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_SCENE_NAV_FIRST]))) {
        XuiSceneNavigateFirst_t origFn = reinterpret_cast<XuiSceneNavigateFirst_t>(g_origAddr[H_SCENE_NAV_FIRST]);
        hr = origFn(hParent, hFirst, userIndex);
    }
    if (InterlockedCompareExchange(&g_enabled, 0, 0) != 0 && SUCCEEDED(hr) && hFirst != NULL) {
        WalkSceneForWmc(hFirst);
    }
    return hr;
}

static HRESULT Hook_XuiSceneNavigateForward(void* hCur, BOOL bStayVisible, void* hFwd, BYTE userIndex) {
    HRESULT hr = E_FAIL;
    if (g_origAddr[H_SCENE_NAV_FWD] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_SCENE_NAV_FWD]))) {
        XuiSceneNavigateForward_t origFn = reinterpret_cast<XuiSceneNavigateForward_t>(g_origAddr[H_SCENE_NAV_FWD]);
        hr = origFn(hCur, bStayVisible, hFwd, userIndex);
    }
    if (InterlockedCompareExchange(&g_enabled, 0, 0) != 0 && SUCCEEDED(hr) && hFwd != NULL) {
        WalkSceneForWmc(hFwd);
    }
    return hr;
}

static HRESULT Hook_XuiTextElementSetText(void* hObj, LPCWSTR szText) {
    LPCWSTR effectiveText = szText;
    if (InterlockedCompareExchange(&g_enabled, 0, 0) != 0) {
        __try {
            if (IsWindowsMediaCenterText(szText)) {
                RememberWmcElement(hObj);
                effectiveText = kReplacedLabel;
                LogTextDetourOnce("XuiTextElementSetText@867", hObj, -1);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            effectiveText = szText;
        }
    }
    if (g_origAddr[H_XUI_SET_TEXT] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_XUI_SET_TEXT]))) {
        XuiTextElementSetText_t origFn = reinterpret_cast<XuiTextElementSetText_t>(g_origAddr[H_XUI_SET_TEXT]);
        return origFn(hObj, effectiveText);
    }
    return E_FAIL;
}

static HRESULT Hook_XuiSendMessage(void* hObj, XUIMessage_Min* pMessage) {
    bool isGetSourceText = false;
    bool shouldWalkOnShow = false;
    const bool enabled = (InterlockedCompareExchange(&g_enabled, 0, 0) != 0);
    const bool inOwnUi = (InterlockedCompareExchange(&g_inAnyLinkUi, 0, 0) != 0);
    if (enabled && !inOwnUi) {
        __try {
            if (pMessage && IsMemoryAddressValid(pMessage)) {
                if (pMessage->dwMessage == XUI_XM_SET_SOURCE_TEXT &&
                    pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                    XUIMessageSourceText_Min* pSrc = reinterpret_cast<XUIMessageSourceText_Min*>(pMessage->pvData);
                    if (IsWindowsMediaCenterText(pSrc->szText)) {
                        if (g_wmcElementObj == NULL || g_wmcElementObj == hObj)
                            RememberWmcElement(hObj);
                        g_wmcListObj = hObj;
                        g_wmcItemIndex = pSrc->iItem;
                        pSrc->szText = kReplacedLabel;
                        pSrc->bDisplay = TRUE;
                        LogTextDetourOnce("XuiSendMessage/XM_SET_SOURCE_TEXT", hObj, pSrc->iItem);
                    }
                } else if (pMessage->dwMessage == XUI_XM_GET_SOURCE_TEXT) {
                    isGetSourceText = true;
                } else if (pMessage->dwMessage == XUI_XM_SET_SHOWSTATE &&
                           pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                    XUIMessageShowstate_Min* pShow = reinterpret_cast<XUIMessageShowstate_Min*>(pMessage->pvData);
                    NotifyGuideSceneShowState(hObj, pShow->bShow != FALSE);
                    if (pShow->bShow) shouldWalkOnShow = true;
                } else if (pMessage->dwMessage == XUI_XM_ENTER_TAB) {
                    NotifyGuideNavigation("XM_ENTER_TAB");
                    shouldWalkOnShow = true;
                } else if (pMessage->dwMessage == XUI_XM_PRESS) {
                    if (IsPressedWmcControl(hObj)) {
                        pMessage->bHandled = TRUE;
                        RequestOpenMenuVia("863");
                        return S_OK;
                    } else {
                        NotifyGuideNavigation("XUI_XM_PRESS");
                    }
                } else if (pMessage->dwMessage == XUI_XM_NOTIFY &&
                           pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                    XUINotify_Min* pNotify = reinterpret_cast<XUINotify_Min*>(pMessage->pvData);
                    if (pNotify->dwNotify == XUI_XN_SELCHANGED &&
                        pNotify->hObjSource == g_wmcListObj &&
                        pNotify->pvData && IsMemoryAddressValid(pNotify->pvData)) {
                        XUINotifySelChanged_Min* pSel = reinterpret_cast<XUINotifySelChanged_Min*>(pNotify->pvData);
                        g_wmcCurrentSel = pSel->iItem;
                    } else if (pNotify->dwNotify == XUI_XN_PRESS && IsPressedWmcControl(pNotify->hObjSource)) {
                        pMessage->bHandled = TRUE;
                        RequestOpenMenuVia("863");
                        return S_OK;
                    } else if (pNotify->dwNotify == XUI_XN_PRESS) {
                        NotifyGuideNavigation("XUI_XN_PRESS");
                    }
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            LogError("[GUIDE] Excepcion en Hook_XuiSendMessage (pre): 0x%08X",
                     static_cast<unsigned>(GetExceptionCode()));
        }
    }

    HRESULT hr = E_FAIL;
    if (g_origAddr[H_XUI_SEND_MSG] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_XUI_SEND_MSG]))) {
        XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(g_origAddr[H_XUI_SEND_MSG]);
        hr = origFn(hObj, pMessage);
    }

    if (enabled && !inOwnUi) {
        if (isGetSourceText && SUCCEEDED(hr)) {
            __try {
                if (pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                    XUIMessageSourceText_Min* pSrc = reinterpret_cast<XUIMessageSourceText_Min*>(pMessage->pvData);
                    if (IsWindowsMediaCenterText(pSrc->szText)) {
                        if (g_wmcElementObj == NULL || g_wmcElementObj == hObj)
                            RememberWmcElement(hObj);
                        g_wmcListObj = hObj;
                        g_wmcItemIndex = pSrc->iItem;
                        pSrc->szText = kReplacedLabel;
                        pSrc->bDisplay = TRUE;
                        LogTextDetourOnce("XuiSendMessage/XM_GET_SOURCE_TEXT", hObj, pSrc->iItem);
                    }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }
        } else if (shouldWalkOnShow && SUCCEEDED(hr) && hObj != NULL) {
            WalkSceneForWmc(hObj);
        }
    }
    return hr;
}

static HRESULT Hook_XuiBubbleMessage(void* hObj, XUIMessage_Min* pMessage) {
    if (InterlockedCompareExchange(&g_enabled, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_inAnyLinkUi, 0, 0) == 0) {
        __try {
            if (pMessage && IsMemoryAddressValid(pMessage)) {
                if (pMessage->dwMessage == XUI_XM_NOTIFY &&
                    pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                    XUINotify_Min* pNotify = reinterpret_cast<XUINotify_Min*>(pMessage->pvData);
                    if (pNotify->dwNotify == XUI_XN_PRESS && IsPressedWmcControl(pNotify->hObjSource)) {
                        pMessage->bHandled = TRUE;
                        RequestOpenMenuVia("802");
                        return S_OK;
                    } else if (pNotify->dwNotify == XUI_XN_PRESS) {
                        NotifyGuideNavigation("XUI_XN_PRESS(802)");
                    }
                } else if (pMessage->dwMessage == XUI_XM_PRESS && IsPressedWmcControl(hObj)) {
                    pMessage->bHandled = TRUE;
                    RequestOpenMenuVia("802");
                    return S_OK;
                } else if (pMessage->dwMessage == XUI_XM_PRESS) {
                    NotifyGuideNavigation("XUI_XM_PRESS(802)");
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            LogError("[GUIDE] Excepcion en Hook_XuiBubbleMessage: 0x%08X",
                     static_cast<unsigned>(GetExceptionCode()));
        }
    }
    if (g_origAddr[H_XUI_BUBBLE] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_XUI_BUBBLE]))) {
        XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(g_origAddr[H_XUI_BUBBLE]);
        return origFn(hObj, pMessage);
    }
    return E_FAIL;
}

static LONG Hook_XamLoaderLaunchTitleEx(LPCSTR szLaunchPath, LPCSTR szMountPath, LPCSTR szCmdLine, DWORD dwFlags) {
    __try {
        const bool isWmc = IsWindowsMediaCenterPath(szLaunchPath) || IsWindowsMediaCenterPath(szCmdLine);
        const bool hasExplicitOtherTitle = (szLaunchPath != NULL && IsMemoryAddressValid(szLaunchPath) &&
                                            szLaunchPath[0] != '\0' && !isWmc);
        if (InterlockedCompareExchange(&g_enabled, 0, 0) != 0 &&
            (isWmc || (!hasExplicitOtherTitle &&
                       (HasRecentWmcActivity() ||
                        InterlockedCompareExchange(&g_inAnyLinkUi, 0, 0) != 0)))) {
            MarkWmcActivity();
            RequestOpenMenuVia("421");
            NotifyGuideLaunchAttempt();
            return 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[GUIDE] Excepcion en Hook_XamLoaderLaunchTitleEx: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }
    if (g_origAddr[H_LAUNCH_TITLE_EX] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_LAUNCH_TITLE_EX]))) {
        XamLoaderLaunchTitleEx_t origFn =
            reinterpret_cast<XamLoaderLaunchTitleEx_t>(g_origAddr[H_LAUNCH_TITLE_EX]);
        return origFn(szLaunchPath, szMountPath, szCmdLine, dwFlags);
    }
    return 0;
}

static void* DetourForIndex(int idx) {
    switch (idx) {
        case H_SCENE_CREATE:    return reinterpret_cast<void*>(Stub_GuideSceneCreateEntry);
        case H_SCENE_NAV_FIRST: return reinterpret_cast<void*>(Hook_XuiSceneNavigateFirst);
        case H_SCENE_NAV_FWD:   return reinterpret_cast<void*>(Hook_XuiSceneNavigateForward);
        case H_XUI_SET_TEXT:    return reinterpret_cast<void*>(Hook_XuiTextElementSetText);
        case H_XUI_SEND_MSG:    return reinterpret_cast<void*>(Hook_XuiSendMessage);
        case H_XUI_BUBBLE:      return reinterpret_cast<void*>(Hook_XuiBubbleMessage);
        case H_MSGBOX:          return reinterpret_cast<void*>(Hook_XamShowMessageBoxUI);
        case H_MSGBOX_XUI:      return reinterpret_cast<void*>(Hook_XamShowMessageBox);
        case H_LAUNCH_TITLE_EX: return reinterpret_cast<void*>(Hook_XamLoaderLaunchTitleEx);
        default: return NULL;
    }
}

static void TryInstallHooks() {
    if (InterlockedCompareExchange(&g_inited, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
        return;
    }
    const DWORD now = AnyLink_NowMs();
    if (g_lastInstallTryMs != 0u && (now - g_lastInstallTryMs) < 2000u) return;
    g_lastInstallTryMs = now;

    if (!g_pMsgBox) {
        g_pMsgBox = reinterpret_cast<XamShowMessageBoxUI_t>(ResolveModuleExport("xam.xex", 714u));
    }
    if (!g_pMsgBox) {
        if (!g_lastInstallFailedLogged) {
            g_lastInstallFailedLogged = true;
            LogError("[GUIDE] xam.xex@714 no disponible; panel rapido sin dialogo nativo.");
        }
        return;
    }

    for (u32 i = 0; i < kGuideHudIatOrdinalCount; ++i) {
        const u32 ordinal = kGuideHudIatOrdinals[i];
        const int idx = (ordinal == 714u) ? H_MSGBOX : H_MSGBOX_XUI;
        if (g_hooks[idx].active || g_stranded[idx]) continue;
        void* detour = DetourForIndex(idx);
        if (!detour) continue;
        if (InstallChainedIatHook("hud.xex", "xam.xex", ordinal, detour, g_hooks[idx])) {
            g_origAddr[idx] = g_hooks[idx].originalTarget;
        } else {
            g_origAddr[idx] = 0u;
        }
    }
    int active = (g_hooks[H_MSGBOX].active ? 1 : 0) + (g_hooks[H_MSGBOX_XUI].active ? 1 : 0);
    if (active > 0) {
        g_hooksInstalled = true;
        if (!g_iatHooksLogged) {
            g_iatHooksLogged = true;
            LogInfo("[GUIDE] Hooks IAT hud.xex listos: %d/%d (714=%d 745=%d; 855/857/858/867/863/802/421 intactos).",
                    active, static_cast<int>(kGuideHudIatOrdinalCount),
                    g_hooks[H_MSGBOX].active ? 1 : 0,
                    g_hooks[H_MSGBOX_XUI].active ? 1 : 0);
        }
        if (!g_hooks[H_MSGBOX].active && !g_hooks[H_MSGBOX_XUI].active) {
            LogInfo("[GUIDE] Aviso: hud.xex no importa 714/745 o su slot ya fue enlazado por otro plugin (fail-closed).");
        }
    } else if (!g_lastInstallFailedLogged) {
        g_lastInstallFailedLogged = true;
        LogInfo("[GUIDE] hud.xex aun no importa los ordinales o hay hooks ajenos (fail-closed).");
    }

    // Renombrado sin tocar la IAT de hud.xex: trampolin encadenado sobre
    // xam.xex@855, instalado tras el asentamiento para convivir con Nova/FSD.
    if (now >= GUIDE_TRAMPOLINE_SETTLE_MS && !g_sceneCreateTrampoline.active &&
        !g_sceneTrampolineTried) {
        void* target = ResolveModuleExport("xam.xex", GUIDE_SCENE_CREATE_ORDINAL);
        if (target) {
            g_sceneTrampolineTried = true;
            g_origAddr[H_SCENE_CREATE] = reinterpret_cast<u32>(Stub_GuideXuiSceneCreate);
            const bool entryOk = BuildSceneCreateEntry(reinterpret_cast<u32>(Hook_XuiSceneCreate));
            if (entryOk && InstallChainedTrampoline(
                    target,
                    reinterpret_cast<void*>(Stub_GuideSceneCreateEntry),
                    reinterpret_cast<void*>(Stub_GuideXuiSceneCreate),
                    32u,
                    g_sceneCreateTrampoline)) {
                LogInfo("[GUIDE] Trampoline xam.xex@855 instalado encadenado (stub .text=0x%08X); "
                        "IAT hud.xex intacta para rename.",
                        reinterpret_cast<u32>(Stub_GuideXuiSceneCreate));
            } else {
                g_origAddr[H_SCENE_CREATE] = 0u;
                LogError("[GUIDE] Trampoline xam.xex@855 no instalado (fail-closed); el panel sigue por 745/714.");
            }
        }
    }

    // #62: fallback para XeUnShackle/XB Guard. No toca la IAT: encadena el
    // export 421 y conserva el lanzamiento normal cuando no es WMC.
    if (now >= GUIDE_TRAMPOLINE_SETTLE_MS && !g_launchTitleTrampoline.active &&
        !g_launchTrampolineTried && !g_hooks[H_LAUNCH_TITLE_EX].active &&
        !Config_GetCloudGamingMode() &&
        !g_hooks[H_MSGBOX].active && !g_hooks[H_MSGBOX_XUI].active) {
        // En modo cloud no se instala: E4A exacto no llevaba este hook y es
        // lo que hacia fallar el arranque del juego en modo cloud.
        void* launchTarget = ResolveModuleExport("xam.xex", 421u);
        if (launchTarget) {
            g_launchTrampolineTried = true;
            g_origAddr[H_LAUNCH_TITLE_EX] = reinterpret_cast<u32>(Stub_GuideLaunchTitleEx);
            if (InstallChainedTrampoline(
                    launchTarget,
                    reinterpret_cast<void*>(Hook_XamLoaderLaunchTitleEx),
                    reinterpret_cast<void*>(Stub_GuideLaunchTitleEx),
                    32u,
                    g_launchTitleTrampoline)) {
                LogInfo("[GUIDE] Trampoline xam.xex@421 instalado encadenado (stub .text=0x%08X); "
                        "red de seguridad para XeUnShackle/XB Guard.",
                        reinterpret_cast<u32>(Stub_GuideLaunchTitleEx));
            } else {
                g_origAddr[H_LAUNCH_TITLE_EX] = 0u;
                LogError("[GUIDE] Trampoline xam.xex@421 no instalado (fail-closed); el panel sigue por 745/714.");
            }
        }
    }
}

static void UninstallHooks() {
    if (!RestoreChainedTrampoline(g_launchTitleTrampoline)) g_stranded[H_LAUNCH_TITLE_EX] = true;
    memset(&g_launchTitleTrampoline, 0, sizeof(g_launchTitleTrampoline));
    g_launchTrampolineTried = g_stranded[H_LAUNCH_TITLE_EX];
    if (!RestoreChainedTrampoline(g_sceneCreateTrampoline)) g_stranded[H_SCENE_CREATE] = true;
    memset(&g_sceneCreateTrampoline, 0, sizeof(g_sceneCreateTrampoline));
    g_sceneTrampolineTried = g_stranded[H_SCENE_CREATE];
    for (int i = 0; i < H_COUNT; ++i) {
        if (!RestoreChainedIatHook(g_hooks[i])) g_stranded[i] = true;
        memset(&g_hooks[i], 0, sizeof(g_hooks[i]));
        if (!g_stranded[i]) g_origAddr[i] = 0u;
    }
    g_hooksInstalled = false;
    g_lastInstallFailedLogged = false;
    g_iatHooksLogged = false;
    g_wmcElementObj = NULL;
    g_wmcParentObj = NULL;
    g_wmcGrandParentObj = NULL;
    g_wmcListObj = NULL;
    g_wmcItemIndex = -1;
    g_wmcCurrentSel = -1;
    InterlockedExchange(&g_lastOpenTriggerMs, 0);
}

// ---------------------------------------------------------------------------
// Dialogos nativos serializados en hilo pasivo.
// ---------------------------------------------------------------------------
enum {
    kPanelCancelled = -1,
    kPanelError = -2,
    kPanelTimeout = -3,
    kPanelBusy = -4,
    kPanelAccessDenied = -5
};

static const DWORD kPanelDialogTimeoutMs = 60000u;
static const DWORD kPanelResumeDelayMs = GUIDE_PANEL_RESUME_DELAY_MS;
static const DWORD kPanelCooldownMs = 600u;

static void CopyWide(wchar_t* dst, size_t cap, const wchar_t* src) {
    if (!dst || cap == 0u) return;
    size_t n = 0u;
    if (src) {
        while (src[n] != L'\0' && n + 1u < cap) {
            dst[n] = src[n];
            ++n;
        }
    }
    dst[n] = L'\0';
}

// Los nombres de dispositivo y las MAC del IPC (tipo char) pasan por
// Utf8ToWideSafe (utf8_wide.h): un char* en un %s de _snwprintf (que espera
// wchar_t*) mostraba texto ilegible en el panel Bluetooth.

static const char* PanelRcName(int rc) {
    if (rc >= 0) return "boton";
    switch (rc) {
        case kPanelCancelled: return "cancelado";
        case kPanelError: return "error";
        case kPanelTimeout: return "tiempo_agotado";
        case kPanelBusy: return "ocupado";
        case kPanelAccessDenied: return "sin_permiso";
        default: return "desconocido";
    }
}

static void LogPanelEnd(const char* result, int rc, DWORD hr, DWORD pendingMs, DWORD totalMs) {
    const int button = (rc >= 0) ? rc : -1;
    const DWORD start = static_cast<DWORD>(
        InterlockedCompareExchange(&g_openStartMs, 0, 0));
    const DWORD now = AnyLink_NowMs();
    LogInfo("[GUIDE] Panel %s rc=%d (%s) boton=%d hr=0x%08X pending_ms=%u total_ms=%u "
            "route=%s user=%u ms_desde_clic=%u.",
            result,
            rc, PanelRcName(rc), button, static_cast<unsigned>(hr),
            static_cast<unsigned>(pendingMs), static_cast<unsigned>(totalMs),
            GuideViaName(static_cast<int>(InterlockedCompareExchange(&g_openViaId, 0, 0))),
            static_cast<unsigned>(InterlockedCompareExchange(&g_openUser, 0, 0)),
            static_cast<unsigned>(start ? (now - start) : 0u));
}

static int ShowPanelDialog(const wchar_t* title, const wchar_t* text,
                           const wchar_t* const* buttons, int buttonCount,
                           bool isMainPanel = false) {
    static XOVERLAPPED s_ov;
    static MESSAGEBOX_RESULT s_res;
    static bool s_pending = false;
    // Capacidades exactas de MESSAGEBOX_PARAMS en xam.xex (kernel 17559):
    // szTitle[0x2B] (43), szText[0x180] (384), rgButtons[3][0x2B] (43).
    static wchar_t s_title[43];
    static wchar_t s_text[384];
    static wchar_t s_btnText[3][43];
    static const wchar_t* s_btnPtr[3];

    const DWORD startMs = AnyLink_NowMs();
    if (!g_pMsgBox) {
        LogPanelEnd("no_abierto", kPanelError, 0u, 0u, 0u);
        return kPanelError;
    }
    if (buttonCount < 1) {
        LogPanelEnd("no_abierto", kPanelError, 0u, 0u, AnyLink_NowMs() - startMs);
        return kPanelError;
    }
    if (buttonCount > 3) buttonCount = 3;

    if (s_pending) {
        if (!XHasOverlappedIoCompleted(&s_ov)) {
            LogPanelEnd("ocupado", kPanelBusy, 0u, 0u, AnyLink_NowMs() - startMs);
            return kPanelBusy;
        }
        s_pending = false;
    }

    if (isMainPanel) {
        const DWORD start = static_cast<DWORD>(
            InterlockedCompareExchange(&g_openStartMs, 0, 0));
        const DWORD now = AnyLink_NowMs();
        LogInfo("[GUIDE] Panel solicitud route=%s user=%u ms_desde_clic=%u scene=%ld "
                "launch=%d hidden=%d reopened=%d.",
                GuideViaName(static_cast<int>(InterlockedCompareExchange(&g_openViaId, 0, 0))),
                static_cast<unsigned>(InterlockedCompareExchange(&g_openUser, 0, 0)),
                static_cast<unsigned>(start ? (now - start) : 0u),
                static_cast<long>(InterlockedCompareExchange(&g_guideSceneVisible, 0, 0)),
                InterlockedCompareExchange(&g_guideLaunchAtMs, 0, 0) != 0 ? 1 : 0,
                InterlockedCompareExchange(&g_guideHiddenAtMs, 0, 0) != 0 ? 1 : 0,
                InterlockedCompareExchange(&g_guideReopenedAtMs, 0, 0) != 0 ? 1 : 0);
    }

    CopyWide(s_title, sizeof(s_title) / sizeof(s_title[0]), title);
    CopyWide(s_text, sizeof(s_text) / sizeof(s_text[0]), text);
    Cjk_FitConsole(s_title);
    Cjk_FitConsole(s_text);
    for (int i = 0; i < buttonCount; ++i) {
        CopyWide(s_btnText[i], sizeof(s_btnText[i]) / sizeof(s_btnText[i][0]),
                 buttons ? buttons[i] : L"");
        Cjk_FitConsole(s_btnText[i]);
        s_btnPtr[i] = s_btnText[i];
    }

    memset(&s_res, 0, sizeof(s_res));
    memset(&s_ov, 0, sizeof(s_ov));

    const DWORD user = ResolveGuideUserIndex();

    DWORD hr = ERROR_CANCELLED;
    uint32_t retries = 0u;
    for (;;) {
        memset(&s_res, 0, sizeof(s_res));
        memset(&s_ov, 0, sizeof(s_ov));
        __try {
            hr = g_pMsgBox(user, s_title, s_text, static_cast<DWORD>(buttonCount),
                           const_cast<LPCWSTR*>(s_btnPtr), 0u, 0u, &s_res, &s_ov);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            LogPanelEnd("no_abierto", kPanelError, 0u, 0u, AnyLink_NowMs() - startMs);
            return kPanelError;
        }
        const bool shut = (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0);
        const bool en = (InterlockedCompareExchange(&g_enabled, 0, 0) != 0);
        if (GuidePanelDialogRetryPolicy::ShouldRetryOpen(static_cast<uint32_t>(hr), retries, shut, en)) {
            ++retries;
            Sleep(GUIDE_PANEL_DIALOG_RETRY_DELAY_MS);
            continue;
        }
        break;
    }
    const DWORD callElapsed = AnyLink_NowMs() - startMs;
    if (hr == ERROR_CANCELLED || hr == 0x0000065Bu) {
        LogPanelEnd("cancelado", kPanelCancelled, hr, 0u, callElapsed);
        return kPanelCancelled;
    }
    if (hr == 0x000000AAu || hr == 0x800700AAu) {
        LogPanelEnd("ocupado", kPanelBusy, hr, 0u, callElapsed);
        return kPanelBusy;
    }
    if (hr == ERROR_ACCESS_DENIED || hr == 0x80070005u) {
        LogPanelEnd("sin_permiso", kPanelAccessDenied, hr, 0u, callElapsed);
        return kPanelAccessDenied;
    }
    if (hr != ERROR_IO_PENDING && hr != ERROR_SUCCESS) {
        LogPanelEnd("error", kPanelError, hr, 0u, callElapsed);
        return kPanelError;
    }

    if (isMainPanel) {
        InterlockedExchange(&g_panelOpened, 1);
        LogInfo("[GUIDE] Panel abierto (pendiente) hr=0x%08X route=%s reintentos=%u.",
                static_cast<unsigned>(hr),
                GuideViaName(static_cast<int>(InterlockedCompareExchange(&g_openViaId, 0, 0))),
                static_cast<unsigned>(retries));
    } else if (retries > 0u) {
        LogInfo("[GUIDE] Subpanel abierto tras %u reintentos (hr=0x%08X, ms=%u).",
                static_cast<unsigned>(retries), static_cast<unsigned>(hr),
                static_cast<unsigned>(callElapsed));
    }

    s_pending = true;
    const DWORD pendingStart = AnyLink_NowMs();
    while (!XHasOverlappedIoCompleted(&s_ov)) {
        const DWORD now = AnyLink_NowMs();
        if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0 && (now - pendingStart) >= 500u) {
            const DWORD pendingMs = now - pendingStart;
            LogPanelEnd("cancelado", kPanelCancelled, 0u, pendingMs, AnyLink_NowMs() - startMs);
            return kPanelCancelled;
        }
        if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 && (now - pendingStart) >= 500u) {
            const DWORD pendingMs = now - pendingStart;
            LogPanelEnd("cancelado", kPanelCancelled, 0u, pendingMs, AnyLink_NowMs() - startMs);
            return kPanelCancelled;
        }
        if ((now - pendingStart) >= kPanelDialogTimeoutMs) {
            const DWORD pendingMs = now - pendingStart;
            LogPanelEnd("tiempo_agotado", kPanelTimeout, 0u, pendingMs, AnyLink_NowMs() - startMs);
            return kPanelTimeout;
        }
        Sleep(20);
    }
    const DWORD pendingMs = AnyLink_NowMs() - pendingStart;
    s_pending = false;

    DWORD ovResult = ERROR_CANCELLED;
    __try {
        ovResult = XGetOverlappedResult(&s_ov, NULL, TRUE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ovResult = ERROR_CANCELLED;
    }
    Sleep(kPanelResumeDelayMs);
    int rc = kPanelError;
    if (ovResult == ERROR_SUCCESS) {
        rc = static_cast<int>(s_res.dwButtonPressed);
    } else if (ovResult == ERROR_CANCELLED || ovResult == 0x0000065Bu) {
        rc = kPanelCancelled;
    }
    LogPanelEnd(rc >= 0 ? "terminado" : PanelRcName(rc), rc, ovResult, pendingMs,
                AnyLink_NowMs() - startMs);
    return rc;
}

static bool IsHidSavedDevice(const AnyLinkIpcDevice& d) {
    if (d.isAudioDevice != 0u) return false;
    if (d.deviceKind == BT_KIND_GAMEPAD || d.deviceKind == BT_KIND_KEYBOARD ||
        d.deviceKind == BT_KIND_MOUSE) return true;
    return d.deviceKind == BT_KIND_UNKNOWN;
}

// Los tres flujos siguientes son el respaldo con dialogos de la consola, por si el HUD no se
// puede dibujar.
static bool RunBluetoothFlow() {
    static const wchar_t* const kTitle = L"Bluetooth";
    AnyLinkIpcStatus st;
    memset(&st, 0, sizeof(st));
    if (!AnyLink360_GetStatus(&st)) {
        const wchar_t* onlyOk[1] = { L"OK" };
        const int r0 = ShowPanelDialog(kTitle, LT(LT_GP_BT_UNAVAILABLE), onlyOk, 1);
        return r0 >= 0 || GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(r0);
    }

    int savedPos[16];
    int savedCount = 0;
    const unsigned int maxDev = (st.deviceCount < ANYLINK_IPC_MAX_DEVICES)
        ? st.deviceCount : ANYLINK_IPC_MAX_DEVICES;
    for (unsigned int i = 0u; i < maxDev && savedCount < 16; ++i) {
        if (st.devices[i].isSaved != 0u) savedPos[savedCount++] = static_cast<int>(i);
    }
    if (savedCount <= 0) {
        const wchar_t* buttons[2] = { LT(LT_GP_DISCONNECT_PADS), L"OK" };
        const int r0 = ShowPanelDialog(kTitle, LT(LT_GP_NO_SAVED), buttons, 2);
        if (r0 == 0) {
            AnyLink360_DisconnectControllers();
            return true;
        }
        return r0 >= 0 || GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(r0);
    }
    if (g_panelDevIndex < 0 || g_panelDevIndex >= savedCount) g_panelDevIndex = 0;

    for (;;) {
        memset(&st, 0, sizeof(st));
        if (!AnyLink360_GetStatus(&st)) return false;
        savedCount = 0;
        const unsigned int maxDev2 = (st.deviceCount < ANYLINK_IPC_MAX_DEVICES)
            ? st.deviceCount : ANYLINK_IPC_MAX_DEVICES;
        for (unsigned int i = 0u; i < maxDev2 && savedCount < 16; ++i) {
            if (st.devices[i].isSaved != 0u) savedPos[savedCount++] = static_cast<int>(i);
        }
        if (savedCount <= 0) return true;
        if (g_panelDevIndex >= savedCount) g_panelDevIndex = 0;
        const AnyLinkIpcDevice& d = st.devices[savedPos[g_panelDevIndex]];

        const wchar_t* buttons[3];
        int btnCount = 0;
        int switchBtn = -1;
        int disconnectPadsBtn = -1;
        buttons[btnCount++] = (d.isConnected != 0u) ? LT(LT_GP_DISCONNECT) : LT(LT_GP_CONNECT);
        if (savedCount > 1) {
            switchBtn = btnCount;
            buttons[btnCount++] = LT(LT_GP_CHANGE);
        }
        disconnectPadsBtn = btnCount;
        buttons[btnCount++] = LT(LT_GP_DISCONNECT_PADS);

        wchar_t wName[64];
        wchar_t wMac[20];
        Utf8ToWideSafe(wName, sizeof(wName) / sizeof(wName[0]), d.name[0] ? d.name : d.macStr);
        Utf8ToWideSafe(wMac, sizeof(wMac) / sizeof(wMac[0]), d.macStr);
        wchar_t body[512];
        _snwprintf(body, 511,
                   LT(LT_GP_DEVICE_FMT),
                   g_panelDevIndex + 1, savedCount,
                   wName,
                   wMac,
                   (d.isConnected != 0u) ? LT(LT_GP_CONNECTED) : LT(LT_GP_DISCONNECTED),
                   IsHidSavedDevice(d) ? L"HID" : LT(LT_GP_TYPE_AUDIO));
        body[511] = L'\0';

        int r = ShowPanelDialog(kTitle, body, buttons, btnCount);
        if (r == 0) {
            if (d.isConnected != 0u) {
                AnyLinkBtDevice off;
                memset(&off, 0, sizeof(off));
                off.cbSize = sizeof(off);
                memcpy(off.mac, d.macStr, sizeof(off.mac));
                AnyLink360_BtDevice(ANYLINK_BT_DISCONNECT, 0u, &off);
            } else {
                AnyLink360_ConnectDevice(d.macStr);
            }
            return true;
        }
        if (switchBtn >= 0 && r == switchBtn) {
            g_panelDevIndex = (g_panelDevIndex + 1) % savedCount;
            continue;
        }
        if (disconnectPadsBtn >= 0 && r == disconnectPadsBtn) {
            AnyLink360_DisconnectControllers();
            return true;
        }
        return GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(r);
    }
}

static bool RunSoundFlow() {
    for (;;) {
        if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
            InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            return false;
        }
        AnyLinkIpcStatus st;
        memset(&st, 0, sizeof(st));
        AnyLinkUsbAudioStatus ust;
        memset(&ust, 0, sizeof(ust));
        AnyLink360_GetStatus(&st);
        AnyLink360_GetUsbAudioStatus(&ust);

        const wchar_t* buttons[3] = { LT(LT_GP_VOL_UP), LT(LT_GP_VOL_DOWN), LT(LT_GP_MUTE) };
        wchar_t body[256];
        _snwprintf(body, 255,
                   L"BT: %u%% (%s)\nUSB: %u%% (%s)",
                   static_cast<unsigned>(st.volumePercent),
                   st.muted ? LT(LT_GP_MUTE) : LT(LT_GP_ON),
                   static_cast<unsigned>(ust.volumePercent),
                   ust.muted ? LT(LT_GP_MUTE) : LT(LT_GP_ON));
        body[255] = L'\0';

        int r = ShowPanelDialog(LT(LT_GP_VOL_TITLE), body, buttons, 3);
        if (r == 0) {
            unsigned long nextBt = (st.volumePercent + 10u > 100u) ? 100u : (st.volumePercent + 10u);
            unsigned long nextUsb = (ust.volumePercent + 10u > 100u) ? 100u : (ust.volumePercent + 10u);
            AnyLink360_SetVolume(nextBt);
            AnyLink360_SetUsbAudioVolume(nextUsb);
            continue;
        }
        if (r == 1) {
            unsigned long nextBt = (st.volumePercent >= 10u) ? (st.volumePercent - 10u) : 0u;
            unsigned long nextUsb = (ust.volumePercent >= 10u) ? (ust.volumePercent - 10u) : 0u;
            AnyLink360_SetVolume(nextBt);
            AnyLink360_SetUsbAudioVolume(nextUsb);
            continue;
        }
        if (r == 2) {
            const bool muteAll = !(st.muted != 0u && ust.muted != 0u);
            AnyLink360_SetMute(muteAll ? 1u : 0u);
            AnyLink360_SetUsbAudioMute(muteAll ? 1u : 0u);
            continue;
        }
        return GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(r);
    }
}

static bool RunMicFlow() {
    for (;;) {
        if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
            InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            return false;
        }
        AnyLinkIpcStatus st;
        memset(&st, 0, sizeof(st));
        AnyLink360_GetStatus(&st);

        const wchar_t* buttons[3] = { LT(LT_GP_VOL_UP), LT(LT_GP_VOL_DOWN), LT(LT_GP_MUTE) };
        wchar_t body[256];
        _snwprintf(body, 255,
                   LT(LT_GP_MIC_FMT),
                   static_cast<unsigned>(st.micVolumePercent),
                   st.micMuted ? LT(LT_GP_MUTE) : LT(LT_GP_ON));
        body[255] = L'\0';

        int r = ShowPanelDialog(LT(LT_GP_MIC), body, buttons, 3);
        if (r == 0) {
            unsigned long nextMic = (st.micVolumePercent + 10u > 100u) ? 100u : (st.micVolumePercent + 10u);
            AnyLink360_SetMicControl(nextMic, st.micMuted ? 1u : 0u);
            continue;
        }
        if (r == 1) {
            unsigned long nextMic = (st.micVolumePercent >= 10u) ? (st.micVolumePercent - 10u) : 0u;
            AnyLink360_SetMicControl(nextMic, st.micMuted ? 1u : 0u);
            continue;
        }
        if (r == 2) {
            AnyLink360_SetMicControl(st.micVolumePercent, (st.micMuted != 0u) ? 0u : 1u);
            continue;
        }
        return GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(r);
    }
}

static bool RunAudioAndMicFlow() {
    const wchar_t* pickButtons[2] = { LT(LT_GP_SOUND), LT(LT_GP_MIC) };
    const int pick = ShowPanelDialog(LT(LT_GP_AUDIO_MIC), LT(LT_GP_VOL_TITLE), pickButtons, 2);
    if (pick == 0) return RunSoundFlow();
    if (pick == 1) return RunMicFlow();
    return GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(pick);
}

static bool LaunchAnyLinkManager() {
    struct DriveMap {
        const char* dosPrefix;
        const char* ntDevice;
    };
    static const DriveMap kDrives[] = {
        { "Hdd1:",  "\\Device\\Harddisk0\\Partition1" },
        { "Hdd:",   "\\Device\\Harddisk0\\Partition1" },
        { "Usb0:",  "\\Device\\Mass0" },
        { "Usb1:",  "\\Device\\Mass1" },
        { "Usb2:",  "\\Device\\Mass2" },
        { "Usb3:",  "\\Device\\Mass3" },
        { "IntMu:", "\\Device\\BuiltInMuSfc" }
    };
    static const char* const kRelPaths[] = {
        "Apps\\AnyLink 360 Manager\\default.xex",
        "Apps\\AnyLink 360 Manager\\AnyLink360_Manager.xex",
        "Apps\\AnyLink 360\\AnyLink360_Manager.xex",
        "AnyLink360_Manager.xex"
    };

    char foundNtXex[260];
    char foundNtDir[260];
    foundNtXex[0] = '\0';
    foundNtDir[0] = '\0';

    for (size_t d = 0u; d < sizeof(kDrives) / sizeof(kDrives[0]) && !foundNtXex[0]; ++d) {
        for (size_t r = 0u; r < sizeof(kRelPaths) / sizeof(kRelPaths[0]); ++r) {
            char probe[260];
            _snprintf(probe, sizeof(probe) - 1u, "%s\\%s", kDrives[d].dosPrefix, kRelPaths[r]);
            probe[sizeof(probe) - 1u] = '\0';
            const DWORD attr = GetFileAttributesA(probe);
            if (attr != 0xFFFFFFFFu && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0u) {
                _snprintf(foundNtXex, sizeof(foundNtXex) - 1u, "%s\\%s",
                          kDrives[d].ntDevice, kRelPaths[r]);
                foundNtXex[sizeof(foundNtXex) - 1u] = '\0';
                _snprintf(foundNtDir, sizeof(foundNtDir) - 1u, "%s", foundNtXex);
                foundNtDir[sizeof(foundNtDir) - 1u] = '\0';
                char* slash = strrchr(foundNtDir, '\\');
                if (slash) *slash = '\0';
                break;
            }
        }
    }

    if (!foundNtXex[0]) {
        LogInfo("[GUIDE] Abrir Manager: no se encontro AnyLink 360 Manager en HDD/USB.");
        const wchar_t* onlyOk[1] = { L"OK" };
        const int r0 = ShowPanelDialog(L"AnyLink 360", LT(LT_GP_MGR_NOT_FOUND), onlyOk, 1);
        return r0 >= 0 || GuidePanelDialogRetryPolicy::ShouldReturnToMainPanel(r0);
    }

    XamLoaderLaunchTitleEx_t launchFn = NULL;
    if (g_origAddr[H_LAUNCH_TITLE_EX] != 0u &&
        IsMemoryAddressValid(reinterpret_cast<void*>(g_origAddr[H_LAUNCH_TITLE_EX]))) {
        launchFn = reinterpret_cast<XamLoaderLaunchTitleEx_t>(g_origAddr[H_LAUNCH_TITLE_EX]);
    } else {
        launchFn = reinterpret_cast<XamLoaderLaunchTitleEx_t>(
            ResolveModuleExport("xam.xex", 421u));
    }

    if (!launchFn || !IsMemoryAddressValid(reinterpret_cast<void*>(launchFn))) {
        LogError("[GUIDE] Abrir Manager: xam.xex@421 no disponible.");
        return false;
    }

    LogInfo("[GUIDE] Abriendo AnyLink 360 Manager: '%s' (mount='%s').", foundNtXex, foundNtDir);
    InterlockedExchange(&g_inAnyLinkUi, 0);
    Sleep(80);
    __try {
        launchFn(foundNtXex, foundNtDir, NULL, 0u);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[GUIDE] Excepcion al lanzar Manager: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }
    return false;
}

static int RunPanelSession() {
    int firstResult = kPanelError;
    bool firstDialog = true;
    bool tabsFailed = false; // no se pudo dibujar: en esta apertura, los dialogos clasicos
    for (;;) {
        if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
            InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            return firstDialog ? kPanelCancelled : firstResult;
        }
        AnyLinkIpcStatus st;
        memset(&st, 0, sizeof(st));
        AnyLink360_GetStatus(&st);
        AnyLinkUsbAudioStatus ust;
        memset(&ust, 0, sizeof(ust));
        AnyLink360_GetUsbAudioStatus(&ust);

        wchar_t muteSuffix[48];
        if (st.micMuted) {
            _snwprintf(muteSuffix, 47, L" (%s)", LT(LT_GP_MUTE));
            muteSuffix[47] = L'\0';
        } else {
            muteSuffix[0] = L'\0';
        }
        wchar_t body[512];
        _snwprintf(body, 511,
                   LT(LT_GP_MAIN_FMT),
                   st.dongleConnected ? (st.connectedName[0] ? LT(LT_GP_ST_CONNECTED) : LT(LT_GP_ST_READY)) : LT(LT_GP_ST_NO_ADAPTER),
                   static_cast<unsigned>(st.volumePercent),
                   static_cast<unsigned>(ust.volumePercent),
                   static_cast<unsigned>(st.micVolumePercent),
                   muteSuffix);
        body[511] = L'\0';

        const bool tabs = !tabsFailed && hud_is_ready() != 0;
        const wchar_t* buttons[3] = { L"Bluetooth", LT(LT_GP_AUDIO_MIC), LT(LT_GP_OPEN_MANAGER) };
        if (tabs) {
            buttons[0] = LT(LT_PN_PANEL);
            buttons[1] = L"Bluetooth";
        }
        const int r = ShowPanelDialog(L"AnyLink 360", body, buttons, 3, true);
        if (firstDialog) {
            firstResult = r;
            firstDialog = false;
        }
        if (r == kPanelAccessDenied || r == kPanelBusy || r == kPanelError) {
            return r;
        }
        if (tabs && (r == 0 || r == 1)) {
            const TabPanelResult shown = RunTabPanel(r == 1 ? GP_TAB_BT : -1);
            if (shown != TABS_UNAVAILABLE) {
                if (shown == TABS_OPEN_MANAGER) (void)LaunchAnyLinkManager();
                return (InterlockedCompareExchange(&g_panelOpened, 0, 0) != 0) ? 0 : firstResult;
            }
            tabsFailed = true;
            continue;
        }
        if (r == 0) {
            if (!RunBluetoothFlow()) return (InterlockedCompareExchange(&g_panelOpened, 0, 0) != 0) ? 0 : firstResult;
        } else if (r == 1) {
            if (!RunAudioAndMicFlow()) return (InterlockedCompareExchange(&g_panelOpened, 0, 0) != 0) ? 0 : firstResult;
        } else if (r == 2) {
            if (!LaunchAnyLinkManager()) return (InterlockedCompareExchange(&g_panelOpened, 0, 0) != 0) ? 0 : firstResult;
        } else {
            return (InterlockedCompareExchange(&g_panelOpened, 0, 0) != 0) ? 0 : firstResult;
        }
    }
}

static DWORD WINAPI GuidePanelThreadProc(LPVOID) {
    while (InterlockedCompareExchange(&g_workerRunning, 0, 0) != 0 &&
           InterlockedCompareExchange(&g_shuttingDown, 0, 0) == 0) {
        Health_StackMark(HS_GUIDE);
        if (InterlockedCompareExchange(&g_openRequest, 0, 0) != 0) {
            if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
                InterlockedExchange(&g_openRequest, 0);
                Sleep(20);
                continue;
            }
            const DWORD start = static_cast<DWORD>(
                InterlockedCompareExchange(&g_openStartMs, 0, 0));
            const DWORD now = AnyLink_NowMs();
            const DWORD hiddenAt = static_cast<DWORD>(
                InterlockedCompareExchange(&g_guideHiddenAtMs, 0, 0));
            const DWORD launchAt = static_cast<DWORD>(
                InterlockedCompareExchange(&g_guideLaunchAtMs, 0, 0));
            const DWORD reopenedAt = static_cast<DWORD>(
                InterlockedCompareExchange(&g_guideReopenedAtMs, 0, 0));
            const bool requireLaunch =
                InterlockedCompareExchange(&g_openRequireLaunch, 0, 0) != 0;
            const int openVia = static_cast<int>(
                InterlockedCompareExchange(&g_openViaId, 0, 0));
            const GuidePanelOpenAction openAction =
                (openVia == GUIDE_VIA_421)
                    ? GuidePanelOpenPolicy::Decide(
                          requireLaunch,
                          launchAt != 0u,
                          hiddenAt != 0u,
                          reopenedAt != 0u,
                          start ? (now - start) : 0u,
                          launchAt ? (now - launchAt) : 0u,
                          hiddenAt ? (now - hiddenAt) : 0u)
                    : GuidePanelOpenPolicy::DecideDirect(
                          reopenedAt != 0u,
                          start ? (now - start) : 0u);
            if (openAction == GUIDE_PANEL_OPEN_CANCEL) {
                LogInfo("[GUIDE] Apertura cancelada: la Guia se reabrio (route=%s, ms_desde_clic=%u).",
                        GuideViaName(static_cast<int>(
                            InterlockedCompareExchange(&g_openViaId, 0, 0))),
                        static_cast<unsigned>(start ? (now - start) : 0u));
                InterlockedExchange(&g_openRequest, 0);
                InterlockedExchange(&g_openStartMs, 0);
                InterlockedExchange(&g_guideReopenedAtMs, 0);
                Sleep(20);
                continue;
            }
            if (openAction == GUIDE_PANEL_OPEN_WAIT) {
                Sleep(20);
                continue;
            }
            if (g_cooldownUntilMs != 0u && static_cast<LONG>(now - g_cooldownUntilMs) < 0) {
                if (start == 0u || (now - start) < 1000u) {
                    Sleep(20);
                    continue;
                }
                InterlockedExchange(&g_openRequest, 0);
                continue;
            }
            LogInfo("[GUIDE] Panel apertura route=%s user=%u ms_desde_clic=%u scene=%ld "
                    "launch=%d hidden=%d reopened=%d require_launch=%d.",
                    GuideViaName(static_cast<int>(
                        InterlockedCompareExchange(&g_openViaId, 0, 0))),
                    static_cast<unsigned>(InterlockedCompareExchange(&g_openUser, 0, 0)),
                    static_cast<unsigned>(start ? (now - start) : 0u),
                    static_cast<long>(InterlockedCompareExchange(&g_guideSceneVisible, 0, 0)),
                    launchAt != 0u ? 1 : 0, hiddenAt != 0u ? 1 : 0, reopenedAt != 0u ? 1 : 0,
                    requireLaunch ? 1 : 0);
            InterlockedExchange(&g_panelOpened, 0);
            InterlockedExchange(&g_inAnyLinkUi, 1);
            int rc = kPanelError;
            __try {
                rc = RunPanelSession();
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                rc = kPanelError;
                LogError("[GUIDE] Excepcion en panel rapido: 0x%08X",
                         static_cast<unsigned>(GetExceptionCode()));
            }
            InterlockedExchange(&g_inAnyLinkUi, 0);
            const bool opened = (InterlockedCompareExchange(&g_panelOpened, 0, 0) != 0);
            const DWORD now2 = AnyLink_NowMs();
            if (!opened && (rc == kPanelAccessDenied || rc == kPanelBusy || rc == kPanelError) &&
                (start == 0u || (now2 - start) < 1000u)) {
                // Reintento breve (~1 s) si la Guia aun tenia un dialogo activo.
                Sleep(120);
                continue;
            }
            InterlockedExchange(&g_openRequest, 0);
            if (!opened) {
                LogError("[GUIDE] Mini-Panel no pudo abrirse (hr/rc=%d) tras reintentos.", rc);
            }
            g_cooldownUntilMs = now2 + kPanelCooldownMs;
        }
        Sleep(20);
    }
    Health_StackLeave(HS_GUIDE);
    InterlockedExchange(&g_inAnyLinkUi, 0);
    InterlockedExchange(&g_workerRunning, 0);
    return 0u;
}

static void EnsureWorker() {
    if (g_thread != NULL) return;
    InterlockedExchange(&g_workerRunning, 1);
    DWORD tid = 0u;
    HANDLE h = NULL;
    const DWORD st = ExCreateThread(
        &h, 0x10000u, &tid, reinterpret_cast<PVOID>(XapiThreadStartup),
        GuidePanelThreadProc, NULL, 0x02u);
    if (st < 0 || h == NULL) {
        InterlockedExchange(&g_workerRunning, 0);
        LogError("[GUIDE] No se pudo crear hilo del panel rapido (st=0x%08X).",
                 static_cast<unsigned>(st));
        g_thread = NULL;
        return;
    }
    g_thread = h;
    ResumeThread(g_thread);
    LogInfo("[GUIDE] Hilo pasivo del panel rapido creado.");
}

} // namespace

bool GuidePanel_Initialize() {
    __try {
        if (InterlockedCompareExchange(&g_inited, 1, 0) != 0) return true;
        g_shuttingDown = 0;
        g_openRequest = 0;
        g_inAnyLinkUi = 0;
        g_enabled = 0;
        g_hooksInstalled = false;
        g_lastInstallFailedLogged = false;
        g_iatHooksLogged = false;
        g_lastInstallTryMs = 0u;
        g_sceneTrampolineTried = false;
        memset(&g_sceneCreateTrampoline, 0, sizeof(g_sceneCreateTrampoline));
        g_cooldownUntilMs = 0u;
        g_lastWmcInterceptMs = 0;
        InterlockedExchange(&g_lastOpenTriggerMs, 0);
        InterlockedExchange(&g_openStartMs, 0);
        ResetGuideOpenSignals();
        InterlockedExchange(&g_guideSceneVisible, -1);
        InterlockedExchange(&g_openRequireLaunch, 0);
        InterlockedExchange(&g_openUser, 0xFF);
        InterlockedExchange(&g_openViaId, 0);
        InterlockedExchange(&g_panelOpened, 0);
        g_wmcElementObj = NULL;
        g_wmcParentObj = NULL;
        g_wmcGrandParentObj = NULL;
        g_wmcListObj = NULL;
        g_wmcItemIndex = -1;
        g_wmcCurrentSel = -1;
        g_panelDevIndex = 0;
        g_workerRunning = 0;
        g_thread = NULL;
        memset(g_hooks, 0, sizeof(g_hooks));
        memset(g_origAddr, 0, sizeof(g_origAddr));
        g_pMsgBox = reinterpret_cast<XamShowMessageBoxUI_t>(ResolveModuleExport("xam.xex", 714u));
        if (!g_pMsgBox) {
            LogError("[GUIDE] XamShowMessageBoxUI@714 no disponible; panel rapido sin dialogo.");
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[GUIDE] Excepcion al inicializar panel: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
        InterlockedExchange(&g_inited, 0);
        return false;
    }
}

void GuidePanel_Shutdown() {
    __try {
        InterlockedExchange(&g_shuttingDown, 1);
        hud_publish_overlay(NULL);
        Xv_SetOverlayInputCapture(false);
        UninstallHooks();
        InterlockedExchange(&g_workerRunning, 0);
        if (g_thread) {
            WaitForSingleObject(g_thread, 1500u);
            CloseHandle(g_thread);
            g_thread = NULL;
        }
        InterlockedExchange(&g_inAnyLinkUi, 0);
        InterlockedExchange(&g_inited, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void GuidePanel_Tick() {
    if (InterlockedCompareExchange(&g_inited, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
        if (g_hooksInstalled || g_sceneCreateTrampoline.active) UninstallHooks();
        return;
    }
    EnsureWorker();
    if (!g_hooksInstalled || !g_sceneCreateTrampoline.active) {
        TryInstallHooks();
    }
}

bool GuidePanel_HasHooks() {
    return g_hooksInstalled || g_sceneCreateTrampoline.active;
}

void GuidePanel_SetEnabled(bool enabled) {
    InterlockedExchange(&g_enabled, enabled ? 1 : 0);
    if (!enabled) {
        InterlockedExchange(&g_openRequest, 0);
        InterlockedExchange(&g_openStartMs, 0);
        InterlockedExchange(&g_lastOpenTriggerMs, 0);
        ResetGuideOpenSignals();
        InterlockedExchange(&g_guideSceneVisible, -1);
        InterlockedExchange(&g_openRequireLaunch, 0);
    } else if (InterlockedCompareExchange(&g_inited, 0, 0) != 0) {
        g_lastInstallTryMs = 0u;
    }
}

bool GuidePanel_IsEnabled() {
    return InterlockedCompareExchange(&g_enabled, 0, 0) != 0;
}

bool GuidePanel_IsOpen() {
    return g_inAnyLinkUi != 0;
}

int GuidePanel_HookUses(HookUse* out, int cap, int* iat) {
    *iat = (g_hooks[H_MSGBOX].active ? 1 : 0) + (g_hooks[H_MSGBOX_XUI].active ? 1 : 0);
    if (cap < 2 || InterlockedCompareExchange(&g_inited, 0, 0) == 0 || !GuidePanel_IsEnabled()) return 0;
    out[0].module = "xam.xex";
    out[0].target = ResolveModuleExport("xam.xex", GUIDE_SCENE_CREATE_ORDINAL);
    out[0].record = &g_sceneCreateTrampoline;
    out[1].module = "xam.xex";
    out[1].target = ResolveModuleExport("xam.xex", 421u);
    out[1].record = &g_launchTitleTrampoline;
    return 2;
}

#else // !_XBOX

int GuidePanel_HookUses(HookUse*, int, int* iat) { *iat = 0; return 0; }

bool GuidePanel_Initialize() { return false; }
void GuidePanel_Shutdown() {}
void GuidePanel_Tick() {}
void GuidePanel_SetEnabled(bool) {}
bool GuidePanel_IsEnabled() { return false; }
bool GuidePanel_IsOpen() { return false; }

#endif
