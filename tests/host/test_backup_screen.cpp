// SPDX-License-Identifier: GPL-3.0-or-later
// Pantalla de respaldo y restauracion (X6) con una tarea simulada: crear con y sin frase, frase
// distinta al repetir, cancelar, abrir, frase mala, avisos, preparar, reiniciar, quitar la que espera,
// cada error, que la frase no se quede en la pantalla y que nada se corte en los 7 idiomas a 1280x720 y
// 640x480. Con un segundo argumento guarda ahi las capturas.
#include "wizard_shot.h"
#include "backup_screen.h"
#include <vector>
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

class Sim : public BackupHost {
public:
    BackupReply next, reply; bool busy, refuse; unsigned pct; std::vector<std::string> log; std::string phrase; int asks, reboots, cancels, closes; unsigned items; ManagerText asked;
    Sim() { Reset(); }
    void Reset() { next = BackupReply(); next.drives.push_back("Hdd1:"); next.drives.push_back("Usb0:"); busy = refuse = false; pct = 0; log.clear(); phrase.clear(); asks = reboots = cancels = closes = 0; items = 0; asked = MT_COUNT; }
    bool Start(const BackupRequest& rq) {
        static const char* const kOp[] = { "scan", "create", "open", "unlock", "check", "prepare", "drop" };
        if (refuse) return false;
        log.push_back(std::string(kOp[rq.op]) + (rq.op == BKOP_CREATE || rq.op == BKOP_OPEN ? " " + rq.where : "")); phrase = rq.phrase; items = rq.items;
        reply = next; reply.op = rq.op; if (rq.op == BKOP_SCAN) reply.result = BJ_OK; return true;
    }
    void Cancel() { ++cancels; reply.result = BJ_CANCEL; busy = false; }
    bool Busy(unsigned& p) { p = pct; return busy; }
    const BackupReply& Reply() { return reply; }
    void Close() { ++closes; }
    void AskPhrase(ManagerText t) { ++asks; asked = t; }
    void Reboot() { ++reboots; }
    std::string Last() const { return log.empty() ? "" : log.back(); }
};
static Sim g_h; static BackupScreen g_s;
static PadKeys Key(char c) { PadKeys k; memset(&k, 0, sizeof(k)); switch (c) { case 'u': k.up = 1; break; case 'd': k.down = 1; break; case 'l': k.left = 1; break; case 'r': k.right = 1; break; case 'A': k.a = 1; break; case 'B': k.b = 1; break; case 'X': k.x = 1; break; case 'Y': k.y = 1; break; } return k; }
static bool Step(char c = 0) { const bool on = g_s.Update(g_h, Key(c)); return on; }
static void Keys(const char* s) { for (; *s; ++s) { Step(*s); Step(); } }
static void Open() { g_s.Leave(g_h); g_h.Reset(); g_s.Open(g_h); Step(); }

static void Shot(const char* name) {
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            Frame(name, MT_BK_TITLE, [](float x, float y, float w, float h) { g_s.Draw(g_r, kSkin, x, y, w, h); }, [](char c) { return g_s.Prompt(c); });
        }
    }
    MSetLang(ML_EN);
}
static BackupEntry Entry(const char* root, const char* leaf, bool a) { BackupEntry e; e.root = root; e.leaf = leaf; e.automatic = a; return e; }
static void Files() {
    g_h.next.list.push_back(Entry("Usb0:", "AnyLink360_20261226_141900.alb", false)); g_h.next.list.push_back(Entry("Hdd1:", "AnyLink360_auto_20261225_090500.alb", true));
    g_h.next.list.push_back(Entry("Usb0:", "mi-copia.alb", false)); for (int i = 0; i < 9; ++i) { char n[60]; sprintf(n, "AnyLink360_2026110%d_120000.alb", 9 - i); g_h.next.list.push_back(Entry("Hdd1:", n, false)); }
}
static BackupView View(bool sealed, bool unlocked) {
    BackupView v; v.info.version = "6.0.0"; v.info.date = "20261226_141900"; v.info.pads.push_back("2|DualSense Wireless Controller"); v.info.pads.push_back("2|Pro Controller"); v.info.pads.push_back("1|WH-1000XM4"); v.info.pads.push_back("3|K380"); v.info.pads.push_back("4|M720");
    v.sealed = sealed; v.unlocked = unlocked; v.items = sealed ? 31u : 15u; v.count[BKI_WIFI] = 3; v.count[BKI_PROFILES] = 12; v.count[BKI_MAPPINGS] = 4; v.count[BKI_PAIRING] = 5; return v;
}
static void ToFile(bool sealed) { Open(); Files(); Keys("B"); g_s.Open(g_h); Step(); Keys("dA"); CHECK(g_s.Step() == BS_LIST); g_h.next.view = View(sealed, false); Keys("A"); CHECK(g_s.Step() == BS_OPEN && g_h.Last() == "open Usb0:\\AnyLink\\settings_backup\\AnyLink360_20261226_141900.alb"); }
static const wchar_t kPhrase[] = L"cuatro palabras \x00F1 sueltas"; static const std::string kUtf8 = "cuatro palabras \xC3\xB1 sueltas";

