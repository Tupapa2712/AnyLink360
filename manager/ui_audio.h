#pragma once

#include <xtl.h>
#include <xaudio2.h>

// Sonidos cortos de interfaz. Si existen WAVs en
// Hdd:\Apps\AnyLink 360 Manager\Sounds\ (move.wav/click.wav/back.wav) se usan;
// si no, se sintetizan en RAM. Formato aceptado: PCM 16-bit, 48 kHz, mono/stereo.
class UiAudio {
public:
    UiAudio();
    ~UiAudio();

    bool Initialize();
    void Shutdown();

    void PlayMove();
    void PlayClick();
    void PlayBack();

private:
    void PlayBuffer(const short* data, unsigned int samples);

    IXAudio2*               m_engine;
    IXAudio2MasteringVoice* m_master;
    IXAudio2SourceVoice*    m_voice;
    short                   m_move[2400];
    short                   m_click[4800];
    short                   m_back[4800];
    unsigned int            m_moveSamples;
    unsigned int            m_clickSamples;
    unsigned int            m_backSamples;
};

bool UiAudio_LoadWavMono48k(const char* path, short* dst, unsigned int maxSamples, unsigned int& outSamples);
