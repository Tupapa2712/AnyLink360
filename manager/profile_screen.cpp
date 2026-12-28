// SPDX-License-Identifier: GPL-3.0-or-later
#include "profile_screen.h"
#include "file_txn.h"
#include "hid_device_class_policy.h"
#include "pad_draw.h"
#include "profile_cfg.h"
#include "xinput_virtual.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "compact_ui.h"

using namespace paddraw;

namespace {

const int kKbmFields = 12;
const int kVisible = 8;
const unsigned kSaveMs = 900u;          // sin tocar nada: se guarda
const unsigned kCaptureMs = 8000u;
const unsigned kHoldMs = 1000u;         // B mantenido para dejar la prueba
const unsigned kIdleMs = 30000u;        // prueba sin tocar nada

const ManagerText kClassText[HID_CLASS_COUNT] = { MT_PERIPH_GAMEPAD, MT_PERIPH_GUITAR, MT_PERIPH_DRUMS, MT_PERIPH_WHEEL, MT_PERIPH_PEDALS };

const char* ActionText(int a) {
    static const char* const k[12] = { "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "BACK", "START", "L3", "R3" };
    static const ManagerText kDpad[4] = { MT_DPAD_UP, MT_DPAD_DOWN, MT_DPAD_LEFT, MT_DPAD_RIGHT };
    if (a >= 0 && a < 12) return k[a];
    return a == KBM_GUIDE ? MText(MT_GUIDE_BTN) : a >= KBM_DPAD_UP && a < KBM_GUIDE ? MText(kDpad[a - KBM_DPAD_UP]) : "";
}

void Fmt(char* out, int cap, const char* fmt, const char* s) {
    _snprintf(out, static_cast<size_t>(cap - 1), fmt, s);
    out[cap - 1] = '\0';
}

bool IsGame(u32 title) {        // los de tienda empiezan por las dos letras de la editora
    const u32 a = title >> 24, b = (title >> 16) & 0xFFu;
    return a >= 'A' && a <= 'Z' && b >= 'A' && b <= 'Z';
}

int LastGame(ProfileHost& host) {
    for (int i = 0; i < host.GameCount(); ++i) if (IsGame(host.GameAt(i))) return i;
    return -1;
}

// El margen fijo del mando virtual: lo que de verdad recibe el juego.
short Margin(short v) {
    const int m = v < 0 ? -static_cast<int>(v) : v;
    if (m <= XV_STICK_DEADZONE) return 0;
    int o = (m - XV_STICK_DEADZONE) * 32767 / (32767 - XV_STICK_DEADZONE);
    if (o > 32767) o = 32767;
    return static_cast<short>(v < 0 ? -o : o);
}

int Changes(const PadTweaks& t) {
    int n = 0;
    for (int i = 0; i < TPROF_SOURCES; ++i) if (t.map[i]) ++n;
    for (int i = 0; i < TPV_COUNT; ++i) if (t.set & (1u << i)) ++n;
    return n;
}

} // namespace

ProfileScreen::ProfileScreen()
    : m_mode(MODE_LIST), m_cursor(0), m_scroll(0), m_listCursor(0), m_count(0), m_title(0u), m_copyFrom(0u), m_ok(false),
      m_dirty(false), m_failed(false), m_sure(false), m_capture(false), m_seqKnown(false), m_seq(0u), m_captureMs(0u),
      m_cancelMs(0u), m_dirtyMs(0u), m_block(0u), m_testMs(0u), m_holdMs(0u), m_lastButtons(0u) {
    memset(&m_sec, 0, sizeof(m_sec));
    memset(&m_prof, 0, sizeof(m_prof));
    memset(&m_tap, 0, sizeof(m_tap));
    memset(&m_dev, 0, sizeof(m_dev));
    memset(&m_shape, 0, sizeof(m_shape));
    memset(&m_out, 0, sizeof(m_out));
    m_dead[0] = m_dead[1] = 0;
    m_tap.index = -1;
    m_text[0] = '\0';
}

// ---------------------------------------------------------------- Archivos

void ProfileScreen::Path(ProfileHost& host, u32 title, const char* ext, char* out, int cap) const {
    _snprintf(out, static_cast<size_t>(cap - 1), "%s\\profiles\\%08X.ini%s", host.Dir(), static_cast<unsigned>(title), ext);
    out[cap - 1] = '\0';
}

bool ProfileScreen::Load(ProfileHost& host, u32 title) {
    char path[300];
    Path(host, title, "", path, sizeof(path));
    FileTxnFs fs;
    FileTxn_Recover(fs, path);
    size_t n = 0u;
    bool whole = false;
    if (FILE* f = fopen(path, "rb")) {
        n = fread(m_text, 1u, sizeof(m_text) - 1u, f);
        whole = !ferror(f) && fgetc(f) == EOF;
        fclose(f);
    }
    m_text[n] = '\0';
    m_ok = TitleProfile_Parse(m_text, static_cast<u32>(n), m_prof) && whole;
    if (!m_ok) {
        memset(&m_prof, 0, sizeof(m_prof));
        m_text[0] = '\0';
    }
    m_dirty = m_failed = false;
    return m_ok;
}

bool ProfileScreen::Save(ProfileHost& host) {
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\profiles", host.Dir());
    path[sizeof(path) - 1u] = '\0';
    CreateDirectoryA(path, NULL);
    Path(host, m_title, "", path, sizeof(path));
    FileTxnFs fs;
    const bool ok = FileTxn_WriteBuffer(fs, path, m_text, strlen(m_text), false) == TXN_OK;
    m_dirty = !ok;
    m_failed = !ok;
    if (!ok) host.Pads().Toast(MText(MT_M_WRITE_FAIL));
    return ok;
}

bool ProfileScreen::Flush(ProfileHost& host) { return !m_dirty || Save(host); }

void ProfileScreen::Remove(ProfileHost& host, u32 title) {
    static const char* const kExt[6] = { ".new", ".src", ".bak", ".bnw", ".old", "" };
    char path[300];
    FileTxnFs fs;
    for (int i = 0; i < 6; ++i) {
        Path(host, title, kExt[i], path, sizeof(path));
        fs.Remove(path);
    }
    host.Pads().Toast(MText(fs.Exists(path) ? MT_M_WRITE_FAIL : MT_PERIPH_DELETED));
}

bool ProfileScreen::Has(u32 title) const {
    for (int i = 0; i < m_count; ++i) if (m_file[i].title == title) return true;
    return false;
}

void ProfileScreen::Refresh(ProfileHost& host) {
    m_count = 0;
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\profiles\\*", host.Dir());
    path[sizeof(path) - 1u] = '\0';
    WIN32_FIND_DATAA fd;
    const HANDLE h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        // Tambien los .old: un apagon a mitad de guardar deja solo ese.
        char id[9];
        const char* const n = fd.cFileName;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || strlen(n) < 12u) continue;
        if (_stricmp(n + 8, ".ini") != 0 && _stricmp(n + 8, ".ini.old") != 0) continue;
        memcpy(id, n, 8u);
        id[8] = '\0';
        const u32 title = ProfileCfg_ParseId(id);
        if (title == 0u || Has(title) || m_count >= MAX_FILES) continue;
        m_file[m_count++].title = title;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    for (int i = 0; i < m_count; ++i) {
        Entry& e = m_file[i];
        e.bad = !Load(host, e.title);
        const char* name = m_prof.name[0] ? m_prof.name : host.GameName(e.title);
        _snprintf(e.name, sizeof(e.name) - 1u, "%s", name);
        e.name[sizeof(e.name) - 1u] = '\0';
    }
    for (int i = 1; i < m_count; ++i) {         // por nombre; los que no tienen, al final
        const Entry e = m_file[i];
        int j = i;
        for (; j > 0; --j) {
            const Entry& p = m_file[j - 1];
            const int c = !p.name[0] != !e.name[0] ? (p.name[0] ? -1 : 1) : _stricmp(p.name, e.name);
            if (c < 0 || (c == 0 && p.title < e.title)) break;
            m_file[j] = p;
        }
        m_file[j] = e;
    }
}

