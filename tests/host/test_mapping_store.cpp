// SPDX-License-Identifier: GPL-3.0-or-later
// Guardado de mapeos desde el Manager: secciones, alcances, archivos danados y cortes.
#include <windows.h>
#include "x12a_test.h"
#include "pad_cfg.h"
#include "src/pad_modes.h"
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
static const char* const kDir = "build\\host_msvc\\test_mapping_store_dir";
static char g_out[8192];
static int Rep(const char* t, u32 title, const char* body, int cap = sizeof(g_out)) { return PadCfg_ReplaceSection(t, static_cast<int>(strlen(t)), title, body, g_out, cap); }
static bool Is(const char* want) { if (strcmp(g_out, want) == 0) return true; printf("sale:\n%s<<\n", g_out); return false; }

static void TestSections() {
    CHECK(Rep("", 0, "a = button 1\n") > 0 && Is("[global]\na = button 1\n"));
    CHECK(Rep("", 0x4D5307E6u, "a = button 1\n") > 0 && Is("[title:4D5307E6]\na = button 1\n"));
    const char* t = "# mi nota\na = button 1\n# otra\n[title:00000001]\nb = button 2\n[global]\nx = button 3\n[nueva]\ncosa = 1\n[title:4d5307e6]\ny = button 4\n";
    CHECK(Rep(t, 0, "a = button 9\n") > 0 && Is("# mi nota\n[global]\na = button 9\n# otra\n[title:00000001]\nb = button 2\n[nueva]\ncosa = 1\n[title:4d5307e6]\ny = button 4\n"));
    CHECK(Rep(t, 0x4D5307E6u, "y = button 9\n") > 0 && strstr(g_out, "[title:4D5307E6]\ny = button 9\n") && !strstr(g_out, "button 4") && strstr(g_out, "a = button 1") && strstr(g_out, "x = button 3"));
    CHECK(Rep(t, 1, "") > 0 && !strstr(g_out, "00000001") && !strstr(g_out, "button 2") && strstr(g_out, "[nueva]\ncosa = 1\n"));
    CHECK(Rep(t, 7, "") > 0 && strcmp(g_out, t) == 0);          // quitar lo que no hay no cambia nada
    CHECK(PadCfg_HasSection(t, static_cast<int>(strlen(t)), 0) && PadCfg_HasSection(t, static_cast<int>(strlen(t)), 0x4D5307E6u) && !PadCfg_HasSection(t, static_cast<int>(strlen(t)), 9));
    // Con comentario detras es la misma seccion: se sustituye, no se duplica.
    const char* c = "[global] ; nota\na = button 1\n[title:4D5307E6]\t# Halo\ny = button 4\n";
    CHECK(PadCfg_HasSection(c, static_cast<int>(strlen(c)), 0x4D5307E6u) && Rep(c, 0, "a = button 9\n") > 0 && !strstr(g_out, "button 1\n"));
    CHECK(Rep(c, 0x4D5307E6u, "y = button 9\n") > 0 && !strstr(g_out, "button 4") && strstr(g_out, "a = button 1"));
    CHECK(!PadCfg_HasSection("[title:00000001]\na = button 1\n", 32, 0));
    // La misma seccion dos veces: queda una. Finales de linea de Windows y ultima linea sin fin.
    CHECK(Rep("[title:00000001]\r\na = button 1\r\n[global]\r\nb = button 1\r\n[title:00000001]\r\nx = button 1", 1, "y = button 2\n") > 0 && Is("[title:00000001]\ny = button 2\n[global]\r\nb = button 1\r\n"));
    CHECK(PadCfg_HasContent("# n\n\n a = button 1", 18) && !PadCfg_HasContent("# n\n\n;x\n[global]\n", 17) && !PadCfg_HasContent("", 0));
    CHECK(Rep(t, 0, "a = button 9\n", 40) == -1 && Rep(t, 0, "a", 0) == -1);
    // Basura: nunca se sale del buffer.
    static char junk[600]; u32 seed = 5;
    for (int i = 0; i < 4000; ++i) {
        const int n = i % 599; for (int k = 0; k < n; ++k) { seed = seed * 1664525u + 1013904223u; junk[k] = "[]title:global0123\n\r#=; a\xF1"[(seed >> 9) % 27]; }
        junk[n] = 0; const int cap = 1 + static_cast<int>(seed % 700u); g_out[cap] = 0x5A;
        const int k = PadCfg_ReplaceSection(junk, n, i % 3, "a = button 1\n", g_out, cap); CHECK(k < cap && g_out[cap] == 0x5A && (k < 0 || g_out[k] == 0));
        PadMap m; PadMap_Parse(junk, n, 0, false, m); CHECK(m.count <= PADMAP_MAX_RULES);
    }
}
static void TestBody() {
    PadMap m, n; char src[24];
    const char* t = "complete = 1\na = button 0, hat 0 8\nb = none\nhotkey = button 8 + button 9\nlefttrigger = axis 3 fullinv\nleftanalogup = axis 1 -1\nwhammy = axis 2 full\ncymbalblue = button 2 + button 11\ndeadzone.left = 9\ncurve.right = 2\ninvert.lefty = 1\n";
    CHECK(PadMap_Parse(t, static_cast<u32>(strlen(t)), 0, false, m) == 0 && PadCfg_Body(m, false, g_out, sizeof(g_out)) > 0);
    CHECK(PadMap_Parse(g_out, static_cast<u32>(strlen(g_out)), 0, false, n) == 0 && n.count == m.count && memcmp(n.deadzone, m.deadzone, 6) == 0);
    CHECK(strcmp(g_out, t) == 0);
    for (int s = 0; s < 256; ++s) {     // todo origen valido se escribe y se vuelve a leer igual
        const u8 b = static_cast<u8>(s); if (b == 0 || (b > 32 && b < PSRC_HAT) || (b >= PSRC_HAT + 4 && b < PSRC_AXIS) || b >= PSRC_AXIS + HID_AXIS_COUNT * 4) continue;
        char line[64]; PadCfg_Source(b, src, sizeof(src)); sprintf(line, "a = %s\n", src); CHECK(PadMap_Parse(line, static_cast<u32>(strlen(line)), 0, false, n) == 0 && n.rule[0].src[0] == b);
    }
    CHECK(PadCfg_Body(m, false, g_out, 30) == -1);
}

