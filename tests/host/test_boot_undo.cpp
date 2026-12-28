// SPDX-License-Identifier: GPL-3.0-or-later
// Deshacer el arranque: lee src/main.cpp y comprueba que todo lo que se inicia tiene su
// cierre en StopAll, que los tres caminos de salida pasan por ahi y que cada fase se anota
// antes de empezar.
#include <stdio.h>
#include <string.h>
#include <string>

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("  FALLO %s\n", what.c_str()); }
}

static std::string Read(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) != 0) s.append(b, n);
    fclose(f);
    return s;
}

static std::string Body(const std::string& src, const char* head) {
    const size_t a = src.find(head);
    if (a == std::string::npos) return "";
    const size_t b = src.find("\n}\n", a);
    std::string body = src.substr(a, b - a), out;
    for (size_t i = 0; i < body.size(); ++i) {     // sin comentarios de linea
        if (body[i] == '/' && i + 1 < body.size() && body[i + 1] == '/') {
            while (i < body.size() && body[i] != '\n') ++i;
        }
        if (i < body.size()) out += body[i];
    }
    return out;
}

static int Count(const std::string& s, const char* what) {
    int n = 0;
    for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + 1)) ++n;
    return n;
}

int main() {
    const std::string src = Read("src\\main.cpp");
    const std::string run = Body(src, "static void RunAnyLinkMain(void* pluginModuleHandle) {");
    const std::string stop = Body(src, "static void StopAll() {");
    const std::string crash = Body(src, "void SafeShutdown(const char* moduleName");
    ck(!run.empty() && !stop.empty() && !crash.empty(), "main.cpp legible");
    // La tabla de camaras la libera solo el hilo principal: dos salidas de RunAnyLinkMain.
    ck(Count(run, "StopAll();") == Count(run, "Mousehook_Shutdown();") && Count(stop, "Mousehook_") == 0 &&
       Count(crash, "Mousehook_") == 0, "Mousehook_Shutdown solo en el hilo principal");

    // La memoria de los perfiles se suelta cuando ya no quedan hilos de entrada, nunca desde el
    // aviso de un fallo, que puede venir con el bucle principal vivo.
    ck(Count(run, "TitleProfile_Shutdown();") == 2 && run.rfind("TitleProfile_Shutdown();") > run.rfind("StopAll();") &&
       Count(stop, "TitleProfile_") == 0 && Count(crash, "TitleProfile_") == 0, "TitleProfile_Shutdown despues de StopAll");
    // Los bloques que pueden leer callbacks y hilos se devuelven al final, y nunca tras un fallo.
    ck(Count(run, "FreeKeptMemory();") == 2 && run.rfind("FreeKeptMemory();") > run.rfind("StopAll();") &&
       Count(stop, "FreeKeptMemory") == 0 && Count(crash, "FreeKeptMemory") == 0, "FreeKeptMemory despues de StopAll");
    ck(run.find("DevReport_Prepare()") < run.find("btDriver.Initialize()"), "la tabla de MatchDevice antes del driver");

    static const char* const kPairs[][3] = {   // lo que se inicia, lo que lo deshace, fase
        { "UsbdSec_EnsurePatch()", "UsbdSec_RestorePatch();", "SBP_KERNEL" },
        { "XInputCaps_EnsurePatch()", "XInputCaps_RestorePatch();", "SBP_KERNEL" },
        { "WifiThread_Configure(", "WifiThread_Shutdown();", "SBP_NETWORK" },
        { "UsbEnet_Initialize(", "UsbEnet_Shutdown();", "SBP_NETWORK" },
        { "AmpJack_Initialize(", "AmpJack_Shutdown();", "SBP_AMPJACK" },
        { "btDriver.Initialize()", "g_btDriverPtr->Shutdown();", "SBP_USB" },
        { "Xv_Initialize()", "Xv_Shutdown();", "SBP_PADS" },
        { "GuidePanel_Initialize()", "GuidePanel_Shutdown();", "SBP_GUIDE" },
        { "audioCapture.Initialize()", "g_audioCapturePtr->Shutdown();", "SBP_AUDIO" },
        { "AmpJack_StartHooksAndThreads()", "AmpJack_Shutdown();", "SBP_VOICE" }
    };
    for (int i = 0; i < 10; ++i) {
        const size_t start = run.find(kPairs[i][0]);
        ck(start != std::string::npos, std::string("se inicia ") + kPairs[i][0]);
        ck(stop.find(kPairs[i][1]) != std::string::npos, std::string("StopAll deshace ") + kPairs[i][0]);
        const size_t enter = run.rfind("SafeBoot_Enter(", start);
        ck(enter != std::string::npos && run.compare(enter + 15, strlen(kPairs[i][2]), kPairs[i][2]) == 0,
           std::string("la fase se anota antes de ") + kPairs[i][0]);
    }
    ck(stop.find("CloudExitFix_Unregister();") != std::string::npos, "StopAll quita el aviso de salida de juego");
    ck(stop.find("NicArbiter_Shutdown();") != std::string::npos, "StopAll quita los ganchos de red");
    // Los mandos y la captura paran antes de liberar AmpJack, y los parches van los ultimos.
    ck(stop.find("Xv_Shutdown") < stop.find("AmpJack_Shutdown") &&
       stop.find("g_audioCapturePtr->Shutdown") < stop.find("AmpJack_Shutdown") &&
       stop.find("AmpJack_Shutdown") < stop.find("UsbdSec_RestorePatch"), "orden de cierre");
    ck(crash.find("StopAll();") != std::string::npos && crash.find("SafeBoot_Crashed();") < crash.find("StopAll();"),
       "la excepcion se anota y luego se deshace todo");
    ck(Count(run, "StopAll();") == 2, "las otras dos salidas pasan por StopAll");
    // Tras haber tocado algo no hay return sin deshacer.
    const std::string after = run.substr(run.find("SafeBoot_Enter(SBP_KERNEL);"));
    ck(Count(after, "return;") == 1 && after.find("StopAll();\n        TitleProfile_Shutdown();\n        FreeKeptMemory();\n        return;") != std::string::npos,
       "ningun return sin deshacer");
    // El arranque minimo se decide antes de tocar el kernel o el USB.
    ck(run.find("bootWhy != SBW_NORMAL") < run.find("UsbdSec_EnsurePatch()"), "el minimo no llega a los parches");
    ck(run.find("SafeBoot_Begin();") < run.find("Kbm_Init("), "se cuenta antes de leer los demas archivos");
    // Unidad que aparece tarde en el arranque minimo: sin leer config.ini, el siguiente guardado
    // la dejaba con los ajustes de fabrica.
    const std::string least = run.substr(run.find("bootWhy != SBW_NORMAL"), run.find("SafeBoot_Enter(SBP_KERNEL);") - run.find("bootWhy != SBW_NORMAL"));
    const size_t late = least.find("ResolveAppsConfigDir(");
    ck(late != std::string::npos && least.find("UpdateGuard_Settings(g_appsDir);", late) < least.find("LoadAnyLinkConfig(g_appsDir, g_cfg);", late) &&
       least.find("LoadAnyLinkConfig(g_appsDir, g_cfg);", late) < least.find("SaveAnyLinkConfig(", late), "el minimo lee config.ini antes de guardar");
    // Apagar en los primeros segundos: el contador se deshace antes de dejar que corten la corriente.
    const std::string tick = Body(Read("src\\health.cpp"), "void Tick(unsigned long nowUl) {");
    ck(tick.find("SafeBoot_Undo();") != std::string::npos &&
       tick.find("SafeBoot_Undo();") < tick.find("InterlockedExchange(&g_orderlySaved, 1)"), "la marca de apagado va despues del contador");
    printf("test_boot_undo: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