// Lee el perfil senalado, para el resumen.
void ProfileScreen::Select(ProfileHost& host) {
    const int i = m_cursor - ROW_FIRST;
    m_title = i >= 0 && i < m_count ? m_file[i].title : 0u;
    if (m_title) Load(host, m_title);
}

void ProfileScreen::Open(ProfileHost& host) {
    m_mode = MODE_LIST;
    m_sure = m_capture = false;
    m_block = host.Pads().NowMs() + 200u;
    Refresh(host);
    m_cursor = m_count ? static_cast<int>(ROW_FIRST) : static_cast<int>(ROW_NEW);
    m_scroll = m_listCursor = 0;
    Select(host);
}

void ProfileScreen::Resume(ProfileHost& host) {
    if (m_mode != MODE_EDIT) { Open(host); return; }
    m_block = host.Pads().NowMs() + 200u;
}

void ProfileScreen::Begin(ProfileHost& host, u32 title) {
    const bool exists = Has(title);
    if (exists && !Load(host, title)) {
        host.Pads().Toast(MText(MT_PROF_DAMAGED));
        return;
    }
    m_title = title;
    if (!exists) {
        char name[40];
        _snprintf(name, sizeof(name) - 1u, "%s", host.GameName(title));
        name[sizeof(name) - 1u] = '\0';
        ProfileCfg_CleanName(name);
        strcpy(m_text, "version=1\n");
        ProfileCfg_Set(m_text, sizeof(m_text), "", "name", name);
        m_ok = TitleProfile_Parse(m_text, static_cast<u32>(strlen(m_text)), m_prof);
        if (!Save(host)) { m_dirty = m_failed = false; m_title = 0u; return; }
    }
    if (m_mode == MODE_LIST) m_listCursor = m_cursor;
    m_mode = MODE_EDIT;
    m_cursor = exists ? static_cast<int>(EROW_SECTION) : static_cast<int>(EROW_NAME);
    m_scroll = 0;
    m_sure = false;
    memset(&m_sec, 0, sizeof(m_sec));
    m_tap.index = -1;
    m_tap.polled = host.Pads().NowMs() - 1000u;
    if (!exists && !m_prof.name[0]) host.Ask(false, "");    // sin nombre no se reconoce en la lista
}

void ProfileScreen::Pick(ProfileHost& host, u32 title) {
    if (title == 0u) return;
    if (m_copyFrom == 0u) { Begin(host, title); return; }
    if (title == m_copyFrom) return;
    if (Has(title) && !m_sure) { m_sure = true; return; }
    m_sure = false;
    if (!Load(host, m_copyFrom)) { host.Pads().Toast(MText(MT_PROF_DAMAGED)); return; }
    // El nombre es el del otro juego: el que ya tuviera o el que se conozca.
    char name[40];
    _snprintf(name, sizeof(name) - 1u, "%s", host.GameName(title));
    name[sizeof(name) - 1u] = '\0';
    for (int i = 0; i < m_count; ++i) if (m_file[i].title == title && m_file[i].name[0]) strcpy(name, m_file[i].name);
    ProfileCfg_CleanName(name);
    if (!ProfileCfg_Set(m_text, sizeof(m_text), "", "name", name)) { host.Pads().Toast(MText(MT_PROF_FULL)); return; }
    m_title = title;
    if (!Save(host)) { m_dirty = m_failed = false; return; }
    host.Pads().Toast(MText(MT_PROFILE_SAVED));
    Refresh(host);
    Begin(host, title);
    if (m_mode == MODE_EDIT && !m_prof.name[0]) host.Ask(false, "");
}

void ProfileScreen::Typed(ProfileHost& host, const char* text, bool id) {
    m_block = host.Pads().NowMs() + 300u;
    if (id) {
        const u32 title = ProfileCfg_ParseId(text);
        if (m_mode != MODE_PICK) return;
        if (title == 0u) { host.Pads().Toast(MText(MT_PROF_ID_HINT)); return; }
        m_sure = Has(title) && m_copyFrom != 0u && m_sure;
        if (m_copyFrom != 0u && Has(title)) {       // el aviso de que ya tiene no se veria
            host.Pads().Toast(MText(MT_PROF_HAS));
            return;
        }
        Pick(host, title);
    } else if (m_mode == MODE_EDIT) {
        char name[160];
        _snprintf(name, sizeof(name) - 1u, "%s", text);
        name[sizeof(name) - 1u] = '\0';
        ProfileCfg_CleanName(name);
        Set(host, "", "name", name);
    }
}

// ---------------------------------------------------------------- Edicion

bool ProfileScreen::Set(ProfileHost& host, const char* section, const char* key, const char* value) {
    static char was[TPROF_TEXT_MAX + 1];
    static TitleProfile before;
    strcpy(was, m_text);
    before = m_prof;
    if (ProfileCfg_Set(m_text, sizeof(m_text), section, key, value) &&
        TitleProfile_Parse(m_text, static_cast<u32>(strlen(m_text)), m_prof) && m_prof.errors <= before.errors) {
        if (strcmp(was, m_text) == 0) return true;
        m_dirty = true;
        m_failed = false;
        m_dirtyMs = host.Pads().NowMs();
        return true;
    }
    strcpy(m_text, was);
    m_prof = before;
    host.Pads().Toast(MText(MT_PROF_FULL));
    return false;
}

int ProfileScreen::FieldCount() const {
    return m_sec.kind == SEC_KBM ? kKbmFields + 2 * KBM_ACTION_COUNT + KBM_MOUSE_ACTION_COUNT : TPV_COUNT + TPROF_SOURCES + 1;
}

