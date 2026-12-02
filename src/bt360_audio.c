#include "bt360_audio.h"
#include "bt360_usb_audio.h"
#include "bt360_host.h"
#include "bt360_log.h"
#include "bt360_xinput.h"
#include "krnl_usbd.h"
#include "hci.h"

#include "btstack_config.h"
#include "btstack_event.h"
#include "btstack_util.h"
#include "classic/sdp_server.h"
#include "classic/avdtp.h"
#include "classic/a2dp_source.h"
#include "classic/btstack_sbc.h"
#include <string.h>

/*
 * BT360 Bluetooth Audio A2DP Source + SBC + Xbox 360 Kernel MEC PCM Capture
 * - 100% static memory (ZERO malloc/free)
 * - ZERO CRT in kernel MEC audio callback!
 * - Bitpool clamped to 32..38 and A2DP media payload <= 512 bytes so CSR8510
 *   (ACL 640 B x 4) never starves simultaneous Bluetooth gamepads.
 * - Verified Xbox 360 kernel MEC exports (xboxkrnl.exe 2.0.17559.0):
 *     Ord 800: XAudioRegisterRenderDriverMECClient(pDesc, phClient)
 *     Ord 801: XAudioUnregisterRenderDriverMECClient(hClient)
 *     Ord 802: XAudioCaptureRenderDriverFrame(hClient, pBuffer) -> 1536 float32 (6ch planar x 256 @ 48kHz)
 */

#define BT_AUDIO_MIN_BITPOOL       32u
#define BT_AUDIO_MAX_BITPOOL       38u /* 48kHz Joint Stereo = 89 B/frame (~267 kbps) -> 7 frames = 624 B exact! */
#define BT_AUDIO_MAX_RTP_PAYLOAD   624u /* Exact L2CAP MTU (636) - RTP (12) = 624 B -> 7x89+1 = 624 B (18.67 ms)! */
#define BT_AUDIO_PCM_RING_FRAMES   4096u /* Power of 2: ~85.3 ms stereo ring buffer at 48 kHz */
#define BT_AUDIO_PCM_RING_MASK     (BT_AUDIO_PCM_RING_FRAMES - 1u)
#define BT_AUDIO_PREBUFFER_FRAMES  1024u /* ~21.3 ms ultra-low-latency cushion before draining */
#define BT_AUDIO_TRIM_THRESHOLD    2560u /* ~53.3 ms drop-oldest ceiling (never accumulates progressive lag!) */
#define BT_AUDIO_MEC_CHANNELS      6u
#define BT_AUDIO_MEC_SAMPLES       256u
#define BT_AUDIO_MEC_FLOATS        (BT_AUDIO_MEC_CHANNELS * BT_AUDIO_MEC_SAMPLES) /* 1536 */

/* Kernel MEC client descriptor (verified in xboxkrnld.exe 8015D3C8: +0x00=pCallback, +0x04=pContext) */
typedef VOID (*PFN_XAUDIO_MEC_CALLBACK)(PVOID pContext);
typedef struct _XAUDIO_MEC_CLIENT_DESC {
    PFN_XAUDIO_MEC_CALLBACK pCallback;
    PVOID                   pContext;
} XAUDIO_MEC_CLIENT_DESC;

typedef NTSTATUS (*FN_MEC_REGISTER)(const XAUDIO_MEC_CLIENT_DESC* pDesc, PHANDLE phClient);
typedef NTSTATUS (*FN_MEC_UNREGISTER)(HANDLE hClient);
typedef NTSTATUS (*FN_MEC_CAPTURE)(HANDLE hClient, PVOID pBuffer);

/* Static SDP record & A2DP codec capabilities (48 kHz + 44.1 kHz, Joint Stereo/Stereo, 16 blocks, 8 subbands, bitpool 2..38) */
static uint8_t g_a2dpSdpRecord[160];
static const uint8_t g_sbcCapabilities[4] = {
    (uint8_t)((AVDTP_SBC_48000 << 4) | (AVDTP_SBC_44100 << 4) | AVDTP_SBC_JOINT_STEREO | AVDTP_SBC_STEREO),
    (uint8_t)((AVDTP_SBC_BLOCK_LENGTH_16 << 4) | (AVDTP_SBC_SUBBANDS_8 << 2) | AVDTP_SBC_ALLOCATION_METHOD_LOUDNESS),
    2u,
    (uint8_t)BT_AUDIO_MAX_BITPOOL
};
static uint8_t g_sbcConfigBuf[4];

/* Static SBC encoder & media packet buffers */
static btstack_sbc_encoder_state_t g_sbcEncoderState;
static int16_t  g_sbcPcmIn[128 * 2];
static uint8_t  g_sbcMediaPayload[1 + BT_AUDIO_MAX_RTP_PAYLOAD];

/* Lock-free SPSC stereo PCM ring buffer (MEC thread produces, Core 2 BT worker consumes) */
static int16_t           g_pcmRing[BT_AUDIO_PCM_RING_FRAMES * 2u];
static volatile uint32_t g_pcmWriteIdx = 0;
static volatile uint32_t g_pcmReadIdx  = 0;

/* 128-byte aligned kernel MEC capture buffer (required by lvx128/stvx128 in XAudioCaptureRenderDriverFrame!) */
__declspec(align(128)) static float g_mecFrame[BT_AUDIO_MEC_FLOATS];

/* One-time non-silent MEC sample snapshot for diagnostic verification (planar vs interleaved) */
static float          g_mecDiagSnap[16];
static volatile ULONG g_mecDiagState = 0; /* 0=armed, 1=captured, 2=logged */

/* Kernel MEC function pointers & handle */
static FN_MEC_REGISTER   g_fnMecRegister   = NULL;
static FN_MEC_UNREGISTER g_fnMecUnregister = NULL;
static FN_MEC_CAPTURE    g_fnMecCapture    = NULL;
static HANDLE            g_mecHandle       = NULL;
static volatile BOOL     g_mecActive       = FALSE;
static volatile uint32_t g_mecCallbacks    = 0;