static void TestCreate() {
    Open(); CHECK(g_s.Step() == BS_MENU && g_h.Last() == "scan"); Shot("menu");
    Keys("A"); CHECK(g_s.Step() == BS_NEW && !g_s.Secrets()); Shot("crear_sin_claves");
    Keys("rddA"); CHECK(g_h.Last() == "create Usb0:" && g_h.phrase.empty() && g_h.asks == 0 && g_s.Step() == BS_DONE);
    Keys("A"); CHECK(g_s.Step() == BS_MENU && g_h.Last() == "scan");
    g_h.next.leaf = "AnyLink360_20261226_141900.alb"; g_h.next.omitted = 3; Keys("AddA"); Shot("creado");
    // Con frase: se pide dos veces y tienen que ser iguales.
    Open(); g_h.next.leaf = "AnyLink360_20261226_141900.alb"; g_h.next.omitted = 3; Keys("AdA"); CHECK(g_s.Secrets()); Shot("crear_con_claves");
    Keys("dA"); CHECK(g_h.asks == 1 && g_h.asked == MT_BK_PHRASE && g_h.Last() == "scan");
    g_s.PhraseTyped(g_h, L"corta"); CHECK(g_h.asks == 1); Shot("frase_corta"); Keys("A"); CHECK(g_h.asks == 2);
    g_s.PhraseTyped(g_h, kPhrase); CHECK(g_h.asks == 3 && g_h.asked == MT_BK_PHRASE_AGAIN); g_s.PhraseTyped(g_h, L"otra frase distinta"); CHECK(g_s.Step() == BS_NEW && g_h.Last() == "scan"); Shot("frase_distinta");
    // Cancelar el segundo teclado: se empieza otra vez desde la primera.
    Keys("A"); g_s.PhraseTyped(g_h, kPhrase); Step(); Keys("A"); CHECK(g_h.asked == MT_BK_PHRASE); g_s.PhraseTyped(g_h, kPhrase); CHECK(g_h.asked == MT_BK_PHRASE_AGAIN);
    g_h.busy = true; g_h.pct = 42; g_s.PhraseTyped(g_h, kPhrase); CHECK(g_s.Step() == BS_WORK && g_h.Last() == "create Hdd1:" && g_h.phrase == kUtf8); Step(); Shot("trabajando");
    Step('B'); CHECK(g_h.cancels == 1); Step(); CHECK(g_s.Step() == BS_ERROR && g_s.Error() == BJ_CANCEL); Keys("A"); CHECK(g_s.Step() == BS_NEW);
    Keys("ddA"); g_s.PhraseTyped(g_h, kPhrase); g_s.PhraseTyped(g_h, kPhrase); Step(); CHECK(g_s.Step() == BS_DONE); Shot("creado_cifrado");
    // La tarea anterior aun no ha acabado: espera, y B lo deja sin empezar.
    Open(); Keys("Ad"); g_h.refuse = true; Keys("dA"); CHECK(g_s.Step() == BS_WORK && g_h.Last() == "scan"); g_h.refuse = false; Step(); Step(); CHECK(g_h.Last() == "create Hdd1:" && g_s.Step() == BS_DONE);
    Open(); Keys("Ad"); g_h.refuse = true; Keys("dA"); Step('B'); CHECK(g_s.Step() == BS_ERROR && g_h.Last() == "scan" && g_h.cancels == 0);
    // Sin unidades.
    Open(); g_h.next.drives.clear(); g_s.Open(g_h); Step(); Keys("AddA"); CHECK(g_s.Step() == BS_ERROR && g_s.Error() == BJ_NO_DRIVE); Keys("AB"); CHECK(g_s.Step() == BS_MENU && !Step('B'));
}