ProfileScreen::FieldKind ProfileScreen::Field(int row, int& at) const {
    at = row - EROW_FIRST;
    if (m_sec.kind != SEC_KBM) {
        if (at < TPV_COUNT) return F_PAD;
        at -= TPV_COUNT;
        return at < TPROF_SOURCES ? F_BUTTON : F_WIZARD;
    }
    if (at < kKbmFields) return F_KBM;
    at -= kKbmFields;
    if (at < KBM_ACTION_COUNT) return F_KEY;
    at -= KBM_ACTION_COUNT;
    if (at < KBM_ACTION_COUNT) return F_KEY2;
    at -= KBM_ACTION_COUNT;
    return F_MOUSE;
}

void ProfileScreen::Key(FieldKind f, int at, char* out, int cap) const {
    switch (f) {
        case F_PAD:    Fmt(out, cap, "%s", TitleProfile_PadKey(at)->name); break;
        case F_BUTTON: Fmt(out, cap, "button.%s", TitleProfile_ActionName(at)); break;
        case F_KBM:    Fmt(out, cap, "%s", TitleProfile_KbmKey(at)->name); break;
        case F_KEY:    Fmt(out, cap, "key_%s", TitleProfile_ActionName(at)); break;
        case F_KEY2:   Fmt(out, cap, "key2_%s", TitleProfile_ActionName(at)); break;
        case F_MOUSE:  Fmt(out, cap, "mouse_%s", TitleProfile_ActionName(at)); break;
        default:       out[0] = '\0'; break;
    }
}

// v: numero, o KbmAction + 1 (TPROF_NONE nada) en los botones. inherited: lo pone otra seccion.
bool ProfileScreen::Value(FieldKind f, int at, int& v, bool& inherited) const {
    inherited = false;
    v = 0;
    if (f == F_KBM) { v = TitleProfile_KbmValue(m_prof, at); return v >= 0; }
    if (f == F_KEY || f == F_KEY2) {
        v = (f == F_KEY ? m_prof.kbm.keyMap : m_prof.kbm.keyAltMap)[at];
        return (f == F_KEY ? m_prof.kbmMask.keyMap : m_prof.kbmMask.keyAltMap)[at] != 0u;
    }
    if (f == F_MOUSE) { v = m_prof.kbm.mouseMap[at]; return m_prof.kbmMask.mouseMap[at] != 0u; }
    if (f == F_WIZARD) return false;
    for (int i = 0; i < m_prof.count; ++i) {
        const ProfileSection& s = m_prof.sec[i];
        if (s.kind != m_sec.kind || (s.kind == TPS_TYPE && s.cls != m_sec.cls) ||
            (s.kind == TPS_DEVICE && (s.vid != m_sec.vid || s.pid != m_sec.pid))) continue;
        v = f == F_BUTTON ? s.t.map[at] : s.t.val[at];
        if (f == F_BUTTON ? v != 0 : (s.t.set & (1u << at)) != 0u) return true;
    }
    // Lo que le llega de una seccion mas general.
    PadTweaks t;
    if (m_sec.kind == TPS_ALL) return false;
    if (m_sec.kind == TPS_DEVICE && (m_tap.index < 0 || m_tap.info.vid != m_sec.vid || m_tap.info.pid != m_sec.pid)) return false;
    TitleProfile_Resolve(m_prof, m_sec.kind == TPS_DEVICE ? m_sec.vid : 0u, m_sec.pid,
                         m_sec.kind == TPS_TYPE ? m_sec.cls : m_dev.hidClass, t);
    v = f == F_BUTTON ? t.map[at] : t.val[at];
    inherited = f == F_BUTTON ? v != 0 : (t.set & (1u << at)) != 0u;
    return false;
}

// step 0: volver a lo global.
void ProfileScreen::Change(ProfileHost& host, FieldKind f, int at, int step) {
    char key[40], sec[PROFCFG_SECTION], num[16];
    if (f == F_WIZARD) return;
    Key(f, at, key, sizeof(key));
    if (m_sec.kind == SEC_KBM) strcpy(sec, "[kbm]");
    else ProfileCfg_Section(m_sec.kind, m_sec.cls, m_sec.vid, m_sec.pid, sec, sizeof(sec));
    int v;
    bool inherited;
    const bool set = Value(f, at, v, inherited);
    if (step == 0) { if (set) Set(host, sec, key, NULL); return; }
    const ProfileKey* const pk = f == F_PAD ? TitleProfile_PadKey(at) : f == F_KBM ? TitleProfile_KbmKey(at) : NULL;
    if (f == F_BUTTON) {
        // Global, cada boton, ninguno, y otra vez global.
        const int n = KBM_ACTION_COUNT + 2;
        const int cur = !set ? 0 : v == TPROF_NONE ? n - 1 : v;
        const int to = (cur + step + n) % n;
        Set(host, sec, key, to == 0 ? NULL : to == n - 1 ? "none" : TitleProfile_ActionName(to - 1));
        return;
    }
    if (!pk || pk->hi <= 2u) {      // pocas opciones: dan la vuelta y pasan por global
        const int n = (f == F_MOUSE ? 6 : pk ? pk->hi + 1 : 1) + 1;
        const int to = ((set ? (pk || f == F_MOUSE ? v + 1 : 1) : 0) + step + n) % n;
        _snprintf(num, sizeof(num) - 1u, "%d", to - 1);
        num[sizeof(num) - 1u] = '\0';
        Set(host, sec, key, to == 0 ? NULL : num);
        return;
    }
    const int by = pk->hi <= 40u ? 1 : pk->hi <= 200u ? 5 : 10;
    int to = set || inherited ? v : pk->def;
    to = step > 0 ? (to / by + 1) * by : (to + by - 1) / by * by - by;
    if (to < pk->lo) to = pk->lo;
    if (to > pk->hi) to = pk->hi;
    _snprintf(num, sizeof(num) - 1u, "%d", to);
    num[sizeof(num) - 1u] = '\0';
    Set(host, sec, key, num);
}

