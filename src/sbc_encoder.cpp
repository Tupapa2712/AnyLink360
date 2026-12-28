// SPDX-License-Identifier: GPL-3.0-or-later
#include "sbc_encoder.h"

#include <math.h>
#include <string.h>

namespace {

static const int kSbcBlocks   = 16;
static const int kSbcSubbands = 8;
static const int kSbcChannels = 2;

// Coeficientes exactos proto_8_80 (Bluetooth A2DP Spec v1.3 Apéndice B, Tabla B.2).
// Incorporan signos alternos por fase (-1)^j para Y[k] = sum_{j=0..4} g_window8[k + 16*j] * X[k + 16*j].
static const float kProto8_80[80] = {
     0.00000000e+00f,  1.56575398e-04f,  3.43256425e-04f,  5.54620202e-04f,
     8.23919506e-04f,  1.13992507e-03f,  1.47640169e-03f,  1.78371725e-03f,
     2.01182542e-03f,  2.10371989e-03f,  1.99454554e-03f,  1.61656283e-03f,
     9.02154502e-04f, -1.78805361e-04f, -1.64973098e-03f, -3.49717454e-03f,
     5.65949473e-03f,  8.02941163e-03f,  1.04584443e-02f,  1.27472335e-02f,
     1.46525263e-02f,  1.59045603e-02f,  1.62208471e-02f,  1.53184106e-02f,
     1.29371806e-02f,  8.85757540e-03f,  2.92408442e-03f, -4.91578024e-03f,
    -1.46404076e-02f, -2.61098752e-02f, -3.90751381e-02f, -5.31873032e-02f,
     6.79989431e-02f,  8.29847578e-02f,  9.75753918e-02f,  1.11196689e-01f,
     1.23264548e-01f,  1.33264415e-01f,  1.40753505e-01f,  1.45389847e-01f,
     1.46955068e-01f,  1.45389847e-01f,  1.40753505e-01f,  1.33264415e-01f,
     1.23264548e-01f,  1.11196689e-01f,  9.75753918e-02f,  8.29847578e-02f,
    -6.79989431e-02f, -5.31873032e-02f, -3.90751381e-02f, -2.61098752e-02f,
    -1.46404076e-02f, -4.91578024e-03f,  2.92408442e-03f,  8.85757540e-03f,
     1.29371806e-02f,  1.53184106e-02f,  1.62208471e-02f,  1.59045603e-02f,
     1.46525263e-02f,  1.27472335e-02f,  1.04584443e-02f,  8.02941163e-03f,
    -5.65949473e-03f, -3.49717454e-03f, -1.64973098e-03f, -1.78805361e-04f,
     9.02154502e-04f,  1.61656283e-03f,  1.99454554e-03f,  2.10371989e-03f,
     2.01182542e-03f,  1.78371725e-03f,  1.47640169e-03f,  1.13992507e-03f,
     8.23919506e-04f,  5.54620202e-04f,  3.43256425e-04f,  1.56575398e-04f
};

// Tabla Loudness offset8[freqIdx][sb] según A2DP Spec 12.6.3
static const int kOffset8[4][8] = {
    { -2, 0, 0, 0, 0, 0, 0, 1 }, // 16 kHz
    { -3, 0, 0, 0, 0, 0, 1, 2 }, // 32 kHz
    { -4, 0, 0, 0, 0, 0, 1, 2 }, // 44.1 kHz
    { -4, 0, 0, 0, 0, 0, 1, 2 }  // 48 kHz
};

// Tabla CRC-8 SBC (polinomio 0x1D, init 0x0F)
static const u8 kCrc8Table[256] = {
    0x00, 0x1D, 0x3A, 0x27, 0x74, 0x69, 0x4E, 0x53, 0xE8, 0xF5, 0xD2, 0xCF, 0x9C, 0x81, 0xA6, 0xBB,
    0xCD, 0xD0, 0xF7, 0xEA, 0xB9, 0xA4, 0x83, 0x9E, 0x25, 0x38, 0x1F, 0x02, 0x51, 0x4C, 0x6B, 0x76,
    0x87, 0x9A, 0xBD, 0xA0, 0xF3, 0xEE, 0xC9, 0xD4, 0x6F, 0x72, 0x55, 0x48, 0x1B, 0x06, 0x21, 0x3C,
    0x4A, 0x57, 0x70, 0x6D, 0x3E, 0x23, 0x04, 0x19, 0xA2, 0xBF, 0x98, 0x85, 0xD6, 0xCB, 0xEC, 0xF1,
    0x13, 0x0E, 0x29, 0x34, 0x67, 0x7A, 0x5D, 0x40, 0xFB, 0xE6, 0xC1, 0xDC, 0x8F, 0x92, 0xB5, 0xA8,
    0xDE, 0xC3, 0xE4, 0xF9, 0xAA, 0xB7, 0x90, 0x8D, 0x36, 0x2B, 0x0C, 0x11, 0x42, 0x5F, 0x78, 0x65,
    0x94, 0x89, 0xAE, 0xB3, 0xE0, 0xFD, 0xDA, 0xC7, 0x7C, 0x61, 0x46, 0x5B, 0x08, 0x15, 0x32, 0x2F,
    0x59, 0x44, 0x63, 0x7E, 0x2D, 0x30, 0x17, 0x0A, 0xB1, 0xAC, 0x8B, 0x96, 0xC5, 0xD8, 0xFF, 0xE2,
    0x26, 0x3B, 0x1C, 0x01, 0x52, 0x4F, 0x68, 0x75, 0xCE, 0xD3, 0xF4, 0xE9, 0xBA, 0xA7, 0x80, 0x9D,
    0xEB, 0xF6, 0xD1, 0xCC, 0x9F, 0x82, 0xA5, 0xB8, 0x03, 0x1E, 0x39, 0x24, 0x77, 0x6A, 0x4D, 0x50,
    0xA1, 0xBC, 0x9B, 0x86, 0xD5, 0xC8, 0xEF, 0xF2, 0x49, 0x54, 0x73, 0x6E, 0x3D, 0x20, 0x07, 0x1A,
    0x6C, 0x71, 0x56, 0x4B, 0x18, 0x05, 0x22, 0x3F, 0x84, 0x99, 0xBE, 0xA3, 0xF0, 0xED, 0xCA, 0xD7,
    0x35, 0x28, 0x0F, 0x12, 0x41, 0x5C, 0x7B, 0x66, 0xDD, 0xC0, 0xE7, 0xFA, 0xA9, 0xB4, 0x93, 0x8E,
    0xF8, 0xE5, 0xC2, 0xDF, 0x8C, 0x91, 0xB6, 0xAB, 0x10, 0x0D, 0x2A, 0x37, 0x64, 0x79, 0x5E, 0x43,
    0xB2, 0xAF, 0x88, 0x95, 0xC6, 0xDB, 0xFC, 0xE1, 0x5A, 0x47, 0x60, 0x7D, 0x2E, 0x33, 0x14, 0x09,
    0x7F, 0x62, 0x45, 0x58, 0x0B, 0x16, 0x31, 0x2C, 0x97, 0x8A, 0xAD, 0xB0, 0xE3, 0xFE, 0xD9, 0xC4
};

static bool  g_tablesInit = false;
static float g_window8[80];
static float g_cosMatrix8[8][16];
static float g_sfThresh[16];
static float g_invScale[16];
static float g_halfLevels[17];

static void EnsureSbcTablesInit() {
    if (g_tablesInit) return;
    for (int i = 0; i < 80; ++i) {
        g_window8[i] = kProto8_80[i];
    }
    const float kPiDiv8 = 3.14159265358979f / 8.0f;
    for (int i = 0; i < 8; ++i) {
        for (int k = 0; k < 16; ++k) {
            g_cosMatrix8[i][k] = static_cast<float>(
                cos((static_cast<double>(i) + 0.5) * (static_cast<double>(k) - 4.0) * static_cast<double>(kPiDiv8))
            );
        }
    }
    for (int sf = 0; sf < 16; ++sf) {
        g_sfThresh[sf] = static_cast<float>(2u << sf);
        g_invScale[sf] = 1.0f / static_cast<float>(1u << (sf + 1));
    }
    g_halfLevels[0] = 0.0f;
    for (int b = 1; b <= 16; ++b) {
        g_halfLevels[b] = 0.5f * static_cast<float>((1u << b) - 1u);
    }
    g_tablesInit = true;
}

struct BitWriter {
    u8* dst;
    int capBytes;
    int bytePos;
    u32 accum;
    int bitsInAccum;

