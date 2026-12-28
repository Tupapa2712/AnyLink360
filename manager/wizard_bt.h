// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Asistente "Emparejar mando Bluetooth" (6.0 X5): guia sobre lo que el plugin ya
// hace (buscar, conectar, olvidar) y sobre el probador de X2. Habla con la consola
// a traves de BtWizHost, y por eso se prueba en el PC con un adaptador simulado.

#include "i18n.h"
#include "pad_screen.h"
#include "../src/anylink_ipc.h"

class BtWizHost {
public:
    virtual ~BtWizHost() {}
    virtual bool Status(AnyLinkIpcStatus& out) = 0;     // false: sin plugin
    virtual bool Scan(bool start) = 0;
    virtual bool Connect(const char* mac) = 0;
    virtual void Disconnect(const char* mac) = 0;       // solo ese mando
    virtual void DisconnectAudio() = 0;
    virtual bool Forget(const char* mac) = 0;
    virtual void Save() = 0;
    virtual PadHost& Pads() = 0;
    virtual unsigned Held() = 0;                        // XINPUT_GAMEPAD_* mantenidos, de cualquier mando
    virtual unsigned NowMs() = 0;
};

enum BtWizStep {
    BTW_ADAPTER = 0, BTW_TYPE, BTW_HOWTO, BTW_SEARCH, BTW_PICK, BTW_CONNECT, BTW_TEST, BTW_DONE,
    BTW_HELP, BTW_OLD, BTW_CONFIRM, BTW_CABLE
};
enum BtWizAdapter {
    BTA_NO_PLUGIN = 0, BTA_NO_DONGLE, BTA_FW_MISSING, BTA_FW_AIC, BTA_FW_FAILED, BTA_LOADING, BTA_AUDIO,
    BTA_SEARCHING, BTA_READY
};
enum BtWizType {
    BTT_DS4 = 0, BTT_DS5, BTT_SWITCH, BTT_JOYCON, BTT_WII, BTT_XBOX, BTT_DS3, BTT_8BITDO, BTT_OTHER, BTT_CABLE, BTT_COUNT
};
enum BtWizFail { BTF_NONE_FOUND = 0, BTF_CONNECT, BTF_LOST };

BtWizAdapter BtWiz_Adapter(const AnyLinkIpcStatus* st);        // NULL: sin plugin
bool BtWiz_Scans(BtWizType t);                                 // false: el mando se conecta solo
bool BtWiz_Matches(BtWizType t, const char* name);
unsigned BtWiz_Highlight(BtWizType t);                         // botones a encender en el dibujo
PadArtId BtWiz_Art(BtWizType t);

class BtWizard {
public:
    BtWizard();
    void Open(BtWizHost& host);
    // false: hay que salir a la pantalla anterior.
    bool Update(BtWizHost& host, const PadKeys& keys);
    void Leave(BtWizHost& host);        // deja la busqueda y lo que este a medias
    void Tick(BtWizHost& host);         // siempre, con la pantalla abierta o no
    void Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& skin, BtWizHost& host,
              float x, float y, float w, float h, float timeSec);
    ManagerText Prompt(char button) const;          // MT_COUNT: ese boton no hace nada
    // En la prueba todos los botones van al mando: ni la guia ni los menus responden.
    bool Testing() const { return m_step == BTW_TEST; }
    bool OwnsGuide() const { return m_step == BTW_TEST && m_tester.OwnsGuide(); }

    BtWizStep Step() const { return m_step; }
    BtWizAdapter Adapter() const { return m_adapter; }
    BtWizType Type() const { return m_type; }
    BtWizFail Fail() const { return m_fail; }
    int Cursor() const { return m_cursor; }
    int Found() const { return m_found; }
    const AnyLinkIpcDevice& FoundAt(int i) const { return m_list[i]; }
    bool Saved() const { return m_saved; }

private:
    static const int MAX_PADS = 24;
    struct PadKey { unsigned transport, vid, pid, tag, player; };

    void Poll(BtWizHost& host, bool force);
    int  ReadPads(BtWizHost& host, PadKey* out);
    bool NewPad(BtWizHost& host, PadKey& out);
    void Go(BtWizStep step);
    void StartSearch(BtWizHost& host);
    void StopSearch(BtWizHost& host);
    void EndSearch(BtWizHost& host);
    void BuildList();
    void BuildOld();
    void StartConnect(BtWizHost& host, const AnyLinkIpcDevice& dev);
    void Abort(BtWizHost& host);
    void StartTest(BtWizHost& host, const PadKey& pad);
    void Done(BtWizHost& host);
    void Failed(BtWizFail why);
    const AnyLinkIpcDevice* Device(const char* mac) const;
    const AnyLinkIpcDevice* NewLink() const;
    int Seconds() const;

    AnyLinkIpcStatus m_st;
    bool m_online;
    BtWizAdapter m_adapter;
    BtWizStep m_step, m_back;
    BtWizType m_type;
    BtWizFail m_fail;
    int m_cursor, m_scroll;
    unsigned m_now, m_pollMs, m_stepMs, m_stopUntil, m_holdMs, m_padMs, m_lostMs, m_linkMs;
    bool m_seenScan, m_wasSaved, m_saved, m_holdArmed;
    AnyLinkIpcDevice m_list[ANYLINK_IPC_MAX_DEVICES];
    int m_found;
    AnyLinkIpcDevice m_target;      // el que se conecta, o el que se va a borrar
    PadKey m_base[MAX_PADS];
    int m_baseCount;
    char m_savedBefore[ANYLINK_IPC_MAX_DEVICES][18];
    int m_savedBeforeCount;
    char m_linkedBefore[ANYLINK_IPC_MAX_DEVICES][18];
    int m_linkedBeforeCount;
    PadKey m_pad;
    bool m_havePad;
    int m_player;
    PadTester m_tester;
};
