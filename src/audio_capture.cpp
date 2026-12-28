// SPDX-License-Identifier: GPL-3.0-or-later
#include "audio_capture.h"
#include "anylink_time.h"
#include "logger.h"
#include "sys_mem.h"
#include "xbox_hooks.h"
#include "usb_audio.h"
#include "ampjack_bridge.h"

#ifdef _XBOX
#include <xtl.h>
#else
typedef long LONG;
typedef void* PVOID;
#endif

#include <stdlib.h>
#include <string.h>

#ifdef _XBOX

// Captura de audio vía API MEC del kernel (la misma que usa BT360 y que está
// verificada en Xbox 360):
//   Ord 800: XAudioRegisterRenderDriverMECClient(desc, &hClient)
//   Ord 801: XAudioUnregisterRenderDriverMECClient(hClient)
//   Ord 802: XAudioCaptureRenderDriverFrame(hClient, pBuffer)
//               -> 1536 float32 = 6 canales PLANARES x 256 muestras @ 48 kHz
// No parchea código del kernel (a diferencia del trampolín anterior), por lo
// que es más seguro y estable.

static const u32 ORD_XAUDIO_MEC_REGISTER   = 800u;
static const u32 ORD_XAUDIO_MEC_UNREGISTER = 801u;
static const u32 ORD_XAUDIO_MEC_CAPTURE    = 802u;

static const u32 kAudioRingShorts = static_cast<u32>(kAudioRingStereoSamples) * 2u;

typedef void (*PfnMecCallback)(PVOID pContext);
typedef struct _XAUDIO_MEC_CLIENT_DESC {
    PfnMecCallback pCallback;
    PVOID          pContext;
} XAUDIO_MEC_CLIENT_DESC;

typedef LONG (*FnMecRegister)(const XAUDIO_MEC_CLIENT_DESC* pDesc, PVOID* phClient);
typedef LONG (*FnMecUnregister)(PVOID hClient);
typedef LONG (*FnMecCapture)(PVOID hClient, PVOID pBuffer);

namespace {

// Buffer MEC alineado a 128 bytes (XAudioCaptureRenderDriverFrame usa lvx128/stvx128).
__declspec(align(128)) static float g_mecFrame[kAudioInputChannels * kAudioFrameSamples];

// Mezcla temporal del callback (un único hilo de render, sin reentrancia).
static short g_mecMixed[kAudioFrameSamples * 2];
static short g_mecUsbMixed[kAudioFrameSamples * 2];
static short g_mec6Mixed[kAudioFrameSamples * 6];

struct AudioCaptureState {
    volatile LONG mecActive;
    volatile LONG capturing;
    volatile LONG shutdownDone;
    volatile LONG inCallback;
    volatile LONG volumeConfigured;
    volatile LONG volumePercent;
    volatile LONG muted;

    volatile LONG capturedFrames;
    volatile LONG droppedFrames;
    volatile LONG peakLevel;
    volatile LONG maxPeakSeen;
    volatile LONG levelLeft;
    volatile LONG levelRight;
    volatile LONG loggedFirstFrame;
    volatile LONG loggedRateStats;
    DWORD         firstFrameTickMs;

    // Diagnóstico único del primer frame con señal (verifica layout planar/hex).
    volatile LONG probeState; // 0=armado, 1=capturado, 2=registrado
    float         probeFL[8];
    float         probeFR[8];

    // Ring buffer circular estéreo 16-bit (productor MEC -> lectores BT/USB/AmpJack).
    // Un unico writePos monotono y un cursor independiente por consumidor.
    volatile LONG writePos;
    volatile LONG readPos[AUDIO_READER_COUNT];
    volatile LONG readerOverruns[AUDIO_READER_COUNT];

