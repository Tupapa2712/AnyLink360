// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politica pura para abrir el panel de AnyLink cuando la Guia ya termino de
// cerrarse. No depende de un Sleep fijo: usa las senales de los hooks XUI
// (escena oculta, lanzamiento WMC interceptado, reapertura de la Guia) y
// deja un timeout de seguridad.
#include <stdint.h>

enum GuidePanelOpenAction {
    GUIDE_PANEL_OPEN_WAIT = 0,
    GUIDE_PANEL_OPEN_NOW,
    GUIDE_PANEL_OPEN_CANCEL
};

static const uint32_t GUIDE_PANEL_HIDDEN_SETTLE_MS = 80u;
static const uint32_t GUIDE_PANEL_DIRECT_SETTLE_MS = 150u;
static const uint32_t GUIDE_PANEL_LAUNCH_FALLBACK_MS = 700u;
static const uint32_t GUIDE_PANEL_OPEN_TIMEOUT_MS = 2500u;
static const uint32_t GUIDE_PANEL_RESUME_DELAY_MS = 260u;
static const uint32_t GUIDE_PANEL_DIALOG_RETRY_DELAY_MS = 100u;
static const uint32_t GUIDE_PANEL_DIALOG_MAX_RETRIES = 16u;

// Politica pura de reintento al encadenar dialogos XamShowMessageBoxUI:
// cuando se cierra el panel principal (o un subpanel), hud.xex/XAM tarda
// ~150-400 ms en desmontar la escena anterior y responde ERROR_ACCESS_DENIED
// (0x5) o ERROR_BUSY (0xAA) si el siguiente dialogo se abre enseguida.
struct GuidePanelDialogRetryPolicy {
    static bool IsTransientOpenError(uint32_t hr) {
        return hr == 0x00000005u || hr == 0x80070005u ||
               hr == 0x000000AAu || hr == 0x800700AAu;
    }

    static bool ShouldRetryOpen(uint32_t hr, uint32_t retriesDone,
                                bool shuttingDown, bool enabled) {
        if (shuttingDown || !enabled) return false;
        if (retriesDone >= GUIDE_PANEL_DIALOG_MAX_RETRIES) return false;
        return IsTransientOpenError(hr);
    }

    // Pulsar B (kPanelCancelled == -1) dentro de un subpanel regresa al panel
    // principal de AnyLink en vez de expulsar al menu principal de la Guia.
    static bool ShouldReturnToMainPanel(int subRc) {
        return subRc == -1;
    }
};

struct GuidePanelOpenPolicy {
    // Impide que los hooks 745/714 intercepten el propio dialogo de AnyLink
    // cuando hud.xex procesa FE/2100D desde XamShowMessageBoxUI (causa real
    // del panel en blanco + timeout de 60 s).
    static bool ShouldInterceptMessageBox(bool enabled,
                                          bool inOwnUi,
                                          bool matchesWmcPrompt) {
        return enabled && !inOwnUi && matchesWmcPrompt;
    }

    // Ruta 745/714/863/802 cancela limpiamente el aviso WMC sin esperar 421:
    // tras un asentamiento corto (150 ms) abre directamente nuestro dialogo
    // XamShowMessageBoxUI sobre la Guia (hud.xex lo atiende en ~136 ms).
    static GuidePanelOpenAction DecideDirect(bool reopened,
                                             uint32_t sinceClickMs) {
        if (reopened) return GUIDE_PANEL_OPEN_CANCEL;
        if (sinceClickMs >= GUIDE_PANEL_DIRECT_SETTLE_MS) {
            return GUIDE_PANEL_OPEN_NOW;
        }
        return GUIDE_PANEL_OPEN_WAIT;
    }

