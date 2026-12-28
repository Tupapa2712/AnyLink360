// SPDX-License-Identifier: GPL-3.0-or-later
#include "guide_tabs.h"
#include "config_store.h"
#include "dev_restart.h"
#include "guide_panel.h"
#include "hud_font_map.h"
#include "lang.h"
#include "utf8_wide.h"
#include "wifi/wifi_ui_state.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#pragma optimize("s", on) // interfaz: que ocupe poco
#endif

namespace {

enum RowKind {
    R_VOL_BT = 1, R_VOL_USB, R_OUTPUT, R_MUTE_ALL,
    R_GAIN, R_LEVEL, R_MUTE_MIC, R_INPUT,
    R_DEVICE, R_PAIR, R_ALL_OFF, R_NO_DEVICES,
    R_NETWORK, R_SIGNAL, R_JOIN,
    R_MORE, R_SEARCH, R_FOUND, R_NAME, R_NO, R_YES,
    R_RESTART, R_RESET
};

const u32 kIdleMs = 15000u;
const u32 kSearchIdleMs = 45000u;   // una busqueda dura hasta 30 s
const u16 kUp = 0x0001u, kDown = 0x0002u, kLeft = 0x0004u, kRight = 0x0008u;
const u16 kLB = 0x0100u, kRB = 0x0200u, kA = 0x1000u, kB = 0x2000u, kX = 0x4000u, kY = 0x8000u;

GpNav g_nav;    // la ultima pestana y fila, hasta apagar la consola

template <size_t N> void Put(char (&dst)[N], const wchar_t* text) {
    dst[0] = '\0';
    HudFont_Add(dst, N, text);
}

template <size_t N> void PutUtf8(char (&dst)[N], const char* text) {
    wchar_t w[64];
    Utf8ToWideSafe(w, 64u, text);
    Put(dst, w);
}

const wchar_t* OutputName(int mode) {
    static const wchar_t* const kNames[3] = { L"BLUETOOTH", L"USB", L"TV" };
    return (mode & 3) == 0 ? LT(LT_PN_AUTO) : kNames[(mode & 3) - 1];
}

const wchar_t* OnOff(bool on) { return on ? LT(LT_GP_ON) : LT(LT_PN_OFF); }

bool IsHid(int kind) { return kind == BT_KIND_GAMEPAD || kind == BT_KIND_KEYBOARD || kind == BT_KIND_MOUSE; }

u8 KindIcon(int kind) {
    switch (kind) {
        case BT_KIND_AUDIO:    return HUD_AL_I_AUDIO;
        case BT_KIND_GAMEPAD:  return HUD_AL_I_PAD;
        case BT_KIND_KEYBOARD: return HUD_AL_I_KEYS;
        case BT_KIND_MOUSE:    return HUD_AL_I_MOUSE;
        default:               return HUD_AL_I_BT;
    }
}

// Filas de "Reiniciar dispositivos": todos, y luego los que mas se usan primero.
u32 RestartMask(int i) {
    static const u8 kKind[5] = { DK_BT, DK_ETH, DK_WIFI, DK_AUDIO, DK_HID };
    return i == 0 ? DK_ALL : 1u << kKind[i - 1];
}

const wchar_t* RestartName(u32 mask) {
    switch (mask) {
        case 1u << DK_BT:    return L"BLUETOOTH";
        case 1u << DK_ETH:   return L"ETHERNET";
        case 1u << DK_WIFI:  return L"WI-FI";
        case 1u << DK_AUDIO: return LT(LT_PN_USB_AUDIO);
        case 1u << DK_HID:   return LT(LT_PN_USB_PADS);
        default:             return LT(LT_PN_ALL);
    }
}

const u32 kRstRunning = 0x40000000u;

void SsidText(char* out, const unsigned char* ssid, unsigned len) {
    if (len > 32u) len = 32u;
    memcpy(out, ssid, len);
    out[len] = '\0';
}

} // namespace

void GuideTabs::AddRow(int kind, int arg) {
    if (rows >= kMaxRows) return;
    row[rows].kind = static_cast<u8>(kind);
    row[rows].arg = static_cast<u8>(arg);
    ++rows;
}

int& GuideTabs::At() { return (view == VIEW_TABS) ? g_nav.row[g_nav.tab] : viewRow; }

