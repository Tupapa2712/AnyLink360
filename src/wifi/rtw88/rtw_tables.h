// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Tablas de MAC, banda base y radio de cada chip. No caben en la imagen, asi que
// viajan en firmware\wifi\rtw88XXX_tables.bin (scripts/gen_rtw_tables.py) y se
// leen solo cuando hay un adaptador Realtek y el Wi-Fi esta encendido.
//
// Archivo, todo en little-endian:
//   0   "ALRT"
//   4   version de formato (RTW_TBL_VERSION)
//   8   chip (enum rtw_chip_type)
//   12  numero de tablas
//   16  tamano total del archivo
//   20  CRC-32 (IEEE) de todo lo que sigue a la cabecera
//   24  desplazamiento del aviso de licencia (texto)
//   28  tamano del aviso
//   32  entradas de 32 bytes: nombre[20], clase, filas, desplazamiento
//   ... datos

#include "rtw_main.h"

enum { RTW_TBL_VERSION = 1, RTW_TBL_HEADER = 32, RTW_TBL_ENTRY = 32, RTW_TBL_NAME = 20 };

enum rtw_table_kind {
    RTW_TBL_U32 = 1,   // filas de un u32
    RTW_TBL_PG = 2,    // filas de seis u32 (rtw_phy_pg_cfg_pair)
    RTW_TBL_LMT = 3    // filas de seis bytes (rtw_txpwr_lmt_cfg_pair)
};

struct rtw_table_ref {
    const char* name;
    u32 kind;
    struct rtw_table* tbl;
};
const struct rtw_table_ref* rtw_table_refs(u8 chip_id, u32* count);

// Comprueba el archivo, pasa los u32 al orden de la consola en el mismo bufer y
// enlaza las tablas del chip. El bufer debe seguir vivo hasta rtw_tables_unload().
// Devuelve NULL si todo va bien o el motivo.
const char* rtw_tables_load(u8 chip_id, u8* file, u32 size);
void rtw_tables_unload(u8 chip_id);
