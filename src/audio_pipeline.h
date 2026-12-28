// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// Búfer circular estático de baja latencia (sin asignaciones dinámicas en tiempo real)
// 48 kHz estéreo, 16-bit PCM: 16 KB (~85 ms máximo de margen, envío por tramas de ~10 ms).
static const u32 kAudioRingBufferBytes = 16384;

class LowLatencyAudioPipeline {
public:
    LowLatencyAudioPipeline();

    void Configure(u8 audioVol, bool audioMuted, u8 micVol, bool micEnabled, bool micMuted);

    // Escribe muestras PCM de 16 bits aplicando volumen/mute sin asignar memoria dinámica.
    u32 PushSystemAudioPcm(const short* samples, u32 sampleCount);

    // Extrae una trama lista para codificación SBC / A2DP.
    u32 PopEncodedFrame(u8* outBuffer, u32 maxBytes);

    void Reset();

private:
    u8 m_ringBuffer[kAudioRingBufferBytes];
    volatile u32 m_readPos;
    volatile u32 m_writePos;

    u8 m_audioVolume;
    bool m_audioMuted;
    u8 m_micVolume;
    bool m_micEnabled;
    bool m_micMuted;
};