    // Punteros y handle MEC.
    PVOID mecHandle;
    PVOID pMecRegister;
    PVOID pMecUnregister;
    PVOID pMecCapture;
};

static AudioCaptureState g_audio;
// Anillo de g_audio, kAudioRingShorts muestras. Fuera de la estructura: Initialize la
// pone a cero con lectores en marcha, y este puntero no puede quedar nulo entonces.
static short* g_ring = NULL;

static inline bool IsFiniteFloatBits(float v) {
    u32 bits = 0;
    memcpy(&bits, &v, sizeof(bits));
    return (bits & 0x7F800000u) != 0x7F800000u;
}

static inline float SanitizeSample(float v) {
    if (!IsFiniteFloatBits(v)) {
        return 0.0f;
    }
    if (v > 1.0f)  v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return v;
}

static float SoftLimitSample(float x) {
    // Transparent linear region in [-0.90, +0.90]; smooth soft-knee above 0.90
    // prevents harsh digital clipping (peak=32767) on loud game explosions.
    const float knee = 0.90f;
    const float room = 0.09f;
    if (x > knee) {
        const float ex = x - knee;
        return knee + (room * ex) / (room + ex);
    }
    if (x < -knee) {
        const float ex = -x - knee;
        return -(knee + (room * ex) / (room + ex));
    }
    return x;
}

// Tap AmpJack aislado del camino critico MEC->anillo PCM: si AmpJack falla o
// esta desmontandose en un cambio de titulo, jamas puede abortar la escritura
// del anillo ni silenciar a A2DP/DS4.
static void FeedAmpJackFrameSafely(const float* frame) {
#ifndef _XBOX
    (void)frame;
#else
    if (!frame) return;
    __try {
        if (AmpJack_NeedsMecAudio()) {
            AmpJack_OnMecFrame6ch(reinterpret_cast<const unsigned int*>(frame));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Aislado: la captura y el resto de consumidores siguen intactos.
    }
#endif
}

// Callback en tiempo real del render driver de XAudio: CERO logs, CERO locks,
// CERO malloc/new. Solo copia el frame planar, mezcla 5.1 -> estéreo y escribe
// en el ring circular; cada consumidor avanza su propio cursor al leer.
static void MecAudioCallback(PVOID /*pContext*/) {
    InterlockedIncrement(&g_audio.inCallback);
    bool capturedThisFrame = false;
    __try {
    do {
    if (InterlockedCompareExchange(&g_audio.mecActive, 0, 0) == 0) {
        break;
    }
    FnMecCapture fnCapture = reinterpret_cast<FnMecCapture>(g_audio.pMecCapture);
    PVOID hClient = g_audio.mecHandle;
    if (fnCapture == NULL || hClient == NULL) {
        break;
    }
    if (fnCapture(hClient, g_mecFrame) < 0) {
        break;
    }
    capturedThisFrame = true;

    const LONG n = InterlockedIncrement(&g_audio.capturedFrames);
    if (n == 1) {
        g_audio.firstFrameTickMs = AnyLink_NowMs();
    }

    const LONG vol     = InterlockedCompareExchange(&g_audio.volumePercent, 0, 0);
    const LONG isMuted = InterlockedCompareExchange(&g_audio.muted, 0, 0);
    const float normVol = static_cast<float>(vol) * 0.01f;
    // BT360 aplica volumen lineal (no al cuadrado). El cuadrado hacía que a
    // 80% sonara bastante más bajo y con menos cuerpo.
    const float gain    = (isMuted != 0) ? 0.0f : normVol;

    // Downmix Xbox 360 6ch PLANAR (FL, FR, FC, LFE, BL, BR) -> estéreo intercalado.
    u32 framePeak = 0;
    u32 peakL = 0;
    u32 peakR = 0;
    for (int s = 0; s < kAudioFrameSamples; ++s) {
        const float fl  = SanitizeSample(g_mecFrame[0 * kAudioFrameSamples + s]);
        const float fr  = SanitizeSample(g_mecFrame[1 * kAudioFrameSamples + s]);
        const float fc  = SanitizeSample(g_mecFrame[2 * kAudioFrameSamples + s]);
        const float lfe = SanitizeSample(g_mecFrame[3 * kAudioFrameSamples + s]);
        const float bl  = SanitizeSample(g_mecFrame[4 * kAudioFrameSamples + s]);
        const float br  = SanitizeSample(g_mecFrame[5 * kAudioFrameSamples + s]);

        // Downmix Xbox 360 6ch PLANAR (FL, FR, FC, LFE, BL, BR) -> stereo with 0.82 headroom
        // and transparent soft-knee limiter above 0.90 to prevent digital clipping.
        const float rawL = SoftLimitSample((fl + 0.70710678f * fc + 0.35f * lfe + 0.5f * bl) * 0.82f);
        const float rawR = SoftLimitSample((fr + 0.70710678f * fc + 0.35f * lfe + 0.5f * br) * 0.82f);
        const float l = SoftLimitSample(rawL * gain);
        const float r = SoftLimitSample(rawR * gain);

        int li = static_cast<int>(l * 32767.0f);
        int ri = static_cast<int>(r * 32767.0f);
        if (li > 32767)  li = 32767;
        if (li < -32768) li = -32768;
        if (ri > 32767)  ri = 32767;
        if (ri < -32768) ri = -32768;

        // USB recibe el downmix sin el volumen BT; su volumen se aplica en UsbAudio_PushStereo16.
        int ul = static_cast<int>(rawL * 32767.0f);
        int ur = static_cast<int>(rawR * 32767.0f);
        if (ul > 32767)  ul = 32767;
        if (ul < -32768) ul = -32768;
        if (ur > 32767)  ur = 32767;
        if (ur < -32768) ur = -32768;

        const u32 absL = static_cast<u32>(li < 0 ? -li : li);
        const u32 absR = static_cast<u32>(ri < 0 ? -ri : ri);
        if (absL > peakL) peakL = absL;
        if (absR > peakR) peakR = absR;
        if (absL > framePeak) framePeak = absL;
        if (absR > framePeak) framePeak = absR;

        g_mecMixed[s * 2]     = static_cast<short>(li);
        g_mecMixed[s * 2 + 1] = static_cast<short>(ri);
        g_mecUsbMixed[s * 2]     = static_cast<short>(ul);
        g_mecUsbMixed[s * 2 + 1] = static_cast<short>(ur);

        // 6 canales nativos (FL,FR,FC,LFE,BL,BR) para USB 5.1/7.1 (sin volumen:
        // UsbAudio_PushSurround16 aplica el volumen USB una sola vez).
        int v6[6];
        v6[0] = static_cast<int>(fl * 32767.0f);
        v6[1] = static_cast<int>(fr * 32767.0f);
        v6[2] = static_cast<int>(fc * 32767.0f);
        v6[3] = static_cast<int>(lfe * 32767.0f);
        v6[4] = static_cast<int>(bl * 32767.0f);
        v6[5] = static_cast<int>(br * 32767.0f);
        for (int c = 0; c < 6; ++c) {
            if (v6[c] > 32767) v6[c] = 32767;
            if (v6[c] < -32768) v6[c] = -32768;
            g_mec6Mixed[s * 6 + c] = static_cast<short>(v6[c]);
        }
    }

    // Snapshot único del primer frame con señal (para verificar el layout).
    if (InterlockedCompareExchange(&g_audio.probeState, 0, 0) == 0) {
        float peak = 0.0f;
        for (int i = 0; i < 64; ++i) {
            float v = g_mecFrame[i];
            if (v < 0.0f) v = -v;
            if (v > peak) peak = v;
        }
        if (peak > 0.01f) {
            for (int i = 0; i < 8; ++i) {
                g_audio.probeFL[i] = g_mecFrame[0 * kAudioFrameSamples + i];
                g_audio.probeFR[i] = g_mecFrame[1 * kAudioFrameSamples + i];
            }
            InterlockedExchange(&g_audio.probeState, 1);
        }
    }

    if (framePeak > 32767u) framePeak = 32767u;
    if (peakL > 32767u) peakL = 32767u;
    if (peakR > 32767u) peakR = 32767u;
    InterlockedExchange(&g_audio.levelLeft,  static_cast<LONG>(peakL));
    InterlockedExchange(&g_audio.levelRight, static_cast<LONG>(peakR));
    InterlockedExchange(&g_audio.peakLevel,  static_cast<LONG>(framePeak));
    const LONG prevMax = InterlockedCompareExchange(&g_audio.maxPeakSeen, 0, 0);
    if (static_cast<LONG>(framePeak) > prevMax) {
        InterlockedExchange(&g_audio.maxPeakSeen, static_cast<LONG>(framePeak));
    }

    if (AudioCapturePolicy::ShouldWriteCaptureRing(
            InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0)) {
        const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_audio.writePos, 0, 0));
        const u32 needed = static_cast<u32>(kAudioFrameSamples * 2);
        u32 idx = w;
        for (u32 i = 0; i < needed; ++i) {
            g_ring[idx & (kAudioRingShorts - 1u)] = g_mecMixed[i];
            ++idx;
        }
        __lwsync();
        InterlockedExchange(&g_audio.writePos, static_cast<LONG>(w + needed));
    }

    if (UsbAudio_IsChannelTestActive()) {
        UsbAudio_FillChannelTest(g_mec6Mixed, static_cast<u32>(kAudioFrameSamples));
    }

    if (UsbAudio_IsUsbRouteEnabled()) {
        UsbAudio_PushSurround16(g_mec6Mixed, static_cast<u32>(kAudioFrameSamples));
    }
    } while (false);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar excepciones al hilo de render de XAudio.
    }
    // Tap AmpJack fuera del try principal y con su propio try/except: se
    // alimenta siempre con el frame capturado, tambien durante transiciones.
    if (capturedThisFrame) {
        FeedAmpJackFrameSafely(g_mecFrame);
    }
    InterlockedDecrement(&g_audio.inCallback);
}

} // namespace