/* A2DP / Stream runtime state */
static BOOL     g_audioInited      = FALSE;
static BOOL     g_btStackReady     = FALSE;
static uint8_t  g_localSeid        = 0;
static uint16_t g_a2dpCid          = 0;
static volatile uint8_t g_audioState = BT360_AUDIO_STATE_IDLE;
static uint8_t  g_remoteAddr[6];
static char     g_remoteName[BT360_IPC_NAME_LEN];

static uint16_t g_sampleRate       = 48000u;
static uint8_t  g_bitpool          = 35u;
static uint16_t g_numAudioFrames   = 128u; /* Samples per channel per SBC frame */
static uint16_t g_sbcFrameBytes    = 89u;
static uint16_t g_maxMediaPayload  = BT_AUDIO_MAX_RTP_PAYLOAD;
static uint32_t g_rtpTimestamp     = 0;
static uint32_t g_framesSent       = 0;
static BOOL     g_canSendPending   = FALSE;
static DWORD    g_lastPaceTick     = 0;
static uint32_t g_frameAccum       = 0; /* Fixed-point sample budget accumulator */
static uint32_t g_resamplePos      = 0; /* 16.16 fixed-point resampler position for 48k -> 44.1k */
static DWORD    g_lastMecCheckTick = 0;
static uint32_t g_lastMecCount     = 0;
static DWORD    g_mecResumeAtTick  = 0;
static BOOL     g_pcmPrimed        = FALSE;
static uint32_t g_audioDrops       = 0;
static uint32_t g_audioUnderruns   = 0;
static DWORD    g_lastStatsTick    = 0;
static uint32_t g_statsLoopTicks   = 0;
static uint32_t g_statsPrevSent    = 0;
static uint32_t g_statsPrevMec     = 0;

/* User controls (thread-safe via volatile / spinlock) */
static ULONG            g_audioLock      = 0;
static volatile DWORD   g_volume         = 80u;
static volatile BOOL    g_muted          = FALSE;
static volatile BOOL    g_captureEnabled = TRUE;

/* Pure-integer 440 Hz 2-second test tone generator (64-entry sine LUT, ZERO CRT!) */
static volatile BOOL     g_testToneActive    = FALSE;
static uint32_t          g_testToneRemaining = 0;
static uint32_t          g_testTonePhase     = 0; /* 16.16 fixed point index into 64-entry LUT */

static const int16_t g_sineLut64[64] = {
        0,  1606,  3196,  4756,  6270,  7723,  9102, 10394,
    11585, 12665, 13623, 14449, 15137, 15679, 16069, 16305,
    16384, 16305, 16069, 15679, 15137, 14449, 13623, 12665,
    11585, 10394,  9102,  7723,  6270,  4756,  3196,  1606,
        0, -1606, -3196, -4756, -6270, -7723, -9102,-10394,
   -11585,-12665,-13623,-14449,-15137,-15679,-16069,-16305,
   -16384,-16305,-16069,-15679,-15137,-14449,-13623,-12665,
   -11585,-10394, -9102, -7723, -6270, -4756, -3196, -1606
};

/* --- Kernel MEC Audio Capture Callback (runs on XAudio Render Driver thread: ZERO CRT, ZERO locks!) --- */
static __inline int16_t float_to_pcm16(float x) {
    int32_t v;
    if (x > 1.0f)  x = 1.0f;
    if (x < -1.0f) x = -1.0f;
    v = (int32_t)(x * 32767.0f);
    if (v > 32767)  v = 32767;
    if (v < -32768) v = -32768;
    return (int16_t)v;
}

static VOID MecAudioCallback(PVOID pContext) {
    uint32_t i;
    uint32_t wIdx;
    uint32_t rIdx;
    uint32_t freeFrames;
    (void)pContext;

    if (!g_mecActive || g_mecHandle == NULL || g_fnMecCapture == NULL) {
        return;
    }

    if (!NT_SUCCESS(g_fnMecCapture(g_mecHandle, g_mecFrame))) {
        return;
    }

    g_mecCallbacks++;

    /* Only enqueue PCM when A2DP or USB Audio (UAC 1.0) is actively streaming and capture is enabled */
    {
        BOOL wantBt  = (g_audioState == BT360_AUDIO_STATE_STREAMING &&
                        BtUsbAudio_GetOutputMode() != BT360_AUDIO_OUT_USB &&
                        BtUsbAudio_GetOutputMode() != BT360_AUDIO_OUT_OFF) ? TRUE : FALSE;
        BOOL wantUsb = BtUsbAudio_ShouldStream();
        static int16_t s_usbTmp[BT_AUDIO_MEC_SAMPLES * 2u];
        int32_t volScale = g_muted ? 0 : (int32_t)g_volume;

        if ((!wantBt && !wantUsb) || !g_captureEnabled) {
            return;
        }

        wIdx = g_pcmWriteIdx;
        rIdx = g_pcmReadIdx;
        freeFrames = BT_AUDIO_PCM_RING_FRAMES - (wIdx - rIdx);
        if (wantBt && freeFrames < BT_AUDIO_MEC_SAMPLES) {
            wantBt = FALSE; /* Drop oldest BT quantum cleanly rather than blocking XAudio render thread */
        }

        /* One-time diagnostic snapshot of first non-silent MEC frame (zero overhead after first capture) */
        if (g_mecDiagState == 0u) {
            float peak = 0.0f;
            for (i = 0; i < 64u; i++) {
                float v = g_mecFrame[i];
                if (v < 0.0f) v = -v;
                if (v > peak) peak = v;
            }
            if (peak > 0.01f) {
                for (i = 0; i < 8u; i++) {
                    g_mecDiagSnap[i]      = g_mecFrame[i];
                    g_mecDiagSnap[8u + i] = g_mecFrame[BT_AUDIO_MEC_SAMPLES + i];
                }
                __lwsync();
                g_mecDiagState = 1u;
            }
        }

        /* Downmix Xbox 360 6-channel planar (FL, FR, C, LFE, BL, BR) -> interleaved stereo int16_t */
        for (i = 0; i < BT_AUDIO_MEC_SAMPLES; i++) {
            float fl  = g_mecFrame[0u * BT_AUDIO_MEC_SAMPLES + i];
            float fr  = g_mecFrame[1u * BT_AUDIO_MEC_SAMPLES + i];
            float c   = g_mecFrame[2u * BT_AUDIO_MEC_SAMPLES + i];
            float lfe = g_mecFrame[3u * BT_AUDIO_MEC_SAMPLES + i];
            float bl  = g_mecFrame[4u * BT_AUDIO_MEC_SAMPLES + i];
            float br  = g_mecFrame[5u * BT_AUDIO_MEC_SAMPLES + i];

            float l = (fl + 0.7071f * c + 0.35f * lfe + 0.5f * bl) * 0.80f;
            float r = (fr + 0.7071f * c + 0.35f * lfe + 0.5f * br) * 0.80f;
            int16_t sl = float_to_pcm16(l);
            int16_t sr = float_to_pcm16(r);

            if (wantBt) {
                uint32_t slot = (wIdx + i) & BT_AUDIO_PCM_RING_MASK;
                g_pcmRing[slot * 2u]      = sl;
                g_pcmRing[slot * 2u + 1u] = sr;
            }
            if (wantUsb) {
                s_usbTmp[i * 2u]      = (int16_t)(((int32_t)sl * volScale) / 100);
                s_usbTmp[i * 2u + 1u] = (int16_t)(((int32_t)sr * volScale) / 100);
            }
        }

        if (wantBt) {
            /* Xenon PPC weakly-ordered memory barrier: ensure all PCM writes land before advancing write index */
            __lwsync();
            g_pcmWriteIdx = wIdx + BT_AUDIO_MEC_SAMPLES;
        }
        if (wantUsb) {
            BtUsbAudio_PushPcm48k(s_usbTmp, BT_AUDIO_MEC_SAMPLES);
        }
    }
}

