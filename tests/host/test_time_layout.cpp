// SPDX-License-Identifier: GPL-3.0-or-later
#include "src/anylink_time.h"
#include "src/ampjack_time_policy.h"
#include "manager/manager_layout.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

static int checks = 0, fails = 0;
static void ck(bool c, const char* m) {
    ++checks;
    if (!c) { ++fails; printf("FAIL %s\n", m); }
}

static void TestHeartbeatGate() {
    AnyLinkHeartbeatGate g;
    memset(&g, 0, sizeof(g));
    ck(AnyLinkHeartbeatDue(g, 0u, 60000u), "gate first 0 due");
    for (int i = 0; i < 100; ++i)
        ck(!AnyLinkHeartbeatDue(g, 0u, 60000u), "gate frozen 0 no spam");
    ck(!AnyLinkHeartbeatDue(g, 1000u, 60000u), "gate 1s no");
    ck(!AnyLinkHeartbeatDue(g, 59999u, 60000u), "gate 59999 no");
    ck(AnyLinkHeartbeatDue(g, 60000u, 60000u), "gate 60000 due");
    ck(!AnyLinkHeartbeatDue(g, 60000u, 60000u), "gate same tick no");
    ck(!AnyLinkHeartbeatDue(g, 119999u, 60000u), "gate 119999 no");
    ck(AnyLinkHeartbeatDue(g, 120000u, 60000u), "gate 120000 due");

    // Envoltura de 32 bits (equivalente a ~49.7 dias de ms)
    AnyLinkHeartbeatGate w;
    memset(&w, 0, sizeof(w));
    const unsigned long nearWrap = 0xFFFFFF00ul;
    ck(AnyLinkHeartbeatDue(w, nearWrap, 60000u), "gate wrap first");
    ck(!AnyLinkHeartbeatDue(w, 0x00000080ul, 60000u), "gate wrap short no");
    ck(AnyLinkHeartbeatDue(w, 0x0000EB40ul, 60000u), "gate wrap full due");

    // Reloj real monotono en host no atascado en 0 y avanza
    const unsigned long a = AnyLink_NowMs();
    Sleep(30);
    const unsigned long b = AnyLink_NowMs();
    Sleep(30);
    const unsigned long c = AnyLink_NowMs();
    ck((b - a) <= 60000ul, "now sane a->b");
    ck((c - b) <= 60000ul, "now sane b->c");
    ck((b - a) + (c - b) >= 10ul, "now advances at least 10ms in 60ms");
}