void GuideTabs::BuildRows() {
    rows = 0;
    if (view == VIEW_CONFIRM) {
        AddRow(R_NAME, 0);
        AddRow(R_NO, 0);
        AddRow(R_YES, 0);
        if (viewRow < 1) viewRow = 1;
        viewTop = 0;
        return;
    }
    if (view == VIEW_RESTART) {
        for (int i = 0; i < 6; ++i) AddRow(R_RESET, i);
        GpNav::FitTo(viewRow, viewTop, rows);
        return;
    }
    if (view == VIEW_SEARCH) {
        AddRow(R_SEARCH, 0);
        const unsigned n = st.deviceCount < ANYLINK_IPC_MAX_DEVICES ? st.deviceCount : ANYLINK_IPC_MAX_DEVICES;
        for (unsigned i = 0u; i < n; ++i) {
            if (st.devices[i].isSaved == 0u && st.devices[i].macStr[0]) AddRow(R_FOUND, static_cast<int>(i));
        }
        GpNav::FitTo(viewRow, viewTop, rows);
        return;
    }
    switch (g_nav.tab) {
        case GP_TAB_SOUND:
            AddRow(R_VOL_BT, 0);
            AddRow(R_VOL_USB, 0);
            AddRow(R_OUTPUT, 0);
            AddRow(R_MUTE_ALL, 0);
            break;
        case GP_TAB_MIC:
            AddRow(R_GAIN, 0);
            AddRow(R_LEVEL, 0);
            AddRow(R_MUTE_MIC, 0);
            AddRow(R_INPUT, 0);
            break;
        case GP_TAB_BT:
            for (int i = 0; i < devCount; ++i) AddRow(R_DEVICE, i);
            if (devCount == 0) AddRow(R_NO_DEVICES, 0);
            AddRow(R_PAIR, 0);
            AddRow(R_ALL_OFF, 0);
            AddRow(R_RESTART, 0);
            break;
        default:
            AddRow(R_NETWORK, 0);
            AddRow(R_SIGNAL, 0);
            for (int i = 0; i < netCount; ++i) AddRow(R_JOIN, i);
            AddRow(R_RESTART, 0);
            break;
    }
    AddRow(R_MORE, 0);
    g_nav.Fit(rows);
}

void GuideTabs::Refresh(u32 now, bool force) {
    if (force || now - statusMs >= 200u) {
        statusMs = now;
        memset(&st, 0, sizeof(st));
        memset(&usb, 0, sizeof(usb));
        AnyLink360_GetStatus(&st);
        AnyLink360_GetUsbAudioStatus(&usb);
        if (view == VIEW_RESTART) rst = AnyLink360_DevRestart(ANYLINK_DEV_GET, 0u);
        if (st.isScanning != 0u) searchSeen = true;
    }
    if (force || now - listMs >= 400u) {
        listMs = now;
        // La fila elegida sigue al dispositivo, no a la posicion: al conectarse sube.
        char chosen[18];
        chosen[0] = '\0';
        if (devCount > 0 && g_nav.row[GP_TAB_BT] < devCount) {
            memcpy(chosen, dev[g_nav.row[GP_TAB_BT]].mac, sizeof(chosen));
        }
        const int before = devCount;
        const bool below = !force && before > 0 && g_nav.row[GP_TAB_BT] >= before;
        AnyLinkBtDevice seen[GP_LIST_MAX];
        uint32_t used[GP_LIST_MAX];
        int order[GP_LIST_MAX];
        int n = 0;
        for (unsigned long i = 0u; n < GP_LIST_MAX; ++i) {
            seen[n].cbSize = sizeof(seen[n]);
            const unsigned long r = AnyLink360_BtDevice(ANYLINK_BT_LIST, i, &seen[n]);
            if ((r & 0x100u) == 0u || i >= (r & 0xFFu)) break;
            used[n] = seen[n].lastUsed;
            ++n;
        }
        devCount = GpSortRecent(used, n, order);
        for (int i = 0; i < devCount; ++i) dev[i] = seen[order[i]];
        int& at = g_nav.row[GP_TAB_BT];
        for (int i = 0; chosen[0] && i < devCount; ++i) {
            if (_stricmp(dev[i].mac, chosen) != 0) continue;
            at = i;
            break;
        }
        // En las filas de debajo de la lista, la misma aunque la lista cambie de largo.
        if (below && devCount > 0) at += devCount - before;
    }
    if (force || now - wifiMs >= 1000u) {
        wifiMs = now;
        memset(&wifi, 0, sizeof(wifi));
        wifi.cbSize = sizeof(wifi);
        netCount = 0;
        if (AnyLink360_WifiInfo(&wifi) != 0u && wifi.enabled != 0u) {
            for (int i = 0; i < kMaxNets; ++i) {
                const unsigned long r = AnyLink360_WifiList(ANYLINK_WIFI_LIST_SAVED, i, &net[i]);
                if ((r & 0x100u) == 0u || i >= static_cast<int>(r & 0xFFu)) break;
                netCount = i + 1;
            }
        }
    }
}

