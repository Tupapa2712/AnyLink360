// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui_audio.h"
#include "ui_sounds_data.h"
#include "../src/anylink_time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const unsigned int kUserMax = 48000u;        // 1 s por WAV del usuario

bool UiAudio_LoadWavMono48k(const char* path, short* dst, unsigned int maxSamples, unsigned int& outSamples) {
    outSamples = 0;
    if (!path || !dst || maxSamples == 0) return false;

    FILE* f = fopen(path, "rb");
    if (!f) return false;

    unsigned char riff[12];
    if (fread(riff, 1, 12, f) != 12 ||
        memcmp(riff, "RIFF", 4) != 0 || memcmp(riff + 8, "WAVE", 4) != 0) {
        fclose(f);
        return false;
    }

    int channels = 0;
    int bits = 0;
    unsigned int rate = 0;
    unsigned int dataSize = 0;
    long dataPos = -1;
    bool hasFmt = false;

    unsigned char chunk[8];
    while (fread(chunk, 1, 8, f) == 8) {
        const unsigned int sz = static_cast<unsigned int>(chunk[4]) |
                                (static_cast<unsigned int>(chunk[5]) << 8) |
                                (static_cast<unsigned int>(chunk[6]) << 16) |
                                (static_cast<unsigned int>(chunk[7]) << 24);
        const unsigned int paddedSz = sz + (sz & 1u);
        if (memcmp(chunk, "fmt ", 4) == 0) {
            unsigned char fmt[16];
            if (sz < 16 || fread(fmt, 1, 16, f) != 16) break;
            const int audioFmt = fmt[0] | (fmt[1] << 8);
            channels = fmt[2] | (fmt[3] << 8);
            rate = static_cast<unsigned int>(fmt[4]) | (static_cast<unsigned int>(fmt[5]) << 8) |
                   (static_cast<unsigned int>(fmt[6]) << 16) | (static_cast<unsigned int>(fmt[7]) << 24);
            bits = fmt[14] | (fmt[15] << 8);
            if (audioFmt != 1 || channels < 1 || channels > 2 || bits != 16 || rate != 48000) {
                fclose(f);
                return false;
            }
            hasFmt = true;
            const long remain = static_cast<long>(paddedSz) - 16;
            if (remain > 0) fseek(f, remain, SEEK_CUR);
            if (dataPos >= 0) break;
        } else if (memcmp(chunk, "data", 4) == 0) {
            dataSize = sz;
            dataPos = ftell(f);
            if (hasFmt) break;
            fseek(f, static_cast<long>(paddedSz), SEEK_CUR);
        } else {
            fseek(f, static_cast<long>(paddedSz), SEEK_CUR);
        }
    }

    if (!hasFmt || channels < 1 || channels > 2 || dataPos < 0 || dataSize == 0) {
        fclose(f);
        return false;
    }

    unsigned int frames = dataSize / static_cast<unsigned int>(channels * 2);
    const bool cut = frames > maxSamples;
    if (cut) frames = maxSamples;

    fseek(f, dataPos, SEEK_SET);
    unsigned char raw[4096];
    unsigned int readFrames = 0;
    while (readFrames < frames) {
        unsigned int chunkFrames = frames - readFrames;
        if (chunkFrames > 1024) chunkFrames = 1024;
        const unsigned int want = chunkFrames * static_cast<unsigned int>(channels) * 2u;
        if (fread(raw, 1, want, f) != want) break;
        for (unsigned int i = 0; i < chunkFrames; ++i) {
            const unsigned char* p = raw + i * static_cast<unsigned int>(channels) * 2u;
            // WAV PCM is little-endian; decode explicitly to host big-endian short for Xbox 360 XAudio2.
            short s = static_cast<short>(static_cast<unsigned short>(p[0]) |
                                         (static_cast<unsigned short>(p[1]) << 8));
            if (channels == 2) {
                const int l = s;
                const int r = static_cast<short>(static_cast<unsigned short>(p[2]) |
                                                 (static_cast<unsigned short>(p[3]) << 8));
                s = static_cast<short>((l + r) / 2);
            }
            dst[readFrames + i] = s;
        }
        readFrames += chunkFrames;
    }
    fclose(f);
    if (cut) UiSound_FadeCut(dst, readFrames);
    outSamples = readFrames;
    return readFrames > 0;
}

UiAudio::UiAudio() : m_engine(NULL), m_master(NULL), m_userFiles(0), m_on(true), m_volume(UISND_VOLUME_DEFAULT) {
    memset(m_voice, 0, sizeof(m_voice));
    memset(m_pcm, 0, sizeof(m_pcm));
    memset(m_samples, 0, sizeof(m_samples));
}

UiAudio::~UiAudio() {
    Shutdown();
}