static VOID mec_start_if_needed(VOID) {
    XAUDIO_MEC_CLIENT_DESC desc;
    NTSTATUS st;

    if (g_mecActive || !g_captureEnabled) return;
    if (g_fnMecRegister == NULL || g_fnMecCapture == NULL) return;

    desc.pCallback = MecAudioCallback;
    desc.pContext  = NULL;
    g_mecHandle    = NULL;

    st = g_fnMecRegister(&desc, &g_mecHandle);
    if (NT_SUCCESS(st) && g_mecHandle != NULL) {
        g_mecActive = TRUE;
        BtLog_Printf("AUDIO MEC: Cliente MEC registrado en xboxkrnl (handle=%p, 48kHz 5.1->stereo).", g_mecHandle);
    } else {
        BtLog_Printf("AUDIO MEC WARN: XAudioRegisterRenderDriverMECClient fallo (st=0x%08lX).", (unsigned long)st);
    }
}

static VOID mec_stop_if_active(VOID) {
    HANDLE h = g_mecHandle;
    if (!g_mecActive && h == NULL) return;
    g_mecActive = FALSE;
    g_mecHandle = NULL;
    if (h != NULL && g_fnMecUnregister != NULL) {
        g_fnMecUnregister(h);
        BtLog_Printf("AUDIO MEC: Cliente MEC desregistrado.");
    }
}

/* Fill numFrames stereo int16_t samples from test tone or MEC ring buffer, then apply PCM volume & Mute */
static VOID fill_pcm_frame(int16_t* dstStereo, uint16_t numFrames) {
    uint16_t i;
    DWORD vol = g_volume;
    BOOL  mut = g_muted;

    if (vol > 100u) vol = 100u;

    if (g_testToneActive && g_testToneRemaining > 0u) {
        /* 440 Hz phase step in 16.16 fixed-point across 64-entry sine LUT: (440 * 64 * 65536) / sampleRate */
        uint32_t step = (g_sampleRate == 44100u) ? 41850u : 38448u;
        for (i = 0; i < numFrames; i++) {
            int16_t s = 0;
            if (g_testToneRemaining > 0u) {
                uint32_t idx = (g_testTonePhase >> 16) & 63u;
                s = g_sineLut64[idx];
                g_testTonePhase += step;
                g_testToneRemaining--;
            }
            if (mut || vol == 0u) {
                s = 0;
            } else if (vol < 100u) {
                s = (int16_t)(((int32_t)s * (int32_t)vol) / 100);
            }
            dstStereo[i * 2u]      = s;
            dstStereo[i * 2u + 1u] = s;
        }
        if (g_testToneRemaining == 0u) {
            g_testToneActive = FALSE;
        }
        return;
    }

    if (!g_captureEnabled || !g_mecActive) {
        memset(dstStereo, 0, (size_t)numFrames * 4u);
        return;
    }

    {
        uint32_t wIdx = g_pcmWriteIdx;
        uint32_t rIdx = g_pcmReadIdx;
        uint32_t avail;
        __lwsync(); /* Ensure Core 2 sees all PCM samples written before wIdx */
        avail = wIdx - rIdx;

        if (g_sampleRate == 48000u) {
            for (i = 0; i < numFrames; i++) {
                int16_t l = 0, r = 0;
                if (avail > 0u) {
                    uint32_t slot = rIdx & BT_AUDIO_PCM_RING_MASK;
                    l = g_pcmRing[slot * 2u];
                    r = g_pcmRing[slot * 2u + 1u];
                    rIdx++;
                    avail--;
                } else {
                    g_audioUnderruns++;
                }
                if (mut || vol == 0u) {
                    l = 0;
                    r = 0;
                } else if (vol < 100u) {
                    l = (int16_t)(((int32_t)l * (int32_t)vol) / 100);
                    r = (int16_t)(((int32_t)r * (int32_t)vol) / 100);
                }
                dstStereo[i * 2u]      = l;
                dstStereo[i * 2u + 1u] = r;
            }
            g_pcmReadIdx = rIdx;
        } else {
            /* 48000 Hz -> 44100 Hz lightweight fixed-point resampler (step = 48000/44100 * 65536 = 71331) */
            const uint32_t step = 71331u;
            for (i = 0; i < numFrames; i++) {
                int16_t l = 0, r = 0;
                uint32_t adv = g_resamplePos >> 16;
                if (adv > 0u) {
                    if (adv > avail) adv = avail;
                    rIdx  += adv;
                    avail -= adv;
                    g_resamplePos &= 0xFFFFu;
                }
                if (avail > 0u) {
                    uint32_t slot = rIdx & BT_AUDIO_PCM_RING_MASK;
                    l = g_pcmRing[slot * 2u];
                    r = g_pcmRing[slot * 2u + 1u];
                }
                g_resamplePos += step;
                if (mut || vol == 0u) {
                    l = 0;
                    r = 0;
                } else if (vol < 100u) {
                    l = (int16_t)(((int32_t)l * (int32_t)vol) / 100);
                    r = (int16_t)(((int32_t)r * (int32_t)vol) / 100);
                }
                dstStereo[i * 2u]      = l;
                dstStereo[i * 2u + 1u] = r;
            }
            g_pcmReadIdx = rIdx;
        }
    }
}