void ProfileScreen::NextSection(ProfileHost& host, int step) {
    static Section s[1 + HID_CLASS_COUNT + 8 + TPROF_SECTIONS + 1];
    int n = 0, now = 0;
    memset(s, 0, sizeof(s));
    ++n;                                // [pads]
    for (int c = 0; c < HID_CLASS_COUNT; ++c, ++n) { s[n].kind = TPS_TYPE; s[n].cls = static_cast<u8>(c); }
    const int firstDevice = n;
    for (int from = 0; from < 2; ++from) {      // los conectados y los del archivo
        unsigned count = from == 0 ? 1u : m_prof.count;
        for (unsigned i = 0; i < count && (from == 1 || i < 8u); ++i) {
            u16 vid, pid;
            if (from == 0) {
                if (!host.Pads().QueryPad(static_cast<int>(i), 0u, g_io)) break;
                count = g_io.count;
                if (i >= count) break;
                vid = static_cast<u16>(g_io.vid);
                pid = static_cast<u16>(g_io.pid);
            } else {
                if (m_prof.sec[i].kind != TPS_DEVICE) continue;
                vid = m_prof.sec[i].vid;
                pid = m_prof.sec[i].pid;
            }
            bool dup = vid == 0u;
            for (int j = firstDevice; j < n; ++j) dup = dup || (s[j].vid == vid && s[j].pid == pid);
            if (dup) continue;
            s[n].kind = TPS_DEVICE;
            s[n].vid = vid;
            s[n].pid = pid;
            ++n;
        }
    }
    s[n++].kind = SEC_KBM;
    for (int i = 0; i < n; ++i) {
        if (s[i].kind == m_sec.kind && s[i].cls == m_sec.cls && s[i].vid == m_sec.vid && s[i].pid == m_sec.pid) now = i;
    }
    m_sec = s[(now + step + n) % n];
    m_tap.polled = host.Pads().NowMs() - 1000u;
}

int ProfileScreen::Rows(ProfileHost& host) const {
    if (m_mode == MODE_LIST) return ROW_FIRST + m_count;
    if (m_mode == MODE_PICK) return host.GameCount() + 1;
    return EROW_FIRST + FieldCount();
}

// ---------------------------------------------------------------- Mando y vista previa

void ProfileScreen::Tap(ProfileHost& host) {
    PadHost& pads = host.Pads();
    const unsigned now = pads.NowMs();
    if (now - m_tap.polled >= 400u) {
        // El que corresponde a lo que se edita; si no, el primero.
        m_tap.polled = now;
        int best = -1, rank = 0;
        unsigned count = 1u;
        for (unsigned i = 0; i < count && i < 8u; ++i) {
            if (!pads.QueryPad(static_cast<int>(i), 0u, g_io)) break;
            count = g_io.count;
            if (i >= count) break;
            const bool same = static_cast<int>(i) == m_tap.index;
            int r = 1 + (same ? 1 : 0);
            if (m_sec.kind == TPS_DEVICE && g_io.vid == m_sec.vid && g_io.pid == m_sec.pid) r += 4;
            const u8 known = HidClass_Known(static_cast<u16>(g_io.vid), static_cast<u16>(g_io.pid));
            if (m_sec.kind == TPS_TYPE && (known < HID_CLASS_COUNT ? known : HID_CLASS_GAMEPAD) == m_sec.cls) r += 4;
            if (r > rank) { rank = r; best = static_cast<int>(i); }
        }
        const AnyLinkPadMapInfo& was = m_tap.info;
        const unsigned vid = was.vid, pid = was.pid, slot = was.slot, tag = was.tag;
        const int before = m_tap.index;
        m_tap.index = best;
        if (best >= 0 && !pads.QueryPad(best, 0u, m_tap.info)) m_tap.index = -1;
        if (m_tap.index != before || vid != m_tap.info.vid || pid != m_tap.info.pid || slot != m_tap.info.slot || tag != m_tap.info.tag) {
            memset(&m_dev, 0, sizeof(m_dev));
        }
    }
    ReadLive(pads, m_tap);
    if (m_tap.index >= 0 && !m_tap.hasLive) m_tap.polled = now - 400u;
    if (m_tap.index >= 0) FillDevice(m_tap, m_dev);

    memset(&m_out, 0, sizeof(m_out));
    memset(&m_shape, 0, sizeof(m_shape));
    m_dead[0] = m_dead[1] = 0;
    if (!m_tap.hasLive || m_tap.live.reports == 0u) return;
    // Lo mismo que hara el plugin dentro del juego.
    const AnyLinkPadLive& v = m_tap.live;
    HidPadState st;
    memset(&st, 0, sizeof(st));
    st.buttons = static_cast<u16>(v.mappedButtons);
    st.leftTrigger = static_cast<u8>(v.leftTrigger);
    st.rightTrigger = static_cast<u8>(v.rightTrigger);
    const bool bare = v.structSize >= sizeof(AnyLinkPadLive);
    st.leftX = static_cast<short>(bare ? v.bare[0] : v.leftX);
    st.leftY = static_cast<short>(bare ? v.bare[1] : v.leftY);
    st.rightX = static_cast<short>(bare ? v.bare[2] : v.rightX);
    st.rightY = static_cast<short>(bare ? v.bare[3] : v.rightY);
    if (bare) {
        for (int i = 0; i < 2; ++i) {
            m_shape.deadzone[i] = static_cast<u8>(v.shape[i]);
            m_shape.curve[i] = static_cast<u8>(v.shape[2 + i]);
        }
        m_shape.invert = static_cast<u8>(v.shape[4]);
    }
    PadTweaks t;
    TitleProfile_Resolve(m_prof, static_cast<u16>(m_tap.info.vid), static_cast<u16>(m_tap.info.pid), m_dev.hidClass, t);
    TitleProfile_ShapeMap(t, m_shape);
    PadMap_Shape(m_shape, st);
    TitleProfile_Output(t, m_dev.hidClass, st);
    // Sin zona propia en el perfil se suma el margen fijo del mando virtual.
    const int margin = XV_STICK_DEADZONE * 100 / 32767;
    for (int i = 0; i < 2; ++i) {
        const int d = m_shape.deadzone[i];
        const bool none = (t.set & (1u << (TPV_DEAD_L + i))) != 0u || (i == 0 && m_dev.hidClass == HID_CLASS_WHEEL);
        m_dead[i] = none ? d : d + margin * (100 - d) / 100;
    }
    m_out.buttons = st.buttons;
    m_out.lt = st.leftTrigger;
    m_out.rt = st.rightTrigger;
    m_out.lx = m_dev.hidClass == HID_CLASS_WHEEL ? st.leftX : Margin(st.leftX);
    m_out.ly = Margin(st.leftY);
    m_out.rx = Margin(st.rightX);
    m_out.ry = Margin(st.rightY);
}

// ---------------------------------------------------------------- Mando

