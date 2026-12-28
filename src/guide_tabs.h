// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "guide_panel_nav.h"
#include "bt_chipset_db.h"
#include "anylink_ipc.h"
#include "ampjack/xbox360/hud_360.h"

// Panel de pestanas de AnyLink (Sonido, Microfono, Bluetooth, Wi-Fi). Lee y cambia todo por
// las mismas funciones que el Manager y deja en un hud_state lo que hay que pintar.
// guide_panel.cpp pone el hilo, los botones y la publicacion; la prueba, los suyos.

enum GpResult { GP_STAY = 0, GP_CLOSE, GP_MANAGER };

struct GuideTabs {
    enum View { VIEW_TABS = 0, VIEW_SEARCH, VIEW_CONFIRM, VIEW_RESTART };
    enum { kMaxRows = GP_LIST_MAX + 4, kMaxNets = 8 };
    struct Row { u8 kind, arg; };

    AnyLinkIpcStatus      st;
    AnyLinkUsbAudioStatus usb;
    AnyLinkWifiInfo       wifi;
    AnyLinkWifiNet        net[kMaxNets];
    AnyLinkBtDevice       dev[GP_LIST_MAX];
    int                   devCount, netCount;
    Row                   row[kMaxRows];
    int                   rows;
    int                   view, viewRow, viewTop;
    char                  askMac[18];       // vacio: todos los mandos
    char                  askName[64];
    bool                  askForget;
    u32                   askRestart;       // tipos (1 << DevKind); 0: la pregunta es de Bluetooth
    u32                   rst;              // AnyLink360_DevRestart; 0: no se pudo
    bool                  searchSeen;       // la busqueda pedida ya se vio en marcha
    u32                   searchMs;
    u32                   activityMs, statusMs, listMs, wifiMs, noticeMs, noticeFor;
    char                  notice[38];
    GpRepeat              repX, repY, repTab;
    GpEdges               edges;

    void Open(u32 now, int tab);   // tab -1: la ultima
    GpResult Frame(u16 buttons, short thumbX, u32 now);
    void Compose(struct hud_state* out) const;
    void Close();

private:
    void Refresh(u32 now, bool force);
    void BuildRows();
    void AddRow(int kind, int arg);
    int& At();
    void Say(u32 now, const wchar_t* label, const wchar_t* value);
    void SayDevice(u32 now, const wchar_t* label, const char* name);
    void SetBar(int kind, int dir, u32 now);
    void ToggleMute(int kind, u32 now);
    void Connect(const char* mac, const char* name, int kind, u32 now);
    void Ask(const char* mac, const char* name, bool forget);
    void Search(u32 now);
    GpResult Accept(u32 now);
    void Sideways(int dir, u32 now);
};
