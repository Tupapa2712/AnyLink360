// SPDX-License-Identifier: GPL-3.0-or-later
#include "rtw_tables.h"
#include "rtw_phy.h"

static u32 le32At(const u8* p) {
    return p[0] | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24);
}

static u32 crc32(const u8* p, u32 n) {
    u32 table[16];
    for (u32 i = 0; i < 16; ++i) {
        u32 c = i;
        for (int k = 0; k < 4; ++k) c = (c & 1) ? (c >> 1) ^ 0xEDB88320U : c >> 1;
        table[i] = c;
    }
    u32 c = 0xFFFFFFFFU;
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ table[c & 15];
        c = (c >> 4) ^ table[c & 15];
    }
    return ~c;
}

void rtw_tables_unload(u8 chip_id) {
    u32 count;
    const struct rtw_table_ref* refs = rtw_table_refs(chip_id, &count);
    for (u32 i = 0; i < count; ++i) {
        refs[i].tbl->data = NULL;
        refs[i].tbl->size = 0;
    }
}

const char* rtw_tables_load(u8 chip_id, u8* file, u32 size) {
    u32 want;
    const struct rtw_table_ref* refs = rtw_table_refs(chip_id, &want);
    rtw_tables_unload(chip_id);

    if (!want) return "chip sin tablas";
    if (size < RTW_TBL_HEADER || memcmp(file, "ALRT", 4) != 0) return "no es un archivo de tablas";
    if (le32At(file + 4) != RTW_TBL_VERSION) return "version de tablas distinta";
    if (le32At(file + 8) != chip_id) return "las tablas son de otro chip";
    const u32 count = le32At(file + 12);
    if (le32At(file + 16) != size) return "tamano de tablas distinto";
    if (count > 64 || RTW_TBL_HEADER + count * RTW_TBL_ENTRY > size) return "indice de tablas danado";
    if (crc32(file + RTW_TBL_HEADER, size - RTW_TBL_HEADER) != le32At(file + 20)) return "CRC de tablas incorrecto";

    // Primero se valida todo y despues se toca: un archivo malo no deja nada a medias.
    for (u32 i = 0; i < count; ++i) {
        const u8* e = file + RTW_TBL_HEADER + i * RTW_TBL_ENTRY;
        const u32 kind = le32At(e + 20), rows = le32At(e + 24), off = le32At(e + 28);
        // Cero filas es valido: el RTL8822C trae asi la tabla del MAC.
        const u32 row = kind == RTW_TBL_U32 ? 4 : kind == RTW_TBL_PG ? 24 : kind == RTW_TBL_LMT ? 6 : 0;
        if (!row || (off & 3) || e[RTW_TBL_NAME - 1] || off < RTW_TBL_HEADER + count * RTW_TBL_ENTRY ||
            off > size || rows > (size - off) / row)
            return "indice de tablas danado";
    }
    for (u32 r = 0; r < want; ++r) {
        u32 i = 0;
        const u8* e = NULL;
        for (; i < count; ++i) {
            e = file + RTW_TBL_HEADER + i * RTW_TBL_ENTRY;
            if (strcmp(reinterpret_cast<const char*>(e), refs[r].name) == 0) break;
        }
        if (i == count || le32At(e + 20) != refs[r].kind) {
            rtw_tables_unload(chip_id);
            return "falta una tabla";
        }
        refs[r].tbl->data = file + le32At(e + 28);
        // las de u32 cuentan u32; las de potencia, filas
        refs[r].tbl->size = le32At(e + 24);
    }
#ifdef _XBOX
    for (u32 r = 0; r < want; ++r) {
        if (refs[r].kind == RTW_TBL_LMT) continue;
        u32* w = static_cast<u32*>(const_cast<void*>(refs[r].tbl->data));
        const u32 n = refs[r].tbl->size * (refs[r].kind == RTW_TBL_PG ? 6 : 1);
        for (u32 k = 0; k < n; ++k) w[k] = _byteswap_ulong(w[k]);
    }
#endif
    return NULL;
}