bool ProfileScreen::Update(ProfileHost& host, const PadKeys& keys) {
    PadHost& pads = host.Pads();
    const unsigned now = pads.NowMs();
    if (m_mode == MODE_EDIT || m_mode == MODE_TEST) Tap(host);

    if (m_mode == MODE_TEST) {
        unsigned held = m_tap.hasLive ? m_tap.live.mappedButtons : 0u;
        for (int p = 0; p < 4; ++p) {
            PadArtState st;
            PadArtDevice dev;
            memset(&st, 0, sizeof(st));
            memset(&dev, 0, sizeof(dev));
            if (pads.ReadPlayer(p, st, dev)) held |= st.buttons;
        }
        if (held != m_lastButtons) m_testMs = now;
        m_lastButtons = held;
        if (!(held & 0x2000u)) m_holdMs = now;
        if (m_tap.index < 0 || now - m_holdMs >= kHoldMs || now - m_testMs >= kIdleMs) {
            m_mode = MODE_EDIT;
            m_block = now + 400u;
        }
        return true;
    }
    if (m_dirty && !m_failed && now - m_dirtyMs >= kSaveMs) Save(host);

    if (m_capture) {
        unsigned seq = 0u, usage = 0u;
        const bool ok = host.LastKey(seq, usage);
        if (ok && !m_seqKnown) { m_seq = seq; m_seqKnown = true; }
        else if (ok && seq != m_seq) {
            m_seq = seq;
            if (usage > 0u && usage <= 255u) {
                int at;
                const FieldKind f = Field(m_cursor, at);
                char key[40], num[8];
                Key(f, at, key, sizeof(key));
                _snprintf(num, sizeof(num) - 1u, "%u", usage);
                num[sizeof(num) - 1u] = '\0';
                Set(host, "[kbm]", key, num);
                m_capture = false;
                m_block = now + 400u;       // esa tecla puede ser tambien un boton del mando virtual
                return true;
            }
        }
        // Una tecla puede llegar como B antes que como tecla: se espera un poco.
        if (keys.b && m_cancelMs == 0u) m_cancelMs = now ? now : 1u;
        if ((m_cancelMs != 0u && now - m_cancelMs >= 150u) || now - m_captureMs >= kCaptureMs) {
            m_capture = false;
            m_block = now + 200u;
        }
        return true;
    }
    if (static_cast<int>(m_block - now) > 0) return true;

    const int rows = Rows(host);
    if (keys.up || keys.down) {
        m_cursor = (m_cursor + (keys.up ? rows - 1 : 1)) % rows;
        m_sure = false;
        if (m_mode == MODE_LIST) Select(host);
    }
    if (m_cursor >= rows) m_cursor = rows - 1;
    if (m_cursor < m_scroll) m_scroll = m_cursor;
    if (m_cursor >= m_scroll + kVisible) m_scroll = m_cursor - kVisible + 1;
    if (m_scroll > 0 && m_scroll + kVisible > rows) m_scroll = rows > kVisible ? rows - kVisible : 0;
    const int step = keys.left ? -1 : keys.right || keys.a ? 1 : 0;

    if (m_mode == MODE_LIST) {
        if (keys.b) return false;
        const int i = m_cursor - ROW_FIRST;
        if (m_cursor <= ROW_NOTICE) {
            if (step) host.ToggleFlag(m_cursor == ROW_NOTICE);
        } else if (m_cursor == ROW_NEW || (keys.x && i >= 0)) {
            if (!keys.a && !keys.x) return true;
            if (i >= 0 && m_file[i].bad) { pads.Toast(MText(MT_PROF_DAMAGED)); return true; }
            if (i < 0 && keys.x) return true;
            m_copyFrom = i >= 0 ? m_file[i].title : 0u;
            m_listCursor = m_cursor;
            m_mode = MODE_PICK;
            m_cursor = m_scroll = 0;
            const int last = LastGame(host);
            if (last > 0) m_cursor = last;
            m_sure = false;
        } else if (keys.y) {
            if (m_sure) {
                Remove(host, m_file[i].title);
                Refresh(host);
                if (m_cursor >= ROW_FIRST + m_count) m_cursor = ROW_FIRST + m_count - 1;
                Select(host);
            }
            m_sure = !m_sure;
        } else if (keys.a) {
            Begin(host, m_file[i].title);
        }
        return true;
    }
    if (m_mode == MODE_PICK) {
        if (keys.b) {
            m_mode = MODE_LIST;
            m_cursor = m_listCursor;
            m_scroll = 0;
            m_sure = false;
            Select(host);
        } else if (keys.a) {
            if (m_cursor < host.GameCount()) Pick(host, host.GameAt(m_cursor));
            else host.Ask(true, "");
        }
        return true;
    }

    // Editor
    if (keys.b) {
        const bool again = m_failed;
        if (!Flush(host) && !again) return true;        // la segunda vez sale sin guardar
        m_dirty = m_failed = false;
        const u32 title = m_title;
        Refresh(host);
        m_mode = MODE_LIST;
        m_cursor = m_scroll = 0;
        for (int i = 0; i < m_count; ++i) if (m_file[i].title == title) m_cursor = ROW_FIRST + i;
        Select(host);
        return true;
    }
    if (keys.y) {
        if (m_tap.index < 0 || m_sec.kind == SEC_KBM) return true;
        m_mode = MODE_TEST;
        m_testMs = m_holdMs = now;
        m_lastButtons = 0u;
        return true;
    }
    if (m_cursor == EROW_NAME) {
        if (keys.a) host.Ask(false, m_prof.name);
        else if (keys.x) Set(host, "", "name", "");
        return true;
    }
    if (m_cursor == EROW_SECTION) {
        if (step) NextSection(host, step);
        return true;
    }
    int at;
    const FieldKind f = Field(m_cursor, at);
    if (f == F_WIZARD) {
        if (keys.a && Flush(host)) host.OpenWizard(m_title);
    } else if (keys.x) {
        Change(host, f, at, 0);
    } else if (keys.a && (f == F_KEY || f == F_KEY2)) {
        m_seqKnown = host.LastKey(m_seq, m_cancelMs);
        m_cancelMs = 0u;
        m_captureMs = now;
        m_capture = true;
    } else if (step) {
        Change(host, f, at, step);
    }
    return true;
}

ManagerText ProfileScreen::Prompt(char b) const {
    if (m_mode == MODE_TEST || m_capture) return MT_COUNT;
    if (m_mode == MODE_LIST) {
        const bool file = m_cursor >= ROW_FIRST;
        if (b == 'A') return m_cursor <= ROW_NOTICE ? MT_PROMPT_CHANGE : MT_PROMPT_SELECT;
        if (b == 'X') return file ? MT_PROF_COPY : MT_COUNT;
        return b == 'Y' && file ? MT_REMOVE : MT_COUNT;
    }
    if (m_mode == MODE_PICK) return b == 'A' ? MT_PROMPT_SELECT : MT_COUNT;
    if (b == 'A') return MT_PROMPT_CHANGE;
    if (b == 'X') return m_cursor == EROW_SECTION ? MT_COUNT : MT_PROF_GLOBAL;
    return b == 'Y' && m_sec.kind != SEC_KBM && m_tap.index >= 0 ? MT_PROF_TEST : MT_COUNT;
}

// ---------------------------------------------------------------- Dibujo