static void TestLayoutMatrix() {
    struct Mode { unsigned int w, h; bool wide; bool expect4x3; int expW, expH; };
    static const Mode modes[] = {
        { 640, 480, false, true,  640, 480 },
        { 640, 480, true,  false, 640, 480 },
        { 848, 480, true,  false, 848, 480 },
        { 1024, 768, false, true, 1024, 768 },
        { 1280, 720, true, false, 1280, 720 },
        { 1920, 1080, true, false, 1920, 1080 },
        { 1360, 768, true, false, 1360, 768 },
        { 1024, 768, true, false, 1024, 768 },
        { 1280, 1024, false, true, 1280, 1024 },
    };
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        ManagerVideoModeIn in;
        in.width = modes[i].w; in.height = modes[i].h; in.wideScreen = modes[i].wide;
        int cand[3][2];
        const int n = Manager_BuildBackbufferCandidates(in, cand);
        ck(n >= 1 && n <= 3, "layout candidates count");
        ck(cand[0][0] == modes[i].expW && cand[0][1] == modes[i].expH, "layout first candidate");
        for (int c = 0; c < n; ++c) {
            ck(cand[c][0] >= 640 && cand[c][0] <= 1920 && (cand[c][0] % 8) == 0, "layout cand w aligned/range");
            ck(cand[c][1] >= 480 && cand[c][1] <= 1080 && (cand[c][1] % 8) == 0, "layout cand h aligned/range");
        }
        ManagerLayoutInfo L = Manager_ComputeLayout(cand[0][0], cand[0][1], modes[i].wide);
        ck(L.realWidth == modes[i].expW && L.realHeight == modes[i].expH && L.height == modes[i].expH, "layout chosen dims");
        // La forma la da el modo de video, y el lienzo la tiene con pixeles cuadrados.
        ck(fabsf(L.aspect - (modes[i].wide ? 16.0f / 9.0f : 4.0f / 3.0f)) < 0.02f, "layout canvas aspect");
        ck(L.is4x3 == modes[i].expect4x3, "layout 4x3 flag");
        ck(Manager_FiniteF(L.aspect) && L.aspect > 1.0f && L.aspect < 2.0f, "layout aspect");
        ck(Manager_FiniteF(L.scaleX) && L.scaleX > 0.0f, "layout scaleX");
        ck(Manager_FiniteF(L.scaleY) && L.scaleY > 0.0f, "layout scaleY");
        ck(Manager_FiniteF(L.uiScale) && L.uiScale > 0.0f, "layout uiScale");
        ck(L.safeMarginX > 0.0f && L.safeMarginY > 0.0f, "layout margins");
    }

    // Fallback ladder: actual -> 1280x720 -> 640x480
    int cand[3][2];
    ManagerVideoModeIn m1080 = { 1920, 1080, true };
    ck(Manager_BuildBackbufferCandidates(m1080, cand) == 3, "ladder 1080 count 3");
    ck(cand[0][0] == 1920 && cand[0][1] == 1080, "ladder 1080 first");
    ck(cand[1][0] == 1280 && cand[1][1] == 720, "ladder 1080 fallback 720p");
    ck(cand[2][0] == 640 && cand[2][1] == 480, "ladder 1080 fallback 480p");

    ManagerVideoModeIn zero = { 0, 0, false };
    int nz = Manager_BuildBackbufferCandidates(zero, cand);
    ck(nz == 2, "zero mode candidates 2");
    ck(cand[0][0] == 1280 && cand[0][1] == 720, "zero mode fallback 720p first");
    ck(cand[1][0] == 640 && cand[1][1] == 480, "zero mode fallback 480p second");
    ManagerLayoutInfo Lz = Manager_ComputeLayout(0, 0, false);
    ck(Lz.width == 1280 && Lz.height == 720 && !Lz.is4x3, "zero layout safe 720p 16:9");

    // Modos extremos / t240: 320x240, 640x240, 256x240, 852x480, 1366x768, 4096x2160, 1x1
    static const ManagerVideoModeIn extremes[] = {
        { 320, 240, false }, { 640, 240, false }, { 256, 240, false },
        { 852, 480, true }, { 1366, 768, true }, { 4096, 2160, false }, { 1, 1, false }
    };
    for (size_t i = 0; i < sizeof(extremes) / sizeof(extremes[0]); ++i) {
        int c2[3][2];
        int nn = Manager_BuildBackbufferCandidates(extremes[i], c2);
        ck(nn >= 1 && nn <= 3, "extreme candidates");
        for (int k = 0; k < nn; ++k) {
            ck(c2[k][0] >= 640 && c2[k][0] <= 1920 && (c2[k][0] % 8) == 0, "extreme w valid");
            ck(c2[k][1] >= 480 && c2[k][1] <= 1080 && (c2[k][1] % 8) == 0, "extreme h valid");
        }
        ManagerLayoutInfo Le = Manager_ComputeLayout(c2[0][0], c2[0][1], extremes[i].wideScreen);
        ck(Le.width > 0 && Le.height > 0, "extreme layout dims >0");
        ck(Manager_FiniteF(Le.aspect) && Manager_FiniteF(Le.uiScale), "extreme layout finite");
        ck(Manager_MeasureTextWidth(60, 0.0f, Le.text) > 0.0f, "extreme measure nonzero");
    }
    // 852x480 se alinea a 848x480 (multiplo de 8)
    ManagerVideoModeIn m852 = { 852, 480, true };
    ck(Manager_BuildBackbufferCandidates(m852, cand) >= 1 && cand[0][0] == 848, "852 aligned to 848");
    // 1366x768 se alinea a 1360x768
    ManagerVideoModeIn m1366 = { 1366, 768, true };
    ck(Manager_BuildBackbufferCandidates(m1366, cand) >= 1 && cand[0][0] == 1360, "1366 aligned to 1360");
}