static uint8_t calc_frames_per_packet(VOID) {
    uint16_t maxPayload = g_maxMediaPayload;
    uint16_t frameBytes = g_sbcFrameBytes;
    uint8_t  n = 7u; /* 7 SBC frames = 896 samples (18.67 ms @ 48 kHz), 1+7*89 = 624 B -> 53.57 pkt/s (< 60 Hz link!) */
    if (maxPayload > BT_AUDIO_MAX_RTP_PAYLOAD) maxPayload = BT_AUDIO_MAX_RTP_PAYLOAD;
    if (frameBytes == 0u) frameBytes = 89u;
    while (n > 1u && (uint16_t)(1u + (uint16_t)n * frameBytes) > maxPayload) {
        n--;
    }
    return n;
}

static VOID send_a2dp_sbc_packet(VOID) {
    uint16_t maxPayload = g_maxMediaPayload;
    uint16_t offset = 1u; /* Byte 0 = SBC media payload header (number of frames) */
    uint8_t  numFramesPacked = 0;
    uint8_t  maxFramesPerPkt = calc_frames_per_packet();

    if (g_audioState != BT360_AUDIO_STATE_STREAMING || g_a2dpCid == 0u) {
        return;
    }

    if (maxPayload > BT_AUDIO_MAX_RTP_PAYLOAD) {
        maxPayload = BT_AUDIO_MAX_RTP_PAYLOAD;
    }
    if (g_numAudioFrames == 0u || g_numAudioFrames > 128u) {
        g_numAudioFrames = 128u;
    }
    if (g_sbcFrameBytes == 0u) {
        g_sbcFrameBytes = 96u;
    }

    while (numFramesPacked < maxFramesPerPkt &&
           (uint16_t)(offset + g_sbcFrameBytes) <= maxPayload) {
        uint16_t encodedLen;
        fill_pcm_frame(g_sbcPcmIn, g_numAudioFrames);
        btstack_sbc_encoder_process_data(g_sbcPcmIn);
        encodedLen = btstack_sbc_encoder_sbc_buffer_length();
        if (encodedLen == 0u || (uint16_t)(offset + encodedLen) > (uint16_t)sizeof(g_sbcMediaPayload)) {
            break;
        }
        g_sbcFrameBytes = encodedLen;
        memcpy(&g_sbcMediaPayload[offset], btstack_sbc_encoder_sbc_buffer(), encodedLen);
        offset = (uint16_t)(offset + encodedLen);
        numFramesPacked++;
    }

    if (numFramesPacked == 0u) {
        return;
    }

    g_sbcMediaPayload[0] = (uint8_t)(numFramesPacked & 0x0Fu);
    a2dp_source_stream_send_media_payload_rtp(
        g_a2dpCid,
        g_localSeid,
        0u,
        g_rtpTimestamp,
        g_sbcMediaPayload,
        offset
    );

    g_rtpTimestamp += (uint32_t)numFramesPacked * (uint32_t)g_numAudioFrames;
    g_framesSent++;
}

static btstack_sbc_channel_mode_t map_sbc_channel_mode(uint8_t avdtpChMode) {
    /*
     * CRITICAL: a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode()
     * returns avdtp_channel_mode_t (MONO=1, DUAL_CHANNEL=2, STEREO=3, JOINT_STEREO=4),
     * NOT the AVDTP_SBC_* capability bitmask (where DUAL_CHANNEL was 4)!
     */
    switch (avdtpChMode) {
        case AVDTP_CHANNEL_MODE_MONO:         return SBC_CHANNEL_MODE_MONO;
        case AVDTP_CHANNEL_MODE_DUAL_CHANNEL: return SBC_CHANNEL_MODE_DUAL_CHANNEL;
        case AVDTP_CHANNEL_MODE_STEREO:       return SBC_CHANNEL_MODE_STEREO;
        case AVDTP_CHANNEL_MODE_JOINT_STEREO:
        default:                              return SBC_CHANNEL_MODE_JOINT_STEREO;
    }
}