// Archivos de verdad, a traves de la IPC del plugin.
static HidDeviceInfo g_info; static u8 g_pl[24]; static AnyLinkPadMapInfo g_io;
static const u8 kDesc[] = { 0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x08,0x05,0x09,0x19,0x01,0x29,0x08,0x81,0x02,0x05,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x75,0x08,0x95,0x02,0x81,0x02,0xC0 };
static u16 Press(u8 b) { const u8 d[3] = { b, 128, 128 }; HidPadState st; memset(&st, 0, sizeof(st)); Hid_DecodeGamepad(g_info, d, 3, st); PadMap_Apply(2, 0, 0x55, g_info, d, 3, st); return st.buttons; }
static bool Ipc(u32 op) { g_io.magic = ANYLINK_PADMAP_REQUEST_MAGIC; g_io.structSize = sizeof(g_io); return PadMap_Ipc(op, 0, g_pl, &g_io) != 0; }
static bool Write(const char* t, int scope) { strcpy(g_io.text, t); g_io.textLen = static_cast<unsigned>(strlen(t)); g_io.value = scope; const bool ok = Ipc(ANYLINK_PADMAP_WRITE); char n[24]; PadMap_Tick(n); return ok; }
static void Path(char* p, const char* n) { sprintf(p, "%s\\mappings\\%s", kDir, n); }
static bool Have(const char* n) { char p[260]; Path(p, n); return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
static void Restart() { PadMap_Init(kDir); char n[24]; PadMap_Tick(n); }
static void TestFiles() {
    const u16 was = Press(1); char p[260], q[260]; char n[24]; PadMap_Tick(n);
    CHECK(Write("[global]\ncomplete = 1\na = button 7\n", 1) && Press(128) == 0x1000 && Have("1234_5678.cfg"));
    // El mas concreto gana; borrar solo ese devuelve el otro.
    CHECK(Write("[global]\ncomplete = 1\nb = button 7\n", 3) && Have("1234_5678_bt_0055.cfg") && (Press(128) & 0x2000));
    CHECK(Ipc(ANYLINK_PADMAP_READ) && g_io.value == 3 && strstr(g_io.text, "b = button 7"));
    CHECK(Write("", 3) && !Have("1234_5678_bt_0055.cfg") && Press(128) == 0x1000);
    // Corte a media escritura: queda un .tmp a medias y el archivo bueno sigue valiendo.
    Path(p, "1234_5678.tmp"); FILE* f = fopen(p, "wb"); fputs("[global]\ncomplete = 1\na = but", f); fclose(f); Restart(); CHECK(Press(128) == 0x1000);
    CHECK(Write("[global]\ncomplete = 1\nx = button 7\n", 1) && Press(128) == 0x4000 && !Have("1234_5678.tmp") && !Have("1234_5678.bak"));
    // Corte entre guardar la copia y poner el nuevo.
    Path(p, "1234_5678.cfg"); Path(q, "1234_5678.bak"); MoveFileA(p, q); Restart(); CHECK(Press(128) == 0x4000);
    CHECK(Write("[global]\ncomplete = 1\ny = button 7\n", 1) && Press(128) == 0x8000 && !Have("1234_5678.bak"));
    // No se puede escribir: el de antes no se pierde.
    Path(p, "1234_5678.tmp"); CreateDirectoryA(p, NULL); CHECK(!Write("[global]\ncomplete = 1\na = button 7\n", 1) && Press(128) == 0x8000 && Have("1234_5678.cfg")); RemoveDirectoryA(p);
    // Danado: lineas sueltas que no se entienden se saltan; basura entera equivale a no tener archivo.
    Path(p, "1234_5678.cfg"); f = fopen(p, "wb"); fputs("[global]\ncomplete = 1\na = button 7\nb = bot\xF3n 3\n\x01\x02\x03\n", f); fclose(f); Restart(); CHECK(Press(128) == 0x1000);
    f = fopen(p, "wb"); for (int i = 0; i < 3000; ++i) fputc((i * 131 + 7) & 255, f); fclose(f); Restart(); CHECK(Press(1) == was);
    CHECK(!Write("a = patata\n", 1) && Ipc(ANYLINK_PADMAP_RESET) && !Have("1234_5678.cfg")); PadMap_Tick(n); CHECK(Press(1) == was);
}
int main() {
    CreateDirectoryA("build\\host_msvc", NULL); CreateDirectoryA(kDir, NULL);
    CHECK(Hid_ParseReportDescriptor(kDesc, sizeof(kDesc), g_info)); g_info.vid = 0x1234; g_info.pid = 0x5678; memset(g_pl, 0xFF, sizeof(g_pl)); g_pl[8] = 0;
    PadModes_Init(kDir); PadMap_Init(kDir); PadMap_Reset();
    TestSections(); TestBody(); TestFiles();
    PadMap_Reset(); char p[260]; Path(p, "seen.txt"); remove(p); sprintf(p, "%s\\mappings", kDir); RemoveDirectoryA(p); RemoveDirectoryA(kDir);
    return Finish("test_mapping_store");
}