static void TestTextFitAndScale() {
    struct Mode { int w, h; bool wide; };
    static const Mode modes[] = {
        { 640, 480, false }, { 848, 480, true }, { 1024, 768, false },
        { 1280, 720, true }, { 1920, 1080, true }
    };
    static const int charsList[] = { 1, 8, 24, 64, 120, 240 };
    for (size_t mi = 0; mi < sizeof(modes) / sizeof(modes[0]); ++mi) {
        ManagerLayoutInfo L = Manager_ComputeLayout(modes[mi].w, modes[mi].h, modes[mi].wide);
        const float maxWidth = static_cast<float>(modes[mi].w) * 0.72f;
        const float maxScale = 1.5f * L.uiScale;
        const float minScale = 0.70f * L.uiScale;
        for (size_t ci = 0; ci < sizeof(charsList) / sizeof(charsList[0]); ++ci) {
            const int chars = charsList[ci];
            ManagerTextFitResult r = Manager_ComputeTextFit(chars, maxWidth, maxScale, minScale, L.text);
            ck(r.canDraw, "fit canDraw");
            ck(Manager_FiniteF(r.scale) && r.scale > 0.0f && r.scale <= 8.0f, "fit scale finite/positive");
            ck(r.scale >= minScale - 0.0001f || r.truncated, "fit scale >= min or truncated");
            if (!r.truncated) {
                const float w = Manager_MeasureTextWidth(chars, r.scale, L.text);
                ck(w <= maxWidth + 0.01f, "fit measured width <= maxWidth");
                ck(r.maxChars == chars, "fit maxChars full");
            } else {
                ck(r.maxChars >= 1 && r.maxChars <= 250, "fit trunc maxChars valid");
            }
        }
        // Texto muy largo que obliga a truncar
        ManagerTextFitResult tr = Manager_ComputeTextFit(500, 120.0f, 2.0f, 1.0f, L.text);
        ck(tr.canDraw && tr.truncated && tr.maxChars >= 1, "fit long text truncates");
        // Escala 0/negativa usa el piso, nunca 0
        ck(Manager_TextHeight(0.0f, L.text) > 0.0f, "eff scale 0 safe");
        ck(Manager_TextHeight(-5.0f, L.text) > 0.0f, "eff scale neg safe");
        ck(L.compact ? Manager_TextHeight(1.0f, L.text) >= 12.8f && Manager_TextAdvance(0.0f, L.text) * L.text.pixelX >= 8.0f
                     : Manager_TextHeight(1.0f, L.text) == 8.0f, "letra minima en SD y 4:3; en HD, la de siempre");
        ck(Manager_MeasureTextWidth(0, 1.0f, L.text) == 0.0f, "measure 0 chars = 0");
    }

    // Invalid extremes: no division by zero, no NaN
    float nanv = 0.0f;
    {
        const unsigned int nanBits = 0x7fc00000u;
        memcpy(&nanv, &nanBits, sizeof(nanv));
    }
    const ManagerTextGrid grid = Manager_ComputeLayout(1280, 720, true).text;
    ManagerTextFitResult bad;
    bad = Manager_ComputeTextFit(0, 200.0f, 1.0f, 0.7f, grid);
    ck(!bad.canDraw, "fit 0 chars no draw");
    bad = Manager_ComputeTextFit(10, 0.0f, 1.0f, 0.7f, grid);
    ck(!bad.canDraw, "fit 0 maxWidth no draw");
    bad = Manager_ComputeTextFit(10, -50.0f, 1.0f, 0.7f, grid);
    ck(!bad.canDraw, "fit neg maxWidth no draw");
    bad = Manager_ComputeTextFit(10, nanv, 1.0f, 0.7f, grid);
    ck(!bad.canDraw, "fit NaN maxWidth no draw");
    bad = Manager_ComputeTextFit(10, 200.0f, 0.5f, 2.0f, grid);
    ck(bad.canDraw && Manager_FiniteF(bad.scale) && bad.scale >= 1.0f, "fit min>max clamps to floor");
    ManagerTextGrid noFloor = grid;
    noFloor.floorScale = 0.0f;
    bad = Manager_ComputeTextFit(10, 200.0f, 5.0f, -3.0f, noFloor);
    ck(bad.canDraw && Manager_FiniteF(bad.scale) && bad.scale > 0.0f, "fit floor sanitized");
}


