// SPDX-License-Identifier: GPL-3.0-or-later
// Pruebas host de src/ble_link_policy.h (fase 2 v6.0: mantenimiento BLE).
#include "../../src/ble_link_policy.h"
#include "../../src/bt_worker_policy.h"
#include "../../src/config_store.h"

#include <stdio.h>
#include <string.h>

// config_store.cpp las necesita; en host no escriben nada.
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static int g_checks = 0;
static int g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL linea %d: %s\n", __LINE__, #c); } } while (0)

static void TestConnParams() {
    CHECK(BleLink_ConnParamsValid(6, 6, 0, 10));
    CHECK(BleLink_ConnParamsValid(3200, 3200, 0, 3200));
    CHECK(!BleLink_ConnParamsValid(3200, 3200, 3, 3200)); // 12800 == 4*3200: no estricto
    CHECK(BleLink_ConnParamsValid(6, 3200, 0, 3200));
    CHECK(BleLink_ConnParamsValid(6, 6, 499, 3200));
    CHECK(!BleLink_ConnParamsValid(6, 6, 500, 3200));
    CHECK(!BleLink_ConnParamsValid(5, 6, 0, 100));
    CHECK(!BleLink_ConnParamsValid(7, 6, 0, 100));
    CHECK(!BleLink_ConnParamsValid(6, 3201, 0, 3200));
    CHECK(!BleLink_ConnParamsValid(6, 6, 0, 9));
    CHECK(!BleLink_ConnParamsValid(6, 6, 0, 3201));
    // Borde de la desigualdad: timeout*4 == (1+lat)*max no vale.
    CHECK(!BleLink_ConnParamsValid(6, 40, 0, 10));
    CHECK(BleLink_ConnParamsValid(6, 39, 0, 10));
    CHECK(!BleLink_ConnParamsValid(6, 100, 3, 100));
    CHECK(BleLink_ConnParamsValid(6, 100, 3, 101));
}

static void TestSignalingLeCodes() {
    uint8_t rsp[6];
    BleConnParams p;
    // 0x17 y 0x19 son peticiones en el canal LE aunque sean impares.
    const uint8_t c17[4] = { 0x17, 0x05, 0x00, 0x00 };
    const uint8_t c19[4] = { 0x19, 0x06, 0x00, 0x00 };
    const uint8_t c14[4] = { 0x14, 0x07, 0x00, 0x00 };
    const uint8_t c06[4] = { 0x06, 0x08, 0x00, 0x00 };
    CHECK(BleLink_HandleSignaling(c17, 4, rsp, &p) == BLE_SIG_REJECT_COMMAND && rsp[0] == 0x01 && rsp[1] == 0x05);
    CHECK(BleLink_HandleSignaling(c19, 4, rsp, &p) == BLE_SIG_REJECT_COMMAND && rsp[1] == 0x06);
    CHECK(BleLink_HandleSignaling(c14, 4, rsp, &p) == BLE_SIG_REJECT_COMMAND);
    CHECK(BleLink_HandleSignaling(c06, 4, rsp, &p) == BLE_SIG_REJECT_COMMAND);
    // Indicaciones y respuestas nunca se contestan.
    const uint8_t none[7] = { 0x01, 0x07, 0x13, 0x15, 0x16, 0x18, 0x1A };
    for (int i = 0; i < 7; ++i) {
        const uint8_t pdu[4] = { none[i], 0x09, 0x00, 0x00 };
        CHECK(BleLink_HandleSignaling(pdu, 4, rsp, &p) == BLE_SIG_NONE);
    }
    // Transaccion ATT y direcciones privadas.
    CHECK(!BleLink_AttPendingExpired(true, 29999u));
    CHECK(BleLink_AttPendingExpired(true, 30000u));
    CHECK(!BleLink_AttPendingExpired(false, 60000u));
    const uint8_t rpa[6]  = { 1, 2, 3, 4, 5, 0x4A };
    const uint8_t stat[6] = { 1, 2, 3, 4, 5, 0xCA };
    CHECK(BleLink_IsResolvablePrivate(1u, rpa));
    CHECK(!BleLink_IsResolvablePrivate(0u, rpa));
    CHECK(!BleLink_IsResolvablePrivate(1u, stat));
}