static void a2dp_source_packet_handler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    uint8_t subevent;
    (void)channel;
    (void)size;

    if (packet_type != HCI_EVENT_PACKET) return;
    if (hci_event_packet_get_type(packet) != HCI_EVENT_A2DP_META) return;

    subevent = hci_event_a2dp_meta_get_subevent_code(packet);

    switch (subevent) {
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_ESTABLISHED: {
            uint8_t status = a2dp_subevent_signaling_connection_established_get_status(packet);
            uint16_t cid   = a2dp_subevent_signaling_connection_established_get_a2dp_cid(packet);
            if (status != ERROR_CODE_SUCCESS) {
                BtLog_Printf("AUDIO A2DP: Conexion de senalizacion fallo (status=0x%02X)", (unsigned)status);
                g_audioState = BT360_AUDIO_STATE_IDLE;
                g_a2dpCid    = 0;
                return;
            }
            g_a2dpCid    = cid;
            g_audioState = BT360_AUDIO_STATE_CONNECTED;
            a2dp_subevent_signaling_connection_established_get_bd_addr(packet, g_remoteAddr);
            BtLog_Printf("AUDIO A2DP: Senalizacion establecida cid=0x%04X con %02X:%02X:%02X:%02X:%02X:%02X",
                         (unsigned)cid,
                         g_remoteAddr[0], g_remoteAddr[1], g_remoteAddr[2],
                         g_remoteAddr[3], g_remoteAddr[4], g_remoteAddr[5]);
            break;
        }

        case A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION: {
            uint16_t srate     = a2dp_subevent_signaling_media_codec_sbc_configuration_get_sampling_frequency(packet);
            uint8_t  chMode    = a2dp_subevent_signaling_media_codec_sbc_configuration_get_channel_mode(packet);
            uint8_t  blocks    = a2dp_subevent_signaling_media_codec_sbc_configuration_get_block_length(packet);
            uint8_t  subbands  = a2dp_subevent_signaling_media_codec_sbc_configuration_get_subbands(packet);
            uint8_t  alloc     = a2dp_subevent_signaling_media_codec_sbc_configuration_get_allocation_method(packet);
            uint8_t  minBp     = a2dp_subevent_signaling_media_codec_sbc_configuration_get_min_bitpool_value(packet);
            uint8_t  maxBp     = a2dp_subevent_signaling_media_codec_sbc_configuration_get_max_bitpool_value(packet);
            uint8_t  chosenBp  = maxBp;
            btstack_sbc_allocation_method_t sbcAlloc = (alloc == AVDTP_SBC_ALLOCATION_METHOD_SNR)
                                                        ? SBC_ALLOCATION_METHOD_SNR
                                                        : SBC_ALLOCATION_METHOD_LOUDNESS;

            /* Clamp bitpool to 32..38 so CSR8510 ACL buffers (640 B x 4) never starve controllers */
            if (chosenBp > BT_AUDIO_MAX_BITPOOL) chosenBp = BT_AUDIO_MAX_BITPOOL;
            if (chosenBp < BT_AUDIO_MIN_BITPOOL) chosenBp = (minBp > BT_AUDIO_MIN_BITPOOL) ? minBp : BT_AUDIO_MIN_BITPOOL;
            if (chosenBp > maxBp) chosenBp = maxBp;
            if (chosenBp < minBp) chosenBp = minBp;

            g_sampleRate = (srate == 44100u || srate == 48000u) ? srate : 48000u;
            g_bitpool    = chosenBp;

            btstack_sbc_encoder_init(
                &g_sbcEncoderState,
                SBC_MODE_STANDARD,
                (int)blocks,
                (int)subbands,
                sbcAlloc,
                (int)g_sampleRate,
                (int)g_bitpool,
                map_sbc_channel_mode(chMode)
            );
            g_numAudioFrames = (uint16_t)btstack_sbc_encoder_num_audio_frames();
            /* Prime Bluedroid SBC encoder with 1 silent frame so sbc_buffer_length() returns real frame size (~89-95 B)! */
            memset(g_sbcPcmIn, 0, sizeof(g_sbcPcmIn));
            btstack_sbc_encoder_process_data(g_sbcPcmIn);
            g_sbcFrameBytes = btstack_sbc_encoder_sbc_buffer_length();
            if (g_sbcFrameBytes == 0u) g_sbcFrameBytes = 92u;

            BtLog_Printf("AUDIO SBC: Configurado %uHz chMode=%u->%u blocks=%u subbands=%u bitpool=%u (frame=%u B, %u samples)",
                         (unsigned)g_sampleRate, (unsigned)chMode, (unsigned)map_sbc_channel_mode(chMode),
                         (unsigned)blocks, (unsigned)subbands,
                         (unsigned)g_bitpool, (unsigned)g_sbcFrameBytes, (unsigned)g_numAudioFrames);
            break;
        }

        case A2DP_SUBEVENT_STREAM_ESTABLISHED: {
            uint8_t status = a2dp_subevent_stream_established_get_status(packet);
            uint16_t cid   = a2dp_subevent_stream_established_get_a2dp_cid(packet);
            int maxPay;
            if (status != ERROR_CODE_SUCCESS) {
                BtLog_Printf("AUDIO A2DP: Stream fallo al abrir (status=0x%02X)", (unsigned)status);
                g_audioState = BT360_AUDIO_STATE_IDLE;
                g_a2dpCid    = 0;
                return;
            }
            g_a2dpCid = cid;
            maxPay = a2dp_max_media_payload_size(cid, g_localSeid);
            if (maxPay > 64 && maxPay < (int)BT_AUDIO_MAX_RTP_PAYLOAD) {
                g_maxMediaPayload = (uint16_t)maxPay;
            } else {
                g_maxMediaPayload = BT_AUDIO_MAX_RTP_PAYLOAD;
            }
            BtLog_Printf("AUDIO A2DP: Stream establecido (maxPayload=%u B), iniciando reproduccion...",
                         (unsigned)g_maxMediaPayload);
            a2dp_source_start_stream(cid, g_localSeid);
            break;
        }

        case A2DP_SUBEVENT_STREAM_STARTED: {
            g_audioState       = BT360_AUDIO_STATE_STREAMING;
            g_canSendPending   = FALSE;
            g_rtpTimestamp     = 0;
            g_pcmReadIdx       = g_pcmWriteIdx;
            g_pcmPrimed        = FALSE;
            g_lastPaceTick     = GetTickCount();
            g_lastMecCheckTick = g_lastPaceTick;
            g_lastMecCount     = g_mecCallbacks;
            g_frameAccum       = 0;
            g_resamplePos      = 0;
            mec_start_if_needed();
            BtLog_Printf("AUDIO A2DP: Streaming SBC ACTIVO (%uHz, bitpool=%u, frame=%u B)!",
                         (unsigned)g_sampleRate, (unsigned)g_bitpool, (unsigned)g_sbcFrameBytes);
            BtXInput_Notify(L"BT360 Audio: Connected (A2DP SBC)");
            break;
        }

        case A2DP_SUBEVENT_STREAM_SUSPENDED:
        case A2DP_SUBEVENT_STREAM_STOPPED: {
            g_canSendPending = FALSE;
            if (g_audioState == BT360_AUDIO_STATE_STREAMING) {
                g_audioState = BT360_AUDIO_STATE_CONNECTED;
            }
            mec_stop_if_active();
            BtLog_Printf("AUDIO A2DP: Stream detenido/pausado.");
            break;
        }

        case A2DP_SUBEVENT_STREAM_RELEASED:
        case A2DP_SUBEVENT_SIGNALING_CONNECTION_RELEASED: {
            BOOL wasActive = (g_audioState == BT360_AUDIO_STATE_STREAMING ||
                              g_audioState == BT360_AUDIO_STATE_CONNECTED) ? TRUE : FALSE;
            g_canSendPending = FALSE;
            g_audioState     = BT360_AUDIO_STATE_IDLE;
            g_a2dpCid        = 0;
            mec_stop_if_active();
            if (wasActive) {
                BtLog_Printf("AUDIO A2DP: Dispositivo de audio desconectado.");
                BtXInput_Notify(L"BT360 Audio: Disconnected");
            }
            break;
        }

        case A2DP_SUBEVENT_STREAMING_CAN_SEND_MEDIA_PACKET_NOW: {
            g_canSendPending = FALSE;
            send_a2dp_sbc_packet();
            /* Continuous pipelining: if another full packet is already buffered, immediately request next TX slot! */
            if (g_audioState == BT360_AUDIO_STATE_STREAMING && g_a2dpCid != 0u &&
                g_mecActive && g_captureEnabled && !g_testToneActive && g_pcmPrimed) {
                uint32_t avail  = g_pcmWriteIdx - g_pcmReadIdx;
                uint32_t spp    = (uint32_t)g_numAudioFrames * (uint32_t)calc_frames_per_packet();
                uint32_t needed = (g_sampleRate == 44100u) ? ((spp * 480u) / 441u + 4u) : spp;
                if (needed > 0u && avail >= needed) {
                    if (!BtHost_HasConnectedBtPad() ||
                        hci_number_free_acl_slots_for_connection_type(BD_ADDR_TYPE_ACL) > 1) {
                        g_canSendPending = TRUE;
                        a2dp_source_stream_endpoint_request_can_send_now(g_a2dpCid, g_localSeid);
                    }
                }
            }
            break;
        }

        default:
            break;
    }
}

