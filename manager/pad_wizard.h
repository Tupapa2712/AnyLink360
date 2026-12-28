// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Asistente "pulsa cada entrada", al estilo del de RetroBat. Solo la logica: recibe lo que
// el plugin ve del mando (AnyLinkPadLive) y va guardando las reglas. No escribe nada.
//
// Con el mismo mando que se configura:
//   una entrada, corta .......... se asigna al soltarla
//   una entrada, 1 s ............ se salta el paso
//   dos entradas, 1 s ........... se vuelve al paso anterior
//   dos entradas, 3 s ........... se cancela
// Al final se prueba lo hecho sin prisa: guardar, cancelar o volver piden mantener A, B o X.
// Guia admite dos entradas a la vez (corto) como combinacion, y los parches y platillos de
// una bateria tambien: hay baterias que mandan el color y una marca aparte.

#include "pad_art.h"
#include "pad_map.h"

enum PadWizKind { PADWIZ_PAD = 0, PADWIZ_GUITAR, PADWIZ_DRUMS, PADWIZ_WHEEL, PADWIZ_KIND_COUNT };
enum PadWizPhase { PADWIZ_REST = 0, PADWIZ_ASK, PADWIZ_REVIEW, PADWIZ_SAVE, PADWIZ_CANCELLED };
enum PadWizEvent { PADWIZ_EV_NONE = 0, PADWIZ_EV_SET, PADWIZ_EV_SKIP, PADWIZ_EV_BACK, PADWIZ_EV_USED, PADWIZ_EV_PHASE };

static const int PADWIZ_MAX_STEPS = 28;
static const unsigned PADWIZ_SKIP_MS = 1000u;
static const unsigned PADWIZ_BACK_MS = 1000u;
static const unsigned PADWIZ_CANCEL_MS = 3000u;
static const unsigned PADWIZ_REST_MS = 30000u;      // tiempo para encontrar el reposo
static const unsigned PADWIZ_IDLE_MS = 120000u;     // nadie toca nada: se cancela solo

class PadWizard {
public:
    void Start(int kind);
    // Una lectura cada fotograma. dtMs: tiempo desde la anterior.
    PadWizEvent Update(const AnyLinkPadLive& in, unsigned dtMs);
    // Ordenes desde otro mando.
    PadWizEvent Skip();
    PadWizEvent Back();
    void Cancel() { m_phase = PADWIZ_CANCELLED; }
    void Accept() { if (m_phase == PADWIZ_REVIEW) m_phase = PADWIZ_SAVE; }

    PadWizPhase Phase() const { return m_phase; }
    int Step() const { return m_step; }
    int StepCount() const { return m_count; }
    int Target() const { return m_phase == PADWIZ_ASK ? m_steps[m_step] : -1; }
    int TargetAt(int step) const { return m_steps[step]; }
    const PadRule& RuleAt(int step) const { return m_rule[step]; }
    int UsedBy() const { return m_usedBy; }     // entrada que ya tiene lo pulsado (EV_USED)
    unsigned HeldMs() const { return m_held; }
    bool TwoHeld() const { return m_two; }
    // Con A sin asignar no se puede confirmar con ella: vale mantener cualquier entrada.
    bool HasConfirm() const { return SourceOf(PT_A) != 0u; }
    // Lo aprendido. forTitle: lo saltado se anula para no heredarlo de [global]. Conserva las
    // zonas muertas y curvas de keep.
    void Result(const PadMap* keep, bool forTitle, PadMap& out) const;
    // Lo pulsado, visto con lo asignado hasta ahora.
    void Preview(const AnyLinkPadLive& in, PadArtState& st) const;

private:
    struct Axis { float rest; unsigned char seen; signed char zone; };  // zone: -1 reposa abajo, 0 centro, 1 arriba

    float Pos(const AnyLinkPadLive& in, int a) const;
    void LearnAxis(int a, float pos);
    int  Travel(const AnyLinkPadLive& in, int a, u8& src) const;    // 0..100
    u8   SourceOf(int target) const;
    int  SourceLevel(const AnyLinkPadLive& in, u8 src) const;    // 0..100
    void Collect(const AnyLinkPadLive& in);
    PadWizEvent Commit();
    PadWizEvent Next();
    bool Taken(const PadRule& r);
    void ClearInput();

    PadWizPhase m_phase;
    int m_kind, m_step, m_count, m_usedBy;
    u8 m_steps[PADWIZ_MAX_STEPS];
    PadRule m_rule[PADWIZ_MAX_STEPS];
    bool m_auto[PADWIZ_MAX_STEPS];      // deducido del contrario
    Axis m_axis[HID_AXIS_COUNT];
    u32 m_ignore;           // botones que ya estaban pulsados en reposo
    unsigned m_quiet, m_waited, m_held, m_idle;
    float m_last[HID_AXIS_COUNT];
    // Lo pulsado en este paso
    u8 m_btn[2];
    int m_btnCount;
    u8 m_hat;
    u8 m_axisSrc;
    int m_axisTravel;
    bool m_down, m_two, m_done;
};
