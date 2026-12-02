#include "bt360_usb_audio.h"
#include "bt360_xinput.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include <string.h>

/*
 * BT360 Universal USB Audio Class 1.0 (UAC1) Output + Mic Control Driver:
 * - 100% static memory, ZERO CRT in DISPATCH_LEVEL / DPC / USB callbacks.
 * - Reads full USB Configuration Descriptor via EP0 to discover:
 *     * AudioControl (01/01) Feature Unit IDs for Playback (Out) and Microphone (In)
 *     * AudioStreaming (01/02) Playback Alt-Setting (16/24-bit, 1/2ch, 48/44.1 kHz)
 *     * CS_ENDPOINT Sampling Frequency Control support
 * - Unmutes & sets hardware volume on Playback Feature Unit (fixes silent headsets like Haylou S40).
 * - Streams 4 ms OHCI ITDs via UsbdQueueIsochTransfer (ord 895) with strict inFlight==0 teardown.
 */
#define UAC_FRAMES_PER_ITD   4u
#define UAC_MAX_PKT_BYTES    384u  /* Up to 48 samples * 2ch * 3B (24-bit) = 288 B (+margin) */
#define UAC_MAX_ITD_BYTES    (UAC_MAX_PKT_BYTES * UAC_FRAMES_PER_ITD)
#define UAC_RING_BYTES       16384u
#define UAC_DMA_SLOTS        2u
#define UAC_CFG_BUF_SIZE     1024u

static __inline USHORT uac_bswap16(USHORT v) {
    return (USHORT)((v >> 8) | (v << 8));
}

typedef enum _UAC_INIT_STEP {
    UAC_STEP_IDLE = 0,
    UAC_STEP_GET_CFG_HDR,
    UAC_STEP_GET_CFG_FULL,
    UAC_STEP_SET_CONFIG,
    UAC_STEP_SET_INTERFACE,
    UAC_STEP_SET_RATE,
    UAC_STEP_UNMUTE_OUT,
    UAC_STEP_SET_VOL_OUT,
    UAC_STEP_READY
} UAC_INIT_STEP;

typedef struct _BT_UAC_CTX {
    volatile BOOL  attached;
    volatile BOOL  ready;
    volatile BOOL  removing;
    volatile BOOL  closeInProgress;
    volatile LONG  inFlight;
    BYTE           closeStage; /* 0=isoch, 1=ep0 */

    PVOID          device;
    USHORT         vid;
    USHORT         pid;
    BYTE           matchedIfNum;

    /* Parsed UAC 1.0 topology */
    BYTE           acIfNum;
    BYTE           outFeatureUnitId;
    BYTE           micFeatureUnitId;
    BOOL           hasMic;

    BYTE           outIfNum;
    BYTE           outAltSetting;
    BYTE           isochOutAddr;
    USHORT         isochMaxPkt;
    USHORT         sampleRate;    /* 48000 or 44100 */
    BYTE           channels;      /* 1 or 2 */
    BYTE           subframeSize;  /* 2 (16-bit) or 3 (24-bit) */
    BYTE           bitResolution; /* 16 or 24 */
    BOOL           supportsFreqCtrl;
    USHORT         packetBytes;   /* bytes per 1 ms USB frame */
    USHORT         frameLens[UAC_FRAMES_PER_ITD];

    BOOL           ep0Open;
    BOOL           isochOpen;
    volatile BOOL  ctrlBusy;
    volatile BOOL  isochBusy[UAC_DMA_SLOTS];

    /* Runtime EP0 Feature Unit update flags (run safely on CPU 2 DPC) */
    volatile BOOL  needSyncOutHw;
    volatile BOOL  needSyncMicHw;
    BYTE           runtimeCtrlStage; /* 0=idle, 1=outMute, 2=outVol, 3=micMute, 4=micVol */

    UAC_INIT_STEP  initStep;
    USB_CONTROL_TRB ctrlTrb;
    USB_ISOCH_TRB  isochTrb[UAC_DMA_SLOTS];
    USB_TRB        isochCloseTrb;
    USB_TRB        ep0CloseTrb;

    volatile BOOL  needNotifyAttach;
    volatile BOOL  needNotifyDetach;
    volatile ULONG packetsSent;
    ULONG          firstIsochLogs;
} BT_UAC_CTX;

__declspec(align(128)) static uint8_t g_uacCtrlBuf[16];
__declspec(align(128)) static uint8_t g_uacCfgBuf[UAC_CFG_BUF_SIZE];
__declspec(align(128)) static uint8_t g_uacDmaBuf[UAC_DMA_SLOTS][UAC_MAX_ITD_BYTES];

/* Static PCM ring buffer (PASSIVE/MEC -> CPU 2 Isoch OUT) */
static uint8_t        g_uacRing[UAC_RING_BYTES];
static volatile ULONG g_uacRingHead = 0;
static volatile ULONG g_uacRingTail = 0;
static ULONG          g_uacLock     = 0;

static BT_UAC_CTX       g_uac;
static KDPC_K           g_uacDpc;
static BOOL             g_uacDpcInit  = FALSE;
static volatile uint8_t g_outputMode  = BT360_AUDIO_OUT_AUTO;
static volatile DWORD   g_masterVol   = 80u;
static volatile BOOL    g_masterMuted = FALSE;
static volatile DWORD   g_micVol      = 80u;
static volatile BOOL    g_micMuted    = FALSE;

/* Static table of VID:PIDs observed with USB Audio Class (0x01) interfaces */
#define UAC_KNOWN_DEV_CAP 8u
static USHORT g_uacKnownVid[UAC_KNOWN_DEV_CAP];
static USHORT g_uacKnownPid[UAC_KNOWN_DEV_CAP];
static ULONG  g_uacKnownCount = 0;