void ProfileScreen::SectionName(const Section& s, char* out, int cap) const {
    if (s.kind == TPS_DEVICE) _snprintf(out, static_cast<size_t>(cap - 1), "%04X:%04X", s.vid, s.pid);
    else Fmt(out, cap, "%s", MText(s.kind == SEC_KBM ? MT_KBM_TITLE : s.kind == TPS_TYPE ? kClassText[s.cls] : MT_PROF_ALL_PADS));
    out[cap - 1] = '\0';
}

void ProfileScreen::Label(FieldKind f, int at, char* out, int cap) const {
    static const ManagerText kKbm[kKbmFields] = {
        MT_KBM_SENS, MT_KBM_SENS, MT_PROF_MOUSE_CURVE, MT_KBM_DEAD, MT_KBM_SMOOTHING, MT_KBM_INVERT_X, MT_KBM_INVERT,
        MT_KBM_MOUSE_TO_STICK, MT_KBM_MOUSEHOOK, MT_MH_SENS, MT_MH_INVERT_X, MT_MH_INVERT_Y
    };
    switch (f) {
        case F_PAD: {
            const bool trig = at >= TPV_LT_START;
            const bool right = trig ? at >= TPV_RT_START : at >= TPV_INV_LX ? at >= TPV_INV_RX : (at & 1) != 0;
            char what[64];
            if (at <= TPV_DEAD_R) Fmt(what, sizeof(what), "%s", MText(MT_ANALOG_DZ));
            else if (at <= TPV_CURVE_R) Fmt(what, sizeof(what), "%s", MText(MT_PROF_CURVE));
            else if (!trig) Fmt(what, sizeof(what), MText(MT_PROF_INVERT), (at - TPV_INV_LX) & 1 ? "Y" : "X");
            else Fmt(what, sizeof(what), "%s", MText((at - TPV_LT_START) & 1 ? MT_PROF_FULL_PRESS : MT_PROF_TRIG_START));
            _snprintf(out, static_cast<size_t>(cap - 1), "%s: %s", trig ? (right ? "RT" : "LT") : MText(right ? MT_ANALOG_RIGHT : MT_ANALOG_LEFT), what);
            break;
        }
        case F_BUTTON: Fmt(out, cap, MText(MT_PROF_BUTTON), ActionText(at)); break;
        case F_WIZARD: Fmt(out, cap, "%s", MText(MT_PADWIZ_TITLE)); break;
        case F_KBM:    _snprintf(out, static_cast<size_t>(cap - 1), "%s%s", MText(kKbm[at]), at == 0 ? " X" : at == 1 ? " Y" : ""); break;
        case F_KEY:    Fmt(out, cap, MText(MT_PROF_KEY), ActionText(at)); break;
        case F_KEY2:   Fmt(out, cap, MText(MT_PROF_KEY2), ActionText(at)); break;
        default:       Fmt(out, cap, MText(MT_PROF_MOUSE), ActionText(at)); break;
    }
    out[cap - 1] = '\0';
}

void ProfileScreen::Badge(ProfileHost& host, FieldKind f, int at, char* out, int cap) const {
    int v;
    bool inherited;
    const bool set = Value(f, at, v, inherited);
    char text[64];
    if (f == F_WIZARD) { Fmt(out, cap, "%s", MText(MT_PRESS_A)); return; }
    if (!set && !inherited) { Fmt(out, cap, "%s", MText(MT_PROF_GLOBAL)); return; }
    const ProfileKey* const pk = f == F_PAD ? TitleProfile_PadKey(at) : f == F_KBM ? TitleProfile_KbmKey(at) : NULL;
    if (f == F_BUTTON) Fmt(text, sizeof(text), "%s", v == TPROF_NONE ? MText(MT_NONE) : ActionText(v - 1));
    else if (f == F_KEY || f == F_KEY2) Fmt(text, sizeof(text), "%s", v ? host.KeyName(static_cast<unsigned>(v)) : MText(MT_NONE));
    else if (f == F_MOUSE) { if (v) _snprintf(text, sizeof(text) - 1u, "%d", v); else Fmt(text, sizeof(text), "%s", MText(MT_NONE)); }
    else if (pk->hi == 1u) Fmt(text, sizeof(text), "%s", MText(v ? MT_ON : MT_OFF));
    else if (pk->hi == 2u) Fmt(text, sizeof(text), "%s", MText(v == 0 ? MT_PROF_LINEAR : v == 1 ? MT_PROF_SOFT : MT_PROF_FAST));
    else _snprintf(text, sizeof(text) - 1u, "%d%s", v, f == F_PAD || at == 2 || at == 9 ? "%" : "");
    text[sizeof(text) - 1u] = '\0';
    Fmt(out, cap, inherited ? "(%s)" : "%s", text);
}

void ProfileScreen::Row(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, const char* label,
                        const char* badge, bool sel, bool dim) const {
    if (CompactFlow::Get().On()) {
        CompactFlow::Get().Row(label, badge, sel);
        return;
    }
    const float u = r.GetUiScale(), s = Clamp(1.4f * u, 0.95f, 2.05f);
    r.DrawBeveledPanel(x, y, w, h, 7.0f * u, 7.0f * u, sel ? k.limeTop : D3DCOLOR_ARGB(118, 6, 27, 10),
                       sel ? k.limeBot : D3DCOLOR_ARGB(148, 3, 16, 6), sel ? D3DCOLOR_ARGB(235, 235, 255, 165) : k.panelEdge, k.panelSheen);
    const float in = 11.0f * u, room = w - 2.0f * in, space = 10.0f * u;
    float lw = r.MeasureTextWidth(label, s), bw = r.MeasureTextWidth(badge, s);
    if (lw + bw + space > room) {       // no caben los dos: encoge primero el mas largo
        const float half = (room - space) * 0.5f;
        if (bw <= half * 0.9f) lw = room - space - bw;
        else if (lw <= half) bw = room - space - lw;
        else { bw = half * 0.9f; lw = room - space - bw; }
    }
    const float ty = y + (h - 8.0f * r.EffectiveTextScale(s)) * 0.5f;
    Put(r, x + in, ty, lw + 1.0f, s, s * 0.6f, sel ? k.textDark : k.textLight, label);
    if (badge[0]) Put(r, x + w - in, ty, bw + 1.0f, s, s * 0.6f, sel ? k.textDark : dim ? k.textDim : k.limeTop, badge, TEXT_ALIGN_RIGHT);
}