static void TestSignaling() {
    const uint8_t req[12] = { 0x12, 0x07, 8, 0, 6, 0, 12, 0, 2, 0, 0x90, 0x01 };
    uint8_t rsp[6];
    BleConnParams p;
    CHECK(BleLink_HandleSignaling(req, 12, rsp, &p) == BLE_SIG_PARAMS_ACCEPTED);
    const uint8_t ok[6] = { 0x13, 0x07, 2, 0, 0, 0 };
    CHECK(memcmp(rsp, ok, 6) == 0);
    CHECK(p.intervalMin == 6 && p.intervalMax == 12 && p.latency == 2 && p.timeout == 400);

    uint8_t bad[12];
    memcpy(bad, req, 12);
    bad[4] = 5;
    CHECK(BleLink_HandleSignaling(bad, 12, rsp, &p) == BLE_SIG_PARAMS_REJECTED);
    CHECK(rsp[0] == 0x13 && rsp[4] == 1 && rsp[5] == 0);

    const uint8_t unknown[4] = { 0x14, 0x09, 0, 0 };
    CHECK(BleLink_HandleSignaling(unknown, 4, rsp, &p) == BLE_SIG_REJECT_COMMAND);
    const uint8_t rej[6] = { 0x01, 0x09, 2, 0, 0, 0 };
    CHECK(memcmp(rsp, rej, 6) == 0);

    const uint8_t r13[6] = { 0x13, 1, 2, 0, 0, 0 };
    const uint8_t r01[6] = { 0x01, 1, 2, 0, 0, 0 };
    const uint8_t r15[4] = { 0x15, 1, 0, 0 };
    CHECK(BleLink_HandleSignaling(r13, 6, rsp, &p) == BLE_SIG_NONE);
    CHECK(BleLink_HandleSignaling(r01, 6, rsp, &p) == BLE_SIG_NONE);
    CHECK(BleLink_HandleSignaling(r15, 4, rsp, &p) == BLE_SIG_NONE);
    CHECK(BleLink_HandleSignaling(req, 3, rsp, &p) == BLE_SIG_NONE);
}

static void TestHciBuilders() {
    const BleConnParams p = { 6, 12, 2, 400 };
    uint8_t out[14];
    BleLink_BuildConnUpdate(0x0041, p, out);
    const uint8_t want[14] = { 0x41, 0, 6, 0, 12, 0, 2, 0, 0x90, 0x01, 0, 0, 0, 0 };
    CHECK(memcmp(out, want, 14) == 0);
    uint8_t neg[3];
    BleLink_BuildParamNegReply(0x0041, 0x3B, neg);
    CHECK(neg[0] == 0x41 && neg[1] == 0 && neg[2] == 0x3B);
}

static void TestAtt() {
    CHECK(BleLink_ChooseMtu(512) == 247);
    CHECK(BleLink_ChooseMtu(100) == 96);
    CHECK(BleLink_ChooseMtu(10) == 23);
    CHECK(BleLink_ChooseMtu(0) == 23);
    uint8_t mtu[3];
    BleLink_BuildMtuRsp(247, mtu);
    CHECK(mtu[0] == 0x03 && mtu[1] == 247 && mtu[2] == 0);

    uint8_t out[5];
    const uint8_t notFound[4] = { 0x04, 0x06, 0x08, 0x10 };
    for (int i = 0; i < 4; ++i) {
        const uint8_t pdu[7] = { notFound[i], 0x34, 0x12, 0xFF, 0xFF, 0x00, 0x28 };
        CHECK(BleLink_BuildAttErrorFor(pdu, 7, out));
        CHECK(out[0] == 0x01 && out[1] == notFound[i] && out[2] == 0x34 && out[3] == 0x12 && out[4] == 0x0A);
    }
    const uint8_t invalid[5] = { 0x0A, 0x0C, 0x0E, 0x12, 0x16 };
    for (int i = 0; i < 5; ++i) {
        const uint8_t pdu[5] = { invalid[i], 0x05, 0x00, 0, 0 };
        CHECK(BleLink_BuildAttErrorFor(pdu, 5, out));
        CHECK(out[1] == invalid[i] && out[2] == 0x05 && out[4] == 0x01);
    }
    const uint8_t exec[2] = { 0x18, 0x01 };
    CHECK(BleLink_BuildAttErrorFor(exec, 2, out) && out[2] == 0 && out[3] == 0 && out[4] == 0x01);

    const uint8_t silent[] = { 0x52, 0xD2, 0x1B, 0x1D, 0x1E, 0x01, 0x03, 0x05, 0x09, 0x0B, 0x11, 0x13 };
    for (size_t i = 0; i < sizeof(silent); ++i) {
        const uint8_t pdu[3] = { silent[i], 1, 0 };
        CHECK(!BleLink_BuildAttErrorFor(pdu, 3, out));
    }
}

