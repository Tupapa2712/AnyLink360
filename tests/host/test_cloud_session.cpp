// SPDX-License-Identifier: GPL-3.0-or-later
// Nube y dashboards (X9A): que se inicia en cada arranque, cuando empieza y termina una
// sesion, de quien es cada gancho, y que cloud_gaming_mode=1 siga exactamente igual.
#include "x12a_test.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "boot_profile.h"
#include "cloud_compat_policy.h"
#include "cloud_exit_policy.h"
#include "config_store.h"
#include "hook_share.h"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static const unsigned int kAurora = 0xF5D10000u, kStore = 0x05AB81F0u, kNexus = 0xFFFE4E50u, kDashLaunch = 0xFFFF011Du,
                          kGame = 0x5454084Eu, kUnknownDash = 0xFFFE1234u, kUnknownStep = 0xFFFE5678u;

static std::string ReadText(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) f = fopen((std::string("..\\..\\") + path).c_str(), "rb");
    if (!f) return s;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

// La politica de la 6.0 antes de X9A, copiada aqui a proposito.
static bool OldNext(bool active, unsigned int t) {
    if (active) return !(t == 0xF5D10000u || t == 0xFFFE07D1u);
    return t == 0x05AB81F0u || t == 0xFFFF011Du || t == 0xFFFE4E50u;
}

struct Step { unsigned int title; bool module; bool expect; int why; };
static CloudSession Start(unsigned int boot) {
    CloudSession s = { false, { 0u, 0u }, 0u, CLOUD_WHY_NONE };
    CloudSession_Learn(s, 0, boot);
    return s;
}
static void Run(const char* name, unsigned int boot, const Step* steps, int count) {
    CloudSession s = Start(boot);
    unsigned int prev = boot;
    for (int i = 0; i < count; ++i) {
        const bool on = CloudSession_OnTitle(s, false, steps[i].module, prev, steps[i].title);
        const bool ok = on == steps[i].expect && (steps[i].why == CLOUD_WHY_NONE || s.why == steps[i].why);
        if (!ok) printf("  %s, paso %d: 0x%08X da %d (%s)\n", name, i, steps[i].title, on ? 1 : 0, CloudWhy_Text(s.why));
        CHECK(ok);
        prev = steps[i].title;
    }
}

static void TestLegacy() {
    static const unsigned int kT[] = { kAurora, kStore, kNexus, kDashLaunch, kGame, kUnknownDash, 0xFFFE07D1u, 0xF5D20000u, 0xF5D20001u,
                                       0xC0DE9999u, 0xFFFF0055u, 0xFFFF0360u, 0xFFFE07D2u, 0u };
    const int n = sizeof(kT) / sizeof(kT[0]);
    // Todas las parejas de titulos, desde los dos estados y con cualquier dashboard aprendido.
    for (int b = 0; b < n; ++b) for (int p = 0; p < n; ++p) for (int t = 0; t < n; ++t) for (int a = 0; a < 2; ++a) for (int m = 0; m < 2; ++m) {
        CloudSession s = Start(kT[b]);
        s.active = a != 0;
        s.from = kT[p];
        CHECK(CloudSession_OnTitle(s, true, m != 0, kT[p], kT[t]) == OldNext(a != 0, kT[t]));
    }
    // Y la pausa de ganchos que sale de ahi, en la secuencia real de GodStix.
    static const unsigned int kSeq[] = { kAurora, kStore, kDashLaunch, kGame, 0xF5D20000u, kGame, kAurora, kGame };
    CloudSession s = Start(kAurora);
    bool old = false;
    CloudPause pn = { CLOUD_RUN, 0u }, po = { CLOUD_RUN, 0u };
    for (int i = 0; i < 8; ++i) {
        old = OldNext(old, kSeq[i]);
        const bool now = CloudSession_OnTitle(s, true, true, i ? kSeq[i - 1] : 0u, kSeq[i]);
        CHECK(CloudPause_OnTitle(pn, now, true, 12000u, i * 1000u) == CloudPause_OnTitle(po, old, true, 12000u, i * 1000u));
        CHECK(pn.state == po.state && pn.endMs == po.endMs);
    }
}

