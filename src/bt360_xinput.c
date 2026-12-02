#include "bt360_xinput.h"
#include "bt360_remap.h"
#include "bt360_detour.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include <string.h>

/*
 * Verified Xbox 360 virtual XInput injection:
 * - xboxkrnl ord 486: XInputdReadState(dwDeviceContext, pdwPacketNumber, pInputData, pfUnk)
 * - xam.xex  ord 401: XamInputGetState(dwUserIndex, dwFlags, pState)
 * - xam.xex  ord 402: XamInputSetState(dwUserIndex, dwFlags, pVibration, amp, freq, off)
 * - xam.xex  ord 685: XamInputGetCapabilitiesEx(unk, dwUserIndex, dwFlags, pCapsEx)
 * - xam.xex  ord 656: XNotifyQueueUI(type, userIndex, priority, wszText, context)
 * - xam.xex  ord 1286: XamInputSendXenonButtonPress(dwUserIndex)
 * - XamUserBindDeviceCallback: retail 17559 0x816D9060 / devkit 17489 0x817A34B8 (verified by signature!)
 */

#define BT_VIRTUAL_CTX_BASE    0x10000008u
#define BT_VIRTUAL_UID_BASE    0xB7360100u

#define XNOTIFY_TYPE_PREFERRED_REVIEW 14u /* Standard XNotify toast — requires ZERO XAM patch! */

typedef struct _XINPUT_CAPABILITIES_EX_K {
    BYTE             Type;
    BYTE             SubType;
    WORD             Flags;
    XINPUT_GAMEPAD   Gamepad;
    XINPUT_VIBRATION Vibration;
    DWORD            unk1;
    DWORD            unk2;
    DWORD            unk3;
} XINPUT_CAPABILITIES_EX_K;

typedef NTSTATUS (*FN_XINPUTD_READ_STATE)(DWORD dwDeviceContext, PDWORD pdwPacketNumber, PXINPUT_GAMEPAD pInputData, PBOOL pfUnk);
typedef DWORD    (*FN_XAM_INPUT_GET_STATE)(DWORD dwUserIndex, DWORD dwFlags, XINPUT_STATE* pState);
typedef DWORD    (*FN_XAM_INPUT_SET_STATE)(DWORD dwUserIndex, DWORD dwFlags, XINPUT_VIBRATION* pVib, BYTE bAmp, BYTE bFreq, BYTE bOff);
typedef DWORD    (*FN_XAM_INPUT_GET_CAPS_EX)(DWORD unk, DWORD dwUserIndex, DWORD dwFlags, XINPUT_CAPABILITIES_EX_K* pCaps);
typedef VOID     (*FN_XNOTIFY_QUEUE_UI)(DWORD type, DWORD userIndex, DWORD priority, LPCWSTR text, ULONGLONG context);
typedef DWORD    (*FN_XAM_SEND_XENON_BTN)(DWORD dwUserIndex);
typedef int      (*FN_XAM_USER_BIND_DEVICE)(DWORD controllerId, DWORD deviceContext, BYTE category, BYTE disconnect, BYTE* outUserIndex);

typedef struct _BT_VIRTUAL_PAD {
    volatile BOOL  active;
    uint8_t        userIndex;
    uint8_t        isUsb;
    uint8_t        padType;
    uint8_t        deviceId[6];
    char           name[BT360_IPC_NAME_LEN];
    DWORD          deviceContext;
    DWORD          packetNumber;
    XINPUT_GAMEPAD rawState;
    BOOL           rawGuide;
    XINPUT_GAMEPAD state;
    BOOL           guidePressed;
    DWORD          lastGuideTick;
    uint8_t        rumbleLeft;
    uint8_t        rumbleRight;
    volatile BOOL  rumbleDirty;
    BOOL           testRumbleActive;
    DWORD          testRumbleEndTick;
} BT_VIRTUAL_PAD;

static BT_VIRTUAL_PAD g_pads[BT360_MAX_VIRTUAL_PADS];
static ULONG          g_padLock = 0;

static BT_DETOUR g_detourReadState;
static BT_DETOUR g_detourGetCaps;
static BT_DETOUR g_detourSetState;

static FN_XAM_INPUT_GET_STATE  g_fnXamInputGetState = NULL;
static FN_XNOTIFY_QUEUE_UI     g_fnXNotifyQueueUI   = NULL;
static FN_XAM_SEND_XENON_BTN   g_fnSendXenonBtn     = NULL;
static FN_XAM_USER_BIND_DEVICE g_fnUserBindDevice   = NULL;
static BOOL                    g_xinputReady        = FALSE;

