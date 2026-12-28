// SPDX-License-Identifier: GPL-3.0-or-later
// Desconectar y conectar con acuse: la tabla de cierres y su uso en la pila Bluetooth.
#include "bt_stack.h"
#include "ble_hogp.h"
#include "ble_link.h"
#include "lang.h"
#include "logger.h"
#include "xbox_hooks.h"

#include <string.h>

int BtLinkCtl::FindDev(const u8 addr[6]) const {
    for (int i = 0; i < kMaxDevs; ++i) {
        if (dev[i].used && Same(dev[i].addr, addr)) return i;
    }
    return -1;
}

BtLinkCtl::Dev& BtLinkCtl::Touch(const u8 addr[6]) {
    int i = FindDev(addr);
    if (i < 0) {
        i = 0;
        for (int k = 0; k < kMaxDevs; ++k) {
            if (!dev[k].used) { i = k; break; }
            if (dev[k].seq < dev[i].seq) i = k;
        }
        memset(&dev[i], 0, sizeof(dev[i]));
        dev[i].used = true;
        memcpy(dev[i].addr, addr, 6);
    }
    dev[i].seq = ++seq;
    return dev[i];
}

int BtLinkCtl::FindHandle(u16 handle) const {
    for (int i = 0; i < kMaxCloses; ++i) {
        if (close[i].used && close[i].handle == handle && handle != 0u) return i;
    }
    return -1;
}

int BtLinkCtl::FindCancel(const u8 addr[6], bool le) const {
    for (int i = 0; i < kMaxCloses; ++i) {
        const Close& c = close[i];
        if (c.used && c.handle == 0u && c.le == le && (!addr || Same(c.addr, addr))) return i;
    }
    return -1;
}

bool BtLinkCtl::IsClosing(const u8 addr[6]) const {
    for (int i = 0; i < kMaxCloses; ++i) {
        if (close[i].used && Same(close[i].addr, addr)) return true;
    }
    return false;
}

bool BtLinkCtl::CanConnect(const u8 addr[6]) const {
    return !IsClosing(addr) && FindCancel(0, false) < 0 && FindCancel(0, true) < 0;
}

bool BtLinkCtl::Begin(u16 handle, const u8 addr[6], bool le) {
    const int have = handle ? FindHandle(handle) : FindCancel(addr, le);
    if (have >= 0) return true;     // ya se esta cerrando: pulsar dos veces no reinicia el plazo
    for (int i = 0; i < kMaxCloses; ++i) {
        if (close[i].used) continue;
        memset(&close[i], 0, sizeof(close[i]));
        close[i].used = true;
        close[i].le = le;
        close[i].handle = handle;
        memcpy(close[i].addr, addr, 6);
        return true;
    }
    return false;
}

void BtLinkCtl::Sent(int row, bool ok) {
    if (row < 0 || row >= kMaxCloses || !close[row].used) return;
    close[row].nextSendMs = close[row].ms + static_cast<u32>(ok ? kRetryMs : kFailRetryMs);
}

void BtLinkCtl::Finish(int row) {
    if (row >= 0 && row < kMaxCloses) close[row].used = false;
}

void BtLinkCtl::CancelBecameLink(int row, u16 handle) {
    if (row < 0 || row >= kMaxCloses) return;
    close[row].handle = handle;
    close[row].ms = 0u;
    close[row].nextSendMs = 0u;
}

BtLinkCtl::Action BtLinkCtl::Next() {
    Action a;
    memset(&a, 0, sizeof(a));
    for (int i = 0; i < kMaxCloses; ++i) {
        Close& c = close[i];
        if (!c.used) continue;
        a.row = i;
        a.handle = c.handle;
        memcpy(a.addr, c.addr, 6);
        if (c.ms >= static_cast<u32>(c.handle ? kCloseLimitMs : kCancelLimitMs)) {
            c.used = false;
            a.what = kCloseLocal;
            return a;
        }
        if (c.ms >= c.nextSendMs) {
            c.nextSendMs = c.ms + static_cast<u32>(kRetryMs);
            a.what = c.handle ? kSendDisconnect : (c.le ? kSendLeCancel : kSendCancel);
            return a;
        }
    }
    a.what = kNone;
    return a;
}

void BtLinkCtl::Hold(const u8 addr[6], bool audio, bool le) {
    Dev& d = Touch(addr);
    d.result = kIdle;
    if (d.held) return;
    d.held = true;
    d.audio = audio;
    d.le = le;
    d.closedMs = 0u;
    d.quietMs = 0u;
}

