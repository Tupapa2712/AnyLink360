#include <xtl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ui_d3d9.h"
#include "lang.h"
#include "../src/bt360_ipc.h"

/* Kernel dynamic resolver exports (xboxkrnl.lib) */
typedef long NTSTATUS_M;
#define NT_OK(s) (((NTSTATUS_M)(s)) >= 0)
extern NTSTATUS_M XexGetModuleHandle(const char* ModuleName, PHANDLE ModuleHandle);
extern NTSTATUS_M XexGetProcedureAddress(HANDLE ModuleHandle, ULONG Ordinal, PVOID* Address);

/* Dynamic IPC function pointer table (resolved at runtime from bt360.xex @1..@24) */
typedef BOOL  (*PFN_GET_STATUS)(BT360_IPC_STATUS*);
typedef BOOL  (*PFN_START_SCAN)(DWORD);
typedef BOOL  (*PFN_STOP_SCAN)(VOID);
typedef BOOL  (*PFN_GET_DEVICES)(BT360_IPC_DEVICE*, DWORD, DWORD*);
typedef BOOL  (*PFN_CONNECT_DEV)(const BYTE[6], BYTE);
typedef BOOL  (*PFN_DISCONNECT_DEV)(const BYTE[6]);
typedef BOOL  (*PFN_FORGET_DEV)(const BYTE[6]);
typedef DWORD (*PFN_GET_VOLUME)(VOID);
typedef BOOL  (*PFN_SET_VOLUME)(DWORD);
typedef BOOL  (*PFN_GET_PORTS)(BT360_IPC_PORT_INFO[4]);
typedef BOOL  (*PFN_TEST_RUMBLE)(DWORD, BYTE, BYTE, DWORD);
typedef BOOL  (*PFN_GET_REMAP)(const BYTE[6], BT360_REMAP_PROFILE*);
typedef BOOL  (*PFN_SET_REMAP)(const BT360_REMAP_PROFILE*);
typedef BOOL  (*PFN_RESET_REMAP)(const BYTE[6]);
typedef BOOL  (*PFN_APPLY_PRESET)(const BYTE[6], BYTE, DWORD);
typedef BOOL  (*PFN_SET_BYPASS)(BOOL);
typedef BOOL  (*PFN_GET_RAW_STATE)(DWORD, XINPUT_GAMEPAD*, XINPUT_GAMEPAD*);
typedef BOOL  (*PFN_GET_AUDIO_STATUS)(BT360_IPC_AUDIO_STATUS*);
typedef BOOL  (*PFN_CONNECT_AUDIO)(const BYTE[6]);
typedef BOOL  (*PFN_DISCONNECT_AUDIO)(VOID);
typedef BOOL  (*PFN_SET_MUTE)(BOOL);
typedef BOOL  (*PFN_SET_CAPTURE)(BOOL);
typedef BOOL  (*PFN_PLAY_TONE)(VOID);
typedef BOOL  (*PFN_GET_USB_AUDIO_STATUS)(BT360_IPC_USB_AUDIO_STATUS*);
typedef BOOL  (*PFN_SET_AUDIO_OUT_MODE)(DWORD);

typedef struct _BT360_IPC_API {
    BOOL                 loaded;
    PFN_GET_STATUS       GetStatus;
    PFN_START_SCAN       StartScan;
    PFN_STOP_SCAN        StopScan;
    PFN_GET_DEVICES      GetDiscovered;
    PFN_GET_DEVICES      GetPaired;
    PFN_CONNECT_DEV      ConnectDevice;
    PFN_DISCONNECT_DEV   DisconnectDevice;
    PFN_FORGET_DEV       ForgetDevice;
    PFN_GET_VOLUME       GetVolume;
    PFN_SET_VOLUME       SetVolume;
    PFN_GET_PORTS        GetActivePorts;
    PFN_TEST_RUMBLE      TestRumble;
    PFN_GET_REMAP        GetRemapProfile;
    PFN_SET_REMAP        SetRemapProfile;
    PFN_RESET_REMAP      ResetRemapProfile;
    PFN_APPLY_PRESET     ApplyRemapPreset;
    PFN_SET_BYPASS       SetRemapBypass;
    PFN_GET_RAW_STATE    GetRawPortState;
    PFN_GET_AUDIO_STATUS GetAudioStatus;
    PFN_CONNECT_AUDIO    ConnectAudio;
    PFN_DISCONNECT_AUDIO DisconnectAudio;
    PFN_SET_MUTE         SetMute;
    PFN_SET_CAPTURE          SetAudioCapture;
    PFN_PLAY_TONE            PlayTestTone;
    PFN_GET_USB_AUDIO_STATUS GetUsbAudioStatus;
    PFN_SET_AUDIO_OUT_MODE   SetAudioOutputMode;
} BT360_IPC_API;

static BT360_IPC_API g_ipc;

/* 4 Selectable Color Themes (Default: Y2K Prism, plus Green, Blue, Red) */
typedef struct _BT360_THEME {
    const char* name[LANG_COUNT];
    DWORD bgTop;
    DWORD bgBot;
    DWORD card;
    DWORD cardSoft;
    DWORD cardSel;
    DWORD border;
    DWORD borderHi;
    DWORD accent;
    DWORD accentHi;
    DWORD accentDark;
    DWORD halo1;
    DWORD halo2;
    DWORD seamTop;
    DWORD seamBot;
    DWORD bladeActiveBg;
    DWORD bladeIconGlow;
    DWORD toastBg;
} BT360_THEME;

static const BT360_THEME g_themes[4] = {
    /* 0: Y2K Prism (Default) */
    {
        { "Y2K", "Y2K", "Y2K", "Y2K" },
        0xFF0C0E17u, 0xFF05060Au, 0xFF131624u, 0xFF1B1F32u, 0xFF231838u,
        0xFF2B314Au, 0xFFF472B6u, 0xFFD946EFu, 0xFFF472B6u, 0xFF5B21B6u,
        0x1AD946EFu, 0x1A38E0FFu, 0x66F472B6u, 0x2238E0FFu, 0xFF211635u, 0x38D946EFu, 0xF0251442u
    },
    /* 1: Green (Classic Xbox 360 Blades) */
    {
        { "Green", "Verde", "Verde", "Vert" },
        0xFF0E141Cu, 0xFF070A0Fu, 0xFF141D28u, 0xFF1B2634u, 0xFF1A2E22u,
        0xFF2B3B4Eu, 0xFF9AE62Eu, 0xFF74C914u, 0xFF9AE62Eu, 0xFF107C10u,
        0x1874C914u, 0x1438BDF8u, 0x669AE62Eu, 0x112B3B4Eu, 0xFF1A2C22u, 0x389AE62Eu, 0xF0104E25u
    },
    /* 2: Blue (Electric Cobalt) */
    {
        { "Blue", "Azul", "Azul", "Bleu" },
        0xFF0A1220u, 0xFF050912u, 0xFF111C2Eu, 0xFF182740u, 0xFF162B4Au,
        0xFF263D5Eu, 0xFF38E0FFu, 0xFF2563EBu, 0xFF60A5FAu, 0xFF1D4ED8u,
        0x1A2563EBu, 0x1A38E0FFu, 0x6660A5FAu, 0x2238E0FFu, 0xFF132542u, 0x3838BDF8u, 0xF0122A52u
    },
    /* 3: Red (Crimson Neon) */
    {
        { "Red", "Rojo", "Vermelho", "Rouge" },
        0xFF170B10u, 0xFF0A0507u, 0xFF221218u, 0xFF2E1820u, 0xFF3B1622u,
        0xFF4A2532u, 0xFFFB7185u, 0xFFE11D48u, 0xFFFB7185u, 0xFF9F1239u,
        0x1AE11D48u, 0x1AF59E0Bu, 0x66FB7185u, 0x22F59E0Bu, 0xFF341420u, 0x38E11D48u, 0xF04A1020u
    }
};

static int g_themeIdx = 0;
#define CUR_T (&g_themes[g_themeIdx & 3])

#define COL_BG_TOP      (CUR_T->bgTop)
#define COL_BG_BOT      (CUR_T->bgBot)
#define COL_CARD        (CUR_T->card)
#define COL_CARD_SOFT   (CUR_T->cardSoft)
#define COL_CARD_SEL    (CUR_T->cardSel)
#define COL_BORDER      (CUR_T->border)
#define COL_BORDER_HI   (CUR_T->borderHi)
#define COL_GREEN       (CUR_T->accent)
#define COL_GREEN_HI    (CUR_T->accentHi)
#define COL_GREEN_DARK  (CUR_T->accentDark)
#define COL_CYAN        0xFF38E0FFu
#define COL_BLUE        0xFF6366F1u
#define COL_GOLD        0xFFFFB347u
#define COL_RED         0xFFFB7185u
#define COL_PURPLE      0xFFA855F7u
#define COL_TEXT        0xFFF8FAFCu
#define COL_SUBTEXT     0xFFA5B0C8u
#define COL_DIM         0xFF586380u

static DWORD get_player_col(int idx) {
    if (idx == 0) return COL_GREEN_HI;
    if (idx == 1) return COL_CYAN;
    if (idx == 2) return COL_GOLD;
    return COL_PURPLE;
}

static DWORD get_blade_col(int idx) {
    if (idx == 0) return COL_GREEN_HI;
    if (idx == 1) return COL_CYAN;
    if (idx == 2) return COL_PURPLE;
    return COL_GOLD;
}

static VOID theme_load(VOID) {
    FILE* fp = fopen("Hdd1:\\bt360_theme.cfg", "rb");
    if (fp != NULL) {
        int ch = fgetc(fp);
        fclose(fp);
        if (ch >= 0 && ch < 4) {
            g_themeIdx = ch;
        }
    }
}

static VOID theme_save(VOID) {
    FILE* fp = fopen("Hdd1:\\bt360_theme.cfg", "wb");
    if (fp != NULL) {
        fputc(g_themeIdx & 3, fp);
        fclose(fp);
    }
}

static BT360_LANG g_lang = LANG_EN;
#define TR(id) (g_str[g_lang][(id)])

static VOID lang_load(VOID) {
    FILE* fp = fopen("Hdd1:\\bt360_lang.cfg", "rb");
    if (fp != NULL) {
        int ch = fgetc(fp);
        fclose(fp);
        if (ch >= 0 && ch < (int)LANG_COUNT) {
            g_lang = (BT360_LANG)ch;
        }
    }
}

static VOID lang_save(VOID) {
    FILE* fp = fopen("Hdd1:\\bt360_lang.cfg", "wb");
    if (fp != NULL) {
        fputc((int)g_lang, fp);
        fclose(fp);
    }
}

static const UINT g_tabIcons[5] = {
    UI_ICON_GAMEPAD,
    UI_ICON_BLUETOOTH,
    UI_ICON_SLIDERS,
    UI_ICON_HEADPHONES,
    UI_ICON_USB
};

/* 17 logical inputs (0..16, including Guide!) */
static const char* const g_inputNames[17] = {
    "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right",
    "START", "BACK", "Left Stick (LS)", "Right Stick (RS)",
    "LB", "RB", "A Button", "B Button", "X Button", "Y Button",
    "LT Trigger", "RT Trigger", "Xbox Guide Button"
};

static const WORD g_inputMasks[14] = {
    XINPUT_GAMEPAD_DPAD_UP,        XINPUT_GAMEPAD_DPAD_DOWN,
    XINPUT_GAMEPAD_DPAD_LEFT,      XINPUT_GAMEPAD_DPAD_RIGHT,
    XINPUT_GAMEPAD_START,          XINPUT_GAMEPAD_BACK,
    XINPUT_GAMEPAD_LEFT_THUMB,     XINPUT_GAMEPAD_RIGHT_THUMB,
    XINPUT_GAMEPAD_LEFT_SHOULDER,  XINPUT_GAMEPAD_RIGHT_SHOULDER,
    XINPUT_GAMEPAD_A,              XINPUT_GAMEPAD_B,
    XINPUT_GAMEPAD_X,              XINPUT_GAMEPAD_Y
};

static const char* const g_presetNames[3] = {
    "Standard (1:1)",
    "Switch (A<->B, X<->Y)",
    "Swap (LB<->LT, RB<->RT)"
};