static void TestRestore() {
    Open(); Keys("dA"); CHECK(g_s.Step() == BS_LIST && g_s.Prompt('A') == MT_COUNT); Shot("lista_vacia"); Keys("A"); CHECK(g_s.Step() == BS_LIST);
    Files(); Keys("X"); CHECK(g_s.Step() == BS_LIST && g_s.Prompt('A') == MT_PROMPT_SELECT); Shot("lista"); for (int i = 0; i < 11; ++i) Step('d'); CHECK(g_s.Cursor() == 11); Shot("lista_final");
    ToFile(false); CHECK(g_s.Marked() == 15u); Shot("abierto"); Keys("AdAddd"); CHECK(g_s.Marked() == 12u); Keys("A"); CHECK(g_h.Last() == "check" && g_h.items == 12u && g_s.Step() == BS_CONFIRM); Shot("confirmar"); CHECK(g_h.log.size() && g_h.reboots == 0);
    Keys("A"); CHECK(g_h.Last() == "prepare" && g_h.items == 12u && g_s.Step() == BS_READY); Shot("listo"); Step('A'); CHECK(g_h.reboots == 1);
    Keys("X"); Step(); CHECK(g_h.log[g_h.log.size() - 2] == "drop" && g_s.Step() == BS_MENU);
    // Nada marcado.
    ToFile(false); Keys("AdAdAdAd"); CHECK(g_s.Marked() == 0u); Keys("A"); CHECK(g_s.Step() == BS_OPEN && g_h.Last().compare(0, 4, "open") == 0); Shot("nada_marcado");
    // Con parte cifrada: sin frase se restaura lo demas; la mala no abre nada y vuelve al archivo.
    ToFile(true); CHECK(g_s.Marked() == 15u); Shot("abierto_cifrado"); for (int i = 0; i < 4; ++i) Step('d'); Keys("A"); CHECK(g_h.asks == 1);
    g_h.next.result = BJ_PHRASE; g_s.PhraseTyped(g_h, kPhrase); Step(); CHECK(g_h.phrase == kUtf8 && g_s.Step() == BS_ERROR && g_s.Error() == BJ_PHRASE); Shot("frase_mala"); Keys("A"); CHECK(g_s.Step() == BS_OPEN && g_s.Marked() == 15u);
    g_h.next.result = BJ_OK; g_h.next.view = View(true, true); for (int i = 0; i < 4; ++i) Step('d'); Keys("A"); g_s.PhraseTyped(g_h, kPhrase); Step(); CHECK(g_s.Step() == BS_OPEN && g_s.Marked() == 31u); Shot("abierto_con_frase");
    g_h.next.outcome.warn = 63u; g_h.next.outcome.noKey = 2; for (int i = 0; i < 5; ++i) Step('d'); Keys("A"); CHECK(g_s.Step() == BS_WARN && g_h.phrase.empty()); Shot("avisos"); Keys("A"); CHECK(g_s.Step() == BS_CONFIRM); Shot("confirmar_con_frase"); Keys("B"); CHECK(g_s.Step() == BS_OPEN);
    // Restauracion esperando.
    Open(); g_h.next.pending = true; g_s.Open(g_h); Step(); Shot("menu_en_espera"); Step('A'); CHECK(g_h.reboots == 1); Keys("dA"); CHECK(g_h.log[g_h.log.size() - 2] == "drop"); g_s.Leave(g_h); CHECK(g_h.closes == 1);
    // Cada error tiene su texto.
    static const char* const kName[] = { "", "error_cancelado", "error_nada", "error_leer", "error_unidad", "error_sitio", "error_escribir", "error_azar", "error_grande", "error_frase", "error_danado", "error_nuevo", "error_otro", "error_ocupado" };
    for (int e = BJ_CANCEL; e <= BJ_BUSY; ++e) { Open(); g_h.next.result = static_cast<BackupJobResult>(e); Keys("AddA"); CHECK(g_s.Step() == BS_ERROR && g_s.Error() == e); Shot(kName[e]); Keys("B"); CHECK(g_s.Step() == BS_NEW); }
}

int main(int argc, char** argv) {
    if (argc > 2) { g_shots = argv[2]; g_shotAll = true; CreateDirectoryA(g_shots, NULL); }
    TestCreate(); TestRestore();
    g_r.Shutdown();
    return Finish("test_backup_screen");
}