bool BtLinkCtl::IsHeld(const u8 addr[6]) const {
    const int i = FindDev(addr);
    return i >= 0 && dev[i].held;
}

bool BtLinkCtl::AllowIncoming(const u8 addr[6]) {
    const int i = FindDev(addr);
    if (i < 0 || !dev[i].held) return true;
    Dev& d = dev[i];
    const bool ok = !IsClosing(addr) &&
        (d.audio ? (d.quietMs >= kAudioQuietMs || d.closedMs >= kAudioHoldMs) : d.closedMs >= kPadHoldMs);
    d.quietMs = 0u;
    if (ok) d.held = false;
    return ok;
}

bool BtLinkCtl::AllowAdvert(const u8 addr[6]) {
    const int i = FindDev(addr);
    if (i < 0 || !dev[i].held) return true;
    const bool ok = !IsClosing(addr) && dev[i].quietMs >= kBleQuietMs;
    dev[i].quietMs = 0u;
    if (ok) dev[i].held = false;
    return ok;
}

void BtLinkCtl::NoteAttempt(const u8 addr[6]) {
    Dev& d = Touch(addr);
    d.held = false;
    d.result = kConnecting;
    d.attemptMs = 0u;
}

u8 BtLinkCtl::ResultOf(const u8 addr[6]) const {
    const int i = FindDev(addr);
    return i >= 0 ? dev[i].result : static_cast<u8>(kIdle);
}

void BtLinkCtl::SeeAttempt(int i, bool connected, bool inProgress) {
    Dev& d = dev[i];
    if (connected) d.result = kIdle;
    else if (inProgress) d.attemptMs = 0u;
    else if (d.result == kConnecting && d.attemptMs >= kAttemptGraceMs) d.result = kFailed;
}

void BtLinkCtl::Tick(u32 ms, bool bleListening) {
    for (int i = 0; i < kMaxCloses; ++i) {
        if (close[i].used) close[i].ms += ms;
    }
    for (int i = 0; i < kMaxDevs; ++i) {
        Dev& d = dev[i];
        if (!d.used) continue;
        if (d.result == kConnecting) d.attemptMs += ms;
        if (!d.held || IsClosing(d.addr)) continue;
        if (d.closedMs < kAudioHoldMs) d.closedMs += ms;
        if (d.quietMs < kAudioHoldMs && (!d.le || bleListening)) d.quietMs += ms;
    }
}

// ---------------------------------------------------------------------------
// Cierres con acuse (bt_link_ctl.h). Todo en el hilo del adaptador.
// ---------------------------------------------------------------------------
void BtStack::CtlClose(u16 handle, const u8 bdAddr[6], bool le) {
    if (m_ctl.Begin(handle, bdAddr, le)) CtlRun();
    else LogError("[BT-CTL] Sin hueco para otro cierre (h=0x%04X).", static_cast<unsigned>(handle));
}

void BtStack::CancelHidPage() {
    if (!m_hidPendingConnect) return;
    m_hidPendingConnect = false;
    m_hidPendingMs      = 0u;
    CtlClose(0u, m_hidPendingTarget.bdAddr, false);
}

void BtStack::CtlRun() {
    if (!m_transport.sendHciCmd) return;
    for (int guard = 0; guard < 2 * BtLinkCtl::kMaxCloses; ++guard) {
        const BtLinkCtl::Action a = m_ctl.Next();
        if (a.what == BtLinkCtl::kNone) return;
        if (a.what == BtLinkCtl::kCloseLocal) {
            LogError("[BT-CTL] Sin aviso de desconexion h=0x%04X; se cierra el lado de la consola.",
                     static_cast<unsigned>(a.handle));
            if (a.handle != 0u) CloseLocal(a.handle);
            continue;
        }
        bool ok;
        if (a.what == BtLinkCtl::kSendDisconnect) {
            u8 params[3];
            const u16 hLe = BT_LE16(a.handle);
            memcpy(&params[0], &hLe, 2);
            params[2] = 0x13u; // Remote User Terminated Connection
            ok = m_transport.sendHciCmd(HCI_OP_DISCONNECT, params, sizeof(params));
        } else if (a.what == BtLinkCtl::kSendCancel) {
            ok = m_transport.sendHciCmd(HCI_OP_CREATE_CONNECTION_CANCEL, a.addr, 6);
        } else {
            ok = m_transport.sendHciCmd(0x200Eu, 0, 0); // LE_Create_Connection_Cancel
        }
        m_ctl.Sent(a.row, ok);
    }
}