static void TestSessions() {
    const Step godstix[] = { { kStore, true, true, CLOUD_WHY_STORE }, { kDashLaunch, true, true, 0 }, { kUnknownStep, true, true, 0 },
                             { kGame, true, true, 0 }, { kGame + 1u, true, true, 0 }, { kAurora, true, false, CLOUD_WHY_KNOWN },
                             { kGame, true, false, 0 } };
    Run("GodStix desde Aurora", kAurora, godstix, 7);
    const Step nova[] = { { kGodStixNovaTitleId, false, true, CLOUD_WHY_STORE }, { kGame, true, true, 0 },
                          { kAurora, true, false, CLOUD_WHY_KNOWN } };
    Run("GodStix Store 2.0.0", kAurora, nova, 3);
    CHECK(!CloudCompat_CanLearn(kGodStixNovaTitleId));
    const Step nexus[] = { { kNexus, false, true, CLOUD_WHY_STORE }, { 0x41560855u, false, true, 0 }, { kNexus, false, true, 0 },
                           { 0xFFFE07D1u, false, false, CLOUD_WHY_KNOWN } };
    Run("NexusPlay al dashboard oficial", 0xFFFE07D1u, nexus, 4);
    static const unsigned int kKnown[] = { 0xF5D20000u, 0xF5D20001u, 0xC0DE9999u, 0xFFFF0055u, 0xFFFF0360u };
    for (int i = 0; i < 5; ++i) {
        const Step end[] = { { kStore, false, true, CLOUD_WHY_STORE }, { kGame, false, true, 0 }, { kKnown[i], false, false, CLOUD_WHY_KNOWN } };
        Run("dashboards conocidos", kAurora, end, 3);
    }
    // Series 360 o Nexus: su titulo no se conoce, pero es el que arranco la consola.
    const Step own[] = { { kStore, true, true, 0 }, { kUnknownStep, true, true, 0 }, { kGame, true, true, 0 },
                         { kUnknownDash, true, false, CLOUD_WHY_BOOT }, { kStore, true, true, CLOUD_WHY_STORE } };
    Run("dashboard desconocido de la consola", kUnknownDash, own, 5);
    // Un dashboard abierto despues, desde otro: cuenta el titulo desde el que se abrio la tienda.
    const Step other[] = { { kUnknownDash, false, false, 0 }, { kStore, false, true, 0 }, { kGame, false, true, 0 },
                           { kUnknownDash, false, false, CLOUD_WHY_FROM } };
    Run("dashboard abierto a mano", kAurora, other, 4);
    // Tienda abierta con un juego en marcha: volver a ese juego no termina la sesion.
    const Step game[] = { { kStore, false, true, 0 }, { kGame, false, true, 0 }, { kAurora, false, false, 0 } };
    Run("abierta desde un juego", kGame, game, 3);
    // DashLaunch sin nada de la nube no es una sesion; con un modulo cargado, si.
    const Step launch[] = { { kDashLaunch, false, false, 0 }, { kAurora, false, false, 0 }, { kDashLaunch, true, true, CLOUD_WHY_MODULE },
                            { kGame, true, true, 0 }, { kAurora, true, false, 0 } };
    Run("DashLaunch", kAurora, launch, 5);

    CloudSession s = Start(kGame);
    CHECK(s.boot[0] == 0u);
    CloudSession_Learn(s, 1, kStore);
    CloudSession_Learn(s, 1, 0xFFFE07D2u);
    CHECK(s.boot[1] == 0u);
    CloudSession_Learn(s, 1, kUnknownDash);
    s.active = true;
    CloudSession_Learn(s, 0, kUnknownStep);     // dentro de la sesion no se aprende
    CHECK(s.boot[1] == kUnknownDash && s.boot[0] == 0u);
    CHECK(CloudCompat_IsCommercial(0x4D5307E6u) && CloudCompat_IsCommercial(0x58410A00u) && !CloudCompat_IsCommercial(kUnknownDash));

    // Cesion y vuelta: pausa al entrar, 12 s de espera al salir, y se reanuda.
    CloudPause p = { CLOUD_RUN, 0u };
    CloudSession c = Start(kUnknownDash);
    CHECK(CloudPause_OnTitle(p, CloudSession_OnTitle(c, false, false, kUnknownDash, kStore), true, 12000u, 1000u) == CLOUD_ACT_PAUSE);
    CHECK(CloudPause_OnTitle(p, CloudSession_OnTitle(c, false, false, kStore, kGame), true, 12000u, 5000u) == CLOUD_ACT_NONE);
    CHECK(CloudPause_OnTitle(p, CloudSession_OnTitle(c, false, false, kGame, kUnknownDash), true, 12000u, 9000u) == CLOUD_ACT_NONE);
    CHECK(p.state == CLOUD_LEAVING && CloudPause_Tick(p, 20000u) == CLOUD_ACT_NONE && CloudPause_Tick(p, 21001u) == CLOUD_ACT_RESUME);

    char t[64];
    CloudModules_Text(0u, t, sizeof(t));
    CHECK(strcmp(t, "ninguno") == 0);
    CloudModules_Text(5u, t, sizeof(t));
    CHECK(strcmp(t, "GsNetIso.xex,NexusLink.xex") == 0);
    CloudModules_Text(7u, t, sizeof(t));
    CHECK(strlen(t) == 43u);
}