// Lo que no quepa en memoria se queda sin sonar.
void UiAudio::Load() {
    static const char* const kDirs[7] = {
        "Hdd:\\Apps\\AnyLink 360 Manager\\Sounds", "Hdd:\\Apps\\AnyLink 360\\Sounds",
        "Usb0:\\Apps\\AnyLink 360 Manager\\Sounds", "Usb1:\\Apps\\AnyLink 360 Manager\\Sounds",
        "Usb2:\\Apps\\AnyLink 360 Manager\\Sounds", "Usb3:\\Apps\\AnyLink 360 Manager\\Sounds",
        "IntMu:\\Apps\\AnyLink 360 Manager\\Sounds"
    };
    typedef char SameCount[sizeof(kUiPcm) / sizeof(kUiPcm[0]) == UISND_COUNT ? 1 : -1];
    bool user[UISND_COUNT];
    memset(user, 0, sizeof(user));
    short* temp = static_cast<short*>(malloc(kUserMax * sizeof(short)));
    for (int d = 0; temp && d < 7; ++d) {
        if (GetFileAttributesA(kDirs[d]) == 0xFFFFFFFFu) continue;
        for (int i = 0; i < UISND_COUNT; ++i) {
            char path[96];
            _snprintf(path, sizeof(path) - 1u, "%s\\%s", kDirs[d], UiSound_File(i));
            path[sizeof(path) - 1u] = '\0';
            unsigned int n = 0u;
            if (user[i] || !UiAudio_LoadWavMono48k(path, temp, kUserMax, n)) continue;
            m_pcm[i] = static_cast<short*>(malloc(n * sizeof(short)));
            if (!m_pcm[i]) continue;
            memcpy(m_pcm[i], temp, n * sizeof(short));
            m_samples[i] = n;
            user[i] = true;
            ++m_userFiles;
        }
    }
    free(temp);
    for (int i = 0; i < UISND_COUNT; ++i) {
        if (user[i]) continue;
        const int own = UiSound_UserFallback(i);
        const bool copy = own != UISND_NONE && user[own];
        const unsigned int n = copy ? m_samples[own] : kUiPcm[i].samples * 2u;
        m_pcm[i] = static_cast<short*>(malloc(n * sizeof(short)));
        if (!m_pcm[i]) continue;
        if (copy) memcpy(m_pcm[i], m_pcm[own], n * sizeof(short));
        else UiSound_Double(kUiPcm[i].data, kUiPcm[i].samples, m_pcm[i]);
        m_samples[i] = n;
    }
}

bool UiAudio::Initialize() {
    if (XAudio2Create(&m_engine, 0, XAUDIO2_DEFAULT_PROCESSOR) != S_OK || m_engine == NULL) {
        m_engine = NULL;
        return false;
    }
    if (m_engine->CreateMasteringVoice(&m_master) != S_OK) {
        m_master = NULL;
        Shutdown();
        return false;
    }

    WAVEFORMATEX wf;
    memset(&wf, 0, sizeof(wf));
    wf.wFormatTag      = WAVE_FORMAT_PCM;
    wf.nChannels       = 1;
    wf.nSamplesPerSec  = 48000;
    wf.wBitsPerSample  = 16;
    wf.nBlockAlign     = 2;
    wf.nAvgBytesPerSec = 96000;
    for (int i = 0; i < UiSoundVoices::COUNT; ++i) {
        if (m_engine->CreateSourceVoice(&m_voice[i], &wf) != S_OK) m_voice[i] = NULL;
    }
    m_voices.Reset();
    Load();
    return true;
}

// Solo al salir del Manager: al reiniciar la consola no se pasa por aqui.
void UiAudio::Shutdown() {
    if (m_master && m_voices.AnyBusy(AnyLink_NowMs())) {
        m_master->SetVolume(0.0f);          // que el corte no chasquee: dos bloques de 5,3 ms
        Sleep(12);
    }
    for (int i = 0; i < UiSoundVoices::COUNT; ++i) {
        if (m_voice[i]) m_voice[i]->DestroyVoice();
        m_voice[i] = NULL;
    }
    if (m_master) {
        m_master->DestroyVoice();
        m_master = NULL;
    }
    if (m_engine) {
        m_engine->Release();
        m_engine = NULL;
    }
    for (int i = 0; i < UISND_COUNT; ++i) {     // ya nadie los lee
        free(m_pcm[i]);
        m_pcm[i] = NULL;
        m_samples[i] = 0u;
    }
    m_userFiles = 0;
    m_voices.Reset();
}

int UiAudio::Ready() const {
    int n = 0;
    for (int i = 0; i < UISND_COUNT; ++i) if (m_pcm[i]) ++n;
    return m_voice[0] && m_voice[UiSoundVoices::NAV] ? n : 0;
}

void UiAudio::SetSettings(bool on, int volume) {
    m_on = on;
    m_volume = UiSound_ValidVolume(volume);
}

void UiAudio::EndFrame(unsigned int nowMs, const UiSoundFrame& frame, bool quiet) {
    int sound[2];
    const int n = m_picker.End(nowMs, frame, quiet, sound);
    for (int i = 0; i < n; ++i) Play(sound[i], nowMs);
}

void UiAudio::Play(int sound, unsigned int nowMs) {
    if (!m_on || sound < 0 || sound >= UISND_COUNT || !m_pcm[sound] || m_samples[sound] == 0u) return;
    const int at = m_voices.Take(sound, nowMs, m_samples[sound] / 48u);
    if (at < 0 || !m_voice[at]) return;
    XAUDIO2_VOICE_STATE st;
    memset(&st, 0, sizeof(st));
    m_voice[at]->GetState(&st);
    if (st.BuffersQueued != 0u) return;     // la consola va atrasada: no se acumula
    XAUDIO2_BUFFER buf;
    memset(&buf, 0, sizeof(buf));
    buf.AudioBytes = m_samples[sound] * 2u;
    buf.pAudioData = reinterpret_cast<const BYTE*>(m_pcm[sound]);
    buf.Flags      = XAUDIO2_END_OF_STREAM;
    m_voice[at]->SetVolume(static_cast<float>(m_volume) / 100.0f);
    if (m_voice[at]->SubmitSourceBuffer(&buf) == S_OK) m_voice[at]->Start(0);
}
