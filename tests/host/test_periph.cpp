// SPDX-License-Identifier: GPL-3.0-or-later
// Fase 6: clasificador, ejes, calibracion, perfiles, periph.ini e IPC 84.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/hid_parse.h"
#include "../../src/periph.h"
#include "../../src/periph_profile.h"
#include "../../src/usb_filter.h"
#include "../../src/pad_map.h"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// ---- descriptores sinteticos ----
struct Desc {
    u8 d[256];
    int n;
    Desc() : n(0) {}
    void B(int a) { d[n++] = static_cast<u8>(a); }
    void I(int a, int b) { B(a); B(b); }
    void Open(int usage) { I(0x05, 0x01); I(0x09, usage); I(0xA1, 0x01); }
    void Buttons(int count) {
        I(0x15, 0); I(0x25, 1); I(0x75, 1); I(0x95, count); I(0x05, 0x09);
        I(0x19, 1); I(0x29, count); I(0x81, 0x02);
        const int pad = (8 - count % 8) % 8;
        if (pad) { I(0x75, 1); I(0x95, pad); I(0x81, 0x01); }
    }
    void Hat() {
        I(0x05, 0x01); I(0x09, 0x39); I(0x15, 0); I(0x25, 7); I(0x75, 4); I(0x95, 1); I(0x81, 0x42);
        I(0x75, 4); I(0x95, 1); I(0x81, 0x01);
    }
    void Axes(int page, const int* usages, int count) {
        I(0x05, page); I(0x15, 0); B(0x26); B(0xFF); B(0x00);
        for (int i = 0; i < count; ++i) I(0x09, usages[i]);
        I(0x75, 8); I(0x95, count); I(0x81, 0x02);
    }
    void Close() { B(0xC0); }
};

static HidDeviceInfo Parse(const Desc& d, u16 vid, u16 pid) {
    HidDeviceInfo info;
    memset(&info, 0, sizeof(info));
    info.vid = vid;
    info.pid = pid;
    Hid_ParseReportDescriptor(d.d, static_cast<u16>(d.n), info);
    return info;
}

static const int kXYZRz[4] = { 0x30, 0x31, 0x32, 0x35 };

// Forma del descriptor de los instrumentos PS3: 13 botones, hat, X/Y/Z/Rz.
static Desc Ps3Instrument() {
    Desc d;
    d.Open(0x05); d.Buttons(13); d.Hat(); d.Axes(0x01, kXYZRz, 4); d.Close();
    return d;
}
static Desc NormalPad() {
    Desc d;
    d.Open(0x05); d.Buttons(12); d.Hat(); d.Axes(0x01, kXYZRz, 4); d.Close();
    return d;
}
static Desc AndroidPad() {   // Brake/Accelerator como gatillos
    Desc d;
    d.Open(0x05); d.Buttons(15); d.Hat(); d.Axes(0x01, kXYZRz, 4);
    const int sim[2] = { 0xC4, 0xC5 };
    d.Axes(0x02, sim, 2); d.Close();
    return d;
}
static Desc SimWheel() {     // Steering + pedales de simulacion
    Desc d;
    d.Open(0x04); d.Buttons(8);
    const int sim[4] = { 0xC8, 0xC4, 0xC5, 0xC6 };
    d.Axes(0x02, sim, 4); d.Close();
    return d;
}
static Desc ThreeAxisStick() {
    Desc d;
    d.Open(0x04); d.Buttons(8);
    const int a[3] = { 0x30, 0x32, 0x35 };
    d.Axes(0x01, a, 3); d.Close();
    return d;
}
static Desc Pedals() {
    Desc d;
    d.Open(0x04);
    const int sim[3] = { 0xC4, 0xC5, 0xC6 };
    d.Axes(0x02, sim, 3); d.Close();
    return d;
}

static HidPadState Decode(const HidDeviceInfo& info, const u8* rep, u16 len) {
    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    Hid_DecodeGamepad(info, rep, len, pad);
    pad.rawButtons = Hid_RawWithDpad(pad);
    return pad;
}