void GuideTabs::Say(u32 now, const wchar_t* label, const wchar_t* value) {
    Put(notice, label);
    if (value) {
        HudFont_Add(notice, sizeof(notice), L": ");
        HudFont_Add(notice, sizeof(notice), value);
    }
    noticeMs = now;
    noticeFor = GP_NOTICE_MS;
}

void GuideTabs::SayDevice(u32 now, const wchar_t* label, const char* name) {
    wchar_t w[64];
    Utf8ToWideSafe(w, 64u, name);
    Say(now, label, w);
}

void GuideTabs::SetBar(int kind, int dir, u32 now) {
    wchar_t text[8];
    int v = 0;
    const wchar_t* label = L"BLUETOOTH";
    if (kind == R_VOL_BT) {
        v = GpBarStep(st.volumePercent, dir);
        if (st.muted && dir > 0) { st.muted = 0u; AnyLink360_SetMute(0u); }
        st.volumePercent = static_cast<u8>(v);
        AnyLink360_SetVolume(static_cast<unsigned long>(v));
    } else if (kind == R_VOL_USB) {
        label = L"USB";
        v = GpBarStep(usb.volumePercent, dir);
        if (usb.muted && dir > 0) { usb.muted = 0u; AnyLink360_SetUsbAudioMute(0u); }
        usb.volumePercent = static_cast<u8>(v);
        AnyLink360_SetUsbAudioVolume(static_cast<unsigned long>(v));
    } else {
        label = LT(LT_PN_GAIN);
        v = GpBarStep(st.micVolumePercent, dir);
        if (dir > 0) st.micMuted = 0u;
        st.micVolumePercent = static_cast<u8>(v);
        AnyLink360_SetMicControl(static_cast<unsigned long>(v), st.micMuted ? 1u : 0u);
    }
    _snwprintf(text, 7, L"%d%%", v);
    text[7] = L'\0';
    Say(now, label, text);
}

void GuideTabs::ToggleMute(int kind, u32 now) {
    bool on;
    const wchar_t* label = LT(LT_GP_SOUND);
    if (kind == R_VOL_BT) {
        label = L"BLUETOOTH";
        on = st.muted == 0u;
        st.muted = on ? 1u : 0u;
        AnyLink360_SetMute(st.muted);
    } else if (kind == R_VOL_USB) {
        label = L"USB";
        on = usb.muted == 0u;
        usb.muted = on ? 1u : 0u;
        AnyLink360_SetUsbAudioMute(usb.muted);
    } else if (kind == R_MUTE_ALL) {
        on = !(st.muted != 0u && usb.muted != 0u);
        st.muted = usb.muted = on ? 1u : 0u;
        AnyLink360_SetMute(st.muted);
        AnyLink360_SetUsbAudioMute(usb.muted);
    } else {
        label = LT(LT_GP_MIC);
        on = st.micMuted == 0u;
        st.micMuted = on ? 1u : 0u;
        AnyLink360_SetMicControl(st.micVolumePercent, st.micMuted);
    }
    Say(now, label, on ? LT(LT_GP_MUTE) : LT(LT_GP_ON));
}

void GuideTabs::Connect(const char* mac, const char* name, int kind, u32 now) {
    if (AnyLink360_ConnectDevice(mac) == 0u) {
        SayDevice(now, LT(LT_PN_FAILED), name);
    } else if (IsHid(kind)) {
        // Casi ningun mando contesta a la llamada: es el quien llama al pulsar su boton.
        Say(now, LT(LT_PN_PRESS), NULL);
        noticeFor = GP_PRESS_MS;
    } else {
        SayDevice(now, LT(LT_PN_CONNECTING), name);
    }
    listMs = now - 400u;
}