static void TestAmpJackMonotonicTime() {
    // Fix 3: reloj monotono 64-bit para AmpJack; sin underflow ni disparo
    // prematuro del temporizador de 20 s de hooks de voz aunque el reloj de
    // pared (KeQuerySystemTime) salte o retroceda.
    ck(AmpJackTimePolicy::SafeElapsedMs(1000ull, 2000ull) == 0ull,
       "ampjack elapsed backwards returns 0 without underflow");
    ck(AmpJackTimePolicy::SafeElapsedMs(2000ull, 2000ull) == 0ull,
       "ampjack elapsed same instant 0");
    ck(AmpJackTimePolicy::SafeElapsedMs(2500ull, 2000ull) == 500ull,
       "ampjack elapsed normal 500ms");
    ck(AmpJackTimePolicy::SafeElapsedMs(~0ull, 1000ull) == (~0ull - 1000ull),
       "ampjack elapsed large 64-bit no wrap");

    ck(AmpJackTimePolicy::DeadlineAfter(1000ull, 20000ull) == 21000ull,
       "ampjack deadline now+20000");
    ck(AmpJackTimePolicy::DeadlineAfter(AmpJackTimePolicy::kNever - 5ull, 20ull) ==
       AmpJackTimePolicy::kNever,
       "ampjack deadline saturates without overflow");
    ck(!AmpJackTimePolicy::TimerDue(20999ull, 21000ull),
       "ampjack timer not due at deadline-1ms");
    ck(AmpJackTimePolicy::TimerDue(21000ull, 21000ull),
       "ampjack timer due exactly at deadline");
    ck(AmpJackTimePolicy::TimerDue(21001ull, 21000ull),
       "ampjack timer due after deadline");
    ck(!AmpJackTimePolicy::TimerDue(1000ull, 0ull),
       "ampjack timer zero deadline never armed");

    ck(!AmpJackTimePolicy::VoiceInstallDue(4999ull, 5000ull, 20000ull),
       "ampjack voice timer clock backwards no underflow/premature");
    ck(!AmpJackTimePolicy::VoiceInstallDue(24999ull, 5000ull, 20000ull),
       "ampjack voice timer 19999ms < 20s no premature");
    ck(AmpJackTimePolicy::VoiceInstallDue(25000ull, 5000ull, 20000ull),
       "ampjack voice timer fires at exactly 20s");
    ck(!AmpJackTimePolicy::VoiceInstallDue(0ull, 0ull, 20000ull),
       "ampjack voice timer unarmed arm=0 never fires");
    ck(AmpJackTimePolicy::RemainingMs(24999ull, 25000ull) == 1ull &&
       AmpJackTimePolicy::RemainingMs(26000ull, 25000ull) == 0ull,
       "ampjack remaining safe no underflow");
    ck(AmpJackTimePolicy::LogSeconds(20350ull) == 20u &&
       AmpJackTimePolicy::LogMillis(20350ull) == 350u,
       "ampjack log format 20.350");
    ck(AmpJackTimePolicy::LogSeconds(0ull) == 0u &&
       AmpJackTimePolicy::LogMillis(0ull) == 0u,
       "ampjack log format zero");

    // Modelo de extension 64-bit desde los 32 bits bajos (mftb32): cruce de
    // wrap de 32 bits (~85.9 s a 50 MHz), muestras obsoletas y monotonicidad.
    AmpJackTbState st = AmpJackTbState::Empty();
    const uint64_t tb0 = AmpJackTbPolicy::Extend(0xFFFFFF00u, st);
    ck(tb0 == 0xFFFFFF00ull, "ampjack tb first sample extended");
    const uint64_t tb1 = AmpJackTbPolicy::Extend(0x00000100u, st);
    ck(tb1 == 0x100000100ull && tb1 > tb0,
       "ampjack tb low32 wrap increments high32 monotonically");
    const uint64_t tbStale1 = AmpJackTbPolicy::Extend(0xFFFFFFF0u, st);
    ck(tbStale1 == tb1 && tbStale1 >= tb1,
       "ampjack tb stale pre-wrap sample does not regress or add 85.9s");
    const uint64_t tb2 = AmpJackTbPolicy::Extend(0x00000200u, st);
    ck(tb2 == 0x100000200ull && tb2 > tb1,
       "ampjack tb advances after stale sample");
    const uint64_t tbStale2 = AmpJackTbPolicy::Extend(0x000001F0u, st);
    ck(tbStale2 == tb2 && tbStale2 >= tb2,
       "ampjack tb slightly stale sample returns current state");
    ck((tb2 - tb0) == 0x300ull, "ampjack tb delta across wrap exact");
    ck(AmpJackTbPolicy::TbToMs(50000ull) == 1ull &&
       AmpJackTbPolicy::TbToMs(1000000000ull) == 20000ull,
       "ampjack tb 50MHz to ms conversion");

    // Simulacion del temporizador de 20 s cruzando wrap de 32 bits: nunca
    // dispara antes de 20000ms y dispara exactamente a los 20000ms.
    AmpJackTbState sim = AmpJackTbState::Empty();
    const uint64_t startLo = 0xFFFF0000ull;
    const uint64_t tbStart = AmpJackTbPolicy::Extend(static_cast<uint32_t>(startLo), sim);
    const uint64_t baseMs = AmpJackTbPolicy::TbToMs(tbStart);
    bool simEarly = false;
    bool simDue = false;
    uint64_t simDueAt = 0ull;
    uint64_t prevMs = baseMs;
    bool simMono = true;
    for (uint32_t elapsedMs = 1u; elapsedMs <= 45000u; ++elapsedMs) {
        const uint32_t lo = static_cast<uint32_t>(
            startLo + static_cast<uint64_t>(elapsedMs) * 50000ull);
        const uint64_t ext = AmpJackTbPolicy::Extend(lo, sim);
        const uint64_t nowMs = AmpJackTbPolicy::TbToMs(ext);
        if (nowMs < prevMs) simMono = false;
        prevMs = nowMs;
        if (elapsedMs < 20000u &&
            AmpJackTimePolicy::VoiceInstallDue(nowMs, baseMs, 20000ull)) {
            simEarly = true;
        }
        if (!simDue && AmpJackTimePolicy::VoiceInstallDue(nowMs, baseMs, 20000ull)) {
            simDue = true;
            simDueAt = elapsedMs;
        }
    }
    ck(simMono, "ampjack tb simulated 45s monotonic across low32 wrap");
    ck(!simEarly, "ampjack voice timer never premature across low32 wrap");
    ck(simDue && simDueAt == 20000ull,
       "ampjack voice timer fires exactly at 20000ms across wrap");

    // 1000 muestras crecientes cruzando el wrap: extension siempre monotona.
    AmpJackTbState wrapSt = AmpJackTbState::Empty();
    uint64_t prevTb = AmpJackTbPolicy::Extend(0xFFFFF000u, wrapSt);
    bool mono = true;
    for (uint32_t i = 1u; i <= 1000u; ++i) {
        const uint32_t lo = static_cast<uint32_t>(
            0xFFFFF000u + static_cast<uint64_t>(i) * 12345ull);
        const uint64_t cur = AmpJackTbPolicy::Extend(lo, wrapSt);
        if (cur < prevTb) mono = false;
        prevTb = cur;
    }
    ck(mono, "ampjack tb extension monotonic across 1000 wrap steps");
}


int main() {
    TestHeartbeatGate();
    TestAmpJackMonotonicTime();
    TestLayoutMatrix();
    TestTextFitAndScale();
    printf("checks=%d fails=%d\n", checks, fails);
    return fails ? 1 : 0;
}