/* Quick-scan combo state: LB + RB + BACK held >= 2000 ms */
static DWORD g_comboStartTick = 0;
static BOOL  g_comboTriggered = FALSE;

/* Global in-game audio hotkey repeat state: LB + RB + DPAD_UP/DOWN/LEFT/RIGHT */
static DWORD g_volHotkeyLastTick = 0;
static BOOL  g_muteComboHeld     = FALSE;

static int find_slot_by_user(DWORD userIndex) {
    int i;
    for (i = 0; i < (int)BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_pads[i].active && g_pads[i].userIndex == (uint8_t)userIndex) {
            return i;
        }
    }
    return -1;
}

/* Verify XamUserBindDeviceCallback signature: 7C 8B 23 78 | 7C A4 2B 78 | 54 CA 06 3F */
static BOOL check_bind_sig(DWORD addr) {
    const uint32_t* p = (const uint32_t*)(uintptr_t)addr;
    return (p[0] == 0x7C8B2378u && p[1] == 0x7CA42B78u && p[2] == 0x54CA063Fu) ? TRUE : FALSE;
}

static FN_XAM_USER_BIND_DEVICE locate_xam_bind_callback(VOID) {
    DWORD addr;

    /* Fast path: exact verified 17559 retail & 17489 devkit addresses */
    if (check_bind_sig(0x816D9060u)) {
        BtLog_Printf("XAM: XamUserBindDeviceCallback verificado en 0x816D9060 (retail 17559)");
        return (FN_XAM_USER_BIND_DEVICE)(uintptr_t)0x816D9060u;
    }
    if (check_bind_sig(0x817A34B8u)) {
        BtLog_Printf("XAM: XamUserBindDeviceCallback verificado en 0x817A34B8 (devkit 17489)");
        return (FN_XAM_USER_BIND_DEVICE)(uintptr_t)0x817A34B8u;
    }

    /* Fallback scan inside xam.xex .text range */
    for (addr = 0x81680000u; addr < 0x817F0000u; addr += 4u) {
        if (check_bind_sig(addr)) {
            BtLog_Printf("XAM: XamUserBindDeviceCallback encontrado por firma en 0x%08lX", (unsigned long)addr);
            return (FN_XAM_USER_BIND_DEVICE)(uintptr_t)addr;
        }
    }

    BtLog_Printf("XAM WARN: No se encontro firma de XamUserBindDeviceCallback!");
    return NULL;
}

/* --- Hooks (NEVER touch CRT; native Xbox 360 controllers pass straight through!) --- */
static NTSTATUS Hook_XInputdReadState(DWORD dwDeviceContext, PDWORD pdwPacketNumber, PXINPUT_GAMEPAD pInputData, PBOOL pfUnk) {
    FN_XINPUTD_READ_STATE orig = (FN_XINPUTD_READ_STATE)(uintptr_t)g_detourReadState.trampoline;

    /*
     * CRITICAL SAFETY BARRIER:
     * NEVER pass ANY synthetic BT360 deviceContext [0x10000008..0x1000000B] to xboxkrnl!XInputdReadState!
     * If a slot was just detached (active == FALSE) while XAM/Aurora still polls its cached context,
     * falling through to orig(0x10000008) causes an immediate kernel DSI crash / hard console freeze!
     */
    if (dwDeviceContext >= BT_VIRTUAL_CTX_BASE &&
        dwDeviceContext <  BT_VIRTUAL_CTX_BASE + BT360_MAX_VIRTUAL_PADS) {
        int            slot = (int)(dwDeviceContext - BT_VIRTUAL_CTX_BASE);
        KIRQL          oldIrql;
        BOOL           isActive;
        XINPUT_GAMEPAD localState;
        DWORD          pktNum = 0;
        BOOL           fireGuide = FALSE;
        uint8_t        userIdx = 0;

        memset(&localState, 0, sizeof(localState));

        if (pInputData == NULL) {
            return (NTSTATUS)0xC000000DL; /* STATUS_INVALID_PARAMETER */
        }

        oldIrql  = KfAcquireSpinLock(&g_padLock);
        isActive = g_pads[slot].active;
        if (isActive) {
            localState = g_pads[slot].state;
            pktNum     = ++g_pads[slot].packetNumber;
            userIdx    = g_pads[slot].userIndex;
            if (g_pads[slot].guidePressed && !BtRemap_GetBypass()) {
                DWORD now = GetTickCount();
                if (now - g_pads[slot].lastGuideTick >= 1000u) {
                    g_pads[slot].lastGuideTick = now;
                    fireGuide = TRUE;
                }
            }
        }
        KfReleaseSpinLock(&g_padLock, oldIrql);

        if (!isActive) {
            return (NTSTATUS)0xC000009DL; /* STATUS_DEVICE_NOT_CONNECTED */
        }

        *pInputData = localState;
        if (pdwPacketNumber != NULL) {
            *pdwPacketNumber = pktNum;
        }
        if (pfUnk != NULL) {
            *pfUnk = FALSE;
        }
        if (fireGuide && g_fnSendXenonBtn != NULL) {
            g_fnSendXenonBtn(userIdx);
        }
        return STATUS_SUCCESS;
    }

    return orig(dwDeviceContext, pdwPacketNumber, pInputData, pfUnk);
}