void GuideTabs::Ask(const char* mac, const char* name, bool forget) {
    memcpy(askMac, mac, sizeof(askMac));
    memcpy(askName, name, sizeof(askName));
    askForget = forget;
    askRestart = 0u;
    view = VIEW_CONFIRM;
    viewRow = 1; // en "No"
}

void GuideTabs::Search(u32 now) {
    if (st.dongleConnected == 0u || AnyLink360_StartScan() == 0u) {
        Say(now, L"BLUETOOTH", st.dongleConnected ? LT(LT_PN_FAILED) : LT(LT_GP_ST_NO_ADAPTER));
        return;
    }
    view = VIEW_SEARCH;
    viewRow = viewTop = 0;
    searchSeen = false;
    searchMs = now;
}

void GuideTabs::Open(u32 now, int tab) {
    memset(this, 0, sizeof(*this));
    edges.Reset();
    activityMs = now;
    if (tab >= 0 && tab < GP_TAB_COUNT) g_nav.tab = tab;
    Refresh(now, true);
    BuildRows();
}

void GuideTabs::Close() {
    if (view == VIEW_SEARCH) AnyLink360_StopScan();
    view = VIEW_TABS;
}

GpResult GuideTabs::Accept(u32 now) {
    const Row r = row[At()];
    switch (r.kind) {
        case R_VOL_BT:
        case R_VOL_USB:
        case R_MUTE_ALL:
            ToggleMute(r.kind, now);
            break;
        case R_GAIN:
        case R_MUTE_MIC:
            ToggleMute(R_MUTE_MIC, now);
            break;
        case R_OUTPUT:
            Sideways(1, now);
            break;
        case R_DEVICE: {
            const AnyLinkBtDevice& d = dev[r.arg];
            if (d.link & (BT_LINK_CONNECTED | BT_LINK_CONNECTING)) Ask(d.mac, d.name, false);
            else if ((d.link & BT_LINK_CLOSING) == 0u) Connect(d.mac, d.name, d.kind, now);
            break;
        }
        case R_ALL_OFF: {
            char none[18] = "", noName[64] = "";
            Ask(none, noName, false);
            break;
        }
        case R_PAIR:
            Search(now);
            break;
        case R_RESTART:
            rst = AnyLink360_DevRestart(ANYLINK_DEV_GET, 0u);
            view = VIEW_RESTART;
            viewRow = viewTop = 0;
            break;
        case R_RESET: {
            const u32 why = (rst >> 20) & 7u;
            if (rst & kRstRunning) break;
            if (rst == 0u || why != DEV_FREE) {
                Say(now, rst == 0u ? LT(LT_PN_FAILED) : why == DEV_BLOCK_CLOUD ? LT(LT_PN_NOT_CLOUD)
                       : why == DEV_BLOCK_UPDATE ? LT(LT_PN_NOT_UPDATE) : LT(LT_PN_WAIT), NULL);
                noticeFor = GP_PRESS_MS;
                break;
            }
            char none[18] = "", noName[64] = "";
            Ask(none, noName, false);
            askRestart = RestartMask(r.arg);
            break;
        }
        case R_SEARCH:
            if (st.isScanning == 0u) Search(now);
            break;
        case R_FOUND: {
            const AnyLinkIpcDevice d = st.devices[r.arg];
            Close();
            Connect(d.macStr, d.name[0] ? d.name : d.macStr, BT_KIND_UNKNOWN, now);
            break;
        }
        case R_JOIN: {
            AnyLinkWifiRequest q;
            memset(&q, 0, sizeof(q));
            memcpy(q.ssid, net[r.arg].ssid, sizeof(q.ssid));
            q.ssidLen = net[r.arg].ssidLen;
            char name[33];
            SsidText(name, q.ssid, q.ssidLen);
            const bool ok = AnyLink360_WifiDo(ANYLINK_WIFI_DO_JOIN, 0u, &q) == (0x100u | ANYLINK_WIFI_R_OK);
            SayDevice(now, ok ? LT(LT_PN_CONNECTING) : LT(LT_PN_FAILED), name);
            break;
        }
        case R_YES: {
            if (askRestart != 0u) {
                rst = AnyLink360_DevRestart(ANYLINK_DEV_START, askRestart);
                view = VIEW_RESTART;
                viewRow = viewTop = 0;
                break;
            }
            if (askMac[0] == '\0') {
                AnyLink360_DisconnectControllers();
                Say(now, LT(LT_PN_CLOSING), NULL);
            } else if (askForget) {
                AnyLink360_ForgetDeviceByMac(askMac);
                SayDevice(now, LT(LT_PN_REMOVE), askName);
            } else {
                AnyLinkBtDevice d;
                memset(&d, 0, sizeof(d));
                d.cbSize = sizeof(d);
                memcpy(d.mac, askMac, sizeof(d.mac));
                const bool ok = AnyLink360_BtDevice(ANYLINK_BT_DISCONNECT, 0u, &d) != 0u;
                SayDevice(now, ok ? LT(LT_PN_CLOSING) : LT(LT_PN_FAILED), askName);
            }
            view = VIEW_TABS;
            listMs = now - 400u;
            break;
        }
        case R_NO:
            view = askRestart != 0u ? VIEW_RESTART : VIEW_TABS;
            viewRow = viewTop = 0;
            break;
        case R_MORE:
            return GP_MANAGER;
        default:
            break;
    }
    return GP_STAY;
}

