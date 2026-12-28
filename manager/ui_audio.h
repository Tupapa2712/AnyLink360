// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <xtl.h>
#include <xaudio2.h>
#include "ui_sound.h"

// Sonidos de la interfaz, por XAudio2. Los de fabrica van dentro del .xex (ui_sounds_data.h) y
// los WAV del usuario en Apps\AnyLink 360 Manager\Sounds\ mandan sobre ellos, uno a uno (los
// nombres, en UiSound_File). Formato: PCM de 16 bits, 48 kHz, mono o estereo, 1 s como mucho.
// Nada espera al sonido: sin audio, sin memoria o con las voces ocupadas, no suena y ya.
class UiAudio {
public:
    UiAudio();
    ~UiAudio();

    bool Initialize();
    void Shutdown();
    void SetSettings(bool on, int volume);      // ui_sounds y ui_volume

    // Se piden durante el cuadro y EndFrame decide que suena (UiSoundPicker).
    void PlayMove()  { m_picker.Nav(UISND_MOVE); }
    void PlayClick() { m_picker.Nav(UISND_SELECT); }
    void PlayBack()  { m_picker.Nav(UISND_BACK); }
    void Notice(int sound) { m_picker.Notice(sound); }
    // Para el registro: cuantos hay listos y cuantos son WAV del usuario.
    int Ready() const;
    int UserFiles() const { return m_userFiles; }
    void EndFrame(unsigned int nowMs, const UiSoundFrame& frame, bool quiet);

private:
    void Load();
    void Play(int sound, unsigned int nowMs);

    IXAudio2*               m_engine;
    IXAudio2MasteringVoice* m_master;
    IXAudio2SourceVoice*    m_voice[UiSoundVoices::COUNT];
    short*                  m_pcm[UISND_COUNT];         // a 48 kHz; NULL: no suena
    unsigned int            m_samples[UISND_COUNT];
    UiSoundVoices           m_voices;
    UiSoundPicker           m_picker;
    int                     m_userFiles;
    bool                    m_on;
    int                     m_volume;
};

bool UiAudio_LoadWavMono48k(const char* path, short* dst, unsigned int maxSamples, unsigned int& outSamples);