    void Init(u8* buf, int cap, int startByte) {
        dst         = buf;
        capBytes    = cap;
        bytePos     = startByte;
        accum       = 0u;
        bitsInAccum = 0;
    }

    void WriteBits(u32 val, int numBits) {
        const u32 mask = (numBits >= 32) ? 0xFFFFFFFFu : ((1u << numBits) - 1u);
        accum = (accum << numBits) | (val & mask);
        bitsInAccum += numBits;
        while (bitsInAccum >= 8) {
            bitsInAccum -= 8;
            if (bytePos < capBytes) {
                dst[bytePos++] = static_cast<u8>((accum >> bitsInAccum) & 0xFFu);
            }
        }
    }

    void Flush() {
        if (bitsInAccum > 0 && bytePos < capBytes) {
            dst[bytePos++] = static_cast<u8>((accum << (8 - bitsInAccum)) & 0xFFu);
            bitsInAccum = 0;
            accum = 0u;
        }
    }
};

} // namespace

SbcEncoder::SbcEncoder()
    : m_sampleRate(48000),
      m_bitpool(32),
      m_jointStereo(false),
      m_frameBytes(76) {
    EnsureSbcTablesInit();
    Reset();
    Configure(48000, 32, false);
}

void SbcEncoder::Reset() {
    memset(m_x, 0, sizeof(m_x));
    m_xPos[0] = 80;
    m_xPos[1] = 80;
}