static DWORD Hook_XamInputGetCapabilitiesEx(DWORD unk, DWORD dwUserIndex, DWORD dwFlags, XINPUT_CAPABILITIES_EX_K* pCaps) {
    FN_XAM_INPUT_GET_CAPS_EX orig = (FN_XAM_INPUT_GET_CAPS_EX)(uintptr_t)g_detourGetCaps.trampoline;
    DWORD user = ((dwUserIndex & 0xFFu) == 0xFFu) ? 0u : (dwUserIndex & 3u);
    int   slot = find_slot_by_user(user);

    /* Intercept virtual BT controllers BEFORE orig() so XAM never passes synthetic ctx to xboxkrnl */
    if (slot >= 0) {
        if (pCaps == NULL) {
            return ERROR_INVALID_PARAMETER;
        }
        memset(pCaps, 0, sizeof(*pCaps));
        pCaps->Type                       = XINPUT_DEVTYPE_GAMEPAD;
        pCaps->SubType                    = XINPUT_DEVSUBTYPE_GAMEPAD;
        pCaps->Flags                      = 0;
        pCaps->Gamepad.wButtons           = 0xF3FFu;
        pCaps->Gamepad.bLeftTrigger       = 0xFFu;
        pCaps->Gamepad.bRightTrigger      = 0xFFu;
        pCaps->Gamepad.sThumbLX           = (SHORT)-64;
        pCaps->Gamepad.sThumbLY           = (SHORT)-64;
        pCaps->Gamepad.sThumbRX           = (SHORT)-64;
        pCaps->Gamepad.sThumbRY           = (SHORT)-64;
        pCaps->Vibration.wLeftMotorSpeed  = 0xFF00u;
        pCaps->Vibration.wRightMotorSpeed = 0xFF00u;
        return ERROR_SUCCESS;
    }

    return orig(unk, dwUserIndex, dwFlags, pCaps);
}

static DWORD Hook_XamInputSetState(DWORD dwUserIndex, DWORD dwFlags, XINPUT_VIBRATION* pVib, BYTE bAmp, BYTE bFreq, BYTE bOff) {
    FN_XAM_INPUT_SET_STATE orig = (FN_XAM_INPUT_SET_STATE)(uintptr_t)g_detourSetState.trampoline;
    DWORD user = ((dwUserIndex & 0xFFu) == 0xFFu) ? 0u : (dwUserIndex & 3u);
    int   slot = find_slot_by_user(user);

    /* Capture rumble BEFORE orig() for virtual BT controllers (native Xbox 360 pads pass straight through) */
    if (slot >= 0) {
        if (pVib != NULL) {
            KIRQL   oldIrql;
            uint8_t left  = (uint8_t)(pVib->wLeftMotorSpeed >> 8);
            uint8_t right = (uint8_t)(pVib->wRightMotorSpeed >> 8);
            oldIrql = KfAcquireSpinLock(&g_padLock);
            if (g_pads[slot].rumbleLeft != left || g_pads[slot].rumbleRight != right) {
                g_pads[slot].rumbleLeft  = left;
                g_pads[slot].rumbleRight = right;
                g_pads[slot].rumbleDirty = TRUE;
            }
            KfReleaseSpinLock(&g_padLock, oldIrql);
        }
        return ERROR_SUCCESS;
    }

    return orig(dwUserIndex, dwFlags, pVib, bAmp, bFreq, bOff);
}

