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
    HID_FAMILY_COUNT       = 11
};

static const u16 HID_PAD_GUIDE_BIT = 0x0400u;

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
    u16  featureMaxBits;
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

// Devuelve true si el descriptor se pudo interpretar y contiene datos utiles.
bool Hid_ParseReportDescriptor(const u8* desc, u16 len, HidDeviceInfo& out);

// Decodifica un reporte de entrada. Devuelve true si actualizo el estado.
bool Hid_DecodeGamepad(const HidDeviceInfo& info, const u8* report, u16 len,
                       HidPadState& pad);

// Decodificadores de familia usados tambien por el camino BLE/HOGP.
bool DecodeXboxBt(const u8* data, u16 dataLen, HidPadState& pad);
bool DecodeXboxGip(const u8* report, u16 len, HidPadState& pad);
bool DecodeXboxXid(const u8* report, u16 len, HidPadState& pad);
bool DecodeWiiRemote(const u8* report, u16 len, HidPadState& pad);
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
u8 Hid_DetectFamily(u16 vid, u16 pid);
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