VOID BtUsbAudio_RememberAudioVidPid(USHORT vid, USHORT pid) {
    ULONG i;
    if (vid == 0u && pid == 0u) return;
    for (i = 0; i < g_uacKnownCount; i++) {
        if (g_uacKnownVid[i] == vid && g_uacKnownPid[i] == pid) return;
    }
    if (g_uacKnownCount < UAC_KNOWN_DEV_CAP) {
        g_uacKnownVid[g_uacKnownCount] = vid;
        g_uacKnownPid[g_uacKnownCount] = pid;
        g_uacKnownCount++;
    } else {
        g_uacKnownVid[0] = vid;
        g_uacKnownPid[0] = pid;
    }
}

BOOL BtUsbAudio_IsKnownAudioDevice(USHORT vid, USHORT pid) {
    ULONG i;
    for (i = 0; i < g_uacKnownCount; i++) {
        if (g_uacKnownVid[i] == vid && g_uacKnownPid[i] == pid) return TRUE;
    }
    return FALSE;
}

static VOID OnUacCtrlComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnUacIsochComplete(PUSB_ISOCH_TRB Trb, NTSTATUS Status, const USHORT* ActualLengths, const BYTE* FrameStatuses);
static VOID OnUacCloseComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID uac_try_begin_close_if_idle(VOID);

static VOID uac_submit_ctrl(BYTE reqType, BYTE req, USHORT val, USHORT idx, USHORT len, PVOID buf) {
    if (g_uac.removing || !g_uac.attached || !g_uac.ep0Open || g_uac.ctrlBusy) return;
    g_uac.ctrlTrb.trb.callback      = OnUacCtrlComplete;
    g_uac.ctrlTrb.trb.savedEndpoint = g_uac.ctrlTrb.trb.endpoint;
    g_uac.ctrlTrb.trb.flags         = 1;
    g_uac.ctrlTrb.trb.buffer        = buf;
    g_uac.ctrlTrb.trb.length        = len;
    g_uac.ctrlTrb.setupPacket.bmRequestType = reqType;
    g_uac.ctrlTrb.setupPacket.bRequest      = req;
    g_uac.ctrlTrb.setupPacket.wValue        = uac_bswap16(val);
    g_uac.ctrlTrb.setupPacket.wIndex        = uac_bswap16(idx);
    g_uac.ctrlTrb.setupPacket.wLength       = uac_bswap16(len);
    g_uac.ctrlBusy = TRUE;
    g_uac.inFlight++;
    UsbdQueueAsyncTransfer(g_uac.device, &g_uac.ctrlTrb.trb);
}

/* Convert 0..100% into UAC 1.0 signed 8.8 dB volume (-48 dB .. 0 dB) */
static int16_t pct_to_uac_db(DWORD pct) {
    int32_t db;
    if (pct >= 100u) return 0;
    if (pct == 0u)   return (int16_t)-32768; /* UAC 1.0 silence (0x8000) */
    db = -((int32_t)(100u - pct) * 48 * 256) / 100;
    return (int16_t)db;
}