#define REMAP_TOTAL_ROWS 24 /* 0..16 inputs (incl. Guide) + 17 deadzone + 18..23 stick/rumble flags */

/* App state */
static int                    g_tab          = 0;
static float                  g_bladeAnim    = 0.0f; /* Smooth blade highlight interpolation */
static float                  g_slideAnim    = 0.0f; /* Smooth blade content slide-in offset */
static float                  g_volAnim      = 80.0f;/* Smooth animated volume bar */
static int                    g_homeSel      = 0;
static int                    g_btSel        = 0;
static int                    g_remapPort    = 0;
static int                    g_remapRow     = 0;
static int                    g_remapScroll  = 0;
static int                    g_remapPreset  = 0;
static BOOL                   g_capturing    = FALSE;
static DWORD                  g_captureStart = 0;
static XINPUT_GAMEPAD         g_captureBase;
static BT360_REMAP_PROFILE    g_editProf;
static BOOL                   g_editProfLoaded = FALSE;
static int                    g_audioSel     = 0;
static int                    g_usbAudioSel  = 0;
static DWORD                  g_frameNum     = 0;

static BT360_IPC_STATUS       g_status;
static BT360_IPC_PORT_INFO    g_ports[4];
static BT360_IPC_DEVICE       g_btList[BT360_IPC_MAX_DEVICES * 2u];
static DWORD                  g_btListCount  = 0;
static BT360_IPC_AUDIO_STATUS     g_audioStatus;
static BT360_IPC_USB_AUDIO_STATUS g_usbAudioStatus;
static XINPUT_GAMEPAD             g_liveRaw;
static XINPUT_GAMEPAD         g_liveMapped;
static BOOL                   g_liveValid    = FALSE;

static char                   g_toastMsg[128];
static DWORD                  g_toastUntil   = 0;

/* Plugin installation & DashLaunch (launch.ini) detector state */
static BOOL g_diagChecked      = FALSE;
static BOOL g_diagPluginFound  = FALSE;
static char g_diagPluginDrive[16] = "Hdd1:\\";
static BOOL g_diagIniConfigured = FALSE;
static BOOL g_diagConflictFound = FALSE;

static BOOL str_contains_ci_m(const char* hay, const char* needle) {
    size_t i, j;
    if (!hay || !needle || !*needle) return FALSE;
    for (i = 0; hay[i]; i++) {
        for (j = 0; needle[j]; j++) {
            char a = hay[i + j];
            char b = needle[j];
            if (!a) return FALSE;
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
        }
        if (!needle[j]) return TRUE;
    }
    return FALSE;
}

static VOID check_plugin_install(VOID) {
    static const char* const pluginPaths[2] = { "Hdd1:\\bt360.xex", "Usb0:\\bt360.xex" };
    static const char* const pluginDrives[2] = { "Hdd1:\\", "Usb0:\\" };
    static const char* const iniPaths[2]    = { "Hdd1:\\launch.ini", "Usb0:\\launch.ini" };
    int i;
    FILE* fp;

    g_diagChecked       = TRUE;
    g_diagPluginFound   = FALSE;
    g_diagIniConfigured = FALSE;
    g_diagConflictFound = FALSE;

    for (i = 0; i < 2; i++) {
        fp = fopen(pluginPaths[i], "rb");
        if (fp != NULL) {
            fclose(fp);
            g_diagPluginFound = TRUE;
            _snprintf_s(g_diagPluginDrive, sizeof(g_diagPluginDrive), _TRUNCATE, "%s", pluginDrives[i]);
            break;
        }
    }

    for (i = 0; i < 2; i++) {
        fp = fopen(iniPaths[i], "rb");
        if (fp != NULL) {
            char line[256];
            while (fgets(line, (int)sizeof(line), fp) != NULL) {
                /* Skip commented lines */
                char* p = line;
                while (*p == ' ' || *p == '\t') p++;
                if (*p == ';' || *p == '#' || *p == '\0' || *p == '\r' || *p == '\n') continue;
                if (str_contains_ci_m(p, "plugin") && str_contains_ci_m(p, "bt360.xex")) {
                    g_diagIniConfigured = TRUE;
                }
                if (str_contains_ci_m(p, "plugin") &&
                    (str_contains_ci_m(p, "usbdsecpatch") || str_contains_ci_m(p, "hiddriver"))) {
                    g_diagConflictFound = TRUE;
                }
            }
            fclose(fp);
            break;
        }
    }
}

static VOID set_toast(const char* msg) {
    _snprintf_s(g_toastMsg, sizeof(g_toastMsg), _TRUNCATE, "%s", msg ? msg : "");
    g_toastUntil = GetTickCount() + 2800u;
}

static const char* target_input_name(uint8_t idx) {
    if (idx == BT360_IN_NONE) return TR(S_DISABLED);
    if (idx < BT360_REMAP_INPUT_COUNT) return g_inputNames[idx];
    return "Default";
}

static BOOL resolve_ipc(VOID) {
    HANDLE hMod = NULL;
    memset(&g_ipc, 0, sizeof(g_ipc));

    if (!NT_OK(XexGetModuleHandle("bt360.xex", &hMod)) || hMod == NULL) {
        return FALSE;
    }

    XexGetProcedureAddress(hMod, BT360_ORD_GET_STATUS,          (PVOID*)&g_ipc.GetStatus);
    XexGetProcedureAddress(hMod, BT360_ORD_START_SCAN,          (PVOID*)&g_ipc.StartScan);
    XexGetProcedureAddress(hMod, BT360_ORD_STOP_SCAN,           (PVOID*)&g_ipc.StopScan);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_DISCOVERED,      (PVOID*)&g_ipc.GetDiscovered);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_PAIRED,          (PVOID*)&g_ipc.GetPaired);
    XexGetProcedureAddress(hMod, BT360_ORD_CONNECT_DEVICE,      (PVOID*)&g_ipc.ConnectDevice);
    XexGetProcedureAddress(hMod, BT360_ORD_DISCONNECT_DEVICE,   (PVOID*)&g_ipc.DisconnectDevice);
    XexGetProcedureAddress(hMod, BT360_ORD_FORGET_DEVICE,       (PVOID*)&g_ipc.ForgetDevice);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_VOLUME,          (PVOID*)&g_ipc.GetVolume);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_VOLUME,          (PVOID*)&g_ipc.SetVolume);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_ACTIVE_PORTS,    (PVOID*)&g_ipc.GetActivePorts);
    XexGetProcedureAddress(hMod, BT360_ORD_TEST_RUMBLE,         (PVOID*)&g_ipc.TestRumble);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_REMAP_PROFILE,   (PVOID*)&g_ipc.GetRemapProfile);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_REMAP_PROFILE,   (PVOID*)&g_ipc.SetRemapProfile);
    XexGetProcedureAddress(hMod, BT360_ORD_RESET_REMAP_PROFILE, (PVOID*)&g_ipc.ResetRemapProfile);
    XexGetProcedureAddress(hMod, BT360_ORD_APPLY_REMAP_PRESET,  (PVOID*)&g_ipc.ApplyRemapPreset);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_REMAP_BYPASS,    (PVOID*)&g_ipc.SetRemapBypass);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_RAW_PORT_STATE,  (PVOID*)&g_ipc.GetRawPortState);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_AUDIO_STATUS,    (PVOID*)&g_ipc.GetAudioStatus);
    XexGetProcedureAddress(hMod, BT360_ORD_CONNECT_AUDIO,       (PVOID*)&g_ipc.ConnectAudio);
    XexGetProcedureAddress(hMod, BT360_ORD_DISCONNECT_AUDIO,    (PVOID*)&g_ipc.DisconnectAudio);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_MUTE,            (PVOID*)&g_ipc.SetMute);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_AUDIO_CAPTURE,    (PVOID*)&g_ipc.SetAudioCapture);
    XexGetProcedureAddress(hMod, BT360_ORD_PLAY_TEST_TONE,       (PVOID*)&g_ipc.PlayTestTone);
    XexGetProcedureAddress(hMod, BT360_ORD_GET_USB_AUDIO_STATUS, (PVOID*)&g_ipc.GetUsbAudioStatus);
    XexGetProcedureAddress(hMod, BT360_ORD_SET_AUDIO_OUT_MODE,   (PVOID*)&g_ipc.SetAudioOutputMode);

    g_ipc.loaded = (g_ipc.GetStatus != NULL) ? TRUE : FALSE;
    return g_ipc.loaded;
}

static VOID reload_edit_profile(VOID);

static VOID auto_select_active_remap_port(VOID) {
    int i;
    if (!g_ports[g_remapPort].active) {
        for (i = 0; i < 4; i++) {
            if (g_ports[i].active) {
                g_remapPort = i;
                break;
            }
        }
    }
    reload_edit_profile();
}

static VOID reload_edit_profile(VOID) {
    uint8_t i;
    memset(&g_editProf, 0, sizeof(g_editProf));
    for (i = 0; i < BT360_REMAP_INPUT_COUNT; i++) g_editProf.btnMap[i] = i;
    g_editProfLoaded = FALSE;

    if (g_ipc.loaded && g_ipc.GetRemapProfile != NULL && g_ports[g_remapPort].active) {
        if (g_ipc.GetRemapProfile(g_ports[g_remapPort].deviceId, &g_editProf)) {
            g_editProf.isUsb = g_ports[g_remapPort].isUsb;
            memcpy(g_editProf.deviceId, g_ports[g_remapPort].deviceId, 6u);
            g_editProfLoaded = TRUE;
        }
    }
}

static VOID poll_ipc_data(VOID) {
    BT360_IPC_DEVICE disc[BT360_IPC_MAX_DEVICES];
    BT360_IPC_DEVICE paired[BT360_IPC_MAX_DEVICES];
    DWORD dCnt = 0, pCnt = 0, i, j;

    if (!g_ipc.loaded) {
        resolve_ipc();
        if (!g_ipc.loaded) return;
    }

    if (g_ipc.GetStatus)         g_ipc.GetStatus(&g_status);
    if (g_ipc.GetActivePorts)    g_ipc.GetActivePorts(g_ports);
    if (g_ipc.GetAudioStatus)    g_ipc.GetAudioStatus(&g_audioStatus);
    if (g_ipc.GetUsbAudioStatus) g_ipc.GetUsbAudioStatus(&g_usbAudioStatus);

    g_btListCount = 0;
    if (g_ipc.GetPaired && g_ipc.GetPaired(paired, BT360_IPC_MAX_DEVICES, &pCnt)) {
        for (i = 0; i < pCnt && g_btListCount < (BT360_IPC_MAX_DEVICES * 2u); i++) {
            g_btList[g_btListCount++] = paired[i];
        }
    }
    if (g_ipc.GetDiscovered && g_ipc.GetDiscovered(disc, BT360_IPC_MAX_DEVICES, &dCnt)) {
        for (i = 0; i < dCnt && g_btListCount < (BT360_IPC_MAX_DEVICES * 2u); i++) {
            BOOL dup = FALSE;
            for (j = 0; j < g_btListCount; j++) {
                if (memcmp(g_btList[j].bdAddr, disc[i].bdAddr, 6u) == 0) {
                    if (disc[i].rssi != 0) g_btList[j].rssi = disc[i].rssi;
                    if (disc[i].deviceClass == BT360_DEV_CLASS_AUDIO) {
                        g_btList[j].deviceClass = BT360_DEV_CLASS_AUDIO;
                    }
                    if (g_btList[j].name[0] == '\0' && disc[i].name[0] != '\0') {
                        memcpy(g_btList[j].name, disc[i].name, BT360_IPC_NAME_LEN);
                    }
                    dup = TRUE;
                    break;
                }
            }
            if (!dup) {
                g_btList[g_btListCount++] = disc[i];
            }
        }
    }

    if (g_btSel >= (int)g_btListCount && g_btListCount > 0) {
        g_btSel = (int)g_btListCount - 1;
    }
    if (g_btSel < 0) g_btSel = 0;

    if (g_tab == 2 && !g_editProfLoaded && g_ports[g_remapPort].active) {
        reload_edit_profile();
    }
}