static void TestClassifier() {
    CHECK(HidClass_Detect(Parse(Ps3Instrument(), 0x12BA, 0x0100)) == HID_CLASS_GUITAR);
    CHECK(HidClass_Detect(Parse(Ps3Instrument(), 0x12BA, 0x0200)) == HID_CLASS_GUITAR);
    CHECK(HidClass_Detect(Parse(Ps3Instrument(), 0x12BA, 0x0210)) == HID_CLASS_DRUMS);
    CHECK(HidClass_Detect(Parse(Ps3Instrument(), 0x12BA, 0x0120)) == HID_CLASS_DRUMS);
    // Guitarra generica sin VID:PID conocido: gamepad (se cambia en el Manager).
    CHECK(HidClass_Detect(Parse(Ps3Instrument(), 0x1234, 0x0001)) == HID_CLASS_GAMEPAD);
    // Otros 12BA (turntable, desconocidos): gamepad.
    CHECK(HidClass_Detect(Parse(Ps3Instrument(), 0x12BA, 0x0140)) == HID_CLASS_GAMEPAD);
    CHECK(HidClass_Detect(Parse(Ps3Instrument(), 0x12BA, 0x074B)) == HID_CLASS_GAMEPAD);

    const HidDeviceInfo wheel = Parse(SimWheel(), 0x1234, 0x0002);
    CHECK(wheel.kind == HID_KIND_GAMEPAD && wheel.appUsage == 0x04);
    CHECK(HidClass_Detect(wheel) == HID_CLASS_WHEEL);
    CHECK(HidClass_Detect(Parse(ThreeAxisStick(), 0x046D, 0xC294)) == HID_CLASS_WHEEL);
    CHECK(HidClass_Detect(Parse(ThreeAxisStick(), 0x1234, 0x0003)) == HID_CLASS_GAMEPAD);
    const HidDeviceInfo pedals = Parse(Pedals(), 0x1234, 0x0004);
    CHECK(pedals.kind == HID_KIND_GAMEPAD);
    CHECK(HidClass_Detect(pedals) == HID_CLASS_PEDALS);
    CHECK(HidClass_Detect(Parse(NormalPad(), 0x1234, 0x0005)) == HID_CLASS_GAMEPAD);
    CHECK(HidClass_Detect(Parse(AndroidPad(), 0x2563, 0x0404)) == HID_CLASS_GAMEPAD);

    // Todos los VID:PID que ya tienen perfil en hid_parse.cpp siguen de gamepad,
    // con cualquiera de los descriptores (incluidos volante y pedales cuando la
    // familia o la marca mandan).
    static const u16 kPads[][2] = {
        {0x054C,0x0268},{0x054C,0x05C4},{0x054C,0x05C5},{0x054C,0x09CC},{0x054C,0x0BA0},{0x054C,0x0CE6},
        {0x054C,0x0DF2},{0x054C,0x0CDA},{0x054C,0x1234},{0x28DE,0x1102},{0x28DE,0x1142},{0x057E,0x2009},
        {0x057E,0x2006},{0x057E,0x2007},{0x057E,0x0337},{0x057E,0x0330},{0x057E,0x0306},{0x057E,0x1234},
        {0x045E,0x028E},{0x045E,0x02AA},{0x045E,0x02B8},{0x045E,0x0202},{0x045E,0x0285},{0x045E,0x0289},
        {0x045E,0x02D1},{0x045E,0x02EA},{0x045E,0x0B00},{0x045E,0x0B12},{0x045E,0x0B13},{0x045E,0x0B22},
        {0x0810,0x0001},{0x0925,0x8866},{0x0925,0x8888},{0x0E8F,0x0003},{0x2563,0x0575},{0x2563,0x0404},
        {0x2DC8,0x3106},{0x3537,0x100B},{0x3537,0x1000},{0x1949,0x0402},{0x0F0D,0x00C1},{0x20D6,0x576D},
        {0x20D6,0xA711},{0x0E6F,0x0180},{0x0738,0x8180},{0x046D,0xC216},{0x046D,0xC218},{0x046D,0xC219},
        {0x2E8A,0x0001},{0x0C12,0x0EF8},{0x04B4,0x2412},{0x37D7,0x2501},{0xD7D7,0x0041},{0x20BC,0x5134},
        {0x11C1,0x9101},{0x2F24,0x0001},{0x0079,0x0006}
    };
    int wrong = 0;
    for (int i = 0; i < static_cast<int>(sizeof(kPads) / sizeof(kPads[0])); ++i) {
        if (HidClass_Detect(Parse(NormalPad(), kPads[i][0], kPads[i][1])) != HID_CLASS_GAMEPAD) ++wrong;
        if (HidClass_Detect(Parse(AndroidPad(), kPads[i][0], kPads[i][1])) != HID_CLASS_GAMEPAD) ++wrong;
        if (HidClass_Detect(Parse(Ps3Instrument(), kPads[i][0], kPads[i][1])) != HID_CLASS_GAMEPAD) ++wrong;
    }
    CHECK(wrong == 0);
    CHECK(HidClass_Detect(Parse(SimWheel(), 0x054C, 0x0001)) == HID_CLASS_GAMEPAD);
    Desc other;   // Steering dentro de una coleccion que no es de mando
    other.I(0x05, 0x0C); other.I(0x09, 0x01); other.I(0xA1, 0x01); other.Buttons(8);
    const int steer[1] = { 0xC8 };
    other.Axes(0x02, steer, 1); other.Close();
    CHECK(HidClass_Detect(Parse(other, 0x1234, 0x0002)) == HID_CLASS_GAMEPAD);
    HidDeviceInfo xi = Parse(SimWheel(), 0x1234, 0x0002);
    xi.family = HID_FAMILY_XINPUT;
    CHECK(HidClass_Detect(xi) == HID_CLASS_GAMEPAD);
    // La interfaz XInput nativa de un VID de volante sigue sin reclamarse.
    CHECK(!UsbFilter_ShouldClaim(0x046D, 0xC261, 0x00, 0xFF, 0x5D, 0x01, 0, true, false, false, true));

    CHECK(HidClass_XinputSubtype(HID_CLASS_GAMEPAD, false) == 0x01);
    CHECK(HidClass_XinputSubtype(HID_CLASS_PEDALS, false) == 0x01);
    CHECK(HidClass_XinputSubtype(HID_CLASS_WHEEL, false) == 0x02);
    CHECK(HidClass_XinputSubtype(HID_CLASS_GUITAR, false) == 0x06);
    CHECK(HidClass_XinputSubtype(HID_CLASS_DRUMS, false) == 0x08);
    CHECK(HidClass_XinputSubtype(HID_CLASS_WHEEL, true) == 0x06);
    CHECK(HidClass_XinputSubtype(HID_CLASS_GAMEPAD, true) == 0x06);
}