/* Parse full USB Configuration Descriptor (UAC 1.0 AudioControl + AudioStreaming) */
static BOOL uac_parse_config_descriptor(const uint8_t* buf, ULONG totalLen) {
    ULONG off = 0;
    BYTE curIfNum = 0, curAlt = 0, curClass = 0, curSub = 0;
    BOOL curPcm = FALSE;
    BYTE curCh = 2, curSubframe = 2, curBits = 16;
    USHORT curRate = 0;
    BYTE curEpAddr = 0;
    USHORT curEpMaxPkt = 0;
    BOOL curIsOut = FALSE;
    int  bestScore = -1;

    /* Simple UAC1 AC topology tracking (up to 8 terminals/units) */
    BYTE micItIds[8];
    ULONG micItCnt = 0;
    BYTE outOtSrcIds[8];
    ULONG outOtCnt = 0;
    BYTE fuIds[8];
    BYTE fuSrcIds[8];
    ULONG fuCnt = 0;
    ULONG i, j;

    g_uac.acIfNum          = 0;
    g_uac.outFeatureUnitId = 0;
    g_uac.micFeatureUnitId = 0;
    g_uac.hasMic           = FALSE;
    g_uac.outIfNum         = g_uac.matchedIfNum;
    g_uac.outAltSetting    = 0;
    g_uac.isochOutAddr     = 0;
    g_uac.isochMaxPkt      = 0;
    g_uac.sampleRate       = 48000u;
    g_uac.channels         = 2u;
    g_uac.subframeSize     = 2u;
    g_uac.bitResolution    = 16u;
    g_uac.supportsFreqCtrl = FALSE;

    while (off + 2u <= totalLen) {
        BYTE bLen  = buf[off];
        BYTE bType = buf[off + 1u];
        if (bLen < 2u || off + bLen > totalLen) break;

        if (bType == 0x04u && bLen >= 9u) {
            /* Standard Interface Descriptor */
            curIfNum    = buf[off + 2u];
            curAlt      = buf[off + 3u];
            curClass    = buf[off + 5u];
            curSub      = buf[off + 6u];
            curPcm      = FALSE;
            curCh       = 2;
            curSubframe = 2;
            curBits     = 16;
            curRate     = 0;
            curEpAddr   = 0;
            curEpMaxPkt = 0;
            curIsOut    = FALSE;
            if (curClass == 0x01u && curSub == 0x01u) {
                g_uac.acIfNum = curIfNum;
            }
        } else if (bType == 0x24u && bLen >= 3u) {
            /* CS_INTERFACE */
            BYTE subType = buf[off + 2u];
            if (curClass == 0x01u && curSub == 0x01u) {
                /* AudioControl */
                if (subType == 0x02u && bLen >= 6u) {
                    /* INPUT_TERMINAL */
                    BYTE   id   = buf[off + 3u];
                    USHORT ttype = (USHORT)((USHORT)buf[off + 4u] | ((USHORT)buf[off + 5u] << 8));
                    if (ttype >= 0x0200u && ttype <= 0x02FFu && micItCnt < 8u) {
                        micItIds[micItCnt++] = id;
                    }
                } else if (subType == 0x03u && bLen >= 8u) {
                    /* OUTPUT_TERMINAL */
                    USHORT ttype = (USHORT)((USHORT)buf[off + 4u] | ((USHORT)buf[off + 5u] << 8));
                    BYTE   srcId = buf[off + 7u];
                    if (ttype >= 0x0300u && ttype <= 0x03FFu && outOtCnt < 8u) {
                        outOtSrcIds[outOtCnt++] = srcId;
                    }
                } else if (subType == 0x06u && bLen >= 6u && fuCnt < 8u) {
                    /* FEATURE_UNIT */
                    fuIds[fuCnt]    = buf[off + 3u];
                    fuSrcIds[fuCnt] = buf[off + 4u];
                    fuCnt++;
                }
            } else if (curClass == 0x01u && curSub == 0x02u && curAlt > 0u) {
                /* AudioStreaming */
                if (subType == 0x01u && bLen >= 7u) {
                    /* AS_GENERAL */
                    USHORT fmtTag = (USHORT)((USHORT)buf[off + 5u] | ((USHORT)buf[off + 6u] << 8));
                    curPcm = (fmtTag == 0x0001u) ? TRUE : FALSE;
                } else if (subType == 0x02u && bLen >= 11u) {
                    /* FORMAT_TYPE */
                    if (buf[off + 3u] == 0x01u) { /* FORMAT_TYPE_I */
                        BYTE samType = buf[off + 7u];
                        curCh       = buf[off + 4u];
                        curSubframe = buf[off + 5u];
                        curBits     = buf[off + 6u];
                        if (samType == 0u && bLen >= 14u) {
                            /* Continuous frequency range [tLower, tUpper] */
                            ULONG lo = (ULONG)buf[off + 8u] | ((ULONG)buf[off + 9u] << 8) | ((ULONG)buf[off + 10u] << 16);
                            ULONG hi = (ULONG)buf[off + 11u] | ((ULONG)buf[off + 12u] << 8) | ((ULONG)buf[off + 13u] << 16);
                            if (lo <= 48000u && hi >= 48000u) curRate = 48000u;
                            else if (lo <= 44100u && hi >= 44100u) curRate = 44100u;
                        } else {
                            ULONG f;
                            for (f = 0; f < (ULONG)samType && (off + 8u + f * 3u + 3u) <= (off + bLen); f++) {
                                ULONG r = (ULONG)buf[off + 8u + f * 3u] |
                                          ((ULONG)buf[off + 9u + f * 3u] << 8) |
                                          ((ULONG)buf[off + 10u + f * 3u] << 16);
                                if (r == 48000u) { curRate = 48000u; break; }
                                if (r == 44100u && curRate == 0u) curRate = 44100u;
                            }
                        }
                    }
                }
            }
        } else if (bType == 0x05u && bLen >= 7u && curClass == 0x01u && curSub == 0x02u && curAlt > 0u) {
            /* Standard Endpoint Descriptor inside AudioStreaming Alt > 0 */
            BYTE epAddr   = buf[off + 2u];
            BYTE bmAttr   = buf[off + 3u];
            USHORT maxPkt = (USHORT)(((USHORT)buf[off + 4u] | ((USHORT)buf[off + 5u] << 8)) & 0x07FFu);
            if ((bmAttr & 0x03u) == 0x01u) { /* Isochronous */
                if ((epAddr & 0x80u) != 0u) {
                    /* Isochronous IN -> USB Microphone present! */
                    g_uac.hasMic = TRUE;
                } else if (curPcm && (curCh == 1u || curCh == 2u) && (curSubframe == 2u || curSubframe == 3u)) {
                    int score = 0;
                    USHORT useRate = (curRate != 0u) ? curRate : 48000u;
                    if (useRate == 48000u) score += 100;
                    if (curCh == 2u)       score += 50;
                    if (curSubframe == 2u) score += 25; /* Prefer native 16-bit */
                    BtLog_Printf("USB AUDIO ALT: %04X:%04X if=%u alt=%u EP=0x%02X MaxPkt=%u %uHz %uch %ubit(sub=%u) score=%d",
                                 (unsigned)g_uac.vid, (unsigned)g_uac.pid, (unsigned)curIfNum, (unsigned)curAlt,
                                 (unsigned)epAddr, (unsigned)maxPkt, (unsigned)useRate, (unsigned)curCh,
                                 (unsigned)curBits, (unsigned)curSubframe, score);
                    curEpAddr   = epAddr;
                    curEpMaxPkt = maxPkt;
                    curIsOut    = TRUE;
                    if (score > bestScore) {
                        bestScore           = score;
                        g_uac.outIfNum      = curIfNum;
                        g_uac.outAltSetting = curAlt;
                        g_uac.isochOutAddr  = epAddr;
                        g_uac.isochMaxPkt   = maxPkt;
                        g_uac.sampleRate    = useRate;
                        g_uac.channels      = curCh;
                        g_uac.subframeSize  = curSubframe;
                        g_uac.bitResolution = curBits;
                        g_uac.supportsFreqCtrl = FALSE;
                    }
                }
            }
        } else if (bType == 0x25u && bLen >= 4u && curIsOut && curEpAddr == g_uac.isochOutAddr && curAlt == g_uac.outAltSetting) {
            /* CS_ENDPOINT (EP_GENERAL): bit 0 = Sampling Frequency Control */
            if ((buf[off + 3u] & 0x01u) != 0u) {
                g_uac.supportsFreqCtrl = TRUE;
            }
        }
        off += bLen;
    }

    /* Resolve Output & Mic Feature Units from AC topology */
    for (i = 0; i < fuCnt; i++) {
        for (j = 0; j < outOtCnt; j++) {
            if (fuIds[i] == outOtSrcIds[j]) {
                g_uac.outFeatureUnitId = fuIds[i];
            }
        }
        for (j = 0; j < micItCnt; j++) {
            if (fuSrcIds[i] == micItIds[j]) {
                g_uac.micFeatureUnitId = fuIds[i];
            }
        }
    }
    if (g_uac.outFeatureUnitId == 0u && fuCnt > 0u) {
        /* Fallback: first Feature Unit that is not the mic FU */
        for (i = 0; i < fuCnt; i++) {
            if (fuIds[i] != g_uac.micFeatureUnitId) {
                g_uac.outFeatureUnitId = fuIds[i];
                break;
            }
        }
    }

    if (g_uac.isochOutAddr == 0u || g_uac.outAltSetting == 0u) {
        return FALSE;
    }

    /* Compute per-ms packet bytes and populate 4-frame ITD length array */
    {
        USHORT samplesPerMs = (g_uac.sampleRate == 44100u) ? 44u : 48u;
        USHORT pktB = (USHORT)(samplesPerMs * (USHORT)g_uac.channels * (USHORT)g_uac.subframeSize);
        if (pktB > UAC_MAX_PKT_BYTES) pktB = UAC_MAX_PKT_BYTES;
        if (g_uac.isochMaxPkt < pktB) g_uac.isochMaxPkt = pktB;
        g_uac.packetBytes = pktB;
        for (i = 0; i < UAC_FRAMES_PER_ITD; i++) {
            g_uac.frameLens[i] = pktB;
        }
    }

    BtLog_Printf("USB AUDIO CFG OK: %04X:%04X acIf=%u outFU=%u micFU=%u hasMic=%d -> outIf=%u alt=%u EP=0x%02X MaxPkt=%u (%uHz %uch %ubit pkt=%uB freqCtrl=%d)",
                 (unsigned)g_uac.vid, (unsigned)g_uac.pid, (unsigned)g_uac.acIfNum,
                 (unsigned)g_uac.outFeatureUnitId, (unsigned)g_uac.micFeatureUnitId, (int)g_uac.hasMic,
                 (unsigned)g_uac.outIfNum, (unsigned)g_uac.outAltSetting, (unsigned)g_uac.isochOutAddr,
                 (unsigned)g_uac.isochMaxPkt, (unsigned)g_uac.sampleRate, (unsigned)g_uac.channels,
                 (unsigned)g_uac.bitResolution, (unsigned)g_uac.packetBytes, (int)g_uac.supportsFreqCtrl);
    return TRUE;
}

