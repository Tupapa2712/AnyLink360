#include "ui_audio.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

static const double kUiPi = 3.14159265358979323846;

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

    unsigned char chunk[8];
    while (fread(chunk, 1, 8, f) == 8) {
        const unsigned int sz = static_cast<unsigned int>(chunk[4]) |
                                (static_cast<unsigned int>(chunk[5]) << 8) |
                                (static_cast<unsigned int>(chunk[6]) << 16) |
                                (static_cast<unsigned int>(chunk[7]) << 24);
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
            const long remain = static_cast<long>(sz) - 16;
            if (remain > 0) fseek(f, remain, SEEK_CUR);
        } else if (memcmp(chunk, "data", 4) == 0) {
            dataSize = sz;
            dataPos = ftell(f);
            break;
        } else {
            fseek(f, static_cast<long>(sz), SEEK_CUR);
        }
    }

    if (dataPos < 0 || dataSize == 0) {
        fclose(f);
        return false;
    }

    unsigned int frames = dataSize / static_cast<unsigned int>(channels * 2);
    if (frames > maxSamples) frames = maxSamples;

    fseek(f, dataPos, SEEK_SET);
    short tmp[2048];
    unsigned int readFrames = 0;
    while (readFrames < frames) {
        unsigned int chunkFrames = frames - readFrames;
        if (chunkFrames > 1024) chunkFrames = 1024;
        const unsigned int want = chunkFrames * static_cast<unsigned int>(channels) * 2u;
        if (fread(tmp, 1, want, f) != want) break;
        for (unsigned int i = 0; i < chunkFrames; ++i) {
            short s = tmp[i * channels];
            if (channels == 2) {
                const int l = tmp[i * 2];
                const int r = tmp[i * 2 + 1];
                s = static_cast<short>((l + r) / 2);
            }
            dst[readFrames + i] = s;
        }
        readFrames += chunkFrames;
    }
    fclose(f);
    outSamples = readFrames;
    return readFrames > 0;
}

UiAudio::UiAudio()
    : m_engine(NULL), m_master(NULL), m_voice(NULL),
      m_moveSamples(0), m_clickSamples(0), m_backSamples(0) {
    memset(m_move, 0, sizeof(m_move));
    memset(m_click, 0, sizeof(m_click));
    memset(m_back, 0, sizeof(m_back));
}

UiAudio::~UiAudio() {
    Shutdown();
}

static void GenerateTone(short* dst, unsigned int samples, double f0, double f1,
                         double decay, double amp, double attackSec) {
    double phase = 0.0;
    for (unsigned int i = 0; i < samples; ++i) {
        const double t = static_cast<double>(i) / 48000.0;
        const double p = (samples > 1) ? (static_cast<double>(i) / static_cast<double>(samples - 1)) : 0.0;
        const double f = f0 + (f1 - f0) * p;
        phase += 2.0 * kUiPi * f / 48000.0;
        double env = exp(-t * decay);
        if (attackSec > 0.0 && t < attackSec) {
            env *= (t / attackSec);
        }
        dst[i] = static_cast<short>(32767.0 * amp * env * sin(phase));
    }
}

bool UiAudio::Initialize() {
    if (XAudio2Create(&m_engine, 0, XAUDIO2_DEFAULT_PROCESSOR) != S_OK || m_engine == NULL) {
        m_engine = NULL;
        return false;
    }
    if (m_engine->CreateMasteringVoice(&m_master) != S_OK) {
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
    if (m_engine->CreateSourceVoice(&m_voice, &wf) != S_OK) {
        Shutdown();
        return false;
    }

    static const char* kMovePaths[] = {
        "Hdd:\\Apps\\AnyLink 360 Manager\\Sounds\\move.wav",
        "Hdd:\\Apps\\AnyLink 360\\Sounds\\move.wav",
        "Usb0:\\Apps\\AnyLink 360 Manager\\Sounds\\move.wav"
    };
    static const char* kClickPaths[] = {
        "Hdd:\\Apps\\AnyLink 360 Manager\\Sounds\\click.wav",
        "Hdd:\\Apps\\AnyLink 360\\Sounds\\click.wav",
        "Usb0:\\Apps\\AnyLink 360 Manager\\Sounds\\click.wav"
    };
    static const char* kBackPaths[] = {
        "Hdd:\\Apps\\AnyLink 360 Manager\\Sounds\\back.wav",
        "Hdd:\\Apps\\AnyLink 360\\Sounds\\back.wav",
        "Usb0:\\Apps\\AnyLink 360 Manager\\Sounds\\back.wav"
    };

    m_moveSamples = 0;
    for (int i = 0; i < 3 && m_moveSamples == 0; ++i) {
        UiAudio_LoadWavMono48k(kMovePaths[i], m_move, 2400, m_moveSamples);
    }
    if (m_moveSamples == 0) {
        // Blip de navegacion estilo Xbox original: grave, corto y calido.
        m_moveSamples = 1920;
        GenerateTone(m_move, m_moveSamples, 340.0, 300.0, 45.0, 0.18, 0.003);
    }

    m_clickSamples = 0;
    for (int i = 0; i < 3 && m_clickSamples == 0; ++i) {
        UiAudio_LoadWavMono48k(kClickPaths[i], m_click, 4800, m_clickSamples);
    }
    if (m_clickSamples == 0) {
        // Confirmar estilo Xbox original: 60 ms, fundamental 620 Hz + quinta suave.
        m_clickSamples = 2880;
        for (unsigned int i = 0; i < m_clickSamples; ++i) {
            const double t = static_cast<double>(i) / 48000.0;
            double env = exp(-t * 28.0);
            if (t < 0.003) env *= (t / 0.003);
            const double s = 0.72 * sin(2.0 * kUiPi * 620.0 * t) +
                             0.28 * sin(2.0 * kUiPi * 930.0 * t);
            m_click[i] = static_cast<short>(32767.0 * 0.20 * env * s);
        }
    }

    m_backSamples = 0;
    for (int i = 0; i < 3 && m_backSamples == 0; ++i) {
        UiAudio_LoadWavMono48k(kBackPaths[i], m_back, 4800, m_backSamples);
    }
    if (m_backSamples == 0) {
        // Atras estilo Xbox original: barrido descendente 420 -> 230 Hz.
        m_backSamples = 2880;
        GenerateTone(m_back, m_backSamples, 420.0, 230.0, 30.0, 0.17, 0.003);
    }

    return true;
}

void UiAudio::Shutdown() {
    if (m_voice) {
        m_voice->DestroyVoice();
        m_voice = NULL;
    }
    if (m_master) {
        m_master->DestroyVoice();
        m_master = NULL;
    }
    if (m_engine) {
        m_engine->Release();
        m_engine = NULL;
    }
}

void UiAudio::PlayBuffer(const short* data, unsigned int samples) {
    if (!m_voice || !data || samples == 0) return;
    XAUDIO2_BUFFER buf;
    memset(&buf, 0, sizeof(buf));
    buf.AudioBytes = samples * 2u;
    buf.pAudioData = reinterpret_cast<const BYTE*>(data);
    buf.Flags      = XAUDIO2_END_OF_STREAM;
    m_voice->Stop(0);
    m_voice->FlushSourceBuffers();
    m_voice->SubmitSourceBuffer(&buf);
    m_voice->Start(0);
}

void UiAudio::PlayMove() {
    PlayBuffer(m_move, m_moveSamples);
}

void UiAudio::PlayClick() {
    PlayBuffer(m_click, m_clickSamples);
}

void UiAudio::PlayBack() {
    PlayBuffer(m_back, m_backSamples);
}