static const char* audio_state_str(uint8_t st) {
    switch (st) {
        case BT360_AUDIO_STATE_CONNECTING: return TR(S_ST_CONNECTING);
        case BT360_AUDIO_STATE_CONNECTED:  return TR(S_ST_CONNECTED);
        case BT360_AUDIO_STATE_STREAMING:  return TR(S_ST_STREAMING);
        default:                           return TR(S_ST_IDLE);
    }
}

static const char* audio_out_mode_str(uint8_t mode) {
    switch (mode) {
        case BT360_AUDIO_OUT_BT:  return TR(S_OUT_BT);
        case BT360_AUDIO_OUT_USB: return TR(S_OUT_USB);
        case BT360_AUDIO_OUT_OFF: return TR(S_OUT_OFF);
        default:                  return TR(S_OUT_AUTO);
    }
}

/* Detect newly pressed physical input (0..16, including Guide!) */
static int detect_pressed_input(const XINPUT_GAMEPAD* cur, const XINPUT_GAMEPAD* base) {
    int i;
    WORD newlyPressed = (WORD)(cur->wButtons & (~base->wButtons));
    if ((newlyPressed & BT360_XINPUT_GUIDE_BIT) != 0u) return BT360_IN_GUIDE;
    for (i = 0; i < 14; i++) {
        if ((newlyPressed & g_inputMasks[i]) != 0u) return i;
    }
    if (cur->bLeftTrigger >= 140u && base->bLeftTrigger < 100u)  return BT360_IN_LT;
    if (cur->bRightTrigger >= 140u && base->bRightTrigger < 100u) return BT360_IN_RT;
    return -1;
}

/* --- Modern Xbox 360 Blades / XBLA Backdrop, Top Bar, Vertical Blades & Footer --- */
#define BLADE_CONTENT_X  206.0f
#define BLADE_CONTENT_W  738.0f

static VOID draw_backdrop(VOID) {
    Ui_FillGradRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, COL_BG_TOP, COL_BG_BOT);
    /* Ambient theme halos */
    Ui_DrawIcon(UI_ICON_CIRCLE, -140.0f, -130.0f, 380.0f, CUR_T->halo1);
    Ui_DrawIcon(UI_ICON_CIRCLE, UI_VIRTUAL_W - 240.0f, UI_VIRTUAL_H - 210.0f, 360.0f, CUR_T->halo2);
    /* Subtle vertical blade spine seam separating sidebar and content */
    Ui_FillGradRect(194.0f, 54.0f, 2.0f, UI_VIRTUAL_H - 102.0f, CUR_T->seamTop, CUR_T->seamBot);
}

static VOID draw_header_and_tabs(VOID) {
    int i;
    DWORD activeBladeCol = get_blade_col(g_tab & 3);

    /* Top Xbox Live Arcade status bar (Dongle, MAC, Active Devices) */
    Ui_FillGradRect(0.0f, 0.0f, UI_VIRTUAL_W, 54.0f, 0xF017212Eu, 0xE60D131Cu);
    Ui_FillRect(0.0f, 53.0f, UI_VIRTUAL_W, 2.0f, COL_GREEN);

    /* Xbox 360 glowing orb emblem + app title */
    Ui_DrawIcon(UI_ICON_CIRCLE, 14.0f, 8.0f, 38.0f, COL_GREEN_DARK);
    Ui_DrawIcon(UI_ICON_RING,   14.0f, 8.0f, 38.0f, COL_GREEN_HI);
    Ui_DrawIcon(UI_ICON_BLUETOOTH, 21.0f, 15.0f, 24.0f, COL_TEXT);

    Ui_DrawText(60.0f, 9.0f, 0.96f, COL_TEXT, "BT360");
    Ui_DrawTextF(60.0f, 32.0f, 0.62f, g_ipc.loaded ? COL_GREEN_HI : COL_RED,
                 "%s  -  %s  -  %s",
                 g_ipc.loaded ? TR(S_PLUGIN_ACTIVE) : TR(S_PLUGIN_INACTIVE),
                 Ui_IsWidescreen() ? "16:9 HD" : "4:3 SD",
                 g_langCodes[g_lang]);

    /* Top status pills: Dongle + MAC + Connected Pads + Audio */
    Ui_DrawRoundRect(254.0f, 12.0f, 268.0f, 30.0f, 10.0f, 0xAA0C121Au);
    Ui_DrawIcon(UI_ICON_CIRCLE, 264.0f, 21.0f, 12.0f, g_status.dongleReady ? COL_GREEN_HI : COL_RED);
    Ui_DrawTextF(282.0f, 18.0f, 0.68f, COL_TEXT,
                 "%s  %02X:%02X:%02X:%02X:%02X:%02X",
                 g_status.dongleReady ? TR(S_BT_OK) : TR(S_NO_BT),
                 g_status.localBdAddr[0], g_status.localBdAddr[1], g_status.localBdAddr[2],
                 g_status.localBdAddr[3], g_status.localBdAddr[4], g_status.localBdAddr[5]);

    Ui_DrawRoundRect(532.0f, 12.0f, 162.0f, 30.0f, 10.0f, 0xAA0C121Au);
    Ui_DrawIcon(UI_ICON_GAMEPAD, 542.0f, 17.0f, 20.0f, COL_GREEN_HI);
    Ui_DrawTextF(568.0f, 18.0f, 0.68f, COL_TEXT, TR(S_PADS_COUNT), (unsigned)g_status.connectedPads);

    Ui_DrawRoundRect(704.0f, 12.0f, 240.0f, 30.0f, 10.0f, 0xAA0C121Au);
    Ui_DrawIcon(UI_ICON_HEADPHONES, 714.0f, 17.0f, 20.0f,
                (g_audioStatus.state == BT360_AUDIO_STATE_STREAMING) ? COL_GOLD : COL_SUBTEXT);
    Ui_DrawTextF(740.0f, 18.0f, 0.68f,
                 (g_audioStatus.state == BT360_AUDIO_STATE_STREAMING) ? COL_GOLD : COL_SUBTEXT,
                 "%.18s",
                 (g_audioStatus.state == BT360_AUDIO_STATE_STREAMING && g_audioStatus.deviceName[0])
                     ? g_audioStatus.deviceName : TR(S_AUDIO_IDLE));

    /* Left Vertical Xbox 360 Blades Navigation Stack (5 Blades: Pads, BT, Remap, BT Audio, USB Audio) */
    {
        float indicatorY = 66.0f + g_bladeAnim * 72.0f;
        Ui_DrawRoundRect(10.0f, indicatorY + 6.0f, 6.0f, 52.0f, 3.0f, (g_tab == 4) ? COL_CYAN : activeBladeCol);
    }

    for (i = 0; i < 5; i++) {
        float by = 66.0f + (float)i * 72.0f;
        BOOL  active = (i == g_tab);
        float bw = active ? 174.0f : 162.0f;
        float bx = active ? 18.0f : 14.0f;
        DWORD bCol = (i == 4) ? COL_CYAN : get_blade_col(i);
        const char* tabTitle = (i == 4) ? TR(S_TAB_USB_AUDIO) : TR(S_TAB_PADS + i);
        const char* tabSub   = (i == 4) ? TR(S_SUB_USB_AUDIO) : TR(S_SUB_PADS + i);

        if (active) {
            Ui_DrawCard(bx, by, bw, 64.0f, 13.0f, CUR_T->bladeActiveBg, bCol, TRUE);
            Ui_DrawRoundRect(bx + 10.0f, by + 13.0f, 38.0f, 38.0f, 11.0f, CUR_T->bladeIconGlow);
        } else {
            Ui_DrawCard(bx, by, bw, 64.0f, 11.0f, 0xDD111420u, 0xFF262B42u, FALSE);
            Ui_DrawRoundRect(bx + 10.0f, by + 14.0f, 36.0f, 36.0f, 10.0f, 0x2264748Bu);
        }

        Ui_DrawIcon(g_tabIcons[i], bx + (active ? 18.0f : 17.0f), by + (active ? 21.0f : 22.0f),
                    active ? 22.0f : 20.0f, active ? bCol : COL_SUBTEXT);
        Ui_DrawText(bx + 54.0f, by + 14.0f, active ? 0.80f : 0.74f,
                    active ? COL_TEXT : COL_SUBTEXT, tabTitle);
        Ui_DrawText(bx + 54.0f, by + 37.0f, 0.56f,
                    active ? bCol : COL_DIM, tabSub);
    }

    /* Compact LB/RB Blade switcher hint under the sidebar */
    Ui_DrawRoundRect(16.0f, 434.0f, 166.0f, 44.0f, 10.0f, 0x88121B26u);
    Ui_DrawTextCenter(99.0f, 442.0f, 0.64f, COL_GREEN_HI, "LB / RB");
    Ui_DrawTextCenter(99.0f, 459.0f, 0.60f, COL_SUBTEXT, TR(S_SWITCH_BLADE));
}

typedef struct _FOOTER_HINT {
    const char* btn;
    DWORD       col;
    const char* text;
} FOOTER_HINT;

static VOID draw_footer_hints(const FOOTER_HINT* hints, int count) {
    int i;
    float x = 18.0f;
    float fy = UI_VIRTUAL_H - 38.0f;

    Ui_FillGradRect(0.0f, UI_VIRTUAL_H - 46.0f, UI_VIRTUAL_W, 46.0f, 0xCC0D1826u, 0xEE08101Au);
    Ui_FillRect(0.0f, UI_VIRTUAL_H - 46.0f, UI_VIRTUAL_W, 1.0f, 0x4438BDF8u);

    for (i = 0; i < count; i++) {
        if (strlen(hints[i].btn) == 1u) {
            Ui_DrawXboxBtn(x, fy, 22.0f, hints[i].btn, hints[i].col);
            x += 28.0f;
        } else {
            float bw = Ui_MeasureText(0.66f, hints[i].btn) + 14.0f;
            Ui_DrawRoundRect(x, fy + 1.0f, bw, 20.0f, 7.0f, hints[i].col);
            Ui_DrawTextCenter(x + bw * 0.5f, fy + 3.0f, 0.66f, COL_TEXT, hints[i].btn);
            x += bw + 6.0f;
        }
        Ui_DrawText(x, fy + 2.0f, 0.72f, COL_SUBTEXT, hints[i].text);
        x += Ui_MeasureText(0.72f, hints[i].text) + 18.0f;
    }

    Ui_DrawText(UI_VIRTUAL_W - 196.0f, fy + 2.0f, 0.68f, COL_DIM, TR(S_FOOTER_RIGHT));

    /* Floating soft pill toast notification */
    if (g_toastMsg[0] != '\0' && (int32_t)(g_toastUntil - GetTickCount()) > 0) {
        float tw = Ui_MeasureText(0.80f, g_toastMsg) + 46.0f;
        if (tw < 240.0f) tw = 240.0f;
        if (tw > 700.0f) tw = 700.0f;
        Ui_DrawCard((UI_VIRTUAL_W - tw) * 0.5f, UI_VIRTUAL_H - 92.0f, tw, 36.0f, 14.0f, CUR_T->toastBg, COL_GREEN_HI, TRUE);
        Ui_DrawTextCenter(UI_VIRTUAL_W * 0.5f, UI_VIRTUAL_H - 83.0f, 0.80f, COL_TEXT, g_toastMsg);
    }
}

static VOID draw_rssi_bars(float x, float y, int8_t rssi) {
    int bars = 1;
    int b;
    if (rssi == 0) bars = 3;
    else if (rssi >= -55) bars = 4;
    else if (rssi >= -70) bars = 3;
    else if (rssi >= -82) bars = 2;
    else bars = 1;

    for (b = 0; b < 4; b++) {
        float bh = 6.0f + (float)b * 4.0f;
        DWORD c = (b < bars) ? COL_GREEN_HI : 0x4464748Bu;
        Ui_DrawRoundRect(x + (float)b * 7.0f, y + (18.0f - bh), 4.5f, bh, 2.0f, c);
    }
}