// Deja libre el lado de la consola de un enlace. Los paquetes que el adaptador aun
// tenga de el los devuelve AclCredits por su cuenta: aqui no se inventan creditos.
void BtStack::CloseLocal(u16 handle) {
    if (BtHid_IsHandle(handle)) {
        FreeHidReasmSlot(handle);
        BtHid_OnAclDisconnected(handle);
    } else if (BleHogp_IsHandle(handle)) {
        BleHogp_Reset();
    } else if (handle == m_aclHandle) {
        Reset();
        ShowConsoleNotification(LT(LT_BT_DEVICE_DISCONNECTED));
    }
}

int BtStack::LinkLevel(const u8 bdAddr[6]) const {
    const int hid = BtHid_LinkLevel(bdAddr);
    if (hid != 0) return hid;
    if (m_hidPendingConnect && memcmp(m_hidPendingTarget.bdAddr, bdAddr, 6) == 0) return 1;
    if (m_aclHandle != 0u && memcmp(m_aclPeerAddr, bdAddr, 6) == 0) {
        if (m_streamActive || m_state == BT_CONN_A2DP_STREAMING || m_state == BT_CONN_HFP_ACTIVE) return 2;
        return (m_state == BT_CONN_FAILED) ? 0 : 1;
    }
    if (m_state == BT_CONN_ACL_PENDING && memcmp(m_target.bdAddr, bdAddr, 6) == 0) return 1;
    return m_bleEnabled ? BleHogp_LinkLevel(bdAddr) : 0;
}

bool BtStack::UserDisconnect(const u8 bdAddr[6]) {
    if (!bdAddr) return false;
    u16 handle = 0u;
    const bool page = m_hidPendingConnect && memcmp(m_hidPendingTarget.bdAddr, bdAddr, 6) == 0;
    const bool audio = (m_aclHandle != 0u && memcmp(m_aclPeerAddr, bdAddr, 6) == 0) ||
                       (m_state == BT_CONN_ACL_PENDING && memcmp(m_target.bdAddr, bdAddr, 6) == 0);
    const bool ble = BleHogp_LinkLevel(bdAddr) != 0;
    const bool hid = BtHid_GetHandleByAddr(bdAddr, handle);
    const bool closing = m_ctl.IsClosing(bdAddr);
    m_ctl.Hold(bdAddr, audio, ble);
    if (hid) CtlClose(handle, bdAddr, false);
    if (page) CancelHidPage();
    if (audio) CancelOrDisconnect();
    if (ble) {
        const u16 h = BleHogp_BeginDisconnect();    // 0: solo habia un intento
        CtlClose(h, bdAddr, true);
    }
    const bool any = hid || page || audio || ble;
    LogInfo("[BT-CTL] Desconectar pedido por el usuario: %s.",
            closing ? "ya se estaba cerrando" : (page ? "se cancela el intento"
                    : (any ? "cerrando el enlace" : "no estaba conectado")));
    return any || closing;
}

void BtStack::UserDisconnectAudio() {
    u8 addr[6];
    if (m_aclHandle != 0u) memcpy(addr, m_aclPeerAddr, 6);
    else if (m_state == BT_CONN_ACL_PENDING) memcpy(addr, m_target.bdAddr, 6);
    else { CancelOrDisconnect(); return; }
    UserDisconnect(addr);
}

u32 BtStack::UserDisconnectPads() {
    u32 n = 0u;
    u8 addr[6];
    for (u32 i = 0u; i < static_cast<u32>(BT_HID_MAX_SLOTS); ++i) {
        if (BtHid_GetSlotAddr(i, addr) && UserDisconnect(addr)) ++n;
    }
    if (m_hidPendingConnect) {
        memcpy(addr, m_hidPendingTarget.bdAddr, 6);
        if (UserDisconnect(addr)) ++n;
    }
    if (BleHogp_GetPeerAddr(addr) && UserDisconnect(addr)) ++n;
    return n;
}

// La consola se va a reiniciar o el usuario reinicia el adaptador: todos los enlaces fuera,
// sin retenerlos. No es una desconexion pedida: vuelven solos.
u32 BtStack::CloseAll() {
    u32 n = 0u;
    u8 addr[6];
    u16 handle = 0u;
    for (u32 i = 0u; i < static_cast<u32>(BT_HID_MAX_SLOTS); ++i) {
        if (!BtHid_GetSlotAddr(i, addr) || !BtHid_GetHandleByAddr(addr, handle)) continue;
        CtlClose(handle, addr, false);
        ++n;
    }
    if (m_hidPendingConnect) { CancelHidPage(); ++n; }
    if (m_aclHandle != 0u || m_state == BT_CONN_ACL_PENDING) { CancelOrDisconnect(); ++n; }
    if (BleHogp_GetPeerAddr(addr)) {
        const u16 h = BleHogp_BeginDisconnect();    // 0: solo habia un intento
        CtlClose(h, addr, true);
        ++n;
    }
    return n;
}

