// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Pantallas del probador de mandos y del asistente de mapeo. Hablan con el plugin y con XInput
// a traves de PadHost, y por eso se prueban en el PC con el mapeo de verdad detras.

#include "pad_cfg.h"
#include "pad_view.h"
#include "pad_wizard.h"

// Nombre del dibujo en el idioma del Manager.
const char* PadScreen_ArtTitle(PadArtId id);

struct PadSkin {        // colores del tema elegido
    D3DCOLOR limeTop, limeBot, textDark, textLight, textDim, panelTop, panelBot, panelEdge, panelSheen;
};

struct PadKeys { bool up, down, left, right, a, b, x, y; };     // recien pulsadas

class PadHost {
public:
    virtual ~PadHost() {}
    virtual bool QueryPad(int index, u32 titleId, AnyLinkPadMapInfo& out) = 0;
    virtual bool PadOp(u32 op, u32 arg, AnyLinkPadMapInfo& io) = 0;
    // Lo que recibe el juego del jugador, y que mando es. false: no hay nadie.
    virtual bool ReadPlayer(int player, PadArtState& st, PadArtDevice& dev) = 0;
    virtual const char* PlayerName(int player) = 0;     // "" si no se sabe
    virtual unsigned NowMs() = 0;
    virtual void Toast(const char* text) = 0;
    virtual int TitleCount() = 0;                       // juegos vistos
    virtual u32 TitleAt(int i) = 0;
    // Ultimo dispositivo sin tabla que se enchufo en este arranque. false: ninguno.
    virtual bool NewDevice(char* out, int cap) { if (cap > 0) out[0] = '\0'; return false; }
    // Guarda el es_input.cfg. shown recibe la ruta para enseñarla.
    virtual bool SaveExport(const char* file, const char* text, int len, char* shown, int cap) = 0;
};

// El mando que se mira por la IPC.
struct PadTap {
    int index;                  // -1: no lo gestiona AnyLink
    unsigned polled;
    AnyLinkPadMapInfo info;     // sin info.text: ese hueco se usa para lo demas
    AnyLinkPadLive live;
    bool hasLive;
};

class PadTester {
public:
    PadTester();
    void Open();
    void Update(PadHost& host, int player);
    void ClearSeen();
    void Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& skin, int player, bool online,
              const char* name, float x, float y, float w, float h, float timeSec);
    bool Online() const { return m_online; }
    const PadArtState& State() const { return m_state; }
    const PadArtState& Drawn() const { return m_drawn; }
    PadArtId Art() const { return m_art; }
    int DeadZone(int side) const { return m_map.deadzone[side]; }
    // El plugin lo gestiona, asi que la guia se puede ver sin que se abra.
    bool OwnsGuide() const { return m_tap.index >= 0; }

private:
    void DrawCompact(XboxClassicRenderer& r, PadView& view, const PadSkin& skin, int player, bool online,
                     const char* name, float x, float y, float w, float h, float timeSec);
    PadTap m_tap;
    PadMap m_map;
    PadArtState m_state;        // lo que recibe el juego
    PadArtState m_drawn;        // lo que se enciende en el dibujo
    PadArtDevice m_dev;
    PadArtId m_art;
    int m_player;
    bool m_online;
    int m_lo[ANYLINK_PERIPH_AXES], m_hi[ANYLINK_PERIPH_AXES], m_rest[ANYLINK_PERIPH_AXES];
    u32 m_seen;
    char m_newDevice[220];
};

class PadWizardScreen {
public:
    PadWizardScreen();
    void Open(PadHost& host, u32 title = 0u);      // title: juego ya elegido, si se ha visto
    // false: hay que salir a la pantalla anterior.
    bool Update(PadHost& host, const PadKeys& keys, unsigned dtMs);
    void Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& skin, PadHost& host,
              float x, float y, float w, float h, float timeSec);
    bool Running() const { return m_running; }
    const PadWizard& Wizard() const { return m_wiz; }
    int Cursor() const { return m_cursor; }

    enum Row { ROW_DEVICE = 0, ROW_KIND, ROW_SCOPE, ROW_GAME, ROW_START, ROW_EXPORT, ROW_DELETE, ROW_COUNT };

private:
    u32 Title(PadHost& host) const;
    bool Refresh(PadHost& host);        // vuelve a leer el mando elegido y su archivo
    bool ScopeOk(int scope) const;
    void Begin(PadHost& host);
    void Finish(PadHost& host);
    void Export(PadHost& host);
    void Delete(PadHost& host);
    void Run(PadHost& host, unsigned dtMs);
    bool Write(PadHost& host, int len, int scope);
    PadArtId Art() const;
    const char* Label(int target) const;
    void DrawSetup(XboxClassicRenderer& r, PadView& view, const PadSkin& skin, PadHost& host, float x, float y, float w, float h, float timeSec);
    void DrawRun(XboxClassicRenderer& r, PadView& view, const PadSkin& skin, float x, float y, float w, float h, float timeSec);
    void DrawRunCompact(const PadSkin& skin) const;

    PadTap m_tap;
    PadWizard m_wiz;
    PadArtDevice m_dev;
    int m_cursor, m_kind, m_scope, m_game;
    int m_fileScope;            // alcance del archivo que hay; 0 ninguno
    bool m_hasSection, m_kindTouched, m_sure, m_running;
    unsigned m_block;           // hasta entonces no se atiende al mando
    u8 m_others;                // botones A, B, X, Y del fotograma anterior, de otros mandos
    u8 m_othersReady;
    unsigned m_usedMs;
    char m_text[ANYLINK_PADMAP_TEXT];
    int m_len;
};

#ifdef PADSCREEN_TEST
struct PadTextProbe { float x0, y0, x1, y1; bool cut; char text[96]; };
extern PadTextProbe g_padText[256];
extern int g_padTextCount;
#endif