/* --- Blade 0: Home / Controllers --- */
static VOID draw_tab_home(VOID) {
    int i;
    float cx = BLADE_CONTENT_X + g_slideAnim;
    float halfW = (BLADE_CONTENT_W - 14.0f) * 0.5f;
    char themeHint[48];
    FOOTER_HINT hints[4];
    _snprintf_s(themeHint, sizeof(themeHint), _TRUNCATE, TR(S_HINT_THEME), CUR_T->name[g_lang]);
    hints[0].btn = "A";     hints[0].col = COL_GREEN;    hints[0].text = TR(S_HINT_RUMBLE);
    hints[1].btn = "X";     hints[1].col = COL_BLUE;     hints[1].text = themeHint;
    hints[2].btn = "Y";     hints[2].col = COL_GOLD;     hints[2].text = TR(S_HINT_LANG);
    hints[3].btn = "LB/RB"; hints[3].col = 0xFF2B3B4Eu;  hints[3].text = TR(S_HINT_BLADE);

    /* Plugin Installation Diagnostics Banner if bt360.xex is NOT loaded in memory */
    if (!g_ipc.loaded) {
        if (!g_diagChecked) check_plugin_install();
        Ui_DrawCard(cx, 68.0f, BLADE_CONTENT_W, 214.0f, 16.0f, 0xFF2B1016u, COL_RED, TRUE);
        Ui_DrawIcon(UI_ICON_CIRCLE, cx + 20.0f, 84.0f, 18.0f, COL_RED);
        Ui_DrawText(cx + 48.0f, 80.0f, 1.04f, COL_RED, TR(S_DIAG_TITLE));

        if (g_diagPluginFound) {
            Ui_DrawTextF(cx + 22.0f, 122.0f, 0.80f, COL_GREEN_HI, TR(S_DIAG_FILE_OK), g_diagPluginDrive);
        } else {
            Ui_DrawText(cx + 22.0f, 122.0f, 0.80f, COL_RED, TR(S_DIAG_FILE_MISS));
        }

        Ui_DrawText(cx + 22.0f, 152.0f, 0.80f, g_diagIniConfigured ? COL_GREEN_HI : COL_RED,
                    g_diagIniConfigured ? TR(S_DIAG_INI_OK) : TR(S_DIAG_INI_MISS));

        if (g_diagConflictFound) {
            Ui_DrawText(cx + 22.0f, 182.0f, 0.78f, COL_GOLD, TR(S_DIAG_CONFLICT));
        }

        Ui_DrawText(cx + 22.0f, 224.0f, 0.80f, COL_TEXT,
                    !g_diagPluginFound ? TR(S_DIAG_FIX_COPY)
                                       : (!g_diagIniConfigured ? TR(S_DIAG_FIX_INI) : TR(S_DIAG_FIX_REBOOT)));
        draw_footer_hints(hints, 4);
        return;
    }

    /* Prominent high-contrast Plugin Active banner (scales cleanly on 720p, 768p & 480p) */
    Ui_DrawCard(cx, 68.0f, BLADE_CONTENT_W, 44.0f, 12.0f, 0xFF102E16u, COL_GREEN_HI, TRUE);
    Ui_DrawIcon(UI_ICON_CIRCLE, cx + 18.0f, 82.0f, 16.0f, COL_GREEN_HI);
    Ui_DrawText(cx + 44.0f, 77.0f, 0.96f, COL_GREEN_HI, TR(S_PLUGIN_ACTIVE));
    Ui_DrawTextF(cx + BLADE_CONTENT_W - 150.0f, 80.0f, 0.72f, COL_TEXT, "%s  |  %s",
                 Ui_IsWidescreen() ? "16:9 HD" : "4:3 SD", g_langCodes[g_lang]);

    /* Left summary card: Bluetooth Dongle */
    Ui_DrawCard(cx, 122.0f, halfW, 96.0f, 14.0f, COL_CARD, COL_BORDER, FALSE);
    Ui_DrawRoundRect(cx + 14.0f, 138.0f, 46.0f, 46.0f, 12.0f, g_status.dongleReady ? 0x3374C914u : 0x33EF4444u);
    Ui_DrawIcon(UI_ICON_BLUETOOTH, cx + 22.0f, 146.0f, 30.0f, g_status.dongleReady ? COL_CYAN : COL_RED);

    Ui_DrawText(cx + 72.0f, 134.0f, 0.84f, COL_TEXT, TR(S_BT_ADAPTER));
    Ui_DrawRoundRect(cx + 72.0f, 160.0f, 102.0f, 20.0f, 8.0f, g_status.dongleReady ? 0x4474C914u : 0x44EF4444u);
    Ui_DrawTextCenter(cx + 123.0f, 161.0f, 0.64f, g_status.dongleReady ? COL_GREEN_HI : COL_RED,
                      g_status.dongleReady ? TR(S_CONNECTED) : TR(S_DISCONNECTED));
    Ui_DrawTextF(cx + 184.0f, 161.0f, 0.64f, COL_SUBTEXT, "%04X:%04X",
                 (unsigned)g_status.dongleVid, (unsigned)g_status.donglePid);
    Ui_DrawTextF(cx + 72.0f, 188.0f, 0.68f, COL_SUBTEXT, TR(S_PAIRED_AUTO),
                 (unsigned)g_status.pairedCount);

    /* Right summary card: Bluetooth Audio */
    Ui_DrawCard(cx + halfW + 14.0f, 122.0f, halfW, 96.0f, 14.0f, COL_CARD, COL_BORDER, FALSE);
    Ui_DrawRoundRect(cx + halfW + 28.0f, 138.0f, 46.0f, 46.0f, 12.0f,
                     (g_audioStatus.state == BT360_AUDIO_STATE_STREAMING) ? 0x33F59E0Bu : 0x2264748Bu);
    Ui_DrawIcon(UI_ICON_HEADPHONES, cx + halfW + 36.0f, 146.0f, 30.0f,
                (g_audioStatus.state == BT360_AUDIO_STATE_STREAMING) ? COL_GOLD : COL_SUBTEXT);

    Ui_DrawText(cx + halfW + 86.0f, 134.0f, 0.84f, COL_TEXT, TR(S_BT_AUDIO_TITLE));
    Ui_DrawTextF(cx + halfW + 86.0f, 160.0f, 0.72f,
                 (g_audioStatus.state == BT360_AUDIO_STATE_STREAMING) ? COL_GOLD : COL_SUBTEXT,
                 "%.22s",
                 g_audioStatus.deviceName[0] ? g_audioStatus.deviceName : audio_state_str(g_audioStatus.state));
    Ui_DrawTextF(cx + halfW + 86.0f, 188.0f, 0.68f, COL_SUBTEXT, TR(S_VOL_LINE),
                 (unsigned)g_audioStatus.volume,
                 g_audioStatus.muted ? TR(S_MUTED) : TR(S_SOUND_ON));

    /* Section title */
    Ui_DrawText(cx + 4.0f, 230.0f, 0.84f, COL_GREEN_HI, TR(S_ACTIVE_PORTS));

    /* 4 rounded player port cards in a clean 2x2 grid */
    for (i = 0; i < 4; i++) {
        int col = i & 1;
        int row = i >> 1;
        float px = cx + (float)col * (halfW + 14.0f);
        float py = 260.0f + (float)row * 128.0f;
        BOOL sel = (i == g_homeSel);
        BOOL act = (g_ports[i].active != 0u);

        Ui_DrawCard(px, py, halfW, 118.0f, 14.0f,
                    sel ? COL_CARD_SEL : COL_CARD,
                    sel ? get_player_col(i) : COL_BORDER,
                    sel);

        /* Player Ring-of-Light accent strip */
        Ui_DrawRoundRect(px + 10.0f, py + 16.0f, 5.0f, 86.0f, 3.0f, act ? get_player_col(i) : COL_DIM);

        /* Icon circle */
        Ui_DrawRoundRect(px + 24.0f, py + 32.0f, 48.0f, 48.0f, 14.0f, act ? 0x2A74C914u : 0x1864748Bu);
        Ui_DrawIcon(act && g_ports[i].isUsb ? UI_ICON_USB : UI_ICON_GAMEPAD,
                    px + 32.0f, py + 40.0f, 32.0f,
                    act ? get_player_col(i) : COL_DIM);

        Ui_DrawTextF(px + 84.0f, py + 18.0f, 0.86f, act ? COL_TEXT : COL_SUBTEXT, TR(S_PLAYER), i + 1);

        if (act) {
            Ui_DrawRoundRect(px + 182.0f, py + 18.0f, 76.0f, 20.0f, 8.0f, g_ports[i].isUsb ? 0x4438BDF8u : 0x4474C914u);
            Ui_DrawTextCenter(px + 220.0f, py + 19.0f, 0.62f, g_ports[i].isUsb ? COL_CYAN : COL_GREEN_HI,
                              g_ports[i].isUsb ? "USB" : "BT");

            if (g_ports[i].hasCustomRemap) {
                Ui_DrawRoundRect(px + 264.0f, py + 18.0f, 64.0f, 20.0f, 8.0f, 0x44F59E0Bu);
                Ui_DrawTextCenter(px + 296.0f, py + 19.0f, 0.60f, COL_GOLD, "REMAP");
            }

            Ui_DrawTextF(px + 84.0f, py + 48.0f, 0.76f, COL_TEXT, "%.22s",
                         g_ports[i].name[0] ? g_ports[i].name : TR(S_COMPAT_PAD));
            Ui_DrawTextF(px + 84.0f, py + 76.0f, 0.64f, COL_SUBTEXT, "ID: %02X:%02X:%02X:%02X:%02X:%02X",
                         g_ports[i].deviceId[0], g_ports[i].deviceId[1], g_ports[i].deviceId[2],
                         g_ports[i].deviceId[3], g_ports[i].deviceId[4], g_ports[i].deviceId[5]);
        } else {
            Ui_DrawText(px + 84.0f, py + 52.0f, 0.74f, COL_DIM, TR(S_PORT_AVAIL));
            Ui_DrawText(px + 84.0f, py + 76.0f, 0.62f, COL_DIM, TR(S_NATIVE_PAD));
        }

        if (sel) {
            Ui_DrawIcon(UI_ICON_RUMBLE, px + halfW - 38.0f, py + 44.0f, 24.0f, get_player_col(i));
        }
    }

    draw_footer_hints(hints, 4);
}

