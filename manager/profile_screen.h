// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Perfiles por juego: lista, crear, copiar, borrar y editar con vista previa. Lee y escribe
// con el mismo codigo que el plugin (title_profile_parse.cpp). docs\extra\PERFILES.md.

#include "i18n.h"
#include "pad_screen.h"
#include "title_profile.h"

class ProfileHost {
public:
    virtual ~ProfileHost() {}
    virtual PadHost& Pads() = 0;
    virtual const char* Dir() = 0;                      // la carpeta de AnyLink que usa el plugin
    virtual bool Flag(bool notice) = 0;                 // profiles o profile_notice
    virtual void ToggleFlag(bool notice) = 0;
    virtual int GameCount() = 0;                        // el ultimo abierto, primero
    virtual u32 GameAt(int i) = 0;
    virtual const char* GameName(u32 title) = 0;        // "" si no se sabe
    // Abre el teclado. Al aceptar llega ProfileScreen::Typed.
    virtual void Ask(bool id, const char* now) = 0;
    virtual bool LastKey(unsigned& seq, unsigned& usage) = 0;       // teclado USB
    virtual const char* KeyName(unsigned usage) = 0;
    virtual void OpenWizard(u32 title) = 0;
};

class ProfileScreen {
public:
    ProfileScreen();
    void Open(ProfileHost& host);
    // Al volver de otra pantalla: el mismo perfil donde estaba.
    void Resume(ProfileHost& host);
    // false: hay que salir a la pantalla anterior.
    bool Update(ProfileHost& host, const PadKeys& keys);
    void Typed(ProfileHost& host, const char* text, bool id);
    // Guarda lo que quede por guardar.
    bool Flush(ProfileHost& host);
    void Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& skin, ProfileHost& host,
              float x, float y, float w, float h, float timeSec);
    // Todo lo pulsado va a la vista previa: ni la guia ni los menus responden.
    bool Testing() const { return m_mode == MODE_TEST; }
    ManagerText Prompt(char button) const;              // MT_COUNT: ese boton no hace nada

    enum Mode { MODE_LIST = 0, MODE_PICK, MODE_EDIT, MODE_TEST };
    enum { ROW_ENABLE = 0, ROW_NOTICE, ROW_NEW, ROW_FIRST };        // lista
    enum { EROW_NAME = 0, EROW_SECTION, EROW_FIRST };               // editor
    enum { SEC_KBM = TPS_DEVICE + 1 };

    Mode Where() const { return m_mode; }
    int Cursor() const { return m_cursor; }
    int Rows(ProfileHost& host) const;
    int Count() const { return m_count; }
    u32 Title() const { return m_title; }
    const TitleProfile& Profile() const { return m_prof; }
    const PadArtState& Preview() const { return m_out; }

private:
    static const int MAX_FILES = 128;
    struct Entry { u32 title; char name[40]; bool bad; };
    struct Section { u8 kind, cls; u16 vid, pid; };
    enum FieldKind { F_PAD = 0, F_BUTTON, F_WIZARD, F_KBM, F_KEY, F_KEY2, F_MOUSE };

    void Path(ProfileHost& host, u32 title, const char* ext, char* out, int cap) const;
    bool Load(ProfileHost& host, u32 title);
    bool Save(ProfileHost& host);
    void Refresh(ProfileHost& host);
    void Select(ProfileHost& host);
    void Remove(ProfileHost& host, u32 title);
    void Begin(ProfileHost& host, u32 title);           // editar, y crearlo si no existe
    void Pick(ProfileHost& host, u32 title);
    bool Has(u32 title) const;
    bool Set(ProfileHost& host, const char* section, const char* key, const char* value);
    void NextSection(ProfileHost& host, int step);
    FieldKind Field(int row, int& at) const;
    int  FieldCount() const;
    void Key(FieldKind f, int at, char* out, int cap) const;
    bool Value(FieldKind f, int at, int& v, bool& inherited) const;
    void Change(ProfileHost& host, FieldKind f, int at, int step);
    void Label(FieldKind f, int at, char* out, int cap) const;
    void Badge(ProfileHost& host, FieldKind f, int at, char* out, int cap) const;
    void SectionName(const Section& s, char* out, int cap) const;
    void Tap(ProfileHost& host);
    void Row(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, const char* label,
             const char* badge, bool sel, bool dim) const;
    void DrawSummary(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const;
    void DrawPreview(XboxClassicRenderer& r, PadView& view, const PadSkin& k, float x, float y, float w, float h, float timeSec) const;

    Mode m_mode;
    int m_cursor, m_scroll, m_listCursor;
    Entry m_file[MAX_FILES];
    int m_count;
    u32 m_title, m_copyFrom;    // m_copyFrom: 0 perfil nuevo, si no el que se copia
    Section m_sec;
    TitleProfile m_prof;
    bool m_ok;                  // m_text se entiende (o esta vacio y es nuevo)
    bool m_dirty, m_failed, m_sure;
    bool m_capture, m_seqKnown;
    unsigned m_seq, m_captureMs, m_cancelMs;
    unsigned m_dirtyMs, m_block, m_testMs, m_holdMs, m_lastButtons;
    PadTap m_tap;
    PadArtDevice m_dev;
    PadMap m_shape;
    PadArtState m_out;
    int m_dead[2];              // zona muerta que nota el juego, en %
    char m_text[TPROF_TEXT_MAX + 1];
};