static VOID uac_pump_runtime_ctrl(VOID) {
    if (!g_uac.ready || g_uac.removing || g_uac.ctrlBusy) return;

    if (g_uac.needSyncOutHw && g_uac.outFeatureUnitId != 0u) {
        g_uac.needSyncOutHw = FALSE;
        g_uac.runtimeCtrlStage = 1u;
        g_uacCtrlBuf[0] = g_masterMuted ? 1u : 0u;
        uac_submit_ctrl(0x21u, 0x01u, 0x0100u,
                        (USHORT)(((USHORT)g_uac.outFeatureUnitId << 8) | g_uac.acIfNum), 1u, g_uacCtrlBuf);
        return;
    }
    if (g_uac.needSyncMicHw && g_uac.micFeatureUnitId != 0u) {
        g_uac.needSyncMicHw = FALSE;
        g_uac.runtimeCtrlStage = 3u;
        g_uacCtrlBuf[0] = g_micMuted ? 1u : 0u;
        uac_submit_ctrl(0x21u, 0x01u, 0x0100u,
                        (USHORT)(((USHORT)g_uac.micFeatureUnitId << 8) | g_uac.acIfNum), 1u, g_uacCtrlBuf);
        return;
    }
}

static VOID uac_pump_isoch_slot(int slot) {
    KIRQL oldIrql;
    ULONG avail;
    ULONG toRead = (ULONG)g_uac.packetBytes * UAC_FRAMES_PER_ITD;
    ULONG i;

    if (g_uac.removing || !g_uac.attached || !g_uac.ready || !g_uac.isochOpen || g_uac.isochBusy[slot]) {
        return;
    }
    if (!BtUsbAudio_ShouldStream() || toRead == 0u || toRead > UAC_MAX_ITD_BYTES) {
        return;
    }

    oldIrql = KfAcquireSpinLock(&g_uacLock);
    avail = (g_uacRingHead - g_uacRingTail) % sizeof(g_uacRing);
    if (avail >= toRead) {
        for (i = 0; i < toRead; i++) {
            g_uacDmaBuf[slot][i] = g_uacRing[g_uacRingTail];
            g_uacRingTail = (g_uacRingTail + 1u) % sizeof(g_uacRing);
        }
    } else {
        memset(g_uacDmaBuf[slot], 0, toRead);
    }
    KfReleaseSpinLock(&g_uacLock, oldIrql);

    g_uac.isochTrb[slot].savedEndpoint = g_uac.isochTrb[slot].endpoint;
    g_uac.isochTrb[slot].callback      = OnUacIsochComplete;
    g_uac.isochTrb[slot].buffer        = g_uacDmaBuf[slot];
    g_uac.isochTrb[slot].totalLength   = toRead;
    g_uac.isochTrb[slot].frameCount    = UAC_FRAMES_PER_ITD;
    g_uac.isochBusy[slot]              = TRUE;
    g_uac.inFlight++;
    UsbdQueueIsochTransfer(g_uac.device, &g_uac.isochTrb[slot], g_uac.frameLens);
}

static VOID UacDpcRoutine(PKDPC_K Dpc, PVOID DeferredContext, PVOID SysArg1, PVOID SysArg2) {
    int s;
    (void)Dpc; (void)DeferredContext; (void)SysArg1; (void)SysArg2;
    uac_pump_runtime_ctrl();
    for (s = 0; s < (int)UAC_DMA_SLOTS; s++) {
        uac_pump_isoch_slot(s);
    }
}