#endif // _XBOX

AudioCapture::AudioCapture() {
}

bool AudioCapture::Initialize() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0) {
        return true;
    }

    __try {
        // Esperar a que drene cualquier callback MEC en vuelo antes de reiniciar estado.
        for (int w = 0; w < 40 && InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0; ++w) {
            Sleep(5);
        }
        // Nunca borrar el estado compartido mientras un callback sigue activo:
        // el memset anterior corrompia el ring y podia dejar MEC duplicado.
        if (InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0) {
            LogError("[AUDIO] MEC ocupado; inicializacion pospuesta sin tocar el estado activo.");
            return false;
        }
        // Preservar volumen/mute ya configurados antes de Initialize().
        const LONG curConfigured = InterlockedCompareExchange(&g_audio.volumeConfigured, 0, 0);
        const LONG curVol = InterlockedCompareExchange(&g_audio.volumePercent, 0, 0);
        const LONG curMut = InterlockedCompareExchange(&g_audio.muted, 0, 0);
        // El anillo (64 KB) va en memoria del sistema para no ocupar sitio en la imagen.
        // No se libera nunca: los lectores pueden seguir en marcha tras Shutdown.
        const u32 ringBytes = kAudioRingShorts * static_cast<u32>(sizeof(short));
        if (!g_ring) g_ring = static_cast<short*>(SysMem_Alloc(ringBytes));
        if (!g_ring) {
            LogError("[AUDIO] Sin memoria para el anillo de captura.");
            return false;
        }
        memset(g_ring, 0, ringBytes);
        memset(&g_audio, 0, sizeof(g_audio));
        InterlockedExchange(&g_audio.shutdownDone, 0);
        g_audio.volumeConfigured = curConfigured;
        g_audio.volumePercent    = (curConfigured != 0) ? curVol : 40;
        g_audio.muted            = (curConfigured != 0) ? curMut : 0;

        g_audio.pMecRegister   = ResolveModuleExport("xboxkrnl.exe", ORD_XAUDIO_MEC_REGISTER);
        g_audio.pMecUnregister = ResolveModuleExport("xboxkrnl.exe", ORD_XAUDIO_MEC_UNREGISTER);
        g_audio.pMecCapture    = ResolveModuleExport("xboxkrnl.exe", ORD_XAUDIO_MEC_CAPTURE);

        LogInfo("[AUDIO] MEC xboxkrnl: Reg(800)=0x%08X Unreg(801)=0x%08X Cap(802)=0x%08X",
                reinterpret_cast<unsigned>(g_audio.pMecRegister),
                reinterpret_cast<unsigned>(g_audio.pMecUnregister),
                reinterpret_cast<unsigned>(g_audio.pMecCapture));

        if (!g_audio.pMecRegister || !g_audio.pMecCapture) {
            LogError("[AUDIO] No se pudieron resolver los exports MEC (800/802); captura deshabilitada.");
            return false;
        }

        XAUDIO_MEC_CLIENT_DESC desc;
        desc.pCallback = MecAudioCallback;
        desc.pContext  = NULL;
        g_audio.mecHandle = NULL;

        FnMecRegister fnReg = reinterpret_cast<FnMecRegister>(g_audio.pMecRegister);
        const LONG st = fnReg(&desc, &g_audio.mecHandle);
        if (st < 0 || g_audio.mecHandle == NULL) {
            LogError("[AUDIO] XAudioRegisterRenderDriverMECClient fallo (st=0x%08X).", static_cast<unsigned>(st));
            g_audio.mecHandle = NULL;
            return false;
        }

        InterlockedExchange(&g_audio.mecActive, 1);
        InterlockedExchange(&g_audio.capturing, 1);
        LogInfo("[AUDIO] Cliente MEC registrado (handle=0x%08X). Captura 6ch planar @48kHz -> estéreo PCM.",
                reinterpret_cast<unsigned>(g_audio.mecHandle));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[AUDIO] Excepcion al inicializar captura MEC: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
#else
    return false;
#endif
}