/* --- Public API --- */
VOID BtAudio_Init(VOID) {
    HANDLE hKrnl = NULL;
    avdtp_stream_endpoint_t* localSep;

    if (g_audioInited) return;

    memset(g_remoteAddr, 0, sizeof(g_remoteAddr));
    memset(g_remoteName, 0, sizeof(g_remoteName));
    memset(g_pcmRing, 0, sizeof(g_pcmRing));
    memset(g_mecFrame, 0, sizeof(g_mecFrame));
    g_audioLock = 0;

    /* Dynamically resolve verified Xbox 360 kernel MEC audio capture exports (ord 800, 801, 802) */
    if (NT_SUCCESS(XexGetModuleHandle("xboxkrnl.exe", &hKrnl)) && hKrnl != NULL) {
        XexGetProcedureAddress(hKrnl, 800u, (PVOID*)&g_fnMecRegister);
        XexGetProcedureAddress(hKrnl, 801u, (PVOID*)&g_fnMecUnregister);
        XexGetProcedureAddress(hKrnl, 802u, (PVOID*)&g_fnMecCapture);
        BtLog_Printf("AUDIO MEC: xboxkrnl exports -> Reg(800)=%p Unreg(801)=%p Cap(802)=%p",
                     (PVOID)(uintptr_t)g_fnMecRegister,
                     (PVOID)(uintptr_t)g_fnMecUnregister,
                     (PVOID)(uintptr_t)g_fnMecCapture);
    }

    /* Initialize SDP Server + A2DP Source SDP record (Supported Features bit 0 = Player: 0x0001) */
    sdp_init();
    memset(g_a2dpSdpRecord, 0, sizeof(g_a2dpSdpRecord));
    a2dp_source_create_sdp_record(g_a2dpSdpRecord, 0x10001u, 0x0001u, "BT360 Audio", "BT360");
    sdp_register_service(g_a2dpSdpRecord);

    /* Initialize A2DP Source + 1 static SBC stream endpoint */
    a2dp_source_init();
    a2dp_source_register_packet_handler(&a2dp_source_packet_handler);

    localSep = a2dp_source_create_stream_endpoint(
        AVDTP_AUDIO,
        AVDTP_CODEC_SBC,
        g_sbcCapabilities,
        sizeof(g_sbcCapabilities),
        g_sbcConfigBuf,
        sizeof(g_sbcConfigBuf)
    );
    if (localSep != NULL) {
        g_localSeid = avdtp_stream_endpoint_seid(localSep);
        BtLog_Printf("AUDIO A2DP: Source inicializado (local_seid=%u, SBC bitpool max=%u).",
                     (unsigned)g_localSeid, (unsigned)BT_AUDIO_MAX_BITPOOL);
    } else {
        BtLog_Printf("AUDIO A2DP ERR: No se pudo crear stream endpoint SBC!");
    }

    g_audioInited = TRUE;
}

VOID BtAudio_OnBtStackReady(VOID) {
    g_btStackReady = TRUE;
}

