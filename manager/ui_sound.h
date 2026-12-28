// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Que suena y cuando, sin XAudio2 ni pantallas: lo usan ui_audio.cpp y manager_app.cpp y lo
// prueba tests/host/test_ui_sound.cpp.

// Mismo orden que SOUNDS en scripts/gen_ui_sounds.py.
enum UiSoundId {
    UISND_MOVE = 0, UISND_SELECT, UISND_BACK, UISND_OPEN, UISND_CLOSE,
    UISND_PAIR, UISND_UNPAIR, UISND_WIFI, UISND_WARN, UISND_ERROR, UISND_COUNT
};
static const int UISND_NONE = -1;

// Avisos: no los provoca directamente un boton.
inline bool UiSound_IsNotice(int s) { return s >= UISND_PAIR; }

// Nombre del WAV del usuario. Los tres primeros son los de siempre.
inline const char* UiSound_File(int s) {
    static const char* const kFile[UISND_COUNT] = { "move.wav", "click.wav", "back.wav", "open.wav", "close.wav",
                                                    "pair.wav", "unpair.wav", "wifi.wav", "warn.wav", "error.wav" };
    return s >= 0 && s < UISND_COUNT ? kFile[s] : "";
}

// Quien tenia su click.wav o su back.wav los sigue oyendo tambien al abrir y al cerrar.
inline int UiSound_UserFallback(int s) { return s == UISND_OPEN ? UISND_SELECT : s == UISND_CLOSE ? UISND_BACK : UISND_NONE; }

// --- Ajustes: ui_sounds y ui_volume de config.ini.

static const int UISND_VOLUME_DEFAULT = 60;
static const int UISND_VOLUME_STEP = 10;

inline int UiSound_ValidVolume(int v) { return v < UISND_VOLUME_STEP || v > 100 ? UISND_VOLUME_DEFAULT : v; }

inline int UiSound_StepVolume(int v, int dir) {
    v = (v + UISND_VOLUME_STEP / 2) / UISND_VOLUME_STEP * UISND_VOLUME_STEP + (dir < 0 ? -UISND_VOLUME_STEP : UISND_VOLUME_STEP);
    return v < UISND_VOLUME_STEP ? UISND_VOLUME_STEP : v > 100 ? 100 : v;
}

// --- De 24 a 48 kHz: filtro de media banda (Kaiser, 16 coeficientes). out mide 2 * n.