/* Strict Phase 1 OHCI serialized teardown: cancel -> wait inFlight == 0 -> close Isoch -> close EP0 -> RemoveDeviceComplete */
static VOID uac_advance_close_chain(VOID) {
    if (g_uac.closeStage == 0) {
        g_uac.closeStage = 1;
        if (g_uac.isochOpen && g_uac.device != NULL) {
            g_uac.isochOpen = FALSE;
            memset(&g_uac.isochCloseTrb, 0, sizeof(g_uac.isochCloseTrb));
            g_uac.isochCloseTrb.endpoint      = g_uac.isochTrb[0].endpoint;
            g_uac.isochCloseTrb.savedEndpoint = g_uac.isochTrb[0].endpoint;
            g_uac.isochCloseTrb.callback      = OnUacCloseComplete;
            UsbdQueueCloseEndpoint(g_uac.device, &g_uac.isochCloseTrb);
            return;
        }
    }
    if (g_uac.closeStage == 1) {
        g_uac.closeStage = 2;
        if (g_uac.ep0Open && g_uac.device != NULL) {
            g_uac.ep0Open = FALSE;
            memset(&g_uac.ep0CloseTrb, 0, sizeof(g_uac.ep0CloseTrb));
            g_uac.ep0CloseTrb.endpoint      = g_uac.ctrlTrb.trb.endpoint;
            g_uac.ep0CloseTrb.savedEndpoint = g_uac.ctrlTrb.trb.endpoint;
            g_uac.ep0CloseTrb.callback      = OnUacCloseComplete;
            UsbdQueueCloseDefaultEndpoint(g_uac.device, &g_uac.ep0CloseTrb);
            return;
        }
    }
    {
        PVOID dev = g_uac.device;
        g_uac.device          = NULL;
        g_uac.attached        = FALSE;
        g_uac.ready           = FALSE;
        g_uac.removing        = FALSE;
        g_uac.closeInProgress = FALSE;
        g_uac.inFlight        = 0;
        if (dev != NULL) {
            UsbdRemoveDeviceComplete(dev);
        }
    }
}

static VOID uac_try_begin_close_if_idle(VOID) {
    if (!g_uac.removing || g_uac.closeInProgress) return;
    if (g_uac.inFlight > 0 || g_uac.ctrlBusy || g_uac.isochBusy[0] || g_uac.isochBusy[1]) return;
    g_uac.closeInProgress = TRUE;
    uac_advance_close_chain();
}

static VOID OnUacCloseComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb; (void)Status;
    uac_advance_close_chain();
}

static VOID OnUacIsochComplete(PUSB_ISOCH_TRB Trb, NTSTATUS Status, const USHORT* ActualLengths, const BYTE* FrameStatuses) {
    int slot = (Trb == &g_uac.isochTrb[1]) ? 1 : 0;
    g_uac.isochBusy[slot] = FALSE;
    if (g_uac.inFlight > 0) g_uac.inFlight--;
    if (g_uac.removing) {
        uac_try_begin_close_if_idle();
        return;
    }
    if (g_uac.firstIsochLogs < 3u) {
        g_uac.firstIsochLogs++;
        BtLog_Printf("USB AUDIO ISOCH #%lu: st=0x%08lX f0=%u/%u f1=%u/%u",
                     (unsigned long)g_uac.firstIsochLogs, (unsigned long)Status,
                     ActualLengths ? (unsigned)ActualLengths[0] : 0u,
                     FrameStatuses ? (unsigned)FrameStatuses[0] : 0u,
                     ActualLengths ? (unsigned)ActualLengths[1] : 0u,
                     FrameStatuses ? (unsigned)FrameStatuses[1] : 0u);
    }
    /* Tolerate frame-0 NotAccessed startup status; stop only on explicit cancel or fatal disconnect */
    if (Status != STATUS_CANCELLED && (ULONG)Status != 0xC0051011u) {
        g_uac.packetsSent += UAC_FRAMES_PER_ITD;
        uac_pump_isoch_slot(slot);
    }
}

static VOID uac_open_isoch_and_start(VOID) {
    NTSTATUS st;
    if (g_uac.isochOutAddr == 0u) {
        BtLog_Printf("USB AUDIO ERR: Sin endpoint Isoch OUT valido para %04X:%04X",
                     (unsigned)g_uac.vid, (unsigned)g_uac.pid);
        return;
    }

    st = UsbdOpenEndpoint(g_uac.device, USB_ENDPOINT_TYPE_ISOCHRONOUS,
                          g_uac.isochOutAddr, g_uac.isochMaxPkt, 1u, &g_uac.isochTrb[0].endpoint);
    if (!NT_SUCCESS(st)) {
        BtLog_Printf("USB AUDIO ERR: UsbdOpenEndpoint Isoch fallo 0x%08lX (EP=0x%02X MaxPkt=%u)",
                     (unsigned long)st, (unsigned)g_uac.isochOutAddr, (unsigned)g_uac.isochMaxPkt);
        return;
    }

    g_uac.isochTrb[1].endpoint = g_uac.isochTrb[0].endpoint;
    g_uac.isochOpen            = TRUE;
    g_uac.initStep             = UAC_STEP_READY;
    g_uac.ready                = TRUE;
    g_uac.needNotifyAttach     = TRUE;

    BtLog_Printf("USB AUDIO OK: UAC 1.0 %04X:%04X LISTO (if=%u alt=%u EP=0x%02X MaxPkt=%u %uHz %uch %ubit, Mic=%d)!",
                 (unsigned)g_uac.vid, (unsigned)g_uac.pid,
                 (unsigned)g_uac.outIfNum, (unsigned)g_uac.outAltSetting,
                 (unsigned)g_uac.isochOutAddr, (unsigned)g_uac.isochMaxPkt,
                 (unsigned)g_uac.sampleRate, (unsigned)g_uac.channels,
                 (unsigned)g_uac.bitResolution, (int)g_uac.hasMic);

    /* Kick off initial double-buffered Isoch OUT stream immediately */
    uac_pump_isoch_slot(0);
    uac_pump_isoch_slot(1);
}

static VOID uac_advance_after_rate(VOID) {
    if (g_uac.outFeatureUnitId != 0u) {
        g_uac.initStep = UAC_STEP_UNMUTE_OUT;
        g_uacCtrlBuf[0] = g_masterMuted ? 1u : 0u; /* Mute = 0 (unmuted) */
        uac_submit_ctrl(0x21u, 0x01u, 0x0100u,
                        (USHORT)(((USHORT)g_uac.outFeatureUnitId << 8) | g_uac.acIfNum), 1u, g_uacCtrlBuf);
        return;
    }
    uac_open_isoch_and_start();
}

