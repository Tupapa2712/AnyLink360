// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Arreglos CANDIDATOS (no verificados en consola) para el RROD al volver de una
// sesion Cloud al dashboard. Todos apagados por defecto y limitados a la sesion
// Cloud (cloud_gaming_mode=1 o latch de sesion GodStix/NexusPlay).
// Aparte, la salida segura (cloud_exit_safe, encendida) solo alarga la pausa que ya
// habia durante la sesion. La causa del RROD sigue SIN confirmar.
// Logica pura sin APIs de consola para poder probarla en el host.

#include <stdio.h>

// xboxkrnl@21 ExRegisterTitleTerminateNotification. El 23 es ExSemaphoreObjectType, un
// dato: llamarlo como funcion cuelga la consola.
static const unsigned int kTitleTerminateOrdinal = 21u;

static const unsigned int kCloudExitHoldDefaultMs = 12000u;
static const unsigned int kCloudExitHoldMinMs = 2000u;
static const unsigned int kCloudExitHoldMaxMs = 60000u;
static const unsigned int kCloudExitRetailNicFilter = 0x1Au;

struct CloudExitFixConfig {
    bool all;            // cloud_exit_fix_all
    bool earlyNotify;    // cloud_exit_fix_early_notify
    bool enetDetach;     // cloud_exit_fix_enet_detach
    bool enetSyncDetach; // cloud_exit_fix_enet_sync_detach
    bool enetOffline;    // cloud_exit_fix_enet_offline
    bool btQuiesce;      // cloud_exit_fix_bt_quiesce
    bool usbQuiet;       // cloud_exit_fix_usb_quiet
    bool delayResume;    // cloud_exit_fix_delay_resume
    unsigned int holdMs; // cloud_exit_fix_hold_ms
    bool safe;           // cloud_exit_safe
};

static inline CloudExitFixConfig CloudExitFix_Defaults() {
    CloudExitFixConfig c = { false, false, false, false, false, false, false, false,
                             kCloudExitHoldDefaultMs, true };
    return c;
}

static inline CloudExitFixConfig CloudExitFix_Effective(CloudExitFixConfig c) {
    if (c.all) {
        c.earlyNotify = c.enetDetach = c.enetSyncDetach = c.enetOffline = true;
        c.btQuiesce = c.usbQuiet = c.delayResume = true;
    }
    if (c.holdMs < kCloudExitHoldMinMs) c.holdMs = kCloudExitHoldMinMs;
    if (c.holdMs > kCloudExitHoldMaxMs) c.holdMs = kCloudExitHoldMaxMs;
    return c;
}

// Lista propia (no altera CloudCompat_IsDashboardTitle ni el latch): salir de
// un dashboard no dispara los arreglos.
static inline bool CloudExitFix_IsDashboard(unsigned int titleId) {
    return titleId == 0xFFFE07D1u ||  // dashboard oficial / NXE
           titleId == 0xF5D10000u ||  // Aurora
           titleId == 0xF5D20000u ||  // Freestyle Dash
           titleId == 0xC0DE9999u;    // XeXMenu
}

static inline bool CloudExitFix_ShouldRun(bool cloudSession, unsigned int leavingTitleId) {
    return cloudSession && leavingTitleId != 0u && !CloudExitFix_IsDashboard(leavingTitleId);
}

// El Manager tambien se cierra desde la Guia, sin pasar por PrepareExit.
static const unsigned int kManagerTitleId = 0xFFFF3601u;

// Segundos tras el aviso de cierre en los que se apunta que el titulo sigue sin irse.
static inline bool ManagerExit_LogAt(unsigned int secs) {
    return secs == 3u || secs == 8u || secs == 15u || secs == 30u;
}

// Marca de fin de ventana; 0 queda reservado para "sin ventana".
static inline unsigned long CloudExitFix_WindowEnd(unsigned long nowMs, unsigned int ms) {
    const unsigned long end = nowMs + ms;
    return end != 0u ? end : 1u;
}

static inline bool CloudExitFix_WindowActive(unsigned long endMs, unsigned long nowMs) {
    return endMs != 0u && static_cast<long>(endMs - nowMs) > 0;
}

