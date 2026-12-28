// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Que driver usa cada adaptador (W8). Logica pura: wifi_store guarda el estado y
// lo escribe en wifi.ini; los transportes USB preguntan y cuentan lo que pasa.
//
//  - Candidatos: los de wifi_device_db. Un desconocido, los de su fabricante; el
//    driver lee el identificador del chip y no escribe nada si no es el suyo.
//  - Orden: el elegido a mano, solo ese; si no, el mejor recordado y despues los
//    demas en el orden de la tabla.
//  - Un driver que falla (firmware, sin redes o sin conexion) no se vuelve a probar
//    hasta reiniciar la consola. Uno que ya funciono si puede recuperarse.
//  - Por no ver redes o no conectar solo se cambia si queda otro sin probar.

#include "wifi_bytes.h"
#include "wifi_device_db.h"
#include "wifi_ini.h"

static const u8 WIFI_SEL_EMPTY_SCANS = 3u;      // busquedas seguidas sin una sola red
static const u8 WIFI_SEL_FAILED_JOINS = 4u;     // conexiones fallidas que no son por la clave

enum WifiSelFail { WIFI_SEL_START = 0, WIFI_SEL_NO_NETWORKS, WIFI_SEL_NO_LINK };

struct WifiSelBoot {                            // desde que arranco la consola
    struct Entry { u16 vid, pid; u8 failed; } e[8];     // failed: bit por WifiDriverId
    int count;
};

struct WifiSelector {
    u16  vid, pid;
    u8   order[WIFI_MAX_CANDIDATES];
    int  count;
    bool manual;
    u8   current;           // WifiDriverId; WIFI_DRV_NONE: ninguno
    bool worked;            // el actual llego a conectar
    u8   emptyScans, failedJoins;
};

// ini puede ser NULL (adaptador sin recuerdo). false: ningun driver para el.
bool WifiSel_Begin(WifiSelector* s, u16 vid, u16 pid, const WifiIniAdapter* ini);
// Pasa al siguiente sin fallo en este arranque; WIFI_DRV_NONE si no queda.
u8   WifiSel_Next(WifiSelector* s, const WifiSelBoot* boot);
bool WifiSel_HasOther(const WifiSelector* s, const WifiSelBoot* boot);
void WifiSel_Fail(WifiSelector* s, WifiSelBoot* boot);          // el actual no sirve
bool WifiSel_Failed(const WifiSelBoot* boot, u16 vid, u16 pid, u8 driver);
u8   WifiSel_Mask(u16 vid, u16 pid);                            // candidatos, bit por WifiDriverId

// Lo que ve el enlace. true: hay que probar otro driver (cause, el motivo).
bool WifiSel_NoteScan(WifiSelector* s, const WifiSelBoot* boot, int networks);
bool WifiSel_NoteJoin(WifiSelector* s, const WifiSelBoot* boot, bool ok, bool wrongKey);

// Medida de una conexion completa (con DHCP; dhcpMs 0: sin el). Actualiza la
// entrada si es la primera, del mismo driver o mejor. true: ha cambiado algo que
// merece guardarse. La eleccion manual no cambia de driver.
bool WifiSel_Remember(WifiIniAdapter* a, u8 driver, u32 connectMs, u32 dhcpMs, s8 rssi);
u32  WifiSel_Score(u32 connectMs, u32 dhcpMs, s8 rssi);         // menor es mejor
