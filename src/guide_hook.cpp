#include "guide_hook.h"
#include "logger.h"

#include <string.h>

#ifdef _XBOX
#include <xtl.h>

// Constantes y estructuras exactas de xuibase.h / xuimessage.h (PowerPC Big-Endian, XDK 21256.0)
static const DWORD XUI_XM_NOTIFY          = 14;
static const DWORD XUI_XM_SET_SHOWSTATE   = 18;
static const DWORD XUI_XN_PRESS           = 1;
static const DWORD XUI_XN_SELCHANGED      = 4;
static const DWORD XUI_XM_GET_CURSEL      = 2007;
static const DWORD XUI_XM_GET_SOURCE_TEXT = 2015;
static const DWORD XUI_XM_SET_SOURCE_TEXT = 2016;
static const DWORD XUI_XM_PRESS           = 2021;
static const DWORD XUI_XM_ENTER_TAB       = 2032;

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

// Layout exacto de XUIMessageSourceText en xuimessage.h (+0x0C = szText, +0x14 = bDisplay)
struct XUIMessageSourceText_Min {
    int     iItem;              // +0x00
    int     iData;              // +0x04
    BOOL    bItemData;          // +0x08
    LPCWSTR szText;             // +0x0C
    float   fPointSizeOverride; // +0x10
    BOOL    bDisplay;           // +0x14
};

typedef HRESULT (*XuiTextElementSetText_t)(void* hObj, LPCWSTR szText);
typedef LPCWSTR (*XuiTextElementGetText_t)(void* hObj);
typedef HRESULT (*XuiElementGetId_t)(void* hObj, LPCWSTR* ppszId);
typedef HRESULT (*XuiElementGetFirstChild_t)(void* hObj, void** phFirstChild);
typedef HRESULT (*XuiElementGetNext_t)(void* hObj, void** phNext);
typedef HRESULT (*XuiSendMessage_t)(void* hObj, XUIMessage_Min* pMessage);
typedef HRESULT (*XuiSceneCreate_t)(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, void** phScene);
typedef HRESULT (*XuiSceneNavigateFirst_t)(void* hParent, void* hFirst, BYTE userIndex);
typedef HRESULT (*XuiSceneNavigateForward_t)(void* hCur, BOOL bStayVisible, void* hFwd, BYTE userIndex);
typedef LONG    (*XamLoaderLaunchTitleEx_t)(LPCSTR szLaunchPath, LPCSTR szMountPath, LPCSTR szCmdLine, DWORD dwFlags);
typedef DWORD   (*XamShowMessageBoxUI_t)(
    DWORD dwUserIndex,
    LPCWSTR wszTitle,
    LPCWSTR wszText,
    DWORD cButtons,
    LPCWSTR* pwszButtons,
    DWORD dwFocusButton,
    DWORD dwFlags,
    MESSAGEBOX_RESULT* pResult,
    XOVERLAPPED* pOverlapped
);
#endif

