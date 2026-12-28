// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Bateria de los Flydigi por 04B4:2412 (#38). Formato documentado en
// PlepperGuy/space-penguin, docs/PROTOCOL.md (MIT); aqui solo los datos.
struct FlydigiInfo {
    static const unsigned int kPollMs = 60000u;
    static const unsigned int kRequestLen = 12u;    // 05 EC y ceros

    // Respuesta a la peticion; los informes de entrada empiezan por 04 FE.
    static bool IsReply(const unsigned char* d, unsigned int len) {
        return d && len >= 16u && d[0] == 0x04u && d[1] != 0xFEu && d[15] == 0xECu;
    }

    // De 98 (vacia) a 114 (llena). Un valor de otra escala no se ensena: 0xFF.
    static unsigned char Percent(unsigned char raw) {
        if (raw < 90u || raw > 126u) return 0xFFu;
        if (raw <= 98u) return 0u;
        if (raw >= 114u) return 100u;
        return static_cast<unsigned char>((raw - 98u) * 100u / 16u);
    }
};
