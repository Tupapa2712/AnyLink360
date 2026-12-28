// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Teclado en pantalla del Manager (X3): que teclas hay, que se ha escrito y como
// responde al mando, a un teclado USB y al chatpad. Sin D3D ni XDK: probado en host.
// El dibujo esta en osk_view.cpp. No escribe en ningun log: lo tecleado puede ser
// una clave. Close() borra la memoria.
//
// Para pedir un texto desde otra pantalla (X4: nombres de perfil; X6: frase del
// respaldo) se rellena un OskField y se llama a ManagerApp::AskText.

#include <stddef.h>
#include <wchar.h>

static const int kOskMaxText = 128;

// Mismos bits que XINPUT_GAMEPAD_*.
enum {
    OSKB_UP = 0x0001, OSKB_DOWN = 0x0002, OSKB_LEFT = 0x0004, OSKB_RIGHT = 0x0008,
    OSKB_START = 0x0010, OSKB_BACK = 0x0020, OSKB_L3 = 0x0040, OSKB_R3 = 0x0080,
    OSKB_LB = 0x0100, OSKB_RB = 0x0200,
    OSKB_A = 0x1000, OSKB_B = 0x2000, OSKB_X = 0x4000, OSKB_Y = 0x8000
};

// Lo pulsado ahora en todos los mandos a la vez.
struct OskPad {
    unsigned short buttons;
    unsigned char  lt, rt;
    short          lx, ly;
};

// Comprobacion propia del campo, ademas de los limites.
typedef bool (*OskCheck)(const wchar_t* text, void* ctx);

struct OskField {
    bool     password;      // se oculta; hay tecla para verlo
    bool     basicOnly;     // solo ASCII imprimible (claves Wi-Fi)
    bool     allowEmpty;
    int      minChars;
    int      maxChars;      // hasta kOskMaxText
    int      maxBytes;      // en UTF-8
    OskCheck check;         // NULL: ninguna
    void*    ctx;
};

enum OskResult { OSK_OPEN = 0, OSK_ACCEPT, OSK_CANCEL, OSK_CONSOLE, OSK_LOST };
enum OskNote { OSKN_NONE = 0, OSKN_FULL, OSKN_BASIC, OSKN_SHORT, OSKN_INVALID };
enum OskPageId { OSKP_LETTERS = 0, OSKP_LATIN, OSKP_SYMBOLS, OSKP_ACCENTS };

enum OskKeyKind {
    OSKK_CHAR = 0, OSKK_DEAD, OSKK_SHIFT, OSKK_PAGE, OSKK_SPACE, OSKK_LEFT, OSKK_RIGHT,
    OSKK_DELETE, OSKK_LAYOUT, OSKK_CONSOLE, OSKK_SHOW, OSKK_CANCEL, OSKK_OK
};

struct OskKey {
    unsigned char kind;
    unsigned char w;        // ancho en unidades de 12 por fila
    wchar_t       ch;       // OSKK_CHAR / OSKK_DEAD, en minuscula
};

static const int kOskRows = 6;
static const int kOskCols = 12;

wchar_t OskUpper(wchar_t c);
// Longitud en UTF-8 de un caracter del plano basico.
int OskUtf8Len(wchar_t c);
// Escribe c en UTF-8 con su cero final (out: 4 bytes).
void OskUtf8(wchar_t c, char* out);

class Osk {
public:
    Osk();
    // lang: ManagerLang, elige la distribucion.
    void Open(const OskField& field, int lang);
    void Close();                       // borra todo lo escrito

    // Un fotograma. present: queda algun mando o teclado con el que escribir.
    OskResult Update(const OskPad& pad, unsigned ms, bool present);
    // Tecla nueva de un teclado USB leido por AnyLink (uso HID, modificadores).
    OskResult UsbKey(unsigned usage, unsigned mods);
    // Tecla del teclado de la consola o del chatpad: letra ya traducida o codigo VK.
    OskResult NativeKey(wchar_t ch, unsigned vk);

    const wchar_t* Text() const { return m_text; }
    int  Length() const { return m_len; }
    int  Bytes() const;
    int  Cursor() const { return m_cur; }
    const OskField& Field() const { return m_field; }
    bool Shown() const { return !m_field.password || m_shown; }
    int  Layout() const { return m_layout; }
    int  Page() const { return m_page; }
    int  PageNumber() const;            // 1..PageCount()
    int  PageCount() const;
    int  NextPage() const;              // OskPageId
    int  Shift() const { return m_shift; }          // 0 no, 1 una letra, 2 fijo
    wchar_t Dead() const { return m_dead; }
    int  Note() const { return m_note; }
    bool Popup() const { return m_popupN > 0; }
    int  PopupCount() const { return m_popupN; }
    int  PopupSel() const { return m_popupSel; }
    wchar_t PopupChar(int i) const;
    int  Row() const { return m_row; }
    int  Col() const { return m_col; }
    int  Count(int row) const { return m_count[row]; }
    const OskKey& Key(int row, int col) const { return m_keys[row][col]; }
    // Borde izquierdo de la tecla en medias unidades (0..24).
    int  Left(int row, int col) const;
    bool Disabled(const OskKey& k) const;
    bool CanCompose() const { return !m_field.basicOnly; }

    void SetLayout(int layout);
    bool Select(int row, int col);      // pone el cursor (pruebas y raton)
    OskResult Press();                  // la tecla bajo el cursor

private:
    bool HasPage(int page) const;
    void Build(int page);
    void SetNote(int note) { m_note = note; }
    bool Insert(wchar_t c);
    void Backspace();
    void MoveText(int step);
    void TypeKey(wchar_t c);
    void TypeMark(wchar_t dead);
    OskResult Accept();
    void Vertical(int step);
    void Horizontal(int step);
    void RememberX();
    void OpenPopup();
    void PickPopup();
    void ClosePopup();
    void PageStep(int step);
    bool Repeat(unsigned long bit, unsigned long held, unsigned long pressed, unsigned ms, int& timer);

    OskField m_field;
    int      m_layout, m_page, m_row, m_col, m_wantX;
    int      m_shift, m_note;
    bool     m_shown;
    wchar_t  m_text[kOskMaxText + 1];
    int      m_len, m_cur;
    wchar_t  m_dead;
    wchar_t  m_longBase;                // letra recien escrita con A, para la pulsacion larga
    wchar_t  m_popup[16];
    int      m_popupN, m_popupSel;
    OskKey   m_keys[kOskRows][kOskCols];
    int      m_count[kOskRows];
    bool     m_first;
    unsigned long m_block, m_prev;      // botones que aun no cuentan / del fotograma anterior
    int      m_dirMs, m_delMs, m_ltMs, m_rtMs, m_holdMs, m_lostMs;
    bool     m_usbShiftOnce, m_usbModsSeen;
};

// Borra memoria sin que el compilador lo quite.
void OskWipe(void* p, size_t n);
