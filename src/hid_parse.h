// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Parser HID generico (descriptor de reportes + decodificacion de reportes).
// Sin dependencias de XDK ni de USBD: se puede probar y reutilizar para USB y
// Bluetooth. Todo el estado vive en estructuras estaticas (sin malloc).
// ---------------------------------------------------------------------------

enum HidKind {
    HID_KIND_NONE     = 0,
    HID_KIND_GAMEPAD  = 1,
    HID_KIND_KEYBOARD = 2,
    HID_KIND_MOUSE    = 3,
    HID_KIND_OTHER    = 4,
    HID_KIND_MULTI    = 5
};

enum HidFieldFlags {
    HID_FIELD_CONSTANT = 1 << 0,
    HID_FIELD_VARIABLE = 1 << 1,
    HID_FIELD_RELATIVE = 1 << 2,
    HID_FIELD_ARRAY    = 1 << 3
};

// Familias con layout de reporte fijo conocido. El parser generico sigue
// siendo el camino por defecto; estas familias solo sustituyen la
// decodificacion cuando el reporte coincide (fail-open al generico).
enum HidFamily {
    HID_FAMILY_GENERIC     = 0,
    HID_FAMILY_PS3         = 1,
    HID_FAMILY_PS4         = 2,
    HID_FAMILY_SWITCH_PRO  = 3,
    HID_FAMILY_GAMECUBE    = 4,
    HID_FAMILY_PS5         = 5,
    HID_FAMILY_XINPUT      = 6,
    HID_FAMILY_XBOX_GIP    = 7,
    HID_FAMILY_XBOX_BT     = 8,
    HID_FAMILY_XBOX_XID    = 9,
    HID_FAMILY_WII_REMOTE  = 10,
    HID_FAMILY_FLYDIGI     = 11,
    HID_FAMILY_STEAM       = 12,
    HID_FAMILY_COUNT       = 13
};

static const u16 HID_PAD_GUIDE_BIT = 0x0400u;
// Bit fisico crudo de Home/Guide en HidPadState.rawButtons (ver RAW_HOME).
static const u32 HID_RAW_HOME_BIT = 1u << 14;

// Marca, modelo y protocolo de traduccion. Cada mando se identifica por
// VID/PID y se enruta a la familia/protocolo que le corresponde; nunca se
// aplica la traduccion de una marca a otra.
enum HidBrand {
    HID_BRAND_UNKNOWN   = 0,
    HID_BRAND_SONY,
    HID_BRAND_MICROSOFT,
    HID_BRAND_NINTENDO,
    HID_BRAND_8BITDO,
    HID_BRAND_GAMESIR,
    HID_BRAND_IPEGA,
    HID_BRAND_HORI,
    HID_BRAND_POWERA,
    HID_BRAND_PDP,
    HID_BRAND_MADCATZ,
    HID_BRAND_BROOK,
    HID_BRAND_LOGITECH,
    HID_BRAND_VALVE,
    HID_BRAND_GENERIC
};

enum HidModel {
    HID_MODEL_UNKNOWN = 0,
    HID_MODEL_PS3_DS3,
    HID_MODEL_PS4_DS4,
    HID_MODEL_PS5_DUALSENSE,
    HID_MODEL_PS_CLASSIC,
    HID_MODEL_XBOX360_WIRED,
    HID_MODEL_XBOX360_WIRELESS,
    HID_MODEL_XBOX_CLASSIC,
    HID_MODEL_XBOX_ONE,
    HID_MODEL_XBOX_SERIES,
    HID_MODEL_SWITCH_PRO,
    HID_MODEL_JOYCON,
    HID_MODEL_GAMECUBE,
    HID_MODEL_WII_REMOTE,
    HID_MODEL_WII_CLASSIC,
    HID_MODEL_WIIU_PRO,
    HID_MODEL_PS2_ADAPTER,
    HID_MODEL_DIRECTINPUT,
    HID_MODEL_ANDROID,
    HID_MODEL_STEAM_CONTROLLER,
    HID_MODEL_GENERIC
};

enum HidProtocol {
    HID_PROTO_GENERIC = 0,
    HID_PROTO_PS3,
    HID_PROTO_PS4,
    HID_PROTO_PS5,
    HID_PROTO_SWITCH,
    HID_PROTO_DIRECTINPUT,
    HID_PROTO_ANDROID,
    HID_PROTO_XINPUT,
    HID_PROTO_GIP
};

struct HidProfile {
    u8 brand;
    u8 model;
    u8 protocol;
    u8 family;
    const char* brandName;
    const char* modelName;
    const char* protocolName;
};

static const int HID_MAX_FIELDS = 160;
static const int HID_MAX_REPORT_BYTES = 64;