void GuideTabs::Sideways(int dir, u32 now) {
    const Row r = row[At()];
    if (r.kind == R_VOL_BT || r.kind == R_VOL_USB || r.kind == R_GAIN) {
        SetBar(r.kind, dir, now);
    } else if (r.kind == R_OUTPUT) {
        usb.outputMode = static_cast<u8>((usb.outputMode + 4 + dir) % 4);
        AnyLink360_SetAudioOutputMode(usb.outputMode);
        Say(now, LT(LT_PN_OUTPUT), OutputName(usb.outputMode));
    }
}

GpResult GuideTabs::Frame(u16 buttons, short thumbX, u32 now) {
    Refresh(now, false);
    BuildRows();
    const u16 fresh = edges.Pressed(buttons);
    if (buttons != 0u || thumbX < -16000 || thumbX > 16000) activityMs = now;

    const int dirTab = (buttons & kLB) ? -1 : (buttons & kRB) ? 1 : 0;
    const int stepTab = repTab.Step(dirTab, now, 500u, 300u);
    if (stepTab != 0 && view == VIEW_TABS) {
        g_nav.MoveTab(stepTab);
        BuildRows();
    }
    const int stepY = repY.Step((buttons & kUp) ? -1 : (buttons & kDown) ? 1 : 0, now, 350u, 130u);
    if (stepY != 0) {
        if (view == VIEW_TABS) {
            g_nav.MoveRow(stepY, rows);
        } else if (view == VIEW_CONFIRM) {
            viewRow = viewRow == 1 ? 2 : 1;
        } else {
            viewRow = (viewRow + stepY + rows) % rows;
            GpNav::FitTo(viewRow, viewTop, rows);
        }
    }
    const int dirX = ((buttons & kLeft) || thumbX < -16000) ? -1 : ((buttons & kRight) || thumbX > 16000) ? 1 : 0;
    const int stepX = repX.Step(dirX, now, 240u, 90u);
    const Row r = row[At()];
    if (stepX != 0) {
        const bool first = repX.since == now;
        if (r.kind == R_VOL_BT || r.kind == R_VOL_USB || r.kind == R_GAIN) {
            Sideways(stepX, now);
        } else if (first && r.kind == R_OUTPUT) {
            Sideways(stepX, now);
        } else if (first && (r.kind == R_MUTE_ALL || r.kind == R_MUTE_MIC)) {
            ToggleMute(r.kind, now);
        } else if (first && r.kind == R_DEVICE) {
            Ask(dev[r.arg].mac, dev[r.arg].name, true);
            BuildRows();
        }
    }
    if (fresh & kX) ToggleMute(R_MUTE_MIC, now);
    if ((fresh & kY) && view == VIEW_TABS) {
        int at = -1;
        for (int i = 0; i < devCount && at < 0; ++i) {
            if ((dev[i].link & (BT_LINK_CONNECTED | BT_LINK_CONNECTING | BT_LINK_CLOSING)) == 0u) at = i;
        }
        if (at >= 0) Connect(dev[at].mac, dev[at].name, dev[at].kind, now);
        else Say(now, LT(LT_GP_CONNECT), LT(LT_PN_NONE));
    }
    if (fresh & kB) {
        if (view == VIEW_TABS) return GP_CLOSE;
        Close();
    } else if (fresh & kA) {
        const GpResult done = Accept(now);
        if (done != GP_STAY) return done;
    }
    BuildRows();
    if (notice[0] && now - noticeMs >= noticeFor) notice[0] = '\0';
    if (now - activityMs >= (view == VIEW_SEARCH || view == VIEW_RESTART ? kSearchIdleMs : kIdleMs)) return GP_CLOSE;
    return GP_STAY;
}