/* Integrated UsbdSecPatch (InvoxiPlayGames): lets wired 3rd-party XInput USB controllers work natively with rumble */
static VOID apply_usbd_sec_patch(HANDLE hKrnl) {
    PVOID   pUsbdAuth = NULL;
    uint32_t* pCode;
    BOOL    isDevkit;
    WORD    build = (XboxKrnlVersion != NULL) ? XboxKrnlVersion->Build : 0;

    if (build >= 13604u && NT_SUCCESS(XexGetProcedureAddress(hKrnl, 745u, &pUsbdAuth)) && pUsbdAuth != NULL) {
        pCode = (uint32_t*)pUsbdAuth;
        pCode[0] = 0x38600001u; /* li r3, 1 */
        pCode[1] = 0x4E800020u; /* blr      */
        BtDetour_FlushRange(pCode, 2u);
        BtLog_Printf("USBDSEC: UsbdIsDeviceAuthenticated (%p) parcheado -> return TRUE.", pUsbdAuth);
    }

    isDevkit = (*(volatile uint32_t*)0x8010D334u == 0u) ? TRUE : FALSE;
    if (isDevkit && build >= 17489u) {
        uint32_t* wgc  = (uint32_t*)0x801341F4u;
        uint32_t* bind = (uint32_t*)0x801331F0u;
        *wgc  = 0x48000010u; /* b +0x10 */
        *bind = 0x60000000u; /* nop     */
        BtDetour_FlushRange(wgc, 1u);
        BtDetour_FlushRange(bind, 1u);
        BtLog_Printf("USBDSEC: WgcAddDevice/WgcBindToUser devkit 17489 parcheado.");
    } else if (!isDevkit && build == 17559u) {
        uint32_t* wgc = (uint32_t*)0x800F98E0u;
        /* Verify bne cr6, +0x10 (0x409A0010) or already patched (0x48000010) before writing */
        if (*wgc == 0x409A0010u || *wgc == 0x48000010u) {
            *wgc = 0x48000010u; /* b +0x10 */
            BtDetour_FlushRange(wgc, 1u);
            BtLog_Printf("USBDSEC: WgcAddDevice retail 17559 (0x800F98E0) parcheado (mandos XInput USB de terceros OK!).");
        } else {
            BtLog_Printf("USBDSEC WARN: Opcode inesperado en 0x800F98E0 (0x%08lX), omitiendo parche Wgc.", (unsigned long)*wgc);
        }
    }
}

/* --- Public API --- */
BOOL BtXInput_Init(VOID) {
    HANDLE hKrnl = NULL;
    HANDLE hXam  = NULL;
    PVOID  pReadState = NULL;
    PVOID  pGetCaps   = NULL;
    PVOID  pSetState  = NULL;

    memset(g_pads, 0, sizeof(g_pads));
    g_padLock = 0;

    if (!NT_SUCCESS(XexGetModuleHandle("xboxkrnl.exe", &hKrnl)) || hKrnl == NULL) {
        BtLog_Printf("XINPUT ERR: No se pudo obtener handle de xboxkrnl.exe");
        return FALSE;
    }
    if (!NT_SUCCESS(XexGetModuleHandle("xam.xex", &hXam)) || hXam == NULL) {
        BtLog_Printf("XINPUT ERR: No se pudo obtener handle de xam.xex");
        return FALSE;
    }

    apply_usbd_sec_patch(hKrnl);

    XexGetProcedureAddress(hKrnl, 486u, &pReadState);
    XexGetProcedureAddress(hXam,  401u, (PVOID*)&g_fnXamInputGetState);
    XexGetProcedureAddress(hXam,  402u, &pSetState);
    XexGetProcedureAddress(hXam,  685u, &pGetCaps);
    XexGetProcedureAddress(hXam,  656u, (PVOID*)&g_fnXNotifyQueueUI);
    XexGetProcedureAddress(hXam, 1286u, (PVOID*)&g_fnSendXenonBtn);

    g_fnUserBindDevice = locate_xam_bind_callback();

    BtLog_Printf("XINPUT: ReadState=%p GetCapsEx=%p SetState=%p XNotify=%p Bind=%p",
                 pReadState, pGetCaps, pSetState,
                 (PVOID)(uintptr_t)g_fnXNotifyQueueUI,
                 (PVOID)(uintptr_t)g_fnUserBindDevice);

    if (pReadState == NULL || pGetCaps == NULL || pSetState == NULL || g_fnUserBindDevice == NULL) {
        BtLog_Printf("XINPUT ERR: Faltan simbolos requeridos; hooks desactivados por seguridad.");
        return FALSE;
    }

    if (!BtDetour_Install(&g_detourReadState, pReadState, (void*)(uintptr_t)Hook_XInputdReadState) ||
        !BtDetour_Install(&g_detourGetCaps,   pGetCaps,   (void*)(uintptr_t)Hook_XamInputGetCapabilitiesEx) ||
        !BtDetour_Install(&g_detourSetState,  pSetState,  (void*)(uintptr_t)Hook_XamInputSetState)) {
        BtLog_Printf("XINPUT ERR: Fallo instalacion de detours!");
        BtDetour_Remove(&g_detourSetState);
        BtDetour_Remove(&g_detourGetCaps);
        BtDetour_Remove(&g_detourReadState);
        return FALSE;
    }

    g_xinputReady = TRUE;
    BtLog_Printf("XINPUT: 3 hooks instalados limpiamente (XInputdReadState, GetCapabilitiesEx, SetState).");
    return TRUE;
}

