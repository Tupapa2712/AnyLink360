#include "renderer.h"
#include "ipc_client.h"
#include "ui_audio.h"
#include "i18n.h"
#include "layout_images.h"
#include "ftp_server.h"
#include "stb_image.h"
#include "../src/hid_parse.h"
#include "../src/controller_layout.h"

#include <xtl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>

void ManagerLog(const char* fmt, ...) {
    static FILE* s_log = NULL;
    static bool s_tried = false;
    if (!s_tried) {
        s_tried = true;
        static const char* kPaths[] = {
            "Usb0:\\Apps\\AnyLink 360 Manager\\manager.log",
            "Hdd1:\\Apps\\AnyLink 360 Manager\\manager.log",
            "Usb1:\\Apps\\AnyLink 360 Manager\\manager.log",
            "Usb2:\\Apps\\AnyLink 360 Manager\\manager.log",
            "Usb3:\\Apps\\AnyLink 360 Manager\\manager.log",
            "Hdd1:\\Apps\\AnyLink 360\\manager.log",
            "Usb0:\\Apps\\AnyLink 360\\manager.log",
            "Usb1:\\Apps\\AnyLink 360\\manager.log",
            "Usb2:\\Apps\\AnyLink 360\\manager.log",
            "Usb3:\\Apps\\AnyLink 360\\manager.log"
        };
        for (size_t i = 0; i < sizeof(kPaths) / sizeof(kPaths[0]); ++i) {
            s_log = fopen(kPaths[i], "a");
            if (s_log) break;
        }
    }
    if (!s_log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(s_log, fmt, ap);
    va_end(ap);
    fputc('\n', s_log);
    fflush(s_log);
}

namespace {

enum AppScreen {
    SCREEN_HUB = 0,
    SCREEN_BLUETOOTH = 1,
    SCREEN_AUDIO = 2,
    SCREEN_DIAG = 3,
    SCREEN_CONFIG = 4,
    SCREEN_USB_AUDIO = 5,
    SCREEN_CONTROLS = 6,
    SCREEN_REMAP = 7,
    SCREEN_TESTER = 8,
    SCREEN_KBM = 9,
    SCREEN_ANALOG = 10,
    SCREEN_LAYOUTS = 11,
    SCREEN_EXCEPTIONS = 12
};

static DWORD WithAlpha(DWORD col, DWORD a) {
    if (a > 255u) a = 255u;
    return (col & 0x00FFFFFFu) | (a << 24);
}

// Carga un BMP 24/32 bits sin compresion y lo deja como BGRA (A8R8G8B8),
// fila superior primero, que es lo que espera el renderer.
static bool LoadBmpBGRA(const char* path, int& outW, int& outH, unsigned char*& outPixels) {
    outW = 0;
    outH = 0;
    outPixels = NULL;
    if (!path || path[0] == '\0') return false;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    unsigned char hdr[54];
    if (fread(hdr, 1, 54, f) != 54 || hdr[0] != 'B' || hdr[1] != 'M') {
        fclose(f);
        return false;
    }
    const unsigned int dataOff = *reinterpret_cast<unsigned int*>(&hdr[10]);
    const int headerSize = *reinterpret_cast<int*>(&hdr[14]);
    int w = *reinterpret_cast<int*>(&hdr[18]);
    int h = *reinterpret_cast<int*>(&hdr[22]);
    const unsigned short bpp = *reinterpret_cast<unsigned short*>(&hdr[28]);
    const unsigned int compression = *reinterpret_cast<unsigned int*>(&hdr[30]);
    if (w <= 0 || h == 0 || (bpp != 24 && bpp != 32) || compression != 0u || headerSize < 40) {
        fclose(f);
        return false;
    }
    const bool topDown = (h < 0);
    if (topDown) h = -h;
    const int bytesPer = bpp / 8;
    const int stride = ((w * bytesPer + 3) & ~3);
    unsigned char* row = static_cast<unsigned char*>(malloc(static_cast<size_t>(stride)));
    unsigned char* pixels = static_cast<unsigned char*>(malloc(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u));
    if (!row || !pixels) {
        free(row);
        free(pixels);
        fclose(f);
        return false;
    }
    fseek(f, static_cast<long>(dataOff), SEEK_SET);
    for (int y = 0; y < h; ++y) {
        if (fread(row, 1, static_cast<size_t>(stride), f) != static_cast<size_t>(stride)) {
            free(row);
            free(pixels);
            fclose(f);
            return false;
        }
        const int dstY = topDown ? y : (h - 1 - y);
        unsigned char* dst = pixels + static_cast<size_t>(dstY) * static_cast<size_t>(w) * 4u;
        for (int x = 0; x < w; ++x) {
            dst[x * 4 + 0] = row[x * bytesPer + 2];
            dst[x * 4 + 1] = row[x * bytesPer + 1];
            dst[x * 4 + 2] = row[x * bytesPer + 0];
            dst[x * 4 + 3] = 255;
        }
    }
    free(row);
    fclose(f);
    outW = w;
    outH = h;
    outPixels = pixels;
    return true;
}

static bool CheckPluginFileOnDisk() {
    static const char* kPaths[] = {
        "Hdd:\\Plugins\\AnyLink360.xex",
        "Hdd1:\\Plugins\\AnyLink360.xex",
        "Usb0:\\Plugins\\AnyLink360.xex",
        "Usb1:\\Plugins\\AnyLink360.xex",
        "Usb2:\\Plugins\\AnyLink360.xex",
        "Usb3:\\Plugins\\AnyLink360.xex",
        "Hdd:\\AnyLink360.xex",
        "Hdd1:\\AnyLink360.xex",
        "Usb0:\\AnyLink360.xex",
        "Usb1:\\AnyLink360.xex",
        "Usb2:\\AnyLink360.xex",
        "Usb3:\\AnyLink360.xex"
    };
    for (int i = 0; i < (int)(sizeof(kPaths) / sizeof(kPaths[0])); ++i) {
        DWORD attrs = GetFileAttributesA(kPaths[i]);
        if (attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u) {
            return true;
        }
    }
    return false;
}

struct InputState {
    bool up;
    bool down;
    bool left;
    bool right;
    bool pressA;
    bool pressB;
    bool pressX;
    bool pressY;
    bool pressLB;
    bool pressRB;
    bool startHeld;
    bool backHeld;
};

DWORD g_colBgTop      = D3DCOLOR_ARGB(255, 2, 16, 4);
DWORD g_colBgBot      = D3DCOLOR_ARGB(255, 8, 43, 11);
DWORD g_colLimeTop    = D3DCOLOR_ARGB(255, 194, 238, 42);
DWORD g_colLimeBot    = D3DCOLOR_ARGB(255, 127, 181, 20);
DWORD g_colTextDark   = D3DCOLOR_ARGB(255, 13, 31, 6);
DWORD g_colTextLight  = D3DCOLOR_ARGB(255, 225, 252, 205);
DWORD g_colTextDim    = D3DCOLOR_ARGB(220, 140, 210, 130);
DWORD g_colPanelTop   = D3DCOLOR_ARGB(215, 12, 54, 18);
DWORD g_colPanelBot   = D3DCOLOR_ARGB(230, 5, 26, 9);
DWORD g_colPanelEdge  = D3DCOLOR_ARGB(220, 62, 196, 68);
DWORD g_colPanelSheen = D3DCOLOR_ARGB(70, 175, 255, 140);

// Temas del Manager: 0 verde (defecto), 1 azul, 2 rojo, 3 naranja, 4 morado.
void ApplyTheme(int theme) {
    switch (theme) {
        case 1: // azul
            g_colBgTop      = D3DCOLOR_ARGB(255, 2, 10, 28);
            g_colBgBot      = D3DCOLOR_ARGB(255, 6, 30, 62);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 90, 190, 255);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 40, 120, 225);
            g_colTextDark   = D3DCOLOR_ARGB(255, 6, 14, 28);
            g_colTextLight  = D3DCOLOR_ARGB(255, 215, 240, 255);
            g_colTextDim    = D3DCOLOR_ARGB(220, 130, 180, 230);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 10, 38, 74);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 4, 18, 38);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 70, 160, 245);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 150, 210, 255);
            break;
        case 2: // rojo
            g_colBgTop      = D3DCOLOR_ARGB(255, 26, 4, 5);
            g_colBgBot      = D3DCOLOR_ARGB(255, 58, 8, 10);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 255, 96, 82);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 200, 40, 32);
            g_colTextDark   = D3DCOLOR_ARGB(255, 30, 5, 5);
            g_colTextLight  = D3DCOLOR_ARGB(255, 255, 220, 215);
            g_colTextDim    = D3DCOLOR_ARGB(220, 235, 160, 150);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 66, 14, 14);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 30, 5, 7);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 235, 78, 64);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 255, 170, 160);
            break;
        case 3: // naranja
            g_colBgTop      = D3DCOLOR_ARGB(255, 26, 13, 2);
            g_colBgBot      = D3DCOLOR_ARGB(255, 60, 30, 6);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 255, 178, 60);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 220, 112, 20);
            g_colTextDark   = D3DCOLOR_ARGB(255, 32, 16, 2);
            g_colTextLight  = D3DCOLOR_ARGB(255, 255, 238, 210);
            g_colTextDim    = D3DCOLOR_ARGB(220, 240, 195, 140);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 68, 34, 8);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 32, 16, 4);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 245, 155, 45);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 255, 215, 150);
            break;
        case 4: // morado
            g_colBgTop      = D3DCOLOR_ARGB(255, 16, 5, 26);
            g_colBgBot      = D3DCOLOR_ARGB(255, 40, 12, 58);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 198, 120, 255);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 135, 55, 210);
            g_colTextDark   = D3DCOLOR_ARGB(255, 20, 6, 30);
            g_colTextLight  = D3DCOLOR_ARGB(255, 240, 224, 255);
            g_colTextDim    = D3DCOLOR_ARGB(220, 195, 165, 230);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 46, 16, 66);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 22, 6, 32);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 180, 100, 240);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 225, 180, 255);
            break;
        default: // verde
            g_colBgTop      = D3DCOLOR_ARGB(255, 2, 16, 4);
            g_colBgBot      = D3DCOLOR_ARGB(255, 8, 43, 11);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 194, 238, 42);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 127, 181, 20);
            g_colTextDark   = D3DCOLOR_ARGB(255, 13, 31, 6);
            g_colTextLight  = D3DCOLOR_ARGB(255, 225, 252, 205);
            g_colTextDim    = D3DCOLOR_ARGB(220, 140, 210, 130);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 12, 54, 18);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 5, 26, 9);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 62, 196, 68);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 175, 255, 140);
            break;
    }
}

static float LerpF(float a, float b, float t) {
    return a + (b - a) * t;
}

static float ClampF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float EaseOutCubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

// Suavizado exponencial independiente del framerate (estable a 30/60 fps).
static float DampF(float current, float target, float dt, float response) {
    if (dt <= 0.0f) return current;
    const float a = 1.0f - expf(-response * dt);
    return current + (target - current) * ClampF(a, 0.0f, 1.0f);
}

static DWORD LerpColorARGB(DWORD c0, DWORD c1, float t) {
    if (t <= 0.0f) return c0;
    if (t >= 1.0f) return c1;
    int a = static_cast<int>(LerpF(static_cast<float>((c0 >> 24) & 0xFF), static_cast<float>((c1 >> 24) & 0xFF), t));
    int r = static_cast<int>(LerpF(static_cast<float>((c0 >> 16) & 0xFF), static_cast<float>((c1 >> 16) & 0xFF), t));
    int g = static_cast<int>(LerpF(static_cast<float>((c0 >> 8)  & 0xFF), static_cast<float>((c1 >> 8)  & 0xFF), t));
    int b = static_cast<int>(LerpF(static_cast<float>(c0 & 0xFF),         static_cast<float>(c1 & 0xFF),         t));
    return D3DCOLOR_ARGB(a, r, g, b);
}

static const char* ConnStateToText(unsigned int st) {
    switch (st) {
        case 0: return MText(MT_STATE_IDLE);
        case 1: return MText(MT_STATE_CONNECTING_ACL);
        case 2: return MText(MT_STATE_ACL_CONNECTED);
        case 3:
        case 4: return MText(MT_STATE_OPENING_L2CAP);
        case 5:
        case 6: return MText(MT_STATE_NEGOTIATING_AVDTP);
        case 7: return MText(MT_STATUS_A2DP_ACTIVE);
        case 8: return MText(MT_STATUS_LINK_ERROR);
        case 9: return MText(MT_STATE_HFP_ACTIVE);
        default: return MText(MT_STATE_UNKNOWN);
    }
}

class ManagerApp {
public:
    ManagerApp()
        : m_screen(SCREEN_HUB),
          m_lastSubScreen(SCREEN_BLUETOOTH),
          m_hubIndex(0),
          m_btCursor(0),
          m_btScroll(0),
          m_audioCursor(0),
          m_usbAudioCursor(0),
          m_diagScroll(0),
          m_cfgCursor(0),
          m_running(true),
          m_attached(false),
          m_timeSec(0.0f),
          m_subLerp(0.0f),
          m_listKick(0.0f),
          m_vuLeftSmooth(0.0f),
          m_vuRightSmooth(0.0f),
          m_vuMicSmooth(0.0f),
          m_vuLeftPeak(0.0f),
          m_vuRightPeak(0.0f),
          m_vuMicPeak(0.0f),
          m_vuPeakHoldL(0.0f),
          m_vuPeakHoldR(0.0f),
          m_vuPeakHoldMic(0.0f),
          m_toastTimer(0.0f),
          m_logLineCount(0),
          m_activePlayer(0),
          m_prevHidFallbackBtns(0),
          m_prevHidFallbackDir(0),
          m_dirRepeatTimer(0.0f),
          m_localVolPercent(40),
          m_localMuted(false),
          m_localToneActive(false),
          m_localMicMonitor(false),
          m_startHeld(false),
          m_backHeld(false),
          m_playerComboHold(0.0f),
          m_localProfileMode(0),
          m_localUsbVolPercent(80),
          m_localUsbMuted(false),
          m_localOutputMode(0),
          m_localChannelMode(0),
          m_controlsCursor(0),
          m_controlsScroll(0),
          m_kbmCursor(0),
          m_kbmScroll(0),
          m_kbmWizard(0),
          m_kbmWizardStep(0),
          m_kbmKeySeq(0),
          m_kbmMouseSeq(0),
          m_kbmStepStart(0),
          m_localHidEnabled(false),
          m_localHidGeneric(false),
          m_localHidKbm(false),
          m_localHidInject(true),
          m_lang(0),
          m_theme(0),
          m_advancedMode(false),
          m_remapCursor(0),
          m_remapScroll(0),
          m_captureActive(false),
          m_captureTarget(0),
          m_captureBaseline(0),
          m_captureStart(0),
          m_guideSuppressed(false),
          m_wizardActive(false),
          m_wizardCancelHold(0.0f),
          m_wizardStep(0),
          m_wizardStepStart(0),
          m_wizardWaitRelease(false),
          m_wizardReleaseMask(0),
          m_wizardBestDelta(0),
          m_wizardBestAxis(-1),
          m_prefsSyncedFromPlugin(false),
          m_pluginFileOnDisk(false),
          m_vibTimer(0.0f),
          m_vibPlayer(-1),
          m_testerPlayer(0),
          m_layoutPreview(0),
          m_testerHoldB(0.0f),
          m_testerHoldX(0.0f),
          m_testerHoldY(0.0f),
          m_testerTrigX(false),
          m_testerTrigY(false),
          m_trailLCount(0),
          m_trailRCount(0),
          m_trailLHead(0),
          m_trailRHead(0),
          m_trailLastMs(0),
          m_factoryConfirmTick(0),
          m_excCursor(0),
          m_excScroll(0),
          m_titleExcCount(0),
          m_titleSeenCount(0) {
        memset(&m_status, 0, sizeof(m_status));
        memset(m_layoutTex, 0, sizeof(m_layoutTex));
        memset(m_layoutTexW, 0, sizeof(m_layoutTexW));
        memset(m_layoutTexH, 0, sizeof(m_layoutTexH));
        memset(m_layoutStatus, 0, sizeof(m_layoutStatus));
        memset(&m_usbStatus, 0, sizeof(m_usbStatus));
        memset(&m_hidStatus, 0, sizeof(m_hidStatus));
        memset(&m_remapExt, 0, sizeof(m_remapExt));
        memset(m_wizardAxisSrc, 0, sizeof(m_wizardAxisSrc));
        memset(m_wizardAxisInv, 0, sizeof(m_wizardAxisInv));
        memset(m_prevPadButtons, 0, sizeof(m_prevPadButtons));
        memset(m_prevPadDir, 0, sizeof(m_prevPadDir));
        ApplyTheme(0);
        m_pluginFileOnDisk = CheckPluginFileOnDisk();
        memset(m_hubBarLerp, 0, sizeof(m_hubBarLerp));
        memset(m_rowLerp, 0, sizeof(m_rowLerp));
        memset(m_logLines, 0, sizeof(m_logLines));
        memset(m_titleExc, 0, sizeof(m_titleExc));
        memset(m_titleSeen, 0, sizeof(m_titleSeen));
        m_toastText[0] = '\0';
    }

    void Run() {
        ManagerLog("[MANAGER] Run enter");
        if (!m_renderer.Initialize()) {
            ManagerLog("[MANAGER] renderer init FAILED; returning");
            return;
        }
        ManagerLog("[MANAGER] renderer init OK %dx%d", m_renderer.GetWidth(), m_renderer.GetHeight());
        m_uiAudio.Initialize();
        // LoadLayoutTextures(); // layouts vectoriales dibujados a mano

        LARGE_INTEGER freqLi, prevLi;
        QueryPerformanceFrequency(&freqLi);
        QueryPerformanceCounter(&prevLi);
        if (freqLi.QuadPart <= 0) freqLi.QuadPart = 50000000LL;

        m_attached = m_ipc.TryAttach();
        ManagerLog("[MANAGER] IPC attach=%d", m_attached ? 1 : 0);
        if (m_attached) {
            m_ipc.PollStatus(m_status);
            SyncLocalFromStatus();
        }

        float ipcAccum = 0.0f;
        float attachAccum = 0.0f;

        Ftp_Init();

        while (m_running) {
            LARGE_INTEGER nowLi;
            QueryPerformanceCounter(&nowLi);
            float dt = static_cast<float>(nowLi.QuadPart - prevLi.QuadPart) / static_cast<float>(freqLi.QuadPart);
            prevLi = nowLi;
            if (dt < 0.001f) dt = 0.001f;
            if (dt > 0.05f)  dt = 0.05f;
            m_timeSec += dt;

            ipcAccum += dt;
            attachAccum += dt;
            if (!m_attached && attachAccum >= 1.0f) {
                attachAccum = 0.0f;
                m_pluginFileOnDisk = CheckPluginFileOnDisk();
                m_attached = m_ipc.TryAttach();
                if (m_attached && m_ipc.PollStatus(m_status)) {
                    SyncLocalFromStatus();
                }
            }
            if (m_attached && ipcAccum >= 0.05f) {
                ipcAccum = 0.0f;
                if (m_ipc.PollStatus(m_status)) {
                    SyncLocalFromStatus();
                } else {
                    m_attached = m_ipc.IsAttached();
                }
            }

            InputState in;
            PollInput(dt, in);
            HandleInput(in);
            UpdateTesterHolds(dt);
            // Suprimir la Guia Xbox mientras se capturan botones de remapeo
            // (para que el boton Home/Guide se capture, no abra la Guia).
            {
                const bool wantSuppress = (m_screen == SCREEN_REMAP && (m_wizardActive || m_captureActive));
                if (wantSuppress != m_guideSuppressed) {
                    m_guideSuppressed = wantSuppress;
                    m_ipc.SetGuideSuppress(wantSuppress ? 1u : 0u);
                }
            }
            UpdateRemapCapture();
            UpdateKbmWizard();
            UpdateAnimations(dt);
            Ftp_Poll();
            Render();
        }

        ManagerLog("[MANAGER] loop exit");
        Ftp_Shutdown();
        m_uiAudio.Shutdown();
        // ReleaseLayoutTextures();
        m_renderer.Shutdown();

        // En BadUpdate/XeUnshackle el keyword default puede dejar pantalla
        // negra. Lanzar Aurora por ruta explicita y, si no existe, usar el
        // keyword estandar.
        static const char* kDashPaths[] = {
            "Usb0:\\Apps\\Aurora\\Aurora.xex",
            "Usb1:\\Apps\\Aurora\\Aurora.xex",
            "Usb:\\Apps\\Aurora\\Aurora.xex",
            "Hdd1:\\AuroraLaunch\\Aurora.xex",
            "Hdd:\\AuroraLaunch\\Aurora.xex",
            "Hdd1:\\Apps\\Aurora\\Aurora.xex",
            "Hdd:\\Apps\\Aurora\\Aurora.xex"
        };
        m_ipc.PrepareExit();
        Sleep(150);
        bool launched = false;
        for (size_t i = 0; i < sizeof(kDashPaths) / sizeof(kDashPaths[0]); ++i) {
            FILE* f = fopen(kDashPaths[i], "rb");
            if (f) {
                fclose(f);
                ManagerLog("[MANAGER] launching dashboard: %s", kDashPaths[i]);
                Sleep(150);
                launched = true;
                XLaunchNewImage(kDashPaths[i], 0);
                ManagerLog("[MANAGER] explicit launch returned; fallback default");
                XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
                break;
            }
        }
        if (!launched) {
            ManagerLog("[MANAGER] fallback default dashboard");
            XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
        }
    }

    void LoadLayoutTextures() {
        static const char* kFiles[PAD_LAYOUT_COUNT] = {
            "xbox360.bmp", "xboxone.bmp", "ps123.bmp", "ps4.bmp", "ps5.bmp",
            "switch.bmp", "gamecube.bmp", "wii_classic.bmp", "n64.bmp",
            "wii_remote.bmp", "generic.bmp"
        };
        static const char* kDirs[7] = {
            "D:\\Layouts\\",
            "Layouts\\",
            "Hdd:\\Layouts\\",
            "Hdd:\\Apps\\AnyLink 360 Manager\\Layouts\\",
            "Usb0:\\Apps\\AnyLink 360 Manager\\Layouts\\",
            "Usb1:\\Apps\\AnyLink 360 Manager\\Layouts\\",
            "Hdd1:\\Apps\\AnyLink 360 Manager\\Layouts\\"
        };
        FILE* dbg = fopen("D:\\layout_debug.txt", "w");
        if (!dbg) dbg = fopen("Hdd:\\Apps\\AnyLink 360 Manager\\layout_debug.txt", "w");
        if (!dbg) dbg = fopen("Usb0:\\Apps\\AnyLink 360 Manager\\layout_debug.txt", "w");
        if (dbg) fprintf(dbg, "LoadLayoutTextures start\n");
        for (int i = 0; i < static_cast<int>(PAD_LAYOUT_COUNT); ++i) {
            if (m_layoutTex[i]) continue;

            // 1) Tarjeta incrustada en el XEX (independiente de rutas).
            int iw = 0, ih = 0, ic = 0;
            unsigned char* img = stbi_load_from_memory(kLayoutJpgData[i],
                                                       static_cast<int>(kLayoutJpgSize[i]),
                                                       &iw, &ih, &ic, 4);
            if (img) {
                // stb_image ya entrega RGBA; el renderer lo convierte a ARGB.
                m_layoutStatus[i] = 1;
                m_layoutTex[i] = m_renderer.CreateTextureFromRGBA(iw, ih, img);
                m_layoutTexW[i] = iw;
                m_layoutTexH[i] = ih;
                if (m_layoutTex[i]) m_layoutStatus[i] = 2;
                if (dbg) fprintf(dbg, "embedded[%d] tex=%p %dx%d\n", i,
                                 reinterpret_cast<void*>(m_layoutTex[i]), iw, ih);
                stbi_image_free(img);
            }
            if (m_layoutTex[i]) continue;

            char path[260];
            for (int d = 0; d < 7 && !m_layoutTex[i]; ++d) {
                _snprintf(path, sizeof(path) - 1, "%s%s", kDirs[d], kFiles[i]);
                path[sizeof(path) - 1] = '\0';
                int w = 0, h = 0;
                unsigned char* pixels = NULL;
                const bool ok = LoadBmpBGRA(path, w, h, pixels);
                if (dbg) fprintf(dbg, "try %s ok=%d w=%d h=%d\n", path, ok ? 1 : 0, w, h);
                if (ok) {
                    m_layoutStatus[i] = 1;
                    m_layoutTex[i] = m_renderer.CreateTextureFromRGBA(w, h, pixels);
                    m_layoutTexW[i] = w;
                    m_layoutTexH[i] = h;
                    if (m_layoutTex[i]) m_layoutStatus[i] = 2;
                    if (dbg) fprintf(dbg, "tex[%d]=%p %dx%d\n", i,
                                     reinterpret_cast<void*>(m_layoutTex[i]), w, h);
                    free(pixels);
                }
            }
        }
        if (dbg) {
            fprintf(dbg, "LoadLayoutTextures end\n");
            fclose(dbg);
        }
    }

    void ReleaseLayoutTextures() {
        for (int i = 0; i < static_cast<int>(PAD_LAYOUT_COUNT); ++i) {
            m_renderer.ReleaseTexture(m_layoutTex[i]);
            m_layoutTexW[i] = 0;
            m_layoutTexH[i] = 0;
        }
    }

private:
    // ---- Modo simple / avanzado -------------------------------------
    enum CtrlItemId {
        CTRL_CAPTURE = 0, CTRL_BATTERY, CTRL_VIRTUAL, CTRL_GENERIC, CTRL_KBM_CAPTURE,
        CTRL_KBM_CONFIG, CTRL_ANALOG_TEST, CTRL_TEST, CTRL_REMAP,
        CTRL_RESET_REMAP, CTRL_EXCEPTIONS, CTRL_DISCONNECT, CTRL_ITEM_COUNT
    };
    enum CfgItemId {
        CFG_SAVE = 0, CFG_RECONNECT, CFG_FORGET, CFG_IPC, CFG_LANG,
        CFG_THEME, CFG_ADVANCED, CFG_FACTORY, CFG_EXIT, CFG_ITEM_COUNT
    };

    int HubItemCount() const { return m_advancedMode ? 6 : 5; }

    AppScreen HubScreenAt(int i) const {
        static const AppScreen kFull[6] = {
            SCREEN_BLUETOOTH, SCREEN_AUDIO, SCREEN_USB_AUDIO,
            SCREEN_CONTROLS, SCREEN_DIAG, SCREEN_CONFIG
        };
        static const AppScreen kSimple[5] = {
            SCREEN_BLUETOOTH, SCREEN_AUDIO, SCREEN_USB_AUDIO,
            SCREEN_CONTROLS, SCREEN_CONFIG
        };
        if (i < 0) i = 0;
        if (m_advancedMode) return (i < 6) ? kFull[i] : SCREEN_CONFIG;
        return (i < 5) ? kSimple[i] : SCREEN_CONFIG;
    }

    ManagerText HubTitleAt(int i) const {
        static const ManagerText kFull[6] = {
            MT_HUB_BT, MT_HUB_AUDIO_BT, MT_HUB_AUDIO_USB,
            MT_HUB_CONTROLS, MT_HUB_DIAG, MT_HUB_CONFIG
        };
        static const ManagerText kSimple[5] = {
            MT_HUB_BT, MT_HUB_AUDIO_BT, MT_HUB_AUDIO_USB,
            MT_HUB_CONTROLS, MT_HUB_CONFIG
        };
        if (i < 0) i = 0;
        if (m_advancedMode) return (i < 6) ? kFull[i] : MT_HUB_CONFIG;
        return (i < 5) ? kSimple[i] : MT_HUB_CONFIG;
    }

    int CtrlItemCount() const { return m_advancedMode ? 12 : 7; }

    CtrlItemId CtrlItemAt(int i) const {
        static const CtrlItemId kFull[12] = {
            CTRL_CAPTURE, CTRL_BATTERY, CTRL_VIRTUAL, CTRL_GENERIC, CTRL_KBM_CAPTURE,
            CTRL_KBM_CONFIG, CTRL_ANALOG_TEST, CTRL_TEST, CTRL_REMAP,
            CTRL_RESET_REMAP, CTRL_EXCEPTIONS, CTRL_DISCONNECT
        };
        static const CtrlItemId kSimple[7] = {
            CTRL_KBM_CONFIG, CTRL_ANALOG_TEST, CTRL_BATTERY, CTRL_TEST, CTRL_REMAP,
            CTRL_RESET_REMAP, CTRL_DISCONNECT
        };
        if (i < 0) i = 0;
        if (m_advancedMode) return (i < 12) ? kFull[i] : CTRL_DISCONNECT;
        return (i < 7) ? kSimple[i] : CTRL_DISCONNECT;
    }

    int CfgItemCount() const { return m_advancedMode ? 9 : 6; }

    CfgItemId CfgItemAt(int i) const {
        static const CfgItemId kFull[9] = {
            CFG_SAVE, CFG_RECONNECT, CFG_FORGET, CFG_IPC,
            CFG_LANG, CFG_THEME, CFG_ADVANCED, CFG_FACTORY, CFG_EXIT
        };
        static const CfgItemId kSimple[6] = {
            CFG_LANG, CFG_THEME, CFG_ADVANCED,
            CFG_SAVE, CFG_FACTORY, CFG_EXIT
        };
        if (i < 0) i = 0;
        if (m_advancedMode) return (i < 9) ? kFull[i] : CFG_EXIT;
        return (i < 6) ? kSimple[i] : CFG_EXIT;
    }

    void ClampModeCursors() {
        if (m_hubIndex >= HubItemCount()) m_hubIndex = HubItemCount() - 1;
        if (m_controlsCursor >= CtrlItemCount()) {
            m_controlsCursor = CtrlItemCount() - 1;
            m_controlsScroll = 0;
        }
        if (m_cfgCursor >= CfgItemCount()) m_cfgCursor = CfgItemCount() - 1;
    }

    void ToggleAdvancedMode() {
        m_advancedMode = !m_advancedMode;
        m_ipc.SetManagerAdvanced(m_advancedMode ? 1u : 0u);
        m_ipc.SaveConfig();
        ClampModeCursors();
        ShowToast(m_advancedMode ? MText(MT_ADVANCED_ON) : MText(MT_ADVANCED_OFF));
    }

    void SyncLocalFromStatus() {
        m_localVolPercent  = m_status.volumePercent;
        m_localMuted       = (m_status.muted != 0);
        m_localToneActive  = (m_status.testToneActive != 0);
        m_localMicMonitor  = (m_usbStatus.micMonitor != 0);
        m_localProfileMode = (m_status.audioProfileMode == 1u) ? 1 : 0;

        AnyLinkUsbAudioStatus usb;
        if (m_ipc.GetUsbAudioStatus(usb)) {
            m_usbStatus = usb;
            m_localUsbVolPercent = usb.volumePercent;
            m_localUsbMuted      = (usb.muted != 0);
            m_localOutputMode    = static_cast<int>(usb.outputMode);
            m_localChannelMode   = static_cast<int>(usb.channelMode);
        }

        AnyLinkHidStatus hid;
        if (m_ipc.GetHidStatus(hid)) {
            m_hidStatus = hid;
            m_localHidEnabled = (hid.options & 1u) != 0u;
            m_localHidGeneric = (hid.options & 2u) != 0u;
            m_localHidKbm     = (hid.options & 4u) != 0u;
            m_localHidInject  = (hid.options & 8u) != 0u;
            if (!m_prefsSyncedFromPlugin) {
                m_prefsSyncedFromPlugin = true;
                if (hid.language <= 4u) { m_lang = hid.language; MSetLang(m_lang); }
                if (hid.theme <= 4u)    { m_theme = hid.theme; ApplyTheme(m_theme); }
                m_advancedMode = (hid.managerAdvanced != 0u);
                ClampModeCursors();
            }
        }
    }

    unsigned long CurrentHidMask() const {
        return (m_localHidEnabled ? 1u : 0u) |
               (m_localHidGeneric ? 2u : 0u) |
               (m_localHidKbm ? 4u : 0u) |
               (m_localHidInject ? 8u : 0u) |
               16u; // overlay habilitado
    }

    void ShowToast(const char* msg) {
        if (!msg) return;
        _snprintf(m_toastText, sizeof(m_toastText) - 1, "%s", msg);
        m_toastText[sizeof(m_toastText) - 1] = '\0';
        m_toastTimer = 2.8f;
    }