void ProfileScreen::DrawSummary(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const {
    const float u = r.GetUiScale(), pad = 12.0f * u, s = Clamp(1.4f * u, 0.95f, 2.0f);
    const float step = 8.0f * r.EffectiveTextScale(s) + 6.0f * u;
    CompactFlow& flow = CompactFlow::Get();
    if (!flow.On()) Card(r, k, x, y, w, h, u);
    const float in = x + pad, room = w - 2.0f * pad;
    float cy = y + pad;
    const int at = m_cursor - ROW_FIRST;
    if (m_mode != MODE_LIST || at < 0 || at >= m_count) {
        Paragraph(r, in, cy, room, s, step, k.textDim,
                  MText(m_mode == MODE_PICK ? (m_copyFrom ? MT_PROF_PICK_COPY : MT_PROF_PICK) : MT_PROF_LIST_HINT), 12);
        return;
    }
    char line[128], name[64];
    if (m_file[at].name[0]) cy = Paragraph(r, in, cy, room, s, step, k.limeTop, m_file[at].name, 2);
    _snprintf(line, sizeof(line) - 1u, "%08X", static_cast<unsigned>(m_file[at].title));
    Put(r, in, cy, room, s, s, k.textLight, line);
    cy += step * 1.6f;
    if (m_file[at].bad) {
        Paragraph(r, in, cy, room, s, step, D3DCOLOR_ARGB(255, 255, 175, 110), MText(MT_PROF_DAMAGED), 6);
        return;
    }
    int kbm = m_prof.mouseCurve ? 1 : 0;
    for (int i = 0; i < kKbmFields; ++i) if (i != 2 && TitleProfile_KbmValue(m_prof, i) >= 0) ++kbm;
    for (int i = 0; i < KBM_ACTION_COUNT; ++i) kbm += (m_prof.kbmMask.keyMap[i] ? 1 : 0) + (m_prof.kbmMask.keyAltMap[i] ? 1 : 0);
    for (int i = 0; i < KBM_MOUSE_ACTION_COUNT; ++i) if (m_prof.kbmMask.mouseMap[i]) ++kbm;
    bool any = false;
    for (int i = 0; i <= m_prof.count && cy + step * 2.0f < y + h - pad; ++i) {
        const int n = i < m_prof.count ? Changes(m_prof.sec[i].t) : kbm;
        if (n == 0) continue;
        Section sec;
        memset(&sec, 0, sizeof(sec));
        sec.kind = SEC_KBM;
        if (i < m_prof.count) {
            sec.kind = m_prof.sec[i].kind;
            sec.cls = m_prof.sec[i].cls;
            sec.vid = m_prof.sec[i].vid;
            sec.pid = m_prof.sec[i].pid;
        }
        SectionName(sec, name, sizeof(name));
        if (flow.On()) {
            _snprintf(line, sizeof(line) - 1u, "%s: %d", name, n);
            line[sizeof(line) - 1u] = '\0';
            flow.Text(k.textLight, line);
            any = true;
            continue;
        }
        _snprintf(line, sizeof(line) - 1u, "%d", n);
        const float nw = r.MeasureTextWidth(line, s) + 2.0f;
        Put(r, in, cy, room - nw - 8.0f * u, s, s * 0.7f, k.textLight, name);
        Put(r, in + room, cy, nw, s, s, k.limeTop, line, TEXT_ALIGN_RIGHT);
        cy += step;
        any = true;
    }
    if (!any) cy = Paragraph(r, in, cy, room, s, step, k.textDim, MText(MT_PROF_NOTHING), 4);
    if (m_prof.errors) {
        _snprintf(line, sizeof(line) - 1u, MText(MT_PROF_IGNORED), static_cast<unsigned>(m_prof.errors));
        line[sizeof(line) - 1u] = '\0';
        Put(r, in, y + h - pad - step, room, s, s * 0.6f, D3DCOLOR_ARGB(255, 255, 175, 110), line);
    }
}

void ProfileScreen::DrawPreview(XboxClassicRenderer& r, PadView& view, const PadSkin& k, float x, float y, float w, float h, float timeSec) const {
    const float u = r.GetUiScale(), s = Clamp(1.2f * u, 0.9f, 1.8f), step = 8.0f * r.EffectiveTextScale(s) + 4.0f * u;
    const float mid = x + w * 0.5f, in = w - 16.0f * u;
    CompactFlow& flow = CompactFlow::Get();
    if (!flow.On()) Card(r, k, x, y, w, h, u);
    float cy = y + 10.0f * u;
    if (m_sec.kind == SEC_KBM) {
        Paragraph(r, x + 12.0f * u, cy, w - 24.0f * u, s, step, k.textDim, MText(MT_PROF_KBM_NOTE), 14);
        return;
    }
    char buf[256];
    if (m_tap.index < 0) {
        Paragraph(r, mid, cy, in, s, step, k.textDim, MText(MT_PERIPH_NO_DEVICE), 3, TEXT_ALIGN_CENTER);
        return;
    }
    const PadArtId art = PadArt_ForDevice(m_dev);
    _snprintf(buf, sizeof(buf) - 1u, "%s %04X:%04X", BusName(m_tap.info.transport), m_tap.info.vid, m_tap.info.pid);
    buf[sizeof(buf) - 1u] = '\0';
    Put(r, mid, cy, in, s, s * 0.8f, k.limeTop, PadScreen_ArtTitle(art), TEXT_ALIGN_CENTER);
    Put(r, mid, cy + step, in, s, s * 0.8f, k.textDim, buf, TEXT_ALIGN_CENTER);
    cy += step * 2.3f;
    float artH = w * 0.60f;
    if (artH > h * 0.42f) artH = h * 0.42f;
    if (flow.On()) {
        const CompactBox b = flow.Picture(m_mode == MODE_TEST ? 0.42f : 0.30f);
        view.Draw(r, art, b.x, b.y, b.w, b.h, m_out, NULL, timeSec);
    } else {
        view.Draw(r, art, x + 6.0f * u, cy, w - 12.0f * u, artH, m_out, NULL, timeSec);
    }
    cy += artH + step * 0.4f;
    static const unsigned short kBit[KBM_ACTION_COUNT] = { 0x1000u, 0x2000u, 0x4000u, 0x8000u, 0x0100u, 0x0200u, 0u, 0u, 0x0020u,
        0x0010u, 0x0040u, 0x0080u, 0x0001u, 0x0002u, 0x0004u, 0x0008u, 0x0400u };
    int n = 0;
    buf[0] = '\0';
    for (int a = 0; a < KBM_ACTION_COUNT; ++a) {
        const bool on = a == KBM_LT ? m_out.lt > 0 : a == KBM_RT ? m_out.rt > 0 : (m_out.buttons & kBit[a]) != 0u;
        const int left = static_cast<int>(sizeof(buf)) - n;
        if (!on || left < 40) continue;
        n += _snprintf(buf + n, static_cast<size_t>(left - 1), a == KBM_LT || a == KBM_RT ? "%s%s %d%%" : "%s%s", n ? "  " : "",
                       ActionText(a), (a == KBM_LT ? m_out.lt : m_out.rt) * 100 / 255);
    }
    buf[sizeof(buf) - 1u] = '\0';
    Paragraph(r, mid, cy, in, s, step, k.limeTop, buf[0] ? buf : "-", 2, TEXT_ALIGN_CENTER);
    if (flow.On()) {
        _snprintf(buf, sizeof(buf) - 1u, "LS %d%%  RS %d%%", m_dead[0], m_dead[1]);
        flow.Text(k.textLight, buf);
        return;
    }
    cy += step * 2.3f;
    float rad = (y + h - 8.0f * u - cy - step * 1.2f) * 0.5f;
    if (rad > w * 0.19f) rad = w * 0.19f;
    if (rad < 8.0f) return;
    for (int i = 0; i < 2; ++i) {
        const float sx = x + w * (i ? 0.75f : 0.25f);
        StickDial(r, k, sx, cy + rad, rad, i ? m_out.rx : m_out.lx, i ? m_out.ry : m_out.ly, 0);
        _snprintf(buf, sizeof(buf) - 1u, "%s %d%%", i ? "RS" : "LS", m_dead[i]);
        Put(r, sx, cy + rad * 2.0f + 5.0f * u, w * 0.48f, s, s * 0.8f, k.textLight, buf, TEXT_ALIGN_CENTER);
    }
}

void ProfileScreen::Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& k, ProfileHost& host,
                         float x, float y, float w, float h, float timeSec) {
    const float u = r.GetUiScale();
    const float hintS = Clamp(1.2f * u, 0.9f, 1.8f), hintStep = 8.0f * r.EffectiveTextScale(hintS) + 4.0f * u + 1.0f;
    const float hintH = hintStep * 2.0f + 10.0f * u;
    const float listW = floorf(w * 0.60f), gap = 12.0f * u, sideX = x + listW + gap, sideW = w - listW - gap;
    const float step = (h - hintH) / kVisible, rowH = step * 0.85f;
    const int rows = Rows(host);
    const float rowW = listW - (rows > kVisible ? 9.0f * u : 0.0f);
    const int lastGame = m_mode == MODE_PICK ? LastGame(host) : -1;
    CompactFlow& flow = CompactFlow::Get();
    int first = m_scroll, shown = kVisible;
    flow.List(m_cursor, rows, first, shown);

    for (int n = 0; n < shown && first + n < rows; ++n) {
        const int i = first + n;
        const float ry = y + step * static_cast<float>(n);
        const bool sel = i == m_cursor && m_mode != MODE_TEST;
        char label[128], badge[96];
        label[0] = badge[0] = '\0';
        bool dim = false;
        if (m_mode == MODE_LIST) {
            if (i <= ROW_NOTICE) {
                Fmt(label, sizeof(label), "%s", MText(i == ROW_ENABLE ? MT_PROF_ENABLE : MT_PROF_NOTICE));
                Fmt(badge, sizeof(badge), "%s", MText(host.Flag(i == ROW_NOTICE) ? MT_ON : MT_OFF));
            } else if (i == ROW_NEW) {
                Fmt(label, sizeof(label), "%s", MText(MT_PROF_NEW));
                Fmt(badge, sizeof(badge), "%s", MText(MT_PRESS_A));
            } else {
                const Entry& e = m_file[i - ROW_FIRST];
                _snprintf(badge, sizeof(badge) - 1u, "%08X", static_cast<unsigned>(e.title));
                Fmt(label, sizeof(label), "%s", e.name[0] ? e.name : badge);
                if (sel && m_sure) Fmt(badge, sizeof(badge), "%s", MText(MT_PROF_SURE_Y));
                else if (e.bad) Fmt(badge, sizeof(badge), "%s", MText(MT_PROF_BAD));
                else if (!e.name[0]) badge[0] = '\0';
            }
        } else if (m_mode == MODE_PICK) {
            if (i < host.GameCount()) {
                const u32 t = host.GameAt(i);
                const char* name = host.GameName(t);
                for (int j = 0; j < m_count; ++j) if (m_file[j].title == t && m_file[j].name[0]) name = m_file[j].name;
                _snprintf(label, sizeof(label) - 1u, "%08X%s%s", static_cast<unsigned>(t), name[0] ? "  " : "", name);
                label[sizeof(label) - 1u] = '\0';
                if (sel && m_sure) Fmt(badge, sizeof(badge), "%s", MText(MT_PADWIZ_SURE));
                else if (Has(t)) Fmt(badge, sizeof(badge), "%s", MText(MT_PROF_HAS));
                else if (i == lastGame) Fmt(badge, sizeof(badge), "%s", MText(MT_MH_LAST_GAME));
            } else {
                Fmt(label, sizeof(label), "%s", MText(MT_PROF_TYPE_ID));
                Fmt(badge, sizeof(badge), "%s", MText(MT_PRESS_A));
            }
        } else if (i == EROW_NAME) {
            _snprintf(badge, sizeof(badge) - 1u, "%08X", static_cast<unsigned>(m_title));
            Fmt(label, sizeof(label), "%s", m_prof.name[0] ? m_prof.name : MText(MT_PROF_NAME));
        } else if (i == EROW_SECTION) {
            Fmt(label, sizeof(label), "%s", MText(MT_PROF_SECTION));
            SectionName(m_sec, badge, sizeof(badge));
        } else {
            int at, v;
            bool inherited;
            const FieldKind f = Field(i, at);
            Label(f, at, label, sizeof(label));
            if (sel && m_capture) Fmt(badge, sizeof(badge), "%s", MText(MT_KBM_PRESS_KEY));
            else Badge(host, f, at, badge, sizeof(badge));
            dim = f != F_WIZARD && !Value(f, at, v, inherited);
        }
        Row(r, k, x, ry, rowW, rowH, label, badge, sel, dim);
    }
    if (rows > kVisible && !flow.On()) {
        const float track = step * kVisible - (step - rowH), bar = track * kVisible / static_cast<float>(rows);
        r.DrawRectSolid(x + listW - 4.0f * u, y, 3.0f * u, track, D3DCOLOR_ARGB(150, 10, 40, 18));
        r.DrawRectSolid(x + listW - 4.0f * u, y + (track - bar) * static_cast<float>(m_scroll) / static_cast<float>(rows - kVisible), 3.0f * u, bar, k.limeTop);
    }
    const float sideH = step * kVisible - (step - rowH);
    if (m_mode == MODE_EDIT || m_mode == MODE_TEST) DrawPreview(r, view, k, sideX, y, sideW, sideH, timeSec);
    else DrawSummary(r, k, sideX, y, sideW, sideH);

    const ManagerText hint = m_mode == MODE_TEST ? MT_PROF_TEST_HINT : m_mode == MODE_EDIT ? MT_PROF_EDIT_HINT
                           : m_mode == MODE_PICK ? MT_PROF_PICK_HINT : MT_PROF_PRIORITY;
    Paragraph(r, x, y + h - hintH + 8.0f * u, w, hintS, hintStep, m_mode == MODE_TEST ? k.limeTop : k.textDim, MText(hint), 2);
}