static int Bits(const BootProfile& p) {
    return (p.kernel ? 1 : 0) | (p.net ? 2 : 0) | (p.ampjack ? 4 : 0) | (p.pads ? 8 : 0) | (p.guide ? 16 : 0) | (p.capture ? 32 : 0) | (p.voice ? 64 : 0);
}
static void TestBoot() {
    // La condicion de antes era la misma en todas: ni modo seguro ni modo Cloud.
    for (int safe = 0; safe < 2; ++safe) for (int cloud = 0; cloud < 2; ++cloud)
        CHECK(Bits(BootProfile_Make(safe != 0, cloud != 0, 0u)) == (!safe && !cloud ? 127 : 0));
    // La prueba devuelve una pieza y solo en modo Cloud sin modo seguro.
    static const int kPiece[4] = { 0, 1, 8, 16 };
    for (unsigned t = 0; t < 4u; ++t) {
        CHECK(Bits(BootProfile_Make(false, true, t)) == kPiece[t]);
        CHECK(Bits(BootProfile_Make(false, false, t)) == 127 && Bits(BootProfile_Make(true, false, t)) == 0 &&
              Bits(BootProfile_Make(true, true, t)) == 0);
    }
    CHECK(Bits(BootProfile_Make(false, true, 9u)) == 0);
    char t[128];
    BootProfile_Missing(BootProfile_Make(false, false, 0u), t, sizeof(t));
    CHECK(strcmp(t, "nada") == 0);
    BootProfile_Missing(BootProfile_Make(false, true, 0u), t, sizeof(t));
    CHECK(strstr(t, "parches de kernel, Wi-Fi USB, AmpJack, mandos virtuales, panel de la Guia, captura MEC, voz") == t);
    BootProfile_Missing(BootProfile_Make(false, true, CLOUD_TEST_GUIDE), t, sizeof(t));
    CHECK(strstr(t, "Guia") == NULL && strstr(t, "AmpJack") != NULL);
}

static void TestHooks() {
    const unsigned int at = 0x81700000u;
    unsigned int clean[4] = { 0x7D8802A6u, 0x91810008u, 0x9421FFA0u, 0x7C7F1B78u };
    unsigned int ours[4] = { 0x3D6091D1u, 0x396B2345u, 0x7D6903A6u, 0x4E800420u };
    unsigned int other[4] = { 0x3D6091F0u, 0x616B0100u, 0x7D6903A6u, 0x4E800420u };
    unsigned int addi[4] = { 0x3D609201u, 0x396B8000u, 0x7D6903A6u, 0x4E800420u };
    unsigned int lwz[4] = { 0x3D809200u, 0x818C0010u, 0x7D8903A6u, 0x4E800420u };
    unsigned int branch[4] = { 0x48001000u, clean[1], clean[2], clean[3] };
    unsigned int back[4] = { 0x4BFFFFF0u, clean[1], clean[2], clean[3] };
    bool ind = true;
    CHECK(HookJump_Target(clean, at, ind) == 0u && !ind);
    CHECK(HookJump_Target(other, at, ind) == 0x91F00100u && HookJump_Target(addi, at, ind) == 0x92008000u);
    CHECK(HookJump_Target(lwz, at, ind) == 0x92000010u && ind);
    CHECK(HookJump_Target(branch, at, ind) == at + 0x1000u && !ind && HookJump_Target(back, at, ind) == at - 0x10u);
    CHECK(HookShare_Of(false, clean, clean, clean, at, ind).state == HOOK_FREE);
    HookShare s = HookShare_Of(false, branch, clean, clean, at, ind);
    CHECK(s.state == HOOK_CEDED && s.jump == at + 0x1000u);
    CHECK(HookShare_System(s).state == HOOK_FREE);      // rama del propio modulo
    CHECK(HookShare_Of(true, ours, clean, ours, at, ind).state == HOOK_OURS);
    s = HookShare_Of(true, ours, other, ours, at, ind);
    CHECK(s.state == HOOK_CHAINED && s.jump == 0x91F00100u && HookShare_System(s).state == HOOK_OURS);
    s = HookShare_Of(true, other, clean, ours, at, ind);
    CHECK(s.state == HOOK_COVERED && s.jump == 0x91F00100u);
    CHECK(HookShare_Rank(HOOK_CEDED) > HookShare_Rank(HOOK_COVERED) && HookShare_Rank(HOOK_COVERED) > HookShare_Rank(HOOK_CHAINED));
}

