// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Cargador de firmware del AIC8800D80 por USB (Wi-Fi W2). Logica pura, sin
// USBD: la usan el modulo de consola (aic_usb_boot.cpp) y las pruebas host. El
// driver Wi-Fi (W5) debe usar este mismo cargador y estos mismos mensajes.
//
// Procedencia: escrito para AnyLink a partir del protocolo que se observa en
// aic_load_fw de https://github.com/radxa-pkg/aic8800 (AICSemi, empaquetado por
// Radxa). Los numeros de mensaje, direcciones y valores son los de esa
// referencia; el codigo no se ha copiado. Licencia sin aclarar, ver
// docs/LICENCIAS_v6.md. Solo se compila con ANYLINK_WIFI_AIC=1.
// Resumen del protocolo: docs/wifi/AIC8800_BT.md.
#if ANYLINK_WIFI_AIC

#include "../../bt_chipset_db.h"

// Archivos del chip: los instala AnyLink o los copia el usuario. Todos en la misma carpeta.
#define AIC_FW_TABLE   "fw_patch_table_8800d80_u02.bin"
#define AIC_FW_ADID    "fw_adid_8800d80_u02.bin"
#define AIC_FW_PATCH   "fw_patch_8800d80_u02.bin"
#define AIC_FW_EXT_FMT "fw_patch_8800d80_u02_ext%u.bin"
#define AIC_FW_MAIN    "fmacfw_8800d80_u02.bin"
#define AIC_FW_MAIN_H  "fmacfw_8800d80_h_u02.bin"   // chips "H"
// MCU de revision 1: juego propio (SDK V3). El principal de arriba no le cabe en la RAM.
#define AIC_FW_TABLE_MCU1 "fw_patch_table_8800d80_u02_mcu1.bin"
#define AIC_FW_PATCH_MCU1 "fw_patch_8800d80_u02_mcu1.bin"
#define AIC_FW_MAIN_MCU1  "fmacfw_8800d80_u02_mcu1.bin"

static const u32 AIC_MAIN_ADDR       = 0x00120000u;
static const u32 AIC_BLOCK_BYTES     = 1024u;
static const u32 AIC_MAX_PARAMS      = 8u + AIC_BLOCK_BYTES;
static const u32 AIC_TX_OVERHEAD     = 16u;
static const u32 AIC_MAX_TX          = AIC_TX_OVERHEAD + AIC_MAX_PARAMS;
static const u32 AIC_RX_BYTES        = 2048u;
static const u32 AIC_TABLE_MAX       = 4096u;
static const u32 AIC_MAX_MAIN_BYTES  = 0x000C0000u;
static const u32 AIC_MAX_PART_BYTES  = 0x00020000u;
static const int AIC_MAX_ENTRIES     = 16;
static const int AIC_MAX_EXT         = 4;

enum AicMessageId {
    AIC_MSG_MEM_READ      = 0x0400,
    AIC_MSG_MEM_READ_CFM  = 0x0401,
    AIC_MSG_MEM_WRITE     = 0x0402,
    AIC_MSG_MEM_WRITE_CFM = 0x0403,
    AIC_MSG_BLOCK_WRITE     = 0x040B,
    AIC_MSG_BLOCK_WRITE_CFM = 0x040C,
    AIC_MSG_START_APP     = 0x040D
};

enum AicResult {
    AIC_OK = 0,
    AIC_ERR_MISSING,    // falta un archivo; al chip solo se le ha leido el modelo
    AIC_ERR_BAD_FILE,   // archivo ilegible o con formato incorrecto; igual que arriba
    AIC_ERR_CHIP,       // variante del chip que esta version no sabe arrancar
    AIC_ERR_USB,        // fallo de transferencia o respuesta que no llega
    AIC_ERR_ABORTED     // dispositivo retirado o AnyLink cerrandose
};

struct AicIo {
    void* user;
    bool (*send)(void* user, const u8* data, u32 len);
    int  (*recv)(void* user, u8* data, u32 cap);    // bytes leidos; <= 0 si falla
    void (*delayMs)(void* user, u32 ms);
    bool (*aborted)(void* user);
};