void AudioCapture::Shutdown() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_audio.shutdownDone, 1, 0) != 0) {
        return;
    }
    __try {
        InterlockedExchange(&g_audio.capturing, 0);
        // Bloquear nuevas entradas al callback MEC ANTES de esperar drenaje:
        // asi ningun callback nuevo puede invocar fnCapture mientras esperamos.
        const LONG wasActive = InterlockedExchange(&g_audio.mecActive, 0);
        __lwsync();
        for (int w = 0; w < 60 && InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0; ++w) {
            Sleep(5);
        }
        if (InterlockedCompareExchange(&g_audio.inCallback, 0, 0) != 0) {
            // Si el callback sigue colgado, restaurar mecActive para reintentar
            // sin desregistrar el handle en uso.
            if (wasActive != 0) {
                InterlockedExchange(&g_audio.mecActive, 1);
            }
            InterlockedExchange(&g_audio.shutdownDone, 0);
            LogError("[AUDIO] Callback MEC aun activo; shutdown pospuesto sin liberar recursos.");
            return;
        }
        PVOID hClient = g_audio.mecHandle;
        g_audio.mecHandle = NULL;
        if (wasActive != 0 && hClient != NULL && g_audio.pMecUnregister != NULL) {
            FnMecUnregister fnUnreg = reinterpret_cast<FnMecUnregister>(g_audio.pMecUnregister);
            fnUnreg(hClient);
            LogInfo("[AUDIO] Cliente MEC desregistrado.");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar en SafeShutdown().
    }
#endif
}