inline void UiSound_Double(const short* in, unsigned int n, short* out) {
    static const int kTap[8] = { 20600, -6200, 3019, -1556, 762, -330, 115, -26 };
    for (unsigned int i = 0; i < n; ++i) {
        int acc = 16384;
        for (unsigned int k = 0; k < 8u; ++k) {
            acc += kTap[k] * ((i >= k ? in[i - k] : 0) + (i + 1u + k < n ? in[i + 1u + k] : 0));
        }
        acc >>= 15;
        out[2u * i] = in[i];
        out[2u * i + 1u] = static_cast<short>(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
    }
}

// Un WAV mas largo que el limite se corta: los ultimos 5 ms bajan a cero para que no chasquee.
inline void UiSound_FadeCut(short* pcm, unsigned int n) {
    const unsigned int fade = n < 240u ? n : 240u;
    for (unsigned int i = 0; i < fade; ++i) pcm[n - 1u - i] = static_cast<short>(pcm[n - 1u - i] * static_cast<int>(i) / static_cast<int>(fade));
}

// --- Voces. Nunca se corta un sonido para empezar otro: con todas ocupadas, el nuevo no suena.

class UiSoundVoices {
public:
    enum { NAV = 3, COUNT = NAV + 1 };      // la ultima es solo para avisos

    UiSoundVoices() { Reset(); }
    void Reset() {
        for (int i = 0; i < COUNT; ++i) { m_start[i] = m_ms[i] = 0u; m_sound[i] = UISND_NONE; }
    }
    // ms: lo que dura. Devuelve la voz, o -1 si no hay sitio.
    int Take(int sound, unsigned int now, unsigned int ms) {
        int free = -1, moves = 0;
        for (int i = COUNT - 1; i >= 0; --i) {
            if (Busy(i, now)) {
                if (m_sound[i] == UISND_MOVE) ++moves;
                if (i == NAV && UiSound_IsNotice(sound)) return -1;     // los avisos, de uno en uno
            } else if (UiSound_IsNotice(sound) ? i == NAV : i < NAV) {
                free = i;
            }
        }
        if (free < 0 || (sound == UISND_MOVE && moves >= 2)) return -1;
        m_sound[free] = sound;
        m_start[free] = now;
        m_ms[free] = ms + 20u;              // lo que tarda la consola en vaciar la voz
        return free;
    }
    bool Busy(int i, unsigned int now) const { return m_sound[i] != UISND_NONE && now - m_start[i] < m_ms[i]; }
    bool AnyBusy(unsigned int now) const {
        for (int i = 0; i < COUNT; ++i) if (Busy(i, now)) return true;
        return false;
    }

private:
    int          m_sound[COUNT];
    unsigned int m_start[COUNT];
    unsigned int m_ms[COUNT];
};

// --- Un sonido de boton y un aviso por cuadro, como mucho.

enum UiNet { UINET_UNKNOWN = 0, UINET_DOWN, UINET_UP, UINET_FAILED };

// Lo que se ve al acabar el cuadro. Sale de lo que el Manager ya sondea.
struct UiSoundFrame {
    int  screen;        // pantalla; otro valor al salir del Manager
    bool overlay;       // teclado o ventana encima
    bool online;        // el plugin contesta
    int  links;         // mandos, teclados y auriculares Bluetooth conectados
    int  net;           // UiNet; UNKNOWN fuera de las pantallas de Wi-Fi
    unsigned ready;     // un bit por tarea larga terminada que espera algo (un reinicio)
    unsigned failed;    // un bit por tarea larga en error
};

class UiSoundPicker {
public:
    static const unsigned int kSettleMs = 2500u;    // tras abrir: lo que aparece ya estaba conectado
    static const unsigned int kHoldMs = 250u;       // un cambio mas corto no cuenta
    static const unsigned int kGapMs = 1500u;       // el mismo aviso no se repite antes

    UiSoundPicker() : m_nav(UISND_NONE), m_notice(UISND_NONE), m_begun(false), m_screen(0), m_overlay(false), m_online(false),
        m_calmMs(0u), m_links(0), m_seen(0), m_seenMs(0u), m_net(UINET_UNKNOWN), m_netTold(false), m_ready(0u), m_failed(0u) {
        for (int i = 0; i < UISND_COUNT; ++i) { m_last[i] = 0u; m_played[i] = false; }
    }

    // Lo que piden los botones; si en un cuadro hay varios, gana el de mas peso.
    void Nav(int sound) {
        if (sound > m_nav) m_nav = sound;
    }
    void Notice(int sound) {
        if (Weight(sound) > Weight(m_notice)) m_notice = sound;
    }

    // out: hasta dos sonidos. quiet: la consola se esta reiniciando; se sigue mirando, sin sonar.
    int End(unsigned int now, const UiSoundFrame& f, bool quiet, int out[2]) {
        const bool pressed = m_nav == UISND_SELECT;
        int nav = m_nav;
        if (m_begun && (f.screen != m_screen || f.overlay != m_overlay)) {
            // Aceptar en el teclado o en una ventana la cierra, pero no es volver atras.
            if (nav == UISND_SELECT && (f.screen != m_screen || f.overlay)) nav = UISND_OPEN;
            else if (nav == UISND_BACK) nav = UISND_CLOSE;
        }
        Watch(now, f, pressed);
        int notice = m_notice;
        if (notice != UISND_NONE && m_played[notice] && now - m_last[notice] < kGapMs) notice = UISND_NONE;
        // Un aviso o un error que sale de pulsar un boton suena en lugar del boton.
        if (m_notice == UISND_WARN || m_notice == UISND_ERROR) nav = UISND_NONE;
        m_screen = f.screen;
        m_overlay = f.overlay;
        m_begun = true;
        m_nav = m_notice = UISND_NONE;
        if (quiet) return 0;
        int n = 0;
        if (nav != UISND_NONE) out[n++] = nav;
        if (notice != UISND_NONE) {
            m_last[notice] = now;
            m_played[notice] = true;
            out[n++] = notice;
        }
        return n;
    }

private:
    static int Weight(int s) {
        static const int kWeight[UISND_COUNT] = { 0, 0, 0, 0, 0, 1, 2, 3, 4, 5 };
        return s < 0 ? 0 : kWeight[s];
    }

    void Watch(unsigned int now, const UiSoundFrame& f, bool pressed) {
        // Al abrir, y cuando el plugin aparece o se va, lo que haya es el punto de partida.
        if (!m_begun || f.online != m_online) {
            m_calmMs = now;
            m_online = f.online;
        }
        if (f.links != m_seen) {
            m_seen = f.links;
            m_seenMs = now;
        }
        if (now - m_calmMs < kSettleMs) {
            m_links = m_seen;
        } else if (m_seen != m_links && now - m_seenMs >= kHoldMs) {
            Notice(m_seen > m_links ? UISND_PAIR : UISND_UNPAIR);
            m_links = m_seen;
        }

        // La primera lectura de cada visita a una pantalla de Wi-Fi no suena.
        if (f.net == UINET_UNKNOWN) {
            m_netTold = false;
        } else if (m_net != UINET_UNKNOWN && f.net != m_net) {
            if (f.net == UINET_UP) {
                Notice(UISND_WIFI);
                m_netTold = false;
            } else if (f.net == UINET_FAILED && !m_netTold) {
                Notice(UISND_ERROR);
                m_netTold = true;           // los reintentos solos no vuelven a sonar
            }
        }
        if (pressed) m_netTold = false;
        m_net = f.net;

        // Una tarea larga acaba de terminar, o de fallar.
        if (m_begun && (f.failed & ~m_failed) != 0u) Notice(UISND_ERROR);
        else if (m_begun && (f.ready & ~m_ready) != 0u) Notice(UISND_WARN);
        m_failed = f.failed;
        m_ready = f.ready;
    }

    int          m_nav, m_notice;
    bool         m_begun;
    int          m_screen;
    bool         m_overlay, m_online;
    unsigned int m_calmMs;
    int          m_links, m_seen;
    unsigned int m_seenMs;
    int          m_net;
    bool         m_netTold;
    unsigned int m_ready, m_failed;
    unsigned int m_last[UISND_COUNT];
    bool         m_played[UISND_COUNT];
};