    // requireLaunch: ruta que espera lanzamiento interceptado (421) y cierre
    //   de la Guia antes de abrir, con fallback y timeout de seguridad.
    // launchSeen/hiddenSeen/reopened: senales observadas por los hooks XUI.
    // since*Ms: tiempo transcurrido desde cada senal.
    static GuidePanelOpenAction Decide(bool requireLaunch,
                                       bool launchSeen,
                                       bool hiddenSeen,
                                       bool reopened,
                                       uint32_t sinceClickMs,
                                       uint32_t sinceLaunchMs,
                                       uint32_t sinceHiddenMs) {
        if (reopened) return GUIDE_PANEL_OPEN_CANCEL;

        if (requireLaunch && !launchSeen) {
            if (sinceClickMs >= GUIDE_PANEL_OPEN_TIMEOUT_MS) return GUIDE_PANEL_OPEN_NOW;
            return GUIDE_PANEL_OPEN_WAIT;
        }

        if (hiddenSeen && sinceHiddenMs >= GUIDE_PANEL_HIDDEN_SETTLE_MS) {
            return GUIDE_PANEL_OPEN_NOW;
        }
        if (launchSeen && sinceLaunchMs >= GUIDE_PANEL_LAUNCH_FALLBACK_MS) {
            return GUIDE_PANEL_OPEN_NOW;
        }
        if (sinceClickMs >= GUIDE_PANEL_OPEN_TIMEOUT_MS) {
            return GUIDE_PANEL_OPEN_NOW;
        }
        return GUIDE_PANEL_OPEN_WAIT;
    }
};

// Politica pura del control deslizante visual de volumen en el panel de la Guia.
// Usa solo caracteres Basic Latin garantizados en Convection.ttf (todas las
// regiones Xbox 360) para evitar rectangulos de glifo faltante.
static const unsigned int GUIDE_VOL_BAR_WIDTH       = 20u;
static const int          GUIDE_VOL_STEP_FINE       = 5;
static const int          GUIDE_VOL_STEP_COARSE     = 10;
static const uint32_t     GUIDE_VOL_KEY_DEBOUNCE_MS = 65u;

struct GuideVolumeBarPolicy {
    static unsigned int ApplyDelta(unsigned int current, int delta) {
        int next = static_cast<int>(current) + delta;
        if (next < 0) next = 0;
        if (next > 100) next = 100;
        return static_cast<unsigned int>(next);
    }

    // Convierte codigos VK_PAD_* de XAM/XUI (xam.h) a delta de volumen.
    // Izquierda/Derecha (cruceta o stick) = +-5%, LB/RB = +-10%, resto = 0.
    static int KeyCodeToDelta(uint32_t vk) {
        switch (vk) {
            case 0x5812u: // VK_PAD_DPAD_LEFT
            case 0x5823u: // VK_PAD_LTHUMB_LEFT
                return -GUIDE_VOL_STEP_FINE;
            case 0x5813u: // VK_PAD_DPAD_RIGHT
            case 0x5822u: // VK_PAD_LTHUMB_RIGHT
                return GUIDE_VOL_STEP_FINE;
            case 0x5805u: // VK_PAD_LSHOULDER
                return -GUIDE_VOL_STEP_COARSE;
            case 0x5804u: // VK_PAD_RSHOULDER
                return GUIDE_VOL_STEP_COARSE;
            default:
                return 0;
        }
    }

    // Formatea barra visual de 20 segmentos: p.ej. "[================|---]".
    static void FormatBar(unsigned int percent, wchar_t* out, unsigned int cap) {
        if (!out || cap < GUIDE_VOL_BAR_WIDTH + 3u) {
            if (out && cap > 0u) out[0] = L'\0';
            return;
        }
        if (percent > 100u) percent = 100u;
        const unsigned int filled = (percent * GUIDE_VOL_BAR_WIDTH + 50u) / 100u;
        out[0] = L'[';
        for (unsigned int i = 0u; i < GUIDE_VOL_BAR_WIDTH; ++i) {
            if (filled == 0u) {
                out[1u + i] = (i == 0u) ? L'|' : L'-';
            } else if (filled >= GUIDE_VOL_BAR_WIDTH) {
                out[1u + i] = L'=';
            } else if (i < filled) {
                out[1u + i] = L'=';
            } else if (i == filled) {
                out[1u + i] = L'|';
            } else {
                out[1u + i] = L'-';
            }
        }
        out[1u + GUIDE_VOL_BAR_WIDTH] = L']';
        out[2u + GUIDE_VOL_BAR_WIDTH] = L'\0';
    }
};