int BtXInput_AttachSlot(uint8_t* outUserIndex) {
    int     slot = -1;
    int     i;
    uint8_t assignedUser = 0xFFu;
    DWORD   ctx;
    KIRQL   oldIrql;
    BOOL    physOccupied[4] = { FALSE, FALSE, FALSE, FALSE };

    if (!g_xinputReady || g_fnUserBindDevice == NULL) {
        return -1;
    }

    /* Probe which user ports (0..3) ALREADY have a real physical Xbox 360 controller so P1 is NEVER stolen! */
    if (g_fnXamInputGetState != NULL) {
        DWORD u;
        for (u = 0; u < 4u; u++) {
            if (find_slot_by_user(u) < 0) {
                XINPUT_STATE st;
                memset(&st, 0, sizeof(st));
                if (g_fnXamInputGetState(u, 0u, &st) == ERROR_SUCCESS) {
                    physOccupied[u] = TRUE;
                }
            }
        }
    }

    for (i = 0; i < (int)BT360_MAX_VIRTUAL_PADS; i++) {
        if (!g_pads[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        return -1;
    }

    ctx = BT_VIRTUAL_CTX_BASE + (DWORD)slot;
    oldIrql = KfAcquireSpinLock(&g_padLock);
    memset(&g_pads[slot], 0, sizeof(g_pads[slot]));
    g_pads[slot].deviceContext = ctx;
    g_pads[slot].userIndex     = 0xFFu;
    g_pads[slot].active        = TRUE;
    KfReleaseSpinLock(&g_padLock, oldIrql);

    g_fnUserBindDevice(BT_VIRTUAL_UID_BASE + (DWORD)slot, ctx, 0, FALSE, &assignedUser);

    if (assignedUser >= 4u || physOccupied[assignedUser]) {
        uint8_t dummyUser = 0xFFu;
        BtLog_Printf("XINPUT WARN: Puerto %u no disponible o reservado por mando fisico (P1 protegido)!",
                     (unsigned)assignedUser);
        if (assignedUser < 4u) {
            g_fnUserBindDevice(BT_VIRTUAL_UID_BASE + (DWORD)slot, ctx, 0, TRUE, &dummyUser);
        }
        oldIrql = KfAcquireSpinLock(&g_padLock);
        g_pads[slot].active = FALSE;
        KfReleaseSpinLock(&g_padLock, oldIrql);
        return -1;
    }

    oldIrql = KfAcquireSpinLock(&g_padLock);
    g_pads[slot].userIndex = assignedUser;
    KfReleaseSpinLock(&g_padLock, oldIrql);

    if (outUserIndex) {
        *outUserIndex = assignedUser;
    }
    BtLog_Printf("XINPUT: Mando virtual slot=%d vinculado a Jugador %u (ctx=0x%08lX)",
                 slot, (unsigned)(assignedUser + 1u), (unsigned long)ctx);
    return slot;
}

VOID BtXInput_DetachSlot(int slot) {
    DWORD   ctx;
    KIRQL   oldIrql;
    uint8_t dummyUser = 0xFFu;

    if (slot < 0 || slot >= (int)BT360_MAX_VIRTUAL_PADS || !g_pads[slot].active) {
        return;
    }

    ctx = g_pads[slot].deviceContext;
    if (g_fnUserBindDevice != NULL) {
        /* NEVER pass NULL as param 5 (pAssignedUser): XamUserBindDeviceCallback writes to it! */
        g_fnUserBindDevice(BT_VIRTUAL_UID_BASE + (DWORD)slot, ctx, 0, TRUE, &dummyUser);
    }

    oldIrql = KfAcquireSpinLock(&g_padLock);
    memset(&g_pads[slot], 0, sizeof(g_pads[slot]));
    KfReleaseSpinLock(&g_padLock, oldIrql);

    BtLog_Printf("XINPUT: Mando virtual slot=%d desvinculado de XAM (user=%u).", slot, (unsigned)dummyUser);
}

VOID BtXInput_SetSlotMeta(int slot, const uint8_t deviceId[6], BOOL isUsb, uint8_t padType, const char* name) {
    KIRQL oldIrql;
    if (slot < 0 || slot >= (int)BT360_MAX_VIRTUAL_PADS) {
        return;
    }
    oldIrql = KfAcquireSpinLock(&g_padLock);
    if (g_pads[slot].active) {
        g_pads[slot].isUsb   = isUsb ? 1u : 0u;
        g_pads[slot].padType = padType;
        if (deviceId != NULL) {
            memcpy(g_pads[slot].deviceId, deviceId, 6u);
        } else {
            memset(g_pads[slot].deviceId, 0, 6u);
        }
        memset(g_pads[slot].name, 0, sizeof(g_pads[slot].name));
        if (name != NULL && name[0] != '\0') {
            size_t len = strlen(name);
            if (len >= BT360_IPC_NAME_LEN) len = BT360_IPC_NAME_LEN - 1u;
            memcpy(g_pads[slot].name, name, len);
        }
    }
    KfReleaseSpinLock(&g_padLock, oldIrql);
}

VOID BtXInput_UpdateState(int slot, const XINPUT_GAMEPAD* gamepad, BOOL guidePressed) {
    KIRQL          oldIrql;
    uint8_t        devId[6];
    XINPUT_GAMEPAD mapped;
    BOOL           mappedGuide = FALSE;

    if (slot < 0 || slot >= (int)BT360_MAX_VIRTUAL_PADS || gamepad == NULL) {
        return;
    }

    oldIrql = KfAcquireSpinLock(&g_padLock);
    if (!g_pads[slot].active) {
        KfReleaseSpinLock(&g_padLock, oldIrql);
        return;
    }
    memcpy(devId, g_pads[slot].deviceId, 6u);
    KfReleaseSpinLock(&g_padLock, oldIrql);

    /* O(1) remap (including Guide button!) before XInputdReadState */
    BtRemap_Apply(devId, gamepad, guidePressed, &mapped, &mappedGuide);

    oldIrql = KfAcquireSpinLock(&g_padLock);
    if (g_pads[slot].active) {
        g_pads[slot].rawState     = *gamepad;
        g_pads[slot].rawGuide     = guidePressed;
        g_pads[slot].state        = mapped;
        g_pads[slot].guidePressed = mappedGuide;
        g_pads[slot].packetNumber++;
    }
    KfReleaseSpinLock(&g_padLock, oldIrql);
}

VOID BtXInput_GetActivePorts(BT360_IPC_PORT_INFO outPorts[4]) {
    KIRQL oldIrql;
    int   i;

    if (outPorts == NULL) return;
    memset(outPorts, 0, sizeof(BT360_IPC_PORT_INFO) * 4u);
    for (i = 0; i < 4; i++) {
        outPorts[i].userIndex = (uint8_t)i;
    }

    oldIrql = KfAcquireSpinLock(&g_padLock);
    for (i = 0; i < (int)BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_pads[i].active && g_pads[i].userIndex < 4u) {
            uint8_t u = g_pads[i].userIndex;
            outPorts[u].active    = 1u;
            outPorts[u].isUsb     = g_pads[i].isUsb;
            outPorts[u].padType   = g_pads[i].padType;
            outPorts[u].userIndex = u;
            memcpy(outPorts[u].deviceId, g_pads[i].deviceId, 6u);
            memcpy(outPorts[u].name, g_pads[i].name, BT360_IPC_NAME_LEN);
        }
    }
    KfReleaseSpinLock(&g_padLock, oldIrql);

    for (i = 0; i < 4; i++) {
        if (outPorts[i].active) {
            outPorts[i].hasCustomRemap = (BtRemap_FindProfileIndex(outPorts[i].deviceId) >= 0) ? 1u : 0u;
        }
    }
}

BOOL BtXInput_GetRawPortState(DWORD userIndex, XINPUT_GAMEPAD* outRaw, XINPUT_GAMEPAD* outMapped) {
    KIRQL oldIrql;
    int   slot;

    if (userIndex >= 4u) return FALSE;

    oldIrql = KfAcquireSpinLock(&g_padLock);
    slot = find_slot_by_user(userIndex);
    if (slot >= 0) {
        if (outRaw != NULL) {
            *outRaw = g_pads[slot].rawState;
            if (g_pads[slot].rawGuide) outRaw->wButtons |= BT360_XINPUT_GUIDE_BIT;
        }
        if (outMapped != NULL) {
            *outMapped = g_pads[slot].state;
            if (g_pads[slot].guidePressed) outMapped->wButtons |= BT360_XINPUT_GUIDE_BIT;
        }
        KfReleaseSpinLock(&g_padLock, oldIrql);
        return TRUE;
    }
    KfReleaseSpinLock(&g_padLock, oldIrql);

    /* Fallback for native wired/wireless Xbox 360 controllers */
    if (g_fnXamInputGetState != NULL) {
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (g_fnXamInputGetState(userIndex, 0, &st) == ERROR_SUCCESS) {
            if (outRaw != NULL)    *outRaw    = st.Gamepad;
            if (outMapped != NULL) *outMapped = st.Gamepad;
            return TRUE;
        }
    }
    return FALSE;
}

BOOL BtXInput_TriggerTestRumble(DWORD userIndex, uint8_t left, uint8_t right, DWORD durationMs) {
    KIRQL oldIrql;
    int   slot;
    DWORD now = GetTickCount();

    if (userIndex >= 4u) return FALSE;
    if (durationMs < 100u)  durationMs = 100u;
    if (durationMs > 3000u) durationMs = 3000u;

    oldIrql = KfAcquireSpinLock(&g_padLock);
    slot = find_slot_by_user(userIndex);
    if (slot >= 0) {
        g_pads[slot].rumbleLeft        = left;
        g_pads[slot].rumbleRight       = right;
        g_pads[slot].rumbleDirty       = TRUE;
        g_pads[slot].testRumbleActive  = (left != 0u || right != 0u) ? TRUE : FALSE;
        g_pads[slot].testRumbleEndTick = now + durationMs;
        KfReleaseSpinLock(&g_padLock, oldIrql);
        return TRUE;
    }
    KfReleaseSpinLock(&g_padLock, oldIrql);

    /* Native Xbox 360 controller fallback via XamInputSetState trampoline */
    if (g_detourSetState.trampoline != NULL) {
        FN_XAM_INPUT_SET_STATE orig = (FN_XAM_INPUT_SET_STATE)(uintptr_t)g_detourSetState.trampoline;
        XINPUT_VIBRATION vib;
        vib.wLeftMotorSpeed  = (WORD)((WORD)left << 8);
        vib.wRightMotorSpeed = (WORD)((WORD)right << 8);
        return (orig(userIndex, 0, &vib, 0, 0, 0) == ERROR_SUCCESS) ? TRUE : FALSE;
    }
    return FALSE;
}

VOID BtXInput_TickTestRumble(VOID) {
    KIRQL oldIrql;
    DWORD now = GetTickCount();
    int   i;

    oldIrql = KfAcquireSpinLock(&g_padLock);
    for (i = 0; i < (int)BT360_MAX_VIRTUAL_PADS; i++) {
        if (g_pads[i].active && g_pads[i].testRumbleActive) {
            if ((int32_t)(now - g_pads[i].testRumbleEndTick) >= 0) {
                g_pads[i].testRumbleActive = FALSE;
                g_pads[i].rumbleLeft       = 0u;
                g_pads[i].rumbleRight      = 0u;
                g_pads[i].rumbleDirty      = TRUE;
            }
        }
    }
    KfReleaseSpinLock(&g_padLock, oldIrql);
}

BOOL BtXInput_ConsumeRumble(int slot, uint8_t* outLeft, uint8_t* outRight) {
    KIRQL oldIrql;
    BOOL  dirty = FALSE;
    uint8_t devId[6];
    uint8_t l = 0, r = 0;
    if (slot < 0 || slot >= (int)BT360_MAX_VIRTUAL_PADS) {
        return FALSE;
    }
    oldIrql = KfAcquireSpinLock(&g_padLock);
    if (g_pads[slot].active && g_pads[slot].rumbleDirty) {
        l = g_pads[slot].rumbleLeft;
        r = g_pads[slot].rumbleRight;
        memcpy(devId, g_pads[slot].deviceId, 6u);
        g_pads[slot].rumbleDirty = FALSE;
        dirty = TRUE;
    }
    KfReleaseSpinLock(&g_padLock, oldIrql);
    if (dirty && BtRemap_IsRumbleDisabled(devId)) {
        l = 0u;
        r = 0u;
    }
    if (dirty) {
        if (outLeft)  *outLeft  = l;
        if (outRight) *outRight = r;
    }
    return dirty;
}

VOID BtXInput_Notify(const WCHAR* message) {
    if (g_fnXNotifyQueueUI != NULL && message != NULL) {
        g_fnXNotifyQueueUI(XNOTIFY_TYPE_PREFERRED_REVIEW, XUSER_INDEX_ANY, 2u, message, 0);
    }
}

BOOL BtXInput_PollQuickScanCombo(VOID) {
    DWORD i;
    BOOL  comboDown = FALSE;
    DWORD now;
    const WORD MASK = (WORD)(XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER | XINPUT_GAMEPAD_BACK);

    if (g_fnXamInputGetState == NULL) {
        return FALSE;
    }

    for (i = 0; i < 4u; i++) {
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (g_fnXamInputGetState(i, 0, &st) == ERROR_SUCCESS) {
            if ((st.Gamepad.wButtons & MASK) == MASK) {
                comboDown = TRUE;
                break;
            }
        }
    }

    if (!comboDown) {
        g_comboStartTick = 0;
        g_comboTriggered = FALSE;
        return FALSE;
    }

    now = GetTickCount();
    if (g_comboStartTick == 0) {
        g_comboStartTick = now;
        return FALSE;
    }

    if (!g_comboTriggered && (now - g_comboStartTick) >= 2000u) {
        g_comboTriggered = TRUE;
        return TRUE;
    }
    return FALSE;
}

int BtXInput_PollAudioHotkey(VOID) {
    DWORD i;
    WORD  btns = 0;
    BOOL  anyDown = FALSE;
    DWORD now;
    const WORD MOD_MASK = (WORD)(XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER);

    if (g_fnXamInputGetState == NULL) {
        return 0;
    }

    for (i = 0; i < 4u; i++) {
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (g_fnXamInputGetState(i, 0, &st) == ERROR_SUCCESS) {
            if ((st.Gamepad.wButtons & MOD_MASK) == MOD_MASK) {
                btns = st.Gamepad.wButtons;
                anyDown = TRUE;
                break;
            }
        }
    }

    if (!anyDown) {
        g_muteComboHeld = FALSE;
        return 0;
    }

    now = GetTickCount();

    if ((btns & XINPUT_GAMEPAD_Y) != 0u) {
        if (!g_muteComboHeld) {
            g_muteComboHeld = TRUE;
            return 4; /* Open BT360 Guide Audio & Mic Panel (LB + RB + Y) */
        }
        return 0;
    }

    if ((btns & XINPUT_GAMEPAD_DPAD_LEFT) != 0u) {
        if (!g_muteComboHeld) {
            g_muteComboHeld = TRUE;
            return 2; /* Toggle Output Mute */
        }
        return 0;
    }
    if ((btns & XINPUT_GAMEPAD_DPAD_RIGHT) != 0u) {
        if (!g_muteComboHeld) {
            g_muteComboHeld = TRUE;
            return 3; /* Toggle USB Mic Mute */
        }
        return 0;
    }
    g_muteComboHeld = FALSE;

    if ((btns & XINPUT_GAMEPAD_DPAD_UP) != 0u) {
        if ((now - g_volHotkeyLastTick) >= 220u) {
            g_volHotkeyLastTick = now;
            return 1; /* Volume Up */
        }
    } else if ((btns & XINPUT_GAMEPAD_DPAD_DOWN) != 0u) {
        if ((now - g_volHotkeyLastTick) >= 220u) {
            g_volHotkeyLastTick = now;
            return -1; /* Volume Down */
        }
    }
    return 0;
}
