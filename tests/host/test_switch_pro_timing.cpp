// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/hid_stability_policy.h"
#include <stdio.h>
#include <string.h>

int main() {
    int failures = 0;
    uint8_t state = SW_HS_WAIT_INIT;
    uint8_t retries = 0u;

    if (SwitchProHandshakePolicy::OnTickAt(state, false, 1000u, 1100u, retries) != SW_HS_ACT_NONE ||
        state != SW_HS_WAIT_INIT ||
        SwitchProHandshakePolicy::OnTickAt(state, false, 1159u, 1100u, retries) != SW_HS_ACT_NONE ||
        SwitchProHandshakePolicy::OnTickAt(state, false, 1160u, 1100u, retries) != SW_HS_ACT_SEND_02) {
        ++failures;
    }
    if (SwitchProHandshakePolicy::OnTickAt(state, false, 1990u, 2000u, retries) != SW_HS_ACT_NONE ||
        SwitchProHandshakePolicy::OnTickAt(state, false, 2079u, 2000u, retries) != SW_HS_ACT_NONE ||
        SwitchProHandshakePolicy::OnTickAt(state, false, 2080u, 2000u, retries) != SW_HS_ACT_SEND_04) {
        ++failures;
    }

    state = SW_HS_WAIT_INIT;
    if (SwitchProHandshakePolicy::OnTickAt(state, false, 0x0000001Au, 0xFFFFFFE0u, retries) != SW_HS_ACT_NONE ||
        SwitchProHandshakePolicy::OnTickAt(state, false, 0x0000001Cu, 0xFFFFFFE0u, retries) != SW_HS_ACT_SEND_02) {
        ++failures;
    }

    state = SW_HS_WAIT_INIT;
    if (SwitchProHandshakePolicy::OnTickAt(state, false, 0xFFFFFFF0u, 0x00000010u, retries) != SW_HS_ACT_NONE ||
        state != SW_HS_WAIT_INIT) {
        ++failures;
    }
    // #38: un mando que manda 0x30 desde el principio recibe igual 80 02, 80 04 y los subcomandos.
    {
        bool full = false;
        state = SW_HS_WAIT_INIT;
        retries = 0u;
        if (SwitchProHandshakePolicy::OnInputReport(state, 0x30u, 0u, full) != SW_HS_ACT_SEND_02 || !full) ++failures;
        int sent04 = 0, sentFull = 0;
        uint32_t since = 0u;
        for (uint32_t ms = 1u; ms < 5000u; ++ms) {
            int act = (ms % 8u == 0u) ? SwitchProHandshakePolicy::OnInputReport(state, 0x30u, 0u, full) : SW_HS_ACT_NONE;
            if (act == SW_HS_ACT_NONE) act = SwitchProHandshakePolicy::OnTick(state, full, ms - since, retries);
            if (act != SW_HS_ACT_NONE) since = ms;
            if (act == SW_HS_ACT_SEND_04) ++sent04;
            if (act == SW_HS_ACT_SEND_FULL_MODE) { ++sentFull; if (ms > 250u) ++failures; }
            if (act == SW_HS_ACT_SEND_02) ++failures;
        }
        if (sent04 != 1 || sentFull != 1 || state != SW_HS_DONE) ++failures;
    }
    // #55: freno de bucle conectar/desconectar.
    {
        typedef HidReconnectLoopPolicy P;
        P::Table t;
        memset(&t, 0, sizeof(t));
        uint32_t now = 1000u;
        for (int i = 0; i < 4; ++i, now += 1500u) {
            if (P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 7u, 0u, now)) ++failures;
        }
        if (P::IsBlocked(t, 0x057Eu, 0x2009u, 0u, now)) ++failures;
        if (!P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 7u, 0u, now)) ++failures;   // 5o en < 10 s
        if (P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 7u, 0u, now + 10u)) ++failures; // una sola vez
        if (!P::IsBlocked(t, 0x057Eu, 0x2009u, 0u, now + 29999u)) ++failures;
        if (!P::IsBlockedVidPid(t, 0x057Eu, 0x2009u, now + 29999u)) ++failures;
        if (P::IsBlocked(t, 0x057Eu, 0x2009u, 1u, now)) ++failures;           // otra interfaz
        if (P::IsBlocked(t, 0x054Cu, 0x0268u, 0u, now)) ++failures;           // otro VID:PID
        if (P::IsBlocked(t, 0x057Eu, 0x2009u, 0u, now + 30000u)) ++failures;  // liberado

        // Cinco ciclos repartidos en mas de 10 s no bloquean.
        memset(&t, 0, sizeof(t));
        now = 1000u;
        for (int i = 0; i < 8; ++i, now += 2600u) {
            if (P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 7u, 0u, now)) ++failures;
        }
        // Un ciclo con reportes reinicia la cuenta.
        memset(&t, 0, sizeof(t));
        now = 1000u;
        for (int i = 0; i < 12; ++i, now += 500u) {
            const uint32_t reports = (i % 4 == 3) ? 20u : 0u;
            if (P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 7u, reports, now)) ++failures;
        }
        // Puertos (nodos) o dispositivos distintos no se suman.
        memset(&t, 0, sizeof(t));
        now = 1000u;
        for (int i = 0; i < 4; ++i, now += 200u) {
            if (P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 1u, 0u, now)) ++failures;
            if (P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 2u, 0u, now)) ++failures;
            if (P::OnDetach(t, 0x046Du, 0xC21Du, 0u, 1u, 0u, now)) ++failures;
        }
        // El reloj de 32 bits da la vuelta en mitad del bucle.
        memset(&t, 0, sizeof(t));
        now = 0xFFFFF000u;
        bool blocked = false;
        for (int i = 0; i < 5; ++i, now += 1500u) blocked = P::OnDetach(t, 0x057Eu, 0x2009u, 0u, 7u, 0u, now);
        if (!blocked || !P::IsBlocked(t, 0x057Eu, 0x2009u, 0u, now + 1000u)) ++failures;
    }

    // #55: secuencia de init minima.
    {
        for (uint32_t n = 0u; n < 5u; ++n) if (SwitchProMinimalInit::AutoAfter(n) != (n >= 2u)) ++failures;
        if (SwitchProMinimalInit::AutoAfter(5u)) ++failures;
        if (!SwitchProMinimalInit::Applies(0x057Eu, 0x2009u, true) ||
            SwitchProMinimalInit::Applies(0x057Eu, 0x2009u, false) ||
            SwitchProMinimalInit::Applies(0x057Eu, 0x2019u, true) ||
            SwitchProMinimalInit::Applies(0x054Cu, 0x2009u, true)) ++failures;
        int arm = -1, out = -1;
        for (int i = 0; i < SWMIN_STEP_COUNT; ++i) {
            if (SwitchProMinimalInit::StepAt(i) == SWMIN_ARM_IN) arm = i;
            if (SwitchProMinimalInit::StepAt(i) == SWMIN_OPEN_OUT) out = i;
        }
        // La entrada queda armada antes de abrir OUT (y del handshake), con
        // GET_REPORT_DESC conservado y espera por evento (kPollStepMs=0).
        if (SwitchProMinimalInit::kPollStepMs != 0u ||
            !SwitchProMinimalInit::IsTarget(0x057Eu, 0x2009u) ||
            SwitchProMinimalInit::IsTarget(0x057Eu, 0x2006u) ||
            SwitchProMinimalInit::IsTarget(0x054Cu, 0x2009u) ||
            SwitchProMinimalInit::InitPollMs(0x057Eu, 0x2009u) != 0u ||
            SwitchProMinimalInit::InitPollMs(0x057Eu, 0x2006u) != 5u ||
            SwitchProMinimalInit::InitPollMs(0x054Cu, 0x0CE6u) != 5u ||
            SWMIN_STEP_COUNT != 6 ||
            arm < 0 || out != SWMIN_STEP_COUNT - 1 || arm > out ||
            SwitchProMinimalInit::StepAt(-1) != SWMIN_STEP_COUNT ||
            SwitchProMinimalInit::StepAt(0) != SWMIN_OPEN_EP0 ||
            SwitchProMinimalInit::StepAt(1) != SWMIN_SET_CONFIG ||
            SwitchProMinimalInit::StepAt(2) != SWMIN_GET_REPORT_DESC ||
            SwitchProMinimalInit::StepAt(3) != SWMIN_OPEN_IN ||
            SwitchProMinimalInit::StepAt(4) != SWMIN_ARM_IN ||
            SwitchProMinimalInit::StepAt(5) != SWMIN_OPEN_OUT ||
            SwitchProMinimalInit::StepAt(SWMIN_STEP_COUNT) != SWMIN_STEP_COUNT ||
            strcmp(SwitchProMinimalInit::StepName(SWMIN_GET_REPORT_DESC), "GET_REPORT_DESC") != 0 ||
            strcmp(SwitchProMinimalInit::StepName(SWMIN_STEP_COUNT), "ninguno") != 0) ++failures;
    }

    printf("Switch Pro timing: %d failures\n", failures);
    return failures ? 1 : 0;
}
