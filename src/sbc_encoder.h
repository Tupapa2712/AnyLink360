// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// Codificador Bluetooth SBC conforme a especificación A2DP (Apéndice B):
// - 48 kHz o 44.1 kHz
// - Estéreo (2 canales), 16 bloques, 8 subbandas, asignación Loudness
// - Sin asignaciones dinámicas ni dependencias externas (PowerPC Big-Endian seguro)
class SbcEncoder {
public:
    SbcEncoder();

    void Configure(int sampleRateHz, u8 bitpool, bool jointStereo);
    void Reset();

    u16  GetFrameBytes() const { return m_frameBytes; }
    u8   GetBitpool() const { return m_bitpool; }
    int  GetSampleRate() const { return m_sampleRate; }
    bool IsJointStereo() const { return m_jointStereo; }

    // Codifica 128 pares estéreo (256 shorts PCM 16-bit en orden nativo de CPU) en 1 trama SBC.
    // Devuelve el tamaño exacto en bytes de la trama generada (ej. 76 bytes para bitpool=32 Stereo).
    u16 EncodeFrameFromPcm16(const short* pcmStereo16, u8* outFrame, u16 outCap);

private:
    int   m_sampleRate;
    u8    m_bitpool;
    bool  m_jointStereo;
    u16   m_frameBytes;
    float m_x[2][160]; // Historial deslizante del banco polifásico (80 taps x 2 canales)
    int   m_xPos[2];
};