// true: el evento era de un cierre en marcha y no debe seguir hacia la pila.
bool BtStack::CtlOnEvent(const u8* evt, u16 len) {
    const u8 code = evt[0];
    if (code == HCI_EVT_DISCONN_COMPLETE && len >= 6u) {
        const u16 h = static_cast<u16>(BT_READ_LE16(&evt[3]) & 0x0FFFu);
        const int row = m_ctl.FindHandle(h);
        if (row < 0) return evt[2] != 0x00u && evt[2] != 0x02u; // un error no es una desconexion
        if (evt[2] == 0x00u || evt[2] == 0x02u) {
            if (evt[2] != 0x00u) m_credits.LinkClosed(h);   // el adaptador ya no lo conocia
            m_ctl.Finish(row);
            return false;
        }
        m_ctl.Sent(row, false);     // rechazado: se repite enseguida
        return true;
    }
    if (code == HCI_EVT_CMD_STATUS && len >= 6u && evt[2] == 0x02u &&
        BT_READ_LE16(&evt[4]) == HCI_OP_DISCONNECT) {
        // "No existe ese enlace": no dice cual. Con un solo cierre en marcha no hay duda.
        int row = -1, n = 0;
        for (int i = 0; i < BtLinkCtl::kMaxCloses; ++i) {
            if (m_ctl.close[i].used && m_ctl.close[i].handle != 0u) { row = i; ++n; }
        }
        if (n == 1) {
            const u16 h = m_ctl.close[row].handle;
            m_credits.LinkClosed(h);
            m_ctl.Finish(row);
            CloseLocal(h);
        }
        return true;
    }
    if (code == 0x0Eu && len >= 6u && evt[5] == 0x02u &&
        BT_READ_LE16(&evt[3]) == HCI_OP_CREATE_CONNECTION_CANCEL) {
        if (len >= 12u) m_ctl.DropCancel(&evt[6]);  // el intento ya habia terminado
        return true;
    }
    if (code == 0x0Eu && len >= 6u && evt[5] == 0x0Cu && BT_READ_LE16(&evt[3]) == 0x200Eu) {
        m_ctl.Finish(m_ctl.FindCancel(0, true));
        return true;
    }
    const bool le = (code == 0x3Eu && len >= 14u && (evt[2] == 0x01u || evt[2] == 0x0Au));
    if (le || (code == HCI_EVT_CONN_COMPLETE && len >= 13u && evt[11] == 0x01u)) {
        const u8 status = le ? evt[3] : evt[2];
        const u16 h = static_cast<u16>(BT_READ_LE16(le ? &evt[4] : &evt[3]) & 0x0FFFu);
        if (status == 0x00u) m_ctl.Finish(m_ctl.FindHandle(h)); // numero reutilizado: el viejo ya no esta
        const u8* addr = le ? &evt[8] : &evt[5];
        // Al cancelar un intento BLE algunos adaptadores no dicen la direccion.
        const int row = m_ctl.FindCancel((le && status != 0x00u) ? 0 : addr, le);
        if (row < 0) {
            if (status != 0x00u || !m_ctl.IsHeld(addr)) return false;
            // Se acepto justo antes de que el usuario pidiera desconectarlo.
            CtlClose(h, addr, le);
            return true;
        }
        if (status == 0x00u) {
            m_ctl.CancelBecameLink(row, h);
            CtlRun();
        } else {
            m_ctl.Finish(row);
        }
        return true;
    }
    return false;
}

void BtStack::CtlTick(u32 elapsedMs) {
    m_ctl.Tick(elapsedMs, m_bleEnabled && BleLink_IsScanning());
    CtlRun();
    for (int i = 0; i < BtLinkCtl::kMaxDevs; ++i) {
        const BtLinkCtl::Dev& d = m_ctl.dev[i];
        if (!d.used || d.result == BtLinkCtl::kIdle) continue;
        const int level = LinkLevel(d.addr);
        m_ctl.SeeAttempt(i, level == 2, level == 1);
    }
}