static VOID OnUacCtrlComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb;
    g_uac.ctrlBusy = FALSE;
    if (g_uac.inFlight > 0) g_uac.inFlight--;
    if (g_uac.removing) {
        uac_try_begin_close_if_idle();
        return;
    }
    if (!g_uac.attached) return;

    if (g_uac.initStep == UAC_STEP_GET_CFG_HDR) {
        USHORT totalLen = 0;
        if (NT_SUCCESS(Status) && g_uacCfgBuf[1] == 0x02u) {
            totalLen = (USHORT)((USHORT)g_uacCfgBuf[2] | ((USHORT)g_uacCfgBuf[3] << 8));
        }
        if (totalLen < 9u) totalLen = 256u;
        if (totalLen > UAC_CFG_BUF_SIZE) totalLen = UAC_CFG_BUF_SIZE;
        g_uac.initStep = UAC_STEP_GET_CFG_FULL;
        uac_submit_ctrl(0x80u, 0x06u, 0x0200u, 0u, totalLen, g_uacCfgBuf);
        return;
    }

    if (g_uac.initStep == UAC_STEP_GET_CFG_FULL) {
        ULONG gotLen = (Trb != NULL && Trb->length > 0u) ? Trb->length : 0u;
        if (gotLen > UAC_CFG_BUF_SIZE) gotLen = UAC_CFG_BUF_SIZE;
        if (!NT_SUCCESS(Status) || gotLen < 18u || !uac_parse_config_descriptor(g_uacCfgBuf, gotLen)) {
            BtLog_Printf("USB AUDIO ERR: No se encontro interfaz AudioStreaming OUT PCM en %04X:%04X (st=0x%08lX len=%lu)",
                         (unsigned)g_uac.vid, (unsigned)g_uac.pid, (unsigned long)Status, (unsigned long)gotLen);
            return;
        }
        g_uac.initStep = UAC_STEP_SET_CONFIG;
        uac_submit_ctrl(0x00u, 0x09u, 1u, 0u, 0u, NULL);
        return;
    }

    if (g_uac.initStep == UAC_STEP_SET_CONFIG) {
        if (!NT_SUCCESS(Status)) {
            BtLog_Printf("USB AUDIO WARN: SET_CONFIGURATION devolvio 0x%08lX (continuando SET_INTERFACE...)",
                         (unsigned long)Status);
        }
        g_uac.initStep = UAC_STEP_SET_INTERFACE;
        uac_submit_ctrl(0x01u, 0x0Bu, (USHORT)g_uac.outAltSetting, (USHORT)g_uac.outIfNum, 0u, NULL);
        return;
    }

    if (g_uac.initStep == UAC_STEP_SET_INTERFACE) {
        BtLog_Printf("USB AUDIO: SET_INTERFACE(if=%u alt=%u) -> st=0x%08lX",
                     (unsigned)g_uac.outIfNum, (unsigned)g_uac.outAltSetting, (unsigned long)Status);
        if (g_uac.supportsFreqCtrl) {
            ULONG r = (ULONG)g_uac.sampleRate;
            g_uacCtrlBuf[0] = (uint8_t)(r & 0xFFu);
            g_uacCtrlBuf[1] = (uint8_t)((r >> 8) & 0xFFu);
            g_uacCtrlBuf[2] = (uint8_t)((r >> 16) & 0xFFu);
            g_uac.initStep  = UAC_STEP_SET_RATE;
            uac_submit_ctrl(0x22u, 0x01u, 0x0100u, (USHORT)g_uac.isochOutAddr, 3u, g_uacCtrlBuf);
            return;
        }
        uac_advance_after_rate();
        return;
    }

    if (g_uac.initStep == UAC_STEP_SET_RATE) {
        BtLog_Printf("USB AUDIO: SET_CUR(%u Hz, EP=0x%02X) -> st=0x%08lX",
                     (unsigned)g_uac.sampleRate, (unsigned)g_uac.isochOutAddr, (unsigned long)Status);
        uac_advance_after_rate();
        return;
    }

    if (g_uac.initStep == UAC_STEP_UNMUTE_OUT) {
        int16_t volDb = pct_to_uac_db(g_masterVol);
        BtLog_Printf("USB AUDIO: FeatureUnit(%u) Unmute -> st=0x%08lX",
                     (unsigned)g_uac.outFeatureUnitId, (unsigned long)Status);
        g_uac.initStep  = UAC_STEP_SET_VOL_OUT;
        g_uacCtrlBuf[0] = (uint8_t)((uint16_t)volDb & 0xFFu);
        g_uacCtrlBuf[1] = (uint8_t)(((uint16_t)volDb >> 8) & 0xFFu);
        uac_submit_ctrl(0x21u, 0x01u, 0x0200u,
                        (USHORT)(((USHORT)g_uac.outFeatureUnitId << 8) | g_uac.acIfNum), 2u, g_uacCtrlBuf);
        return;
    }

    if (g_uac.initStep == UAC_STEP_SET_VOL_OUT) {
        BtLog_Printf("USB AUDIO: FeatureUnit(%u) Volume(%lu%%) -> st=0x%08lX",
                     (unsigned)g_uac.outFeatureUnitId, (unsigned long)g_masterVol, (unsigned long)Status);
        uac_open_isoch_and_start();
        return;
    }

    /* Post-ready runtime Feature Unit updates (Out Vol / Mic Vol) */
    if (g_uac.runtimeCtrlStage == 1u && g_uac.outFeatureUnitId != 0u) {
        int16_t volDb = pct_to_uac_db(g_masterVol);
        g_uac.runtimeCtrlStage = 2u;
        g_uacCtrlBuf[0] = (uint8_t)((uint16_t)volDb & 0xFFu);
        g_uacCtrlBuf[1] = (uint8_t)(((uint16_t)volDb >> 8) & 0xFFu);
        uac_submit_ctrl(0x21u, 0x01u, 0x0200u,
                        (USHORT)(((USHORT)g_uac.outFeatureUnitId << 8) | g_uac.acIfNum), 2u, g_uacCtrlBuf);
        return;
    }
    if (g_uac.runtimeCtrlStage == 3u && g_uac.micFeatureUnitId != 0u) {
        int16_t volDb = pct_to_uac_db(g_micVol);
        g_uac.runtimeCtrlStage = 4u;
        g_uacCtrlBuf[0] = (uint8_t)((uint16_t)volDb & 0xFFu);
        g_uacCtrlBuf[1] = (uint8_t)(((uint16_t)volDb >> 8) & 0xFFu);
        uac_submit_ctrl(0x21u, 0x01u, 0x0200u,
                        (USHORT)(((USHORT)g_uac.micFeatureUnitId << 8) | g_uac.acIfNum), 2u, g_uacCtrlBuf);
        return;
    }
    g_uac.runtimeCtrlStage = 0u;
    uac_pump_runtime_ctrl();
}

