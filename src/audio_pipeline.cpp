// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio_pipeline.h"

#include <string.h>

LowLatencyAudioPipeline::LowLatencyAudioPipeline()
    : m_readPos(0),
      m_writePos(0),
      m_audioVolume(80),
      m_audioMuted(false),
      m_micVolume(80),
      m_micEnabled(true),
      m_micMuted(false) {
    memset(m_ringBuffer, 0, sizeof(m_ringBuffer));
}

void LowLatencyAudioPipeline::Configure(u8 audioVol, bool audioMuted, u8 micVol, bool micEnabled, bool micMuted) {
    m_audioVolume = (audioVol > 100) ? 100 : audioVol;
    m_audioMuted = audioMuted;
    m_micVolume = (micVol > 100) ? 100 : micVol;
    m_micEnabled = micEnabled;
    m_micMuted = micMuted;
}

void LowLatencyAudioPipeline::Reset() {
    m_readPos = 0;
    m_writePos = 0;
}

u32 LowLatencyAudioPipeline::PushSystemAudioPcm(const short* samples, u32 sampleCount) {
    if (!samples || sampleCount == 0) {
        return 0;
    }

    u32 written = 0;
    const int scale = m_audioMuted ? 0 : static_cast<int>(m_audioVolume);

    for (u32 i = 0; i < sampleCount; ++i) {
        u32 nextWrite = (m_writePos + 2) % kAudioRingBufferBytes;
        if (nextWrite == m_readPos) {
            // Búfer lleno: descartamos el exceso para mantener latencia mínima
            break;
        }
        int scaled = (static_cast<int>(samples[i]) * scale) / 100;
        if (scaled > 32767) scaled = 32767;
        if (scaled < -32768) scaled = -32768;

        // Guardamos en Little-Endian para el codificador SBC / A2DP
        m_ringBuffer[m_writePos] = static_cast<u8>(scaled & 0xFF);
        m_ringBuffer[(m_writePos + 1) % kAudioRingBufferBytes] = static_cast<u8>((scaled >> 8) & 0xFF);
        m_writePos = nextWrite;
        ++written;
    }
    return written;
}

u32 LowLatencyAudioPipeline::PopEncodedFrame(u8* outBuffer, u32 maxBytes) {
    if (!outBuffer || maxBytes == 0) {
        return 0;
    }

    u32 copied = 0;
    while (copied < maxBytes && m_readPos != m_writePos) {
        outBuffer[copied++] = m_ringBuffer[m_readPos];
        m_readPos = (m_readPos + 1) % kAudioRingBufferBytes;
    }
    return copied;
}