/* --- Blade 1: Bluetooth (Controllers & Audio) --- */
static VOID draw_tab_bluetooth(VOID) {
    int i;
    int maxVis = 6;
    int startIdx = 0;
    float cx = BLADE_CONTENT_X + g_slideAnim;
    float cw = BLADE_CONTENT_W;
    FOOTER_HINT hints[5];
    hints[0].btn = "X";     hints[0].col = COL_BLUE;    hints[0].text = TR(S_HINT_SCAN);
    hints[1].btn = "A";     hints[1].col = COL_GREEN;   hints[1].text = TR(S_HINT_CONNECT);
    hints[2].btn = "START"; hints[2].col = 0xFFD97706u; hints[2].text = TR(S_HINT_AUDIO);
    hints[3].btn = "Y";     hints[3].col = COL_GOLD;    hints[3].text = TR(S_HINT_DISCONN);
    hints[4].btn = "B";     hints[4].col = COL_RED;     hints[4].text = TR(S_HINT_FORGET);

    /* Scan banner card */
    Ui_DrawCard(cx, 72.0f, cw, 52.0f, 14.0f,
                g_status.scanning ? 0xFF152E1Eu : COL_CARD,
                g_status.scanning ? COL_GREEN_HI : COL_BORDER,
                g_status.scanning ? TRUE : FALSE);

    if (g_status.scanning) {
        float pulse = (float)((g_frameNum % 40u) < 20u ? (g_frameNum % 20u) : (20u - (g_frameNum % 20u))) / 20.0f;
        DWORD pCol = ((DWORD)(0x60u + (DWORD)(pulse * 160.0f)) << 24) | (COL_GREEN_HI & 0x00FFFFFFu);
        Ui_DrawIcon(UI_ICON_RING, cx + 12.0f, 82.0f, 32.0f, pCol);
        Ui_DrawIcon(UI_ICON_SEARCH, cx + 18.0f, 88.0f, 20.0f, COL_GREEN_HI);
        Ui_DrawTextF(cx + 54.0f, 87.0f, 0.78f, COL_GREEN_HI, TR(S_SCANNING_BANNER),
                     (unsigned)g_status.scanRemainingSec);
    } else {
        Ui_DrawIcon(UI_ICON_SEARCH, cx + 16.0f, 86.0f, 24.0f, COL_CYAN);
        Ui_DrawText(cx + 50.0f, 87.0f, 0.76f, COL_TEXT, TR(S_SCAN_PROMPT));
    }

    if (g_btListCount == 0u) {
        Ui_DrawCard(cx, 136.0f, cw, 342.0f, 16.0f, COL_CARD, COL_BORDER, FALSE);
        Ui_DrawIcon(UI_ICON_BLUETOOTH, cx + cw * 0.5f - 32.0f, 224.0f, 64.0f, 0x5574C914u);
        Ui_DrawTextCenter(cx + cw * 0.5f, 304.0f, 0.86f, COL_SUBTEXT, TR(S_NO_DEVICES));
        Ui_DrawTextCenter(cx + cw * 0.5f, 334.0f, 0.72f, COL_DIM, TR(S_NO_DEVICES_SUB));
    } else {
        if (g_btSel >= maxVis) startIdx = g_btSel - maxVis + 1;
        for (i = 0; i < maxVis && (startIdx + i) < (int)g_btListCount; i++) {
            int idx = startIdx + i;
            const BT360_IPC_DEVICE* d = &g_btList[idx];
            float ry = 136.0f + (float)i * 57.0f;
            BOOL sel = (idx == g_btSel);
            BOOL isAudio = (d->deviceClass == BT360_DEV_CLASS_AUDIO);
            DWORD accent = isAudio ? COL_GOLD : COL_CYAN;

            Ui_DrawCard(cx, ry, cw, 49.0f, 12.0f,
                        sel ? COL_CARD_SEL : COL_CARD,
                        sel ? accent : COL_BORDER,
                        sel);

            Ui_DrawRoundRect(cx + 12.0f, ry + 9.0f, 32.0f, 32.0f, 10.0f, isAudio ? 0x33F59E0Bu : 0x3338BDF8u);
            Ui_DrawIcon(isAudio ? UI_ICON_HEADPHONES : UI_ICON_GAMEPAD, cx + 17.0f, ry + 14.0f, 22.0f, accent);

            Ui_DrawRoundRect(cx + 52.0f, ry + 14.0f, 68.0f, 21.0f, 8.0f, isAudio ? 0x33F59E0Bu : 0x3338BDF8u);
            Ui_DrawTextCenter(cx + 86.0f, ry + 15.0f, 0.60f, accent, isAudio ? TR(S_TAG_AUDIO) : TR(S_TAG_PAD));

            Ui_DrawTextF(cx + 128.0f, ry + 14.0f, 0.78f, COL_TEXT, "%.22s",
                         d->name[0] ? d->name : TR(S_RESOLVING_NAME));
            Ui_DrawTextF(cx + 392.0f, ry + 16.0f, 0.66f, COL_SUBTEXT, "%02X:%02X:%02X:%02X:%02X:%02X",
                         d->bdAddr[0], d->bdAddr[1], d->bdAddr[2],
                         d->bdAddr[3], d->bdAddr[4], d->bdAddr[5]);

            draw_rssi_bars(cx + 556.0f, ry + 15.0f, d->rssi);

            if (d->isConnected) {
                Ui_DrawRoundRect(cx + 596.0f, ry + 13.0f, 128.0f, 23.0f, 9.0f, 0x4474C914u);
                Ui_DrawTextCenter(cx + 660.0f, ry + 15.0f, 0.64f, COL_GREEN_HI, TR(S_CONNECTED));
            } else if (d->isPaired) {
                Ui_DrawRoundRect(cx + 596.0f, ry + 13.0f, 128.0f, 23.0f, 9.0f, 0x33F59E0Bu);
                Ui_DrawTextCenter(cx + 660.0f, ry + 15.0f, 0.64f, COL_GOLD, TR(S_PAIRED_BADGE));
            } else {
                Ui_DrawTextCenter(cx + 660.0f, ry + 15.0f, 0.64f, COL_DIM, isAudio ? "A2DP Audio" : TR(S_AVAIL_BADGE));
            }
        }
    }

    draw_footer_hints(hints, 5);
}

/* --- Tab 2: Mapear Controles (with Guide button + live visual Xbox controller tester!) --- */
static VOID draw_stick_visual(float cx, float cy, float radius, SHORT sx, SHORT sy, BOOL pressed, const char* label) {
    float nx = (float)sx / 32768.0f;
    float ny = -(float)sy / 32768.0f;
    float dx = cx + nx * (radius - 9.0f);
    float dy = cy + ny * (radius - 9.0f);

    Ui_DrawIcon(UI_ICON_CIRCLE, cx - radius, cy - radius, radius * 2.0f, 0xFF0A121Eu);
    Ui_DrawIcon(UI_ICON_RING,   cx - radius, cy - radius, radius * 2.0f, pressed ? COL_GREEN_HI : COL_BORDER);
    Ui_DrawIcon(UI_ICON_CIRCLE, dx - 8.0f,   dy - 8.0f,   16.0f,         pressed ? COL_GOLD : COL_GREEN_HI);
    Ui_DrawTextCenter(cx, cy + radius + 5.0f, 0.66f, COL_SUBTEXT, label);
}

static VOID draw_tab_remap(VOID) {
    int i;
    int visRows = 10;
    const float cx     = BLADE_CONTENT_X + g_slideAnim;
    const float leftX  = cx;
    const float leftW  = 410.0f;
    const float rightX = cx + leftW + 12.0f;
    const float rightW = BLADE_CONTENT_W - leftW - 12.0f;
    FOOTER_HINT hints[5];
    hints[0].btn = "A";     hints[0].col = COL_GREEN;      hints[0].text = TR(S_HINT_CAPTURE);
    hints[1].btn = "B";     hints[1].col = COL_RED;        hints[1].text = TR(S_HINT_CLEAR);
    hints[2].btn = "X";     hints[2].col = COL_BLUE;       hints[2].text = TR(S_HINT_PRESET);
    hints[3].btn = "START"; hints[3].col = COL_GREEN_DARK; hints[3].text = TR(S_HINT_SAVE);
    hints[4].btn = "Y";     hints[4].col = COL_GOLD;       hints[4].text = TR(S_HINT_RESET);

    /* Port selector pills */
    Ui_DrawCard(cx, 72.0f, BLADE_CONTENT_W, 42.0f, 12.0f, COL_CARD, COL_BORDER, FALSE);
    Ui_DrawText(cx + 12.0f, 83.0f, 0.72f, COL_SUBTEXT, TR(S_PORT_LABEL));
    for (i = 0; i < 4; i++) {
        float px = cx + 138.0f + (float)i * 58.0f;
        BOOL sel = (i == g_remapPort);
        Ui_DrawRoundRect(px, 80.0f, 50.0f, 24.0f, 9.0f,
                         sel ? get_player_col(i) : (g_ports[i].active ? 0x4438BDF8u : 0x2264748Bu));
        Ui_DrawTextCenter(px + 25.0f, 83.0f, 0.68f, sel ? 0xFF07111Au : COL_TEXT,
                          i == 0 ? "P1" : (i == 1 ? "P2" : (i == 2 ? "P3" : "P4")));
    }
    Ui_DrawTextF(cx + 382.0f, 83.0f, 0.72f, g_ports[g_remapPort].active ? COL_GREEN_HI : COL_DIM,
                 "%.26s",
                 g_ports[g_remapPort].active
                     ? (g_ports[g_remapPort].name[0] ? g_ports[g_remapPort].name : TR(S_COMPAT_PAD))
                     : TR(S_NO_PAD_PORT));

    /* Left panel: 17 buttons (incl. Guide) + Deadzone + Swap/Invert sticks */
    Ui_DrawCard(leftX, 124.0f, leftW, 354.0f, 14.0f, COL_CARD, COL_BORDER, FALSE);
    for (i = 0; i < visRows; i++) {
        int row = g_remapScroll + i;
        float ry = 134.0f + (float)i * 33.0f;
        BOOL sel = (row == g_remapRow);
        if (row >= REMAP_TOTAL_ROWS) break;

        if (sel) {
            Ui_DrawRoundRect(leftX + 10.0f, ry, leftW - 20.0f, 29.0f, 9.0f, COL_CARD_SEL);
            Ui_DrawRoundRect(leftX + 10.0f, ry + 5.0f, 4.0f, 19.0f, 2.0f, COL_GREEN_HI);
        }

        if (row < (int)BT360_REMAP_INPUT_COUNT) {
            uint8_t dst = g_editProf.btnMap[row];
            BOOL isGuideRow = (row == (int)BT360_IN_GUIDE);
            BOOL modified = (dst != (uint8_t)row);
            Ui_DrawTextF(leftX + 20.0f, ry + 6.0f, 0.70f,
                         isGuideRow ? COL_GREEN_HI : (sel ? COL_TEXT : COL_SUBTEXT),
                         "%s", g_inputNames[row]);
            Ui_DrawText(leftX + 190.0f, ry + 6.0f, 0.70f, COL_DIM, "\xE2\x86\x94");
            Ui_DrawRoundRect(leftX + 212.0f, ry + 3.0f, 184.0f, 23.0f, 8.0f,
                             (dst == BT360_IN_NONE) ? 0x33EF4444u : (modified ? 0x33F59E0Bu : 0x2238BDF8u));
            Ui_DrawTextCenter(leftX + 304.0f, ry + 6.0f, 0.68f,
                              (dst == BT360_IN_NONE) ? COL_RED : (modified ? COL_GOLD : COL_TEXT),
                              target_input_name(dst));
        } else if (row == 17) {
            Ui_DrawText(leftX + 20.0f, ry + 6.0f, 0.70f, sel ? COL_GOLD : COL_TEXT, TR(S_DEADZONE));
            Ui_DrawTextF(leftX + 266.0f, ry + 6.0f, 0.72f, COL_GOLD, "<  %u%%  >", (unsigned)g_editProf.deadzonePct);
        } else {
            static const char* const flagLabels[6] = {
                "Swap Sticks (LS <-> RS)",
                "Invert Left Stick X",
                "Invert Left Stick Y",
                "Invert Right Stick X",
                "Invert Right Stick Y",
                "Disable Vibration (Per Pad)"
            };
            uint8_t bit = (uint8_t)(1u << (row - 18));
            BOOL on = ((g_editProf.flags & bit) != 0u);
            Ui_DrawText(leftX + 20.0f, ry + 6.0f, 0.70f, sel ? COL_TEXT : COL_SUBTEXT, flagLabels[row - 18]);
            Ui_DrawRoundRect(leftX + 324.0f, ry + 4.0f, 68.0f, 21.0f, 10.0f, on ? COL_GREEN : 0x44475569u);
            Ui_DrawTextCenter(leftX + 358.0f, ry + 5.0f, 0.66f, COL_TEXT, on ? TR(S_YES) : TR(S_NO));
        }
    }

    /* Right panel: Visual Xbox 360 Controller Tester + Quick Presets (fits 316 px cleanly!) */
    Ui_DrawCard(rightX, 124.0f, rightW, 354.0f, 14.0f, COL_CARD, COL_BORDER, FALSE);
    Ui_DrawText(rightX + 14.0f, 136.0f, 0.78f, COL_GREEN_HI, TR(S_LIVE_TESTER));

    /* Triggers LT / RT */
    Ui_DrawText(rightX + 14.0f, 168.0f, 0.66f, COL_SUBTEXT, "LT");
    Ui_DrawRoundRect(rightX + 36.0f, 170.0f, 104.0f, 13.0f, 6.0f, 0xFF0A1018u);
    if (g_liveMapped.bLeftTrigger > 4u) {
        Ui_DrawRoundRect(rightX + 36.0f, 170.0f, (104.0f * (float)g_liveMapped.bLeftTrigger) / 255.0f, 13.0f, 6.0f, COL_CYAN);
    }

    Ui_DrawText(rightX + 168.0f, 168.0f, 0.66f, COL_SUBTEXT, "RT");
    Ui_DrawRoundRect(rightX + 190.0f, 170.0f, 104.0f, 13.0f, 6.0f, 0xFF0A1018u);
    if (g_liveMapped.bRightTrigger > 4u) {
        Ui_DrawRoundRect(rightX + 190.0f, 170.0f, (104.0f * (float)g_liveMapped.bRightTrigger) / 255.0f, 13.0f, 6.0f, COL_CYAN);
    }

    /* LB / RB pills */
    Ui_DrawRoundRect(rightX + 26.0f, 192.0f, 76.0f, 20.0f, 8.0f,
                     (g_liveMapped.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER) ? COL_GREEN_HI : 0xFF1F2D3Du);
    Ui_DrawTextCenter(rightX + 64.0f, 194.0f, 0.66f, COL_TEXT, "LB");
    Ui_DrawRoundRect(rightX + 214.0f, 192.0f, 76.0f, 20.0f, 8.0f,
                     (g_liveMapped.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) ? COL_GREEN_HI : 0xFF1F2D3Du);
    Ui_DrawTextCenter(rightX + 252.0f, 194.0f, 0.66f, COL_TEXT, "RB");

    /* Center row: BACK, Xbox GUIDE Orb, START */
    {
        BOOL gDown = ((g_liveMapped.wButtons & BT360_XINPUT_GUIDE_BIT) != 0u);
        Ui_DrawRoundRect(rightX + 94.0f, 228.0f, 34.0f, 18.0f, 8.0f,
                         (g_liveMapped.wButtons & XINPUT_GAMEPAD_BACK) ? COL_CYAN : 0xFF1F2D3Du);
        Ui_DrawTextCenter(rightX + 111.0f, 229.0f, 0.56f, COL_TEXT, "BK");

        Ui_DrawIcon(UI_ICON_CIRCLE, rightX + 139.0f, 218.0f, 36.0f, gDown ? COL_GREEN_HI : 0xFF1A3A28u);
        Ui_DrawIcon(UI_ICON_RING,   rightX + 139.0f, 218.0f, 36.0f, gDown ? COL_TEXT : COL_GREEN);
        Ui_DrawTextCenter(rightX + 157.0f, 227.0f, 0.70f, gDown ? 0xFF07111Au : COL_GREEN_HI, "X");

        Ui_DrawRoundRect(rightX + 186.0f, 228.0f, 34.0f, 18.0f, 8.0f,
                         (g_liveMapped.wButtons & XINPUT_GAMEPAD_START) ? COL_CYAN : 0xFF1F2D3Du);
        Ui_DrawTextCenter(rightX + 203.0f, 229.0f, 0.56f, COL_TEXT, "ST");
    }

    /* Left & Right Analog Sticks */
    draw_stick_visual(rightX + 56.0f,  294.0f, 34.0f, g_liveMapped.sThumbLX, g_liveMapped.sThumbLY,
                      (g_liveMapped.wButtons & XINPUT_GAMEPAD_LEFT_THUMB) != 0u, "LS");
    draw_stick_visual(rightX + 158.0f, 312.0f, 34.0f, g_liveMapped.sThumbRX, g_liveMapped.sThumbRY,
                      (g_liveMapped.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) != 0u, "RS");

    /* Face Buttons A/B/X/Y in true Xbox diamond */
    Ui_DrawXboxBtn(rightX + 252.0f, 246.0f, 24.0f, "Y",
                   (g_liveMapped.wButtons & XINPUT_GAMEPAD_Y) ? COL_GOLD : 0x55F59E0Bu);
    Ui_DrawXboxBtn(rightX + 226.0f, 270.0f, 24.0f, "X",
                   (g_liveMapped.wButtons & XINPUT_GAMEPAD_X) ? COL_BLUE : 0x552563EBu);
    Ui_DrawXboxBtn(rightX + 278.0f, 270.0f, 24.0f, "B",
                   (g_liveMapped.wButtons & XINPUT_GAMEPAD_B) ? COL_RED : 0x55EF4444u);
    Ui_DrawXboxBtn(rightX + 252.0f, 294.0f, 24.0f, "A",
                   (g_liveMapped.wButtons & XINPUT_GAMEPAD_A) ? COL_GREEN : 0x5574C914u);

    /* D-Pad mini cross */
    {
        float dx = rightX + 244.0f, dy = 348.0f;
        Ui_DrawRoundRect(dx + 12.0f, dy,         13.0f, 13.0f, 4.0f, (g_liveMapped.wButtons & XINPUT_GAMEPAD_DPAD_UP)    ? COL_CYAN : 0xFF1F2D3Du);
        Ui_DrawRoundRect(dx + 12.0f, dy + 24.0f, 13.0f, 13.0f, 4.0f, (g_liveMapped.wButtons & XINPUT_GAMEPAD_DPAD_DOWN)  ? COL_CYAN : 0xFF1F2D3Du);
        Ui_DrawRoundRect(dx,         dy + 12.0f, 13.0f, 13.0f, 4.0f, (g_liveMapped.wButtons & XINPUT_GAMEPAD_DPAD_LEFT)  ? COL_CYAN : 0xFF1F2D3Du);
        Ui_DrawRoundRect(dx + 24.0f, dy + 12.0f, 13.0f, 13.0f, 4.0f, (g_liveMapped.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) ? COL_CYAN : 0xFF1F2D3Du);
    }

    /* Presets card */
    Ui_DrawRoundRect(rightX + 12.0f, 404.0f, rightW - 24.0f, 62.0f, 12.0f, COL_CARD_SOFT);
    Ui_DrawText(rightX + 22.0f, 412.0f, 0.66f, COL_GOLD, TR(S_QUICK_PRESET));
    Ui_DrawText(rightX + 22.0f, 436.0f, 0.74f, COL_TEXT, g_presetNames[g_remapPreset]);

    /* Smooth rounded interactive capture modal */
    if (g_capturing) {
        Ui_FillRect(0.0f, 0.0f, UI_VIRTUAL_W, UI_VIRTUAL_H, 0x99050B14u);
        Ui_DrawCard(180.0f, 190.0f, 600.0f, 144.0f, 18.0f, 0xF5132238u, COL_GOLD, TRUE);
        Ui_DrawIcon(UI_ICON_GAMEPAD, 456.0f, 206.0f, 48.0f, COL_GOLD);
        Ui_DrawTextCenter(480.0f, 258.0f, 0.94f, COL_TEXT, TR(S_CAPTURE_TITLE));
        Ui_DrawTextF(236.0f, 294.0f, 0.72f, COL_SUBTEXT, TR(S_CAPTURE_SUB), g_inputNames[g_remapRow]);
    }

    draw_footer_hints(hints, 5);
}