struct HidField {
    u8   reportId;      // 0 si el descriptor no usa Report IDs
    u8   reportType;    // 0 = input, 1 = output, 2 = feature
    u16  bitOffset;     // bits desde el inicio del reporte (sin el byte de ID)
    u8   bitSize;
    u8   flags;         // HidFieldFlags
    u8   hasRange;      // 1 = campo tipo array (usageMin..usageMax)
    u16  usagePage;
    u16  usage;
    u16  usageMin;
    u16  usageMax;
    u8   count;         // numero de campos (reportCount) para arrays
    int  logicalMin;
    int  logicalMax;
};

struct HidDeviceInfo {
    u8   kind;              // HidKind
    u8   hasReportIds;
    u8   fieldCount;
    u8   family;            // HidFamily
    u8   brand;             // HidBrand
    u8   model;             // HidModel
    u8   protocol;          // HidProtocol
    u8   buttonCount;
    u8   hasSimTriggers;
    u8   hasConsumerNav;
    u16  vid;
    u16  pid;
    u16  inputMaxBits;      // tamano maximo de un reporte de entrada
    u16  outputMaxBits;
    u16  outputFirstBits;   // primer informe de salida del descriptor (0 = ninguno)
    u8   outputFirstId;     // su Report ID (0 = sin ID)
    u16  featureMaxBits;
    u16  appPage;           // coleccion de aplicacion (la de mando si hay varias)
    u16  appUsage;
    HidField fields[HID_MAX_FIELDS];
};

// Estado normalizado de mando (bits XInput + ejes).
struct HidPadState {
    u16  buttons;   // mascara XINPUT_GAMEPAD_*
    u32  rawButtons;// botones fisicos HID (bit0 = boton 1) sin remapear
    u8   leftTrigger;
    u8   rightTrigger;
    short leftX;
    short leftY;
    short rightX;
    short rightY;
    u8   hat;       // 0..7 (N, NE, E, SE, S, SW, W, NW), 0xFF = centrado
    u8   battery;   // 0..100, 0xFF = no reporta
    u8   valid;
    u8   consumer;  // teclas de la pagina Consumer: bit 0 Home, bit 1 Back
    u8   rawOrder;  // HidRawOrder
    u8   epoch;     // cambio de perfil con el que se hizo (title_profile.h)
};

// Que boton es cada bit de rawButtons cuando no sale de un descriptor.
enum HidRawOrder {
    HID_RAW_ORDER_OWN = 0,  // el de la familia (Hid_ButtonOutput)
    HID_RAW_ORDER_XINPUT,   // los mismos bits que XInput
    HID_RAW_ORDER_GIP       // bytes 4 y 5 del informe de Xbox One
};

// rawButtons incluyendo los bits virtuales de la cruceta (16..19), para que el
// remapeador pueda capturar Arriba/Abajo/Izquierda/Derecha.
u32 Hid_RawWithDpad(const HidPadState& pad);

// Estado de teclado (ultima tecla y modificadores).
struct HidKeyboardState {
    u16  modifiers;     // bit0 LCtrl, bit1 LShift, bit2 LAlt, bit3 LGui, bit4 RCtrl...
    u8   keys[6];       // teclas activas (usage page 0x07)
    u8   keyCount;
    u8   lastKey;
    u8   valid;
};

// Estado de raton.
struct HidMouseState {
    u16  buttons;
    short deltaX;
    short deltaY;
    short wheel;
    u8   valid;
};

// Ejes crudos (valor y rango logico del descriptor) para volantes y pedales.
enum HidAxisId {
    HID_AXIS_X = 0, HID_AXIS_Y, HID_AXIS_Z, HID_AXIS_RX, HID_AXIS_RY, HID_AXIS_RZ,
    HID_AXIS_SLIDER, HID_AXIS_DIAL, HID_AXIS_STEERING, HID_AXIS_ACCEL,
    HID_AXIS_BRAKE, HID_AXIS_CLUTCH, HID_AXIS_COUNT
};

struct HidAxes {
    u32 mask;   // bit i = eje HidAxisId visto alguna vez
    int value[HID_AXIS_COUNT];
    int lo[HID_AXIS_COUNT];
    int hi[HID_AXIS_COUNT];
};

// Actualiza en io los ejes que trae este reporte; los demas se conservan.
void Hid_ReadAxes(const HidDeviceInfo& info, const u8* report, u16 len, HidAxes& io);

// Devuelve true si el descriptor se pudo interpretar y contiene datos utiles.
bool Hid_ParseReportDescriptor(const u8* desc, u16 len, HidDeviceInfo& out);

// Decodifica un reporte de entrada. Devuelve true si actualizo el estado.
bool Hid_DecodeGamepad(const HidDeviceInfo& info, const u8* report, u16 len,
                       HidPadState& pad);