/* --- Public API --- */
VOID BtUsbAudio_Init(VOID) {
    memset(&g_uac, 0, sizeof(g_uac));
    g_uacRingHead = 0;
    g_uacRingTail = 0;
    g_uacLock     = 0;
    g_outputMode  = BT360_AUDIO_OUT_AUTO;
    g_masterVol   = 80u;
    g_masterMuted = FALSE;
    g_micVol      = 80u;
    g_micMuted    = FALSE;
    KeInitializeDpc(&g_uacDpc, UacDpcRoutine, NULL);
    g_uacDpc.TargetNumber = 3; /* CPU 2 */
    g_uacDpcInit = TRUE;
}

BOOL BtUsbAudio_MatchDevice(USHORT vid, USHORT pid, BYTE ifClass, BYTE ifSub, BYTE ifProto) {
    (void)pid; (void)ifProto;
    if (vid == 0x045Eu) return FALSE;
    if (g_uac.attached || g_uac.removing) return FALSE;
    /* Match USB Audio Class 1.0 AudioStreaming (0x01/0x02) — once per device! */
    if (ifClass == 0x01u && ifSub == 0x02u) {
        return TRUE;
    }
    return FALSE;
}

BOOL BtUsbAudio_AddDevice(PVOID device, USHORT vid, USHORT pid, BYTE ifNum) {
    NTSTATUS st;
    if (g_uac.attached || g_uac.removing) return FALSE;

    memset(&g_uac, 0, sizeof(g_uac));
    g_uac.attached     = TRUE;
    g_uac.device       = device;
    g_uac.vid          = vid;
    g_uac.pid          = pid;
    g_uac.matchedIfNum = ifNum;

    BtLog_Printf("USB AUDIO ADD: UAC 1.0 (%04X:%04X) if=%u -> leyendo Configuration Descriptor...",
                 (unsigned)vid, (unsigned)pid, (unsigned)ifNum);

    st = UsbdOpenDefaultEndpoint(device, &g_uac.ctrlTrb.trb.endpoint);
    if (!NT_SUCCESS(st)) {
        BtLog_Printf("USB AUDIO ERR: UsbdOpenDefaultEndpoint fallo 0x%08lX", (unsigned long)st);
        g_uac.attached = FALSE;
        g_uac.device   = NULL;
        UsbdAddDeviceComplete(device, st);
        return TRUE;
    }
    g_uac.ep0Open = TRUE;
    UsbdAddDeviceComplete(device, STATUS_SUCCESS);

    /* Step 1: Read 9-byte Configuration Descriptor header to obtain wTotalLength */
    g_uac.initStep = UAC_STEP_GET_CFG_HDR;
    uac_submit_ctrl(0x80u, 0x06u, 0x0200u, 0u, 9u, g_uacCfgBuf);
    return TRUE;
}

BOOL BtUsbAudio_RemoveDevice(PVOID device) {
    if (!g_uac.attached || g_uac.device != device) {
        return FALSE;
    }
    BtLog_Printf("USB AUDIO REMOVE: UAC 1.0 (%04X:%04X) desconectado.", (unsigned)g_uac.vid, (unsigned)g_uac.pid);
    g_uac.removing         = TRUE;
    g_uac.ready            = FALSE;
    g_uac.needNotifyDetach = TRUE;
    g_uac.closeStage       = 0;
    g_uac.closeInProgress  = FALSE;

    if (g_uac.isochBusy[0]) UsbdCancelAsyncTransfer(&g_uac.isochTrb[0]);
    if (g_uac.isochBusy[1]) UsbdCancelAsyncTransfer(&g_uac.isochTrb[1]);
    if (g_uac.ctrlBusy)     UsbdCancelAsyncTransfer(&g_uac.ctrlTrb.trb);

    uac_try_begin_close_if_idle();
    return TRUE;
}

BOOL BtUsbAudio_ShouldStream(VOID) {
    if (!g_uac.ready || g_uac.removing) return FALSE;
    return (g_outputMode == BT360_AUDIO_OUT_AUTO || g_outputMode == BT360_AUDIO_OUT_USB) ? TRUE : FALSE;
}