void AudioCapture::SetVolumeAndMute(u8 volumePercent, bool muted) {
#ifdef _XBOX
    const u8 clamped = (volumePercent > 100) ? 100 : volumePercent;
    InterlockedExchange(&g_audio.volumePercent, static_cast<LONG>(clamped));
    InterlockedExchange(&g_audio.muted, muted ? 1 : 0);
    InterlockedExchange(&g_audio.volumeConfigured, 1);
#else
    (void)volumePercent;
    (void)muted;
#endif
}

size_t AudioCapture::ReadPcmStereo16(AudioReaderId reader, short* dst, size_t maxSamples) {
#ifdef _XBOX
    if (!dst || maxSamples < 2 || !AudioCapturePolicy::IsValidReader(static_cast<int>(reader))) {
        return 0;
    }
    volatile LONG* cursor = &g_audio.readPos[static_cast<int>(reader)];
    const u32 wantShorts = static_cast<u32>(maxSamples & ~static_cast<size_t>(1));
    for (int tries = 0; tries < 4; ++tries) {
        const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_audio.writePos, 0, 0));
        const LONG rSigned = InterlockedCompareExchange(cursor, 0, 0);
        const u32 r = static_cast<u32>(rSigned);
        __lwsync();
        if (AudioCapturePolicy::ExceededCapacity(w, r, kAudioRingSafeShorts)) {
            // Solo este lector se resincroniza: jamas afecta a los demas.
            InterlockedIncrement(&g_audio.droppedFrames);
            InterlockedIncrement(&g_audio.readerOverruns[static_cast<int>(reader)]);
            InterlockedCompareExchange(cursor, static_cast<LONG>(w), rSigned);
            return 0;
        }
        const u32 toRead = AudioCapturePolicy::ToRead(w, r, wantShorts);
        if (toRead == 0u) {
            return 0;
        }
        for (u32 i = 0; i < toRead; ++i) {
            dst[i] = g_ring[(r + i) & (kAudioRingShorts - 1u)];
        }
        __lwsync();
        if (InterlockedCompareExchange(cursor, static_cast<LONG>(r + toRead), rSigned) == rSigned) {
            return static_cast<size_t>(toRead);
        }
    }
    return 0;