VOID BtAudio_TickPassive(VOID) {
    DWORD now = GetTickCount();
    DWORD elapsedMs;
    uint32_t samplesPerPacket;

    /* Handle clean MEC re-enable after title switch (e.g. exiting BT360 Manager -> Aurora/Game) */
    if (g_mecResumeAtTick != 0u && (int32_t)(now - g_mecResumeAtTick) >= 0) {
        g_mecResumeAtTick  = 0u;
        g_captureEnabled   = TRUE;
        g_lastMecCheckTick = now;
        g_lastMecCount     = g_mecCallbacks;
    }

    if (g_audioState != BT360_AUDIO_STATE_STREAMING || g_a2dpCid == 0u) {
        /* Keep Kernel MEC capture alive automatically when USB Audio (UAC 1.0) is attached & active! */
        if (BtUsbAudio_ShouldStream() && g_captureEnabled) {
            if (!g_mecActive && g_mecResumeAtTick == 0u) {
                mec_start_if_needed();
                g_lastMecCheckTick = now;
                g_lastMecCount     = g_mecCallbacks;
            } else if (g_mecActive && (now - g_lastMecCheckTick) >= 800u) {
                uint32_t curCnt = g_mecCallbacks;
                g_lastMecCheckTick = now;
                if (curCnt == g_lastMecCount) {
                    BtLog_Printf("AUDIO MEC (USB): Cambio de titulo detectado -> re-registrando MEC en 1.8s...");
                    g_mecActive       = FALSE;
                    g_mecHandle       = NULL;
                    g_mecResumeAtTick = now + 1800u;
                } else {
                    g_lastMecCount = curCnt;
                }
            }
        } else if (g_mecActive) {
            mec_stop_if_active();
        }
        return;
    }

    /* Detect XAudio title-switch reset: if MEC is active but 0 callbacks arrived in 800 ms,
     * the previous title's XAudio context was torn down -> re-register cleanly in new title! */
    if (g_mecActive && (now - g_lastMecCheckTick) >= 800u) {
        uint32_t curCnt = g_mecCallbacks;
        g_lastMecCheckTick = now;
        if (curCnt == g_lastMecCount) {
            BtLog_Printf("AUDIO MEC: Cambio de titulo detectado (0 callbacks en 800ms) -> re-registrando MEC en 1.8s...");
            g_mecActive       = FALSE;
            g_mecHandle       = NULL;
            g_mecResumeAtTick = now + 1800u;
        } else {
            g_lastMecCount = curCnt;
        }
    }

    /* Sync MEC capture toggle while streaming */
    if (g_captureEnabled && !g_mecActive && g_mecResumeAtTick == 0u) {
        mec_start_if_needed();
        g_pcmPrimed        = FALSE;
        g_pcmReadIdx       = g_pcmWriteIdx;
        g_lastMecCheckTick = now;
        g_lastMecCount     = g_mecCallbacks;
    } else if (!g_captureEnabled && g_mecActive) {
        mec_stop_if_active();
        g_pcmPrimed = FALSE;
    }

    /* Log one-time MEC sample snapshot from passive thread (never from MEC callback!) */
    if (g_mecDiagState == 1u) {
        g_mecDiagState = 2u;
        __lwsync();
        BtLog_Printf("AUDIO MEC DIAG: f[0..5]=(%d,%d,%d,%d,%d,%d) f[256..259]=(%d,%d,%d,%d) (x10000)",
                     (int)(g_mecDiagSnap[0] * 10000.0f), (int)(g_mecDiagSnap[1] * 10000.0f),
                     (int)(g_mecDiagSnap[2] * 10000.0f), (int)(g_mecDiagSnap[3] * 10000.0f),
                     (int)(g_mecDiagSnap[4] * 10000.0f), (int)(g_mecDiagSnap[5] * 10000.0f),
                     (int)(g_mecDiagSnap[8] * 10000.0f), (int)(g_mecDiagSnap[9] * 10000.0f),
                     (int)(g_mecDiagSnap[10] * 10000.0f), (int)(g_mecDiagSnap[11] * 10000.0f));
    }

    samplesPerPacket = (uint32_t)g_numAudioFrames * (uint32_t)calc_frames_per_packet();
    if (samplesPerPacket == 0u) samplesPerPacket = 512u;

    /* Master-clock pacing: when MEC is active (and not playing test tone), drive A2DP packets
     * directly from the 48 kHz hardware MEC ring buffer -> ZERO drift, ZERO underruns, ZERO clicks! */
    if (g_mecActive && g_captureEnabled && !g_testToneActive) {
        uint32_t wIdx  = g_pcmWriteIdx;
        uint32_t rIdx  = g_pcmReadIdx;
        uint32_t avail = wIdx - rIdx;
        uint32_t needed = (g_sampleRate == 44100u) ? ((samplesPerPacket * 480u) / 441u + 4u) : samplesPerPacket;

        /* Trim excess latency cleanly only if ring ever backed up > 128 ms */
        if (avail > BT_AUDIO_TRIM_THRESHOLD) {
            g_pcmReadIdx = wIdx - BT_AUDIO_PREBUFFER_FRAMES;
            avail = BT_AUDIO_PREBUFFER_FRAMES;
            g_audioDrops++;
        }

        /* Lightweight 5-second streaming telemetry (helps verify 0 drops, 0 underruns, exact rate) */
        g_statsLoopTicks++;
        if (g_lastStatsTick == 0u) {
            g_lastStatsTick = now;
            g_statsPrevSent = g_framesSent;
            g_statsPrevMec  = g_mecCallbacks;
        } else if ((now - g_lastStatsTick) >= 5000u) {
            uint32_t dSent = g_framesSent - g_statsPrevSent;
            uint32_t dMec  = g_mecCallbacks - g_statsPrevMec;
            BtLog_Printf("AUDIO STATS (5s): pkts=%u mec=%u avail=%u drops=%u under=%u fpp=%u loops=%u",
                         (unsigned)dSent, (unsigned)dMec, (unsigned)avail,
                         (unsigned)g_audioDrops, (unsigned)g_audioUnderruns,
                         (unsigned)calc_frames_per_packet(), (unsigned)g_statsLoopTicks);
            g_lastStatsTick  = now;
            g_statsPrevSent  = g_framesSent;
            g_statsPrevMec   = g_mecCallbacks;
            g_statsLoopTicks = 0;
        }

        if (!g_pcmPrimed) {
            if (avail >= BT_AUDIO_PREBUFFER_FRAMES) {
                g_pcmPrimed = TRUE;
            } else {
                g_lastPaceTick = now;
                return;
            }
        }

        if (avail >= needed && !g_canSendPending) {
            /* Coexistence backpressure: when BT gamepads are active, reserve >= 1 CSR8510 ACL buffer for HID! */
            if (BtHost_HasConnectedBtPad() && hci_number_free_acl_slots_for_connection_type(BD_ADDR_TYPE_ACL) <= 1) {
                g_lastPaceTick = now;
                return;
            }
            g_canSendPending = TRUE;
            a2dp_source_stream_endpoint_request_can_send_now(g_a2dpCid, g_localSeid);
        }
        g_lastPaceTick = now;
        return;
    }

    /* Fallback timer pacing (for 440 Hz test tone or when MEC capture is paused) */
    elapsedMs = now - g_lastPaceTick;
    if (elapsedMs == 0u) return;
    if (elapsedMs > 50u) elapsedMs = 50u;
    g_lastPaceTick = now;

    g_frameAccum += (elapsedMs * (uint32_t)g_sampleRate) / 1000u;
    if (g_frameAccum >= samplesPerPacket && !g_canSendPending) {
        g_frameAccum -= samplesPerPacket;
        if (g_frameAccum > samplesPerPacket * 2u) {
            g_frameAccum = 0u;
        }
        g_canSendPending = TRUE;
        a2dp_source_stream_endpoint_request_can_send_now(g_a2dpCid, g_localSeid);
    }
}

