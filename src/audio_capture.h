// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include "audio_capture_policy.h"
#include <stddef.h>

static const int kAudioSampleRate         = 48000;
static const int kAudioFrameSamples       = 256;
static const int kAudioInputChannels      = 6;
static const int kAudioRingStereoSamples  = 16384; // 16384 pares estéreo = 32768 shorts = 64 KB

// Reserva de seguridad frente al productor MEC (escribe 512 shorts por frame):
// el lector que supere este margen se resincroniza sin tocar los demás.
static const u32 kAudioRingSafeShorts =
    static_cast<u32>(kAudioRingStereoSamples) * 2u - 1024u;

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

    // Consumidores lock-free SPSC con cursor independiente por lector sobre el
    // mismo anillo MEC. maxSamples se expresa en 'short' (se redondea a par).
    size_t ReadPcmStereo16(AudioReaderId reader, short* dst, size_t maxSamples);
    // Compatibilidad: lector A2DP por defecto.
    size_t ReadPcmStereo16(short* dst, size_t maxSamples);

    // Descarta lo acumulado solo para ese lector (p.ej. A2DP al cambiar de
    // título) sin afectar a otros consumidores ni al productor MEC.
    void ResetReader(AudioReaderId reader);

    bool IsHookInstalled() const;
    bool IsCaptureActive() const;
    void GetStats(AudioCaptureStats& outStats) const;
    void GetLiveLevels(u16& outLeft, u16& outRight) const;

    // Frames estéreo actualmente en el anillo para el lector indicado.
    u32 GetBufferedFrames(AudioReaderId reader) const;
    u32 GetBufferedFrames() const;

    // Telemetría segura desde MainThread (registra 1 línea en log al primer frame real).
    void PollTelemetry();
};
