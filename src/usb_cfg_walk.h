// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Recorrido de un descriptor de configuracion USB. Sin dependencias del XDK.
struct UsbCfgWalk {
    // Interfaz siguiente a partir de off (0 la primera vez), o NULL. Nunca sale de len.
    static const unsigned char* Next(const unsigned char* cfg, unsigned int len, unsigned int& off) {
        while (cfg && off + 2u <= len) {
            const unsigned char* d = cfg + off;
            if (d[0] < 2u || off + d[0] > len) break;
            off += d[0];
            if (d[1] == 0x04u && d[0] >= 9u) return d;
        }
        off = len;
        return 0;
    }

    static bool Has(const unsigned char* cfg, unsigned int len, unsigned char cls,
                    unsigned char sub, unsigned char proto) {
        unsigned int off = 0u;
        for (const unsigned char* d = Next(cfg, len, off); d; d = Next(cfg, len, off)) {
            if (d[5] == cls && d[6] == sub && d[7] == proto) return true;
        }
        return false;
    }

    // Salida o microfono de audio USB que se puede volver a ofrecer sin tocar nada delicado:
    // ni almacenamiento ni Bluetooth en el mismo aparato.
    static bool IsColdAudio(const unsigned char* cfg, unsigned int len) {
        unsigned int off = 0u;
        bool streaming = false;
        for (const unsigned char* d = Next(cfg, len, off); d; d = Next(cfg, len, off)) {
            if (d[5] == 0x08u || d[5] == 0xE0u || d[5] == 0x09u) return false;
            if (d[5] == 0x01u && d[6] == 0x02u && d[3] == 0u) streaming = true;
        }
        return streaming;
    }
};