#else
    (void)reader;
    (void)dst;
    (void)maxSamples;
    return 0;
#endif
}

size_t AudioCapture::ReadPcmStereo16(short* dst, size_t maxSamples) {
    return ReadPcmStereo16(AUDIO_READER_A2DP, dst, maxSamples);
}

void AudioCapture::ResetReader(AudioReaderId reader) {
#ifdef _XBOX
    if (!AudioCapturePolicy::IsValidReader(static_cast<int>(reader))) return;
    const LONG w = InterlockedCompareExchange(&g_audio.writePos, 0, 0);
    __lwsync();
    InterlockedExchange(&g_audio.readPos[static_cast<int>(reader)], w);
#else
    (void)reader;
#endif
}

bool AudioCapture::IsHookInstalled() const {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0;
#else
    return false;
#endif
}

bool AudioCapture::IsCaptureActive() const {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0 &&
           InterlockedCompareExchange(&g_audio.capturedFrames, 0, 0) > 0;
#else
    return false;
#endif
}

void AudioCapture::GetStats(AudioCaptureStats& outStats) const {
    memset(&outStats, 0, sizeof(outStats));
#ifdef _XBOX
    outStats.hookInstalled  = (InterlockedCompareExchange(&g_audio.mecActive, 0, 0) != 0);
    outStats.capturedFrames = static_cast<u32>(InterlockedCompareExchange(&g_audio.capturedFrames, 0, 0));
    outStats.droppedFrames  = static_cast<u32>(InterlockedCompareExchange(&g_audio.droppedFrames, 0, 0));
    outStats.peakLevel      = static_cast<u16>(InterlockedCompareExchange(&g_audio.peakLevel, 0, 0));
    outStats.captureActive  = outStats.hookInstalled && (outStats.capturedFrames > 0);
#endif
}

void AudioCapture::GetLiveLevels(u16& outLeft, u16& outRight) const {
#ifdef _XBOX
    outLeft  = static_cast<u16>(InterlockedCompareExchange(&g_audio.levelLeft, 0, 0));
    outRight = static_cast<u16>(InterlockedCompareExchange(&g_audio.levelRight, 0, 0));
#else
    outLeft  = 0;
    outRight = 0;
#endif
}

