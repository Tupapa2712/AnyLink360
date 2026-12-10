#pragma once

#include "bt_chipset_db.h"
#include <stddef.h>

static const int kAudioSampleRate         = 48000;
static const int kAudioFrameSamples       = 256;
static const int kAudioInputChannels      = 6;
static const int kAudioRingStereoSamples  = 16384; // 16384 pares estéreo = 32768 shorts = 64 KB

struct AudioCaptureStats {
    bool hookInstalled;
    bool captureActive;
    u32  capturedFrames;
    u32  droppedFrames;
    u16  peakLevel; // 0..32767
};

// Captura no bloqueante de audio PCM del sistema en kernel 17559
// (enganche a XAudioSubmitRenderDriverFrame@501 con salida HDMI/AV intacta).
class AudioCapture {
public:
    AudioCapture();

    bool Initialize();
    void Shutdown();

    // Actualización segura en vivo de volumen (0-100) y mute desde config/AudioManagerUI.
    void SetVolumeAndMute(u8 volumePercent, bool muted);

    // Consumidor lock-free SPSC: lee pares Estéreo PCM 16-bit nativo (int16_t CPU) @ 48 kHz.
    // maxSamples se expresa en cantidad de 'short' (se redondea hacia abajo a par estéreo).
    size_t ReadPcmStereo16(short* dst, size_t maxSamples);

    bool IsHookInstalled() const;
    bool IsCaptureActive() const;
    void GetStats(AudioCaptureStats& outStats) const;
    void GetLiveLevels(u16& outLeft, u16& outRight) const;

    // Frames estéreo actualmente en el ring de captura (para telemetría de latencia).
    u32 GetBufferedFrames() const;

    // Telemetría segura desde MainThread (registra 1 línea en log al primer frame real).
    void PollTelemetry();
};