VOID BtUsbAudio_PushPcm48k(const int16_t* stereoPcm, ULONG numStereoFrames) {
    KIRQL oldIrql;
    ULONG i;
    ULONG freeBytes;
    ULONG frameBytes;
    ULONG needBytes;
    int32_t gain;
    BYTE  ch;
    BYTE  sub;

    if (!BtUsbAudio_ShouldStream() || stereoPcm == NULL || numStereoFrames == 0u) {
        return;
    }

    ch  = g_uac.channels;
    sub = g_uac.subframeSize;
    frameBytes = (ULONG)ch * (ULONG)sub;
    needBytes  = numStereoFrames * frameBytes;
    gain = g_masterMuted ? 0 : (int32_t)((g_masterVol * 256u) / 100u);

    oldIrql = KfAcquireSpinLock(&g_uacLock);
    freeBytes = (sizeof(g_uacRing) - 1u) - ((g_uacRingHead - g_uacRingTail) % sizeof(g_uacRing));
    if (needBytes <= freeBytes) {
        for (i = 0; i < numStereoFrames; i++) {
            /* Simple 48 -> 44.1 kHz drop-1-in-12 decimation when device is 44.1 kHz only */
            if (g_uac.sampleRate == 44100u && ((i % 12u) == 11u)) continue;

            {
                int32_t sl = ((int32_t)stereoPcm[i * 2u] * gain) >> 8;
                int32_t sr = ((int32_t)stereoPcm[i * 2u + 1u] * gain) >> 8;
                if (sl > 32767) sl = 32767; else if (sl < -32768) sl = -32768;
                if (sr > 32767) sr = 32767; else if (sr < -32768) sr = -32768;

                if (ch == 1u) {
                    int16_t m = (int16_t)((sl + sr) >> 1);
                    uint16_t um = (uint16_t)m;
                    if (sub == 3u) { g_uacRing[g_uacRingHead] = 0u; g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing); }
                    g_uacRing[g_uacRingHead] = (uint8_t)(um & 0xFFu);        g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
                    g_uacRing[g_uacRingHead] = (uint8_t)((um >> 8) & 0xFFu); g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
                } else {
                    uint16_t ul = (uint16_t)(int16_t)sl;
                    uint16_t ur = (uint16_t)(int16_t)sr;
                    if (sub == 3u) { g_uacRing[g_uacRingHead] = 0u; g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing); }
                    g_uacRing[g_uacRingHead] = (uint8_t)(ul & 0xFFu);        g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
                    g_uacRing[g_uacRingHead] = (uint8_t)((ul >> 8) & 0xFFu); g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
                    if (sub == 3u) { g_uacRing[g_uacRingHead] = 0u; g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing); }
                    g_uacRing[g_uacRingHead] = (uint8_t)(ur & 0xFFu);        g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
                    g_uacRing[g_uacRingHead] = (uint8_t)((ur >> 8) & 0xFFu); g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
                }
            }
        }
    }
    KfReleaseSpinLock(&g_uacLock, oldIrql);

    if (g_uacDpcInit && (!g_uac.isochBusy[0] || !g_uac.isochBusy[1])) {
        KeInsertQueueDpc(&g_uacDpc, NULL, NULL);
    }
}

VOID BtUsbAudio_TickPassive(VOID) {
    if (g_uac.needNotifyAttach) {
        g_uac.needNotifyAttach = FALSE;
        BtXInput_Notify(g_uac.hasMic ? L"BT360 USB Audio + Mic: Connected" : L"BT360 USB Audio: Connected");
    }
    if (g_uac.needNotifyDetach) {
        g_uac.needNotifyDetach = FALSE;
        BtXInput_Notify(L"BT360 USB Audio: Disconnected");
    }
}

uint8_t BtUsbAudio_GetOutputMode(VOID) {
    return g_outputMode;
}

BOOL BtUsbAudio_SetOutputMode(DWORD mode) {
    if (mode > BT360_AUDIO_OUT_OFF) return FALSE;
    g_outputMode = (uint8_t)mode;
    BtLog_Printf("AUDIO ROUTE: Modo de salida cambiado a %lu (0=Auto 1=BT 2=USB 3=Off)", (unsigned long)mode);
    return TRUE;
}

VOID BtUsbAudio_SyncMasterVolume(DWORD volPct, BOOL muted) {
    if (volPct > 100u) volPct = 100u;
    g_masterVol   = volPct;
    g_masterMuted = muted ? TRUE : FALSE;
    if (g_uac.ready && g_uac.outFeatureUnitId != 0u && g_uacDpcInit) {
        g_uac.needSyncOutHw = TRUE;
        KeInsertQueueDpc(&g_uacDpc, NULL, NULL);
    }
}

BOOL BtUsbAudio_HasMic(VOID) {
    return (g_uac.ready && g_uac.hasMic) ? TRUE : FALSE;
}

DWORD BtUsbAudio_GetMicVolume(VOID) {
    return g_micVol;
}

BOOL BtUsbAudio_GetMicMuted(VOID) {
    return g_micMuted;
}

BOOL BtUsbAudio_SetMicVolume(DWORD volPct) {
    if (volPct > 100u) volPct = 100u;
    g_micVol = volPct;
    if (g_uac.ready && g_uac.micFeatureUnitId != 0u && g_uacDpcInit) {
        g_uac.needSyncMicHw = TRUE;
        KeInsertQueueDpc(&g_uacDpc, NULL, NULL);
    }
    return TRUE;
}

BOOL BtUsbAudio_SetMicMute(BOOL muted) {
    g_micMuted = muted ? TRUE : FALSE;
    if (g_uac.ready && g_uac.micFeatureUnitId != 0u && g_uacDpcInit) {
        g_uac.needSyncMicHw = TRUE;
        KeInsertQueueDpc(&g_uacDpc, NULL, NULL);
    }
    return TRUE;
}

BOOL BtUsbAudio_IsAttached(VOID) {
    return g_uac.attached;
}

VOID BtUsbAudio_GetStatus(BT360_IPC_USB_AUDIO_STATUS* outStatus) {
    if (outStatus == NULL) return;
    memset(outStatus, 0, sizeof(*outStatus));
    outStatus->attached    = g_uac.ready ? 1u : 0u;
    outStatus->streaming   = BtUsbAudio_ShouldStream() ? 1u : 0u;
    outStatus->outputMode  = g_outputMode;
    outStatus->vid         = g_uac.vid;
    outStatus->pid         = g_uac.pid;
    outStatus->sampleRate  = g_uac.ready ? g_uac.sampleRate : 0u;
    outStatus->packetsSent = g_uac.packetsSent;
    if (g_uac.ready) {
        RtlSnprintf(outStatus->deviceName, sizeof(outStatus->deviceName) - 1u,
                    g_uac.hasMic ? "USB Audio+Mic (%04X:%04X)" : "USB Audio (%04X:%04X)",
                    (unsigned)g_uac.vid, (unsigned)g_uac.pid);
    }
}