// Xiaomi Mi Gamepad Bluetooth: reporte 0x04 de 21 bytes. Se usa como
// decodificador best-effort para mandos Android que el descriptor no resuelve.
bool Hid_DecodeXiaomiBt(const u8* report, u16 len, HidPadState& pad);

// Un puerto del adaptador de GameCube: sus 9 bytes (estado, botones, ejes, gatillos).
bool Hid_DecodeGameCubePort(const u8* d, HidPadState& pad);
// Lo que da hoy en el mando de 360 el boton fisico raw (bit de rawButtons).
void Hid_ButtonOutput(const HidDeviceInfo& info, int raw, u16& buttons, u8& lt, u8& rt);

// Decodificadores de familia usados tambien por el camino BLE/HOGP.
bool DecodeXboxBt(const u8* data, u16 dataLen, HidPadState& pad);
bool DecodeXboxGip(const u8* report, u16 len, HidPadState& pad);
bool DecodeXboxXid(const u8* report, u16 len, HidPadState& pad);
bool DecodeWiiRemote(const u8* report, u16 len, HidPadState& pad);
// Flydigi Vader/Apex: reporte propietario de 32 bytes (USB) y reporte BLE de
// 15 bytes. El reporte BLE tambien se usa como respaldo para el modo Bluetooth.
bool DecodeFlydigiBle(const u8* report, u16 len, HidPadState& pad);
// Steam Controller: reporte vendor de 64 bytes (USB/dongle o reconstruido BLE).
bool DecodeSteamControllerReport(const u8* report, u16 len, HidPadState& pad);

// Steam Controller BLE (HOGP): reensambla segmentos de 18 bytes (report ID 0x03)
// y decodifica el estado BLE incremental (chunks opcionales por mascara).
struct SteamBleState {
    u8    expectedSeg;
    u8    buf[144];
    u8    buttons[3];
    u8    trigL;
    u8    trigR;
    short lx, ly, rx, ry;
};
bool SteamBle_HandleReport(SteamBleState& st, const u8* report, u16 len, HidPadState& pad);
// Codificacion del hat: 0 = DS4 oficial (0..7 + 8 neutral), 1 = clones (0 neutral, 1..8).
u8 Hid_HatBase(const HidDeviceInfo& info);
bool Hid_DecodeKeyboard(const HidDeviceInfo& info, const u8* report, u16 len,
                        HidKeyboardState& kb);
bool Hid_DecodeMouse(const HidDeviceInfo& info, const u8* report, u16 len,
                     HidMouseState& ms);

// Etiqueta legible del tipo de dispositivo.
const char* Hid_KindName(u8 kind);

// Perfil por VID/PID (marca/modelo/protocolo/familia) y nombres legibles.
bool Hid_LookupProfile(u16 vid, u16 pid, HidProfile& out);
// Lista blanca de mandos Xbox One/Series por USB (GIP, VID 0x045E).
// Permite habilitarlos sin abrir la puerta a Wi-Fi/Kinect/otros 0x045E.
bool Hid_IsKnownGipController(u16 vid, u16 pid);

// Receptores/mandos de terceros que se identifican como el mando Xbox 360 con
// cable (045E:028E / 02B8) pero enumeran la entrada como HID en lugar de la
// interfaz XInput nativa (FANTECH REVOLVER II WGP12, iPega PG-9218, etc.).
// Solo se usa para interfaces HID; el mando 360 real sigue siendo nativo.
bool Hid_IsXbox360HidPad(u16 vid, u16 pid);
u8 Hid_DetectFamily(u16 vid, u16 pid);

// Salida LED/rumble PS3 (SET_REPORT 0x01, 48 bytes).
bool Hid_UsesPs3OutputProtocol(u16 vid, u16 pid, u8 family);
// Los comandos de inicializacion/emparejamiento DS3 no corresponden a un
// receptor RF generico aunque se intente usar salida compatible PS3.
bool Hid_NeedsPs3UsbInitialization(u8 family);

const char* Hid_FamilyName(u8 family);
const char* Hid_BrandName(u8 brand);
const char* Hid_ModelName(u8 model);
const char* Hid_ProtocolName(u8 protocol);
// True si la familia necesita un handshake USB antes de emitir reportes
// completos (Switch Pro: feature 0x80 02/04 + subcomando 03 30).
bool Hid_FamilyNeedsUsbHandshake(u8 family);

// Nivel de bateria especifico de familias conocidas (DS4/DualSense/DS3/Switch).
// report apunta al reporte completo (incluido el byte de ID si lo hay).
// Devuelve 0..100 o 0xFF si no se puede determinar.
u8 Hid_ExtractKnownBattery(u16 vid, u16 pid, const HidDeviceInfo& info,
                           const u8* report, u16 len);