// Un solo archivo abierto a la vez.
struct AicFiles {
    void* user;
    bool (*open)(void* user, const char* name, u32* size);
    u32  (*read)(void* user, u32 offset, u8* dst, u32 len);
    void (*close)(void* user);
};

struct AicTableEntry {
    u32 type;
    u32 pairs;
    u32 offset;     // dentro de la tabla
};

struct AicPatchTable {
    AicTableEntry entries[AIC_MAX_ENTRIES];
    int entryCount;
    u32 adidAddr;
    u32 patchAddr;
    int extCount;
    u32 extId[AIC_MAX_EXT];
    u32 extAddr[AIC_MAX_EXT];
};

struct AicLoader {
    AicIo    io;
    AicFiles files;
    AicPatchTable table;
    u32  tableLen;
    u32  chipWord;          // registro 0x40500000 entero
    u32  fwVersion;
    u32  bytesSent;
    u32  blockStatus;       // primer estado distinto de 0 en una confirmacion de bloque
    bool touched;           // ya se ha escrito algo en la memoria del chip
    char file[48];          // archivo en curso o culpable
    char error[96];
    u8   tableData[AIC_TABLE_MAX];
    u8   tx[AIC_MAX_TX];
    u8   rx[AIC_RX_BYTES];
};

inline u8   Aic_ChipRevision(u32 chipWord) { return static_cast<u8>(chipWord >> 16); }
inline bool Aic_IsChipH(u32 chipWord) { return (Aic_ChipRevision(chipWord) & 0xC0u) == 0xC0u; }
inline bool Aic_IsMcu1(u32 chipWord) { return (chipWord & 0x02000000u) == 0u; }
static const u32 AIC_CHIP_UNKNOWN = 0x02000000u;    // sin leer: se supone el juego normal
const char* Aic_TableFileFor(u32 chipWord);
const char* Aic_PatchFileFor(u32 chipWord);
const char* Aic_MainFileFor(u32 chipWord);

// Trama hacia el chip. Devuelve los bytes a transmitir o 0.
u32  Aic_BuildMessage(u8* out, u32 cap, u16 id, const u8* params, u32 paramLen);
// Lo mismo para otra tarea del firmware (el driver Wi-Fi).
u32  Aic_BuildTaskMessage(u8* out, u32 cap, u8 task, u16 id, const u8* params, u32 paramLen);
// Busca la confirmacion `id` en lo recibido (puede traer varias seguidas).
bool Aic_FindReply(const u8* rx, u32 len, u16 id, const u8** params, u32* paramLen);
// Tabla de parches. *why recibe el motivo si no sirve.
bool Aic_ParseTable(const u8* data, u32 len, AicPatchTable* out, const char** why);

void Aic_Init(AicLoader* l, const AicIo& io, const AicFiles& files);
bool Aic_ReadWord(AicLoader* l, u32 addr, u32* value);
bool Aic_WriteWord(AicLoader* l, u32 addr, u32 value);

// Secuencia completa: lee el modelo, comprueba TODOS los archivos antes de
// escribir nada, los carga y arranca el firmware. Con AIC_OK el dispositivo se
// va del bus y vuelve con otro VID:PID. Espera por cada respuesta: solo desde
// un hilo propio.
AicResult Aic_Load(AicLoader* l);

// Intentos por arranque. Uno empezado cuenta como fallido hasta que termina
// bien; las cargas correctas muy seguidas (el dongle vuelve a la ROM) tambien
// se acaban.
static const int AIC_MAX_FAILED_LOADS = 3;
static const int AIC_MAX_QUICK_LOADS  = 3;
static const u32 AIC_QUICK_WINDOW_MS  = 60000u;
struct AicBudget {
    int failed;
    int quick;
    u32 lastOkMs;
};
bool Aic_BudgetTake(AicBudget* b, u32 nowMs);
void Aic_BudgetRefund(AicBudget* b);    // no se llego a escribir en el chip
void Aic_BudgetSuccess(AicBudget* b, u32 nowMs);

#endif // ANYLINK_WIFI_AIC