void GuideTabs::Compose(struct hud_state* out) const {
    memset(out, 0, sizeof(*out));
    out->visible = HUD_ANYLINK;
    out->lang = static_cast<u8>(Lang_Get());
    struct hud_al& al = out->al;
    Put(al.tabs[0], LT(LT_GP_SOUND));
    Put(al.tabs[1], LT(LT_GP_MIC));
    Put(al.tabs[2], L"BLUETOOTH");
    Put(al.tabs[3], L"WI-FI");
    al.tab = static_cast<u8>(g_nav.tab);
    memcpy(al.notice, notice, sizeof(al.notice));

    bool linked = false, waiting = false;
    for (int i = 0; i < devCount; ++i) {
        if (dev[i].link & BT_LINK_CONNECTED) linked = true;
        if (dev[i].link & (BT_LINK_CONNECTING | BT_LINK_CLOSING | BT_LINK_FAILED)) waiting = true;
    }
    const bool micOn = usb.micReady != 0u || st.hfpActive != 0u;
    const bool playing = usb.streaming != 0u || st.streamActive != 0u;
    al.state[0] = st.dongleConnected == 0u ? HUD_AL_GREY : st.hciReady == 0u ? HUD_AL_WAIT
                : linked ? HUD_AL_GOOD : waiting ? HUD_AL_WAIT : HUD_AL_GREY;
    al.state[1] = (micOn && st.micMuted == 0u) ? HUD_AL_GOOD : HUD_AL_GREY;
    al.state[2] = playing ? HUD_AL_GOOD : (usb.attached != 0u && usb.ready == 0u) ? HUD_AL_WAIT : HUD_AL_GREY;
    al.state[3] = (wifi.enabled == 0u || wifi.ui == WIFI_UI_NONE) ? HUD_AL_GREY
                : wifi.ui == WIFI_UI_CONNECTED ? HUD_AL_GOOD : HUD_AL_WAIT;

    const int at = view == VIEW_TABS ? g_nav.row[g_nav.tab] : viewRow;
    const int top = view == VIEW_TABS ? g_nav.top[g_nav.tab] : viewTop;
    const int shown = rows - top < GP_VISIBLE_ROWS ? rows - top : GP_VISIBLE_ROWS;
    al.sel = static_cast<u8>(at - top);
    al.rows = static_cast<u8>(shown);
    al.more = static_cast<u8>((top > 0 ? 1 : 0) | (top + shown < rows ? 2 : 0));
    for (int i = 0; i < shown; ++i) {
        const Row r = row[top + i];
        struct hud_al_row& q = al.row[i];
        q.bar = HUD_AL_NO_BAR;
        switch (r.kind) {
            case R_VOL_BT:
                Put(q.text, L"BLUETOOTH");
                q.bar = st.volumePercent;
                q.ink = st.muted ? HUD_AL_BAD : HUD_AL_TEXT;
                break;
            case R_VOL_USB:
                Put(q.text, L"USB");
                q.bar = usb.volumePercent;
                q.ink = usb.muted ? HUD_AL_BAD : HUD_AL_TEXT;
                break;
            case R_OUTPUT:
                Put(q.text, LT(LT_PN_OUTPUT));
                Put(q.value, OutputName(usb.outputMode));
                break;
            case R_MUTE_ALL:
                Put(q.text, LT(LT_GP_MUTE));
                Put(q.value, OnOff(st.muted != 0u && usb.muted != 0u));
                break;
            case R_GAIN:
                Put(q.text, LT(LT_PN_GAIN));
                q.bar = st.micVolumePercent;
                q.ink = st.micMuted ? HUD_AL_BAD : HUD_AL_TEXT;
                break;
            case R_LEVEL: {
                const u32 level = static_cast<u32>(st.micLevel) * 200u / 32767u;
                Put(q.text, LT(LT_PN_LEVEL));
                q.bar = static_cast<u8>(level > 100u ? 100u : level);
                break;
            }
            case R_MUTE_MIC:
                Put(q.text, LT(LT_GP_MUTE));
                Put(q.value, OnOff(st.micMuted != 0u));
                break;
            case R_INPUT:
                Put(q.text, LT(LT_PN_INPUT));
                Put(q.value, usb.micReady ? L"USB" : st.hfpActive ? L"BLUETOOTH" : LT(LT_PN_NONE));
                break;
            case R_DEVICE: {
                const AnyLinkBtDevice& d = dev[r.arg];
                PutUtf8(q.text, d.name[0] ? d.name : d.mac);
                q.icon = KindIcon(d.kind);
                if (d.link & BT_LINK_CLOSING) {
                    Put(q.value, LT(LT_PN_CLOSING));
                    q.ink = HUD_AL_WAIT;
                } else if (d.link & BT_LINK_CONNECTED) {
                    Put(q.value, LT(LT_GP_CONNECTED));
                    q.ink = HUD_AL_GOOD;
                    if (d.battery <= 100u) {
                        wchar_t pct[8];
                        _snwprintf(pct, 7, L" %u%%", static_cast<unsigned>(d.battery));
                        pct[7] = L'\0';
                        HudFont_Add(q.value, sizeof(q.value), pct);
                    }
                } else if (d.link & BT_LINK_CONNECTING) {
                    Put(q.value, LT(LT_PN_CONNECTING));
                    q.ink = HUD_AL_WAIT;
                } else if (d.link & BT_LINK_FAILED) {
                    Put(q.value, LT(LT_PN_FAILED));
                    q.ink = HUD_AL_BAD;
                } else {
                    Put(q.value, LT(LT_GP_DISCONNECTED));
                }
                break;
            }
            case R_NO_DEVICES: Put(q.text, LT(LT_GP_NO_SAVED)); break;
            case R_PAIR:       Put(q.text, LT(LT_PN_PAIR)); break;
            case R_ALL_OFF:    Put(q.text, LT(LT_GP_DISCONNECT_PADS)); break;
            case R_NETWORK:
                Put(q.text, LT(LT_PN_NETWORK));
                if (wifi.enabled == 0u) {
                    Put(q.value, LT(LT_PN_OFF));
                } else if (wifi.ui == WIFI_UI_NONE) {
                    Put(q.value, LT(LT_GP_ST_NO_ADAPTER));
                } else if (wifi.ssidLen != 0u) {
                    char ssid[33];
                    SsidText(ssid, wifi.ssid, wifi.ssidLen);
                    PutUtf8(q.value, ssid);
                    q.ink = HUD_AL_GOOD;
                } else {
                    Put(q.value, wifi.ui == WIFI_UI_CONNECTING || wifi.ui == WIFI_UI_RETRYING
                                     ? LT(LT_PN_CONNECTING) : LT(LT_PN_NONE));
                    q.ink = HUD_AL_WAIT;
                }
                break;
            case R_SIGNAL:
                Put(q.text, LT(LT_PN_SIGNAL));
                q.bar = static_cast<u8>(wifi.ssidLen ? GpSignalPercent(wifi.rssi) : 0);
                break;
            case R_JOIN: {
                char ssid[33];
                SsidText(ssid, net[r.arg].ssid, net[r.arg].ssidLen);
                PutUtf8(q.text, ssid);
                q.icon = HUD_AL_I_WIFI;
                if (net[r.arg].flags & ANYLINK_WIFI_NET_CURRENT) {
                    Put(q.value, LT(LT_GP_CONNECTED));
                    q.ink = HUD_AL_GOOD;
                }
                break;
            }
            case R_MORE: Put(q.text, LT(LT_PN_MORE)); break;
            case R_SEARCH: {
                const bool busy = st.isScanning != 0u || (!searchSeen && statusMs - searchMs < 3000u);
                Put(q.text, busy ? LT(LT_PN_SEARCHING) : LT(LT_PN_AGAIN));
                q.icon = HUD_AL_I_BT;
                break;
            }
            case R_FOUND: {
                const AnyLinkIpcDevice& d = st.devices[r.arg];
                PutUtf8(q.text, d.name[0] ? d.name : d.macStr);
                q.icon = KindIcon(d.deviceKind);
                break;
            }
            case R_NAME:
                if (askRestart != 0u) Put(q.text, RestartName(askRestart));
                else if (askMac[0]) PutUtf8(q.text, askName[0] ? askName : askMac);
                else Put(q.text, LT(LT_GP_DISCONNECT_PADS));
                break;
            case R_NO:  Put(q.text, LT(LT_PN_NO)); break;
            case R_YES: Put(q.text, LT(LT_PN_YES)); break;
            case R_RESTART: Put(q.text, LT(LT_PN_RESTART)); break;
            case R_RESET: {
                const u32 mask = RestartMask(r.arg);
                Put(q.text, RestartName(mask));
                u32 what = (rst & kRstRunning) ? DEV_WAITING : DEV_IDLE;
                if (mask != DK_ALL) for (int k = 0; k < DK_COUNT; ++k) if (mask == 1u << k) what = (rst >> (k * 4)) & 15u;
                if (what == DEV_WAITING) { Put(q.value, LT(LT_PN_WAIT)); q.ink = HUD_AL_WAIT; }
                else if (what == DEV_ABSENT) Put(q.value, LT(LT_PN_NONE));
                else if (what == DEV_OK) { Put(q.value, LT(LT_PN_READY)); q.ink = HUD_AL_GOOD; }
                else if (what == DEV_SHARED) Put(q.value, LT(LT_PN_SHARED));
                else if (what == DEV_NO_ANSWER) { Put(q.value, LT(LT_PN_UNPLUG)); q.ink = HUD_AL_BAD; }
                break;
            }
        }
    }

    // Ayuda: lo que hacen los botones en esta fila y los de siempre.
    const Row cur = row[at];
    const wchar_t* onA = NULL;
    const wchar_t* onSide = NULL;
    char (&h)[38] = al.help[0];
    switch (cur.kind) {
        case R_VOL_BT:
        case R_VOL_USB:
        case R_GAIN:     onA = LT(LT_GP_MUTE); onSide = LT(LT_PN_ADJUST); break;
        case R_OUTPUT:
        case R_MUTE_ALL:
        case R_MUTE_MIC: onSide = LT(LT_GP_CHANGE); break;
        case R_DEVICE:
            onA = (dev[cur.arg].link & (BT_LINK_CONNECTED | BT_LINK_CONNECTING)) ? LT(LT_GP_DISCONNECT) : LT(LT_GP_CONNECT);
            onSide = LT(LT_PN_REMOVE);
            break;
        case R_JOIN:
        case R_FOUND:    onA = LT(LT_GP_CONNECT); break;
        case R_PAIR:
        case R_ALL_OFF:
        case R_RESTART:
        case R_MORE:     onA = L"OK"; break;
        case R_RESET:    if ((rst & kRstRunning) == 0u) onA = L"OK"; break;
        case R_SEARCH:   if (st.isScanning == 0u) onA = L"OK"; break;
        default: break;
    }
    if (view == VIEW_CONFIRM) {
        Put(h, LT(askRestart != 0u ? LT_PN_ASK_RST : askForget ? LT_PN_ASK_DEL : LT_PN_ASK_OFF));
    } else {
        if (onA) {
            HudFont_Add(h, sizeof(h), L"A ");
            HudFont_Add(h, sizeof(h), onA);
        }
        if (onSide) {
            HudFont_Add(h, sizeof(h), onA ? L"  <> " : L"<> ");
            HudFont_Add(h, sizeof(h), onSide);
        }
    }
    char (&h2)[38] = al.help[1];
    // Con el mando elegido sin contestar, lo util es decir que lo despierte.
    if (view == VIEW_TABS && cur.kind == R_DEVICE && IsHid(dev[cur.arg].kind) &&
        (dev[cur.arg].link & BT_LINK_CONNECTED) == 0u &&
        (dev[cur.arg].link & (BT_LINK_CONNECTING | BT_LINK_FAILED)) != 0u) {
        Put(h2, LT(LT_PN_PRESS));
    } else if (view == VIEW_TABS) {
        Put(h2, L"X MIC  Y ");
        HudFont_Add(h2, sizeof(h2), LT(LT_PN_RECONNECT));
        HudFont_Add(h2, sizeof(h2), L"  B ");
        HudFont_Add(h2, sizeof(h2), LT(LT_PN_EXIT));
    } else {
        Put(h2, view == VIEW_CONFIRM ? L"A OK  B " : L"X MIC  B ");
        HudFont_Add(h2, sizeof(h2), LT(LT_PN_BACK));
    }
}