u32 AudioCapture::GetBufferedFrames(AudioReaderId reader) const {
#ifdef _XBOX
    if (!AudioCapturePolicy::IsValidReader(static_cast<int>(reader))) return 0u;
    const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_audio.writePos, 0, 0));
    const u32 r = static_cast<u32>(InterlockedCompareExchange(
        &g_audio.readPos[static_cast<int>(reader)], 0, 0));
    return AudioCapturePolicy::BufferedFrames(w, r, kAudioRingSafeShorts);
#else
    (void)reader;
    return 0;
#endif
}

u32 AudioCapture::GetBufferedFrames() const {
    return GetBufferedFrames(AUDIO_READER_A2DP);
}

void AudioCapture::PollTelemetry() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_audio.loggedFirstFrame, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_audio.capturedFrames, 0, 0) > 0) {
        if (InterlockedCompareExchange(&g_audio.loggedFirstFrame, 1, 0) == 0) {
            AudioCaptureStats st;
            GetStats(st);
            LogInfo("[AUDIO] Captura MEC activa: frames=%u peak=%u (ring=%u KB)",
                    static_cast<unsigned>(st.capturedFrames),
                    static_cast<unsigned>(st.peakLevel),
                    static_cast<unsigned>(kAudioRingShorts * sizeof(short) / 1024u));
        }
    }

    // Diagnóstico único del layout planar (FL vs FR) del primer frame con señal.
    if (InterlockedCompareExchange(&g_audio.probeState, 0, 0) == 1) {
        if (InterlockedCompareExchange(&g_audio.probeState, 2, 1) == 1) {
            LogInfo("[AUDIO-MEC] probe FL=%.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f | FR=%.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",
                    g_audio.probeFL[0], g_audio.probeFL[1], g_audio.probeFL[2], g_audio.probeFL[3],
                    g_audio.probeFL[4], g_audio.probeFL[5], g_audio.probeFL[6], g_audio.probeFL[7],
                    g_audio.probeFR[0], g_audio.probeFR[1], g_audio.probeFR[2], g_audio.probeFR[3],
                    g_audio.probeFR[4], g_audio.probeFR[5], g_audio.probeFR[6], g_audio.probeFR[7]);
        }
    }

    const LONG mixedNow = InterlockedCompareExchange(&g_audio.capturedFrames, 0, 0);
    if (mixedNow >= 200 &&
        InterlockedCompareExchange(&g_audio.loggedRateStats, 0, 0) == 0) {
        if (InterlockedCompareExchange(&g_audio.loggedRateStats, 1, 0) == 0) {
            const DWORD elapsedMs = AnyLink_NowMs() - g_audio.firstFrameTickMs;
            const unsigned fps = (elapsedMs > 0u)
                ? static_cast<unsigned>((static_cast<u32>(mixedNow) * 1000u) / elapsedMs)
                : 0u;
            LogInfo("[AUDIO-DIAG] MEC frames=%ld (~%u fps) drop=%ld peak=%ld maxPeak=%ld L=%ld R=%ld vol=%ld",
                    static_cast<long>(mixedNow),
                    fps,
                    static_cast<long>(InterlockedCompareExchange(&g_audio.droppedFrames, 0, 0)),
                    static_cast<long>(InterlockedCompareExchange(&g_audio.peakLevel, 0, 0)),
                    static_cast<long>(InterlockedCompareExchange(&g_audio.maxPeakSeen, 0, 0)),
                    static_cast<long>(InterlockedCompareExchange(&g_audio.levelLeft, 0, 0)),
                    static_cast<long>(InterlockedCompareExchange(&g_audio.levelRight, 0, 0)),
                    static_cast<long>(InterlockedCompareExchange(&g_audio.volumePercent, 0, 0)));
        }
    }
#endif
}