static BleBond MakeBond(uint8_t id) {
    BleBond b;
    memset(&b, 0, sizeof(b));
    b.addr[0] = id;
    b.addrType = 1;
    b.keySize = 16;
    for (int i = 0; i < 16; ++i) b.ltk[i] = static_cast<uint8_t>(id + i);
    b.ediv = static_cast<uint16_t>(0x1200 + id);
    for (int i = 0; i < 8; ++i) b.rand[i] = static_cast<uint8_t>(0x80 + i);
    return b;
}

static void TestBonds() {
    static BleBondTable t, u;
    static uint8_t buf[kBleBondsMaxSize];
    BleBonds_Clear(t);
    BleBonds_Upsert(t, MakeBond(1));
    BleBonds_Upsert(t, MakeBond(2));
    const size_t n = BleBonds_Serialize(t, buf, sizeof(buf));
    CHECK(n == 8 + 80 + 4);
    CHECK(BleBonds_Parse(buf, n, u));
    CHECK(u.count == 2);
    CHECK(memcmp(u.items[1].ltk, t.items[1].ltk, 16) == 0);
    CHECK(u.items[1].ediv == 0x1202 && u.items[1].rand[7] == 0x87 && u.items[1].useSeq == 2);

    buf[n - 1] ^= 1;
    CHECK(!BleBonds_Parse(buf, n, u) && u.count == 0);
    buf[n - 1] ^= 1;
    buf[4] = 2;
    CHECK(!BleBonds_Parse(buf, n, u));
    buf[4] = 1;
    CHECK(!BleBonds_Parse(buf, n - 1, u));
    CHECK(!BleBonds_Parse(buf, 5, u));

    BleBonds_Clear(t);
    for (int i = 1; i <= 16; ++i) BleBonds_Upsert(t, MakeBond(static_cast<uint8_t>(i)));
    BleBonds_Upsert(t, MakeBond(1)); // el 1 pasa a ser el mas reciente
    CHECK(t.count == 16);
    BleBonds_Upsert(t, MakeBond(17));
    const uint8_t a1[6] = { 1 }, a2[6] = { 2 }, a17[6] = { 17 };
    CHECK(t.count == 16);
    CHECK(BleBonds_Find(t, a2) < 0);
    CHECK(BleBonds_Find(t, a1) >= 0 && BleBonds_Find(t, a17) >= 0);
    CHECK(BleBonds_Serialize(t, buf, sizeof(buf)) == kBleBondsMaxSize);

    CHECK(BleBonds_Remove(t, a1));
    CHECK(t.count == 15 && BleBonds_Find(t, a1) < 0);
    CHECK(!BleBonds_Remove(t, a1));
}

static void TestTick() {
    BleLinkState s = { true, true, true };
    CHECK(BleLink_TickDecision(s, 0, 19999, false, false) == BLE_TICK_NONE);
    CHECK(BleLink_TickDecision(s, 0, 20000, false, false) == BLE_TICK_DISCONNECT);
    CHECK(BleLink_TickDecision(s, 9999, 60000, true, false) == BLE_TICK_NONE);
    CHECK(BleLink_TickDecision(s, 10000, 60000, true, false) == BLE_TICK_KEEPALIVE);
    CHECK(BleLink_TickDecision(s, 30000, 60000, true, true) == BLE_TICK_NONE);
    s.haveReadableHandle = false;
    CHECK(BleLink_TickDecision(s, 30000, 60000, true, false) == BLE_TICK_NONE);
    s.haveReadableHandle = true;
    s.keepaliveEnabled = false;
    CHECK(BleLink_TickDecision(s, 30000, 60000, true, false) == BLE_TICK_NONE);
    CHECK(BleLink_TickDecision(s, 0, 20000, false, false) == BLE_TICK_DISCONNECT);
    s.connected = false;
    CHECK(BleLink_TickDecision(s, 30000, 60000, false, false) == BLE_TICK_NONE);
}