// main.cpp no se compila en el PC: que las decisiones sigan saliendo de estas politicas.
static void TestMain() {
    AnyLinkConfig c;
    ResetDefaultConfig(c);
    CHECK(!c.cloudGamingMode && !c.cloudOnce && c.cloudTest == 0u);
    const std::string m = ReadText("src\\main.cpp"), g = ReadText("src\\guide_panel.cpp"), s = ReadText("src\\config_store.cpp");
    CHECK(!m.empty() && m.find("!initCfg.safeMode && !initCfg.cloudGamingMode") == std::string::npos);
    CHECK(m.find("CloudSession_OnTitle(g_cloudSession, cloudBoot,") != std::string::npos);
    CHECK(m.find("CloudCompat_NextActive") == std::string::npos);
    CHECK(m.find("(!cloudBoot || g_bootCloudTest != 0u)") != std::string::npos);
    // En un arranque Cloud el gancho xam@421 no se pone aunque se cambie el ajuste.
    CHECK(g.find("!g_launchTrampolineTried && !g_hooks[H_LAUNCH_TITLE_EX].active &&\n        !Config_GetCloudGamingMode()") != std::string::npos);
    CHECK(m.find("InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) != 0);\n    if (!g_cfgLockInit) return;") != std::string::npos);
    CHECK(s.find("outConfig.cloudGamingMode = (val != 0);\n        outConfig.cloudOnce = (val == CLOUD_MODE_ONCE);") != std::string::npos);
    CHECK(s.find("config.cloudGamingMode ? (config.cloudOnce ? CLOUD_MODE_ONCE : CLOUD_MODE_ON) : CLOUD_MODE_OFF);") != std::string::npos);
    // Guardar un ajuste de mandos o restaurar los de fabrica no pone los ganchos de XInput en un
    // arranque Cloud, seguro o minimo: solo RunAnyLinkMain llama a Xv_SetEnabled.
    CHECK(m.find("static void SetPadsFromManager(bool enabled) {\n    if (g_boot.pads) Xv_SetEnabled(enabled);\n}") != std::string::npos);
    CHECK(m.find("g_boot = BootProfile_Make(true, false, 0u);") < m.find("g_boot = BootProfile_Make(initCfg.safeMode"));
    int xv = 0;
    for (size_t at = m.find("Xv_SetEnabled("); at != std::string::npos; at = m.find("Xv_SetEnabled(", at + 1)) ++xv;
    CHECK(xv == 4);     // SetPadsFromManager, las dos del arranque y un comentario
    CHECK(CLOUD_MODE_OFF == 0 && CLOUD_MODE_ON == 1 && CLOUD_MODE_ONCE == 2);      // numeros de config.ini
}

// config.ini: 0, 1 y lo que no sea 2 se leen como antes. Guardar solo funciona en la consola:
// TestMain mira la expresion que se escribe.
static void TestConfig() {
    char dir[MAX_PATH], path[MAX_PATH + 16];
    GetTempPathA(MAX_PATH, dir);
    strcat(dir, "anylink_x9a");
    CreateDirectoryA(dir, NULL);
    sprintf(path, "%s\\config.ini", dir);
    struct Row { const char* text; bool on, once; int test; };
    static const Row kRows[] = {
        { "cloud_gaming_mode=0\n", false, false, 0 }, { "cloud_gaming_mode=1\ncloud_off_v62=1\n", true, false, 0 },
        { "cloud_off_v62=1\ncloud_gaming_mode=7\n", true, false, 0 }, { "cloud_gaming_mode=-1\ncloud_off_v62=1\n", true, false, 0 },
        { "cloud_gaming_mode=2\ncloud_test=3\ncloud_off_v62=1\n", true, true, 3 },
        // Sin la marca viene de antes de la 6.2: se apaga una vez.
        { "cloud_gaming_mode=1\n", false, false, 0 }, { "cloud_gaming_mode=2\ncloud_test=3\n", false, false, 0 },
        { "cloud_gaming_mode=1\ncloud_off_v62=0\n", false, false, 0 }, { "cloud_test=9\n", false, false, 0 },
        { "cloud_test=-4\n", false, false, 0 }, { "wifi=0\n", false, false, 0 } };
    for (size_t i = 0; i < sizeof(kRows) / sizeof(kRows[0]); ++i) {
        FILE* f = fopen(path, "wb");
        CHECK(f != NULL);
        if (!f) return;
        fputs(kRows[i].text, f);
        fclose(f);
        AnyLinkConfig c;
        LoadAnyLinkConfig(dir, c);
        CHECK(c.cloudGamingMode == kRows[i].on && c.cloudOnce == kRows[i].once && c.cloudTest == kRows[i].test);
    }
    DeleteFileA(path);
    RemoveDirectoryA(dir);
}

int main() {
    TestLegacy();
    TestConfig();
    TestSessions();
    TestBoot();
    TestHooks();
    TestMain();
    return Finish("test_cloud_session");
}