namespace {

static const wchar_t g_replacedLabelText[] = L"Configurar BT y Audio";

AudioManagerUI* g_uiController = NULL;
volatile bool   g_openMenuRequested = false;
volatile bool   g_inTreeWalk = false;
bool            g_loggedTextDetour = false;
bool            g_loggedTreeRename = false;
bool            g_loggedClickIntercept = false;
void*           g_wmcElementObj = NULL;
void*           g_wmcListObj = NULL;
int             g_wmcItemIndex = -1;
int             g_wmcCurrentSel = -1;

u32 g_origMsgBoxAddr        = 0;
u32 g_origSceneCreateAddr   = 0;
u32 g_origSceneNavFirstAddr = 0;
u32 g_origSceneNavFwdAddr   = 0;
u32 g_origXuiSetTextAddr    = 0;
u32 g_origXuiSendMsgAddr    = 0;
u32 g_origBubbleMsgAddr     = 0;
u32 g_origLaunchTitleExAddr = 0;

#ifdef _XBOX
// Stubs ejecutables en sección .text (24 NOPs = 96 bytes cada uno).
// Cada stub inicia con un NOP único (ori r0, r0, 1..4) para impedir que /OPT:ICF los fusione.
static __declspec(naked) void Stub_XuiTextElementSetText() {
    __emit(0x60000001); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_XuiSendMessage() {
    __emit(0x60000002); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_XamShowMessageBoxUI() {
    __emit(0x60000003); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_XuiBubbleMessage() {
    __emit(0x60000004); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static bool ContainsCaseInsensitiveA(LPCSTR haystack, LPCSTR needle) {
    if (!haystack || !needle || !IsMemoryAddressValid(haystack)) {
        return false;
    }
    size_t needleLen = strlen(needle);
    if (needleLen == 0) return false;
    for (const char* p = haystack; *p != '\0'; ++p) {
        if (_strnicmp(p, needle, needleLen) == 0) {
            return true;
        }
    }
    return false;
}

static bool ContainsCaseInsensitiveW(LPCWSTR haystack, LPCWSTR needle) {
    if (!haystack || !needle || !IsMemoryAddressValid(haystack)) {
        return false;
    }
    size_t needleLen = wcslen(needle);
    if (needleLen == 0) return false;
    for (const wchar_t* p = haystack; *p != L'\0'; ++p) {
        if (_wcsnicmp(p, needle, needleLen) == 0) {
            return true;
        }
    }
    return false;
}

static bool IsWindowsMediaCenterText(LPCWSTR szText) {
    if (!szText || !IsMemoryAddressValid(szText)) {
        return false;
    }
    return ContainsCaseInsensitiveW(szText, L"Windows Media Center") ||
           ContainsCaseInsensitiveW(szText, L"Media Center");
}

static bool IsAnyLinkReplacedText(LPCWSTR szText) {
    if (!szText || !IsMemoryAddressValid(szText)) {
        return false;
    }
    return ContainsCaseInsensitiveW(szText, g_replacedLabelText);
}

static bool IsWindowsMediaCenterPath(LPCSTR szLaunchPath) {
    if (!szLaunchPath || !IsMemoryAddressValid(szLaunchPath)) {
        return false;
    }
    return ContainsCaseInsensitiveA(szLaunchPath, "mcenter") ||
           ContainsCaseInsensitiveA(szLaunchPath, "ehshell") ||
           ContainsCaseInsensitiveA(szLaunchPath, "MediaCenter") ||
           ContainsCaseInsensitiveA(szLaunchPath, "FFFE07D1");
}

static void LogTextDetourOnce(const char* sourceFn, void* hObj, int itemIdx) {
    if (!g_loggedTextDetour) {
        g_loggedTextDetour = true;
        LogInfo("Detour texto activado (%s): 'Windows Media Center' (hObj=0x%08X, item=%d) -> 'Configurar BT y Audio'.",
                sourceFn, reinterpret_cast<unsigned>(hObj), itemIdx);
    }
}

static void LogClickInterceptOnce(const char* sourceFn) {
    if (!g_loggedClickIntercept) {
        g_loggedClickIntercept = true;
        LogInfo("Clic interceptado sobre Windows Media Center (%s) -> solicitando AudioManagerUI.", sourceFn);
    }
}

static void RequestOpenMenu() {
    g_openMenuRequested = true;
}

// Equivalente seguro de XuiControlGetText (xuielement.h) usando el puntero original de XuiSendMessage
static LPCWSTR SafeXuiControlGetText(void* hObj) {
    if (!hObj || g_origXuiSendMsgAddr == 0 || !IsMemoryAddressValid(reinterpret_cast<void*>(g_origXuiSendMsgAddr))) {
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

    XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(g_origXuiSendMsgAddr);
    if (SUCCEEDED(origFn(hObj, &msg)) && msgExt.szText && IsMemoryAddressValid(msgExt.szText)) {
        return msgExt.szText;
    }
    return NULL;
}

// Equivalente seguro de XuiControlSetText (xuielement.h) usando el puntero original de XuiSendMessage
static void SafeXuiControlSetText(void* hObj, LPCWSTR szText) {
    if (!hObj || !szText || g_origXuiSendMsgAddr == 0 || !IsMemoryAddressValid(reinterpret_cast<void*>(g_origXuiSendMsgAddr))) {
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

    XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(g_origXuiSendMsgAddr);
    origFn(hObj, &msg);
}

// Recorre recursivamente una escena XUI (tope profundidad 8, máximo 128 nodos) y renombra
// cualquier botón o texto "Windows Media Center" precargado desde .xur/.xus en hud.xex.
static void RenameWmcInSubtree(
    void* hNode,
    int depth,
    int& visitedCount,
    XuiElementGetFirstChild_t pfnFirstChild,
    XuiElementGetNext_t pfnNext,
    XuiTextElementGetText_t pfnGetText
) {
    if (!hNode || depth > 8 || visitedCount >= 128) {
        return;
    }
    ++visitedCount;

    LPCWSTR ctrlText = SafeXuiControlGetText(hNode);
    LPCWSTR elemText = pfnGetText ? pfnGetText(hNode) : NULL;

    bool matchedCtrl = IsWindowsMediaCenterText(ctrlText);
    bool matchedElem = IsWindowsMediaCenterText(elemText);

    if (matchedCtrl || matchedElem) {
        g_wmcElementObj = hNode;
        if (matchedCtrl) {
            SafeXuiControlSetText(hNode, g_replacedLabelText);
        }
        if (matchedElem && g_origXuiSetTextAddr != 0 &&
            IsMemoryAddressValid(reinterpret_cast<void*>(g_origXuiSetTextAddr))) {
            XuiTextElementSetText_t origSetText = reinterpret_cast<XuiTextElementSetText_t>(g_origXuiSetTextAddr);
            origSetText(hNode, g_replacedLabelText);
        }
        if (!g_loggedTreeRename) {
            g_loggedTreeRename = true;
            LogInfo("Boton 'Windows Media Center' renombrado en arbol XUI (hObj=0x%08X, depth=%d) -> 'Configurar BT y Audio'.",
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
                if (FAILED(pfnNext(child, &nextChild))) {
                    break;
                }
                child = nextChild;
                ++siblingGuard;
            }
        }
    }
}

static void WalkSceneForWmc(void* hScene) {
    if (!hScene || g_inTreeWalk) {
        return;
    }
    g_inTreeWalk = true;
    __try {
        XuiElementGetFirstChild_t pfnFirstChild = reinterpret_cast<XuiElementGetFirstChild_t>(
            ResolveModuleExport("xam.xex", 811) // XuiElementGetFirstChild
        );
        XuiElementGetNext_t pfnNext = reinterpret_cast<XuiElementGetNext_t>(
            ResolveModuleExport("xam.xex", 816) // XuiElementGetNext
        );
        XuiTextElementGetText_t pfnGetText = reinterpret_cast<XuiTextElementGetText_t>(
            ResolveModuleExport("xam.xex", 870) // XuiTextElementGetText
        );

        int visited = 0;
        RenameWmcInSubtree(hScene, 0, visited, pfnFirstChild, pfnNext, pfnGetText);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepcion controlada en WalkSceneForWmc: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
    g_inTreeWalk = false;
}

// Consulta el índice seleccionado actual de un XuiList llamando directamente al original de XuiSendMessage
static int GetListSelectedItem(void* hListObj) {
    if (g_origXuiSendMsgAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origXuiSendMsgAddr))) {
        XUIMessageGetCurSel_Min selData;
        memset(&selData, 0, sizeof(selData));
        selData.iItem = -1;

        XUIMessage_Min msg;
        memset(&msg, 0, sizeof(msg));
        msg.cbSize = sizeof(msg);
        msg.dwMessage = XUI_XM_GET_CURSEL;
        msg.cbData = sizeof(selData);
        msg.pvData = &selData;

        XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(g_origXuiSendMsgAddr);
        if (SUCCEEDED(origFn(hListObj, &msg))) {
            return selData.iItem;
        }
    }
    return g_wmcCurrentSel;
}

static bool IsTargetWmcElement(void* hObj) {
    if (!hObj) {
        return false;
    }
    if (g_wmcElementObj != NULL && hObj == g_wmcElementObj) {
        return true;
    }

    XuiTextElementGetText_t pfnGetText = reinterpret_cast<XuiTextElementGetText_t>(
        ResolveModuleExport("xam.xex", 870)
    );
    if (pfnGetText) {
        LPCWSTR txt = pfnGetText(hObj);
        if (IsWindowsMediaCenterText(txt) || IsAnyLinkReplacedText(txt)) {
            g_wmcElementObj = hObj;
            return true;
        }
    }

    XuiElementGetId_t pfnGetId = reinterpret_cast<XuiElementGetId_t>(
        ResolveModuleExport("xam.xex", 814)
    );
    if (pfnGetId) {
        LPCWSTR elemId = NULL;
        if (pfnGetId(hObj, &elemId) == 0 && elemId != NULL && IsMemoryAddressValid(elemId)) {
            if (ContainsCaseInsensitiveW(elemId, L"MediaCenter") ||
                ContainsCaseInsensitiveW(elemId, L"WMC")) {
                g_wmcElementObj = hObj;
                return true;
            }
        }
    }

    return false;
}

static bool IsPressedWmcControl(void* hTarget) {
    if (!hTarget) {
        return false;
    }
    if (g_wmcListObj != NULL && hTarget == g_wmcListObj && g_wmcItemIndex >= 0) {
        int curSel = GetListSelectedItem(hTarget);
        if (curSel == g_wmcItemIndex) {
            return true;
        }
    }
    return IsTargetWmcElement(hTarget);
}

// 1. Detour encadenado de XamShowMessageBoxUI (xam.xex@714):
// Intercepta el aviso "¿Seguro que quieres salir?" de Windows Media Center antes de mostrarse.
DWORD Hooked_XamShowMessageBoxUI(
    DWORD dwUserIndex,
    LPCWSTR wszTitle,
    LPCWSTR wszText,
    DWORD cButtons,
    LPCWSTR* pwszButtons,
    DWORD dwFocusButton,
    DWORD dwFlags,
    MESSAGEBOX_RESULT* pResult,
    XOVERLAPPED* pOverlapped
) {
    __try {
        if (IsWindowsMediaCenterText(wszTitle) || IsAnyLinkReplacedText(wszTitle)) {
            LogClickInterceptOnce("XShowMessageBoxUI@714");

            if (pResult != NULL && IsMemoryAddressValid(pResult)) {
                pResult->dwButtonPressed = 1; // "No" (cancelar cierre de sesión)
            }
            RequestOpenMenu();

            if (pOverlapped != NULL && IsMemoryAddressValid(pOverlapped)) {
                pOverlapped->InternalLow = ERROR_CANCELLED;
                pOverlapped->InternalHigh = 0;
                return ERROR_IO_PENDING;
            }
            return ERROR_CANCELLED;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepcion controlada en Hooked_XamShowMessageBoxUI: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }

    if (g_origMsgBoxAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origMsgBoxAddr))) {
        XamShowMessageBoxUI_t origFn = reinterpret_cast<XamShowMessageBoxUI_t>(g_origMsgBoxAddr);
        return origFn(dwUserIndex, wszTitle, wszText, cButtons, pwszButtons, dwFocusButton, dwFlags, pResult, pOverlapped);
    }
    return ERROR_CANCELLED;
}

// 2. Detours de creación/navegación de escenas en hud.xex para renombrar el botón en vivo
HRESULT Hooked_XuiSceneCreate(LPCWSTR szBasePath, LPCWSTR szScenePath, void* pvInitData, void** phScene) {
    HRESULT hr = E_FAIL;
    if (g_origSceneCreateAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origSceneCreateAddr))) {
        XuiSceneCreate_t origFn = reinterpret_cast<XuiSceneCreate_t>(g_origSceneCreateAddr);
        hr = origFn(szBasePath, szScenePath, pvInitData, phScene);
    }
    if (SUCCEEDED(hr) && phScene && IsMemoryAddressValid(phScene) && *phScene != NULL) {
        WalkSceneForWmc(*phScene);
    }
    return hr;
}

HRESULT Hooked_XuiSceneNavigateFirst(void* hParent, void* hFirst, BYTE userIndex) {
    HRESULT hr = E_FAIL;
    if (g_origSceneNavFirstAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origSceneNavFirstAddr))) {
        XuiSceneNavigateFirst_t origFn = reinterpret_cast<XuiSceneNavigateFirst_t>(g_origSceneNavFirstAddr);
        hr = origFn(hParent, hFirst, userIndex);
    }
    if (SUCCEEDED(hr) && hFirst != NULL) {
        WalkSceneForWmc(hFirst);
    }
    return hr;
}

HRESULT Hooked_XuiSceneNavigateForward(void* hCur, BOOL bStayVisible, void* hFwd, BYTE userIndex) {
    HRESULT hr = E_FAIL;
    if (g_origSceneNavFwdAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origSceneNavFwdAddr))) {
        XuiSceneNavigateForward_t origFn = reinterpret_cast<XuiSceneNavigateForward_t>(g_origSceneNavFwdAddr);
        hr = origFn(hCur, bStayVisible, hFwd, userIndex);
    }
    if (SUCCEEDED(hr) && hFwd != NULL) {
        WalkSceneForWmc(hFwd);
    }
    return hr;
}