static void TestMapping() {
    Periph_Init("");
    // Reporte PS3: botones(2), hat(1), X, Y, Z, Rz. Stick izquierdo a la izquierda.
    u8 rep[7] = { 0x02 | 0x10, 0x00, 0x00, 0x00, 0x80, 0xFF, 0x80 };

    HidDeviceInfo pad = Parse(NormalPad(), 0x1234, 0x0005);
    HidPadState a = Decode(pad, rep, sizeof(rep));
    HidPadState b = a;
    Periph_Apply(1, 0, pad, rep, sizeof(rep), b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
    CHECK(Periph_GetClass(1, 0) == HID_CLASS_GAMEPAD);

    HidDeviceInfo gtr = Parse(Ps3Instrument(), 0x12BA, 0x0200);
    HidPadState g = Decode(gtr, rep, sizeof(rep));
    CHECK(g.leftX < -30000);
    Periph_Apply(1, 1, gtr, rep, sizeof(rep), g);
    CHECK(g.leftX == 0 && g.leftY == 0);
    CHECK((g.buttons & 0x1000) && (g.buttons & 0x0100));   // verde = A, naranja = LB
    CHECK(g.buttons & 0x0001);                             // rasgueo arriba
    CHECK(g.rightX > 30000);                               // whammy
    CHECK(Periph_GetClass(1, 1) == HID_CLASS_GUITAR);

    // Volante con Simulation Controls sin calibrar.
    HidDeviceInfo whl = Parse(SimWheel(), 0x1234, 0x0002);
    u8 w[5] = { 0x00, 0xFF, 0xFF, 0x00, 0xFF };
    HidPadState s = Decode(whl, w, sizeof(w));
    Periph_Apply(2, 0, whl, w, sizeof(w), s);
    CHECK(s.leftX == 32767 && s.rightTrigger == 255 && s.leftTrigger == 0);
    CHECK(s.leftY == 0 && s.rightX == 0 && s.rightY == 0);  // embrague: ninguno
    w[1] = 0x00; w[2] = 0x00; w[3] = 0xFF;
    s = Decode(whl, w, sizeof(w));
    Periph_Apply(2, 0, whl, w, sizeof(w), s);
    CHECK(s.leftX == -32767 && s.rightTrigger == 0 && s.leftTrigger == 255);
    w[1] = 0x80;
    s = Decode(whl, w, sizeof(w));
    Periph_Apply(2, 0, whl, w, sizeof(w), s);
    CHECK(s.leftX == 0);

    HidDeviceInfo ped = Parse(Pedals(), 0x1234, 0x0004);
    u8 p[3] = { 0xFF, 0x80, 0x00 };
    HidPadState q = Decode(ped, p, sizeof(p));
    Periph_Apply(1, 2, ped, p, sizeof(p), q);
    CHECK(q.rightTrigger == 255 && q.leftTrigger > 120 && q.leftTrigger < 135 && q.buttons == 0);
    CHECK(q.leftX == 0 && q.leftY == 0);

    CHECK(Periph_GetClass(0, 0) == HID_CLASS_GAMEPAD);
    CHECK(Periph_GetClass(3, 0) == HID_CLASS_GAMEPAD);
    CHECK(Periph_GetClass(1, 99) == HID_CLASS_GAMEPAD);
}

static void TestBounds() {
    const Desc all[4] = { Ps3Instrument(), SimWheel(), Pedals(), AndroidPad() };
    for (int k = 0; k < 4; ++k) {
        const HidDeviceInfo info = Parse(all[k], 0x1234, 0x0002);
        for (int len = 0; len <= 16; ++len) {
            // Bloque del tamano exacto del reporte.
            u8* rep = static_cast<u8*>(malloc(len ? len : 1));
            memset(rep, 0xFF, len ? len : 1);
            HidAxes ax;
            memset(&ax, 0, sizeof(ax));
            Hid_ReadAxes(info, rep, static_cast<u16>(len), ax);
            if (len == 0) CHECK(ax.mask == 0);
            HidPadState pad = Decode(info, rep, static_cast<u16>(len));
            Periph_Apply(1, 3, info, rep, static_cast<u16>(len), pad);
            free(rep);
        }
        // Descriptor cortado en cualquier punto.
        for (int n = 0; n <= all[k].n; ++n) {
            Desc cut = all[k];
            cut.n = n;
            const HidDeviceInfo i2 = Parse(cut, 0x1234, 0x0002);
            CHECK(HidClass_Detect(i2) < HID_CLASS_COUNT);
        }
    }
    // Reporte mas corto que el descriptor: solo los ejes que caben.
    const HidDeviceInfo whl = Parse(SimWheel(), 0x1234, 0x0002);
    const u8 two[2] = { 0x00, 0x40 };
    HidAxes ax;
    memset(&ax, 0, sizeof(ax));
    Hid_ReadAxes(whl, two, 2, ax);
    CHECK(ax.mask == (1u << HID_AXIS_STEERING) && ax.value[HID_AXIS_STEERING] == 0x40);
    Hid_ReadAxes(whl, NULL, 8, ax);
    CHECK(ax.mask == (1u << HID_AXIS_STEERING));
}

static void TestCalibration() {
    int lo[HID_AXIS_COUNT], hi[HID_AXIS_COUNT], raw[HID_AXIS_COUNT];
    for (int i = 0; i < HID_AXIS_COUNT; ++i) { lo[i] = 0; hi[i] = 255; raw[i] = 128; }
    raw[HID_AXIS_Z] = 255;   // pedal invertido
    const unsigned mask = (1u << HID_AXIS_X) | (1u << HID_AXIS_Z);
    PeriphCapture c;
    AnyLinkPeriphAxis axis;
    memset(&axis, 0, sizeof(axis));

    PeriphCapture_Begin(c, mask, raw, lo, hi);
    CHECK(!PeriphCapture_Finish(c, true, axis));
    CHECK(!PeriphCapture_Finish(c, false, axis));
    raw[HID_AXIS_X] = 20;  PeriphCapture_Sample(c, mask, raw);
    CHECK(!PeriphCapture_Finish(c, true, axis));           // solo un lado
    raw[HID_AXIS_X] = 240; PeriphCapture_Sample(c, mask, raw);
    CHECK(PeriphCapture_Finish(c, true, axis));
    CHECK(axis.src == HID_AXIS_X + 1 && axis.minV == 20 && axis.center == 128 && axis.maxV == 240);

    raw[HID_AXIS_X] = 128;
    PeriphCapture_Begin(c, mask, raw, lo, hi);
    raw[HID_AXIS_Z] = 10; PeriphCapture_Sample(c, mask, raw);
    CHECK(PeriphCapture_Finish(c, false, axis));
    CHECK(axis.src == HID_AXIS_Z + 1 && axis.minV == 255 && axis.maxV == 10);

    CHECK(Periph_ScalePedal(255, 255, 10, 0) == 0);
    CHECK(Periph_ScalePedal(10, 255, 10, 0) == 255);
    CHECK(Periph_ScalePedal(240, 255, 10, 10) == 0);       // zona muerta
    CHECK(Periph_ScalePedal(0, 255, 10, 0) == 255);
    CHECK(Periph_ScaleSteer(128, 20, 128, 240, 0, 100) == 0);
    CHECK(Periph_ScaleSteer(240, 20, 128, 240, 0, 100) == 32767);
    CHECK(Periph_ScaleSteer(20, 20, 128, 240, 0, 100) == -32767);
    CHECK(Periph_ScaleSteer(134, 20, 128, 240, 10, 100) == 0);
    CHECK(Periph_ScaleSteer(184, 20, 128, 240, 0, 200) == 32767);
    CHECK(Periph_ScaleSteer(100, 200, 128, 20, 0, 100) == 0);   // calibracion imposible

    // Volante calibrado con ejes genericos, embrague y marchas.
    AnyLinkPeriphProfile p;
    Periph_ProfileDefaults(p);
    p.axis[ANYLINK_PERIPH_STEER].src = HID_AXIS_X + 1;
    p.axis[ANYLINK_PERIPH_STEER].maxV = 255; p.axis[ANYLINK_PERIPH_STEER].center = 128;
    p.axis[ANYLINK_PERIPH_ACCEL].src = HID_AXIS_Z + 1;
    p.axis[ANYLINK_PERIPH_ACCEL].minV = 255;
    p.axis[ANYLINK_PERIPH_CLUTCH].src = HID_AXIS_RZ + 1;
    p.axis[ANYLINK_PERIPH_CLUTCH].maxV = 255;
    p.gearUp = 13; p.gearDown = 14;
    HidAxes ax;
    memset(&ax, 0, sizeof(ax));
    ax.mask = (1u << HID_AXIS_X) | (1u << HID_AXIS_Z) | (1u << HID_AXIS_RZ);
    ax.value[HID_AXIS_X] = 255; ax.value[HID_AXIS_Z] = 0; ax.value[HID_AXIS_RZ] = 255;
    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    pad.leftY = 100; pad.rightX = 200; pad.rightY = 300;
    pad.rawButtons = 1u << 12;
    pad.buttons = HID_PAD_GUIDE_BIT;
    Periph_ApplyToPad(HID_CLASS_WHEEL, &p, ax, pad);
    CHECK(pad.leftX == 32767 && pad.rightTrigger == 255);
    CHECK(pad.leftY == 0 && pad.rightX == 0 && pad.rightY == 0);
    CHECK(pad.buttons == 0x0200);
    p.clutchOut = 3;
    Periph_ApplyToPad(HID_CLASS_WHEEL, &p, ax, pad);
    CHECK(pad.rightY == 32767);
    HidPadState before = pad;
    Periph_ApplyToPad(HID_CLASS_GAMEPAD, &p, ax, pad);
    CHECK(memcmp(&before, &pad, sizeof(pad)) == 0);
    Periph_ApplyToPad(HID_CLASS_DRUMS, &p, ax, pad);
    CHECK(memcmp(&before, &pad, sizeof(pad)) == 0);
}

static AnyLinkPeriphProfile Prof(u16 vid, u16 pid, u32 title, int cls, int dz) {
    AnyLinkPeriphProfile p;
    Periph_ProfileDefaults(p);
    p.vid = vid; p.pid = pid; p.titleId = title;
    p.cls = static_cast<unsigned char>(cls);
    p.deadzone = static_cast<unsigned char>(dz);
    return p;
}

static void WriteFile(const char* dir, const char* name, const char* text) {
    char path[300];
    _snprintf(path, sizeof(path) - 1, "%s\\%s", dir, name);
    FILE* f = fopen(path, "w");
    if (f) { fputs(text, f); fclose(f); }
}

static bool Query(u32 index, u32 title, u32 alive, AnyLinkPeriphInfo& io) {
    memset(&io, 0, sizeof(io));
    io.magic = ANYLINK_PERIPH_REQUEST_MAGIC;
    io.structSize = sizeof(io);
    io.profile.titleId = title;
    return Periph_Ipc(ANYLINK_PERIPH_QUERY, index, alive, &io) != 0u;
}

static u32 Change(u32 op, const AnyLinkPeriphProfile& p) {
    AnyLinkPeriphInfo io;
    memset(&io, 0, sizeof(io));
    io.magic = ANYLINK_PERIPH_REQUEST_MAGIC;
    io.structSize = sizeof(io);
    io.profile = p;
    return Periph_Ipc(op, 0, 0, &io);
}

static void TestStoreAndIpc(const char* dir) {
    // Tamanos fijos del IPC 84 (mismos en plugin y Manager).
    CHECK(sizeof(AnyLinkPeriphAxis) == 16);
    CHECK(sizeof(AnyLinkPeriphProfile) == 80);
    CHECK(sizeof(AnyLinkPeriphInfo) == 268);
    CHECK(HID_AXIS_COUNT == ANYLINK_PERIPH_AXES);

    AnyLinkPeriphProfile p = Prof(0x046D, 0xC294, 0x4D530910u, 4, 7), q;
    p.axis[0].src = 1; p.axis[0].minV = -5; p.axis[0].center = 100; p.axis[0].maxV = 900;
    char line[512];
    Periph_FormatLine(p, line, sizeof(line));
    CHECK(Periph_ParseLine(line, q) && memcmp(&p, &q, sizeof(p)) == 0);
    CHECK(!Periph_ParseLine("", q));
    CHECK(!Periph_ParseLine("p=046D,C294,0,4", q));
    CHECK(!Periph_ParseLine("garbage=1", q));
    CHECK(!Periph_ParseLine("p=1FFFF,0,0,0,0,0,100,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0", q));
    // Valores fuera de rango: quedan en el valor seguro.
    CHECK(Periph_ParseLine("p=046D,C294,0,99,9,200,9999,77,77,50,0,0,1,1,5,5,5,0,0,0,0,0,0,0,0", q));
    CHECK(q.cls == 0 && q.clutchOut == 0 && q.deadzone == 50 && q.sensitivity == 100);
    CHECK(q.gearUp == 0 && q.gearDown == 0 && q.axis[0].src == 0 && q.axis[1].src == 0);

    AnyLinkPeriphProfile tab[PERIPH_MAX_PROFILES];
    int n = 0;
    for (int i = 0; i < PERIPH_MAX_PROFILES; ++i) CHECK(Periph_Upsert(tab, n, Prof(1, 1, i + 1, 0, 0)));
    CHECK(!Periph_Upsert(tab, n, Prof(2, 2, 0, 0, 0)));
    CHECK(Periph_Upsert(tab, n, Prof(1, 1, 1, 0, 9)) && n == PERIPH_MAX_PROFILES && tab[0].deadzone == 9);

    // Archivo danado: se conservan las lineas buenas.
    char path[300];
    _snprintf(path, sizeof(path) - 1, "%s\\periph.bak", dir); remove(path);
    char ini[900], l1[400], l2[400];
    Periph_FormatLine(Prof(0x1234, 0x0005, 0, 4, 3), l1, sizeof(l1));
    Periph_FormatLine(Prof(0x1234, 0x0005, 0xAAAA0001u, 2, 1), l2, sizeof(l2));
    _snprintf(ini, sizeof(ini) - 1, "\x01\x02 basura\np=12,\n%s%s", l1, l2);
    WriteFile(dir, "periph.ini", ini);
    Periph_Init(dir);

    const HidDeviceInfo pad = Parse(NormalPad(), 0x1234, 0x0005);
    Periph_Attach(1, 0, pad);
    CHECK(Periph_GetClass(1, 0) == HID_CLASS_WHEEL);       // tipo forzado por el perfil
    Periph_SetTitle(0xAAAA0001u);
    CHECK(Periph_GetClass(1, 0) == HID_CLASS_GUITAR);      // el del juego gana
    Periph_SetTitle(0x12345678u);
    CHECK(Periph_GetClass(1, 0) == HID_CLASS_WHEEL);

    AnyLinkPeriphInfo io;
    CHECK(Query(0, 0, 1u, io) && io.count == 1 && io.vid == 0x1234 && io.hasProfile == 1 &&
          io.profile.deadzone == 3 && io.effectiveClass == HID_CLASS_WHEEL && io.detectedClass == 0);
    CHECK(Query(0, 0, 0u, io) && io.count == 0);           // desconectado
    CHECK(Query(5, 0, 1u, io) && io.count == 1 && io.vid == 0);
    memset(&io, 0, sizeof(io));
    CHECK(Periph_Ipc(ANYLINK_PERIPH_QUERY, 0, 1u, &io) == 0);        // sin magic
    io.magic = ANYLINK_PERIPH_REQUEST_MAGIC;
    io.structSize = sizeof(io) - 4;
    CHECK(Periph_Ipc(ANYLINK_PERIPH_QUERY, 0, 1u, &io) == 0);        // bufer corto
    CHECK(Periph_Ipc(ANYLINK_PERIPH_QUERY, 0, 1u, NULL) == 0);
    CHECK(Change(9u, p) == 0);

    // Volver al comportamiento anterior: clase "mando" en un instrumento.
    const HidDeviceInfo gtr = Parse(Ps3Instrument(), 0x12BA, 0x0100);
    Periph_Attach(2, 1, gtr);
    CHECK(Periph_GetClass(2, 1) == HID_CLASS_GUITAR);
    CHECK(Change(ANYLINK_PERIPH_SET, Prof(0x12BA, 0x0100, 0, 1, 0)) == 1);
    CHECK(Periph_GetClass(2, 1) == HID_CLASS_GAMEPAD);
    u8 rep[7] = { 0, 0, 0x0F, 0x00, 0x80, 0x80, 0x80 };
    HidPadState a = Decode(gtr, rep, sizeof(rep)), b = a;
    Periph_Apply(2, 1, gtr, rep, sizeof(rep), b);
    CHECK(memcmp(&a, &b, sizeof(a)) == 0 && a.leftX < -30000);

    // Guardar conserva lo anterior y deja .bak.
    CHECK(Periph_ConsumeDirty() && !Periph_ConsumeDirty());
    CHECK(Periph_Save());
    Periph_Init(dir);
    CHECK(Query(0, 0, 1u, io) && io.profile.deadzone == 3);
    CHECK(Query(1, 0, 1u | (1u << 9), io) && io.count == 2 && io.vid == 0x12BA && io.hasProfile == 1);
    CHECK(Query(0, 0xAAAA0001u, 1u, io) && io.hasProfile == 1 && io.profile.cls == 2);
    CHECK(Change(ANYLINK_PERIPH_DELETE, Prof(0x12BA, 0x0100, 0, 0, 0)) == 1);
    CHECK(Change(ANYLINK_PERIPH_DELETE, Prof(0x12BA, 0x0100, 0, 0, 0)) == 0);
    CHECK(Periph_Save());

    // Sin periph.ini se usa la copia anterior.
    _snprintf(path, sizeof(path) - 1, "%s\\periph.ini", dir);
    remove(path);
    Periph_Init(dir);
    CHECK(Query(0, 0, 1u, io) && io.hasProfile == 1);

    Periph_Reset();
    CHECK(Query(0, 0, 1u, io) && io.hasProfile == 0 && io.effectiveClass == HID_CLASS_GAMEPAD);
}

// Adaptador de Wii de raphnet con un descriptor sintetico: 16 botones y 6 ejes.
static void TestRaphnet() {
    Desc d;
    const int six[6] = { 0x30, 0x31, 0x32, 0x33, 0x34, 0x35 };
    d.Open(0x04); d.Axes(0x01, six, 6); d.Buttons(16); d.Close();
    const HidDeviceInfo info = Parse(d, 0x289B, 0x002B);
    CHECK(info.kind == HID_KIND_GAMEPAD && HidClass_Detect(info) == HID_CLASS_GAMEPAD);
    CHECK(UsbFilter_ShouldClaim(0x289B, 0x002B, 0x00, 0x03, 0, 0, 0, false, false, false, true));
    CHECK(!UsbFilter_ShouldClaim(0x289B, 0x002B, 0x00, 0x03, 0, 0, 1, false, false, false, true));     // configuracion
    // Sus adaptadores de N64 y GameCube, el rele y el raton siguen como antes.
    static const u16 kOther[] = { 0x0001, 0x0004, 0x000C, 0x0017, 0x0011, 0x0013, 0x0015, 0x0016, 0x0100, 0x0500 };
    for (int i = 0; i < 10; ++i) {
        CHECK(!UsbFilter_IsRaphnetWii(0x289B, kOther[i]) && !UsbFilter_IsKnownGamepadVid(0x289B));
        CHECK(!UsbFilter_ShouldClaim(0x289B, kOther[i], 0x00, 0x03, 0, 0, 0, false, false, false, true));
    }
    // Mapeo de la base que viene en el paquete, y clase guitarra puesta a mano.
    u8 mask = 0;
    CHECK(PadBase_Eligible(info, mask));
    PadMap m;
    CHECK(PadBase_Find("pads.db", 0x289B, 0x002B, 16, false, mask, m) == PADBASE_OK && !PadMap_IsEmpty(m));
    AnyLinkPeriphProfile p;
    Periph_ProfileDefaults(p);
    p.cls = HID_CLASS_GUITAR + 1;
    const u8 cls = Periph_EffectiveClass(HidClass_Detect(info), &p);
    CHECK(cls == HID_CLASS_GUITAR && HidClass_XinputSubtype(cls, false) == 0x06);
}

int main(int argc, char** argv) {
    TestClassifier();
    TestRaphnet();
    TestMapping();
    TestBounds();
    TestCalibration();
    TestStoreAndIpc(argc > 1 ? argv[1] : ".");
    printf("periph: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