// Se suelta un usuario NIC si ya no es legible o es el XNet retail del titulo.
// XBDM (0x14) es persistente y se conserva.
static inline bool CloudExitFix_ShouldForgetNicUser(bool readable, unsigned int receiveFilter) {
    return !readable || receiveFilter == kCloudExitRetailNicFilter;
}

// Pausa de Guia/HUD/voz/MEC/mousehook: toda la sesion y, con hold, tambien un rato
// despues, para no volver a enganchar nada mientras el sistema cambia de titulo.
enum { CLOUD_RUN = 0, CLOUD_IN_SESSION = 1, CLOUD_LEAVING = 2 };
enum CloudPauseAction { CLOUD_ACT_NONE, CLOUD_ACT_PAUSE, CLOUD_ACT_RESUME };

struct CloudPause {
    int           state;
    unsigned long endMs;
};

// En cada cambio de titulo.
static inline CloudPauseAction CloudPause_OnTitle(CloudPause& p, bool cloud, bool hold, unsigned int holdMs,
                                                  unsigned long nowMs) {
    if (cloud) {
        const bool running = p.state == CLOUD_RUN;
        p.state = CLOUD_IN_SESSION;
        p.endMs = 0u;
        return running ? CLOUD_ACT_PAUSE : CLOUD_ACT_NONE;
    }
    if (p.state == CLOUD_RUN) return CLOUD_ACT_NONE;
    if (p.state == CLOUD_IN_SESSION && !hold) {
        p.state = CLOUD_RUN;
        return CLOUD_ACT_RESUME;
    }
    // Otro cambio de titulo durante la espera la empieza de nuevo.
    p.state = CLOUD_LEAVING;
    p.endMs = CloudExitFix_WindowEnd(nowMs, holdMs);
    return CLOUD_ACT_NONE;
}

static inline CloudPauseAction CloudPause_Tick(CloudPause& p, unsigned long nowMs) {
    if (p.state != CLOUD_LEAVING || CloudExitFix_WindowActive(p.endMs, nowMs)) return CLOUD_ACT_NONE;
    p.state = CLOUD_RUN;
    p.endMs = 0u;
    return CLOUD_ACT_RESUME;
}

// Usuario XNet adjunto que se retira con la interfaz caida: si se queda en la lista es
// un puntero a memoria del titulo descargado.
static inline bool CloudExitFix_ForgetOnDetach(bool attached, bool interfaceReady, bool cloudSession, bool safe) {
    return attached && !interfaceReady && (!cloudSession || safe);
}

// [DIAG-EXIT]: lo que habia en marcha cuando el kernel aviso de que cierra el titulo.
struct CloudExitDiag {
    unsigned int titleId;
    bool         cloud;
    unsigned int irql;
    bool         mec, guide, xinput, nic, nicUp;
    unsigned int xnetUsers;
    int          pause;        // CLOUD_*
    bool         stopping;     // el plugin se esta cerrando
    bool         enetRemoving; // USB Ethernet a medio retirar
    const char*  beats;        // Health_FormatBeats
};

static inline void CloudExitDiag_Format(const CloudExitDiag& d, char* out, size_t cap) {
    const int n = _snprintf(out, cap - 1u,
        "[DIAG-EXIT] sale 0x%08X cloud=%d irql=%u ganchos: mec=%d guia=%d xinput=%d nic=%d red=%d "
        "usuariosXNet=%u pausa=%d | cerrando=%d retirandoUsbEth=%d | ms sin latir: %s",
        d.titleId, d.cloud ? 1 : 0, d.irql, d.mec ? 1 : 0, d.guide ? 1 : 0, d.xinput ? 1 : 0,
        d.nic ? 1 : 0, d.nicUp ? 1 : 0, d.xnetUsers, d.pause, d.stopping ? 1 : 0,
        d.enetRemoving ? 1 : 0, d.beats ? d.beats : "?");
    if (n < 0 || n >= static_cast<int>(cap)) out[cap - 1u] = '\0';
}