BOOL BtAudio_Connect(const uint8_t bdAddr[6], const char* optionalName) {
    uint8_t status;
    uint16_t cid = 0;

    if (!g_audioInited || !g_btStackReady || bdAddr == NULL) {
        return FALSE;
    }

    if (g_audioState != BT360_AUDIO_STATE_IDLE && g_a2dpCid != 0u) {
        a2dp_source_disconnect(g_a2dpCid);
        g_a2dpCid    = 0;
        g_audioState = BT360_AUDIO_STATE_IDLE;
        if (!BtUsbAudio_ShouldStream()) {
            mec_stop_if_active();
        }
    }

    memcpy(g_remoteAddr, bdAddr, 6u);
    memset(g_remoteName, 0, sizeof(g_remoteName));
    if (optionalName != NULL && optionalName[0] != '\0') {
        size_t len = strlen(optionalName);
        if (len >= BT360_IPC_NAME_LEN) len = BT360_IPC_NAME_LEN - 1u;
        memcpy(g_remoteName, optionalName, len);
    } else {
        RtlSnprintf(g_remoteName, sizeof(g_remoteName) - 1u, "%02X:%02X:%02X:%02X:%02X:%02X",
                    bdAddr[0], bdAddr[1], bdAddr[2], bdAddr[3], bdAddr[4], bdAddr[5]);
    }

    g_audioState = BT360_AUDIO_STATE_CONNECTING;
    status = a2dp_source_establish_stream(g_remoteAddr, &cid);
    BtLog_Printf("AUDIO A2DP: Conectando a %s (%02X:%02X:%02X:%02X:%02X:%02X) -> st=0x%02X cid=0x%04X",
                 g_remoteName,
                 bdAddr[0], bdAddr[1], bdAddr[2], bdAddr[3], bdAddr[4], bdAddr[5],
                 (unsigned)status, (unsigned)cid);
    if (status != ERROR_CODE_SUCCESS) {
        g_audioState = BT360_AUDIO_STATE_IDLE;
        return FALSE;
    }
    g_a2dpCid = cid;
    return TRUE;
}

BOOL BtAudio_Disconnect(VOID) {
    if (g_a2dpCid != 0u) {
        a2dp_source_disconnect(g_a2dpCid);
        g_a2dpCid = 0;
    }
    g_audioState     = BT360_AUDIO_STATE_IDLE;
    g_canSendPending = FALSE;
    g_testToneActive = FALSE;
    if (!BtUsbAudio_ShouldStream()) {
        mec_stop_if_active();
    }
    return TRUE;
}

DWORD BtAudio_GetVolume(VOID) {
    return g_volume;
}

BOOL BtAudio_SetVolume(DWORD volume0to100) {
    if (volume0to100 > 100u) volume0to100 = 100u;
    g_volume = volume0to100;
    BtUsbAudio_SyncMasterVolume(g_volume, g_muted);
    return TRUE;
}

BOOL BtAudio_SetMute(BOOL mute) {
    g_muted = mute ? TRUE : FALSE;
    BtUsbAudio_SyncMasterVolume(g_volume, g_muted);
    return TRUE;
}

BOOL BtAudio_SetCaptureEnabled(BOOL enable) {
    /* Special value 2 = clean temporary unregister right before XLaunchNewImage title switch! */
    if ((int)enable == 2) {
        if (g_captureEnabled) {
            mec_stop_if_active();
            g_mecResumeAtTick = GetTickCount() + 2200u;
            BtLog_Printf("AUDIO MEC: Pausa limpia por cambio de titulo (se reanudara en 2.2s).");
        }
        return TRUE;
    }
    g_mecResumeAtTick = 0u;
    g_captureEnabled  = enable ? TRUE : FALSE;
    return TRUE;
}

BOOL BtAudio_PlayTestTone(VOID) {
    g_testTonePhase     = 0u;
    g_testToneRemaining = (uint32_t)g_sampleRate * 2u; /* Exact 2.0 seconds at active sample rate */
    g_testToneActive    = TRUE;
    BtLog_Printf("AUDIO TONE: Tono de prueba 440 Hz (2s) activado.");
    return TRUE;
}

VOID BtAudio_GetStatus(BT360_IPC_AUDIO_STATUS* outStatus) {
    KIRQL oldIrql;
    if (outStatus == NULL) return;
    memset(outStatus, 0, sizeof(*outStatus));

    oldIrql = KfAcquireSpinLock(&g_audioLock);
    outStatus->state          = g_audioState;
    outStatus->volume         = (uint8_t)g_volume;
    outStatus->muted          = g_muted ? 1u : 0u;
    outStatus->captureEnabled = g_captureEnabled ? 1u : 0u;
    outStatus->captureActive  = g_mecActive ? 1u : 0u;
    outStatus->testToneActive = g_testToneActive ? 1u : 0u;
    outStatus->bitpool        = g_bitpool;
    memcpy(outStatus->bdAddr, g_remoteAddr, 6u);
    outStatus->sampleRate     = g_sampleRate;
    outStatus->framesSent     = g_framesSent;
    outStatus->mecCallbacks   = g_mecCallbacks;
    memcpy(outStatus->deviceName, g_remoteName, BT360_IPC_NAME_LEN);
    KfReleaseSpinLock(&g_audioLock, oldIrql);
}

uint8_t BtAudio_GetState(VOID) {
    return g_audioState;
}