/* --- Blade 3: Bluetooth Audio (A2DP Only) --- */
static VOID draw_tab_audio_bt(VOID) {
    int i;
    float barW;
    float cx = BLADE_CONTENT_X + g_slideAnim;
    float cw = BLADE_CONTENT_W;
    BOOL btStreaming = (g_audioStatus.state == BT360_AUDIO_STATE_STREAMING);
    FOOTER_HINT hints[2];
    hints[0].btn = "A";   hints[0].col = COL_GREEN;   hints[0].text = TR(S_HINT_TOGGLE);
    hints[1].btn = "L/R"; hints[1].col = 0xFF2B3B4Eu; hints[1].text = TR(S_HINT_VOL);

    /* Hero BT Audio Status Card */
    Ui_DrawCard(cx, 72.0f, cw, 112.0f, 16.0f, COL_CARD,
                btStreaming ? COL_GOLD : COL_BORDER, btStreaming);

    Ui_DrawRoundRect(cx + 16.0f, 92.0f, 72.0f, 72.0f, 18.0f,
                     btStreaming ? 0x33F59E0Bu : 0x2264748Bu);
    Ui_DrawIcon(UI_ICON_HEADPHONES, cx + 28.0f, 104.0f, 48.0f,
                btStreaming ? COL_GOLD : COL_SUBTEXT);

    Ui_DrawTextF(cx + 104.0f, 86.0f, 0.90f, COL_TEXT, "%s",
                 g_audioStatus.deviceName[0] ? g_audioStatus.deviceName : TR(S_NO_AUDIO_DEV));

    Ui_DrawRoundRect(cx + 104.0f, 118.0f, 152.0f, 22.0f, 9.0f,
                     btStreaming ? 0x4474C914u : 0x33475569u);
    Ui_DrawTextCenter(cx + 180.0f, 120.0f, 0.64f,
                      btStreaming ? COL_GREEN_HI : COL_SUBTEXT,
                      audio_state_str(g_audioStatus.state));

    Ui_DrawTextF(cx + 268.0f, 120.0f, 0.68f, COL_SUBTEXT,
                 "SBC %u Hz  -  BP %u  -  Pkts: %lu",
                 (unsigned)g_audioStatus.sampleRate, (unsigned)g_audioStatus.bitpool,
                 (unsigned long)g_audioStatus.framesSent);

    Ui_DrawTextF(cx + 104.0f, 150.0f, 0.66f, g_audioStatus.captureActive ? COL_GREEN_HI : COL_SUBTEXT,
                 "Kernel MEC: %s (%lu)  -  440Hz: %s  -  LB+RB+Y Guide Panel",
                 g_audioStatus.captureActive ? "ON" : "Idle",
                 (unsigned long)g_audioStatus.mecCallbacks,
                 g_audioStatus.testToneActive ? "ON" : "Off");

    /* 5 Rounded BT Audio Control Cards */
    for (i = 0; i < 5; i++) {
        float ry = 198.0f + (float)i * 56.0f;
        BOOL sel = (i == g_audioSel);
        Ui_DrawCard(cx, ry, cw, 48.0f, 12.0f,
                    sel ? COL_CARD_SEL : COL_CARD,
                    sel ? COL_GREEN_HI : COL_BORDER,
                    sel);

        if (i == 0) {
            Ui_DrawIcon(g_audioStatus.muted ? UI_ICON_MUTE : UI_ICON_SPEAKER, cx + 14.0f, ry + 12.0f, 24.0f,
                        g_audioStatus.muted ? COL_RED : COL_CYAN);
            Ui_DrawTextF(cx + 48.0f, ry + 14.0f, 0.78f, COL_TEXT, TR(S_AUDIO_VOL), (unsigned)g_audioStatus.volume);
            Ui_DrawRoundRect(cx + 210.0f, ry + 16.0f, 404.0f, 16.0f, 8.0f, 0xFF0A1018u);
            barW = (404.0f * g_volAnim) / 100.0f;
            if (barW > 8.0f) {
                Ui_DrawRoundRect(cx + 210.0f, ry + 16.0f, barW, 16.0f, 8.0f, g_audioStatus.muted ? COL_RED : COL_GREEN_HI);
            }
            Ui_DrawText(cx + 628.0f, ry + 14.0f, 0.68f, COL_SUBTEXT, "< D-Pad >");
        } else if (i == 1) {
            Ui_DrawIcon(UI_ICON_MUTE, cx + 14.0f, ry + 12.0f, 24.0f, g_audioStatus.muted ? COL_RED : COL_SUBTEXT);
            Ui_DrawText(cx + 48.0f, ry + 14.0f, 0.78f, COL_TEXT, TR(S_AUDIO_MUTE));
            Ui_DrawRoundRect(cx + cw - 110.0f, ry + 12.0f, 94.0f, 24.0f, 10.0f, g_audioStatus.muted ? COL_RED : 0x44475569u);
            Ui_DrawTextCenter(cx + cw - 63.0f, ry + 15.0f, 0.68f, COL_TEXT, g_audioStatus.muted ? TR(S_AUDIO_MUTE_ON) : TR(S_AUDIO_MUTE_OFF));
        } else if (i == 2) {
            Ui_DrawIcon(UI_ICON_SLIDERS, cx + 14.0f, ry + 12.0f, 24.0f, g_audioStatus.captureEnabled ? COL_GREEN_HI : COL_SUBTEXT);
            Ui_DrawText(cx + 48.0f, ry + 14.0f, 0.78f, COL_TEXT, TR(S_AUDIO_MEC));
            Ui_DrawRoundRect(cx + cw - 110.0f, ry + 12.0f, 94.0f, 24.0f, 10.0f, g_audioStatus.captureEnabled ? COL_GREEN : 0x44475569u);
            Ui_DrawTextCenter(cx + cw - 63.0f, ry + 15.0f, 0.68f, COL_TEXT, g_audioStatus.captureEnabled ? "ON" : "OFF");
        } else if (i == 3) {
            Ui_DrawIcon(UI_ICON_SPEAKER, cx + 14.0f, ry + 12.0f, 24.0f, COL_GOLD);
            Ui_DrawText(cx + 48.0f, ry + 14.0f, 0.78f, COL_GOLD, TR(S_AUDIO_TONE));
            Ui_DrawRoundRect(cx + cw - 110.0f, ry + 12.0f, 94.0f, 24.0f, 10.0f, 0x44F59E0Bu);
            Ui_DrawTextCenter(cx + cw - 63.0f, ry + 15.0f, 0.68f, COL_GOLD, TR(S_AUDIO_TEST_BTN));
        } else if (i == 4) {
            Ui_DrawIcon(UI_ICON_HEADPHONES, cx + 14.0f, ry + 12.0f, 24.0f, COL_RED);
            Ui_DrawText(cx + 48.0f, ry + 14.0f, 0.78f, COL_RED, TR(S_AUDIO_DISCONN));
        }
    }

    draw_footer_hints(hints, 2);
}