    void PollInput(float dt, InputState& out) {
        memset(&out, 0, sizeof(out));
        bool anyXInput = false;
        WORD anyEdge = 0;
        WORD anyBtns = 0;
        int  anyNewDir = 0;
        int  padDirs[4] = { 0, 0, 0, 0 };

        // En el tester y en la prueba de analogicos el stick debe verse, no
        // navegar: si se usa como D-pad cambia de jugador P1..P4 al moverlo y
        // hace imposible configurar nada. Durante la captura de remapeo/wizard
        // tampoco debe desplazar la lista.
        const bool stickNavigates =
            (m_screen != SCREEN_ANALOG && m_screen != SCREEN_TESTER &&
             m_screen != SCREEN_REMAP);

        for (DWORD p = 0; p < 4u; ++p) {
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            if (XInputGetState(p, &st) == ERROR_SUCCESS) {
                anyXInput = true;
                const WORD btns = st.Gamepad.wButtons;
                anyBtns |= btns;
                int d = 0;
                if (stickNavigates) {
                    if (st.Gamepad.sThumbLY >  18000) d |= 1;
                    if (st.Gamepad.sThumbLY < -18000) d |= 2;
                    if (st.Gamepad.sThumbLX < -18000) d |= 4;
                    if (st.Gamepad.sThumbLX >  18000) d |= 8;
                }
                if (btns & XINPUT_GAMEPAD_DPAD_UP)    d |= 1;
                if (btns & XINPUT_GAMEPAD_DPAD_DOWN)  d |= 2;
                if (btns & XINPUT_GAMEPAD_DPAD_LEFT)  d |= 4;
                if (btns & XINPUT_GAMEPAD_DPAD_RIGHT) d |= 8;
                padDirs[p] = d;

                const WORD edgeP = static_cast<WORD>(btns & ~m_prevPadButtons[p]);
                const int newDirP = d & ~m_prevPadDir[p];
                m_prevPadButtons[p] = btns;
                m_prevPadDir[p] = d;

                if (edgeP != 0 || newDirP != 0) {
                    m_activePlayer = static_cast<int>(p);
                    anyEdge |= edgeP;
                    anyNewDir |= newDirP;
                }
            } else {
                m_prevPadButtons[p] = 0;
                m_prevPadDir[p] = 0;
            }
        }

        // Fallback si la inyeccion virtual esta desactivada: permite navegar el Manager desde HID directo.
        if (!anyXInput && m_hidStatus.attached && m_hidStatus.ready) {
            const WORD btns = m_hidStatus.buttons;
            anyBtns |= btns;
            int d = 0;
            if (stickNavigates) {
                if (m_hidStatus.leftY >  18000) d |= 1;
                if (m_hidStatus.leftY < -18000) d |= 2;
                if (m_hidStatus.leftX < -18000) d |= 4;
                if (m_hidStatus.leftX >  18000) d |= 8;
            }
            if (btns & XINPUT_GAMEPAD_DPAD_UP)    d |= 1;
            if (btns & XINPUT_GAMEPAD_DPAD_DOWN)  d |= 2;
            if (btns & XINPUT_GAMEPAD_DPAD_LEFT)  d |= 4;
            if (btns & XINPUT_GAMEPAD_DPAD_RIGHT) d |= 8;
            anyEdge = static_cast<WORD>(btns & ~m_prevHidFallbackBtns);
            anyNewDir = d & ~m_prevHidFallbackDir;
            m_prevHidFallbackBtns = btns;
            m_prevHidFallbackDir  = d;
            padDirs[0] = d;
        } else {
            m_prevHidFallbackBtns = 0;
            m_prevHidFallbackDir  = 0;
        }

        out.pressA = (anyEdge & XINPUT_GAMEPAD_A) != 0;
        out.pressB = (anyEdge & XINPUT_GAMEPAD_B) != 0;
        out.pressX = (anyEdge & XINPUT_GAMEPAD_X) != 0;
        out.pressY = (anyEdge & XINPUT_GAMEPAD_Y) != 0;
        out.pressLB = (anyEdge & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0;
        out.pressRB = (anyEdge & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
        out.startHeld = (anyBtns & XINPUT_GAMEPAD_START) != 0;
        out.backHeld  = (anyBtns & XINPUT_GAMEPAD_BACK) != 0;
        m_startHeld = out.startHeld;
        m_backHeld  = out.backHeld;

        int activeDir = (m_activePlayer >= 0 && m_activePlayer < 4) ? padDirs[m_activePlayer] : 0;
        if (activeDir == 0) {
            for (int p = 0; p < 4; ++p) {
                if (padDirs[p] != 0) { activeDir = padDirs[p]; break; }
            }
        }

        if (anyNewDir != 0) {
            out.up    = (anyNewDir & 1) != 0;
            out.down  = (anyNewDir & 2) != 0;
            out.left  = (anyNewDir & 4) != 0;
            out.right = (anyNewDir & 8) != 0;
            m_dirRepeatTimer = 0.28f;
        } else if (activeDir != 0) {
            m_dirRepeatTimer -= dt;
            if (m_dirRepeatTimer <= 0.0f) {
                m_dirRepeatTimer = 0.09f;
                out.up    = (activeDir & 1) != 0;
                out.down  = (activeDir & 2) != 0;
                out.left  = (activeDir & 4) != 0;
                out.right = (activeDir & 8) != 0;
            }
        }
    }

    int GetBtRowCount() const {
        // 0:Buscar, 1:Desconectar, 2:Olvidar guardado, 3..:Dispositivos
        return 3 + static_cast<int>(m_status.deviceCount);
    }

    void RefreshLogTail() {
        m_ipc.ReadLogTail(m_logLines, m_logLineCount);
        m_diagScroll = 0;
    }

    void ExecuteForgetCurrentOrSaved(bool useCursorRow) {
        if (useCursorRow && m_btCursor >= 3) {
            unsigned int devIdx = static_cast<unsigned int>(m_btCursor - 3);
            if (devIdx < m_status.deviceCount) {
                bool ok = m_ipc.ForgetDeviceByMac(m_status.devices[devIdx].macStr);
                m_ipc.PollStatus(m_status);
                SyncLocalFromStatus();
                ShowToast(ok ? MText(MT_TOAST_FORGOTTEN) : MText(MT_TOAST_FORGET_FAIL));
                return;
            }
        }
        bool ok = m_ipc.ForgetSavedDevice();
        m_ipc.PollStatus(m_status);
        SyncLocalFromStatus();
        ShowToast(ok ? MText(MT_TOAST_FORGOTTEN_CONFIG) : MText(MT_TOAST_FORGET_CONFIG_FAIL));
    }

    void StopActiveVibration() {
        if (m_vibPlayer >= 0 && m_vibPlayer < 4) {
            XINPUT_VIBRATION vib;
            vib.wLeftMotorSpeed = 0;
            vib.wRightMotorSpeed = 0;
            XInputSetState(static_cast<DWORD>(m_vibPlayer), &vib);
            m_vibPlayer = -1;
        }
        m_vibTimer = 0.0f;
    }

    void UpdateTesterHolds(float dt) {
        if (m_screen != SCREEN_TESTER) {
            m_testerHoldB = 0.0f;
            m_testerHoldX = 0.0f;
            m_testerHoldY = 0.0f;
            m_testerTrigX = false;
            m_testerTrigY = false;
            return;
        }

        WORD targetBtns = 0u;
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (XInputGetState(static_cast<DWORD>(m_testerPlayer), &st) == ERROR_SUCCESS) {
            targetBtns = st.Gamepad.wButtons;
        } else if (m_testerPlayer == 0 && m_hidStatus.attached && m_hidStatus.ready) {
            targetBtns = m_hidStatus.buttons;
        }

        WORD anyBtns = targetBtns;
        for (DWORD p = 0; p < 4u; ++p) {
            XINPUT_STATE pst;
            memset(&pst, 0, sizeof(pst));
            if (XInputGetState(p, &pst) == ERROR_SUCCESS) {
                anyBtns |= pst.Gamepad.wButtons;
            }
        }
        if (m_hidStatus.attached && m_hidStatus.ready) {
            anyBtns |= m_hidStatus.buttons;
        }

        if (anyBtns & XINPUT_GAMEPAD_B) {
            m_testerHoldB += dt;
            if (m_testerHoldB >= 0.55f) {
                StopActiveVibration();
                m_testerHoldB = 0.0f;
                m_uiAudio.PlayBack();
                m_screen = SCREEN_CONTROLS;
                return;
            }
        } else {
            m_testerHoldB = 0.0f;
        }

        m_testerHoldY = 0.0f;
        m_testerTrigY = false;

        if (targetBtns & XINPUT_GAMEPAD_X) {
            m_testerHoldX += dt;
            if (!m_testerTrigX && m_testerHoldX >= 0.35f) {
                m_testerTrigX = true;
                XINPUT_STATE chk;
                memset(&chk, 0, sizeof(chk));
                if (XInputGetState(static_cast<DWORD>(m_testerPlayer), &chk) == ERROR_SUCCESS) {
                    StopActiveVibration();
                    XINPUT_VIBRATION vib;
                    vib.wLeftMotorSpeed = 0xFFFF;
                    vib.wRightMotorSpeed = 0xFFFF;
                    XInputSetState(static_cast<DWORD>(m_testerPlayer), &vib);
                    m_vibTimer = 0.7f;
                    m_vibPlayer = m_testerPlayer;
                    m_uiAudio.PlayClick();
                    ShowToast(MText(MT_TESTER_VIB_TOAST));
                } else {
                    ShowToast(MText(MT_TESTER_NO_PAD));
                }
            }
        } else {
            m_testerHoldX = 0.0f;
            m_testerTrigX = false;
        }
    }

    void HandleInput(const InputState& in) {
        // Complete navigation lockout during Remap Wizard or single-button capture:
        // NO button (A, B, X, Y, D-Pad, LB/RB, sticks) may move menus or exit.
        // Safe exit during Wizard is START+BACK held 2.0s (handled in UpdateAnimations).
        if (m_screen == SCREEN_REMAP && (m_wizardActive || m_captureActive)) {
            return;
        }
        if (m_screen == SCREEN_LAYOUTS) {
            const int n = static_cast<int>(PAD_LAYOUT_COUNT);
            if (in.left || in.right || in.pressA) {
                const int dir = in.left ? -1 : 1;
                m_layoutPreview = (m_layoutPreview + dir + n) % n;
                m_uiAudio.PlayMove();
            } else if (in.pressB) {
                m_uiAudio.PlayBack();
                m_screen = SCREEN_CONTROLS;
            }
            return;
        }
        if (m_screen == SCREEN_ANALOG) {
            // B sale del test; antes el return temprano se comia el boton.
            if (in.pressB) {
                m_uiAudio.PlayBack();
                m_screen = SCREEN_CONTROLS;
                return;
            }
            // El jugador se cambia con START+BACK mantenidos (ver UpdateAnimations).
            return;
        }
        if (m_screen == SCREEN_TESTER) {
            // El jugador se cambia con START+BACK mantenidos (ver UpdateAnimations).
            return;
        }

        // Sonidos de interfaz estilo Xbox clasico.
        if (in.pressB) {
            m_uiAudio.PlayBack();
        } else if (in.pressA) {
            m_uiAudio.PlayClick();
        } else if (in.up || in.down || in.left || in.right) {
            m_uiAudio.PlayMove();
        }

        // Pequeño desplazamiento al navegar listas: da sensacion de continuidad
        // sin animar cada fila por separado.
        // (Eliminado el "kick" vertical: el panel ya no salta al moverse.)

        if (m_screen == SCREEN_HUB) {
            const int hubCount = HubItemCount();
            if (in.up)   m_hubIndex = (m_hubIndex + hubCount - 1) % hubCount;
            if (in.down) m_hubIndex = (m_hubIndex + 1) % hubCount;
            if (m_hubIndex >= hubCount) m_hubIndex = hubCount - 1;
            if (in.pressA) {
                m_screen = HubScreenAt(m_hubIndex);
                m_lastSubScreen = m_screen;
                if (m_screen == SCREEN_DIAG) {
                    RefreshLogTail();
                } else if (m_screen == SCREEN_CONTROLS) {
                    RefreshTitleLists();
                }
            } else if (in.pressB) {
                m_running = false;
            }
            return;
        }

        if (in.pressB) {
            const bool capturing = (m_screen == SCREEN_REMAP) && (m_captureActive || m_wizardActive);
            if (!capturing) {
                if (m_screen == SCREEN_REMAP) {
                    m_captureActive = false;
                    m_wizardActive = false;
                    m_screen = SCREEN_CONTROLS;
                } else if (m_screen == SCREEN_KBM) {
                    m_kbmWizard = 0;
                    m_screen = SCREEN_CONTROLS;
                } else if (m_screen == SCREEN_ANALOG) {
                    m_screen = SCREEN_CONTROLS;
                } else if (m_screen == SCREEN_EXCEPTIONS) {
                    m_screen = SCREEN_CONTROLS;
                } else {
                    m_screen = SCREEN_HUB;
                }
                return;
            }
        }

        if (!m_attached) {
            // Sin plugin el Manager sigue siendo usable para reintentar o
            // salir; antes B no hacia nada y parecia colgado.
            if (in.pressB) {
                ManagerLog("[MANAGER] exit requested without plugin");
                m_running = false;
                return;
            }
            if (in.pressA) {
                m_pluginFileOnDisk = CheckPluginFileOnDisk();
                m_attached = m_ipc.TryAttach();
                if (m_attached && m_ipc.PollStatus(m_status)) {
                    SyncLocalFromStatus();
                }
                ShowToast(m_attached ? MText(MT_PLUGIN_ACTIVE) : MText(MT_PLUGIN_NOT_FOUND));
            }
            return;
        }

        if (m_screen == SCREEN_BLUETOOTH) {
            int total = GetBtRowCount();
            if (total < 3) total = 3;
            if (m_btCursor >= total) m_btCursor = total - 1;
            if (in.up   && m_btCursor > 0)         --m_btCursor;
            if (in.down && m_btCursor + 1 < total) ++m_btCursor;

            const int visible = 6;
            if (m_btCursor < m_btScroll) m_btScroll = m_btCursor;
            if (m_btCursor >= m_btScroll + visible) m_btScroll = m_btCursor - visible + 1;

            if (in.pressY) {
                ExecuteForgetCurrentOrSaved(true);
            } else if (in.pressX) {
                m_ipc.DisconnectDevice();
                ShowToast(MText(MT_TOAST_DISCONNECTING));
            } else if (in.pressA) {
                if (m_btCursor == 0) {
                    if (m_status.isScanning) {
                        m_ipc.StopScan();
                        ShowToast(MText(MT_TOAST_STOP_SCAN));
                    } else {
                        ShowToast(m_ipc.StartScan() ? MText(MT_TOAST_SCANNING) : MText(MT_TOAST_ADAPTER_NOT_READY));
                    }
                } else if (m_btCursor == 1) {
                    m_ipc.DisconnectDevice();
                    ShowToast(MText(MT_TOAST_DISCONNECTING_LINK));
                } else if (m_btCursor == 2) {
                    ExecuteForgetCurrentOrSaved(false);
                } else {
                    unsigned int devIdx = static_cast<unsigned int>(m_btCursor - 3);
                    if (devIdx < m_status.deviceCount) {
                        bool ok = m_ipc.ConnectDevice(m_status.devices[devIdx].macStr);
                        ShowToast(ok ? MText(MT_TOAST_CONNECTING_LINK) : MText(MT_TOAST_CONNECT_FAIL));
                    }
                }
            }
        } else if (m_screen == SCREEN_AUDIO) {
            if (in.up)   m_audioCursor = (m_audioCursor + 4) % 5;
            if (in.down) m_audioCursor = (m_audioCursor + 1) % 5;

            if (m_audioCursor == 0) {
                int delta = 0;
                if (in.left)   delta = -5;
                if (in.right)  delta =  5;
                if (in.pressA) delta = 10;
                if (delta != 0) {
                    int next = static_cast<int>(m_localVolPercent) + delta;
                    if (in.pressA && next > 100) next = 10;
                    if (next < 0) next = 0;
                    if (next > 100) next = 100;
                    m_localVolPercent = static_cast<unsigned char>(next);
                    m_ipc.SetVolume(static_cast<unsigned long>(m_localVolPercent));
                }
            } else if (m_audioCursor == 1) {
                if (in.pressA || in.left || in.right) {
                    m_localMuted = !m_localMuted;
                    m_ipc.SetMute(m_localMuted);
                    ShowToast(m_localMuted ? MText(MT_TOAST_AUDIO_MUTED) : MText(MT_TOAST_AUDIO_UNMUTED));
                }
            } else if (m_audioCursor == 2) {
                if (in.pressA || in.left || in.right) {
                    m_localProfileMode = (m_localProfileMode == 0) ? 1 : 0;
                    m_ipc.SetAudioProfileMode(static_cast<unsigned long>(m_localProfileMode));
                    ShowToast((m_localProfileMode == 1)
                        ? MText(MT_TOAST_PROFILE_CHAT)
                        : MText(MT_TOAST_PROFILE_GAME));
                }
            } else if (m_audioCursor == 3) {
                if (in.pressA || in.left || in.right) {
                    m_localMicMonitor = !m_localMicMonitor;
                    m_ipc.SetMicMonitor(m_localMicMonitor);
                    m_ipc.SaveConfig();
                    ShowToast(m_localMicMonitor ? "MIC MONITOR ON" : "MIC MONITOR OFF");
                }
            } else if (m_audioCursor == 4) {
                if (in.pressA || in.left || in.right) {
                    m_localToneActive = !m_localToneActive;
                    m_ipc.SetTestTone(m_localToneActive);
                    ShowToast(m_localToneActive ? MText(MT_TOAST_TONE_ON) : MText(MT_TOAST_TONE_OFF));
                }
            }
        } else if (m_screen == SCREEN_USB_AUDIO) {
            if (in.up)   m_usbAudioCursor = (m_usbAudioCursor + 6) % 7;
            if (in.down) m_usbAudioCursor = (m_usbAudioCursor + 1) % 7;

            if (m_usbAudioCursor == 0) {
                if (in.pressA) {
                    ShowToast(MText(MT_TOAST_USB_DAC_HINT));
                }
            } else if (m_usbAudioCursor == 1) {
                if (in.pressA || in.left || in.right) {
                    m_localChannelMode = (m_localChannelMode + 1) % 6;
                    m_ipc.SetUsbChannelMode(static_cast<unsigned long>(m_localChannelMode));
                    static const char* kChTxt[6] = { "AUTO", "STEREO", "3.1", "4.1", "5.1", "7.1" };
                    ShowToast(kChTxt[m_localChannelMode]);
                }
            } else if (m_usbAudioCursor == 2) {
                int delta = 0;
                if (in.left)   delta = -5;
                if (in.right)  delta =  5;
                if (in.pressA) delta = 10;
                if (delta != 0) {
                    int next = static_cast<int>(m_localUsbVolPercent) + delta;
                    if (in.pressA && next > 100) next = 10;
                    if (next < 0) next = 0;
                    if (next > 100) next = 100;
                    m_localUsbVolPercent = static_cast<unsigned char>(next);
                    m_ipc.SetUsbAudioVolume(static_cast<unsigned long>(m_localUsbVolPercent));
                }
            } else if (m_usbAudioCursor == 3) {
                if (in.pressA || in.left || in.right) {
                    m_localUsbMuted = !m_localUsbMuted;
                    m_ipc.SetUsbAudioMute(m_localUsbMuted);
                    ShowToast(m_localUsbMuted ? MText(MT_TOAST_USB_MUTED) : MText(MT_TOAST_USB_UNMUTED));
                }
            } else if (m_usbAudioCursor == 4) {
                if (in.pressA || in.left || in.right) {
                    m_localOutputMode = (m_localOutputMode + 1) % 4; // 0=Auto 1=BT 2=USB 3=Off
                    m_ipc.SetAudioOutputMode(static_cast<unsigned long>(m_localOutputMode));
                    static const char* kModeTxt[4] = { MText(MT_ROUTE_AUTO_USB_BT), MText(MT_ROUTE_BT_ONLY), MText(MT_ROUTE_USB_ONLY), "OFF" };
                    ShowToast(kModeTxt[m_localOutputMode]);
                }
            } else if (m_usbAudioCursor == 5) {
                if (in.pressA) {
                    m_ipc.StartChannelTest(600);
                    ShowToast(MText(MT_TOAST_TESTING_CHANNELS));
                }
            } else if (m_usbAudioCursor == 6) {
                if (in.pressA) {
                    m_ipc.SaveConfig();
                    ShowToast(MText(MT_TOAST_CONFIG_SAVED_BT_USB));
                }
            }
        } else if (m_screen == SCREEN_CONTROLS) {
            const int totalCtrl = CtrlItemCount();
            if (in.up   && m_controlsCursor > 0)             --m_controlsCursor;
            if (in.down && m_controlsCursor + 1 < totalCtrl) ++m_controlsCursor;
            if (m_controlsCursor < m_controlsScroll) m_controlsScroll = m_controlsCursor;
            if (m_controlsCursor >= m_controlsScroll + 7) m_controlsScroll = m_controlsCursor - 6;

            if (in.pressY && m_advancedMode) {
                ExecuteForgetCurrentOrSaved(false);
                return;
            }
            if (in.pressX) {
                m_ipc.DisconnectControllers();
                ShowToast(MText(MT_TOAST_PADS_DISCONNECTED));
                return;
            }
            if (in.pressA) {
                const CtrlItemId item = CtrlItemAt(m_controlsCursor);
                if (item == CTRL_CAPTURE) {
                    m_localHidEnabled = !m_localHidEnabled;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidEnabled ? MText(MT_TOAST_HID_ON)
                                                : MText(MT_TOAST_HID_OFF));
                } else if (item == CTRL_VIRTUAL) {
                    m_localHidInject = !m_localHidInject;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidInject ? MText(MT_TOAST_PAD_ON) : MText(MT_TOAST_PAD_OFF));
                } else if (item == CTRL_GENERIC) {
                    m_localHidGeneric = !m_localHidGeneric;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidGeneric ? MText(MT_TOAST_GENERIC_ON) : MText(MT_TOAST_GENERIC_OFF));
                } else if (item == CTRL_KBM_CAPTURE) {
                    m_localHidKbm = !m_localHidKbm;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidKbm ? MText(MT_TOAST_KBM_ON)
                                            : MText(MT_TOAST_KBM_OFF));
                } else if (item == CTRL_KBM_CONFIG) {
                    m_screen = SCREEN_KBM;
                    m_kbmCursor = 0;
                    m_kbmScroll = 0;
                    m_kbmWizard = 0;
                } else if (item == CTRL_ANALOG_TEST) {
                    const int firstHid = FirstHidPlayer();
                    m_testerPlayer = (m_activePlayer >= 0 && m_activePlayer < 4)
                                     ? m_activePlayer : ((firstHid >= 0) ? firstHid : 0);
                    m_screen = SCREEN_ANALOG;
                    m_testerHoldB = 0.0f;
                    m_testerHoldX = 0.0f;
                    m_testerHoldY = 0.0f;
                } else if (item == CTRL_TEST) {
                    const int firstHid = FirstHidPlayer();
                    m_testerPlayer = (m_activePlayer >= 0 && m_activePlayer < 4)
                                     ? m_activePlayer : ((firstHid >= 0) ? firstHid : 0);
                    m_testerHoldB = 0.0f;
                    m_testerHoldX = 0.0f;
                    m_testerHoldY = 0.0f;
                    m_testerTrigX = false;
                    m_testerTrigY = false;
                    m_screen = SCREEN_TESTER;
                } else if (item == CTRL_REMAP) {
                    m_screen = SCREEN_REMAP;
                    m_remapCursor = 0;
                    m_remapScroll = 0;
                    m_captureActive = false;
                    m_wizardActive = false;
                    RefreshRemapExt();
                } else if (item == CTRL_RESET_REMAP) {
                    ResetRemapAndExt();
                } else if (item == CTRL_EXCEPTIONS) {
                    m_screen = SCREEN_EXCEPTIONS;
                    m_excCursor = 0;
                    m_excScroll = 0;
                    RefreshTitleLists();
                } else if (item == CTRL_DISCONNECT) {
                    m_ipc.DisconnectControllers();
                    ShowToast(MText(MT_TOAST_PADS_DISCONNECTED));
                }
            }
        } else if (m_screen == SCREEN_KBM) {
            if (m_kbmWizard) {
                if (in.pressX) {
                    AdvanceKbmWizard();
                } else if (in.pressB) {
                    m_kbmWizard = 0;
                    ShowToast(MText(MT_WIZ_CANCELLED));
                }
                return;
            }
            const int total = 8;
            if (in.up && m_kbmCursor > 0) --m_kbmCursor;
            if (in.down && m_kbmCursor + 1 < total) ++m_kbmCursor;
            if (m_kbmCursor < m_kbmScroll) m_kbmScroll = m_kbmCursor;
            if (m_kbmCursor >= m_kbmScroll + 7) m_kbmScroll = m_kbmCursor - 6;

            if (m_kbmCursor == 1 && (in.left || in.right || in.pressA)) {
                int v = static_cast<int>(m_hidStatus.kbmSensitivity) + (in.left ? -5 : 5);
                if (v < 1) v = 1;
                if (v > 100) v = 100;
                m_ipc.SetKbmSensitivity(static_cast<unsigned long>(v));
                m_hidStatus.kbmSensitivity = static_cast<unsigned char>(v);
            } else if (m_kbmCursor == 2 && (in.left || in.right || in.pressA)) {
                int v = static_cast<int>(m_hidStatus.kbmDeadzone) + (in.left ? -1 : 1);
                if (v < 0) v = 0;
                if (v > 40) v = 40;
                m_ipc.SetKbmDeadzone(static_cast<unsigned long>(v));
                m_hidStatus.kbmDeadzone = static_cast<unsigned char>(v);
            } else if (in.pressA) {
                if (m_kbmCursor == 0) {
                    const bool on = (m_hidStatus.kbmEnabled == 0);
                    m_ipc.SetKbmEnabled(on ? 1u : 0u);
                    m_hidStatus.kbmEnabled = on ? 1u : 0u;
                    ShowToast(on ? MText(MT_KBM_MAP_ON) : MText(MT_KBM_MAP_OFF));
                } else if (m_kbmCursor == 3) {
                    const bool on = (m_hidStatus.kbmInvertY == 0);
                    m_ipc.SetKbmInvertY(on ? 1u : 0u);
                    m_hidStatus.kbmInvertY = on ? 1u : 0u;
                    ShowToast(MText(MT_TOAST_SAVED));
                } else if (m_kbmCursor == 4) {
                    StartKbmWizard(false);
                } else if (m_kbmCursor == 5) {
                    StartKbmWizard(true);
                } else if (m_kbmCursor == 6) {
                    m_ipc.ResetKbm();
                    m_hidStatus.kbmEnabled = 0;
                    m_hidStatus.kbmSensitivity = 50;
                    m_hidStatus.kbmDeadzone = 8;
                    m_hidStatus.kbmInvertY = 0;
                    ShowToast(MText(MT_TOAST_RESET));
                } else if (m_kbmCursor == 7) {
                    m_screen = SCREEN_CONTROLS;
                }
            }
        } else if (m_screen == SCREEN_REMAP) {
            if (m_wizardActive) {
                // Ningun boton navega, cancela ni salta durante el asistente:
                // A/B/X/Y/Start/Back/D-Pad se capturan como paso. El unico
                // avance automatico es el timeout de 8 s si no hay input.
                return;
            }

            const int total = 20; // 0 wizard, 1 A/B, 2..18 botones, 19 reset

            if (!m_captureActive) {
                if (in.up && m_remapCursor > 0) --m_remapCursor;
                if (in.down && m_remapCursor + 1 < total) ++m_remapCursor;
                if (m_remapCursor < m_remapScroll) m_remapScroll = m_remapCursor;
                if (m_remapCursor >= m_remapScroll + 7) m_remapScroll = m_remapCursor - 6;

                if (in.pressY) {
                    if (m_remapCursor >= 2 && m_remapCursor <= 18) {
                        // Y sobre un destino = omitirlo/desactivarlo (255).
                        const int ti = m_remapCursor - 2;
                        m_ipc.SetRemap(static_cast<unsigned long>(ti), 255u);
                        m_hidStatus.remap[ti] = 255u;
                        ShowToast(MText(MT_REMAP_TARGET_OFF));
                    } else {
                        StartWizard();
                    }
                } else if (in.pressX) {
                    if (m_remapCursor >= 2 && m_remapCursor <= 18) {
                        // X sobre un destino = resetear SOLO ese control a AUTO.
                        const int ti = m_remapCursor - 2;
                        m_ipc.SetRemap(static_cast<unsigned long>(ti), 0u);
                        m_hidStatus.remap[ti] = 0u;
                        ShowToast(MText(MT_REMAP_TARGET_AUTO));
                    } else {
                        ResetRemapAndExt();
                    }
                } else if (m_remapCursor == 19) {
                    if (in.pressA) ResetRemapAndExt();
                } else if (m_remapCursor == 0) {
                    if (in.pressA) StartWizard();
                } else if (m_remapCursor == 1) {
                    if (in.pressA) {
                        const bool next = (m_remapExt.swapAB == 0u);
                        m_ipc.SetSwapAB(next ? 1u : 0u);
                        m_remapExt.swapAB = next ? 1u : 0u;
                        ShowToast(next ? MText(MT_TOAST_SWAP_AB_ON) : MText(MT_TOAST_SWAP_AB_OFF));
                    }
                } else {
                    const int ti = m_remapCursor - 2;
                    if (in.pressA) {
                        m_captureActive = true;
                        m_captureTarget = ti;
                        m_captureBaseline = m_hidStatus.rawButtons;
                        m_captureStart = GetTickCount();
                        ShowToast(MText(MT_REMAP_WAIT));
                    }
                }
            }
        } else if (m_screen == SCREEN_EXCEPTIONS) {
            const int total = m_titleExcCount + m_titleSeenCount;
            if (in.up && m_excCursor > 0) --m_excCursor;
            if (in.down && m_excCursor + 1 < total) ++m_excCursor;
            if (m_excCursor < m_excScroll) m_excScroll = m_excCursor;
            if (m_excCursor >= m_excScroll + 7) m_excScroll = m_excCursor - 6;

            if (in.pressA) {
                if (m_excCursor < m_titleExcCount) {
                    // Excepcion existente: A la elimina (vuelve a emular).
                    const unsigned long id = m_titleExc[m_excCursor];
                    m_ipc.RemoveTitleException(id);
                    RefreshTitleLists();
                    ShowToast(MText(MT_EXC_REMOVED));
                } else {
                    const int si = m_excCursor - m_titleExcCount;
                    if (si >= 0 && si < m_titleSeenCount) {
                        const unsigned long id = m_titleSeen[si];
                        m_ipc.SetTitleException(id, 1u);
                        RefreshTitleLists();
                        ShowToast(MText(MT_EXC_ADDED));
                    }
                }
            } else if (in.pressX) {
                if (m_excCursor < m_titleExcCount) {
                    const unsigned long id = m_titleExc[m_excCursor];
                    m_ipc.RemoveTitleException(id);
                    RefreshTitleLists();
                    ShowToast(MText(MT_EXC_REMOVED));
                }
            } else if (in.pressY) {
                RefreshTitleLists();
                ShowToast(MText(MT_LIST_UPDATED));
            }
        } else if (m_screen == SCREEN_DIAG) {
            if (in.pressX || in.pressA) {
                RefreshLogTail();
                ShowToast(MText(MT_TOAST_LOG_UPDATED));
            }
            if (in.up   && m_diagScroll > 0) --m_diagScroll;
            if (in.down && m_diagScroll + 1 < m_logLineCount) ++m_diagScroll;
        } else if (m_screen == SCREEN_CONFIG) {
            const int cfgCount = CfgItemCount();
            if (in.up)   { m_cfgCursor = (m_cfgCursor + cfgCount - 1) % cfgCount; m_factoryConfirmTick = 0; }
            if (in.down) { m_cfgCursor = (m_cfgCursor + 1) % cfgCount; m_factoryConfirmTick = 0; }

            const CfgItemId item = CfgItemAt(m_cfgCursor);
            if (item == CFG_LANG && (in.left || in.right || in.pressA)) {
                int dir = (in.left) ? -1 : 1;
                m_lang = (m_lang + dir + 5) % 5;
                MSetLang(m_lang);
                m_ipc.SetLanguage(static_cast<unsigned long>(m_lang));
                const bool ok = m_ipc.SaveConfig();
                ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
            } else if (item == CFG_THEME && (in.left || in.right || in.pressA)) {
                int dir = (in.left) ? -1 : 1;
                m_theme = (m_theme + dir + 5) % 5;
                ApplyTheme(m_theme);
                m_ipc.SetTheme(static_cast<unsigned long>(m_theme));
                const bool ok = m_ipc.SaveConfig();
                ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
            } else if (item == CFG_ADVANCED && (in.left || in.right || in.pressA || in.pressX)) {
                ToggleAdvancedMode();
            } else if (in.pressA) {
                if (item == CFG_SAVE) {
                    const bool ok = m_ipc.SaveConfig();
                    ShowToast(ok ? MText(MT_TOAST_CONFIG_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
                } else if (item == CFG_RECONNECT) {
                    if (m_status.lastTargetMac[0] != '\0') {
                        m_ipc.ConnectDevice(m_status.lastTargetMac);
                        ShowToast(MText(MT_TOAST_RECONNECTING));
                    } else {
                        ShowToast(MText(MT_TOAST_NO_PREV));
                    }
                } else if (item == CFG_FORGET) {
                    ExecuteForgetCurrentOrSaved(false);
                } else if (item == CFG_IPC) {
                    m_attached = m_ipc.TryAttach();
                    ShowToast(m_attached ? MText(MT_TOAST_IPC_ACTIVE) : MText(MT_TOAST_PLUGIN_MISSING));
                } else if (item == CFG_FACTORY) {
                    const DWORD now = GetTickCount();
                    if (m_factoryConfirmTick == 0 || (now - m_factoryConfirmTick) > 4000u) {
                        m_factoryConfirmTick = now;
                        ShowToast(MText(MT_TOAST_FACTORY_CONFIRM));
                    } else {
                        m_factoryConfirmTick = 0;
                        if (m_ipc.FactoryReset()) {
                            m_lang = 0;
                            MSetLang(0);
                            m_theme = 0;
                            ApplyTheme(0);
                            m_advancedMode = false;
                            m_localVolPercent = 80;
                            m_localMuted = false;
                            m_localProfileMode = 0;
                            m_localToneActive = false;
                            m_localMicMonitor = false;
                            m_localOutputMode = 0;
                            m_localUsbVolPercent = 100;
                            m_localUsbMuted = false;
                            m_localChannelMode = 0;
                            m_localHidEnabled = true;
                            m_localHidGeneric = false;
                            m_localHidKbm = false;
                            m_localHidInject = true;
                            memset(m_hidStatus.remap, 0, sizeof(m_hidStatus.remap));
                            ClampModeCursors();
                            ShowToast(MText(MT_TOAST_FACTORY_DONE));
                        } else {
                            ShowToast(MText(MT_PLUGIN_NOT_FOUND));
                        }
                    }
                } else if (item == CFG_EXIT) {
                    m_ipc.SaveConfig();
                    m_ipc.SaveRemap();
                    m_running = false;
                }
            }
        }
    }

    void UpdateVuChannel(float rawVal, float dt, float& smoothVal, float& peakVal, float& holdTimer) {
        smoothVal = DampF(smoothVal, rawVal, dt, 18.0f);
        if (rawVal >= peakVal) {
            peakVal = rawVal;
            holdTimer = 0.65f;
        } else {
            holdTimer -= dt;
            if (holdTimer <= 0.0f) {
                peakVal = DampF(peakVal, rawVal, dt, 6.0f);
            }
        }
    }

    void UpdateAnimations(float dt) {
        float targetSub = (m_screen == SCREEN_HUB) ? 0.0f : 1.0f;
        m_subLerp = DampF(m_subLerp, targetSub, dt, 11.0f);

        for (int i = 0; i < 6; ++i) {
            float t = (m_screen == SCREEN_HUB && m_hubIndex == i) ? 1.0f : 0.0f;
            m_hubBarLerp[i] = DampF(m_hubBarLerp[i], t, dt, 11.0f);
        }

        int activeRow = -1;
        if (m_screen == SCREEN_BLUETOOTH)      activeRow = m_btCursor - m_btScroll;
        else if (m_screen == SCREEN_AUDIO)     activeRow = m_audioCursor;
        else if (m_screen == SCREEN_USB_AUDIO) activeRow = m_usbAudioCursor;
        else if (m_screen == SCREEN_CONTROLS)  activeRow = m_controlsCursor - m_controlsScroll;
        else if (m_screen == SCREEN_REMAP)     activeRow = m_remapCursor - m_remapScroll;
        else if (m_screen == SCREEN_EXCEPTIONS) activeRow = m_excCursor - m_excScroll;
        else if (m_screen == SCREEN_CONFIG)    activeRow = m_cfgCursor;
        for (int i = 0; i < 10; ++i) {
            const float t = (i == activeRow) ? 1.0f : 0.0f;
            m_rowLerp[i] = DampF(m_rowLerp[i], t, dt, 16.0f);
        }

        m_listKick = DampF(m_listKick, 0.0f, dt, 14.0f);

        float rawL   = ClampF(static_cast<float>(m_status.levelLeft)  / 32767.0f, 0.0f, 1.0f);
        float rawR   = ClampF(static_cast<float>(m_status.levelRight) / 32767.0f, 0.0f, 1.0f);
        float rawMic = ClampF(static_cast<float>(m_status.micLevel)   / 32767.0f, 0.0f, 1.0f);

        UpdateVuChannel(rawL,   dt, m_vuLeftSmooth,  m_vuLeftPeak,  m_vuPeakHoldL);
        UpdateVuChannel(rawR,   dt, m_vuRightSmooth, m_vuRightPeak, m_vuPeakHoldR);
        UpdateVuChannel(rawMic, dt, m_vuMicSmooth,   m_vuMicPeak,   m_vuPeakHoldMic);

        // Safe Wizard cancel: hold START+BACK for 2.0s on any controller.
        if (m_screen == SCREEN_REMAP && m_wizardActive) {
            const bool hidStartBack = ((m_hidStatus.buttons & (XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK)) ==
                                       (XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK));
            if ((m_startHeld && m_backHeld) || hidStartBack) {
                m_wizardCancelHold += dt;
                if (m_wizardCancelHold >= 2.0f) {
                    m_wizardCancelHold = 0.0f;
                    m_wizardActive = false;
                    m_wizardWaitRelease = false;
                    m_captureActive = false;
                    m_uiAudio.PlayBack();
                    ShowToast(MText(MT_WIZ_CANCELLED));
                }
            } else {
                m_wizardCancelHold = 0.0f;
            }
        } else {
            m_wizardCancelHold = 0.0f;
        }

        // START+BACK mantenidos 1 s: unico gesto que cambia P1..P4.
        if (m_screen == SCREEN_ANALOG || m_screen == SCREEN_TESTER) {
            if (m_startHeld && m_backHeld) {
                m_playerComboHold += dt;
                if (m_playerComboHold >= 1.0f) {
                    m_playerComboHold = 0.0f;
                    m_testerPlayer = (m_testerPlayer + 1) % 4;
                    m_uiAudio.PlayMove();
                }
            } else {
                m_playerComboHold = 0.0f;
            }
        } else {
            m_playerComboHold = 0.0f;
        }

        if (m_toastTimer > 0.0f) {
            m_toastTimer -= dt;
            if (m_toastTimer < 0.0f) m_toastTimer = 0.0f;
        }

        if (m_vibTimer > 0.0f) {
            m_vibTimer -= dt;
            if (m_vibTimer <= 0.0f) {
                StopActiveVibration();
            }
        }
    }

    float ScreenXToWorldX(float screenX, float fovYRad, float camDist) const {
        const float W = static_cast<float>(m_renderer.GetWidth());
        const float aspect = m_renderer.GetAspect();
        const float ndcX = (screenX / W) * 2.0f - 1.0f;
        return ndcX * aspect * tanf(fovYRad * 0.5f) * camDist;
    }

    void RenderBackground() {
        const float W = static_cast<float>(m_renderer.GetWidth());
        const float H = static_cast<float>(m_renderer.GetHeight());

        m_renderer.SetOrtho2D();
        m_renderer.SetDepthTest(false);
        m_renderer.SetBlendAlpha();
        m_renderer.DrawRectGrad(0.0f, 0.0f, W, H, g_colBgTop, g_colBgBot);

        const int stepY = (H < 540.0f) ? 4 : 6;
        for (int y = 0; y < static_cast<int>(H); y += stepY) {
            m_renderer.DrawLine2D(0.0f, static_cast<float>(y), W, static_cast<float>(y),
                                  D3DCOLOR_ARGB(14, 0, 0, 0), D3DCOLOR_ARGB(14, 0, 0, 0));
        }

        m_renderer.SetPerspective3D(0.78f, m_renderer.GetAspect(), 0.1f, 50.0f, 0.0f, 0.0f, -7.2f, 0.0f, 0.0f, 0.0f);
        m_renderer.SetBlendAdditive();
        m_renderer.DrawWireframeSphereGrid(
            0.0f, 0.0f, 2.2f, 5.2f,
            m_timeSec * 0.11f,
            0.22f + sinf(m_timeSec * 0.17f) * 0.08f,
            WithAlpha(g_colPanelEdge, 62u),
            WithAlpha(g_colPanelEdge, 30u)
        );
        m_renderer.DrawOrbitalRing3D(
            -0.4f, 0.2f, 1.5f, 3.3f, 0.08f,
            0.9f, m_timeSec * 0.28f, 0.35f,
            WithAlpha(g_colPanelEdge, 70u),
            WithAlpha(g_colBgBot, 0u)
        );
        m_renderer.DrawOrbitalRing3D(
            0.8f, -0.3f, 1.8f, 2.6f, 0.06f,
            -0.6f, -m_timeSec * 0.21f, -0.25f,
            WithAlpha(g_colLimeTop, 55u),
            WithAlpha(g_colBgBot, 0u)
        );
    }

    // --- Prompts alineados a la derecha sin solaparse ---
    float PromptWidth(const char* label, float u) const {
        const float rCirc = 12.0f * u;
        const float labelScale = 1.90f * u;
        return rCirc + 7.0f * u + m_renderer.MeasureTextWidth(label, labelScale);
    }

    void DrawPromptRight(float& rightX, float y, char btn, D3DCOLOR col, const char* label, float u) {
        const float w = PromptWidth(label, u);
        const float x = rightX - w;
        m_renderer.DrawButtonPrompt(x, y, btn, col, label, u);
        rightX = x - 22.0f * u;
    }

    void RenderHubLayer(float alpha) {
        if (alpha <= 0.02f) return;
        DWORD aByte = static_cast<DWORD>(alpha * 255.0f);

        const float W = static_cast<float>(m_renderer.GetWidth());
        const float H = static_cast<float>(m_renderer.GetHeight());
        const float safeL = m_renderer.GetSafeMarginX();
        const float safeT = m_renderer.GetSafeMarginY();
        const float safeW = W - 2.0f * safeL;
        const float safeH = H - 2.0f * safeT;
        const float u     = m_renderer.GetUiScale();
        const bool  is4x3 = m_renderer.Is4x3();

        float slideX = (1.0f - alpha) * (-75.0f * u);
        float orbFracX = is4x3 ? 0.20f : 0.22f;
        float orbX = safeL + safeW * orbFracX + slideX;
        float orbY = safeT + safeH * 0.44f;
        float pulse = 0.88f + 0.12f * sinf(m_timeSec * 2.8f);
        float orbScale = u * (is4x3 ? 0.86f : 1.0f);

        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAdditive();
        m_renderer.DrawCircleGlow(orbX, orbY, 240.0f * orbScale * pulse, WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 115.0f)));
        m_renderer.DrawCircleGlow(orbX, orbY, 160.0f * orbScale * pulse, WithAlpha(g_colLimeBot, static_cast<DWORD>(alpha * 185.0f)));
        m_renderer.DrawCircleGlow(orbX, orbY,  84.0f * orbScale * pulse, WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 235.0f)));

        // Posición 3D exacta del centro del orbe para 4:3 y 16:9
        m_renderer.SetPerspective3D(0.75f, m_renderer.GetAspect(), 0.1f, 30.0f, 0.0f, 0.0f, -6.5f, 0.0f, 0.0f, 0.0f);
        float orbWorldX = ScreenXToWorldX(orbX, 0.75f, 6.5f);
        float orbWorldScale = is4x3 ? 0.82f : 1.0f;
        m_renderer.DrawOrbitalRing3D(orbWorldX, 0.15f, 0.0f, 1.45f * orbWorldScale, 0.08f, 0.55f, m_timeSec * 0.9f, 0.2f,
                                     WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 200.0f)),
                                     WithAlpha(g_colPanelEdge, 0u));
        m_renderer.DrawOrbitalRing3D(orbWorldX, 0.15f, 0.0f, 1.15f * orbWorldScale, 0.06f, -0.7f, -m_timeSec * 1.1f, 0.4f,
                                     WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 170.0f)),
                                     WithAlpha(g_colBgBot, 0u));
        m_renderer.DrawXboxCenterX3D(orbWorldX, 0.15f, 0.0f, 0.82f * orbWorldScale, m_timeSec * 0.75f,
                                     WithAlpha(g_colTextLight, static_cast<DWORD>(alpha * 230.0f)));

        m_renderer.SetOrtho2D();
        const int hubCount = HubItemCount();

        float menuLeft  = safeL + safeW * (is4x3 ? 0.42f : 0.44f);
        float menuW     = safeL + safeW - menuLeft;
        float barH      = safeH * (m_advancedMode ? 0.079f : 0.094f);
        float barGap    = safeH * (m_advancedMode ? 0.019f : 0.024f);
        float barsTop   = safeT + safeH * (m_advancedMode ? 0.18f : 0.205f);
        float nodeGap   = menuLeft - (orbX + 70.0f * orbScale);
        float arcMidX   = menuLeft - (nodeGap * 0.36f);

        m_renderer.SetBlendAlpha();
        float titleScale = ClampF(3.3f * u, 1.6f, 4.8f);
        float subScale   = ClampF(1.65f * u, 0.95f, 2.5f);
        m_renderer.DrawTextTruncated(menuLeft - slideX * 0.4f, safeT + 6.0f * u, menuW, titleScale,
                                     WithAlpha(g_colLimeTop, aByte), "ANYLINK 360 MANAGER");
        m_renderer.DrawTextTruncated(menuLeft - slideX * 0.4f, safeT + 6.0f * u + titleScale * 10.5f, menuW, subScale,
                                     WithAlpha(g_colTextDim, aByte), MText(MT_HUB_SUBTITLE));

        for (int i = 0; i < hubCount; ++i) {
            float sel = EaseOutCubic(m_hubBarLerp[i]);
            float curveOffset = (i >= 1 && i <= 4) ? (22.0f * u) : 0.0f;
            float nx = arcMidX + curveOffset + slideX * 0.35f;
            float by = barsTop + static_cast<float>(i) * (barH + barGap);
            float ny = by + barH * 0.5f;
            float bx = menuLeft + sel * (14.0f * u) - slideX;
            float bw = menuW - sel * (14.0f * u);

            DWORD filCol = LerpColorARGB(WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 110.0f)),
                                         WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 240.0f)), sel);
            m_renderer.DrawLine2D(orbX + 58.0f * orbScale, orbY, nx, ny, filCol, filCol);
            m_renderer.DrawLine2D(nx, ny, bx, ny, filCol, filCol);

            m_renderer.SetBlendAdditive();
            m_renderer.DrawCircleGlow(nx, ny, (19.0f + sel * 12.0f) * u, filCol);
            m_renderer.SetBlendAlpha();
            D3DCOLOR nodeCore = LerpColorARGB(WithAlpha(g_colPanelEdge, aByte), WithAlpha(g_colLimeTop, aByte), sel);
            m_renderer.DrawCircleSolid(nx, ny, (8.0f + sel * 2.5f) * u, nodeCore, WithAlpha(g_colPanelBot, aByte), 16);

            DWORD topC = LerpColorARGB(g_colPanelTop, g_colLimeTop, sel);
            DWORD botC = LerpColorARGB(g_colPanelBot, g_colLimeBot, sel);
            DWORD brdC = LerpColorARGB(g_colPanelEdge, WithAlpha(g_colTextLight, 255u), sel);
            DWORD txtC = LerpColorARGB(g_colTextLight, g_colTextDark, sel);
            topC = (topC & 0x00FFFFFFu) | (static_cast<DWORD>((topC >> 24) * alpha) << 24);
            botC = (botC & 0x00FFFFFFu) | (static_cast<DWORD>((botC >> 24) * alpha) << 24);
            brdC = (brdC & 0x00FFFFFFu) | (static_cast<DWORD>((brdC >> 24) * alpha) << 24);
            txtC = (txtC & 0x00FFFFFFu) | (aByte << 24);

            m_renderer.DrawBeveledPanel(bx, by, bw, barH, 16.0f * u, 16.0f * u, topC, botC, brdC, g_colPanelSheen);
            float labelScale = ClampF(2.55f * u, 1.25f, 3.6f);
            m_renderer.DrawTextTruncated(bx + 26.0f * u, by + (barH - labelScale * 8.0f) * 0.5f,
                                         bw - 40.0f * u, labelScale, txtC, MText(HubTitleAt(i)), TEXT_ALIGN_LEFT, sel < 0.5f);
        }

        // Indicador destacado VERDE / ROJO de estado del plugin AnyLink360.xex sobre la barra inferior
        float footerY = safeT + safeH - 46.0f * u;
        float capW    = safeW * (is4x3 ? 0.56f : 0.62f);
        float capH    = 44.0f * u;

        float badgeH  = 30.0f * u;
        float badgeW  = safeW * (is4x3 ? 0.39f : 0.40f);
        float badgeY  = footerY - badgeH - 8.0f * u;
        DWORD plugTop = m_attached ? D3DCOLOR_ARGB(aByte, 18, 120, 34)  : D3DCOLOR_ARGB(aByte, 168, 22, 22);
        DWORD plugBot = m_attached ? D3DCOLOR_ARGB(aByte, 9, 64, 18)    : D3DCOLOR_ARGB(aByte, 88, 10, 10);
        DWORD plugBrd = m_attached ? D3DCOLOR_ARGB(aByte, 85, 255, 95)  : D3DCOLOR_ARGB(aByte, 255, 75, 65);
        DWORD plugDot = m_attached ? D3DCOLOR_ARGB(aByte, 95, 255, 100) : D3DCOLOR_ARGB(aByte, 255, 60, 50);
        DWORD plugTxt = m_attached ? D3DCOLOR_ARGB(aByte, 220, 255, 210) : D3DCOLOR_ARGB(aByte, 255, 230, 215);
        const char* plugMsg = m_attached
            ? MText(MT_PLUGIN_ACTIVE)
            : (m_pluginFileOnDisk ? MText(MT_PLUGIN_ON_DISK) : MText(MT_PLUGIN_NOT_FOUND));
        m_renderer.DrawBeveledPanel(safeL, badgeY, badgeW, badgeH, 8.0f * u, 8.0f * u,
                                    plugTop, plugBot, plugBrd, D3DCOLOR_ARGB(70, 255, 255, 255));
        m_renderer.DrawCircleSolid(safeL + 15.0f * u, badgeY + badgeH * 0.5f, 5.5f * u,
                                   plugDot, plugBot, 14);
        float badgeScale = ClampF(1.38f * u, 0.82f, 1.95f);
        m_renderer.DrawTextFit(safeL + 28.0f * u, badgeY + (badgeH - badgeScale * 8.0f) * 0.5f,
                               badgeW - 38.0f * u, badgeScale, badgeScale * 0.72f, plugTxt, plugMsg);

        // Cápsula de estado inferior dentro del safe margin + prompts sin colisión
        m_renderer.DrawBeveledPanel(safeL, footerY, capW, capH, 12.0f * u, 12.0f * u,
                                    g_colPanelTop, g_colPanelBot,
                                    m_attached ? g_colPanelEdge : plugBrd, g_colPanelSheen);
        char capBuf[128];
        if (!m_attached) {
            _snprintf(capBuf, sizeof(capBuf) - 1, "%s", plugMsg);
        } else if (!m_status.dongleConnected) {
            if (m_advancedMode) {
                _snprintf(capBuf, sizeof(capBuf) - 1, "DONGLE BT: %s | XAUDIO: %s",
                          MText(MT_OFF),
                          m_status.audioCaptureActive ? MText(MT_ACTIVE) : MText(MT_OFF));
            } else {
                _snprintf(capBuf, sizeof(capBuf) - 1, "BLUETOOTH: %s | AUDIO: %s",
                          MText(MT_OFF), MText(MT_WAITING));
            }
        } else {
            if (m_advancedMode) {
                _snprintf(capBuf, sizeof(capBuf) - 1, "DONGLE: %s (%s) | %s",
                          m_status.hciReady ? MText(MT_READY) : MText(MT_INIT),
                          m_status.adapterMac[0] ? m_status.adapterMac : "00:00:00:00:00:00",
                          (m_status.streamActive || m_status.scoConnected) ? m_status.connectedName : ConnStateToText(m_status.connState));
            } else {
                const char* btState = m_status.dongleConnected
                    ? (m_status.hciReady ? MText(MT_READY) : MText(MT_INIT))
                    : MText(MT_OFF);
                const char* audioState = (m_status.streamActive || m_status.scoConnected)
                    ? MText(MT_CONNECTED) : MText(MT_WAITING);
                _snprintf(capBuf, sizeof(capBuf) - 1, "BLUETOOTH: %s | AUDIO: %s",
                          btState, audioState);
            }
        }
        capBuf[sizeof(capBuf) - 1] = '\0';
        float capScale = ClampF(1.7f * u, 0.95f, 2.3f);
        m_renderer.DrawCircleSolid(safeL + 17.0f * u, footerY + capH * 0.5f, 6.0f * u,
                                   m_attached ? D3DCOLOR_ARGB(255, 70, 230, 70) : D3DCOLOR_ARGB(255, 235, 45, 35),
                                   m_attached ? D3DCOLOR_ARGB(255, 20, 100, 25) : D3DCOLOR_ARGB(255, 100, 15, 10), 14);
        m_renderer.DrawTextTruncated(safeL + 34.0f * u, footerY + (capH - capScale * 8.0f) * 0.5f,
                                     capW - 50.0f * u, capScale,
                                     m_attached ? WithAlpha(g_colTextLight, aByte) : D3DCOLOR_ARGB(aByte, 255, 200, 120),
                                     capBuf);

        float promptY = footerY + capH * 0.5f;
        float promptRight = safeL + safeW;
        DrawPromptRight(promptRight, promptY, 'B', D3DCOLOR_ARGB(255, 215, 52, 42), MText(MT_EXIT), u);
        DrawPromptRight(promptRight, promptY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_SELECT), u);
    }

    void RenderSubmenuLayer(float alpha) {
        if (alpha <= 0.02f) return;
        DWORD aByte = static_cast<DWORD>(alpha * 255.0f);
        AppScreen activeSub = (m_screen != SCREEN_HUB) ? m_screen : m_lastSubScreen;

        const float W = static_cast<float>(m_renderer.GetWidth());
        const float H = static_cast<float>(m_renderer.GetHeight());
        const float safeL = m_renderer.GetSafeMarginX();
        const float safeT = m_renderer.GetSafeMarginY();
        const float safeW = W - 2.0f * safeL;
        const float safeH = H - 2.0f * safeT;
        const float u     = m_renderer.GetUiScale();
        const bool  is4x3 = m_renderer.Is4x3();

        // Dos columnas adaptables reales: en 4:3 columna izquierda 28% / derecha 69.5%; en 16:9 33% / 64.5%
        float leftFrac = is4x3 ? 0.28f : 0.33f;
        float gapW     = safeW * 0.025f;
        float leftColW = safeW * leftFrac;
        float rightColW = safeW - leftColW - gapW;
        float leftCenterX = safeL + leftColW * 0.5f;

        float contentH = safeH - 54.0f * u;
        float px = safeL + leftColW + gapW + (1.0f - alpha) * (95.0f * u);
        float py = safeT;
        float pw = rightColW;
        float ph = contentH;

        // Icono 3D animado centrado exactamente en la columna izquierda
        m_renderer.SetPerspective3D(0.75f, m_renderer.GetAspect(), 0.1f, 30.0f, 0.0f, 0.0f, -6.5f, 0.0f, 0.0f, 0.0f);
        m_renderer.SetBlendAdditive();
        float lx = ScreenXToWorldX(leftCenterX, 0.75f, 6.5f);
        float ly = 0.55f;
        float iconScale = is4x3 ? 0.74f : 0.96f;
        m_renderer.DrawOrbitalRing3D(lx, ly, 0.0f, 1.30f * iconScale, 0.07f, 0.7f, m_timeSec * 0.85f, 0.1f,
                                     WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 190.0f)),
                                     WithAlpha(g_colPanelEdge, 0u));
        m_renderer.DrawOrbitalRing3D(lx, ly, 0.0f, 1.00f * iconScale, 0.055f, -0.6f, -m_timeSec * 1.15f, -0.3f,
                                     WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 165.0f)),
                                     WithAlpha(g_colBgBot, 0u));

        if (activeSub == SCREEN_BLUETOOTH) {
            m_renderer.DrawBluetoothIcon3D(lx, ly, 0.0f, 0.70f * iconScale, m_timeSec * 0.9f, fmodf(m_timeSec * 0.8f, 1.0f),
                                           m_status.isScanning != 0);
        } else if (activeSub == SCREEN_AUDIO || activeSub == SCREEN_USB_AUDIO) {
            m_renderer.DrawAudioVisualizerIcon3D(lx, ly, 0.0f, 0.72f * iconScale, m_timeSec * 0.8f, m_vuLeftSmooth, m_vuRightSmooth);
        } else if (activeSub == SCREEN_CONTROLS || activeSub == SCREEN_REMAP || activeSub == SCREEN_TESTER || activeSub == SCREEN_KBM || activeSub == SCREEN_ANALOG || activeSub == SCREEN_LAYOUTS || activeSub == SCREEN_EXCEPTIONS) {
            m_renderer.DrawXboxCenterX3D(lx, ly, 0.0f, 0.72f * iconScale, m_timeSec * 0.75f,
                                         WithAlpha(g_colTextLight, static_cast<DWORD>(alpha * 235.0f)));
        } else if (activeSub == SCREEN_DIAG) {
            m_renderer.DrawDiagCubeIcon3D(lx, ly, 0.0f, 0.65f * iconScale, m_timeSec * 0.55f, m_timeSec * 0.85f);
        } else {
            m_renderer.DrawSettingsGearIcon3D(lx, ly, 0.0f, 0.72f * iconScale, m_timeSec * 0.7f, sinf(m_timeSec * 0.6f) * 0.45f);
        }

        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAlpha();

        // Cápsula inferior izquierda en la columna izquierda con indicador VERDE/ROJO del plugin
        float capY = py + ph - 122.0f * u;
        float capH = 122.0f * u;
        DWORD capEdge = m_attached ? D3DCOLOR_ARGB(235, 75, 225, 85) : D3DCOLOR_ARGB(245, 255, 70, 60);
        DWORD capTopC = m_attached ? g_colPanelTop : D3DCOLOR_ARGB(225, 90, 14, 14);
        DWORD capBotC = m_attached ? g_colPanelBot : D3DCOLOR_ARGB(235, 45, 6, 6);
        m_renderer.DrawBeveledPanel(safeL, capY, leftColW, capH, 14.0f * u, 14.0f * u,
                                    capTopC, capBotC, capEdge, g_colPanelSheen);
        char line1[64], line2[64], line3[64];
        if (!m_attached) {
            _snprintf(line1, 63, "%s", m_pluginFileOnDisk ? MText(MT_PLUGIN_ON_DISK) : MText(MT_PLUGIN_NOT_FOUND));
            _snprintf(line2, 63, "%s", MText(MT_PLUGIN_MISSING_HINT));
            _snprintf(line3, 63, "AnyLink360.xex");
        } else {
            _snprintf(line1, 63, "PLUGIN: %s", MText(MT_ACTIVE));
            _snprintf(line2, 63, "%s: %s",
                      m_advancedMode ? "DONGLE" : "BLUETOOTH",
                      m_status.dongleConnected ? (m_status.hciReady ? MText(MT_READY) : MText(MT_INIT)) : MText(MT_OFF));
            _snprintf(line3, 63, "%s | VOL %u%%",
                      m_advancedMode ? ((m_localProfileMode == 1) ? "HFP+MIC" : "A2DP")
                                     : ((m_localProfileMode == 1) ? "CHAT" : "MUSICA"),
                      static_cast<unsigned>(m_localVolPercent));
        }
        line1[63] = line2[63] = line3[63] = '\0';
        m_renderer.DrawCircleSolid(safeL + 16.0f * u, capY + 24.0f * u, 5.5f * u,
                                   m_attached ? D3DCOLOR_ARGB(255, 80, 245, 90) : D3DCOLOR_ARGB(255, 255, 60, 50),
                                   capBotC, 12);
        float capTextScale = ClampF(1.55f * u, 0.85f, 2.1f);
        float capMaxW = leftColW - 38.0f * u;
        m_renderer.DrawTextFit(safeL + 28.0f * u, capY + 18.0f * u, capMaxW, capTextScale, capTextScale * 0.72f,
                               m_attached ? D3DCOLOR_ARGB(255, 130, 255, 120) : D3DCOLOR_ARGB(255, 255, 140, 120), line1);
        m_renderer.DrawTextTruncated(safeL + 12.0f * u, capY + 48.0f * u, leftColW - 24.0f * u, capTextScale * 0.92f, g_colTextLight, line2);
        m_renderer.DrawTextTruncated(safeL + 12.0f * u, capY + 78.0f * u, leftColW - 24.0f * u, capTextScale * 0.92f, g_colTextDim, line3);

        // Panel derecho estilo SETTINGS Xbox Clásica
        m_renderer.DrawBeveledPanel(px, py, pw, ph, 22.0f * u, 22.0f * u,
                                    g_colPanelTop, g_colPanelBot, g_colPanelEdge, g_colPanelSheen);

        const char* title = MText(MT_HUB_BT);
        if (activeSub == SCREEN_AUDIO)          title = MText(MT_HUB_AUDIO_BT);
        else if (activeSub == SCREEN_USB_AUDIO) title = MText(MT_HUB_AUDIO_USB);
        else if (activeSub == SCREEN_CONTROLS)  title = MText(MT_HUB_CONTROLS);
        else if (activeSub == SCREEN_REMAP)     title = MText(MT_REMAP_TITLE);
        else if (activeSub == SCREEN_TESTER)    title = MText(MT_TESTER_TITLE);
        else if (activeSub == SCREEN_KBM)       title = MText(MT_KBM_TITLE);
        else if (activeSub == SCREEN_ANALOG)    title = MText(MT_ANALOG_TITLE);
        else if (activeSub == SCREEN_LAYOUTS)   title = MText(MT_LAYOUTS_TITLE);
        else if (activeSub == SCREEN_EXCEPTIONS) title = "EMULACION POR TITULO";
        else if (activeSub == SCREEN_DIAG)      title = MText(MT_HUB_DIAG);
        else if (activeSub == SCREEN_CONFIG)    title = MText(MT_HUB_CONFIG);

        float hdrScale = ClampF(2.75f * u, 1.45f, 3.8f);
        float hdrY = py + 18.0f * u;
        float divY = py + 54.0f * u;
        m_renderer.DrawTextFit(px + 28.0f * u, hdrY, pw - 90.0f * u,
                               hdrScale, ClampF(1.35f * u, 0.90f, 1.80f),
                               g_colLimeTop, title, TEXT_ALIGN_LEFT);
        m_renderer.DrawLine2D(px + 20.0f * u, divY, px + pw - 85.0f * u, divY, g_colPanelEdge, g_colPanelEdge);
        m_renderer.DrawLine2D(px + pw - 85.0f * u, divY, px + pw - 52.0f * u, divY - 14.0f * u, g_colPanelEdge, g_colPanelEdge);
        m_renderer.DrawLine2D(px + pw - 52.0f * u, divY - 14.0f * u, px + pw - 18.0f * u, divY - 14.0f * u, g_colPanelEdge, g_colPanelEdge);

        if (!m_attached && activeSub != SCREEN_TESTER) {
            float msgScale = ClampF(1.75f * u, 0.95f, 2.3f);
            float msgMaxW = pw - 56.0f * u;
            m_renderer.DrawBeveledPanel(px + 24.0f * u, py + 95.0f * u, pw - 48.0f * u, 128.0f * u,
                                        10.0f * u, 10.0f * u, D3DCOLOR_ARGB(230, 145, 20, 20), D3DCOLOR_ARGB(240, 72, 8, 8),
                                        D3DCOLOR_ARGB(255, 255, 75, 65), D3DCOLOR_ARGB(50, 255, 180, 180));
            m_renderer.DrawTextFit(px + 40.0f * u, py + 112.0f * u, msgMaxW - 32.0f * u, msgScale, msgScale * 0.72f,
                                   D3DCOLOR_ARGB(aByte, 255, 225, 180),
                                   m_pluginFileOnDisk ? MText(MT_PLUGIN_ON_DISK) : MText(MT_PLUGIN_NOT_FOUND));
            m_renderer.DrawTextFit(px + 40.0f * u, py + 148.0f * u, msgMaxW - 32.0f * u, msgScale * 0.88f, msgScale * 0.65f,
                                   g_colTextLight, MText(MT_PLUGIN_MISSING_HINT));
            m_renderer.DrawTextFit(px + 40.0f * u, py + 182.0f * u, msgMaxW - 32.0f * u, msgScale * 0.85f, msgScale * 0.65f,
                                   D3DCOLOR_ARGB(255, 255, 200, 160), MText(MT_PLUGIN_RETRY_HINT));
        } else if (activeSub == SCREEN_BLUETOOTH) {
            RenderSubBluetooth(px, py, pw, ph);
        } else if (activeSub == SCREEN_AUDIO) {
            RenderSubAudio(px, py, pw, ph);
        } else if (activeSub == SCREEN_USB_AUDIO) {
            RenderSubUsbAudio(px, py, pw, ph);
        } else if (activeSub == SCREEN_CONTROLS) {
            RenderSubControls(px, py, pw, ph);
        } else if (activeSub == SCREEN_REMAP) {
            RenderSubRemap(px, py, pw, ph);
        } else if (activeSub == SCREEN_TESTER) {
            RenderSubTester(px, py, pw, ph);
        } else if (activeSub == SCREEN_KBM) {
            RenderSubKbm(px, py, pw, ph);
        } else if (activeSub == SCREEN_ANALOG) {
            RenderSubAnalog(px, py, pw, ph);
        } else if (activeSub == SCREEN_LAYOUTS) {
            RenderSubLayouts(px, py, pw, ph);
        } else if (activeSub == SCREEN_EXCEPTIONS) {
            RenderSubExceptions(px, py, pw, ph);
        } else if (activeSub == SCREEN_DIAG) {
            RenderSubDiag(px, py, pw, ph);
        } else {
            RenderSubConfig(px, py, pw, ph);
        }

        // Botones contextuales en el borde inferior seguro, alineados a la derecha
        float footerY = safeT + safeH - 18.0f * u;
        if (activeSub != SCREEN_TESTER) {
            m_renderer.DrawButtonPrompt(safeL + 16.0f * u, footerY, 'B', D3DCOLOR_ARGB(255, 215, 52, 42), MText(MT_PROMPT_BACK), u);
        }
        float promptRight = safeL + safeW;
        if (activeSub == SCREEN_BLUETOOTH && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CONNECT), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_DISCONNECT), u);
            DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), MText(MT_PROMPT_FORGET), u);
        } else if (activeSub == SCREEN_DIAG && m_attached) {
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_DIAG_REFRESH), u);
        } else if (activeSub == SCREEN_CONTROLS && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_DISC_PADS), u);
            if (m_advancedMode) {
                DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), MText(MT_PROMPT_FORGET), u);
            }
        } else if (activeSub == SCREEN_REMAP && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CAPTURE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_RESET), u);
        } else if (activeSub == SCREEN_KBM && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_RESET), u);
        } else if (activeSub == SCREEN_LAYOUTS) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
        } else if (activeSub == SCREEN_EXCEPTIONS && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), "EXCLUIR / INCLUIR", u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), "QUITAR", u);
            DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), "REFRESCAR", u);
        } else if (activeSub != SCREEN_TESTER && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_SELECT), u);
        }
    }

    // Fila con reparto dinamico: el badge derecho se mide y el texto izquierdo
    // recibe el resto. Usa DrawTextFit para reducir escala antes que recortar.
    void DrawMenuRow(float x, float y, float width, float height, const char* leftText, const char* rightBadge, bool selected, float animT = 1.0f) {
        const float u = m_renderer.GetUiScale();
        const float e = ClampF(animT, 0.0f, 1.0f);
        if (selected) {
            const float inset = (1.0f - e) * 10.0f * u;
            // Pulso muy sutil del borde para que la seleccion se sienta viva.
            const DWORD pulseA = static_cast<DWORD>(ClampF(222.0f + 28.0f * sinf(m_timeSec * 3.2f), 200.0f, 255.0f));
            m_renderer.DrawBeveledPanel(x + inset, y, width - inset, height, 8.0f * u, 8.0f * u, g_colLimeTop, g_colLimeBot,
                                        D3DCOLOR_ARGB(pulseA, 235, 255, 165), D3DCOLOR_ARGB(80, 255, 255, 220));
        }

        const float pad = (14.0f * u < 8.0f) ? 8.0f : (14.0f * u);
        const float gapPx = (18.0f * u < 16.0f) ? 16.0f : (18.0f * u);
        const float usableW = width - 2.0f * pad;

        const float leftScale  = ClampF(1.75f * u, 0.92f, 2.4f);
        const float rightScale = ClampF(1.60f * u, 0.88f, 2.2f);

        // Medir el badge derecho y reservar solo lo que necesita (max 52%).
        float rightMaxW = 0.0f;
        if (rightBadge && rightBadge[0] != '\0') {
            rightMaxW = m_renderer.MeasureTextWidth(rightBadge, rightScale);
            const float capRight = usableW * 0.52f;
            if (rightMaxW > capRight) rightMaxW = capRight;
        }
        float leftMaxW = usableW - rightMaxW - ((rightMaxW > 0.0f) ? gapPx : 0.0f);
        if (leftMaxW < usableW * 0.30f) leftMaxW = usableW * 0.30f;

        const D3DCOLOR tc = selected ? g_colTextDark : g_colTextLight;
        const D3DCOLOR rc = selected ? g_colTextDark : g_colLimeTop;
        const float textOff = (1.0f - e) * 4.0f * u;

        m_renderer.DrawTextFit(
            x + pad + textOff,
            y + (height - leftScale * 8.0f) * 0.5f,
            leftMaxW, leftScale, leftScale * 0.72f, tc, leftText, TEXT_ALIGN_LEFT, !selected
        );
        if (rightBadge && rightBadge[0] != '\0') {
            m_renderer.DrawTextFit(
                x + width - pad,
                y + (height - rightScale * 8.0f) * 0.5f,
                rightMaxW, rightScale, rightScale * 0.80f, rc, rightBadge, TEXT_ALIGN_RIGHT, !selected
            );
        }

        if (selected) {
            // Indicador izquierdo que crece con la animacion.
            const float indH = height * 0.62f * e;
            m_renderer.DrawRectSolid(x + 3.0f * u, y + (height - indH) * 0.5f, 3.0f * u, indH,
                                     D3DCOLOR_ARGB(200, 20, 70, 12));
        } else {
            const DWORD sepCol = WithAlpha(g_colPanelEdge, 80u);
            m_renderer.DrawLine2D(x + 8.0f * u, y + height, x + width - 46.0f * u, y + height, sepCol, sepCol);
            m_renderer.DrawLine2D(x + width - 46.0f * u, y + height, x + width - 30.0f * u, y + height - 6.0f * u, sepCol, sepCol);
        }
    }

    void RenderSubBluetooth(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        char infoLine[96];
        _snprintf(infoLine, sizeof(infoLine) - 1, MText(MT_ADAPTER_FORMAT),
                  m_status.adapterMac[0] ? m_status.adapterMac : "N/A",
                  m_status.hciVersionStr[0] ? m_status.hciVersionStr : "-",
                  static_cast<unsigned>(m_status.vendorId),
                  static_cast<unsigned>(m_status.productId));
        infoLine[sizeof(infoLine) - 1] = '\0';
        float infoScale = ClampF(1.45f * u, 0.85f, 2.0f);
        m_renderer.DrawTextTruncated(px + 22.0f * u, py + 64.0f * u, pw - 44.0f * u, infoScale, g_colTextDim, infoLine);

        const int total = GetBtRowCount();
        const int visible = 6;
        float areaTop = py + 94.0f * u;
        float areaH   = ph - 110.0f * u;
        float rowStep = areaH / static_cast<float>(visible);
        float rowH    = rowStep * 0.86f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        for (int v = 0; v < visible; ++v) {
            int idx = m_btScroll + v;
            if (idx >= total) break;
            bool sel = (idx == m_btCursor);
            float rowY = areaTop + static_cast<float>(v) * rowStep;
            if (idx == 0) {
                DrawMenuRow(rowX, rowY, rowW, rowH,
                            m_status.isScanning ? MText(MT_BT_STOP_SCAN) : MText(MT_BT_SCAN),
                            m_status.isScanning ? MText(MT_BT_SCANNING) : MText(MT_PRESS_A), sel, EaseOutCubic(m_rowLerp[v]));
            } else if (idx == 1) {
                DrawMenuRow(rowX, rowY, rowW, rowH,
                            MText(MT_BT_DISCONNECT),
                            (m_status.connectedMac[0] && m_status.connState != 0) ? m_status.connectedMac : MText(MT_NONE), sel, EaseOutCubic(m_rowLerp[v]));
            } else if (idx == 2) {
                DrawMenuRow(rowX, rowY, rowW, rowH,
                            MText(MT_BT_FORGET),
                            m_status.lastTargetMac[0] ? m_status.lastTargetMac : MText(MT_NONE), sel, EaseOutCubic(m_rowLerp[v]));
            } else {
                const AnyLinkIpcDevice& dev = m_status.devices[idx - 3];
                char left[76], right[24];
                const char* tag = "";
                if (dev.deviceKind == 2) tag = MText(MT_TAG_PAD);
                else if (dev.deviceKind == 3) tag = MText(MT_TAG_KEYBOARD);
                else if (dev.deviceKind == 4) tag = MText(MT_TAG_MOUSE);
                else if (dev.isAudioDevice) tag = MText(MT_TAG_AUDIO);
                // El estado va como prefijo en el texto izquierdo para no recortar la MAC.
                _snprintf(left, sizeof(left) - 1, "%s%s%s",
                          dev.isConnected ? "* " : (dev.isSaved ? "+ " : ""),
                          tag, dev.name);
                left[sizeof(left) - 1] = '\0';
                _snprintf(right, sizeof(right) - 1, "%s", dev.macStr);
                right[sizeof(right) - 1] = '\0';
                DrawMenuRow(rowX, rowY, rowW, rowH, left, right, sel, EaseOutCubic(m_rowLerp[v]));
            }
        }

        float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_btScroll > 0) {
            m_renderer.DrawText(px + pw - 22.0f * u, areaTop - 16.0f * u, arrowScale, g_colLimeTop, "^");
        }
        if (m_btScroll + visible < total) {
            m_renderer.DrawText(px + pw - 22.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");
        }
    }

    void DrawVuMeterBar(float x, float y, float w, float h, const char* label, float level, float peakHold, D3DCOLOR tintCol) {
        const float u = m_renderer.GetUiScale();
        float lblScale = ClampF(1.55f * u, 0.90f, 2.1f);
        // Ancho real de la etiqueta (antes 42*u fijo recortaba "OUT L"/"OUT R"/"MIC*").
        float lblW = m_renderer.MeasureTextWidth(label, lblScale) + 4.0f * u;
        if (lblW < 18.0f * u) lblW = 18.0f * u;
        m_renderer.DrawText(x, y + (h - lblScale * 8.0f) * 0.5f, lblScale, tintCol, label);

        float bx = x + lblW;
        float bw = w - lblW;
        m_renderer.DrawRectSolid(bx, y, bw, h, D3DCOLOR_ARGB(200, 4, 18, 6));

        const int segs = 24;
        float gap = (2.5f * u < 1.5f) ? 1.5f : (2.5f * u);
        float segW = (bw - static_cast<float>(segs - 1) * gap) / static_cast<float>(segs);
        for (int s = 0; s < segs; ++s) {
            float frac = static_cast<float>(s + 1) / static_cast<float>(segs);
            bool lit = (level >= frac - 0.02f);
            bool isPeak = (fabsf(peakHold - frac) < (1.0f / static_cast<float>(segs)));
            DWORD col = D3DCOLOR_ARGB(90, 16, 48, 20);
            if (lit || isPeak) {
                if (frac > 0.84f)      col = D3DCOLOR_ARGB(255, 235, 65, 45);
                else if (frac > 0.62f) col = tintCol;
                else                   col = D3DCOLOR_ARGB(255, 58, 215, 78);
            }
            m_renderer.DrawRectSolid(bx + static_cast<float>(s) * (segW + gap), y + 2.0f, segW, h - 4.0f, col);
        }
    }

    void RenderSubAudio(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float innerX = px + 22.0f * u;
        float innerW = pw - 44.0f * u;
        float lblScale = ClampF(1.45f * u, 0.85f, 2.0f);
        float vuH = ClampF(18.0f * u, 11.0f, 24.0f);

        m_renderer.DrawTextTruncated(innerX, py + 62.0f * u, innerW, lblScale, g_colTextDim,
                                     MText(MT_AUDIO_HDR));
        DrawVuMeterBar(innerX, py + 84.0f * u,  innerW, vuH, "OUT L", m_vuLeftSmooth,  m_vuLeftPeak,  g_colLimeTop);
        DrawVuMeterBar(innerX, py + 106.0f * u, innerW, vuH, "OUT R", m_vuRightSmooth, m_vuRightPeak, g_colLimeTop);

        const char* micTag = m_usbStatus.micReady ? "MIC USB"
                           : (m_status.scoConnected ? "MIC BT" : "MIC TEST");
        DrawVuMeterBar(innerX, py + 132.0f * u, innerW, vuH, micTag, m_vuMicSmooth, m_vuMicPeak,
                       D3DCOLOR_ARGB(255, 95, 235, 255));

        char volTxt[32];
        _snprintf(volTxt, 31, "< %u%% >", static_cast<unsigned>(m_localVolPercent));
        volTxt[31] = '\0';

        const char* profBadge = (m_localProfileMode == 1)
            ? "< HFP/MIC >"
            : "< A2DP >";

        float rowsTop = py + 166.0f * u;
        float rowsH   = ph - 178.0f * u;
        float rowStep = rowsH / 5.0f;
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        DrawMenuRow(rowX, rowsTop + rowStep * 0.0f, rowW, rowH, MText(MT_AUDIO_VOL), volTxt, m_audioCursor == 0, EaseOutCubic(m_rowLerp[0]));
        // Barra gráfica de volumen pegada debajo de la fila 0
        float barY = rowsTop + rowH + 2.0f;
        m_renderer.DrawRectSolid(rowX + 12.0f * u, barY, rowW - 24.0f * u, 4.0f * u, D3DCOLOR_ARGB(180, 6, 28, 10));
        float fillW = ((rowW - 24.0f * u) * static_cast<float>(m_localVolPercent)) / 100.0f;
        m_renderer.DrawRectGrad(rowX + 12.0f * u, barY, fillW, 4.0f * u, g_colLimeTop, g_colLimeBot);

        DrawMenuRow(rowX, rowsTop + rowStep * 1.0f, rowW, rowH,
                    MText(MT_AUDIO_MUTE), m_localMuted ? MText(MT_ENABLED) : MText(MT_DISABLED), m_audioCursor == 1, EaseOutCubic(m_rowLerp[1]));
        DrawMenuRow(rowX, rowsTop + rowStep * 2.0f, rowW, rowH,
                    MText(MT_AUDIO_PROFILE), profBadge, m_audioCursor == 2, EaseOutCubic(m_rowLerp[2]));
        DrawMenuRow(rowX, rowsTop + rowStep * 3.0f, rowW, rowH,
                    "MIC MONITOR", m_localMicMonitor ? MText(MT_ON) : MText(MT_OFF),
                    m_audioCursor == 3, EaseOutCubic(m_rowLerp[3]));
        DrawMenuRow(rowX, rowsTop + rowStep * 4.0f, rowW, rowH,
                    MText(MT_AUDIO_TONE), m_localToneActive ? MText(MT_ACTIVE) : MText(MT_OFF), m_audioCursor == 4, EaseOutCubic(m_rowLerp[4]));
    }

    void RenderSubUsbAudio(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float innerX = px + 22.0f * u;
        float innerW = pw - 44.0f * u;
        float lblScale = ClampF(1.45f * u, 0.85f, 2.0f);

        char devLine[96];
        if (!m_usbStatus.enabled) {
            _snprintf(devLine, sizeof(devLine) - 1, MText(MT_USB_AUDIO_DISABLED));
        } else if (m_usbStatus.attached && m_usbStatus.ready) {
            _snprintf(devLine, sizeof(devLine) - 1, "%04X:%04X  %u HZ  %u CH  %u-BIT",
                      static_cast<unsigned>(m_usbStatus.vendorId),
                      static_cast<unsigned>(m_usbStatus.productId),
                      static_cast<unsigned>(m_usbStatus.sampleRate),
                      static_cast<unsigned>(m_usbStatus.channels),
                      static_cast<unsigned>(m_usbStatus.bitDepth));
        } else if (m_usbStatus.attached) {
            _snprintf(devLine, sizeof(devLine) - 1, MText(MT_DEV_INIT_FORMAT),
                      static_cast<unsigned>(m_usbStatus.vendorId),
                      static_cast<unsigned>(m_usbStatus.productId));
        } else {
            _snprintf(devLine, sizeof(devLine) - 1, MText(MT_DEV_NOT_DETECTED));
        }
        devLine[sizeof(devLine) - 1] = '\0';
        m_renderer.DrawTextFit(innerX, py + 62.0f * u, innerW, lblScale, lblScale * 0.78f, g_colTextDim, devLine);

        char volTxt[32];
        _snprintf(volTxt, 31, "< %u%% >", static_cast<unsigned>(m_localUsbVolPercent));
        volTxt[31] = '\0';

        static const char* kModeTxt[4] = { MText(MT_ROUTE_AUTO_USB_BT), MText(MT_ROUTE_BT_ONLY), MText(MT_ROUTE_USB_ONLY), "OFF" };
        static const char* kChTxt[6] = { "AUTO", "STEREO", "3.1", "4.1", "5.1", "7.1" };
        int mode = (m_localOutputMode >= 0 && m_localOutputMode < 4) ? m_localOutputMode : 0;
        int chMode = (m_localChannelMode >= 0 && m_localChannelMode < 6) ? m_localChannelMode : 0;

        float rowsTop = py + 92.0f * u;
        float rowsH   = ph - 108.0f * u;
        float rowStep = rowsH / 7.0f;
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        DrawMenuRow(rowX, rowsTop + rowStep * 0.0f, rowW, rowH,
                    MText(MT_USB_DEVICE), m_usbStatus.enabled ? (m_usbStatus.ready ? MText(MT_READY) : (m_usbStatus.attached ? MText(MT_INIT) : MText(MT_OFF))) : MText(MT_OFF),
                    m_usbAudioCursor == 0, EaseOutCubic(m_rowLerp[0]));
        DrawMenuRow(rowX, rowsTop + rowStep * 1.0f, rowW, rowH,
                    MText(MT_USB_CHANNELS), kChTxt[chMode], m_usbAudioCursor == 1, EaseOutCubic(m_rowLerp[1]));
        DrawMenuRow(rowX, rowsTop + rowStep * 2.0f, rowW, rowH,
                    MText(MT_USB_VOL), volTxt, m_usbAudioCursor == 2, EaseOutCubic(m_rowLerp[2]));
        DrawMenuRow(rowX, rowsTop + rowStep * 3.0f, rowW, rowH,
                    MText(MT_USB_MUTE), m_localUsbMuted ? MText(MT_ENABLED) : MText(MT_DISABLED),
                    m_usbAudioCursor == 3, EaseOutCubic(m_rowLerp[3]));
        DrawMenuRow(rowX, rowsTop + rowStep * 4.0f, rowW, rowH,
                    MText(MT_USB_OUTPUT), kModeTxt[mode], m_usbAudioCursor == 4, EaseOutCubic(m_rowLerp[4]));
        DrawMenuRow(rowX, rowsTop + rowStep * 5.0f, rowW, rowH,
                    MText(MT_USB_TEST), MText(MT_PRESS_A), m_usbAudioCursor == 5, EaseOutCubic(m_rowLerp[5]));
        DrawMenuRow(rowX, rowsTop + rowStep * 6.0f, rowW, rowH,
                    MText(MT_AUDIO_SAVE), MText(MT_PRESS_A), m_usbAudioCursor == 6, EaseOutCubic(m_rowLerp[6]));
    }

    void RenderSubDiag(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        char m1[112], m2[112], m3[112];
        _snprintf(m1, sizeof(m1) - 1, "XAUDIO: %s | FRAMES:%u DROP:%u | MIC:%u (%s)",
                  m_status.audioCaptureActive ? "ON" : "OFF",
                  static_cast<unsigned>(m_status.audioCapturedFrames),
                  static_cast<unsigned>(m_status.audioDroppedFrames),
                  static_cast<unsigned>(m_status.micLevel),
                  m_status.scoConnected ? "SCO" : (m_status.hfpActive ? "HFP" : "OFF"));
        _snprintf(m2, sizeof(m2) - 1, "A2DP TX:%u ERR:%u | %uHZ BP:%u | CRED:%u/%u",
                  static_cast<unsigned>(m_status.a2dpPacketsSent),
                  static_cast<unsigned>(m_status.a2dpPacketsFailed),
                  static_cast<unsigned>(m_status.negotiatedSampleRate),
                  static_cast<unsigned>(m_status.negotiatedBitpool),
                  static_cast<unsigned>(m_status.aclCreditsAvailable),
                  static_cast<unsigned>(m_status.aclCreditsMax));
        _snprintf(m3, sizeof(m3) - 1, "USB:0x%08X | %s",
                  static_cast<unsigned>(m_status.lastUsbStatus),
                  m_status.lastErrorText[0] ? m_status.lastErrorText : MText(MT_NO_ERRORS));
        m1[111] = m2[111] = m3[111] = '\0';

        float boxX = px + 20.0f * u;
        float boxW = pw - 40.0f * u;
        float statsY = py + 64.0f * u;
        float statsH = 82.0f * u;
        m_renderer.DrawBeveledPanel(boxX, statsY, boxW, statsH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(195, 6, 30, 10), D3DCOLOR_ARGB(215, 3, 18, 6),
                                    g_colPanelEdge, g_colPanelSheen);

        float statScale = ClampF(1.42f * u, 0.85f, 1.95f);
        float statMaxW  = boxW - 24.0f * u;
        m_renderer.DrawTextTruncated(boxX + 12.0f * u, statsY + 10.0f * u, statMaxW, statScale, g_colTextLight, m1);
        m_renderer.DrawTextTruncated(boxX + 12.0f * u, statsY + 34.0f * u, statMaxW, statScale, g_colLimeTop,   m2);
        m_renderer.DrawTextTruncated(boxX + 12.0f * u, statsY + 58.0f * u, statMaxW, statScale,
                                     (m_status.lastUsbStatus != 0u) ? D3DCOLOR_ARGB(255, 255, 190, 85) : g_colTextDim, m3);

        float lblY = statsY + statsH + 10.0f * u;
        m_renderer.DrawTextTruncated(boxX + 4.0f * u, lblY, boxW, ClampF(1.50f * u, 0.88f, 2.0f),
                                     g_colLimeTop, MText(MT_DIAG_LOG_HDR));

        float logBoxY = lblY + 22.0f * u;
        float logBoxH = (py + ph - 14.0f * u) - logBoxY;
        m_renderer.DrawBeveledPanel(boxX, logBoxY, boxW, logBoxH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(210, 3, 14, 5), D3DCOLOR_ARGB(230, 2, 10, 3),
                                    g_colPanelEdge, D3DCOLOR_ARGB(20, 120, 255, 120));

        float logInnerW = boxW - 24.0f * u;
        float logScale  = ClampF(1.30f * u, 0.85f, 1.85f);
        float lineStep  = (logBoxH - 18.0f * u) / 9.0f;
        float ly        = logBoxY + 10.0f * u;

        if (m_logLineCount <= 0) {
            m_renderer.DrawTextTruncated(boxX + 12.0f * u, ly, logInnerW, logScale, g_colTextDim,
                                         MText(MT_LOG_NOT_FOUND));
        } else {
            for (int i = 0; i < 9; ++i) {
                int idx = m_diagScroll + i;
                if (idx >= m_logLineCount) break;
                m_renderer.DrawTextTruncated(boxX + 12.0f * u, ly, logInnerW, logScale, g_colTextLight, m_logLines[idx]);
                ly += lineStep;
            }
        }
    }

    void RenderSubConfig(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const int cfgCount = CfgItemCount();
        const int rowCount = (cfgCount > 8) ? cfgCount : 8;
        float rowsTop = py + 72.0f * u;
        float rowsH   = ph - 90.0f * u;
        float rowStep = rowsH / static_cast<float>(rowCount);
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        const char* themeNames[5] = {
            MText(MT_THEME_GREEN),
            MText(MT_THEME_BLUE),
            MText(MT_THEME_RED),
            MText(MT_THEME_ORANGE),
            MText(MT_THEME_PURPLE)
        };
        char langTxt[32];
        _snprintf(langTxt, sizeof(langTxt) - 1, "%s (%s)", MLangName(m_lang), MLangCode(m_lang));
        langTxt[sizeof(langTxt) - 1] = '\0';

        const bool confirmPending = (m_factoryConfirmTick != 0u) && ((GetTickCount() - m_factoryConfirmTick) < 4000u);
        const char* advancedTxt = m_advancedMode ? MText(MT_ON) : MText(MT_OFF);

        for (int v = 0; v < cfgCount; ++v) {
            const CfgItemId item = CfgItemAt(v);
            const char* label = "";
            const char* badge = "";
            switch (item) {
                case CFG_SAVE:
                    label = MText(MT_CFG_SAVE);
                    badge = MText(MT_CFG_SAVE_HINT);
                    break;
                case CFG_RECONNECT:
                    label = MText(MT_CFG_RECONNECT);
                    badge = m_status.lastTargetMac[0] ? m_status.lastTargetMac : MText(MT_NONE);
                    break;
                case CFG_FORGET:
                    label = MText(MT_CFG_FORGET);
                    badge = m_status.lastTargetMac[0] ? "[LINK KEY]" : MText(MT_NONE);
                    break;
                case CFG_IPC:
                    label = MText(MT_CFG_IPC);
                    badge = m_attached ? "IPC v3.1 OK" : MText(MT_OFF);
                    break;
                case CFG_LANG:
                    label = MText(MT_LANGUAGE);
                    badge = langTxt;
                    break;
                case CFG_THEME:
                    label = MText(MT_THEME);
                    badge = themeNames[m_theme % 5];
                    break;
                case CFG_ADVANCED:
                    label = MText(MT_ADVANCED_MODE);
                    badge = advancedTxt;
                    break;
                case CFG_FACTORY:
                    label = MText(MT_CFG_FACTORY_RESET);
                    badge = confirmPending ? "CONFIRM [A]" : "[ALL + BT]";
                    break;
                case CFG_EXIT:
                    label = MText(MT_CFG_EXIT);
                    badge = MText(MT_PRESS_A);
                    break;
            }
            DrawMenuRow(rowX, rowsTop + rowStep * static_cast<float>(v), rowW, rowH,
                        label, badge, m_cfgCursor == v, EaseOutCubic(m_rowLerp[v]));
        }
    }
    const char* RemapNameForLayout(int t, PadDiagramLayout layout) const {
        static const char* kXbox[17] = {
            "DPAD UP", "DPAD DOWN", "DPAD LEFT", "DPAD RIGHT",
            "START", "BACK", "L3", "R3", "LB", "RB", "A", "B", "X", "Y",
            "GUIDE", "LT", "RT"
        };
        static const char* kPlay[17] = {
            "DPAD UP", "DPAD DOWN", "DPAD LEFT", "DPAD RIGHT",
            "OPTIONS", "SHARE", "L3", "R3", "L1", "R1", "CROSS", "CIRCLE",
            "SQUARE", "TRIANGLE", "PS", "L2", "R2"
        };
        static const char* kSwitch[17] = {
            "DPAD UP", "DPAD DOWN", "DPAD LEFT", "DPAD RIGHT",
            "+", "-", "L3", "R3", "L", "R", "A", "B", "X", "Y",
            "HOME", "ZL", "ZR"
        };
        static const char* kGameCube[17] = {
            "DPAD UP", "DPAD DOWN", "DPAD LEFT", "DPAD RIGHT",
            "START", "-", "L3", "R3", "L", "Z", "A", "B", "X", "Y",
            "-", "L-ANALOG", "R-ANALOG"
        };
        static const char* kWiiRemote[17] = {
            "DPAD UP", "DPAD DOWN", "DPAD LEFT", "DPAD RIGHT",
            "+", "-", "-", "-", "C (Nunchuk)", "Z (Nunchuk)",
            "A", "B", "1", "2", "HOME", "-", "-"
        };
        if (t < 0 || t >= 17) return "?";
        switch (layout) {
            case PAD_LAYOUT_PLAYSTATION:
            case PAD_LAYOUT_PLAYSTATION4:
            case PAD_LAYOUT_PLAYSTATION5:
                return kPlay[t];
            case PAD_LAYOUT_SWITCH:
            case PAD_LAYOUT_NINTENDO_CLASSIC:
                return kSwitch[t];
            case PAD_LAYOUT_GAMECUBE:
                return kGameCube[t];
            case PAD_LAYOUT_WIIMOTE:
                return kWiiRemote[t];
            default:
                return kXbox[t];
        }
    }

    const char* RemapName(int t) const {
        return RemapNameForLayout(t, LayoutFromSlot(FirstControllerSlot()));
    }

    static const char* KbmActionName(int a) {
        static const char* kNames[17] = {
            "A", "B", "X", "Y", "LB", "RB", "LT", "RT",
            "BACK", "START", "L3", "R3", "UP", "DOWN", "LEFT", "RIGHT", "GUIDE"
        };
        return (a >= 0 && a < 17) ? kNames[a] : "?";
    }

    static const char* KbmKeyName(unsigned int usage) {
        static char buf[14];
        switch (usage) {
            case 0x00: return "---";
            case 0xE0: return "LCTRL";
            case 0xE1: return "LSHIFT";
            case 0xE2: return "LALT";
            case 0xE3: return "LGUI";
            case 0xE4: return "RCTRL";
            case 0xE5: return "RSHIFT";
            case 0xE6: return "RALT";
            case 0xE7: return "RGUI";
            case 0x28: return "ENTER";
            case 0x29: return "ESC";
            case 0x2A: return "BKSP";
            case 0x2B: return "TAB";
            case 0x2C: return "SPACE";
            case 0x4F: return "RIGHT";
            case 0x50: return "LEFT";
            case 0x51: return "DOWN";
            case 0x52: return "UP";
            default: break;
        }
        if (usage >= 0x04u && usage <= 0x1Du) {
            buf[0] = static_cast<char>('A' + (usage - 0x04u));
            buf[1] = '\0';
            return buf;
        }
        if (usage >= 0x1Eu && usage <= 0x26u) {
            buf[0] = static_cast<char>('1' + (usage - 0x1Eu));
            buf[1] = '\0';
            return buf;
        }
        if (usage == 0x27u) return "0";
        if (usage >= 0x3Au && usage <= 0x45u) {
            _snprintf(buf, sizeof(buf) - 1, "F%u", usage - 0x3Au + 1u);
            buf[sizeof(buf) - 1] = '\0';
            return buf;
        }
        _snprintf(buf, sizeof(buf) - 1, "K%02X", usage);
        buf[sizeof(buf) - 1] = '\0';
        return buf;
    }

    void StartKbmWizard(bool mouse) {
        m_kbmWizard = mouse ? 2 : 1;
        m_kbmWizardStep = 0;
        m_kbmKeySeq = m_hidStatus.kbmKeySeq;
        m_kbmMouseSeq = m_hidStatus.kbmMouseSeq;
        m_kbmStepStart = GetTickCount();
        ShowToast(MText(mouse ? MT_KBM_PRESS_MOUSE : MT_KBM_PRESS_KEY));
    }

    void AdvanceKbmWizard() {
        const int total = (m_kbmWizard == 2) ? 10 : 17;
        ++m_kbmWizardStep;
        if (m_kbmWizardStep >= total) {
            m_kbmWizard = 0;
            ShowToast(MText(MT_WIZ_DONE));
            return;
        }
        m_kbmKeySeq = m_hidStatus.kbmKeySeq;
        m_kbmMouseSeq = m_hidStatus.kbmMouseSeq;
        m_kbmStepStart = GetTickCount();
    }

    void UpdateKbmWizard() {
        if (!m_kbmWizard) return;
        if (GetTickCount() - m_kbmStepStart > 8000u) {
            AdvanceKbmWizard();
            return;
        }
        if (m_kbmWizard == 1) {
            if (m_hidStatus.kbmKeySeq != m_kbmKeySeq) {
                const unsigned int key = m_hidStatus.kbmLastKey;
                if (key != 0u) {
                    m_ipc.SetKbmKey(static_cast<unsigned long>(m_kbmWizardStep), key);
                    AdvanceKbmWizard();
                } else {
                    m_kbmKeySeq = m_hidStatus.kbmKeySeq;
                }
            }
        } else {
            if (m_hidStatus.kbmMouseSeq != m_kbmMouseSeq) {
                const unsigned int btn = m_hidStatus.kbmLastMouse;
                if (btn != 0u) {
                    m_ipc.SetKbmMouse(static_cast<unsigned long>(m_kbmWizardStep), btn);
                    AdvanceKbmWizard();
                } else {
                    m_kbmMouseSeq = m_hidStatus.kbmMouseSeq;
                }
            }
        }
    }

    void RenderSubKbm(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float hintScale = ClampF(1.35f * u, 0.85f, 1.9f);

        if (m_kbmWizard) {
            const int total = (m_kbmWizard == 2) ? 10 : 17;
            char line[128];
            _snprintf(line, sizeof(line) - 1, "%s  %d/%d", MText(MT_KBM_TITLE),
                      m_kbmWizardStep + 1, total);
            line[sizeof(line) - 1] = '\0';
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 40.0f * u, pw - 44.0f * u,
                                         ClampF(1.7f * u, 1.0f, 2.3f), g_colTextDim, line);

            _snprintf(line, sizeof(line) - 1, "%s: %s", KbmActionName(m_kbmWizardStep),
                      (m_kbmWizard == 2) ? MText(MT_KBM_PRESS_MOUSE) : MText(MT_KBM_PRESS_KEY));
            line[sizeof(line) - 1] = '\0';
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 105.0f * u, pw - 44.0f * u,
                                         ClampF(2.1f * u, 1.15f, 2.9f), g_colLimeTop, line);

            const unsigned int elapsed = GetTickCount() - m_kbmStepStart;
            const unsigned int remain = (elapsed < 8000u) ? ((8000u - elapsed) + 999u) / 1000u : 0u;
            _snprintf(line, sizeof(line) - 1, MText(MT_WIZ_SECONDS), remain);
            line[sizeof(line) - 1] = '\0';
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 175.0f * u, pw - 44.0f * u,
                                         hintScale, g_colTextDim, line);
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 210.0f * u, pw - 44.0f * u,
                                         hintScale, g_colTextDim, MText(MT_WIZ_SKIP_NOW));
            return;
        }

        const int total = 8;
        const int visible = 7;
        float areaTop = py + 92.0f * u;
        float areaH   = ph - 112.0f * u;
        float rowStep = areaH / static_cast<float>(visible);
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        for (int v = 0; v < visible; ++v) {
            const int idx = m_kbmScroll + v;
            if (idx >= total) break;
            const bool sel = (idx == m_kbmCursor);
            const char* label = "";
            char badge[40];
            badge[0] = '\0';
            if (idx == 0) {
                label = MText(MT_KBM_ENABLE);
                _snprintf(badge, sizeof(badge) - 1, "%s", m_hidStatus.kbmEnabled ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx == 1) {
                label = MText(MT_KBM_SENS);
                _snprintf(badge, sizeof(badge) - 1, "%u", static_cast<unsigned>(m_hidStatus.kbmSensitivity));
            } else if (idx == 2) {
                label = MText(MT_KBM_DEAD);
                _snprintf(badge, sizeof(badge) - 1, "%u", static_cast<unsigned>(m_hidStatus.kbmDeadzone));
            } else if (idx == 3) {
                label = MText(MT_KBM_INVERT);
                _snprintf(badge, sizeof(badge) - 1, "%s", m_hidStatus.kbmInvertY ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx == 4) {
                label = MText(MT_KBM_REMAP_KEYS);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 5) {
                label = MText(MT_KBM_REMAP_MOUSE);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 6) {
                label = MText(MT_KBM_RESET);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else {
                label = MText(MT_PROMPT_BACK);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            }
            badge[sizeof(badge) - 1] = '\0';
            DrawMenuRow(rowX, areaTop + rowStep * v, rowW, rowH,
                        label, badge, sel, EaseOutCubic(m_rowLerp[v]));
        }

        // Resumen de la accion seleccionada y su tecla actual.
        char sum[128];
        if (m_kbmCursor == 4 && m_kbmWizardStep < 17) {
            _snprintf(sum, sizeof(sum) - 1, "%s = %s", KbmActionName(m_kbmWizardStep),
                      KbmKeyName(m_hidStatus.kbmKeyMap[m_kbmWizardStep]));
        } else {
            _snprintf(sum, sizeof(sum) - 1, "%s", MText(MT_KBM_PRESS_KEY));
        }
        sum[sizeof(sum) - 1] = '\0';
        m_renderer.DrawTextTruncated(px + 22.0f * u, py + ph - 26.0f * u, pw - 44.0f * u,
                                     hintScale, g_colTextDim, sum);
    }

    void UpdateRemapCapture() {
        if (m_wizardActive) {
            UpdateWizard();
            return;
        }
        if (!m_captureActive) return;
        if (GetTickCount() - m_captureStart > 5000u) {
            m_captureActive = false;
            ShowToast(MText(MT_REMAP_TIMEOUT));
            return;
        }
        const unsigned int now = m_hidStatus.rawButtons;
        const unsigned int pressed = now & ~m_captureBaseline;
        if (pressed == 0u) return;
        int bit = 0;
        while (bit < 32 && (pressed & (1u << bit)) == 0u) ++bit;
        if (bit >= 32) return;
        const unsigned char phys = static_cast<unsigned char>(bit + 1);
        m_ipc.SetRemap(static_cast<unsigned long>(m_captureTarget), phys);
        m_hidStatus.remap[m_captureTarget] = phys;
        m_captureActive = false;
        char msg[96];
        _snprintf(msg, sizeof(msg) - 1, "%s: %s = B%u", MText(MT_REMAP_DONE),
                  RemapName(m_captureTarget), static_cast<unsigned>(phys));
        msg[sizeof(msg) - 1] = '\0';
        ShowToast(msg);
    }

    // ------------------- Asistente guiado (RetroBat style) -------------------
    static const int kWizardButtonSteps = 17;
    static const int kWizardAxisSteps   = 4;
    static const int kWizardTotalSteps  = kWizardButtonSteps + kWizardAxisSteps;

    void RefreshRemapExt() {
        m_ipc.GetRemapExt(m_remapExt);
    }

    void ResetRemapAndExt() {
        m_ipc.ResetRemap();
        m_ipc.SaveRemap();
        memset(m_hidStatus.remap, 0, sizeof(m_hidStatus.remap));
        m_remapExt.swapAB = 0;
        memset(m_remapExt.axisSource, 0, sizeof(m_remapExt.axisSource));
        memset(m_remapExt.axisInvert, 0, sizeof(m_remapExt.axisInvert));
        ShowToast(MText(MT_TOAST_RESET));
    }

    void CaptureWizardBaseline() {
        m_captureBaseline       = m_hidStatus.rawButtons;
        m_wizardBaseline[0]     = m_hidStatus.leftX;
        m_wizardBaseline[1]     = m_hidStatus.leftY;
        m_wizardBaseline[2]     = m_hidStatus.rightX;
        m_wizardBaseline[3]     = m_hidStatus.rightY;
        m_wizardBaseline[4]     = m_hidStatus.leftTrigger;
        m_wizardBaseline[5]     = m_hidStatus.rightTrigger;
        m_wizardBestDelta       = 0;
        m_wizardBestAxis        = -1;
        m_wizardStepStart       = GetTickCount();
    }

    void StartWizard() {
        m_wizardActive      = true;
        m_wizardCancelHold  = 0.0f;
        m_wizardStep        = 0;
        m_captureActive   = false;
        m_wizardWaitRelease = true;
        m_wizardReleaseMask = m_hidStatus.rawButtons;
        // Partir de ejes AUTO para que la captura no se componga con un
        // remapeo de ejes anterior (evita swaps/inversiones acumulados).
        for (int ax = 0; ax < 4; ++ax) {
            m_ipc.SetRemapAxis(static_cast<unsigned long>(ax), 0u, 0u);
            m_remapExt.axisSource[ax] = 0u;
            m_remapExt.axisInvert[ax] = 0u;
            m_wizardAxisSrc[ax] = 0u;
            m_wizardAxisInv[ax] = 0u;
        }
        CaptureWizardBaseline();
        ShowToast(MText(MT_WIZ_START));
    }

    void AdvanceWizard() {
        ++m_wizardStep;
        if (m_wizardStep >= kWizardTotalSteps) {
            m_wizardActive = false;
            m_wizardWaitRelease = false;
            // Aplicar los 4 ejes de una vez: durante la captura se mantienen
            // en AUTO para que un paso no oculte el eje del siguiente.
            for (int ax = 0; ax < 4; ++ax) {
                if (m_wizardAxisSrc[ax] != 0u) {
                    m_ipc.SetRemapAxis(static_cast<unsigned long>(ax),
                                       static_cast<unsigned long>(m_wizardAxisSrc[ax]),
                                       m_wizardAxisInv[ax] != 0u ? 1u : 0u);
                    m_remapExt.axisSource[ax] = m_wizardAxisSrc[ax];
                    m_remapExt.axisInvert[ax] = m_wizardAxisInv[ax];
                }
            }
            m_ipc.SaveRemap();
            RefreshRemapExt();
            ShowToast(MText(MT_WIZ_DONE));
            return;
        }
        // Esperar a que el usuario suelte el boton capturado antes de armar
        // el siguiente paso. Asi el A/B/Y que abrio o confirmo el asistente
        // no se captura por error como D-Pad arriba.
        m_wizardWaitRelease = true;
        m_wizardReleaseMask = m_hidStatus.rawButtons;
        m_wizardStepStart   = GetTickCount();
    }

    void SkipWizardStep() {
        ShowToast(MText(MT_WIZ_SKIP));
        AdvanceWizard();
    }

    void UpdateWizard() {
        // No capturar nada hasta que el usuario suelte todos los botones que
        // venian del menu (A para entrar, B/Y del paso anterior...). Esto era
        // lo que hacia que D-Pad ARRIBA se capturara solo y no se pidiera.
        if (m_wizardWaitRelease) {
            if ((m_hidStatus.rawButtons & m_wizardReleaseMask) != 0u) {
                m_wizardStepStart = GetTickCount();
                return;
            }
            CaptureWizardBaseline();
            m_wizardWaitRelease = false;
            m_wizardReleaseMask = 0u;
            return;
        }
        if (GetTickCount() - m_wizardStepStart > 8000u) {
            SkipWizardStep();
            return;
        }

        if (m_wizardStep < kWizardButtonSteps) {
            // Support BOTH analog triggers (0..255 axis) and digital trigger buttons
            // for LT (step 15) and RT (step 16) so DS4/DualSense/Xbox/GameSir work smoothly.
            if (m_wizardStep == 15 &&
                static_cast<int>(m_hidStatus.leftTrigger) >= 120 && m_wizardBaseline[4] < 60) {
                m_ipc.SetRemap(15u, 0u); // AUTO analog trigger
                m_hidStatus.remap[15] = 0u;
                AdvanceWizard();
                return;
            }
            if (m_wizardStep == 16 &&
                static_cast<int>(m_hidStatus.rightTrigger) >= 120 && m_wizardBaseline[5] < 60) {
                m_ipc.SetRemap(16u, 0u); // AUTO analog trigger
                m_hidStatus.remap[16] = 0u;
                AdvanceWizard();
                return;
            }
            const unsigned int pressed = m_hidStatus.rawButtons & ~m_captureBaseline;
            if (pressed == 0u) return;
            int bit = 0;
            while (bit < 32 && (pressed & (1u << bit)) == 0u) ++bit;
            if (bit >= 32) return;
            const unsigned char phys = static_cast<unsigned char>(bit + 1);
            m_ipc.SetRemap(static_cast<unsigned long>(m_wizardStep), phys);
            m_hidStatus.remap[m_wizardStep] = phys;
            AdvanceWizard();
            return;
        }

        // Pasos de eje: LX derecha, LY arriba, RX derecha, RY arriba.
        const int axisStep = m_wizardStep - kWizardButtonSteps; // 0..3
        const int deltas[6] = {
            static_cast<int>(m_hidStatus.leftX)        - m_wizardBaseline[0],
            static_cast<int>(m_hidStatus.leftY)        - m_wizardBaseline[1],
            static_cast<int>(m_hidStatus.rightX)       - m_wizardBaseline[2],
            static_cast<int>(m_hidStatus.rightY)       - m_wizardBaseline[3],
            (static_cast<int>(m_hidStatus.leftTrigger)  - m_wizardBaseline[4]) * 256,
            (static_cast<int>(m_hidStatus.rightTrigger) - m_wizardBaseline[5]) * 256
        };
        for (int i = 0; i < 6; ++i) {
            int d = deltas[i];
            if (d < 0) d = -d;
            if (d > 12000 && d > m_wizardBestDelta) {
                m_wizardBestDelta = d;
                m_wizardBestAxis  = i;
            }
        }

        // Preferir el eje que el asistente pide (LX/LY/RX/RY) si se ha movido
        // lo suficiente. Asi una captura diagonal no guarda LX para el paso LY.
        bool used[6] = { false, false, false, false, false, false };
        for (int s = 0; s < axisStep; ++s) {
            const int src = static_cast<int>(m_wizardAxisSrc[s]);
            if (src >= 1 && src <= 6) used[src - 1] = true;
        }
        int chosen = -1;
        int chosenAbs = 0;
        int promptAbs = deltas[axisStep];
        if (promptAbs < 0) promptAbs = -promptAbs;
        if (promptAbs > 12000 && !used[axisStep]) {
            chosen = axisStep;
            chosenAbs = promptAbs;
        } else {
            for (int i = 0; i < 6; ++i) {
                if (used[i]) continue;
                int d = deltas[i];
                if (d < 0) d = -d;
                if (d > 12000 && d > chosenAbs) {
                    chosen = i;
                    chosenAbs = d;
                }
            }
        }
        if (chosen < 0) return;
        m_wizardBestAxis = chosen;
        m_wizardBestDelta = chosenAbs;

        const int source = chosen + 1; // 1 LX .. 6 RT
        const bool invert = (deltas[chosen] < 0);
        if (axisStep < 4) {
            m_wizardAxisSrc[axisStep] = static_cast<unsigned char>(source);
            m_wizardAxisInv[axisStep] = invert ? 1u : 0u;
        }
        AdvanceWizard();
    }

    const char* WizardStepPrompt(int step) {
        if (step < kWizardButtonSteps) {
            static char s_prompt[64];
            _snprintf(s_prompt, sizeof(s_prompt) - 1, "%s", RemapName(step));
            s_prompt[sizeof(s_prompt) - 1] = '\0';
            return s_prompt;
        }
        switch (step - kWizardButtonSteps) {
            case 0: return MText(MT_AXIS_LX);
            case 1: return MText(MT_AXIS_LY);
            case 2: return MText(MT_AXIS_RX);
            case 3: return MText(MT_AXIS_RY);
            default: return "?";
        }
    }

    void DrawRemapControllerPanel(float x, float y, float w, float h, int highlight) {
        const float u = m_renderer.GetUiScale();
        const AnyLinkHidSlotInfo* slot = FirstControllerSlot();
        const PadDiagramLayout layout = LayoutFromSlot(slot);

        const float top = y + 6.0f * u;
        const float availH = h - 12.0f * u;
        float cw = w;
        if (cw > availH * 1.55f) cw = availH * 1.55f;
        const float ch = cw * 0.56f;
        const float cx = x + w * 0.5f;
        const float cy = top + availH * 0.46f;

        DrawPadDiagram(layout, cx, cy, cw, ch,
                       m_hidStatus.buttons, m_hidStatus.leftTrigger, m_hidStatus.rightTrigger,
                       m_hidStatus.leftX, m_hidStatus.leftY, m_hidStatus.rightX, m_hidStatus.rightY,
                       highlight, u);

        char buf[96];
        if (m_advancedMode) {
            _snprintf(buf, sizeof(buf) - 1, "LAYOUT: %s   %s   %04X:%04X",
                      PadLayoutName(layout),
                      slot ? ((((slot->transport & 0x0Fu) == 2u) ? "BT" : "USB")) : "XINPUT",
                      slot ? static_cast<unsigned>(slot->vid) : 0u,
                      slot ? static_cast<unsigned>(slot->pid) : 0u);
        } else {
            _snprintf(buf, sizeof(buf) - 1, "LAYOUT: %s   %s",
                      PadLayoutName(layout),
                      slot ? ((((slot->transport & 0x0Fu) == 2u) ? "BT" : "USB")) : "XINPUT");
        }
        buf[sizeof(buf) - 1] = '\0';
        m_renderer.DrawTextTruncated(x, top, w, ClampF(1.10f * u, 0.70f, 1.55f),
                                     g_colTextDim, buf, TEXT_ALIGN_CENTER);
    }

    void RenderSubRemap(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float hintScale = ClampF(1.35f * u, 0.85f, 1.9f);

        // Lista a la izquierda, mando grafico a la derecha.
        const float contentTop = py + 92.0f * u;
        const float contentH   = ph - 112.0f * u;
        const float contentW   = pw - 40.0f * u;
        const float gap        = 14.0f * u;
        const float listW      = contentW * 0.56f;
        const float diagX      = px + 20.0f * u + listW + gap;
        const float diagW      = contentW - listW - gap;

        if (m_wizardActive) {
            char line[128];
            _snprintf(line, sizeof(line) - 1, "%s  %d/%d", MText(MT_REMAP_WIZARD),
                      m_wizardStep + 1, kWizardTotalSteps);
            line[sizeof(line) - 1] = '\0';
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 40.0f * u, listW,
                                         ClampF(1.7f * u, 1.0f, 2.3f), g_colTextDim, line);

            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 100.0f * u, listW,
                                         ClampF(2.2f * u, 1.2f, 3.0f), g_colLimeTop,
                                         WizardStepPrompt(m_wizardStep));

            const unsigned int elapsed = GetTickCount() - m_wizardStepStart;
            const unsigned int remain = (elapsed < 8000u) ? ((8000u - elapsed) + 999u) / 1000u : 0u;
            _snprintf(line, sizeof(line) - 1, MText(MT_WIZ_SECONDS), remain);
            line[sizeof(line) - 1] = '\0';
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 170.0f * u, listW,
                                         hintScale, g_colTextDim, line);
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + 215.0f * u, listW,
                                         ClampF(1.15f * u, 0.72f, 1.6f), g_colTextDim,
                                         MText(MT_WIZ_HOLD_CANCEL));

            DrawRemapControllerPanel(diagX, contentTop, diagW, contentH, m_wizardStep);
            return;
        }

        m_renderer.DrawTextTruncated(px + 22.0f * u, py + 62.0f * u, listW, hintScale, g_colTextDim,
                                     m_captureActive ? MText(MT_REMAP_WAIT) : MText(MT_REMAP_HINT));

        const int total = 20; // 0 wizard, 1 A/B, 2..18 botones, 19 reset
        const int visible = 7;
        float areaTop = contentTop;
        float areaH   = contentH;
        float rowStep = areaH / static_cast<float>(visible);
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = listW;

        for (int v = 0; v < visible; ++v) {
            int idx = m_remapScroll + v;
            if (idx >= total) break;
            const bool sel = (idx == m_remapCursor);
            char badge[32];
            const char* label = "?";
            if (idx == 0) {
                label = MText(MT_REMAP_WIZARD);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 1) {
                label = MText(MT_REMAP_SWAP_AB);
                _snprintf(badge, sizeof(badge) - 1, "%s",
                          (m_remapExt.swapAB != 0u) ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx == 19) {
                label = MText(MT_REMAP_RESET);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else {
                const int ti = idx - 2;
                if (ti >= 0 && ti < 17) {
                    label = RemapName(ti);
                    unsigned char p = m_hidStatus.remap[ti];
                    if (p == 0u) _snprintf(badge, sizeof(badge) - 1, "AUTO");
                    else if (p == 255u) _snprintf(badge, sizeof(badge) - 1, "OFF");
                    else _snprintf(badge, sizeof(badge) - 1, "B%u", static_cast<unsigned>(p));
                } else {
                    _snprintf(badge, sizeof(badge) - 1, "?");
                }
            }
            badge[sizeof(badge) - 1] = '\0';
            DrawMenuRow(rowX, areaTop + rowStep * v, rowW, rowH,
                        label, badge, sel, EaseOutCubic(m_rowLerp[v]));
        }

        float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_remapScroll > 0) m_renderer.DrawText(px + 20.0f * u + listW - 10.0f * u, areaTop - 16.0f * u, arrowScale, g_colLimeTop, "^");
        if (m_remapScroll + visible < total) m_renderer.DrawText(px + 20.0f * u + listW - 10.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");

        int hl = -1;
        if (m_captureActive) hl = m_captureTarget;
        else if (m_remapCursor >= 2 && m_remapCursor <= 18) hl = m_remapCursor - 2;
        DrawRemapControllerPanel(diagX, contentTop, diagW, contentH, hl);
    }
    // Iconos 2D de dispositivo (trazo simple, sin texturas externas).
    void DrawDeviceGlyph(int kind, float x, float y, float s, DWORD col) {
        m_renderer.SetBlendAlpha();
        if (kind == 1) { // mando
            m_renderer.DrawRectSolid(x, y + s * 0.22f, s, s * 0.56f, col);
            m_renderer.DrawCircleSolid(x + s * 0.26f, y + s * 0.50f, s * 0.13f, col, col, 10);
            m_renderer.DrawCircleSolid(x + s * 0.74f, y + s * 0.50f, s * 0.13f, col, col, 10);
            m_renderer.DrawRectSolid(x + s * 0.40f, y + s * 0.36f, s * 0.20f, s * 0.05f, col);
            m_renderer.DrawRectSolid(x + s * 0.475f, y + s * 0.285f, s * 0.05f, s * 0.20f, col);
        } else if (kind == 2) { // teclado
            m_renderer.DrawRectSolid(x, y + s * 0.30f, s, s * 0.44f, col);
            for (int r = 0; r < 2; ++r) {
                for (int c = 0; c < 3; ++c) {
                    m_renderer.DrawRectSolid(x + s * (0.10f + c * 0.28f), y + s * (0.40f + r * 0.15f),
                                             s * 0.16f, s * 0.06f, D3DCOLOR_ARGB(255, 10, 40, 12));
                }
            }
        } else if (kind == 3) { // raton
            m_renderer.DrawRectSolid(x + s * 0.20f, y + s * 0.14f, s * 0.60f, s * 0.72f, col);
            m_renderer.DrawRectSolid(x + s * 0.475f, y + s * 0.20f, s * 0.05f, s * 0.18f,
                                     D3DCOLOR_ARGB(255, 10, 40, 12));
        } else if (kind == 9) { // audio (auriculares)
            m_renderer.DrawCircleSolid(x + s * 0.5f, y + s * 0.45f, s * 0.34f, col, col, 14);
            m_renderer.DrawCircleSolid(x + s * 0.5f, y + s * 0.45f, s * 0.24f,
                                       D3DCOLOR_ARGB(255, 8, 34, 10), D3DCOLOR_ARGB(255, 8, 34, 10), 14);
            m_renderer.DrawRectSolid(x + s * 0.10f, y + s * 0.42f, s * 0.16f, s * 0.40f, col);
            m_renderer.DrawRectSolid(x + s * 0.74f, y + s * 0.42f, s * 0.16f, s * 0.40f, col);
        } else {
            m_renderer.DrawRectSolid(x + s * 0.18f, y + s * 0.18f, s * 0.64f, s * 0.64f, col);
        }
    }

    const char* LivePadText(char* buf, int size) const {
        const int p = (m_activePlayer >= 0 && m_activePlayer < 4) ? m_activePlayer : 0;
        XINPUT_STATE xst;
        memset(&xst, 0, sizeof(xst));
        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        bool hasData = false;
        int labelP = p + 1;

        if (XInputGetState(static_cast<DWORD>(p), &xst) == ERROR_SUCCESS) {
            btns = xst.Gamepad.wButtons;
            lt   = xst.Gamepad.bLeftTrigger;
            rt   = xst.Gamepad.bRightTrigger;
            lx   = xst.Gamepad.sThumbLX;
            ly   = xst.Gamepad.sThumbLY;
            rx   = xst.Gamepad.sThumbRX;
            ry   = xst.Gamepad.sThumbRY;
            hasData = true;
        } else if (m_hidStatus.attached && m_hidStatus.ready) {
            btns = m_hidStatus.buttons;
            lt   = m_hidStatus.leftTrigger;
            rt   = m_hidStatus.rightTrigger;
            lx   = m_hidStatus.leftX;
            ly   = m_hidStatus.leftY;
            rx   = m_hidStatus.rightX;
            ry   = m_hidStatus.rightY;
            hasData = true;
        }

        if (!hasData) {
            _snprintf(buf, size - 1, m_hidStatus.attached ? MText(MT_STATE_STARTING) : MText(MT_PAD_NONE));
            buf[size - 1] = '\0';
            return buf;
        }

        char tmp[80];
        tmp[0] = '\0';
        if (btns & 0x1000) strcat(tmp, "A ");
        if (btns & 0x2000) strcat(tmp, "B ");
        if (btns & 0x4000) strcat(tmp, "X ");
        if (btns & 0x8000) strcat(tmp, "Y ");
        if (btns & 0x0100) strcat(tmp, "LB ");
        if (btns & 0x0200) strcat(tmp, "RB ");
        if (btns & 0x0010) strcat(tmp, "START ");
        if (btns & 0x0020) strcat(tmp, "BACK ");
        if (btns & 0x0001) strcat(tmp, "UP ");
        if (btns & 0x0002) strcat(tmp, "DN ");
        if (btns & 0x0004) strcat(tmp, "LF ");
        if (btns & 0x0008) strcat(tmp, "RT ");
        if (tmp[0] == '\0') {
            if (lt > 10 || rt > 10) {
                _snprintf(tmp, sizeof(tmp) - 1, "LT%u RT%u", static_cast<unsigned>(lt), static_cast<unsigned>(rt));
            } else if (lx > 9000 || lx < -9000 || ly > 9000 || ly < -9000) {
                _snprintf(tmp, sizeof(tmp) - 1, "L %d,%d", static_cast<int>(lx), static_cast<int>(ly));
            } else if (rx > 9000 || rx < -9000 || ry > 9000 || ry < -9000) {
                _snprintf(tmp, sizeof(tmp) - 1, "R %d,%d", static_cast<int>(rx), static_cast<int>(ry));
            } else {
                _snprintf(tmp, sizeof(tmp) - 1, "%s", MText(MT_STATE_NEUTRAL));
            }
        }
        tmp[sizeof(tmp) - 1] = '\0';
        _snprintf(buf, size - 1, "P%d: %s", labelP, tmp);
        buf[size - 1] = '\0';
        return buf;
    }

    // Parsea líneas "0xXXXXXXXX" (una por titulo) a un array.
    static int ParseTitleIds(const char* text, unsigned long* out, int maxCount) {
        int n = 0;
        if (!text || !out || maxCount <= 0) return 0;
        const char* p = text;
        while (*p && n < maxCount) {
            const char* hex = strstr(p, "0x");
            if (!hex) hex = strstr(p, "0X");
            if (!hex) break;
            char* end = NULL;
            const unsigned long v = strtoul(hex, &end, 16);
            if (!end || end == hex) break;
            if (v != 0u) out[n++] = v;
            p = end;
        }
        return n;
    }

    // Lee excepciones y titulos vistos del plugin. Los titulos vistos que ya
    // estan excluidos no se duplican en la lista inferior.
    void RefreshTitleLists() {
        char buf[1200];
        m_titleExcCount = 0;
        m_titleSeenCount = 0;

        if (m_ipc.GetTitleExceptions(buf, sizeof(buf))) {
            m_titleExcCount = ParseTitleIds(buf, m_titleExc, TITLE_EXC_MAX);
        }

        if (m_ipc.GetSeenTitles(buf, sizeof(buf))) {
            unsigned long seen[TITLE_SEEN_MAX];
            const int seenN = ParseTitleIds(buf, seen, TITLE_SEEN_MAX);
            for (int i = 0; i < seenN; ++i) {
                if (seen[i] == 0u) continue;
                bool dup = false;
                for (int e = 0; e < m_titleExcCount && !dup; ++e) {
                    if (m_titleExc[e] == seen[i]) dup = true;
                }
                for (int s = 0; s < m_titleSeenCount && !dup; ++s) {
                    if (m_titleSeen[s] == seen[i]) dup = true;
                }
                if (!dup) m_titleSeen[m_titleSeenCount++] = seen[i];
            }
        }

        const int total = m_titleExcCount + m_titleSeenCount;
        if (m_excCursor >= total) m_excCursor = (total > 0) ? (total - 1) : 0;
        if (m_excCursor < 0) m_excCursor = 0;
        if (m_excScroll > m_excCursor) m_excScroll = m_excCursor;
        if (m_excScroll < 0) m_excScroll = 0;
    }

    void RenderSubExceptions(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float rowX  = px + 20.0f * u;
        const float rowW  = pw - 40.0f * u;
        const float rowsTop = py + 104.0f * u;
        const float areaH   = ph - 126.0f * u;
        const int   visible = 7;
        const float rowStep = areaH / static_cast<float>(visible);
        const float rowH    = rowStep * 0.86f;

        const char* hint =
            "Por defecto TODOS los mandos se emulan como Xbox 360. "
            "A = excluir/incluir, X = quitar, Y = refrescar.";
        m_renderer.DrawTextTruncated(px + 22.0f * u, py + 58.0f * u, pw - 44.0f * u,
                                     ClampF(1.22f * u, 0.78f, 1.65f), g_colTextDim, hint);

        m_renderer.DrawTextTruncated(rowX, py + 84.0f * u, rowW,
                                     ClampF(1.18f * u, 0.76f, 1.55f), g_colLimeTop,
                                     "EXCEPCIONES (emulacion OFF) / TITULOS VISTOS");

        const int total = m_titleExcCount + m_titleSeenCount;
        if (total == 0) {
            m_renderer.DrawTextTruncated(px + 22.0f * u, rowsTop, pw - 44.0f * u,
                                         ClampF(1.45f * u, 0.85f, 1.95f), g_colTextLight,
                                         "Aun no hay titulos. Arranca una app una vez con el plugin y pulsa Y.");
            return;
        }

        for (int v = 0; v < visible; ++v) {
            const int idx = m_excScroll + v;
            if (idx >= total) break;

            char label[48];
            char badge[28];
            if (idx < m_titleExcCount) {
                _snprintf(label, sizeof(label) - 1, "0x%08X", static_cast<unsigned>(m_titleExc[idx]));
                _snprintf(badge, sizeof(badge) - 1, "EMULACION OFF");
            } else {
                const int si = idx - m_titleExcCount;
                _snprintf(label, sizeof(label) - 1, "0x%08X", static_cast<unsigned>(m_titleSeen[si]));
                _snprintf(badge, sizeof(badge) - 1, "VISTO");
            }
            label[sizeof(label) - 1] = '\0';
            badge[sizeof(badge) - 1] = '\0';

            DrawMenuRow(rowX, rowsTop + rowStep * static_cast<float>(v), rowW, rowH,
                        label, badge, (m_excCursor == idx), EaseOutCubic(m_rowLerp[v]));
        }

        const float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_excScroll > 0) {
            m_renderer.DrawText(px + pw - 22.0f * u, rowsTop - 14.0f * u, arrowScale, g_colLimeTop, "^");
        }
        if (m_excScroll + visible < total) {
            m_renderer.DrawText(px + pw - 22.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");
        }
    }

    void RenderSubControls(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const AnyLinkHidStatus& h = m_hidStatus;

        // Icono + linea de estado del dispositivo.
        const int glyphKind = (h.attached && h.kind != 0) ? static_cast<int>(h.kind) : 0;
        DrawDeviceGlyph(glyphKind, px + 22.0f * u, py + 58.0f * u, 20.0f * u,
                        h.attached ? D3DCOLOR_ARGB(255, 194, 238, 42) : D3DCOLOR_ARGB(160, 120, 180, 120));

        char info[128];
        if (!m_localHidEnabled) {
            _snprintf(info, sizeof(info) - 1, "%s", MText(MT_CAPTURE_OFF));
        } else if (h.attached) {
            const char* bus = ((h.transport & 0x0Fu) == 2u) ? "BT" : "USB";
            if (m_advancedMode) {
                if (h.deviceCount > 1u) {
                    _snprintf(info, sizeof(info) - 1, MText(MT_DEVICES_FORMAT),
                              h.name[0] ? h.name : "HID", bus, ProtocolShort(h.hidProtocol),
                              static_cast<unsigned>(h.vid), static_cast<unsigned>(h.pid),
                              static_cast<unsigned>(h.deviceCount));
                } else {
                    _snprintf(info, sizeof(info) - 1, "%s [%s] | %s | %04X:%04X | %s",
                              h.name[0] ? h.name : "HID", bus, ProtocolShort(h.hidProtocol),
                              static_cast<unsigned>(h.vid), static_cast<unsigned>(h.pid),
                              h.ready ? MText(MT_READY) : MText(MT_INIT));
                }
            } else if (h.deviceCount > 1u) {
                _snprintf(info, sizeof(info) - 1, "%s (%s) +%u",
                          h.name[0] ? h.name : "HID", bus,
                          static_cast<unsigned>(h.deviceCount - 1u));
            } else {
                _snprintf(info, sizeof(info) - 1, "%s (%s) - %s",
                          h.name[0] ? h.name : "HID", bus,
                          h.ready ? MText(MT_READY) : MText(MT_INIT));
            }
        } else {
            _snprintf(info, sizeof(info) - 1, "%s",
                      m_advancedMode ? MText(MT_NO_HID) : MText(MT_CONNECT_PAD_HINT));
        }
        info[sizeof(info) - 1] = '\0';
        float infoScale = ClampF(1.38f * u, 0.85f, 1.9f);
        m_renderer.DrawTextTruncated(px + 50.0f * u, py + 62.0f * u, pw - 74.0f * u, infoScale, g_colTextDim, info);

        // Barra de jugadores P1 / P2 / P3 / P4 con distincion USB/BT/Nativo y jugador activo.
        const float stripY = py + 86.0f * u;
        const float stripH = 30.0f * u;
        const float rowX   = px + 20.0f * u;
        const float rowW   = pw - 40.0f * u;
        const float gap    = 6.0f * u;
        const float pillW  = (rowW - gap * 3.0f) * 0.25f;
        const float pillScale = ClampF(1.18f * u, 1.0f, 1.75f);

        for (int p = 0; p < 4; ++p) {
            const AnyLinkHidSlotInfo* match = NULL;
            for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
                const unsigned char pAssign = static_cast<unsigned char>((h.slots[si].transport >> 4) & 0x0Fu);
                if (pAssign == static_cast<unsigned char>(p + 1)) {
                    match = &h.slots[si];
                    break;
                }
            }
            XINPUT_STATE pSt;
            memset(&pSt, 0, sizeof(pSt));
            const bool xConnected = (XInputGetState(static_cast<DWORD>(p), &pSt) == ERROR_SUCCESS);
            const bool isCtrlUi   = (p == m_activePlayer);

            char pillTxt[40];
            if (match) {
                char shortName[14];
                _snprintf(shortName, sizeof(shortName) - 1, "%s", match->name[0] ? match->name : "HID");
                shortName[13] = '\0';
                // Formato corto: el nombre completo se ve en la linea de estado.
                // Aqui prima la legibilidad en 480i.
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d %s",
                          isCtrlUi ? "*" : "", p + 1, shortName);
            } else if (xConnected) {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d 360", isCtrlUi ? "*" : "", p + 1);
            } else {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "P%d %s", p + 1, MText(MT_FREE));
            }
            pillTxt[sizeof(pillTxt) - 1] = '\0';

            const float pillX = rowX + static_cast<float>(p) * (pillW + gap);
            const bool occupied = (match != NULL || xConnected);
            const D3DCOLOR bgTop = isCtrlUi ? g_colLimeTop : (occupied ? D3DCOLOR_ARGB(220, 22, 68, 28) : D3DCOLOR_ARGB(170, 10, 26, 14));
            const D3DCOLOR bgBot = isCtrlUi ? g_colLimeBot : (occupied ? D3DCOLOR_ARGB(220, 12, 40, 16) : D3DCOLOR_ARGB(170, 6, 16, 8));
            const D3DCOLOR edge  = isCtrlUi ? D3DCOLOR_ARGB(255, 240, 255, 175) : g_colPanelEdge;
            const D3DCOLOR tCol  = isCtrlUi ? g_colTextDark : (occupied ? g_colTextLight : g_colTextDim);

            m_renderer.DrawBeveledPanel(pillX, stripY, pillW, stripH, 4.0f * u, 4.0f * u,
                                        bgTop, bgBot, edge, g_colPanelSheen);
            const float pillTextY = stripY + (stripH - 8.0f * pillScale) * 0.5f;
            m_renderer.DrawTextTruncated(pillX + 6.0f * u, pillTextY, pillW - 12.0f * u,
                                         pillScale, tCol, pillTxt);
        }

        // Bateria / conexion.
        char battTxt[48];
        if (!h.attached) {
            _snprintf(battTxt, sizeof(battTxt) - 1, "%s", MText(MT_NO_REPORT));
        } else if (h.battery == 0xFF) {
            _snprintf(battTxt, sizeof(battTxt) - 1, "%s (%s)", MText(MT_NO_REPORT),
                      ((h.transport & 0x0Fu) == 2u) ? "BT" : "USB");
        } else {
            _snprintf(battTxt, sizeof(battTxt) - 1, "%u%%", static_cast<unsigned>(h.battery));
        }
        battTxt[sizeof(battTxt) - 1] = '\0';

        char injectTxt[40];
        if (!h.injectAvailable) {
            _snprintf(injectTxt, sizeof(injectTxt) - 1, "%s", MText(MT_UNAVAILABLE));
        } else if (h.injectActive) {
            char list[24];
            list[0] = '\0';
            const unsigned char mask = (h.reservedHid != 0u) ? h.reservedHid
                : ((h.injectUser < 4u) ? static_cast<unsigned char>(1u << h.injectUser) : 0u);
            for (int p = 0; p < 4; ++p) {
                if (mask & (1u << p)) {
                    char tag[6];
                    _snprintf(tag, sizeof(tag) - 1, "%sP%d", list[0] ? " " : "", p + 1);
                    tag[5] = '\0';
                    strncat(list, tag, sizeof(list) - strlen(list) - 1);
                }
            }
            if (list[0] != '\0') _snprintf(injectTxt, sizeof(injectTxt) - 1, "%s: %s", MText(MT_ACTIVE), list);
            else _snprintf(injectTxt, sizeof(injectTxt) - 1, "P%u", static_cast<unsigned>(h.injectUser) + 1u);
        } else {
            _snprintf(injectTxt, sizeof(injectTxt) - 1, m_localHidInject ? MText(MT_WAITING) : MText(MT_OFF));
        }
        injectTxt[sizeof(injectTxt) - 1] = '\0';

        char liveTxt[96];
        LivePadText(liveTxt, sizeof(liveTxt));

        char kbmTxt[48];
        if (!m_localHidKbm) _snprintf(kbmTxt, sizeof(kbmTxt) - 1, "%s", MText(MT_OFF));
        else if (h.keyboardConnected || h.mouseConnected) {
            _snprintf(kbmTxt, sizeof(kbmTxt) - 1, "K:%02X M:%u", static_cast<unsigned>(h.lastKey),
                      static_cast<unsigned>(h.mouseButtons));
        } else _snprintf(kbmTxt, sizeof(kbmTxt) - 1, "%s", MText(MT_ON));
        kbmTxt[sizeof(kbmTxt) - 1] = '\0';

        const int totalCtrl = CtrlItemCount();
        const int visibleCtrl = 7;
        float rowsTop = py + 126.0f * u;
        float areaH   = ph - 146.0f * u;
        float rowStep = areaH / static_cast<float>(visibleCtrl);
        float rowH    = rowStep * 0.84f;

        char excBadge[32];
        _snprintf(excBadge, sizeof(excBadge) - 1, "%u titulo(s)", static_cast<unsigned>(m_titleExcCount));
        excBadge[sizeof(excBadge) - 1] = '\0';

        const char* ctrlLabels[12] = {
            MText(MT_CTRL_CAPTURE),
            MText(MT_CTRL_BATTERY),
            MText(MT_CTRL_VIRTUAL),
            MText(MT_CTRL_GENERIC),
            MText(MT_CTRL_KBM),
            MText(MT_KBM_TITLE),
            MText(MT_ANALOG_TITLE),
            MText(MT_CTRL_TEST),
            MText(MT_CTRL_REMAP),
            MText(MT_CTRL_RESET_REMAP),
            "EMULACION POR TITULO",
            MText(MT_CTRL_DISCONNECT_PADS)
        };
        const char* ctrlBadges[12] = {
            m_localHidEnabled ? MText(MT_ENABLED) : MText(MT_DISABLED),
            battTxt,
            injectTxt,
            m_localHidGeneric ? MText(MT_ON) : MText(MT_OFF),
            kbmTxt,
            m_hidStatus.kbmEnabled ? MText(MT_ON) : MText(MT_OFF),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            excBadge,
            MText(MT_PRESS_A)
        };

        for (int v = 0; v < visibleCtrl; ++v) {
            const int idx = m_controlsScroll + v;
            if (idx >= totalCtrl) break;
            const CtrlItemId item = CtrlItemAt(idx);
            DrawMenuRow(rowX, rowsTop + rowStep * static_cast<float>(v), rowW, rowH,
                        ctrlLabels[item], ctrlBadges[item], m_controlsCursor == idx,
                        EaseOutCubic(m_rowLerp[v]));
        }

        float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_controlsScroll > 0) {
            m_renderer.DrawText(px + pw - 22.0f * u, rowsTop - 14.0f * u, arrowScale, g_colLimeTop, "^");
        }
        if (m_controlsScroll + visibleCtrl < totalCtrl) {
            m_renderer.DrawText(px + pw - 22.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");
        }

        if (h.conflicts) {
            m_renderer.DrawTextTruncated(px + 22.0f * u, py + ph - 26.0f * u, pw - 44.0f * u,
                                         ClampF(1.25f * u, 0.8f, 1.8f),
                                         D3DCOLOR_ARGB(255, 255, 190, 70), h.conflictText);
        }
    }

    // Identificacion compartida con los tests host (VID/PID + marca/modelo).
    static PadDiagramLayout LayoutFromSlot(const AnyLinkHidSlotInfo* s) {
        if (!s) return PAD_LAYOUT_XBOX; // XInput nativo (Xbox 360)
        return ControllerLayout_FromDevice(s->vid, s->pid,
                                           static_cast<u8>(s->brand),
                                           static_cast<u8>(s->model),
                                           static_cast<u8>(s->protocol));
    }

    static const char* PadLayoutName(PadDiagramLayout l) {
        return ControllerLayout_Name(l);
    }

    const AnyLinkHidSlotInfo* FindSlotForPlayer(int p) const {
        const AnyLinkHidStatus& h = m_hidStatus;
        for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
            const unsigned char pAssign = static_cast<unsigned char>((h.slots[si].transport >> 4) & 0x0Fu);
            if (pAssign == static_cast<unsigned char>(p + 1)) return &h.slots[si];
        }
        return NULL;
    }

    const AnyLinkHidSlotInfo* FirstControllerSlot() const {
        const AnyLinkHidStatus& h = m_hidStatus;
        for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
            if (h.slots[si].attached) return &h.slots[si];
        }
        return NULL;
    }

    // Primer jugador asignado a un mando HID (BT/USB). Devuelve -1 si no hay.
    int FirstHidPlayer() const {
        const AnyLinkHidStatus& h = m_hidStatus;
        for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
            if (!h.slots[si].attached) continue;
            const int p = static_cast<int>((h.slots[si].transport >> 4) & 0x0Fu) - 1;
            if (p >= 0 && p < 4) return p;
        }
        return -1;
    }

    // Estado en vivo del jugador: XInput si responde; si no, el slot HID del
    // plugin (permite ver P1..P4 aunque XInput no tenga ese puerto).
    bool GetLivePad(int player, WORD& btns, BYTE& lt, BYTE& rt,
                    short& lx, short& ly, short& rx, short& ry) const {
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (XInputGetState(static_cast<DWORD>(player), &st) == ERROR_SUCCESS) {
            btns = st.Gamepad.wButtons;
            lt   = st.Gamepad.bLeftTrigger;
            rt   = st.Gamepad.bRightTrigger;
            lx   = st.Gamepad.sThumbLX;
            ly   = st.Gamepad.sThumbLY;
            rx   = st.Gamepad.sThumbRX;
            ry   = st.Gamepad.sThumbRY;
            return true;
        }
        const AnyLinkHidSlotInfo* slot = FindSlotForPlayer(player);
        if (!slot && player == 0) slot = FirstControllerSlot();
        if (slot && slot->attached &&
            (slot->kind == HID_KIND_GAMEPAD || slot->kind == HID_KIND_MULTI)) {
            btns = slot->buttons;
            lt   = slot->leftTrigger;
            rt   = slot->rightTrigger;
            lx   = slot->leftX;
            ly   = slot->leftY;
            rx   = slot->rightX;
            ry   = slot->rightY;
            return true;
        }
        return false;
    }

    // Destino de remapeo asociado a una mascara de boton facial.
    static int FaceTargetFromMask(WORD mask) {
        if (mask == XINPUT_GAMEPAD_A) return 10;
        if (mask == XINPUT_GAMEPAD_B) return 11;
        if (mask == XINPUT_GAMEPAD_X) return 12;
        if (mask == XINPUT_GAMEPAD_Y) return 13;
        return -1;
    }

    void DrawControllerStick(float cx, float cy, float r, short sx, short sy, bool clicked) {
        // Sombra y base concava con aro y cruz de referencia.
        m_renderer.DrawEllipseSolid(cx, cy + r * 0.10f, r * 1.10f, r * 1.10f,
                                    D3DCOLOR_ARGB(110, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 22);
        m_renderer.DrawEllipseSolid(cx, cy, r, r, D3DCOLOR_ARGB(255, 3, 9, 5), g_colPanelEdge, 24);
        m_renderer.DrawEllipseSolid(cx, cy, r * 0.90f, r * 0.90f,
                                    clicked ? D3DCOLOR_ARGB(255, 18, 52, 20) : D3DCOLOR_ARGB(255, 9, 24, 12),
                                    clicked ? g_colLimeBot : D3DCOLOR_ARGB(255, 20, 44, 24), 24);
        m_renderer.DrawLine2D(cx - r * 0.74f, cy, cx + r * 0.74f, cy,
                              WithAlpha(g_colTextDim, 60u), WithAlpha(g_colTextDim, 60u));
        m_renderer.DrawLine2D(cx, cy - r * 0.74f, cx, cy + r * 0.74f,
                              WithAlpha(g_colTextDim, 60u), WithAlpha(g_colTextDim, 60u));
        // Zona muerta real del plugin (~21%).
        const float dz = r * 0.68f * (7000.0f / 32767.0f);
        m_renderer.DrawCircleSolid(cx, cy, dz, D3DCOLOR_ARGB(0, 0, 0, 0),
                                   D3DCOLOR_ARGB(80, 255, 210, 90), 20);

        float nx = ClampF(static_cast<float>(sx) / 32767.0f, -1.0f, 1.0f);
        float ny = ClampF(static_cast<float>(sy) / 32767.0f, -1.0f, 1.0f);
        const float mag = sqrtf(nx * nx + ny * ny);
        if (mag > 1.0f) { nx /= mag; ny /= mag; }
        const float px = cx + nx * r * 0.64f;
        const float py = cy - ny * r * 0.64f;

        m_renderer.DrawCircleGlow(px, py, r * 0.48f,
                                  clicked ? D3DCOLOR_ARGB(130, 235, 255, 190)
                                          : D3DCOLOR_ARGB(55, 150, 240, 120));
        m_renderer.DrawEllipseSolid(px, py, r * 0.33f, r * 0.31f,
                                    clicked ? D3DCOLOR_ARGB(255, 246, 255, 228) : g_colLimeTop,
                                    g_colTextDark, 22);
        m_renderer.DrawEllipseSolid(px, py, r * 0.33f, r * 0.31f,
                                    D3DCOLOR_ARGB(0, 0, 0, 0),
                                    WithAlpha(g_colTextLight, clicked ? 220u : 150u), 22);
        m_renderer.DrawEllipseSolid(px - r * 0.05f, py - r * 0.08f, r * 0.17f, r * 0.10f,
                                    WithAlpha(g_colTextLight, 150u), WithAlpha(g_colTextLight, 0u), 16);
    }

    // ------------------------------------------------------------------
    // Helpers de silueta 2D.
    // ------------------------------------------------------------------
    void PadBodyEllipse(float x, float y, float rx, float ry,
                        D3DCOLOR top, D3DCOLOR bot, D3DCOLOR edge) {
        m_renderer.DrawEllipseSolid(x, y + ry * 0.11f, rx * 1.035f, ry * 1.05f,
                                    D3DCOLOR_ARGB(95, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 30);
        m_renderer.DrawEllipseSolid(x, y, rx, ry, edge, edge, 32);
        m_renderer.DrawEllipseSolid(x, y, rx * 0.972f, ry * 0.945f, top, bot, 32);
    }

    void PadTopHighlight(float x, float y, float rx, float ry, D3DCOLOR col) {
        const int kSeg = 16;
        for (int i = 0; i < kSeg; ++i) {
            const float a0 = 3.42f + (2.58f * static_cast<float>(i)) / static_cast<float>(kSeg);
            const float a1 = 3.42f + (2.58f * static_cast<float>(i + 1)) / static_cast<float>(kSeg);
            m_renderer.DrawLine2D(x + cosf(a0) * rx * 0.96f, y + sinf(a0) * ry * 0.94f,
                                  x + cosf(a1) * rx * 0.96f, y + sinf(a1) * ry * 0.94f,
                                  WithAlpha(col, 120u), WithAlpha(col, 40u));
        }
    }

    void PadGripTexture(float x, float y, float rx, float ry, D3DCOLOR col) {
        for (int row = 0; row < 3; ++row) {
            for (int c = 0; c < 3; ++c) {
                const float dx = (static_cast<float>(c) - 1.0f) * rx * 0.30f;
                const float dy = (static_cast<float>(row) - 1.0f) * ry * 0.16f;
                m_renderer.DrawCircleSolid(x + dx, y + dy, rx * 0.035f, col, col, 8);
            }
        }
    }

    void DrawPadFaceShape(int shape, float x, float y, float r, D3DCOLOR col, D3DCOLOR bg) {
        if (shape == 0) { // Cruz
            for (int k = -1; k <= 1; ++k) {
                const float o = static_cast<float>(k) * r * 0.075f;
                m_renderer.DrawLine2D(x - r * 0.40f + o, y - r * 0.40f - o,
                                      x + r * 0.40f + o, y + r * 0.40f - o, col, col);
                m_renderer.DrawLine2D(x - r * 0.40f + o, y + r * 0.40f - o,
                                      x + r * 0.40f + o, y - r * 0.40f - o, col, col);
            }
        } else if (shape == 1) { // Circulo
            m_renderer.DrawCircleSolid(x, y, r * 0.46f, col, col, 20);
            m_renderer.DrawCircleSolid(x, y, r * 0.30f, bg, bg, 20);
        } else if (shape == 2) { // Cuadrado
            m_renderer.DrawRectSolid(x - r * 0.35f, y - r * 0.35f, r * 0.70f, r * 0.70f, col);
            m_renderer.DrawRectSolid(x - r * 0.23f, y - r * 0.23f, r * 0.46f, r * 0.46f, bg);
        } else { // Triangulo
            for (int k = -1; k <= 1; ++k) {
                const float o = static_cast<float>(k) * r * 0.055f;
                m_renderer.DrawLine2D(x, y - r * 0.46f + o,
                                      x + r * 0.44f, y + r * 0.34f + o, col, col);
                m_renderer.DrawLine2D(x + r * 0.44f, y + r * 0.34f + o,
                                      x - r * 0.44f, y + r * 0.34f + o, col, col);
                m_renderer.DrawLine2D(x - r * 0.44f, y + r * 0.34f + o,
                                      x, y - r * 0.46f + o, col, col);
            }
        }
    }

    void DrawCenterGlyph(int kind, float x, float y, float r, bool on, D3DCOLOR accent) {
        const D3DCOLOR fill = on ? D3DCOLOR_ARGB(255, 238, 255, 214) : D3DCOLOR_ARGB(235, 26, 48, 30);
        const D3DCOLOR ink  = on ? g_colTextDark : accent;
        if (kind == 3) { // Start: pastilla pequena, como en GameCube/N64.
            m_renderer.DrawBeveledPanel(x - r * 2.0f, y - r * 0.62f, r * 4.0f, r * 1.24f,
                                        r * 0.24f, r * 0.24f, fill, fill,
                                        WithAlpha(accent, 220u), g_colPanelSheen);
            m_renderer.DrawText(x, y - 4.0f * (r * 0.085f), r * 0.085f, ink,
                                "START", TEXT_ALIGN_CENTER, false);
            return;
        }
        m_renderer.DrawCircleGlow(x, y, r * 2.0f, WithAlpha(accent, on ? 150u : 55u));
        m_renderer.DrawCircleSolid(x, y, r, fill, WithAlpha(accent, 220u), 20);
        if (kind == 0) { // Xbox X
            m_renderer.DrawLine2D(x - r * 0.48f, y - r * 0.48f, x + r * 0.48f, y + r * 0.48f, ink, ink);
            m_renderer.DrawLine2D(x - r * 0.48f, y + r * 0.48f, x + r * 0.48f, y - r * 0.48f, ink, ink);
        } else if (kind == 1) { // PS
            m_renderer.DrawText(x, y - 4.2f * (r * 0.12f), r * 0.12f, ink, "PS", TEXT_ALIGN_CENTER, false);
        } else if (kind == 2) { // Home
            m_renderer.DrawLine2D(x - r * 0.50f, y + r * 0.04f, x, y - r * 0.44f, ink, ink);
            m_renderer.DrawLine2D(x, y - r * 0.44f, x + r * 0.50f, y + r * 0.04f, ink, ink);
            m_renderer.DrawLine2D(x - r * 0.34f, y + r * 0.02f, x - r * 0.34f, y + r * 0.42f, ink, ink);
            m_renderer.DrawLine2D(x + r * 0.34f, y + r * 0.02f, x + r * 0.34f, y + r * 0.42f, ink, ink);
            m_renderer.DrawLine2D(x - r * 0.34f, y + r * 0.42f, x + r * 0.34f, y + r * 0.42f, ink, ink);
        } else { // Punto generico
            m_renderer.DrawCircleSolid(x, y, r * 0.34f, ink, ink, 12);
        }
    }

    static D3DCOLOR PadScaleColor(D3DCOLOR c, float f) {
        int r = static_cast<int>(((c >> 16) & 0xFF) * f);
        int g = static_cast<int>(((c >> 8) & 0xFF) * f);
        int b = static_cast<int>((c & 0xFF) * f);
        if (r < 0) r = 0; if (r > 255) r = 255;
        if (g < 0) g = 0; if (g > 255) g = 255;
        if (b < 0) b = 0; if (b > 255) b = 255;
        return D3DCOLOR_ARGB(255, r, g, b);
    }

    void PadFillEllipse(float x, float y, float rx, float ry, D3DCOLOR fill) {
        m_renderer.DrawEllipseSolid(x, y, rx, ry, fill, fill, 34);
    }

    void PadArc(float x, float y, float rx, float ry,
                float a0, float a1, D3DCOLOR col, int segs) {
        if (segs < 2) segs = 2;
        float px = x + cosf(a0) * rx;
        float py = y + sinf(a0) * ry;
        for (int i = 1; i <= segs; ++i) {
            const float a = a0 + (a1 - a0) * (static_cast<float>(i) / static_cast<float>(segs));
            const float nx = x + cosf(a) * rx;
            const float ny = y + sinf(a) * ry;
            m_renderer.DrawLine2D(px, py, nx, ny, col, col);
            px = nx; py = ny;
        }
    }

    struct PadPt { float x, y; };

    static D3DCOLOR PadLerpColor(D3DCOLOR a, D3DCOLOR b, float t) {
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        const int aa = static_cast<int>((a >> 24) & 0xFF);
        const int ar = static_cast<int>((a >> 16) & 0xFF);
        const int ag = static_cast<int>((a >> 8) & 0xFF);
        const int ab = static_cast<int>(a & 0xFF);
        const int ba = static_cast<int>((b >> 24) & 0xFF);
        const int br = static_cast<int>((b >> 16) & 0xFF);
        const int bg = static_cast<int>((b >> 8) & 0xFF);
        const int bb = static_cast<int>(b & 0xFF);
        return D3DCOLOR_ARGB(
            aa + static_cast<int>((ba - aa) * t),
            ar + static_cast<int>((br - ar) * t),
            ag + static_cast<int>((bg - ag) * t),
            ab + static_cast<int>((bb - ab) * t));
    }

    static bool PadInsideEllipse(float x, float y, float cx, float cy, float rx, float ry) {
        const float dx = (x - cx) / rx;
        const float dy = (y - cy) / ry;
        return (dx * dx + dy * dy) < 0.992f;
    }

    // Cuerpo de mando: relleno solido sin costuras + contorno exterior por
    // arcos (cada lobulo dibuja solo la parte que no queda dentro de otro).
    void PadLobedBody(float cx, float cy, float ch,
                      float glx, float gly, float glrx, float glry,
                      float grx, float gry, float grrx, float grry,
                      float brx, float bry, D3DCOLOR accent,
                      bool hasHump = false, float hx = 0.0f, float hy = 0.0f,
                      float hrx = 0.0f, float hry = 0.0f) {
        const D3DCOLOR fill = PadScaleColor(g_colPanelTop, 0.78f);
        const D3DCOLOR rim  = WithAlpha(g_colPanelEdge, 240u);
        const D3DCOLOR hi   = PadScaleColor(g_colPanelTop, 1.30f);
        const float by = cy - 0.04f * ch;

        struct Lobe { float x, y, rx, ry; };
        Lobe lobes[4];
        int lobeCount = 0;
        lobes[lobeCount].x = cx + glx; lobes[lobeCount].y = cy + gly;
        lobes[lobeCount].rx = glrx;    lobes[lobeCount].ry = glry; ++lobeCount;
        lobes[lobeCount].x = cx + grx; lobes[lobeCount].y = cy + gry;
        lobes[lobeCount].rx = grrx;    lobes[lobeCount].ry = grry; ++lobeCount;
        lobes[lobeCount].x = cx;       lobes[lobeCount].y = by;
        lobes[lobeCount].rx = brx;     lobes[lobeCount].ry = bry; ++lobeCount;
        if (hasHump) {
            lobes[lobeCount].x = cx + hx; lobes[lobeCount].y = cy + hy;
            lobes[lobeCount].rx = hrx;    lobes[lobeCount].ry = hry; ++lobeCount;
        }

        m_renderer.DrawEllipseSolid(cx, cy + ch * 0.11f, brx * 1.06f, bry * 1.22f,
                                    D3DCOLOR_ARGB(90, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 32);

        for (int li = 0; li < lobeCount; ++li) {
            PadFillEllipse(lobes[li].x, lobes[li].y, lobes[li].rx, lobes[li].ry, fill);
        }

        // Brillo y sombra interior suaves (siempre dentro del cuerpo central).
        m_renderer.DrawEllipseSolid(cx, by - bry * 0.32f, brx * 0.74f, bry * 0.30f,
                                    WithAlpha(hi, 80u), WithAlpha(hi, 0u), 24);
        m_renderer.DrawEllipseSolid(cx, by + bry * 0.52f, brx * 0.58f, bry * 0.26f,
                                    D3DCOLOR_ARGB(70, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 22);

        // Contorno exterior: cada lobulo dibuja sus tramos no cubiertos.
        const int seg = 64;
        for (int li = 0; li < lobeCount; ++li) {
            bool keep[64];
            for (int i = 0; i < seg; ++i) {
                const float a = (6.28318530718f * static_cast<float>(i)) / static_cast<float>(seg);
                const float x = lobes[li].x + cosf(a) * lobes[li].rx;
                const float y = lobes[li].y + sinf(a) * lobes[li].ry;
                keep[i] = true;
                for (int oj = 0; oj < lobeCount; ++oj) {
                    if (oj == li) continue;
                    if (PadInsideEllipse(x, y, lobes[oj].x, lobes[oj].y,
                                         lobes[oj].rx, lobes[oj].ry)) {
                        keep[i] = false;
                        break;
                    }
                }
            }
            for (int i = 0; i < seg; ++i) {
                const int j = (i + 1) % seg;
                if (!keep[i] || !keep[j]) continue;
                const float a0 = (6.28318530718f * static_cast<float>(i)) / static_cast<float>(seg);
                const float a1 = (6.28318530718f * static_cast<float>(i + 1)) / static_cast<float>(seg);
                m_renderer.DrawLine2D(lobes[li].x + cosf(a0) * lobes[li].rx,
                                      lobes[li].y + sinf(a0) * lobes[li].ry,
                                      lobes[li].x + cosf(a1) * lobes[li].rx,
                                      lobes[li].y + sinf(a1) * lobes[li].ry,
                                      rim, rim);
            }
        }

        PadTopHighlight(cx, by, brx * 0.94f, bry * 0.92f, accent);
    }

    void PadFillPolygon(const PadPt* pts, int n, D3DCOLOR top, D3DCOLOR bot) {
        if (!pts || n < 3) return;
        float minY = pts[0].y, maxY = pts[0].y;
        for (int i = 1; i < n; ++i) {
            if (pts[i].y < minY) minY = pts[i].y;
            if (pts[i].y > maxY) maxY = pts[i].y;
        }
        if (maxY <= minY) return;
        for (float y = minY; y <= maxY; y += 2.0f) {
            float xs[40];
            int count = 0;
            for (int i = 0; i < n; ++i) {
                const PadPt& a = pts[i];
                const PadPt& b = pts[(i + 1) % n];
                if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
                    const float t = (y - a.y) / (b.y - a.y);
                    if (count < 40) xs[count++] = a.x + t * (b.x - a.x);
                }
            }
            for (int i = 1; i < count; ++i) {
                const float key = xs[i];
                int j = i - 1;
                while (j >= 0 && xs[j] > key) {
                    xs[j + 1] = xs[j];
                    --j;
                }
                xs[j + 1] = key;
            }
            const float t = (y - minY) / (maxY - minY);
            const D3DCOLOR col = PadLerpColor(top, bot, t);
            for (int i = 0; i + 1 < count; i += 2) {
                if (xs[i + 1] > xs[i]) {
                    m_renderer.DrawRectSolid(xs[i], y, xs[i + 1] - xs[i], 2.2f, col);
                }
            }
        }
    }

    // Silueta frontal 1:1 por familia (mitad derecha + espejo). Los puntos
    // estan normalizados sobre cw/ch y siguen las proporciones reales.
    void PadSilhouetteBody(int style, float cx, float cy, float cw, float ch, D3DCOLOR accent) {
        PadPt right[32];
        int rn = 0;
        #define PAD_R(xv, yv) do { right[rn].x = cx + (xv) * cw; right[rn].y = cy + (yv) * ch; ++rn; } while (0)

        switch (style) {
            case 0: // Xbox 360 / Xbox One / generico
                PAD_R( 0.00f, -0.40f); PAD_R( 0.06f, -0.39f); PAD_R( 0.10f, -0.34f);
                PAD_R( 0.20f, -0.31f); PAD_R( 0.32f, -0.28f); PAD_R( 0.41f, -0.20f);
                PAD_R( 0.46f, -0.08f); PAD_R( 0.47f,  0.06f); PAD_R( 0.45f,  0.20f);
                PAD_R( 0.40f,  0.34f); PAD_R( 0.33f,  0.45f); PAD_R( 0.26f,  0.50f);
                PAD_R( 0.20f,  0.47f); PAD_R( 0.17f,  0.38f); PAD_R( 0.15f,  0.26f);
                PAD_R( 0.14f,  0.14f); PAD_R( 0.10f,  0.06f); PAD_R( 0.05f,  0.03f);
                PAD_R( 0.00f,  0.02f);
                break;

            case 1: // PlayStation 1-5
                PAD_R( 0.00f, -0.30f); PAD_R( 0.20f, -0.30f); PAD_R( 0.32f, -0.29f);
                PAD_R( 0.41f, -0.24f); PAD_R( 0.46f, -0.14f); PAD_R( 0.47f, -0.02f);
                PAD_R( 0.46f,  0.10f); PAD_R( 0.43f,  0.24f); PAD_R( 0.38f,  0.36f);
                PAD_R( 0.31f,  0.45f); PAD_R( 0.25f,  0.47f); PAD_R( 0.20f,  0.43f);
                PAD_R( 0.17f,  0.32f); PAD_R( 0.16f,  0.18f); PAD_R( 0.15f,  0.06f);
                PAD_R( 0.09f,  0.02f); PAD_R( 0.00f,  0.00f);
                break;

            case 2: // Switch Pro
                PAD_R( 0.00f, -0.30f); PAD_R( 0.26f, -0.30f); PAD_R( 0.38f, -0.27f);
                PAD_R( 0.44f, -0.18f); PAD_R( 0.45f, -0.04f); PAD_R( 0.44f,  0.10f);
                PAD_R( 0.40f,  0.24f); PAD_R( 0.35f,  0.36f); PAD_R( 0.29f,  0.44f);
                PAD_R( 0.24f,  0.42f); PAD_R( 0.21f,  0.32f); PAD_R( 0.19f,  0.18f);
                PAD_R( 0.17f,  0.05f); PAD_R( 0.09f,  0.01f); PAD_R( 0.00f,  0.00f);
                break;

            case 3: // GameCube
                PAD_R( 0.00f, -0.40f); PAD_R( 0.07f, -0.39f); PAD_R( 0.12f, -0.34f);
                PAD_R( 0.20f, -0.31f); PAD_R( 0.32f, -0.27f); PAD_R( 0.40f, -0.18f);
                PAD_R( 0.45f, -0.06f); PAD_R( 0.47f,  0.08f); PAD_R( 0.46f,  0.22f);
                PAD_R( 0.42f,  0.35f); PAD_R( 0.36f,  0.46f); PAD_R( 0.29f,  0.50f);
                PAD_R( 0.23f,  0.47f); PAD_R( 0.20f,  0.36f); PAD_R( 0.18f,  0.23f);
                PAD_R( 0.16f,  0.09f); PAD_R( 0.10f,  0.02f); PAD_R( 0.00f,  0.00f);
                break;

            case 4: // Wii Classic / Wii U Pro
                PAD_R( 0.00f, -0.24f); PAD_R( 0.30f, -0.24f); PAD_R( 0.40f, -0.22f);
                PAD_R( 0.44f, -0.14f); PAD_R( 0.44f,  0.06f); PAD_R( 0.42f,  0.18f);
                PAD_R( 0.36f,  0.24f); PAD_R( 0.28f,  0.25f); PAD_R( 0.20f,  0.22f);
                PAD_R( 0.12f,  0.20f); PAD_R( 0.00f,  0.20f);
                break;

            default:
                PAD_R( 0.00f, -0.41f); PAD_R( 0.46f, -0.04f); PAD_R( 0.25f,  0.46f);
                PAD_R( 0.00f,  0.02f);
                break;
        }
        #undef PAD_R

        PadPt poly[64];
        int pn = 0;
        for (int i = 0; i < rn; ++i) poly[pn++] = right[i];
        for (int i = rn - 2; i >= 1; --i) {
            poly[pn].x = 2.0f * cx - right[i].x;
            poly[pn].y = right[i].y;
            ++pn;
        }

        PadPt shadow[64];
        for (int i = 0; i < pn; ++i) {
            shadow[i].x = poly[i].x;
            shadow[i].y = poly[i].y + 3.0f;
        }
        PadFillPolygon(shadow, pn, D3DCOLOR_ARGB(90, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0));

        const D3DCOLOR topCol = PadScaleColor(g_colPanelTop, 2.00f);
        const D3DCOLOR botCol = PadScaleColor(g_colPanelBot, 0.95f);
        PadFillPolygon(poly, pn, topCol, botCol);

        // Brillo superior y sombra inferior suaves para dar volumen.
        const float glossY = (style == 4) ? (cy - 0.18f * ch) : (cy - 0.28f * ch);
        const float shadeY = (style == 4) ? (cy + 0.18f * ch) : (cy + 0.32f * ch);
        m_renderer.DrawEllipseSolid(cx, glossY, 0.24f * cw, 0.070f * ch,
                                    D3DCOLOR_ARGB(70, 205, 255, 205), D3DCOLOR_ARGB(0, 205, 255, 205), 22);
        m_renderer.DrawEllipseSolid(cx, shadeY, 0.26f * cw, 0.080f * ch,
                                    D3DCOLOR_ARGB(75, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 22);

        const D3DCOLOR rim = PadScaleColor(g_colPanelEdge, 1.15f);
        for (int i = 0; i < pn; ++i) {
            const int j = (i + 1) % pn;
            m_renderer.DrawLine2D(poly[i].x, poly[i].y, poly[j].x, poly[j].y, rim, rim);
            m_renderer.DrawLine2D(poly[i].x + 1.0f, poly[i].y, poly[j].x + 1.0f, poly[j].y, rim, rim);
        }

        // Brillo de la mitad superior del contorno.
        const int hiSegs = (pn / 2 < 8) ? pn / 2 : 8;
        for (int i = 0; i < hiSegs; ++i) {
            const int j = (i + 1) % pn;
            m_renderer.DrawLine2D(poly[i].x, poly[i].y, poly[j].x, poly[j].y,
                                  WithAlpha(g_colTextLight, 95u), WithAlpha(g_colTextLight, 20u));
        }
        (void)accent;
    }

    void PadCalloutLR(float ax, float ay, float bx, float by, const char* text,
                      D3DCOLOR col, bool toRight, float u) {
        const float scale = ClampF(1.02f * u, 0.60f, 1.24f);
        m_renderer.DrawCircleSolid(ax, ay, 2.8f * u, col, col, 10);
        m_renderer.DrawLine2D(ax, ay, bx, by, WithAlpha(col, 170u), WithAlpha(col, 170u));
        const float tick = 9.0f * u;
        const float ex = bx + (toRight ? tick : -tick);
        m_renderer.DrawLine2D(bx, by, ex, by, WithAlpha(col, 220u), WithAlpha(col, 70u));
        m_renderer.DrawText(toRight ? ex + 5.0f * u : ex - 5.0f * u, by - 4.0f * scale,
                            scale, col, text,
                            toRight ? TEXT_ALIGN_LEFT : TEXT_ALIGN_RIGHT, false);
    }

    void PadCalloutTB(float ax, float ay, float bx, float by, const char* text,
                      D3DCOLOR col, bool below, float u) {
        const float scale = ClampF(1.02f * u, 0.60f, 1.24f);
        m_renderer.DrawCircleSolid(ax, ay, 2.8f * u, col, col, 10);
        m_renderer.DrawLine2D(ax, ay, bx, by, WithAlpha(col, 170u), WithAlpha(col, 170u));
        const float tick = 8.0f * u;
        const float ey = by + (below ? tick : -tick);
        m_renderer.DrawLine2D(bx, by, bx, ey, WithAlpha(col, 220u), WithAlpha(col, 70u));
        m_renderer.DrawText(bx, below ? ey + 3.0f * u : ey - 11.0f * u,
                            scale, col, text, TEXT_ALIGN_CENTER, false);
    }

    // Etiquetas tecnicas alrededor del mando, al estilo de los diagramas de
    // referencia (linea fina + punto + texto corto).
    void DrawPadCallouts(PadDiagramLayout layout, float cx, float cy, float cw, float ch, float u) {
        const D3DCOLOR cStick = g_colTextLight;
        const D3DCOLOR cFace  = g_colLimeTop;
        const D3DCOLOR cSpec  = D3DCOLOR_ARGB(255, 255, 208, 92);
        const float leftX  = cx - 0.545f * cw;
        const float rightX = cx + 0.545f * cw;
        const float topY   = cy - 0.66f * ch;
        const float botY   = cy + 0.57f * ch;

        switch (layout) {
            case PAD_LAYOUT_XBOX360:
            case PAD_LAYOUT_XBOXONE:
            case PAD_LAYOUT_GENERIC:
                PadCalloutLR(cx - 0.27f * cw, cy - 0.09f * ch, leftX, cy - 0.18f * ch, "STICK L", cStick, false, u);
                PadCalloutLR(cx - 0.13f * cw, cy + 0.17f * ch, leftX, cy + 0.20f * ch, "DPAD", cStick, false, u);
                PadCalloutLR(cx + 0.28f * cw, cy - 0.04f * ch, rightX, cy - 0.10f * ch, "ABXY", cFace, true, u);
                PadCalloutLR(cx + 0.15f * cw, cy + 0.12f * ch, rightX, cy + 0.16f * ch, "STICK R", cStick, true, u);
                PadCalloutTB(cx, cy - 0.10f * ch, cx - 0.10f * cw, topY, "GUIA", cSpec, false, u);
                break;

            case PAD_LAYOUT_PLAYSTATION:
            case PAD_LAYOUT_PLAYSTATION4:
            case PAD_LAYOUT_PLAYSTATION5:
                PadCalloutLR(cx - 0.26f * cw, cy - 0.10f * ch, leftX, cy - 0.12f * ch, "DPAD", cStick, false, u);
                PadCalloutLR(cx - 0.15f * cw, cy + 0.17f * ch, leftX, cy + 0.20f * ch, "STICK L", cStick, false, u);
                PadCalloutLR(cx + 0.26f * cw, cy - 0.10f * ch, rightX, cy - 0.12f * ch, "BOTONES", cFace, true, u);
                PadCalloutLR(cx + 0.15f * cw, cy + 0.17f * ch, rightX, cy + 0.20f * ch, "STICK R", cStick, true, u);
                if (layout == PAD_LAYOUT_PLAYSTATION4 || layout == PAD_LAYOUT_PLAYSTATION5) {
                    PadCalloutTB(cx, cy - 0.185f * ch, cx - 0.08f * cw, topY, "TOUCHPAD", cSpec, false, u);
                } else {
                    PadCalloutTB(cx, cy + 0.045f * ch, cx + 0.06f * cw, botY, "SELECT/START", cSpec, true, u);
                }
                break;

            case PAD_LAYOUT_SWITCH:
                PadCalloutLR(cx - 0.27f * cw, cy - 0.10f * ch, leftX, cy - 0.12f * ch, "STICK L", cStick, false, u);
                PadCalloutLR(cx - 0.10f * cw, cy + 0.17f * ch, leftX, cy + 0.20f * ch, "DPAD", cStick, false, u);
                PadCalloutLR(cx + 0.27f * cw, cy - 0.10f * ch, rightX, cy - 0.12f * ch, "ABXY", cFace, true, u);
                PadCalloutLR(cx + 0.10f * cw, cy + 0.17f * ch, rightX, cy + 0.20f * ch, "STICK R", cStick, true, u);
                PadCalloutTB(cx, cy + 0.045f * ch, cx + 0.10f * cw, botY, "HOME / CAPTURA", cSpec, true, u);
                break;

            case PAD_LAYOUT_GAMECUBE:
                PadCalloutLR(cx - 0.28f * cw, cy - 0.06f * ch, leftX, cy - 0.08f * ch, "STICK", cStick, false, u);
                PadCalloutLR(cx - 0.16f * cw, cy + 0.20f * ch, leftX, cy + 0.22f * ch, "DPAD", cStick, false, u);
                PadCalloutLR(cx + 0.275f * cw, cy + 0.00f * ch, rightX, cy + 0.02f * ch, "A / B", cFace, true, u);
                PadCalloutLR(cx + 0.13f * cw, cy + 0.17f * ch, rightX, cy + 0.20f * ch, "C-STICK", cSpec, true, u);
                PadCalloutTB(cx, cy - 0.10f * ch, cx - 0.08f * cw, topY, "START", cSpec, false, u);
                PadCalloutTB(cx, cy + 0.32f * ch, cx + 0.12f * cw, botY, "Z", cSpec, true, u);
                break;

            case PAD_LAYOUT_NINTENDO_CLASSIC:
                PadCalloutLR(cx - 0.24f * cw, cy - 0.02f * ch, leftX, cy - 0.04f * ch, "STICK L", cStick, false, u);
                PadCalloutLR(cx - 0.13f * cw, cy + 0.17f * ch, leftX, cy + 0.20f * ch, "DPAD", cStick, false, u);
                PadCalloutLR(cx + 0.28f * cw, cy + 0.14f * ch, rightX, cy + 0.16f * ch, "ABXY", cFace, true, u);
                PadCalloutLR(cx + 0.16f * cw, cy - 0.08f * ch, rightX, cy - 0.10f * ch, "STICK R", cStick, true, u);
                PadCalloutTB(cx, cy + 0.045f * ch, cx + 0.06f * cw, botY, "HOME", cSpec, true, u);
                break;

            case PAD_LAYOUT_N64:
                PadCalloutLR(cx - 0.27f * cw, cy + 0.02f * ch, leftX, cy + 0.02f * ch, "DPAD", cStick, false, u);
                PadCalloutTB(cx, cy + 0.02f * ch, cx - 0.06f * cw, topY, "STICK", cStick, false, u);
                PadCalloutLR(cx + 0.25f * cw, cy + 0.01f * ch, rightX, cy + 0.01f * ch, "A / B", cFace, true, u);
                PadCalloutLR(cx + 0.31f * cw, cy + 0.17f * ch, rightX, cy + 0.20f * ch, "C-BTNS", cSpec, true, u);
                PadCalloutTB(cx, cy + 0.32f * ch, cx + 0.10f * cw, botY, "Z", cSpec, true, u);
                break;

            case PAD_LAYOUT_WIIMOTE:
                PadCalloutLR(cx, cy - 0.27f * ch, leftX, cy - 0.30f * ch, "DPAD", cStick, false, u);
                PadCalloutLR(cx, cy - 0.12f * ch, leftX, cy - 0.12f * ch, "A", cFace, false, u);
                PadCalloutLR(cx + 0.34f * cw, cy + 0.14f * ch, rightX, cy + 0.16f * ch, "NUNCHUK", cSpec, true, u);
                PadCalloutLR(cx + 0.34f * cw, cy + 0.27f * ch, rightX, cy + 0.30f * ch, "C / Z", cSpec, true, u);
                PadCalloutTB(cx, cy + 0.38f * ch, cx - 0.10f * cw, botY, "B", cFace, true, u);
                break;
        }
    }

    // Dibuja el mando segun su familia. highlight: 0..16 = destino de remapeo
    // resaltado, 17..20 = eje del asistente (LX/LY/RX/RY), -1 = ninguno.
    void DrawPadDiagram(PadDiagramLayout layout, float cx, float cy, float cw, float ch,
                        WORD btns, BYTE lt, BYTE rt,
                        short lx, short ly, short rx, short ry,
                        int highlight, float u) {
        struct FBtn {
            float dx, dy;
            WORD mask;
            const char* label;
            D3DCOLOR off, on;
            float rscale;
            int shape;
            FBtn()
                : dx(0.0f), dy(0.0f), mask(0u), label(""), off(0), on(0),
                  rscale(1.0f), shape(0) {}
            FBtn(float dx_, float dy_, WORD mask_, const char* label_,
                 D3DCOLOR off_, D3DCOLOR on_, float rscale_, int shape_)
                : dx(dx_), dy(dy_), mask(mask_), label(label_), off(off_), on(on_),
                  rscale(rscale_), shape(shape_) {}
        };

        enum BodyStyle {
            BODY_XBOX = 0, BODY_PS, BODY_SWITCH, BODY_GC,
            BODY_CLASSIC, BODY_N64, BODY_WII, BODY_GENERIC
        };

        BodyStyle body = BODY_GENERIC;
        FBtn faces[4];

        float lstickX = -0.27f, lstickY = -0.08f, lstickR = cw * 0.078f;
        float rstickX =  0.15f, rstickY =  0.12f, rstickR = cw * 0.078f;
        float dpadX   = -0.13f, dpadY   =  0.17f, dpadR   = cw * 0.062f;
        float faceCX  =  0.28f, faceCY  = -0.04f, faceS   = cw * 0.070f;

        bool hasLStick = true, hasRStick = true, hasDpad = true, hasFaces = true;
        bool touchpad = false, lightbar = false, cstick = false;
        bool capture = false, share = false, wiiRemote = false;

        const char* trigL = "LT";
        const char* trigR = "RT";
        const char* bumpL = "LB";
        const char* bumpR = "RB";
        const char* midL  = MText(MT_PROMPT_BACK);
        const char* midC  = "GUIDE";
        const char* midR  = "START";
        int guideKind = 0;

        const D3DCOLOR kGreenOff  = D3DCOLOR_ARGB(205,  34, 122,  34);
        const D3DCOLOR kGreenOn   = D3DCOLOR_ARGB(255, 100, 255,  75);
        const D3DCOLOR kRedOff    = D3DCOLOR_ARGB(205, 130,  28,  28);
        const D3DCOLOR kRedOn     = D3DCOLOR_ARGB(255, 255,  82,  70);
        const D3DCOLOR kBlueOff   = D3DCOLOR_ARGB(205,  24,  76, 146);
        const D3DCOLOR kBlueOn    = D3DCOLOR_ARGB(255,  88, 182, 255);
        const D3DCOLOR kYellowOff = D3DCOLOR_ARGB(205, 142, 116,  20);
        const D3DCOLOR kYellowOn  = D3DCOLOR_ARGB(255, 255, 228,  62);
        const D3DCOLOR kGreyOff   = D3DCOLOR_ARGB(215,  52,  62,  54);
        const D3DCOLOR kGreyOn    = D3DCOLOR_ARGB(255, 198, 240,  48);
        const D3DCOLOR kDarkOff   = D3DCOLOR_ARGB(230,  30,  40,  34);

        D3DCOLOR accent = g_colLimeTop;

        switch (layout) {
            case PAD_LAYOUT_XBOX360:
            case PAD_LAYOUT_XBOXONE:
                body = BODY_XBOX;
                lstickX = -0.27f; lstickY = -0.09f;
                rstickX =  0.15f; rstickY =  0.12f;
                dpadX   = -0.13f; dpadY   =  0.17f;
                faceCX  =  0.28f; faceCY  = -0.04f;
                trigL = "LT"; trigR = "RT"; bumpL = "LB"; bumpR = "RB";
                midL = "VIEW"; midC = "XBOX"; midR = "MENU";
                guideKind = 0;
                accent = D3DCOLOR_ARGB(255, 120, 225, 70);
                if (layout == PAD_LAYOUT_XBOXONE) share = true;
                faces[0] = FBtn(  0.0f,  faceS, XINPUT_GAMEPAD_A, "A", kGreenOff,  kGreenOn,  1.00f, 0 );
                faces[1] = FBtn(  faceS, 0.0f, XINPUT_GAMEPAD_B, "B", kRedOff,    kRedOn,    1.00f, 0 );
                faces[2] = FBtn( -faceS, 0.0f, XINPUT_GAMEPAD_X, "X", kBlueOff,   kBlueOn,   1.00f, 0 );
                faces[3] = FBtn(  0.0f, -faceS, XINPUT_GAMEPAD_Y, "Y", kYellowOff, kYellowOn, 1.00f, 0 );
                break;

            case PAD_LAYOUT_PLAYSTATION:
            case PAD_LAYOUT_PLAYSTATION4:
            case PAD_LAYOUT_PLAYSTATION5:
                body = BODY_PS;
                lstickX = -0.15f; lstickY = 0.17f;
                rstickX =  0.15f; rstickY = 0.17f;
                dpadX   = -0.26f; dpadY   = -0.10f;
                faceCX  =  0.26f; faceCY  = -0.10f;
                faceS   = cw * 0.072f;
                trigL = "L2"; trigR = "R2"; bumpL = "L1"; bumpR = "R1";
                midL = "SELECT"; midC = "PS"; midR = "START";
                guideKind = 1;
                accent = D3DCOLOR_ARGB(255, 95, 160, 255);
                if (layout == PAD_LAYOUT_PLAYSTATION4) {
                    touchpad = true; lightbar = true;
                    midL = "SHARE"; midR = "OPTIONS";
                } else if (layout == PAD_LAYOUT_PLAYSTATION5) {
                    touchpad = true; lightbar = true;
                    midL = "CREATE"; midR = "OPTIONS";
                }
                faces[0] = FBtn(  0.0f,  faceS, XINPUT_GAMEPAD_A, "X", D3DCOLOR_ARGB(255,  80, 140, 255), D3DCOLOR_ARGB(255, 150, 205, 255), 1.00f, 0 );
                faces[1] = FBtn(  faceS, 0.0f, XINPUT_GAMEPAD_B, "O", D3DCOLOR_ARGB(255, 235,  85,  85), D3DCOLOR_ARGB(255, 255, 145, 135), 1.00f, 1 );
                faces[2] = FBtn( -faceS, 0.0f, XINPUT_GAMEPAD_X, "S", D3DCOLOR_ARGB(255, 235, 105, 205), D3DCOLOR_ARGB(255, 255, 170, 240), 1.00f, 2 );
                faces[3] = FBtn(  0.0f, -faceS, XINPUT_GAMEPAD_Y, "T", D3DCOLOR_ARGB(255, 110, 225, 145), D3DCOLOR_ARGB(255, 165, 255, 185), 1.00f, 3 );
                break;

            case PAD_LAYOUT_SWITCH:
                body = BODY_SWITCH;
                lstickX = -0.27f; lstickY = -0.10f;
                rstickX =  0.10f; rstickY =  0.17f;
                dpadX   = -0.10f; dpadY   =  0.17f;
                faceCX  =  0.27f; faceCY  = -0.10f;
                faceS   = cw * 0.070f;
                trigL = "ZL"; trigR = "ZR"; bumpL = "L"; bumpR = "R";
                midL = "-"; midC = "HOME"; midR = "+";
                guideKind = 2; capture = true;
                accent = D3DCOLOR_ARGB(255, 235, 80, 80);
                faces[0] = FBtn(  0.0f,  faceS, XINPUT_GAMEPAD_A, "B", kDarkOff, kGreyOn, 1.00f, 0 );
                faces[1] = FBtn(  faceS, 0.0f, XINPUT_GAMEPAD_B, "A", kDarkOff, kGreyOn, 1.00f, 0 );
                faces[2] = FBtn(  0.0f, -faceS, XINPUT_GAMEPAD_X, "X", kDarkOff, kGreyOn, 1.00f, 0 );
                faces[3] = FBtn( -faceS, 0.0f, XINPUT_GAMEPAD_Y, "Y", kDarkOff, kGreyOn, 1.00f, 0 );
                break;

            case PAD_LAYOUT_GAMECUBE:
                body = BODY_GC;
                lstickX = -0.28f; lstickY = -0.06f;
                rstickX =  0.13f; rstickY =  0.17f; rstickR = cw * 0.052f;
                dpadX   = -0.16f; dpadY   =  0.20f;
                faceCX  =  0.22f; faceCY  =  0.00f;
                trigL = "L"; trigR = "R"; bumpL = "Z"; bumpR = "";
                midL = ""; midC = "START"; midR = "";
                guideKind = 3; cstick = true;
                accent = D3DCOLOR_ARGB(255, 150, 115, 235);
                faces[0] = FBtn(  0.055f * cw,  0.000f * ch, XINPUT_GAMEPAD_A, "A", kGreenOff,  kGreenOn,  1.38f, 0 );
                faces[1] = FBtn( -0.045f * cw,  0.070f * ch, XINPUT_GAMEPAD_X, "B", kRedOff,    kRedOn,    0.92f, 0 );
                faces[2] = FBtn(  0.115f * cw, -0.060f * ch, XINPUT_GAMEPAD_B, "X", kGreyOff,   kGreyOn,   0.88f, 0 );
                faces[3] = FBtn( -0.005f * cw, -0.090f * ch, XINPUT_GAMEPAD_Y, "Y", kGreyOff,   kGreyOn,   0.88f, 0 );
                break;

            case PAD_LAYOUT_NINTENDO_CLASSIC:
                body = BODY_CLASSIC;
                lstickX = -0.24f; lstickY = -0.02f;
                rstickX =  0.16f; rstickY = -0.08f;
                dpadX   = -0.13f; dpadY   =  0.17f;
                faceCX  =  0.28f; faceCY  =  0.14f;
                faceS   = cw * 0.060f;
                trigL = "ZL"; trigR = "ZR"; bumpL = "L"; bumpR = "R";
                midL = "-"; midC = "HOME"; midR = "+";
                guideKind = 2;
                accent = D3DCOLOR_ARGB(255, 120, 200, 255);
                faces[0] = FBtn(  0.0f,  faceS, XINPUT_GAMEPAD_A, "B", kYellowOff, kYellowOn, 1.00f, 0 );
                faces[1] = FBtn(  faceS, 0.0f, XINPUT_GAMEPAD_B, "A", kRedOff,    kRedOn,    1.00f, 0 );
                faces[2] = FBtn(  0.0f, -faceS, XINPUT_GAMEPAD_X, "X", kBlueOff,   kBlueOn,   1.00f, 0 );
                faces[3] = FBtn( -faceS, 0.0f, XINPUT_GAMEPAD_Y, "Y", kGreenOff,  kGreenOn,  1.00f, 0 );
                break;

            case PAD_LAYOUT_N64:
                body = BODY_N64;
                lstickX = 0.0f; lstickY = 0.02f; lstickR = cw * 0.086f;
                hasRStick = false;
                dpadX = -0.27f; dpadY = 0.02f; dpadR = cw * 0.058f;
                hasFaces = false;
                trigL = ""; trigR = ""; bumpL = "L"; bumpR = "R";
                midL = ""; midC = "START"; midR = "";
                guideKind = 3;
                accent = D3DCOLOR_ARGB(255, 225, 80, 65);
                break;

            case PAD_LAYOUT_WIIMOTE:
                body = BODY_WII;
                lstickX = 0.34f; lstickY = 0.14f; lstickR = cw * 0.060f;
                hasRStick = false;
                dpadX = 0.0f; dpadY = -0.27f; dpadR = cw * 0.050f;
                hasFaces = false;
                trigL = ""; trigR = ""; bumpL = ""; bumpR = "";
                midL = ""; midC = "HOME"; midR = "";
                guideKind = 2; wiiRemote = true;
                accent = D3DCOLOR_ARGB(255, 225, 240, 250);
                break;

            case PAD_LAYOUT_GENERIC:
            default:
                body = BODY_GENERIC;
                trigL = "L2"; trigR = "R2"; bumpL = "L1"; bumpR = "R1";
                midL = "SELECT"; midC = "HOME"; midR = "START";
                guideKind = 2;
                accent = g_colLimeTop;
                faces[0] = FBtn(  0.0f,  faceS, XINPUT_GAMEPAD_A, "A", kGreyOff, kGreyOn, 1.00f, 0 );
                faces[1] = FBtn(  faceS, 0.0f, XINPUT_GAMEPAD_B, "B", kGreyOff, kGreyOn, 1.00f, 0 );
                faces[2] = FBtn( -faceS, 0.0f, XINPUT_GAMEPAD_X, "X", kGreyOff, kGreyOn, 1.00f, 0 );
                faces[3] = FBtn(  0.0f, -faceS, XINPUT_GAMEPAD_Y, "Y", kGreyOff, kGreyOn, 1.00f, 0 );
                break;
        }

        const D3DCOLOR shellTop = g_colPanelTop;
        const D3DCOLOR shellBot = g_colPanelBot;
        const D3DCOLOR shellEdge = g_colPanelEdge;

        // ---- Cuerpo / silueta ----
        switch (body) {
            case BODY_XBOX:
            case BODY_GENERIC:
                PadSilhouetteBody(0, cx, cy, cw, ch, accent);
                PadGripTexture(cx - 0.31f * cw, cy + 0.25f * ch, 0.10f * cw, 0.18f * ch,
                               WithAlpha(shellEdge, 45u));
                PadGripTexture(cx + 0.31f * cw, cy + 0.25f * ch, 0.10f * cw, 0.18f * ch,
                               WithAlpha(shellEdge, 45u));
                break;

            case BODY_PS:
                PadSilhouetteBody(1, cx, cy, cw, ch, accent);
                break;

            case BODY_SWITCH:
                PadSilhouetteBody(2, cx, cy, cw, ch, accent);
                // Rieles Joy-Con: cian a la izquierda, rojo a la derecha.
                m_renderer.DrawBeveledPanel(cx - 0.435f * cw, cy - 0.18f * ch, 0.040f * cw, 0.36f * ch,
                                            3.0f * u, 3.0f * u,
                                            D3DCOLOR_ARGB(255, 45, 190, 210), D3DCOLOR_ARGB(255, 18, 110, 130),
                                            D3DCOLOR_ARGB(255, 120, 235, 245), g_colPanelSheen);
                m_renderer.DrawBeveledPanel(cx + 0.395f * cw, cy - 0.18f * ch, 0.040f * cw, 0.36f * ch,
                                            3.0f * u, 3.0f * u,
                                            D3DCOLOR_ARGB(255, 225, 70, 70), D3DCOLOR_ARGB(255, 120, 26, 26),
                                            D3DCOLOR_ARGB(255, 255, 130, 120), g_colPanelSheen);
                break;

            case BODY_GC:
                PadSilhouetteBody(3, cx, cy, cw, ch, accent);
                PadGripTexture(cx - 0.31f * cw, cy + 0.26f * ch, 0.11f * cw, 0.18f * ch,
                               WithAlpha(accent, 55u));
                PadGripTexture(cx + 0.31f * cw, cy + 0.26f * ch, 0.11f * cw, 0.18f * ch,
                               WithAlpha(accent, 55u));
                break;

            case BODY_CLASSIC:
                PadSilhouetteBody(4, cx, cy, cw, ch, accent);
                m_renderer.DrawLine2D(cx - 0.30f * cw, cy - 0.235f * ch, cx + 0.30f * cw, cy - 0.235f * ch,
                                      WithAlpha(accent, 130u), WithAlpha(accent, 30u));
                break;

            case BODY_N64:
                m_renderer.DrawBeveledPanel(cx - 0.37f * cw, cy - 0.12f * ch, 0.21f * cw, 0.56f * ch,
                                            8.0f * u, 8.0f * u, shellTop, shellBot, shellEdge, g_colPanelSheen);
                m_renderer.DrawBeveledPanel(cx + 0.16f * cw, cy - 0.12f * ch, 0.21f * cw, 0.56f * ch,
                                            8.0f * u, 8.0f * u, shellTop, shellBot, shellEdge, g_colPanelSheen);
                m_renderer.DrawBeveledPanel(cx - 0.10f * cw, cy - 0.22f * ch, 0.20f * cw, 0.68f * ch,
                                            8.0f * u, 8.0f * u, shellTop, shellBot, shellEdge, g_colPanelSheen);
                PadBodyEllipse(cx - 0.265f * cw, cy + 0.42f * ch, 0.105f * cw, 0.075f * ch,
                               shellTop, shellBot, shellEdge);
                PadBodyEllipse(cx + 0.265f * cw, cy + 0.42f * ch, 0.105f * cw, 0.075f * ch,
                               shellTop, shellBot, shellEdge);
                PadBodyEllipse(cx, cy + 0.44f * ch, 0.100f * cw, 0.080f * ch,
                               shellTop, shellBot, shellEdge);
                m_renderer.DrawLine2D(cx, cy - 0.20f * ch, cx, cy + 0.40f * ch,
                                      WithAlpha(accent, 150u), WithAlpha(accent, 40u));
                break;

            case BODY_WII:
                m_renderer.DrawBeveledPanel(cx - 0.10f * cw, cy - 0.46f * ch, 0.20f * cw, 0.84f * ch,
                                            10.0f * u, 10.0f * u, shellTop, shellBot, shellEdge, g_colPanelSheen);
                PadBodyEllipse(cx, cy + 0.40f * ch, 0.100f * cw, 0.060f * ch,
                               shellTop, shellBot, shellEdge);
                PadBodyEllipse(cx + 0.34f * cw, cy + 0.17f * ch, 0.105f * cw, 0.24f * ch,
                               shellTop, shellBot, shellEdge);
                // Altavoz del Wiimote.
                for (int i = -2; i <= 2; ++i) {
                    m_renderer.DrawCircleSolid(cx + static_cast<float>(i) * 0.018f * cw, cy + 0.02f * ch,
                                               0.0045f * cw, WithAlpha(g_colTextDim, 90u),
                                               WithAlpha(g_colTextDim, 90u), 6);
                }
                break;
        }

        // ---- Gatillos y bumpers ----
        if (body != BODY_WII) {
            float barY = cy - ch * 0.455f;
            if (body == BODY_PS || body == BODY_SWITCH) barY = cy - ch * 0.40f;
            if (body == BODY_CLASSIC) barY = cy - ch * 0.34f;
            if (body == BODY_N64)     barY = cy - ch * 0.31f;
            m_renderer.DrawBeveledPanel(cx - cw * 0.42f, barY, cw * 0.84f, ch * 0.09f,
                                        6.0f * u, 6.0f * u,
                                        PadScaleColor(g_colPanelTop, 0.80f),
                                        PadScaleColor(g_colPanelBot, 0.80f),
                                        WithAlpha(g_colPanelEdge, 140u), g_colPanelSheen);
        }
        const float trW = cw * 0.17f;
        const float trH = ch * 0.12f;
        float trY = cy - ch * 0.56f;
        if (body == BODY_CLASSIC) trY = cy - ch * 0.47f;
        if (body == BODY_N64)     trY = cy - ch * 0.38f;
        if (body == BODY_PS || body == BODY_SWITCH) trY = cy - ch * 0.47f;
        const float trLX = cx - cw * 0.36f;
        const float trRX = cx + cw * 0.19f;
        const float lblS = ClampF(1.10f * u, 0.66f, 1.55f);

        if (trigL && trigL[0]) {
            const bool ltHi = (highlight == 15);
            m_renderer.DrawBeveledPanel(trLX, trY, trW, trH, 3.0f * u, 3.0f * u,
                                        D3DCOLOR_ARGB(225, 10, 26, 14), D3DCOLOR_ARGB(235, 5, 14, 7),
                                        ltHi ? g_colLimeTop : g_colPanelEdge, g_colPanelSheen);
            if (lt > 0u) {
                m_renderer.DrawRectGrad(trLX + 2.0f, trY + 2.0f,
                                        ((trW - 4.0f) * static_cast<float>(lt)) / 255.0f, trH - 4.0f,
                                        g_colLimeTop, g_colLimeBot);
            }
            m_renderer.DrawText(trLX + trW * 0.5f, trY - 11.0f * u, lblS,
                                (lt > 8u || ltHi) ? g_colLimeTop : g_colTextDim, trigL, TEXT_ALIGN_CENTER, false);
        }
        if (trigR && trigR[0]) {
            const bool rtHi = (highlight == 16);
            m_renderer.DrawBeveledPanel(trRX, trY, trW, trH, 3.0f * u, 3.0f * u,
                                        D3DCOLOR_ARGB(225, 10, 26, 14), D3DCOLOR_ARGB(235, 5, 14, 7),
                                        rtHi ? g_colLimeTop : g_colPanelEdge, g_colPanelSheen);
            if (rt > 0u) {
                m_renderer.DrawRectGrad(trRX + 2.0f, trY + 2.0f,
                                        ((trW - 4.0f) * static_cast<float>(rt)) / 255.0f, trH - 4.0f,
                                        g_colLimeTop, g_colLimeBot);
            }
            m_renderer.DrawText(trRX + trW * 0.5f, trY - 11.0f * u, lblS,
                                (rt > 8u || rtHi) ? g_colLimeTop : g_colTextDim, trigR, TEXT_ALIGN_CENTER, false);
        }

        float lbY = cy - ch * 0.43f;
        if (body == BODY_CLASSIC) lbY = cy - ch * 0.34f;
        if (body == BODY_N64)     lbY = cy - ch * 0.29f;
        if (body == BODY_PS || body == BODY_SWITCH) lbY = cy - ch * 0.34f;
        const float lbW = cw * 0.19f;
        const bool lbOn = ((btns & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0u) || (highlight == 8);
        const bool rbOn = ((btns & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0u) || (highlight == 9);
        if (bumpL && bumpL[0]) {
            m_renderer.DrawBeveledPanel(cx - cw * 0.38f, lbY, lbW, ch * 0.105f, 4.0f * u, 4.0f * u,
                                        lbOn ? g_colLimeTop : g_colPanelTop, lbOn ? g_colLimeBot : g_colPanelBot,
                                        g_colPanelEdge, g_colPanelSheen);
            m_renderer.DrawText(cx - cw * 0.285f, lbY + ch * 0.022f, lblS,
                                lbOn ? g_colTextDark : g_colTextLight, bumpL, TEXT_ALIGN_CENTER, false);
        }
        if (bumpR && bumpR[0]) {
            m_renderer.DrawBeveledPanel(cx + cw * 0.19f, lbY, lbW, ch * 0.105f, 4.0f * u, 4.0f * u,
                                        rbOn ? g_colLimeTop : g_colPanelTop, rbOn ? g_colLimeBot : g_colPanelBot,
                                        g_colPanelEdge, g_colPanelSheen);
            m_renderer.DrawText(cx + cw * 0.285f, lbY + ch * 0.022f, lblS,
                                rbOn ? g_colTextDark : g_colTextLight, bumpR, TEXT_ALIGN_CENTER, false);
        }

        // ---- Sticks ----
        const bool lClick = ((btns & XINPUT_GAMEPAD_LEFT_THUMB) != 0u) || (highlight == 6) ||
                            (highlight == 17) || (highlight == 18);
        const bool rClick = ((btns & XINPUT_GAMEPAD_RIGHT_THUMB) != 0u) || (highlight == 7) ||
                            (highlight == 19) || (highlight == 20);
        if (hasLStick) {
            if (highlight == 17 || highlight == 18) {
                m_renderer.DrawCircleGlow(cx + lstickX * cw, cy + lstickY * ch, lstickR * 1.55f, g_colLimeTop);
            }
            DrawControllerStick(cx + lstickX * cw, cy + lstickY * ch, lstickR, lx, ly, lClick);
        }
        if (hasRStick) {
            if (highlight == 19 || highlight == 20) {
                m_renderer.DrawCircleGlow(cx + rstickX * cw, cy + rstickY * ch, rstickR * 1.55f, g_colLimeTop);
            }
            DrawControllerStick(cx + rstickX * cw, cy + rstickY * ch, rstickR, rx, ry, rClick);
        }
        if (cstick) {
            m_renderer.DrawText(cx + rstickX * cw, cy + rstickY * ch + rstickR + 5.0f * u, lblS * 0.82f,
                                D3DCOLOR_ARGB(255, 235, 210, 90), "C", TEXT_ALIGN_CENTER, false);
        }
        // Etiquetas del objetivo de remapeo sobre los sticks/ejes.
        if (hasLStick && (highlight == 6 || highlight == 17 || highlight == 18)) {
            const char* lbl = (highlight == 6) ? "L3" : ((highlight == 17) ? "LX" : "LY");
            m_renderer.DrawText(cx + lstickX * cw, cy + lstickY * ch + lstickR + 8.0f * u,
                                lblS * 0.80f, g_colLimeTop, lbl, TEXT_ALIGN_CENTER, false);
        }
        if (hasRStick && (highlight == 7 || highlight == 19 || highlight == 20)) {
            const char* lbl = (highlight == 7) ? "R3" : ((highlight == 19) ? "RX" : "RY");
            m_renderer.DrawText(cx + rstickX * cw, cy + rstickY * ch + rstickR + 8.0f * u,
                                lblS * 0.80f, g_colLimeTop, lbl, TEXT_ALIGN_CENTER, false);
        }

        // ---- Cruceta ----
        if (hasDpad) {
            const float dpX = cx + dpadX * cw;
            const float dpY = cy + dpadY * ch;
            const float dpR = dpadR;
            m_renderer.DrawCircleSolid(dpX, dpY + dpR * 0.10f, dpR * 1.08f,
                                       D3DCOLOR_ARGB(95, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 16);
            m_renderer.DrawCircleSolid(dpX, dpY, dpR * 1.04f, D3DCOLOR_ARGB(225, 8, 22, 12), g_colPanelEdge, 16);
            const float armW = dpR * 0.40f;
            const float armL = dpR * 0.76f;
            const bool up    = ((btns & XINPUT_GAMEPAD_DPAD_UP) != 0u)    || (highlight == 0);
            const bool down  = ((btns & XINPUT_GAMEPAD_DPAD_DOWN) != 0u)  || (highlight == 1);
            const bool left  = ((btns & XINPUT_GAMEPAD_DPAD_LEFT) != 0u)  || (highlight == 2);
            const bool right = ((btns & XINPUT_GAMEPAD_DPAD_RIGHT) != 0u) || (highlight == 3);
            const D3DCOLOR dpOff = D3DCOLOR_ARGB(220, 38, 72, 45);
            if (up)    m_renderer.DrawCircleGlow(dpX, dpY - armL * 0.72f, dpR * 0.55f, g_colLimeTop);
            if (down)  m_renderer.DrawCircleGlow(dpX, dpY + armL * 0.72f, dpR * 0.55f, g_colLimeTop);
            if (left)  m_renderer.DrawCircleGlow(dpX - armL * 0.72f, dpY, dpR * 0.55f, g_colLimeTop);
            if (right) m_renderer.DrawCircleGlow(dpX + armL * 0.72f, dpY, dpR * 0.55f, g_colLimeTop);
            m_renderer.DrawRectSolid(dpX - armW * 0.5f, dpY - armL - armW * 0.15f, armW, armL,
                                     up ? g_colLimeTop : dpOff);
            m_renderer.DrawRectSolid(dpX - armW * 0.5f, dpY + armW * 0.15f, armW, armL,
                                     down ? g_colLimeTop : dpOff);
            m_renderer.DrawRectSolid(dpX - armL - armW * 0.15f, dpY - armW * 0.5f, armL, armW,
                                     left ? g_colLimeTop : dpOff);
            m_renderer.DrawRectSolid(dpX + armW * 0.15f, dpY - armW * 0.5f, armL, armW,
                                     right ? g_colLimeTop : dpOff);
            // Brillo de la cruceta.
            m_renderer.DrawRectSolid(dpX - armW * 0.5f, dpY - armL - armW * 0.15f, armW, 1.5f * u,
                                     WithAlpha(g_colTextLight, 70u));
            m_renderer.DrawRectSolid(dpX - armL - armW * 0.15f, dpY - armW * 0.5f, 1.5f * u, armW,
                                     WithAlpha(g_colTextLight, 70u));
            m_renderer.DrawCircleSolid(dpX, dpY, armW * 0.34f,
                                       D3DCOLOR_ARGB(255, 24, 48, 28), g_colPanelEdge, 10);
        }

        // ---- Botones centrales ----
        const bool backOn  = ((btns & XINPUT_GAMEPAD_BACK) != 0u)  || (highlight == 5);
        const bool startOn = ((btns & XINPUT_GAMEPAD_START) != 0u) || (highlight == 4);
        const bool guideOn = ((btns & 0x0400u) != 0u) || (highlight == 14);

        if (touchpad) {
            const float tw = cw * (layout == PAD_LAYOUT_PLAYSTATION5 ? 0.285f : 0.255f);
            const float th = ch * 0.115f;
            const float ty = cy - 0.185f * ch;
            m_renderer.DrawBeveledPanel(cx - tw * 0.5f, ty, tw, th, 5.0f * u, 5.0f * u,
                                        D3DCOLOR_ARGB(225, 8, 22, 12), D3DCOLOR_ARGB(235, 5, 14, 7),
                                        g_colPanelEdge, g_colPanelSheen);
            m_renderer.DrawLine2D(cx - tw * 0.42f, ty + th * 0.5f, cx + tw * 0.42f, ty + th * 0.5f,
                                  WithAlpha(g_colTextDim, 70u), WithAlpha(g_colTextDim, 70u));
            if (lightbar) {
                m_renderer.DrawRectGrad(cx - tw * 0.46f, ty - 4.0f * u, tw * 0.92f, 3.0f * u,
                                        D3DCOLOR_ARGB(255, 80, 160, 255), D3DCOLOR_ARGB(255, 235, 90, 190));
            }
        }

        const float guideY = (layout == PAD_LAYOUT_PLAYSTATION4 || layout == PAD_LAYOUT_PLAYSTATION5 ||
                              layout == PAD_LAYOUT_PLAYSTATION || layout == PAD_LAYOUT_SWITCH ||
                              layout == PAD_LAYOUT_NINTENDO_CLASSIC)
                             ? cy + 0.045f * ch : cy - 0.10f * ch;
        const float guideR = cw * ((layout == PAD_LAYOUT_NINTENDO_CLASSIC) ? 0.024f : 0.034f);
        const bool psFamily = (layout == PAD_LAYOUT_PLAYSTATION ||
                               layout == PAD_LAYOUT_PLAYSTATION4 ||
                               layout == PAD_LAYOUT_PLAYSTATION5);
        const float sideY  = guideY;
        const float sideX  = cw * (psFamily ? 0.135f : 0.105f);
        const float sideR  = cw * (psFamily ? 0.021f : 0.018f);
        const float sideLblScale = lblS * (psFamily ? 0.52f : 0.72f);

        if (layout != PAD_LAYOUT_N64 && layout != PAD_LAYOUT_WIIMOTE) {
            const bool symbolL = (midL && (midL[0] == '-' || midL[0] == '+'));
            const bool symbolR = (midR && (midR[0] == '-' || midR[0] == '+'));
            if (midL && midL[0]) {
                m_renderer.DrawCircleSolid(cx - sideX, sideY, sideR,
                                           backOn ? g_colLimeTop : D3DCOLOR_ARGB(225, 24, 52, 30),
                                           g_colPanelEdge, 14);
                m_renderer.DrawText(cx - sideX,
                                    symbolL ? sideY - 4.0f * (lblS * 0.85f) : sideY + sideR + 4.0f * u,
                                    symbolL ? lblS * 0.85f : sideLblScale,
                                    backOn ? g_colLimeTop : g_colTextDim, midL, TEXT_ALIGN_CENTER, false);
            }
            if (midR && midR[0]) {
                m_renderer.DrawCircleSolid(cx + sideX, sideY, sideR,
                                           startOn ? g_colLimeTop : D3DCOLOR_ARGB(225, 24, 52, 30),
                                           g_colPanelEdge, 14);
                m_renderer.DrawText(cx + sideX,
                                    symbolR ? sideY - 4.0f * (lblS * 0.85f) : sideY + sideR + 4.0f * u,
                                    symbolR ? lblS * 0.85f : sideLblScale,
                                    startOn ? g_colLimeTop : g_colTextDim, midR, TEXT_ALIGN_CENTER, false);
            }
            DrawCenterGlyph(guideKind, cx, guideY, guideR, guideOn, accent);
            if (midC && midC[0] && guideKind != 3) {
                m_renderer.DrawText(cx, guideY - guideR - 11.0f * u, lblS * 0.70f,
                                    guideOn ? g_colLimeTop : g_colTextDim, midC, TEXT_ALIGN_CENTER, false);
            }
        }

        if (share) {
            m_renderer.DrawRectSolid(cx - cw * 0.016f, cy + 0.055f * ch,
                                     cw * 0.032f, ch * 0.040f, D3DCOLOR_ARGB(220, 30, 60, 36));
            m_renderer.DrawRectSolid(cx - cw * 0.009f, cy + 0.063f * ch,
                                     cw * 0.018f, ch * 0.024f, WithAlpha(g_colTextDim, 160u));
        }

        if (capture) {
            const float capX = cx - cw * 0.115f;
            const float capY = cy - 0.11f * ch;
            m_renderer.DrawRectSolid(capX - cw * 0.016f, capY - cw * 0.016f,
                                     cw * 0.032f, cw * 0.032f, D3DCOLOR_ARGB(220, 34, 66, 40));
            m_renderer.DrawRectSolid(capX - cw * 0.007f, capY - cw * 0.007f,
                                     cw * 0.014f, cw * 0.014f, g_colPanelEdge);
        }

        // ---- Botones faciales ----
        if (hasFaces) {
            const float fcx = cx + faceCX * cw;
            const float fcy = cy + faceCY * ch;
            const float baseR = cw * 0.034f;
            for (int i = 0; i < 4; ++i) {
                const float bx = fcx + faces[i].dx;
                const float by = fcy + faces[i].dy;
                const float rr = baseR * faces[i].rscale;
                const int target = FaceTargetFromMask(faces[i].mask);
                const bool pressed = ((btns & faces[i].mask) != 0u) || (highlight == target);
                if (pressed) m_renderer.DrawCircleGlow(bx, by, rr * 2.3f, faces[i].on);
                const bool psShapes = (layout == PAD_LAYOUT_PLAYSTATION ||
                                       layout == PAD_LAYOUT_PLAYSTATION4 ||
                                       layout == PAD_LAYOUT_PLAYSTATION5);
                if (psShapes) {
                    const D3DCOLOR base = pressed ? D3DCOLOR_ARGB(255, 232, 246, 226)
                                                  : D3DCOLOR_ARGB(235, 26, 36, 30);
                    m_renderer.DrawCircleSolid(bx, by + rr * 0.10f, rr * 1.04f,
                                               D3DCOLOR_ARGB(90, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 16);
                    m_renderer.DrawCircleSolid(bx, by, rr, base,
                                               pressed ? D3DCOLOR_ARGB(255, 255, 255, 235) : g_colPanelEdge, 16);
                    m_renderer.DrawEllipseSolid(bx - rr * 0.10f, by - rr * 0.30f,
                                                rr * 0.52f, rr * 0.24f,
                                                WithAlpha(g_colTextLight, pressed ? 120u : 80u),
                                                D3DCOLOR_ARGB(0, 255, 255, 255), 14);
                    DrawPadFaceShape(faces[i].shape, bx, by, rr,
                                     pressed ? faces[i].on : faces[i].off, base);
                } else {
                    m_renderer.DrawEllipseSolid(bx, by + rr * 0.12f, rr * 1.08f, rr * 1.00f,
                                                D3DCOLOR_ARGB(95, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 16);
                    if (layout == PAD_LAYOUT_GAMECUBE && faces[i].label[0] == 'B') {
                        m_renderer.DrawEllipseSolid(bx, by, rr * 1.18f, rr * 0.86f,
                                                    pressed ? faces[i].on : faces[i].off,
                                                    pressed ? D3DCOLOR_ARGB(255, 255, 255, 230) : g_colPanelEdge, 18);
                    } else {
                        m_renderer.DrawCircleSolid(bx, by, rr,
                                                   pressed ? faces[i].on : faces[i].off,
                                                   pressed ? D3DCOLOR_ARGB(255, 255, 255, 230) : g_colPanelEdge, 16);
                    }
                    m_renderer.DrawEllipseSolid(bx - rr * 0.12f, by - rr * 0.32f,
                                                rr * 0.55f, rr * 0.28f,
                                                WithAlpha(g_colTextLight, pressed ? 120u : 80u),
                                                D3DCOLOR_ARGB(0, 255, 255, 255), 14);
                    m_renderer.DrawText(bx, by - 4.0f * lblS, lblS,
                                        pressed ? g_colTextDark : g_colTextLight,
                                        faces[i].label, TEXT_ALIGN_CENTER, false);
                }
            }
        }

        // ---- Controles propios de N64 ----
        if (layout == PAD_LAYOUT_N64) {
            const bool aOn = ((btns & XINPUT_GAMEPAD_A) != 0u) || (highlight == 10);
            const bool bOn = ((btns & XINPUT_GAMEPAD_B) != 0u) || (highlight == 11);
            const float ax = cx + 0.25f * cw;
            const float ay = cy + 0.01f * ch;
            const float ar = cw * 0.038f;
            m_renderer.DrawCircleGlow(ax, ay, ar * 2.1f, D3DCOLOR_ARGB(aOn ? 160u : 45u, 90, 170, 255));
            m_renderer.DrawCircleSolid(ax, ay, ar, aOn ? D3DCOLOR_ARGB(255, 120, 190, 255)
                                                       : D3DCOLOR_ARGB(235, 36, 78, 140), g_colPanelEdge, 18);
            m_renderer.DrawText(ax, ay - 4.0f * lblS, lblS, aOn ? g_colTextDark : g_colTextLight, "A", TEXT_ALIGN_CENTER, false);
            m_renderer.DrawCircleSolid(cx + 0.15f * cw, cy + 0.10f * ch, cw * 0.031f,
                                       bOn ? D3DCOLOR_ARGB(255, 110, 245, 120) : D3DCOLOR_ARGB(235, 32, 110, 44),
                                       g_colPanelEdge, 18);
            m_renderer.DrawText(cx + 0.15f * cw, cy + 0.10f * ch - 4.0f * lblS, lblS,
                                bOn ? g_colTextDark : g_colTextLight, "B", TEXT_ALIGN_CENTER, false);
            // C buttons (amarillos) alrededor del cluster derecho.
            const float ccx = cx + 0.31f * cw;
            const float ccy = cy + 0.17f * ch;
            const float ccr = cw * 0.019f;
            const float off = cw * 0.032f;
            const bool cUp = (ry > 14000);
            const bool cDn = (ry < -14000);
            const bool cLf = (rx < -14000);
            const bool cRt = (rx > 14000);
            m_renderer.DrawCircleSolid(ccx, ccy - off, ccr, cUp ? kYellowOn : kYellowOff, g_colPanelEdge, 12);
            m_renderer.DrawCircleSolid(ccx, ccy + off, ccr, cDn ? kYellowOn : kYellowOff, g_colPanelEdge, 12);
            m_renderer.DrawCircleSolid(ccx - off, ccy, ccr, cLf ? kYellowOn : kYellowOff, g_colPanelEdge, 12);
            m_renderer.DrawCircleSolid(ccx + off, ccy, ccr, cRt ? kYellowOn : kYellowOff, g_colPanelEdge, 12);
            m_renderer.DrawText(ccx, ccy - 4.0f * (lblS * 0.62f), lblS * 0.62f, g_colTextDim, "C", TEXT_ALIGN_CENTER, false);
            // Start rojo.
            m_renderer.DrawCircleSolid(cx, cy + 0.10f * ch, cw * 0.022f,
                                       startOn ? kRedOn : kRedOff, g_colPanelEdge, 14);
            m_renderer.DrawText(cx, cy + 0.10f * ch + cw * 0.030f, lblS * 0.68f,
                                g_colTextDim, "START", TEXT_ALIGN_CENTER, false);
            // Z trasero.
            const bool zOn = (highlight == 8 || highlight == 16);
            if (zOn) m_renderer.DrawCircleGlow(cx, cy + 0.337f * ch, cw * 0.08f, g_colLimeTop);
            m_renderer.DrawBeveledPanel(cx - cw * 0.05f, cy + 0.30f * ch, cw * 0.10f, ch * 0.075f,
                                        3.0f * u, 3.0f * u,
                                        zOn ? g_colLimeTop : g_colPanelTop,
                                        zOn ? g_colLimeBot : g_colPanelBot,
                                        g_colPanelEdge, g_colPanelSheen);
            m_renderer.DrawText(cx, cy + 0.315f * ch, lblS * 0.72f,
                                zOn ? g_colTextDark : g_colTextLight, "Z", TEXT_ALIGN_CENTER, false);
        }

        // ---- Controles propios del Wii Remote + Nunchuk ----
        if (wiiRemote) {
            const bool aOn = ((btns & XINPUT_GAMEPAD_A) != 0u) || (highlight == 10);
            const float ax = cx;
            const float ay = cy - 0.12f * ch;
            const float ar = cw * 0.047f;
            m_renderer.DrawCircleGlow(ax, ay, ar * 2.2f, D3DCOLOR_ARGB(aOn ? 150u : 40u, 150, 235, 255));
            m_renderer.DrawCircleSolid(ax, ay, ar, aOn ? D3DCOLOR_ARGB(255, 220, 250, 255)
                                                       : D3DCOLOR_ARGB(235, 150, 190, 200), g_colPanelEdge, 20);
            m_renderer.DrawText(ax, ay - 4.0f * lblS, lblS, g_colTextDark, "A", TEXT_ALIGN_CENTER, false);
            // 1 y 2.
            const bool oneOn = ((btns & XINPUT_GAMEPAD_X) != 0u) || (highlight == 12);
            const bool twoOn = ((btns & XINPUT_GAMEPAD_Y) != 0u) || (highlight == 13);
            m_renderer.DrawCircleSolid(cx, cy + 0.22f * ch, cw * 0.020f,
                                       oneOn ? g_colLimeTop : D3DCOLOR_ARGB(235, 40, 60, 44),
                                       g_colPanelEdge, 14);
            m_renderer.DrawText(cx, cy + 0.22f * ch - 4.0f * (lblS * 0.78f), lblS * 0.78f,
                                g_colTextLight, "1", TEXT_ALIGN_CENTER, false);
            m_renderer.DrawCircleSolid(cx, cy + 0.31f * ch, cw * 0.020f,
                                       twoOn ? g_colLimeTop : D3DCOLOR_ARGB(235, 40, 60, 44),
                                       g_colPanelEdge, 14);
            m_renderer.DrawText(cx, cy + 0.31f * ch - 4.0f * (lblS * 0.78f), lblS * 0.78f,
                                g_colTextLight, "2", TEXT_ALIGN_CENTER, false);
            // Home y +/-.
            DrawCenterGlyph(2, cx, cy + 0.05f * ch, cw * 0.022f,
                            ((btns & 0x0400u) != 0u) || (highlight == 14), accent);
            m_renderer.DrawText(cx - 0.065f * cw, cy - 0.40f * ch, lblS,
                                (highlight == 5) ? g_colLimeTop : g_colTextLight, "-", TEXT_ALIGN_CENTER, false);
            m_renderer.DrawText(cx + 0.065f * cw, cy - 0.40f * ch, lblS,
                                (highlight == 4) ? g_colLimeTop : g_colTextLight, "+", TEXT_ALIGN_CENTER, false);
            // B trasero bajo el mando.
            const bool bTriggerOn = ((btns & XINPUT_GAMEPAD_B) != 0u) || (highlight == 11);
            if (bTriggerOn) m_renderer.DrawCircleGlow(cx, cy + 0.397f * ch, cw * 0.065f, g_colLimeTop);
            m_renderer.DrawBeveledPanel(cx - cw * 0.045f, cy + 0.36f * ch, cw * 0.09f, ch * 0.075f,
                                        3.0f * u, 3.0f * u,
                                        bTriggerOn ? g_colLimeTop : g_colPanelTop,
                                        bTriggerOn ? g_colLimeBot : g_colPanelBot,
                                        g_colPanelEdge, g_colPanelSheen);
            m_renderer.DrawText(cx, cy + 0.375f * ch, lblS * 0.72f,
                                bTriggerOn ? g_colTextDark : g_colTextLight, "B", TEXT_ALIGN_CENTER, false);
            // C y Z del Nunchuk.
            const bool cOn = ((btns & XINPUT_GAMEPAD_B) != 0u) || (highlight == 6);
            const bool zOn = ((btns & XINPUT_GAMEPAD_X) != 0u) || (highlight == 7);
            m_renderer.DrawCircleSolid(cx + 0.285f * cw, cy + 0.28f * ch, cw * 0.019f,
                                       cOn ? g_colLimeTop : D3DCOLOR_ARGB(235, 40, 60, 44),
                                       g_colPanelEdge, 12);
            m_renderer.DrawText(cx + 0.285f * cw, cy + 0.28f * ch - 4.0f * (lblS * 0.70f), lblS * 0.70f,
                                g_colTextLight, "C", TEXT_ALIGN_CENTER, false);
            m_renderer.DrawCircleSolid(cx + 0.395f * cw, cy + 0.26f * ch, cw * 0.019f,
                                       zOn ? g_colLimeTop : D3DCOLOR_ARGB(235, 40, 60, 44),
                                       g_colPanelEdge, 12);
            m_renderer.DrawText(cx + 0.395f * cw, cy + 0.26f * ch - 4.0f * (lblS * 0.70f), lblS * 0.70f,
                                g_colTextLight, "Z", TEXT_ALIGN_CENTER, false);
        }
    }

    void RenderSubTester(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const AnyLinkHidStatus& h = m_hidStatus;
        const float rowX = px + 20.0f * u;
        const float rowW = pw - 40.0f * u;

        // Barra superior P1..P4 con jugador seleccionado en tester
        const float stripY = py + 60.0f * u;
        const float stripH = 24.0f * u;
        const float gap    = 6.0f * u;
        const float pillW  = (rowW - gap * 3.0f) * 0.25f;
        const float pillScale = ClampF(1.12f * u, 0.72f, 1.6f);

        for (int p = 0; p < 4; ++p) {
            const AnyLinkHidSlotInfo* match = NULL;
            for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
                const unsigned char pAssign = static_cast<unsigned char>((h.slots[si].transport >> 4) & 0x0Fu);
                if (pAssign == static_cast<unsigned char>(p + 1)) {
                    match = &h.slots[si];
                    break;
                }
            }
            XINPUT_STATE pSt;
            memset(&pSt, 0, sizeof(pSt));
            const bool xConn = (XInputGetState(static_cast<DWORD>(p), &pSt) == ERROR_SUCCESS);
            const bool selP  = (p == m_testerPlayer);
            char pillTxt[40];
            if (match) {
                const char* bus = ((match->transport & 0x0Fu) == 2u) ? "BT" : "USB";
                char sn[12];
                _snprintf(sn, sizeof(sn) - 1, "%s", match->name[0] ? match->name : "HID");
                sn[11] = '\0';
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d:%s(%s)", selP ? ">" : "", p + 1, sn, bus);
            } else if (xConn) {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d:XBOX 360", selP ? ">" : "", p + 1);
            } else {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d:%s", selP ? ">" : "", p + 1, MText(MT_FREE));
            }
            pillTxt[sizeof(pillTxt) - 1] = '\0';
            const float pillX = rowX + static_cast<float>(p) * (pillW + gap);
            const D3DCOLOR bTop = selP ? g_colLimeTop : (xConn ? D3DCOLOR_ARGB(220, 22, 68, 28) : D3DCOLOR_ARGB(170, 10, 26, 14));
            const D3DCOLOR bBot = selP ? g_colLimeBot : (xConn ? D3DCOLOR_ARGB(220, 12, 40, 16) : D3DCOLOR_ARGB(170, 6, 16, 8));
            const D3DCOLOR edg  = selP ? D3DCOLOR_ARGB(255, 245, 255, 190) : g_colPanelEdge;
            const D3DCOLOR tCol = selP ? g_colTextDark : (xConn ? g_colTextLight : g_colTextDim);
            m_renderer.DrawBeveledPanel(pillX, stripY, pillW, stripH, 4.0f * u, 4.0f * u, bTop, bBot, edg, g_colPanelSheen);
            m_renderer.DrawTextTruncated(pillX + 6.0f * u, stripY + 6.0f * u, pillW - 12.0f * u, pillScale, tCol, pillTxt);
        }

        // Leer estado del jugador seleccionado (m_testerPlayer)
        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        bool padOnline = false;
        XINPUT_STATE xst;
        memset(&xst, 0, sizeof(xst));
        if (XInputGetState(static_cast<DWORD>(m_testerPlayer), &xst) == ERROR_SUCCESS) {
            btns = xst.Gamepad.wButtons;
            lt   = xst.Gamepad.bLeftTrigger;
            rt   = xst.Gamepad.bRightTrigger;
            lx   = xst.Gamepad.sThumbLX;
            ly   = xst.Gamepad.sThumbLY;
            rx   = xst.Gamepad.sThumbRX;
            ry   = xst.Gamepad.sThumbRY;
            padOnline = true;
        } else {
            // Fallback por slot: permite ver P1..P4 en vivo aunque XInput no
            // responda en ese puerto (mandos HID inyectados por el plugin).
            const AnyLinkHidSlotInfo* slot = FindSlotForPlayer(m_testerPlayer);
            if (!slot && m_testerPlayer == 0) slot = FirstControllerSlot();
            if (slot && slot->attached &&
                (slot->kind == HID_KIND_GAMEPAD || slot->kind == HID_KIND_MULTI)) {
                btns = slot->buttons;
                lt   = slot->leftTrigger;
                rt   = slot->rightTrigger;
                lx   = slot->leftX;
                ly   = slot->leftY;
                rx   = slot->rightX;
                ry   = slot->rightY;
                padOnline = true;
            }
        }

        // Area del grafico 2D del mando: layout especifico por familia.
        const AnyLinkHidSlotInfo* testerSlot = FindSlotForPlayer(m_testerPlayer);
        if (!testerSlot && m_testerPlayer == 0) testerSlot = FirstControllerSlot();
        const PadDiagramLayout testerLayout = LayoutFromSlot(testerSlot);

        const float padTop = stripY + stripH + 10.0f * u;
        const float padBot = py + ph - 54.0f * u;
        const float padH   = padBot - padTop;
        float cw = rowW * 0.72f;
        if (cw > padH * 1.62f) cw = padH * 1.62f;
        const float ch = cw * 0.56f;
        const float cx = px + pw * 0.5f;
        const float cy = padTop + padH * 0.52f;

        DrawPadDiagram(testerLayout, cx, cy, cw, ch, btns, lt, rt, lx, ly, rx, ry, -1, u);

        char layoutBuf[96];
        if (m_advancedMode) {
            _snprintf(layoutBuf, sizeof(layoutBuf) - 1, "LAYOUT: %s   %s   %04X:%04X",
                      PadLayoutName(testerLayout),
                      testerSlot ? (((testerSlot->transport & 0x0Fu) == 2u) ? "BT" : "USB") : "XINPUT",
                      testerSlot ? static_cast<unsigned>(testerSlot->vid) : 0u,
                      testerSlot ? static_cast<unsigned>(testerSlot->pid) : 0u);
        } else {
            _snprintf(layoutBuf, sizeof(layoutBuf) - 1, "LAYOUT: %s   %s",
                      PadLayoutName(testerLayout),
                      testerSlot ? (((testerSlot->transport & 0x0Fu) == 2u) ? "BT" : "USB") : "XINPUT");
        }
        layoutBuf[sizeof(layoutBuf) - 1] = '\0';
        m_renderer.DrawTextTruncated(rowX, padTop - 2.0f * u, rowW,
                                     ClampF(1.15f * u, 0.72f, 1.6f), g_colTextDim, layoutBuf,
                                     TEXT_ALIGN_CENTER);
        // Telemetria numerica y barra de progreso al mantener X / Y / B
        char telBuf[120];
        if (!padOnline) {
            _snprintf(telBuf, sizeof(telBuf) - 1, "P%d: %s", m_testerPlayer + 1, MText(MT_TESTER_NO_PAD));
        } else {
            _snprintf(telBuf, sizeof(telBuf) - 1, "P%d  LS:%d,%d  RS:%d,%d  LT:%u RT:%u  VIB:%s",
                      m_testerPlayer + 1,
                      static_cast<int>(lx), static_cast<int>(ly),
                      static_cast<int>(rx), static_cast<int>(ry),
                      static_cast<unsigned>(lt), static_cast<unsigned>(rt),
                      (m_vibTimer > 0.0f && m_vibPlayer == m_testerPlayer) ? MText(MT_ON) : MText(MT_OFF));
        }
        telBuf[sizeof(telBuf) - 1] = '\0';
        m_renderer.DrawTextFit(rowX, py + ph - 48.0f * u, rowW, ClampF(1.38f * u, 0.80f, 1.85f), 0.72f * u,
                               padOnline ? g_colTextLight : D3DCOLOR_ARGB(255, 255, 175, 110), telBuf, TEXT_ALIGN_CENTER);

        char hintBuf[220];
        _snprintf(hintBuf, sizeof(hintBuf) - 1, "%s   |   START+BACK 1s: P1-P4", MText(MT_TESTER_HOLD_HINT));
        hintBuf[sizeof(hintBuf) - 1] = '\0';
        m_renderer.DrawTextFit(rowX, py + ph - 26.0f * u, rowW, ClampF(1.30f * u, 0.78f, 1.75f), 0.70f * u,
                               g_colLimeTop, hintBuf, TEXT_ALIGN_CENTER);

        float progFrac = 0.0f;
        D3DCOLOR progCol = g_colLimeTop;
        if (m_testerHoldB > 0.02f) {
            progFrac = ClampF(m_testerHoldB / 0.55f, 0.0f, 1.0f);
            progCol = D3DCOLOR_ARGB(255, 235, 65, 55);
        } else if (m_testerHoldX > 0.02f && !m_testerTrigX) {
            progFrac = ClampF(m_testerHoldX / 0.35f, 0.0f, 1.0f);
            progCol = D3DCOLOR_ARGB(255, 75, 175, 255);
        } else if (m_testerHoldY > 0.02f && !m_testerTrigY) {
            progFrac = ClampF(m_testerHoldY / 0.35f, 0.0f, 1.0f);
            progCol = D3DCOLOR_ARGB(255, 255, 225, 55);
        }
        if (progFrac > 0.0f) {
            m_renderer.DrawRectSolid(rowX, py + ph - 8.0f * u, rowW * progFrac, 4.0f * u, progCol);
        }
    }

    void DrawDashedCircle(float cx, float cy, float r, D3DCOLOR col, int segments, float phase) {
        for (int i = 0; i < segments; i += 2) {
            const float a0 = phase + (6.28318530718f * static_cast<float>(i)) / static_cast<float>(segments);
            const float a1 = phase + (6.28318530718f * static_cast<float>(i + 1)) / static_cast<float>(segments);
            m_renderer.DrawLine2D(cx + cosf(a0) * r, cy + sinf(a0) * r,
                                  cx + cosf(a1) * r, cy + sinf(a1) * r, col, col);
        }
    }

    void DrawAnalogTrail(float cx, float cy, float r,
                         const short* xs, const short* ys, int count, int head) {
        if (count < 2) return;
        for (int i = 1; i < count; ++i) {
            int i0 = head - count + i - 1;
            int i1 = head - count + i;
            while (i0 < 0) i0 += kAnalogTrailMax;
            while (i1 < 0) i1 += kAnalogTrailMax;
            i0 %= kAnalogTrailMax;
            i1 %= kAnalogTrailMax;
            const float x0 = cx + (static_cast<float>(xs[i0]) / 32767.0f) * r * 0.68f;
            const float y0 = cy - (static_cast<float>(ys[i0]) / 32767.0f) * r * 0.68f;
            const float x1 = cx + (static_cast<float>(xs[i1]) / 32767.0f) * r * 0.68f;
            const float y1 = cy - (static_cast<float>(ys[i1]) / 32767.0f) * r * 0.68f;
            const DWORD a = static_cast<DWORD>(35 + (190 * i) / count);
            const D3DCOLOR col = D3DCOLOR_ARGB(a, 150, 245, 90);
            m_renderer.DrawLine2D(x0, y0, x1, y1, col, col);
        }
    }

    void RenderSubLayouts(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float rowX = px + 20.0f * u;
        const float rowW = pw - 40.0f * u;
        const float centerX = px + pw * 0.5f;

        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        const bool online = GetLivePad(0, btns, lt, rt, lx, ly, rx, ry);

        const PadDiagramLayout lay = static_cast<PadDiagramLayout>(m_layoutPreview);
        const float cardX = px + 14.0f * u;
        const float cardY = py + 78.0f * u;
        const float cardW = pw - 28.0f * u;
        const float cardH = ph - 136.0f * u;
        m_renderer.DrawBeveledPanel(cardX, cardY, cardW, cardH, 12.0f * u, 12.0f * u,
                                    D3DCOLOR_ARGB(120, 4, 18, 8), D3DCOLOR_ARGB(165, 2, 10, 4),
                                    WithAlpha(g_colPanelEdge, 150u), g_colPanelSheen);

        float cw = cardW * 0.70f;
        const float maxByHeight = cardH * 1.34f;
        if (cw > maxByHeight) cw = maxByHeight;
        const float ch = cw * 0.56f;
        const float cx = cardX + cardW * 0.5f;
        const float cy = cardY + cardH * 0.52f;

        DrawPadDiagram(lay, cx, cy, cw, ch, btns, lt, rt, lx, ly, rx, ry, -1, u);
        DrawPadCallouts(lay, cx, cy, cw, ch, u);
        char buf[128];
        _snprintf(buf, sizeof(buf) - 1, "%s   [%d/%d]", PadLayoutName(lay),
                  m_layoutPreview + 1, static_cast<int>(PAD_LAYOUT_COUNT));
        buf[sizeof(buf) - 1] = '\0';
        m_renderer.DrawTextFit(centerX, py + 58.0f * u, rowW,
                               ClampF(1.55f * u, 0.90f, 2.10f), 0.72f * u,
                               g_colLimeTop, buf, TEXT_ALIGN_CENTER);

        m_renderer.DrawTextFit(centerX, py + ph - 26.0f * u, rowW,
                               ClampF(1.20f * u, 0.75f, 1.65f), 0.68f * u,
                               g_colLimeTop, MText(MT_LAYOUTS_HINT), TEXT_ALIGN_CENTER);
    }

    void RenderSubAnalog(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        const bool online = GetLivePad(m_testerPlayer, btns, lt, rt, lx, ly, rx, ry);

        const unsigned int nowMs = GetTickCount();
        if (nowMs - m_trailLastMs >= 40u) {
            m_trailLastMs = nowMs;
            m_trailLX[m_trailLHead] = lx;
            m_trailLY[m_trailLHead] = ly;
            m_trailRX[m_trailRHead] = rx;
            m_trailRY[m_trailRHead] = ry;
            m_trailLHead = (m_trailLHead + 1) % kAnalogTrailMax;
            m_trailRHead = (m_trailRHead + 1) % kAnalogTrailMax;
            if (m_trailLCount < kAnalogTrailMax) ++m_trailLCount;
            if (m_trailRCount < kAnalogTrailMax) ++m_trailRCount;
        }

        const float rowX = px + 20.0f * u;
        const float rowW = pw - 40.0f * u;

        // P1..P4
        const float stripY = py + 58.0f * u;
        const float stripH = 22.0f * u;
        const float gap = 6.0f * u;
        const float pillW = (rowW - gap * 3.0f) * 0.25f;
        const float pillScale = ClampF(1.08f * u, 0.70f, 1.55f);
        for (int p = 0; p < 4; ++p) {
            const AnyLinkHidSlotInfo* match = FindSlotForPlayer(p);
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            const bool xc = (XInputGetState(static_cast<DWORD>(p), &st) == ERROR_SUCCESS);
            const bool sel = (p == m_testerPlayer);
            char txt[36];
            if (match) {
                _snprintf(txt, sizeof(txt) - 1, "P%d:%s", p + 1,
                          match->name[0] ? match->name : "HID");
            } else if (xc) {
                _snprintf(txt, sizeof(txt) - 1, "P%d:XBOX", p + 1);
            } else {
                _snprintf(txt, sizeof(txt) - 1, "P%d", p + 1);
            }
            txt[sizeof(txt) - 1] = '\0';
            const float pillX = rowX + static_cast<float>(p) * (pillW + gap);
            const bool occ = (match != NULL || xc);
            m_renderer.DrawBeveledPanel(pillX, stripY, pillW, stripH, 4.0f * u, 4.0f * u,
                                        sel ? g_colLimeTop : (occ ? D3DCOLOR_ARGB(220, 22, 68, 28) : D3DCOLOR_ARGB(170, 10, 26, 14)),
                                        sel ? g_colLimeBot : (occ ? D3DCOLOR_ARGB(220, 12, 40, 16) : D3DCOLOR_ARGB(170, 6, 16, 8)),
                                        sel ? D3DCOLOR_ARGB(255, 245, 255, 190) : g_colPanelEdge,
                                        g_colPanelSheen);
            m_renderer.DrawTextTruncated(pillX + 6.0f * u, stripY + 6.0f * u, pillW - 12.0f * u,
                                         pillScale, sel ? g_colTextDark : (occ ? g_colTextLight : g_colTextDim), txt);
        }

        const float lblS = ClampF(1.55f * u, 0.95f, 2.1f);
        const float numS = ClampF(1.30f * u, 0.82f, 1.80f);
        const float cy = py + ph * 0.44f;
        float r = pw * 0.145f;
        const float maxR = ph * 0.21f;
        if (r > maxR) r = maxR;
        const float cxL = px + pw * 0.30f;
        const float cxR = px + pw * 0.70f;

        DrawControllerStick(cxL, cy, r, lx, ly, false);
        DrawControllerStick(cxR, cy, r, rx, ry, false);

        DrawAnalogTrail(cxL, cy, r, m_trailLX, m_trailLY, m_trailLCount, m_trailLHead);
        DrawAnalogTrail(cxR, cy, r, m_trailRX, m_trailRY, m_trailRCount, m_trailRHead);

        // Zona muerta real del plugin: 7000 / 32767 (~21%).
        const float dzR = r * 0.68f * (7000.0f / 32767.0f);
        DrawDashedCircle(cxL, cy, dzR, D3DCOLOR_ARGB(200, 255, 205, 70), 24, 0.0f);
        DrawDashedCircle(cxR, cy, dzR, D3DCOLOR_ARGB(200, 255, 205, 70), 24, 0.0f);

        // Punto guia circular.
        const float ga = m_timeSec * 1.7f;
        const float gr = r * 0.60f;
        const float gx = cosf(ga) * gr;
        const float gy = sinf(ga) * gr;
        m_renderer.DrawCircleGlow(cxL + gx, cy + gy, r * 0.09f, g_colLimeTop);
        m_renderer.DrawCircleSolid(cxL + gx, cy + gy, r * 0.030f, g_colLimeTop, g_colTextDark, 12);
        m_renderer.DrawCircleGlow(cxR + gx, cy + gy, r * 0.09f, g_colLimeTop);
        m_renderer.DrawCircleSolid(cxR + gx, cy + gy, r * 0.030f, g_colLimeTop, g_colTextDark, 12);

        m_renderer.DrawText(cxL, cy - r - 20.0f * u, lblS, g_colLimeTop,
                            MText(MT_ANALOG_LEFT), TEXT_ALIGN_CENTER, false);
        m_renderer.DrawText(cxR, cy - r - 20.0f * u, lblS, g_colLimeTop,
                            MText(MT_ANALOG_RIGHT), TEXT_ALIGN_CENTER, false);

        char num[80];
        _snprintf(num, sizeof(num) - 1, "X %d   Y %d", static_cast<int>(lx), static_cast<int>(ly));
        num[sizeof(num) - 1] = '\0';
        m_renderer.DrawText(cxL, cy + r + 8.0f * u, numS, g_colTextLight, num, TEXT_ALIGN_CENTER, false);
        _snprintf(num, sizeof(num) - 1, "X %d   Y %d", static_cast<int>(rx), static_cast<int>(ry));
        num[sizeof(num) - 1] = '\0';
        m_renderer.DrawText(cxR, cy + r + 8.0f * u, numS, g_colTextLight, num, TEXT_ALIGN_CENTER, false);

        const float magL = sqrtf(static_cast<float>(lx) * lx + static_cast<float>(ly) * ly);
        const float magR = sqrtf(static_cast<float>(rx) * rx + static_cast<float>(ry) * ry);
        const bool inL = (magL < 7000.0f);
        const bool inR = (magR < 7000.0f);
        char dz[96];
        _snprintf(dz, sizeof(dz) - 1, "R %u%%   %s 21%%   %s",
                  static_cast<unsigned>((magL * 100.0f) / 32767.0f),
                  MText(MT_ANALOG_DZ), inL ? MText(MT_ANALOG_INSIDE) : MText(MT_ANALOG_OUTSIDE));
        dz[sizeof(dz) - 1] = '\0';
        m_renderer.DrawText(cxL, cy + r + 24.0f * u, numS * 0.85f,
                            inL ? g_colTextDim : g_colLimeTop, dz, TEXT_ALIGN_CENTER, false);
        _snprintf(dz, sizeof(dz) - 1, "R %u%%   %s 21%%   %s",
                  static_cast<unsigned>((magR * 100.0f) / 32767.0f),
                  MText(MT_ANALOG_DZ), inR ? MText(MT_ANALOG_INSIDE) : MText(MT_ANALOG_OUTSIDE));
        dz[sizeof(dz) - 1] = '\0';
        m_renderer.DrawText(cxR, cy + r + 24.0f * u, numS * 0.85f,
                            inR ? g_colTextDim : g_colLimeTop, dz, TEXT_ALIGN_CENTER, false);

        // Gatillos
        const float trY = cy + r + 46.0f * u;
        const float trW = pw * 0.34f;
        const float trH = 12.0f * u;
        const float trLX = px + pw * 0.14f;
        const float trRX = px + pw * 0.52f;
        m_renderer.DrawBeveledPanel(trLX, trY, trW, trH, 4.0f * u, 4.0f * u,
                                    D3DCOLOR_ARGB(220, 10, 26, 14), D3DCOLOR_ARGB(230, 5, 14, 7),
                                    g_colPanelEdge, g_colPanelSheen);
        if (lt > 0u) {
            m_renderer.DrawRectGrad(trLX + 2.0f, trY + 2.0f,
                                    ((trW - 4.0f) * static_cast<float>(lt)) / 255.0f, trH - 4.0f,
                                    g_colLimeTop, g_colLimeBot);
        }
        m_renderer.DrawBeveledPanel(trRX, trY, trW, trH, 4.0f * u, 4.0f * u,
                                    D3DCOLOR_ARGB(220, 10, 26, 14), D3DCOLOR_ARGB(230, 5, 14, 7),
                                    g_colPanelEdge, g_colPanelSheen);
        if (rt > 0u) {
            m_renderer.DrawRectGrad(trRX + 2.0f, trY + 2.0f,
                                    ((trW - 4.0f) * static_cast<float>(rt)) / 255.0f, trH - 4.0f,
                                    g_colLimeTop, g_colLimeBot);
        }
        char trTxt[32];
        _snprintf(trTxt, sizeof(trTxt) - 1, "LT %u", static_cast<unsigned>(lt));
        trTxt[sizeof(trTxt) - 1] = '\0';
        m_renderer.DrawText(trLX + trW * 0.5f, trY + trH + 4.0f * u, numS,
                            (lt > 8u) ? g_colLimeTop : g_colTextDim, trTxt, TEXT_ALIGN_CENTER, false);
        _snprintf(trTxt, sizeof(trTxt) - 1, "RT %u", static_cast<unsigned>(rt));
        trTxt[sizeof(trTxt) - 1] = '\0';
        m_renderer.DrawText(trRX + trW * 0.5f, trY + trH + 4.0f * u, numS,
                            (rt > 8u) ? g_colLimeTop : g_colTextDim, trTxt, TEXT_ALIGN_CENTER, false);

        char sum[128];
        if (!online) {
            _snprintf(sum, sizeof(sum) - 1, "P%d: %s", m_testerPlayer + 1, MText(MT_TESTER_NO_PAD));
        } else {
            _snprintf(sum, sizeof(sum) - 1,
                      "P%d  LX:%d LY:%d  RX:%d RY:%d  LT:%u RT:%u",
                      m_testerPlayer + 1,
                      static_cast<int>(lx), static_cast<int>(ly),
                      static_cast<int>(rx), static_cast<int>(ry),
                      static_cast<unsigned>(lt), static_cast<unsigned>(rt));
        }
        sum[sizeof(sum) - 1] = '\0';
        m_renderer.DrawTextFit(rowX, py + ph - 48.0f * u, rowW, ClampF(1.30f * u, 0.78f, 1.80f), 0.70f * u,
                               online ? g_colTextLight : D3DCOLOR_ARGB(255, 255, 175, 110),
                               sum, TEXT_ALIGN_CENTER);
        char hintBuf[220];
        _snprintf(hintBuf, sizeof(hintBuf) - 1, "%s   |   START+BACK 1s: P1-P4", MText(MT_ANALOG_FOLLOW));
        hintBuf[sizeof(hintBuf) - 1] = '\0';
        m_renderer.DrawTextFit(rowX, py + ph - 26.0f * u, rowW, ClampF(1.20f * u, 0.75f, 1.65f), 0.68f * u,
                               g_colLimeTop, hintBuf, TEXT_ALIGN_CENTER);
    }
    static const char* HidKindShort(unsigned char kind) {
        switch (kind) {
            case 1: return MText(MT_TAG_PAD);
            case 2: return MText(MT_TAG_KEYBOARD);
            case 3: return MText(MT_TAG_MOUSE);
            case 5: return MText(MT_TAG_COMPOSITE);
            case 4: return "HID";
            default: return "HID";
        }
    }

    static const char* ProtocolShort(unsigned char protocol) {
        switch (protocol) {
            case 1: return "PS3";
            case 2: return "PS4";
            case 3: return "PS5";
            case 4: return "SWITCH";
            case 5: return "DIRECTINPUT";
            case 6: return "ANDROID";
            case 7: return "XINPUT";
            case 8: return "GIP";
            default: return "HID";
        }
    }

    void Render() {
        m_renderer.BeginFrame();
        RenderBackground();
        RenderHubLayer(1.0f - m_subLerp);
        RenderSubmenuLayer(m_subLerp);

        if (m_toastTimer > 0.0f && m_toastText[0] != '\0') {
            const float W = static_cast<float>(m_renderer.GetWidth());
            const float u = m_renderer.GetUiScale();
            float tw = ClampF(W * 0.56f, 320.0f, 760.0f);
            float th = 34.0f * u;
            float tx = (W - tw) * 0.5f;
            // Fade-in 0.15 s y fade-out 0.45 s con leve deslizamiento.
            float ta = 1.0f;
            const float elapsed = 2.8f - m_toastTimer;
            if (elapsed < 0.15f) ta = elapsed / 0.15f;
            if (m_toastTimer < 0.45f) ta = m_toastTimer / 0.45f;
            ta = ClampF(ta, 0.0f, 1.0f);
            const DWORD ab = static_cast<DWORD>(ta * 255.0f);
            float ty = 12.0f * u + (1.0f - ta) * 6.0f * u;
            float ts = ClampF(1.65f * u, 0.95f, 2.2f);
            m_renderer.SetOrtho2D();
            m_renderer.SetBlendAlpha();
            m_renderer.DrawBeveledPanel(tx, ty, tw, th, 8.0f * u, 8.0f * u,
                                        WithAlpha(g_colLimeTop, ab), WithAlpha(g_colLimeBot, ab),
                                        WithAlpha(D3DCOLOR_ARGB(255, 240, 255, 175), ab),
                                        WithAlpha(g_colPanelSheen, ab));
            m_renderer.DrawTextFit(W * 0.5f, ty + (th - ts * 8.0f) * 0.5f, tw - 24.0f * u,
                                   ts, ClampF(1.10f * u, 0.70f, 1.55f),
                                   WithAlpha(g_colTextDark, ab), m_toastText, TEXT_ALIGN_CENTER, false);
        }

        m_renderer.EndFrame();
    }

    XboxClassicRenderer m_renderer;
    AnyLinkIpcClient    m_ipc;
    AnyLinkIpcStatus    m_status;
    AnyLinkUsbAudioStatus m_usbStatus;
    AnyLinkHidStatus    m_hidStatus;
    UiAudio             m_uiAudio;

    AppScreen m_screen;
    AppScreen m_lastSubScreen;
    int       m_hubIndex;
    int       m_btCursor;
    int       m_btScroll;
    int       m_audioCursor;
    int       m_usbAudioCursor;
    int       m_diagScroll;
    int       m_cfgCursor;
    int       m_controlsCursor;
    int       m_controlsScroll;
    int       m_kbmCursor;
    int       m_kbmScroll;
    int       m_kbmWizard;
    int       m_kbmWizardStep;
    unsigned int m_kbmKeySeq;
    unsigned int m_kbmMouseSeq;
    unsigned int m_kbmStepStart;
    int       m_remapCursor;
    int       m_remapScroll;
    bool      m_captureActive;
    int       m_captureTarget;
    unsigned int m_captureBaseline;
    unsigned int m_captureStart;

    // Asistente guiado (botones + ejes) y configuracion extendida.
    bool      m_wizardActive;
    float     m_wizardCancelHold;
    bool      m_wizardWaitRelease;
    unsigned int m_wizardReleaseMask;
    int       m_wizardStep;
    unsigned int m_wizardStepStart;
    int       m_wizardBaseline[6];   // LX, LY, RX, RY, LT, RT
    int       m_wizardBestDelta;
    int       m_wizardBestAxis;
    unsigned char m_wizardAxisSrc[4];
    unsigned char m_wizardAxisInv[4];
    AnyLinkRemapExt m_remapExt;
    bool m_guideSuppressed;
    // Emulacion por titulo.
    static const int TITLE_EXC_MAX = 32;
    static const int TITLE_SEEN_MAX = 64;
    unsigned long m_titleExc[TITLE_EXC_MAX];
    unsigned long m_titleSeen[TITLE_SEEN_MAX];
    int       m_titleExcCount;
    int       m_titleSeenCount;
    int       m_excCursor;
    int       m_excScroll;
    DWORD     m_factoryConfirmTick;
    int       m_lang;
    int       m_theme;
    bool      m_advancedMode;
    bool      m_running;
    bool      m_attached;

    float m_timeSec;
    float m_subLerp;
    float m_listKick;
    float m_hubBarLerp[6];
    float m_rowLerp[10];
    float m_vuLeftSmooth;
    float m_vuRightSmooth;
    float m_vuMicSmooth;
    float m_vuLeftPeak;
    float m_vuRightPeak;
    float m_vuMicPeak;
    float m_vuPeakHoldL;
    float m_vuPeakHoldR;
    float m_vuPeakHoldMic;

    float m_toastTimer;
    char  m_toastText[96];

    char  m_logLines[10][120];
    int   m_logLineCount;

    WORD  m_prevPadButtons[4];
    int   m_prevPadDir[4];
    int   m_activePlayer;
    WORD  m_prevHidFallbackBtns;
    int   m_prevHidFallbackDir;
    float m_dirRepeatTimer;

    unsigned char m_localVolPercent;
    bool          m_localMuted;
    bool          m_localToneActive;
    bool          m_localMicMonitor;
    bool          m_startHeld;
    bool          m_backHeld;
    float         m_playerComboHold;
    int           m_localProfileMode;
    unsigned char m_localUsbVolPercent;
    bool          m_localUsbMuted;
    int           m_localOutputMode;
    int           m_localChannelMode;
    bool          m_localHidEnabled;
    bool          m_localHidGeneric;
    bool          m_localHidKbm;
    bool          m_localHidInject;
    bool          m_prefsSyncedFromPlugin;
    bool          m_pluginFileOnDisk;
    float         m_vibTimer;
    int           m_vibPlayer;
    int           m_testerPlayer;
    int           m_layoutPreview;
    IDirect3DTexture9* m_layoutTex[PAD_LAYOUT_COUNT];
    int           m_layoutTexW[PAD_LAYOUT_COUNT];
    int           m_layoutTexH[PAD_LAYOUT_COUNT];
    unsigned char m_layoutStatus[PAD_LAYOUT_COUNT];
    float         m_testerHoldB;
    float         m_testerHoldX;
    float         m_testerHoldY;
    bool          m_testerTrigX;
    bool          m_testerTrigY;
    static const int kAnalogTrailMax = 48;
    short         m_trailLX[kAnalogTrailMax];
    short         m_trailLY[kAnalogTrailMax];
    short         m_trailRX[kAnalogTrailMax];
    short         m_trailRY[kAnalogTrailMax];
    int           m_trailLCount;
    int           m_trailRCount;
    int           m_trailLHead;
    int           m_trailRHead;
    unsigned int  m_trailLastMs;
};

} // namespace

void __cdecl main() {
    ManagerLog("[MANAGER] main enter");
    ManagerApp app;
    app.Run();
    ManagerLog("[MANAGER] main exit");
}