void SbcEncoder::Configure(int sampleRateHz, u8 bitpool, bool jointStereo) {
    EnsureSbcTablesInit();
    if (sampleRateHz == 32000)      m_sampleRate = 32000;
    else if (sampleRateHz == 44100) m_sampleRate = 44100;
    else                            m_sampleRate = 48000;
    m_jointStereo = jointStereo;
    if (bitpool < 2u)  bitpool = 2u;
    if (bitpool > 53u) bitpool = 53u;
    m_bitpool = bitpool;
    // Fórmula A2DP 12.9 (16 bloques, 8 subbandas, 2 canales):
    // 4 (cabecera) + 8 (scale factors) + ceil(((jointStereo ? 8 : 0) + 16 * bitpool) / 8)
    const u16 joinBits = jointStereo ? 8u : 0u;
    m_frameBytes = static_cast<u16>(4u + 8u + ((joinBits + 16u * m_bitpool + 7u) / 8u));
}

u16 SbcEncoder::EncodeFrameFromPcm16(const short* pcmStereo16, u8* outFrame, u16 outCap) {
    if (!pcmStereo16 || !outFrame || outCap < m_frameBytes) {
        return 0;
    }

    EnsureSbcTablesInit();
    memset(outFrame, 0, m_frameBytes);

    // Detectar silencio puro en la entrada (128 pares estéreo = 256 shorts)
    bool allZeroInput = true;
    for (int i = 0; i < 256; ++i) {
        if (pcmStereo16[i] != 0) {
            allZeroInput = false;
            break;
        }
    }

    float sb[kSbcBlocks][kSbcChannels][kSbcSubbands];

    // 1. Banco de filtros de análisis polifásico (16 bloques x 8 muestras/canal = 128 pares estéreo)
    for (int blk = 0; blk < kSbcBlocks; ++blk) {
        const short* blkPcm = pcmStereo16 + (blk * kSbcSubbands * kSbcChannels);

        for (int ch = 0; ch < kSbcChannels; ++ch) {
            int pos = m_xPos[ch];
            if (pos < 8) {
                // Mover últimos 72 taps al final (offset 88..159) para hacer espacio en 80..87
                memcpy(&m_x[ch][88], &m_x[ch][pos], 72u * sizeof(float));
                pos = 88;
            }
            pos -= 8;
            m_xPos[ch] = pos;
            float* X = &m_x[ch][pos];

            // Insertar 8 muestras nuevas en orden de bytes nativo de PowerPC
            for (int n = 0; n < 8; ++n) {
                X[7 - n] = static_cast<float>(blkPcm[n * 2 + ch]);
            }

            float Y[16];
            for (int k = 0; k < 16; ++k) {
                Y[k] = g_window8[k]      * X[k] +
                       g_window8[k + 16] * X[k + 16] +
                       g_window8[k + 32] * X[k + 32] +
                       g_window8[k + 48] * X[k + 48] +
                       g_window8[k + 64] * X[k + 64];
            }

            for (int sbIdx = 0; sbIdx < kSbcSubbands; ++sbIdx) {
                float acc = 0.0f;
                const float* cRow = g_cosMatrix8[sbIdx];
                for (int k = 0; k < 16; ++k) {
                    acc += Y[k] * cRow[k];
                }
                sb[blk][ch][sbIdx] = allZeroInput ? 0.0f : acc;
            }
        }
    }

    // 2. M/S Joint Stereo opcional según A2DP Spec 12.6.5 (subbandas 0..6; subbanda 7 nunca se une)
    u8 joinByte = 0u;
    if (m_jointStereo && !allZeroInput) {
        for (int s = 0; s < kSbcSubbands - 1; ++s) {
            float maxL = 0.0f;
            float maxR = 0.0f;
            float maxM = 0.0f;
            float maxS = 0.0f;
            float mid[kSbcBlocks];
            float side[kSbcBlocks];

            for (int blk = 0; blk < kSbcBlocks; ++blk) {
                const float l = sb[blk][0][s];
                const float r = sb[blk][1][s];
                const float m = 0.5f * (l + r);
                const float d = 0.5f * (l - r);
                mid[blk]  = m;
                side[blk] = d;

                float al = (l < 0.0f) ? -l : l;
                float ar = (r < 0.0f) ? -r : r;
                float am = (m < 0.0f) ? -m : m;
                float ad = (d < 0.0f) ? -d : d;
                if (al > maxL) maxL = al;
                if (ar > maxR) maxR = ar;
                if (am > maxM) maxM = am;
                if (ad > maxS) maxS = ad;
            }

            int sfL = 0, sfR = 0, sfM = 0, sfS = 0;
            if (maxL >= 0.5f) { while (sfL < 15 && maxL >= g_sfThresh[sfL]) ++sfL; }
            if (maxR >= 0.5f) { while (sfR < 15 && maxR >= g_sfThresh[sfR]) ++sfR; }
            if (maxM >= 0.5f) { while (sfM < 15 && maxM >= g_sfThresh[sfM]) ++sfM; }
            if (maxS >= 0.5f) { while (sfS < 15 && maxS >= g_sfThresh[sfS]) ++sfS; }

            if ((sfM + sfS) < (sfL + sfR)) {
                joinByte |= static_cast<u8>(1u << (7 - s));
                for (int blk = 0; blk < kSbcBlocks; ++blk) {
                    sb[blk][0][s] = mid[blk];
                    sb[blk][1][s] = side[blk];
                }
            }
        }
    }

    // 3. Factores de escala (0..15) según A2DP Spec B.3; silencio garantizado sf=0 sin ruido de fondo
    int scaleFactor[kSbcChannels][kSbcSubbands];
    for (int ch = 0; ch < kSbcChannels; ++ch) {
        for (int s = 0; s < kSbcSubbands; ++s) {
            if (allZeroInput) {
                scaleFactor[ch][s] = 0;
                continue;
            }
            float maxAbs = 0.0f;
            for (int blk = 0; blk < kSbcBlocks; ++blk) {
                float a = sb[blk][ch][s];
                if (a < 0.0f) a = -a;
                if (a > maxAbs) maxAbs = a;
            }
            if (maxAbs < 0.5f) {
                scaleFactor[ch][s] = 0;
                for (int blk = 0; blk < kSbcBlocks; ++blk) {
                    sb[blk][ch][s] = 0.0f;
                }
            } else {
                int sf = 0;
                while (sf < 15 && maxAbs >= g_sfThresh[sf]) {
                    ++sf;
                }
                scaleFactor[ch][s] = sf;
            }
        }
    }

    // 3. Asignación de bits Loudness (A2DP Spec 12.6.3 - Stereo)
    const int freqIdx = (m_sampleRate == 32000) ? 1 : ((m_sampleRate == 44100) ? 2 : 3);
    int bitneed[kSbcChannels][kSbcSubbands];
    int maxBitneed = 0;

    for (int ch = 0; ch < kSbcChannels; ++ch) {
        for (int s = 0; s < kSbcSubbands; ++s) {
            int sf = scaleFactor[ch][s];
            int bn = -5;
            if (sf > 0) {
                int loudness = sf - kOffset8[freqIdx][s];
                bn = (loudness > 0) ? (loudness / 2) : loudness;
            }
            bitneed[ch][s] = bn;
            if (bn > maxBitneed) maxBitneed = bn;
        }
    }

    int bitcount = 0;
    int slicecount = 0;
    int bitslice = maxBitneed + 1;

    do {
        --bitslice;
        bitcount += slicecount;
        slicecount = 0;
        for (int ch = 0; ch < kSbcChannels; ++ch) {
            for (int s = 0; s < kSbcSubbands; ++s) {
                int bn = bitneed[ch][s];
                if (bn > bitslice + 1 && bn < bitslice + 16) {
                    ++slicecount;
                } else if (bn == bitslice + 1) {
                    slicecount += 2;
                }
            }
        }
    } while (bitcount + slicecount < static_cast<int>(m_bitpool));

    if (bitcount + slicecount == static_cast<int>(m_bitpool)) {
        bitcount += slicecount;
        --bitslice;
    }

    int bits[kSbcChannels][kSbcSubbands];
    for (int ch = 0; ch < kSbcChannels; ++ch) {
        for (int s = 0; s < kSbcSubbands; ++s) {
            int bn = bitneed[ch][s];
            if (bn < bitslice + 2) {
                bits[ch][s] = 0;
            } else {
                int b = bn - bitslice;
                if (b > 16) b = 16;
                bits[ch][s] = b;
            }
        }
    }

    // Repartir bits sobrantes respetando estrictamente bitpool (subbanda externa, canal interno según A2DP Spec)
    for (int s = 0; s < kSbcSubbands && bitcount < static_cast<int>(m_bitpool); ++s) {
        for (int ch = 0; ch < kSbcChannels && bitcount < static_cast<int>(m_bitpool); ++ch) {
            if (bits[ch][s] >= 2 && bits[ch][s] < 16) {
                ++bits[ch][s];
                ++bitcount;
            } else if (bitneed[ch][s] == bitslice + 1 && static_cast<int>(m_bitpool) > bitcount + 1) {
                bits[ch][s] = 2;
                bitcount += 2;
            }
        }
    }
    for (int s = 0; s < kSbcSubbands && bitcount < static_cast<int>(m_bitpool); ++s) {
        for (int ch = 0; ch < kSbcChannels && bitcount < static_cast<int>(m_bitpool); ++ch) {
            if (bits[ch][s] >= 2 && bits[ch][s] < 16) {
                ++bits[ch][s];
                ++bitcount;
            } else if (bits[ch][s] == 0 && bitcount + 2 <= static_cast<int>(m_bitpool)) {
                bits[ch][s] = 2;
                bitcount += 2;
            }
        }
    }

    // 4. Empaquetado de cabecera, (join si JS), scale factors, CRC-8 y muestras cuantizadas
    // Byte 1: freq(2b) | blocks=11(2b->16) | mode(2->Stereo, 3->JointStereo) | alloc=0(Loudness) | subbands=1(8)
    const int modeBits = m_jointStereo ? 3 : 2;
    outFrame[0] = 0x9Cu;
    outFrame[1] = static_cast<u8>((freqIdx << 6) | (3 << 4) | (modeBits << 2) | (0 << 1) | 1);
    outFrame[2] = m_bitpool;
    outFrame[3] = 0x00u; // Reservado para CRC-8

    BitWriter bw;
    bw.Init(outFrame, m_frameBytes, 4); // Saltar cabecera de 4 bytes

    if (m_jointStereo) {
        bw.WriteBits(static_cast<u32>(joinByte), 8); // Mascara M/S Joint Stereo real (bit7=sb0 .. bit1=sb6)
    }

    for (int ch = 0; ch < kSbcChannels; ++ch) {
        for (int s = 0; s < kSbcSubbands; ++s) {
            bw.WriteBits(static_cast<u32>(scaleFactor[ch][s] & 0x0F), 4);
        }
    }

    // Calcular CRC-8 sobre outFrame[1], outFrame[2] y bytes de join+scale factors
    const int sfEndByte = m_jointStereo ? 13 : 12;
    u8 crc = 0x0Fu;
    crc = kCrc8Table[crc ^ outFrame[1]];
    crc = kCrc8Table[crc ^ outFrame[2]];
    for (int i = 4; i < sfEndByte; ++i) {
        crc = kCrc8Table[crc ^ outFrame[i]];
    }
    outFrame[3] = crc;

    // Cuantización y escritura de muestras por bloque (sin divisiones float)
    for (int blk = 0; blk < kSbcBlocks; ++blk) {
        for (int ch = 0; ch < kSbcChannels; ++ch) {
            for (int s = 0; s < kSbcSubbands; ++s) {
                const int b = bits[ch][s];
                if (b > 0) {
                    const int sf = scaleFactor[ch][s];
                    float norm = sb[blk][ch][s] * g_invScale[sf]; // [-1.0, +1.0)
                    if (norm < -1.0f) norm = -1.0f;
                    if (norm > 0.999999f) norm = 0.999999f;
                    int qi = static_cast<int>((norm + 1.0f) * g_halfLevels[b]);
                    const int maxQ = static_cast<int>((1u << b) - 2u);
                    if (qi < 0) qi = 0;
                    if (qi > maxQ) qi = maxQ;
                    bw.WriteBits(static_cast<u32>(qi), b);
                }
            }
        }
    }
    bw.Flush();

    return m_frameBytes;
}