/* --- Blade 4: USB Audio (UAC 1.0 Dedicated Section) --- */
static VOID draw_tab_audio_usb(VOID) {
    int i;
    float barW;
    float cx = BLADE_CONTENT_X + g_slideAnim;
    float cw = BLADE_CONTENT_W;
    BOOL usbOn = (g_usbAudioStatus.streaming != 0u);
    FOOTER_HINT hints[2];
    hints[0].btn = "A";   hints[0].col = COL_GREEN;   hints[0].text = TR(S_HINT_TOGGLE);
    hints[1].btn = "L/R"; hints[1].col = 0xFF2B3B4Eu; hints[1].text = TR(S_HINT_VOL);

    /* Hero USB Audio Status Card */
    Ui_DrawCard(cx, 72.0f, cw, 112.0f, 16.0f, COL_CARD,
                usbOn ? COL_CYAN : COL_BORDER, usbOn);

    Ui_DrawRoundRect(cx + 16.0f, 92.0f, 72.0f, 72.0f, 18.0f,
                     usbOn ? 0x3338E0FFu : 0x2264748Bu);
    Ui_DrawIcon(UI_ICON_USB, cx + 28.0f, 104.0f, 48.0f,
                usbOn ? COL_CYAN : COL_SUBTEXT);

    Ui_DrawTextF(cx + 104.0f, 86.0f, 0.90f, COL_TEXT, "%s",
                 g_usbAudioStatus.attached
                     ? (g_usbAudioStatus.deviceName[0] ? g_usbAudioStatus.deviceName : "USB Audio UAC 1.0")
                     : TR(S_USB_AUDIO_NONE));

    Ui_DrawRoundRect(cx + 104.0f, 118.0f, 152.0f, 22.0f, 9.0f,
                     usbOn ? 0x4438E0FFu : 0x33475569u);
    Ui_DrawTextCenter(cx + 180.0f, 120.0f, 0.64f,
                      usbOn ? COL_CYAN : COL_SUBTEXT,
                      usbOn ? "UAC 1.0 STREAM" : (g_usbAudioStatus.attached ? TR(S_CONNECTED) : TR(S_DISCONNECTED)));

    Ui_DrawTextF(cx + 268.0f, 120.0f, 0.68f, COL_SUBTEXT,
                 "%04X:%04X  -  %u Hz  -  Iso: %lu",
                 (unsigned)g_usbAudioStatus.vid, (unsigned)g_usbAudioStatus.pid,
                 (unsigned)g_usbAudioStatus.sampleRate, (unsigned long)g_usbAudioStatus.packetsSent);

    Ui_DrawTextF(cx + 104.0f, 150.0f, 0.66f, g_audioStatus.captureActive ? COL_GREEN_HI : COL_SUBTEXT,
                 "Kernel MEC: %s (%lu)  -  LB+RB+D-Pad Right = Mic Mute",
                 g_audioStatus.captureActive ? "ON" : "Idle",
                 (unsigned long)g_audioStatus.mecCallbacks);

    /* 4 Rounded USB Audio Control Cards */
    for (i = 0; i < 4; i++) {
        float ry = 202.0f + (float)i * 62.0f;
        BOOL sel = (i == g_usbAudioSel);
        Ui_DrawCard(cx, ry, cw, 52.0f, 12.0f,
                    sel ? COL_CARD_SEL : COL_CARD,
                    sel ? COL_CYAN : COL_BORDER,
                    sel);

        if (i == 0) {
            DWORD modeCol = (g_usbAudioStatus.outputMode == BT360_AUDIO_OUT_OFF) ? COL_RED :
                            (g_usbAudioStatus.outputMode == BT360_AUDIO_OUT_USB) ? COL_CYAN : COL_GREEN;
            Ui_DrawIcon(UI_ICON_USB, cx + 14.0f, ry + 14.0f, 24.0f, modeCol);
            Ui_DrawText(cx + 48.0f, ry + 16.0f, 0.78f, COL_TEXT, TR(S_AUDIO_OUT_MODE));
            Ui_DrawRoundRect(cx + cw - 154.0f, ry + 14.0f, 138.0f, 24.0f, 10.0f, modeCol);
            Ui_DrawTextCenter(cx + cw - 85.0f, ry + 17.0f, 0.66f, COL_TEXT,
                              audio_out_mode_str(g_usbAudioStatus.outputMode));
        } else if (i == 1) {
            Ui_DrawIcon(g_audioStatus.muted ? UI_ICON_MUTE : UI_ICON_SPEAKER, cx + 14.0f, ry + 14.0f, 24.0f,
                        g_audioStatus.muted ? COL_RED : COL_CYAN);
            Ui_DrawTextF(cx + 48.0f, ry + 16.0f, 0.78f, COL_TEXT, TR(S_AUDIO_VOL), (unsigned)g_audioStatus.volume);
            Ui_DrawRoundRect(cx + 210.0f, ry + 18.0f, 404.0f, 16.0f, 8.0f, 0xFF0A1018u);
            barW = (404.0f * g_volAnim) / 100.0f;
            if (barW > 8.0f) {
                Ui_DrawRoundRect(cx + 210.0f, ry + 18.0f, barW, 16.0f, 8.0f, g_audioStatus.muted ? COL_RED : COL_CYAN);
            }
            Ui_DrawText(cx + 628.0f, ry + 16.0f, 0.68f, COL_SUBTEXT, "< D-Pad >");
        } else if (i == 2) {
            Ui_DrawIcon(UI_ICON_MUTE, cx + 14.0f, ry + 14.0f, 24.0f, g_audioStatus.muted ? COL_RED : COL_SUBTEXT);
            Ui_DrawText(cx + 48.0f, ry + 16.0f, 0.78f, COL_TEXT, TR(S_AUDIO_MUTE));
            Ui_DrawRoundRect(cx + cw - 110.0f, ry + 14.0f, 94.0f, 24.0f, 10.0f, g_audioStatus.muted ? COL_RED : 0x44475569u);
            Ui_DrawTextCenter(cx + cw - 63.0f, ry + 17.0f, 0.68f, COL_TEXT, g_audioStatus.muted ? TR(S_AUDIO_MUTE_ON) : TR(S_AUDIO_MUTE_OFF));
        } else if (i == 3) {
            Ui_DrawIcon(UI_ICON_SLIDERS, cx + 14.0f, ry + 14.0f, 24.0f, g_audioStatus.captureEnabled ? COL_GREEN_HI : COL_SUBTEXT);
            Ui_DrawText(cx + 48.0f, ry + 16.0f, 0.78f, COL_TEXT, TR(S_AUDIO_MEC));
            Ui_DrawRoundRect(cx + cw - 110.0f, ry + 14.0f, 94.0f, 24.0f, 10.0f, g_audioStatus.captureEnabled ? COL_GREEN : 0x44475569u);
            Ui_DrawTextCenter(cx + cw - 63.0f, ry + 17.0f, 0.68f, COL_TEXT, g_audioStatus.captureEnabled ? "ON" : "OFF");
        }
    }

    draw_footer_hints(hints, 2);
}

