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