static void TestWorkerWait() {
    CHECK(BtWorker_WaitMs(true, false, false) == 2u);
    CHECK(BtWorker_WaitMs(true, true, true) == 2u);
    CHECK(BtWorker_WaitMs(false, true, false) == 2u);
    CHECK(BtWorker_WaitMs(false, true, true) == 2u);
    CHECK(BtWorker_WaitMs(false, false, true) == 4u);
    CHECK(BtWorker_WaitMs(false, false, false) == 25u);
}

static void TestWorkerTickMs() {
    // bt_worker_event=0: siempre el valor fijo, pase el tiempo que pase.
    CHECK(BtWorker_TickMs(false, true, 5000u, 1000u, 25u) == 25u);
    CHECK(BtWorker_TickMs(false, true, 1001u, 1000u, 20u) == 20u);
    // bt_worker_event=1: tiempo real, con tope de 100 ms.
    CHECK(BtWorker_TickMs(true, false, 5000u, 0u, 25u) == 25u); // primer Tick
    CHECK(BtWorker_TickMs(true, true, 1000u, 1000u, 25u) == 0u);
    CHECK(BtWorker_TickMs(true, true, 1003u, 1000u, 25u) == 3u);
    CHECK(BtWorker_TickMs(true, true, 1099u, 1000u, 25u) == 99u);
    CHECK(BtWorker_TickMs(true, true, 1100u, 1000u, 25u) == 100u);
    CHECK(BtWorker_TickMs(true, true, 1101u, 1000u, 25u) == 100u);
    CHECK(BtWorker_TickMs(true, true, 900000u, 1000u, 25u) == 100u);
    CHECK(BtWorker_TickMs(true, true, 4u, 0xFFFFFFFEu, 25u) == 6u); // envoltura
}

static void TestWorkerStats() {
    BtWorkerStats s;
    memset(&s, 0, sizeof(s));
    BtWorkerReport r;
    memset(&r, 0, sizeof(r));
    // Apagado: ni cuenta ni informa.
    CHECK(!BtWorkerStats_Loop(s, false, 100000u, r));
    BtWorkerStats_Packet(s, 10u, 20u);
    CHECK(!s.active && s.packets == 0u);
    CHECK(!BtWorkerStats_Loop(s, true, 1000u, r)); // abre la ventana
    BtWorkerStats_Packet(s, 1000u, 1200u);
    BtWorkerStats_Packet(s, 0xFFFFFFF0u, 0x54u);   // 100 us con envoltura
    BtWorkerStats_Packet(s, 0u, 5000u);            // sin marca
    BtWorkerStats_Packet(s, 5000u, 4999u);         // reloj por detras
    for (uint32_t i = 1u; i < 600u; ++i) CHECK(!BtWorkerStats_Loop(s, true, 1000u + i * 100u, r));
    CHECK(BtWorkerStats_Loop(s, true, 61000u, r));
    CHECK(r.loopsPerSec == 10u && r.packets == 2u && r.avgUs == 150u && r.maxUs == 200u);
    // Ventana nueva: sin paquetes no divide por cero.
    CHECK(!BtWorkerStats_Loop(s, true, 61001u, r));
    CHECK(BtWorkerStats_Loop(s, true, 121000u, r));
    CHECK(r.packets == 0u && r.avgUs == 0u && r.maxUs == 0u);
    // Apagar y encender descarta la ventana a medias.
    CHECK(!BtWorkerStats_Loop(s, false, 200000u, r));
    CHECK(!BtWorkerStats_Loop(s, true, 300000u, r));
}

static void TestWorkerConfigDefault() {
    AnyLinkConfig cfg;
    ResetDefaultConfig(cfg);
    CHECK(!cfg.btWorkerEvent);
    CHECK(!Config_GetBtWorkerEvent());
}

int main() {
    TestWorkerWait();
    TestWorkerTickMs();
    TestWorkerStats();
    TestWorkerConfigDefault();
    TestConnParams();
    TestSignaling();
    TestSignalingLeCodes();
    TestHciBuilders();
    TestAtt();
    TestBonds();
    TestTick();
    printf("test_ble_link_maint: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