/* --- Input handling --- */
static BOOL handle_input(const XINPUT_GAMEPAD* gp, const XINPUT_GAMEPAD* prev) {
    WORD pressed = (WORD)(gp->wButtons & (~prev->wButtons));

    if ((gp->wButtons & XINPUT_GAMEPAD_BACK) && (gp->wButtons & XINPUT_GAMEPAD_START)) {
        return FALSE;
    }

    /* Interactive remap capture mode (supports Guide button too!) */
    if (g_capturing) {
        if ((GetTickCount() - g_captureStart) >= 5000u) {
            g_capturing = FALSE;
            if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(FALSE);
            set_toast(TR(S_TOAST_CAP_CANCEL));
            return TRUE;
        }
        if (g_liveValid) {
            int phys = detect_pressed_input(&g_liveRaw, &g_captureBase);
            if (phys >= 0 && g_remapRow < (int)BT360_REMAP_INPUT_COUNT) {
                g_editProf.btnMap[g_remapRow] = (uint8_t)phys;
                g_capturing = FALSE;
                if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(FALSE);
                set_toast(TR(S_TOAST_CAPTURED));
            }
        }
        return TRUE;
    }

    /* Switch Xbox 360 Blades smoothly with LB / RB (5 Blades) */
    if (pressed & XINPUT_GAMEPAD_LEFT_SHOULDER) {
        g_tab = (g_tab + 4) % 5;
        g_slideAnim = -28.0f;
        if (g_tab == 2) auto_select_active_remap_port();
        return TRUE;
    }
    if (pressed & XINPUT_GAMEPAD_RIGHT_SHOULDER) {
        g_tab = (g_tab + 1) % 5;
        g_slideAnim = 28.0f;
        if (g_tab == 2) auto_select_active_remap_port();
        return TRUE;
    }

    if (!g_ipc.loaded) return TRUE;

    /* Tab 0: Home */
    if (g_tab == 0) {
        if (pressed & XINPUT_GAMEPAD_DPAD_UP)    g_homeSel = (g_homeSel + 2) % 4;
        if (pressed & XINPUT_GAMEPAD_DPAD_DOWN)  g_homeSel = (g_homeSel + 2) % 4;
        if (pressed & XINPUT_GAMEPAD_DPAD_LEFT)  g_homeSel ^= 1;
        if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) g_homeSel ^= 1;
        if ((pressed & XINPUT_GAMEPAD_A) && g_ipc.TestRumble) {
            g_ipc.TestRumble((DWORD)g_homeSel, 220u, 220u, 600u);
            set_toast(TR(S_TOAST_RUMBLE));
        }
        if (pressed & XINPUT_GAMEPAD_X) {
            char tbuf[96];
            g_themeIdx = (g_themeIdx + 1) & 3;
            theme_save();
            _snprintf_s(tbuf, sizeof(tbuf), _TRUNCATE, TR(S_TOAST_THEME), CUR_T->name[g_lang]);
            set_toast(tbuf);
        }
        if (pressed & XINPUT_GAMEPAD_Y) {
            g_lang = (BT360_LANG)(((int)g_lang + 1) % (int)LANG_COUNT);
            lang_save();
            set_toast(TR(S_TOAST_LANG));
        }
    }
    /* Tab 1: Bluetooth */
    else if (g_tab == 1) {
        if (g_btListCount > 0u) {
            if (pressed & XINPUT_GAMEPAD_DPAD_UP)   g_btSel = (g_btSel > 0) ? (g_btSel - 1) : ((int)g_btListCount - 1);
            if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) g_btSel = (g_btSel + 1) % (int)g_btListCount;
        }
        if (pressed & XINPUT_GAMEPAD_X) {
            if (g_status.scanning && g_ipc.StopScan) {
                g_ipc.StopScan();
                set_toast(TR(S_TOAST_SCAN_STOP));
            } else if (g_ipc.StartScan) {
                g_ipc.StartScan(35u);
                set_toast(TR(S_TOAST_SCAN_START));
            }
        }
        if (g_btListCount > 0u) {
            const BT360_IPC_DEVICE* d = &g_btList[g_btSel];
            if (pressed & XINPUT_GAMEPAD_A) {
                if (d->deviceClass == BT360_DEV_CLASS_AUDIO && g_ipc.ConnectAudio) {
                    g_ipc.ConnectAudio(d->bdAddr);
                    set_toast(TR(S_TOAST_CONN_AUDIO));
                } else if (g_ipc.ConnectDevice) {
                    g_ipc.ConnectDevice(d->bdAddr, d->addrType);
                    set_toast(TR(S_TOAST_CONN_PAD));
                }
            } else if ((pressed & XINPUT_GAMEPAD_START) && g_ipc.ConnectAudio) {
                g_ipc.ConnectAudio(d->bdAddr);
                set_toast(TR(S_TOAST_CONN_AUDIO));
            } else if (pressed & XINPUT_GAMEPAD_Y) {
                if (d->deviceClass == BT360_DEV_CLASS_AUDIO && g_ipc.DisconnectAudio) {
                    g_ipc.DisconnectAudio();
                    set_toast(TR(S_TOAST_AUDIO_DISC));
                } else if (g_ipc.DisconnectDevice) {
                    g_ipc.DisconnectDevice(d->bdAddr);
                    set_toast(TR(S_DISCONNECTED));
                }
            } else if ((pressed & XINPUT_GAMEPAD_B) && g_ipc.ForgetDevice) {
                g_ipc.ForgetDevice(d->bdAddr);
                set_toast(TR(S_TOAST_FORGET));
            }
        }
    }
    /* Tab 2: Remap */
    else if (g_tab == 2) {
        if (gp->bLeftTrigger >= 180u && prev->bLeftTrigger < 120u) {
            g_remapPort = (g_remapPort + 3) % 4;
            reload_edit_profile();
        }
        if (gp->bRightTrigger >= 180u && prev->bRightTrigger < 120u) {
            g_remapPort = (g_remapPort + 1) % 4;
            reload_edit_profile();
        }
        if (pressed & XINPUT_GAMEPAD_DPAD_UP) {
            g_remapRow = (g_remapRow > 0) ? (g_remapRow - 1) : (REMAP_TOTAL_ROWS - 1);
        }
        if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) {
            g_remapRow = (g_remapRow + 1) % REMAP_TOTAL_ROWS;
        }
        if (g_remapRow < g_remapScroll) g_remapScroll = g_remapRow;
        if (g_remapRow >= g_remapScroll + 10) g_remapScroll = g_remapRow - 9;

        if (g_remapRow < (int)BT360_REMAP_INPUT_COUNT) {
            /* Cycle 0..16 plus 0xFF (Desactivado) */
            if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) {
                uint8_t cur = g_editProf.btnMap[g_remapRow];
                if (cur == 0u) cur = BT360_IN_NONE;
                else if (cur == BT360_IN_NONE) cur = (uint8_t)(BT360_REMAP_INPUT_COUNT - 1u);
                else cur--;
                g_editProf.btnMap[g_remapRow] = cur;
            } else if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) {
                uint8_t cur = g_editProf.btnMap[g_remapRow];
                if (cur == BT360_IN_NONE) cur = 0u;
                else if (cur >= (uint8_t)(BT360_REMAP_INPUT_COUNT - 1u)) cur = BT360_IN_NONE;
                else cur++;
                g_editProf.btnMap[g_remapRow] = cur;
            } else if (pressed & XINPUT_GAMEPAD_A) {
                if (g_ipc.SetRemapBypass) g_ipc.SetRemapBypass(TRUE);
                g_captureBase  = g_liveRaw;
                g_captureStart = GetTickCount();
                g_capturing    = TRUE;
            } else if (pressed & XINPUT_GAMEPAD_B) {
                /* Clear / unassign this button immediately (None / Ninguno) */
                g_editProf.btnMap[g_remapRow] = BT360_IN_NONE;
                set_toast(TR(S_TOAST_CLEARED));
            }
        } else if (g_remapRow == 17) {
            if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) {
                g_editProf.deadzonePct = (g_editProf.deadzonePct >= 5u) ? (uint8_t)(g_editProf.deadzonePct - 5u) : 0u;
            } else if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) {
                g_editProf.deadzonePct = (g_editProf.deadzonePct <= 25u) ? (uint8_t)(g_editProf.deadzonePct + 5u) : 30u;
            }
        } else {
            uint8_t bit = (uint8_t)(1u << (g_remapRow - 18));
            if (pressed & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT)) {
                g_editProf.flags ^= bit;
            }
        }

        if ((pressed & XINPUT_GAMEPAD_X) && g_ports[g_remapPort].active && g_ipc.ApplyRemapPreset) {
            g_remapPreset = (g_remapPreset + 1) % 3;
            g_ipc.ApplyRemapPreset(g_ports[g_remapPort].deviceId, g_ports[g_remapPort].isUsb, (DWORD)g_remapPreset);
            reload_edit_profile();
            set_toast(TR(S_TOAST_PRESET));
        }
        if (pressed & XINPUT_GAMEPAD_START) {
            if (!g_ports[g_remapPort].active) {
                set_toast(TR(S_TOAST_NO_PAD_PORT));
            } else if (g_ipc.SetRemapProfile) {
                g_editProf.inUse = 1u;
                g_editProf.isUsb = g_ports[g_remapPort].isUsb;
                memcpy(g_editProf.deviceId, g_ports[g_remapPort].deviceId, 6u);
                if (g_ipc.SetRemapProfile(&g_editProf)) {
                    set_toast(TR(S_TOAST_SAVED));
                }
            }
        }
        if ((pressed & XINPUT_GAMEPAD_Y) && g_ports[g_remapPort].active && g_ipc.ResetRemapProfile) {
            g_ipc.ResetRemapProfile(g_ports[g_remapPort].deviceId);
            reload_edit_profile();
            set_toast(TR(S_TOAST_RESET));
        }
    }
    /* Tab 3: Bluetooth Audio (A2DP Only) */
    else if (g_tab == 3) {
        if (pressed & XINPUT_GAMEPAD_DPAD_UP)   g_audioSel = (g_audioSel + 4) % 5;
        if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) g_audioSel = (g_audioSel + 1) % 5;

        if (g_audioSel == 0 && g_ipc.SetVolume) {
            DWORD v = g_audioStatus.volume;
            if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) {
                v = (v >= 5u) ? (v - 5u) : 0u;
                g_ipc.SetVolume(v);
            } else if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) {
                v = (v <= 95u) ? (v + 5u) : 100u;
                g_ipc.SetVolume(v);
            }
        } else if (g_audioSel == 1 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.SetMute) {
            g_ipc.SetMute(g_audioStatus.muted ? FALSE : TRUE);
        } else if (g_audioSel == 2 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.SetAudioCapture) {
            g_ipc.SetAudioCapture(g_audioStatus.captureEnabled ? FALSE : TRUE);
        } else if (g_audioSel == 3 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.PlayTestTone) {
            g_ipc.PlayTestTone();
            set_toast(TR(S_TOAST_TONE));
        } else if (g_audioSel == 4 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.DisconnectAudio) {
            g_ipc.DisconnectAudio();
            set_toast(TR(S_TOAST_AUDIO_DISC));
        }
    }
    /* Tab 4: USB Audio (UAC 1.0 Dedicated Section) */
    else if (g_tab == 4) {
        if (pressed & XINPUT_GAMEPAD_DPAD_UP)   g_usbAudioSel = (g_usbAudioSel + 3) % 4;
        if (pressed & XINPUT_GAMEPAD_DPAD_DOWN) g_usbAudioSel = (g_usbAudioSel + 1) % 4;

        if (g_usbAudioSel == 0 && g_ipc.SetAudioOutputMode) {
            DWORD mode = (DWORD)g_usbAudioStatus.outputMode;
            BOOL changed = FALSE;
            if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) {
                mode = (mode + 3u) & 3u;
                changed = TRUE;
            } else if (pressed & (XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_A)) {
                mode = (mode + 1u) & 3u;
                changed = TRUE;
            }
            if (changed) {
                char mbuf[96];
                g_ipc.SetAudioOutputMode(mode);
                g_usbAudioStatus.outputMode = (uint8_t)mode;
                _snprintf_s(mbuf, sizeof(mbuf), _TRUNCATE, TR(S_TOAST_OUT_MODE), audio_out_mode_str((uint8_t)mode));
                set_toast(mbuf);
            }
        } else if (g_usbAudioSel == 1 && g_ipc.SetVolume) {
            DWORD v = g_audioStatus.volume;
            if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) {
                v = (v >= 5u) ? (v - 5u) : 0u;
                g_ipc.SetVolume(v);
            } else if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) {
                v = (v <= 95u) ? (v + 5u) : 100u;
                g_ipc.SetVolume(v);
            }
        } else if (g_usbAudioSel == 2 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.SetMute) {
            g_ipc.SetMute(g_audioStatus.muted ? FALSE : TRUE);
        } else if (g_usbAudioSel == 3 && (pressed & XINPUT_GAMEPAD_A) && g_ipc.SetAudioCapture) {
            g_ipc.SetAudioCapture(g_audioStatus.captureEnabled ? FALSE : TRUE);
        }
    }

    return TRUE;
}

void __cdecl main(void) {
    XINPUT_STATE   st;
    XINPUT_GAMEPAD prevGp;
    DWORD          lastPollTick = 0;
    BOOL           running = TRUE;

    memset(&prevGp, 0, sizeof(prevGp));
    memset(&g_status, 0, sizeof(g_status));
    memset(g_ports, 0, sizeof(g_ports));
    memset(&g_audioStatus, 0, sizeof(g_audioStatus));

    if (!Ui_Init()) {
        return;
    }

    lang_load();
    theme_load();
    resolve_ipc();
    poll_ipc_data();
    reload_edit_profile();

    while (running) {
        DWORD now = GetTickCount();
        DWORD u;
        XINPUT_GAMEPAD curGp;
        memset(&curGp, 0, sizeof(curGp));

        for (u = 0; u < 4u; u++) {
            memset(&st, 0, sizeof(st));
            if (XInputGetState(u, &st) == ERROR_SUCCESS) {
                curGp = st.Gamepad;
                break;
            }
        }

        if (g_ipc.loaded && g_ipc.GetRawPortState) {
            g_liveValid = g_ipc.GetRawPortState((DWORD)g_remapPort, &g_liveRaw, &g_liveMapped);
        } else {
            g_liveValid = FALSE;
        }

        if (now - lastPollTick >= 150u) {
            lastPollTick = now;
            poll_ipc_data();
        }

        running = handle_input(&curGp, &prevGp);
        prevGp = curGp;
        g_frameNum++;

        /* Smooth 60 fps Blades transitions & animated volume bar */
        g_bladeAnim += ((float)g_tab - g_bladeAnim) * 0.24f;
        g_slideAnim *= 0.72f;
        if (g_slideAnim > -0.4f && g_slideAnim < 0.4f) g_slideAnim = 0.0f;
        g_volAnim   += ((float)g_audioStatus.volume - g_volAnim) * 0.28f;

        Ui_BeginFrame(COL_BG_BOT);
        draw_backdrop();
        draw_header_and_tabs();
        if (g_tab == 0)      draw_tab_home();
        else if (g_tab == 1) draw_tab_bluetooth();
        else if (g_tab == 2) draw_tab_remap();
        else if (g_tab == 3) draw_tab_audio_bt();
        else                 draw_tab_audio_usb();
        Ui_EndFrame();
    }

    if (g_ipc.loaded) {
        if (g_ipc.SetRemapBypass) {
            g_ipc.SetRemapBypass(FALSE);
        }
        /* Cleanly pause MEC client before XLaunchNewImage tears down this title's XAudio2 instance */
        if (g_ipc.SetAudioCapture && g_audioStatus.captureEnabled) {
            g_ipc.SetAudioCapture((BOOL)2);
            Sleep(30u);
        }
    }
    Ui_Shutdown();
    XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0u);
}