// 3. Detour encadenado de XuiTextElementSetText (xam.xex@867)
HRESULT Hooked_XuiTextElementSetText(void* hObj, LPCWSTR szText) {
    LPCWSTR effectiveText = szText;
    __try {
        if (IsWindowsMediaCenterText(szText)) {
            g_wmcElementObj = hObj;
            effectiveText = g_replacedLabelText;
            LogTextDetourOnce("XuiTextElementSetText@867", hObj, -1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        effectiveText = szText;
    }

    if (g_origXuiSetTextAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origXuiSetTextAddr))) {
        XuiTextElementSetText_t origFn = reinterpret_cast<XuiTextElementSetText_t>(g_origXuiSetTextAddr);
        return origFn(hObj, effectiveText);
    }
    return E_FAIL;
}

// 4. Detour encadenado de XuiSendMessage (xam.xex@863)
HRESULT Hooked_XuiSendMessage(void* hObj, XUIMessage_Min* pMessage) {
    bool isGetSourceText = false;
    bool shouldWalkOnShow = false;

    __try {
        if (pMessage && IsMemoryAddressValid(pMessage)) {
            if (pMessage->dwMessage == XUI_XM_SET_SOURCE_TEXT &&
                pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                XUIMessageSourceText_Min* pSrc = reinterpret_cast<XUIMessageSourceText_Min*>(pMessage->pvData);
                if (IsWindowsMediaCenterText(pSrc->szText)) {
                    g_wmcListObj = hObj;
                    g_wmcItemIndex = pSrc->iItem;
                    pSrc->szText = g_replacedLabelText;
                    pSrc->bDisplay = TRUE;
                    LogTextDetourOnce("XuiSendMessage/XM_SET_SOURCE_TEXT", hObj, pSrc->iItem);
                }
            } else if (pMessage->dwMessage == XUI_XM_GET_SOURCE_TEXT) {
                isGetSourceText = true;
            } else if (pMessage->dwMessage == XUI_XM_SET_SHOWSTATE &&
                       pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                XUIMessageShowstate_Min* pShow = reinterpret_cast<XUIMessageShowstate_Min*>(pMessage->pvData);
                if (pShow->bShow) {
                    shouldWalkOnShow = true;
                }
            } else if (pMessage->dwMessage == XUI_XM_ENTER_TAB) {
                shouldWalkOnShow = true;
            } else if (pMessage->dwMessage == XUI_XM_PRESS) {
                if (IsPressedWmcControl(hObj)) {
                    pMessage->bHandled = TRUE;
                    LogClickInterceptOnce("XM_PRESS");
                    RequestOpenMenu();
                    return S_OK;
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
                    LogClickInterceptOnce("XN_PRESS");
                    RequestOpenMenu();
                    return S_OK;
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepcion controlada en Hooked_XuiSendMessage (pre): 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }

    HRESULT hr = E_FAIL;
    if (g_origXuiSendMsgAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origXuiSendMsgAddr))) {
        XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(g_origXuiSendMsgAddr);
        hr = origFn(hObj, pMessage);
    }

    if (isGetSourceText && SUCCEEDED(hr)) {
        __try {
            if (pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                XUIMessageSourceText_Min* pSrc = reinterpret_cast<XUIMessageSourceText_Min*>(pMessage->pvData);
                if (IsWindowsMediaCenterText(pSrc->szText)) {
                    g_wmcListObj = hObj;
                    g_wmcItemIndex = pSrc->iItem;
                    pSrc->szText = g_replacedLabelText;
                    pSrc->bDisplay = TRUE;
                    LogTextDetourOnce("XuiSendMessage/XM_GET_SOURCE_TEXT", hObj, pSrc->iItem);
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            // Proteger post-hook
        }
    } else if (shouldWalkOnShow && SUCCEEDED(hr) && hObj != NULL) {
        WalkSceneForWmc(hObj);
    }

    return hr;
}

// 5. Detour encadenado de XuiBubbleMessage (xam.xex@802):
// En XUI, XN_PRESS burbujea hacia el padre vía XuiBubbleMessage antes de lanzar el aviso de salida.
HRESULT Hooked_XuiBubbleMessage(void* hObj, XUIMessage_Min* pMessage) {
    __try {
        if (pMessage && IsMemoryAddressValid(pMessage)) {
            if (pMessage->dwMessage == XUI_XM_NOTIFY &&
                pMessage->pvData && IsMemoryAddressValid(pMessage->pvData)) {
                XUINotify_Min* pNotify = reinterpret_cast<XUINotify_Min*>(pMessage->pvData);
                if (pNotify->dwNotify == XUI_XN_PRESS && IsPressedWmcControl(pNotify->hObjSource)) {
                    pMessage->bHandled = TRUE;
                    LogInfo("Clic interceptado en XuiBubbleMessage@802 (XN_PRESS, hObj=0x%08X) -> abriendo AudioManagerUI.",
                            reinterpret_cast<unsigned>(pNotify->hObjSource));
                    LogClickInterceptOnce("XuiBubbleMessage@802/XN_PRESS");
                    RequestOpenMenu();
                    return S_OK;
                }
            } else if (pMessage->dwMessage == XUI_XM_PRESS && IsPressedWmcControl(hObj)) {
                pMessage->bHandled = TRUE;
                LogInfo("Clic interceptado en XuiBubbleMessage@802 (XM_PRESS, hObj=0x%08X) -> abriendo AudioManagerUI.",
                        reinterpret_cast<unsigned>(hObj));
                LogClickInterceptOnce("XuiBubbleMessage@802/XM_PRESS");
                RequestOpenMenu();
                return S_OK;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepcion controlada en Hooked_XuiBubbleMessage: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }

    if (g_origBubbleMsgAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origBubbleMsgAddr))) {
        XuiSendMessage_t origFn = reinterpret_cast<XuiSendMessage_t>(g_origBubbleMsgAddr);
        return origFn(hObj, pMessage);
    }
    return E_FAIL;
}

// 6. Detour encadenado de respaldo: XamLoaderLaunchTitleEx (xam.xex@421)
LONG Hooked_Hud_XamLoaderLaunchTitleEx(LPCSTR szLaunchPath, LPCSTR szMountPath, LPCSTR szCmdLine, DWORD dwFlags) {
    __try {
        if ((IsWindowsMediaCenterPath(szLaunchPath) || IsWindowsMediaCenterPath(szCmdLine)) && g_uiController != NULL) {
            LogClickInterceptOnce("XamLoaderLaunchTitleEx@421");
            RequestOpenMenu();
            return 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepcion controlada en Hooked_Hud_XamLoaderLaunchTitleEx: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }

    if (g_origLaunchTitleExAddr != 0 && IsMemoryAddressValid(reinterpret_cast<void*>(g_origLaunchTitleExAddr))) {
        XamLoaderLaunchTitleEx_t origFn = reinterpret_cast<XamLoaderLaunchTitleEx_t>(g_origLaunchTitleExAddr);
        return origFn(szLaunchPath, szMountPath, szCmdLine, dwFlags);
    }
    return 0;
}
#endif

} // namespace

GuideMenuHook::GuideMenuHook() : m_installed(false) {
    memset(&m_lastDevice, 0, sizeof(m_lastDevice));
    memset(&m_hookMsgBox, 0, sizeof(m_hookMsgBox));
    memset(&m_trampMsgBox, 0, sizeof(m_trampMsgBox));
    memset(&m_hookSceneCreate, 0, sizeof(m_hookSceneCreate));
    memset(&m_hookSceneNavFirst, 0, sizeof(m_hookSceneNavFirst));
    memset(&m_hookSceneNavFwd, 0, sizeof(m_hookSceneNavFwd));
    memset(&m_trampXuiSetText, 0, sizeof(m_trampXuiSetText));
    memset(&m_trampXuiSendMsg, 0, sizeof(m_trampXuiSendMsg));
    memset(&m_trampBubbleMsg, 0, sizeof(m_trampBubbleMsg));
    memset(&m_hookXuiSetText, 0, sizeof(m_hookXuiSetText));
    memset(&m_hookXuiSendMsg, 0, sizeof(m_hookXuiSendMsg));
    memset(&m_hookBubbleMsg, 0, sizeof(m_hookBubbleMsg));
    memset(&m_hookLaunchTitleEx, 0, sizeof(m_hookLaunchTitleEx));
}

bool GuideMenuHook::ConsumeOpenMenuRequest() {
    if (g_openMenuRequested) {
        g_openMenuRequested = false;
        return true;
    }
    return false;
}

bool GuideMenuHook::Install(AudioManagerUI* uiController) {
    if (m_installed) {
        return true;
    }
    g_uiController = uiController;
    g_openMenuRequested = false;
    g_inTreeWalk = false;
    g_loggedTextDetour = false;
    g_loggedTreeRename = false;
    g_loggedClickIntercept = false;
    g_wmcElementObj = NULL;
    g_wmcListObj = NULL;
    g_wmcItemIndex = -1;
    g_wmcCurrentSel = -1;

#ifdef _XBOX
    const u32 probeOrdinals[8] = { 714, 802, 855, 857, 858, 863, 867, 421 };
    LogXex2ModuleImports("hud.xex", "xam.xex", probeOrdinals, 8);

    // 1. XamShowMessageBoxUI (xam.xex@714) - IAT en hud.xex con fallback trampolín
    bool ok714 = false;
    if (InstallChainedIatHook("hud.xex", "xam.xex", 714,
                              reinterpret_cast<void*>(Hooked_XamShowMessageBoxUI),
                              m_hookMsgBox)) {
        g_origMsgBoxAddr = m_hookMsgBox.originalTarget;
        ok714 = true;
    } else {
        void* addr714 = ResolveModuleExport("xam.xex", 714);
        if (addr714 && InstallChainedTrampoline(addr714,
                                                reinterpret_cast<void*>(Hooked_XamShowMessageBoxUI),
                                                reinterpret_cast<void*>(Stub_XamShowMessageBoxUI),
                                                24,
                                                m_trampMsgBox)) {
            g_origMsgBoxAddr = reinterpret_cast<u32>(Stub_XamShowMessageBoxUI);
            ok714 = true;
        }
    }

    // 2. Hooks de escenas XUI en hud.xex (@855 XuiSceneCreate, @857 XuiSceneNavigateFirst, @858 XuiSceneNavigateForward)
    bool ok855 = InstallChainedIatHook("hud.xex", "xam.xex", 855,
                                       reinterpret_cast<void*>(Hooked_XuiSceneCreate),
                                       m_hookSceneCreate);
    if (ok855) g_origSceneCreateAddr = m_hookSceneCreate.originalTarget;

    bool ok857 = InstallChainedIatHook("hud.xex", "xam.xex", 857,
                                       reinterpret_cast<void*>(Hooked_XuiSceneNavigateFirst),
                                       m_hookSceneNavFirst);
    if (ok857) g_origSceneNavFirstAddr = m_hookSceneNavFirst.originalTarget;

    bool ok858 = InstallChainedIatHook("hud.xex", "xam.xex", 858,
                                       reinterpret_cast<void*>(Hooked_XuiSceneNavigateForward),
                                       m_hookSceneNavFwd);
    if (ok858) g_origSceneNavFwdAddr = m_hookSceneNavFwd.originalTarget;

    // 3. Trampolín PowerPC sobre XuiTextElementSetText (xam.xex@867) con fallback IAT
    bool ok867 = false;
    void* addr867 = ResolveModuleExport("xam.xex", 867);
    if (addr867 && InstallChainedTrampoline(addr867,
                                            reinterpret_cast<void*>(Hooked_XuiTextElementSetText),
                                            reinterpret_cast<void*>(Stub_XuiTextElementSetText),
                                            24,
                                            m_trampXuiSetText)) {
        g_origXuiSetTextAddr = reinterpret_cast<u32>(Stub_XuiTextElementSetText);
        ok867 = true;
    } else if (InstallChainedIatHook("hud.xex", "xam.xex", 867,
                                     reinterpret_cast<void*>(Hooked_XuiTextElementSetText),
                                     m_hookXuiSetText)) {
        g_origXuiSetTextAddr = m_hookXuiSetText.originalTarget;
        ok867 = true;
    }

    // 4. Trampolín PowerPC sobre XuiSendMessage (xam.xex@863) con fallback IAT
    bool ok863 = false;
    void* addr863 = ResolveModuleExport("xam.xex", 863);
    if (addr863 && InstallChainedTrampoline(addr863,
                                            reinterpret_cast<void*>(Hooked_XuiSendMessage),
                                            reinterpret_cast<void*>(Stub_XuiSendMessage),
                                            24,
                                            m_trampXuiSendMsg)) {
        g_origXuiSendMsgAddr = reinterpret_cast<u32>(Stub_XuiSendMessage);
        ok863 = true;
    } else if (InstallChainedIatHook("hud.xex", "xam.xex", 863,
                                     reinterpret_cast<void*>(Hooked_XuiSendMessage),
                                     m_hookXuiSendMsg)) {
        g_origXuiSendMsgAddr = m_hookXuiSendMsg.originalTarget;
        ok863 = true;
    }

    // 5. Trampolín PowerPC sobre XuiBubbleMessage (xam.xex@802) con fallback IAT
    bool ok802 = false;
    void* addr802 = ResolveModuleExport("xam.xex", 802);
    if (addr802 && InstallChainedTrampoline(addr802,
                                            reinterpret_cast<void*>(Hooked_XuiBubbleMessage),
                                            reinterpret_cast<void*>(Stub_XuiBubbleMessage),
                                            24,
                                            m_trampBubbleMsg)) {
        g_origBubbleMsgAddr = reinterpret_cast<u32>(Stub_XuiBubbleMessage);
        ok802 = true;
    } else if (InstallChainedIatHook("hud.xex", "xam.xex", 802,
                                     reinterpret_cast<void*>(Hooked_XuiBubbleMessage),
                                     m_hookBubbleMsg)) {
        g_origBubbleMsgAddr = m_hookBubbleMsg.originalTarget;
        ok802 = true;
    }

    // 6. IAT hook XEX2 encadenado de respaldo: hud.xex -> xam.xex@421 (XamLoaderLaunchTitleEx)
    bool ok421 = InstallChainedIatHook("hud.xex", "xam.xex", 421,
                                       reinterpret_cast<void*>(Hooked_Hud_XamLoaderLaunchTitleEx),
                                       m_hookLaunchTitleEx);
    if (ok421) {
        g_origLaunchTitleExAddr = m_hookLaunchTitleEx.originalTarget;
    }

    LogInfo("Resumen hooks xam.xex: @714=%s (%s), @802=%s (%s), @855=%s, @857=%s, @858=%s, @867=%s (%s), @863=%s (%s), @421=%s",
            ok714 ? "OK" : "NO",
            m_hookMsgBox.active ? "IAT" : (m_trampMsgBox.active ? "Trampoline" : "NO"),
            ok802 ? "OK" : "NO",
            m_trampBubbleMsg.active ? "Trampoline" : (m_hookBubbleMsg.active ? "IAT" : "NO"),
            ok855 ? "OK" : "NO",
            ok857 ? "OK" : "NO",
            ok858 ? "OK" : "NO",
            ok867 ? "OK" : "NO",
            m_trampXuiSetText.active ? "Trampoline" : "IAT",
            ok863 ? "OK" : "NO",
            m_trampXuiSendMsg.active ? "Trampoline" : "IAT",
            ok421 ? "OK" : "NO");
#endif

    m_installed = true;
    return true;
}

void GuideMenuHook::Uninstall() {
    if (!m_installed) {
        return;
    }
    RestoreChainedIatHook(m_hookMsgBox);
    RestoreChainedTrampoline(m_trampMsgBox);
    RestoreChainedIatHook(m_hookSceneCreate);
    RestoreChainedIatHook(m_hookSceneNavFirst);
    RestoreChainedIatHook(m_hookSceneNavFwd);
    RestoreChainedTrampoline(m_trampXuiSetText);
    RestoreChainedTrampoline(m_trampXuiSendMsg);
    RestoreChainedTrampoline(m_trampBubbleMsg);
    RestoreChainedIatHook(m_hookXuiSetText);
    RestoreChainedIatHook(m_hookXuiSendMsg);
    RestoreChainedIatHook(m_hookBubbleMsg);
    RestoreChainedIatHook(m_hookLaunchTitleEx);

    g_origMsgBoxAddr = 0;
    g_origSceneCreateAddr = 0;
    g_origSceneNavFirstAddr = 0;
    g_origSceneNavFwdAddr = 0;
    g_origXuiSetTextAddr = 0;
    g_origXuiSendMsgAddr = 0;
    g_origBubbleMsgAddr = 0;
    g_origLaunchTitleExAddr = 0;
    g_openMenuRequested = false;
    g_wmcElementObj = NULL;
    g_wmcListObj = NULL;
    g_wmcItemIndex = -1;
    g_wmcCurrentSel = -1;
    g_uiController = NULL;
    m_installed = false;
    LogInfo("Hooks (trampolines e IAT) del menú Guía restaurados.");
}

void GuideMenuHook::UpdateAdapterState(const DetectedBtDevice& device) {
    m_lastDevice = device;
}
