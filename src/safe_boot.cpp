// SPDX-License-Identifier: GPL-3.0-or-later
#include "safe_boot.h"

#ifdef _XBOX
#include <xtl.h>
#else
#include <windows.h>
#endif
#include <stdio.h>
#include <string.h>

#include "health_policy.h"

namespace {

struct Record {
    unsigned char magic[4];
    unsigned char count;
    unsigned char phase;
    unsigned char lastFailed;
    unsigned char zero;
    char          build[24];
    unsigned char sum[4];
};
typedef char assert_record_size[(sizeof(Record) == 36u) ? 1 : -1];

char          g_path[260];
Record        g_rec;
Record        g_before;          // como estaba antes de contar este arranque
SafeBootWhy   g_why = SBW_NORMAL;
volatile LONG g_pending = 0;     // 1: contado y todavia sin decidir

void Checksum(const Record& r, unsigned char out[4]) {
    const unsigned char* p = reinterpret_cast<const unsigned char*>(&r);
    unsigned int h = 2166136261u;
    for (size_t i = 0; i < sizeof(Record) - 4u; ++i) h = (h ^ p[i]) * 16777619u;
    for (int i = 0; i < 4; ++i) out[i] = static_cast<unsigned char>(h >> (24 - 8 * i));
}

bool Valid(const Record& r) {
    unsigned char sum[4];
    Checksum(r, sum);
    return memcmp(r.magic, "ALSB", 4u) == 0 && memcmp(sum, r.sum, 4u) == 0 &&
           r.phase < SBP_COUNT && r.lastFailed < SBP_COUNT;
}

bool Save() {
    if (g_path[0] == '\0') return false;
    Checksum(g_rec, g_rec.sum);
    // Sobre el mismo archivo: no reserva sitio ni lo deja vacio si se corta la luz.
    FILE* f = fopen(g_path, "r+b");
    if (!f) f = fopen(g_path, "wb");
    if (!f) return false;
    bool ok = fwrite(&g_rec, 1u, sizeof(g_rec), f) == sizeof(g_rec);
    if (fflush(f) != 0) ok = false;
    if (fclose(f) != 0) ok = false;
    return ok;
}

bool Take() { return InterlockedCompareExchange(&g_pending, 0, 1) == 1; }

} // namespace

void SafeBoot_Open(const char* dir, const char* buildId, int setting) {
    g_path[0] = '\0';
    g_why = SBW_NORMAL;
    InterlockedExchange(&g_pending, 0);
    memset(&g_rec, 0, sizeof(g_rec));
    if (setting != SAFE_BOOT_OFF && Health_PathAllowed(dir) && strlen(dir) < 230u) {
        _snprintf(g_path, sizeof(g_path) - 1u, "%s\\AnyLink360.arranque", dir);
    }
    Record old;
    memset(&old, 0, sizeof(old));
    if (g_path[0] != '\0') {
        FILE* f = fopen(g_path, "rb");
        if (f) {
            const size_t got = fread(&old, 1u, sizeof(old), f);
            fclose(f);
            if (got == sizeof(old) && Valid(old)) g_rec = old;
        }
    }
    char build[sizeof(g_rec.build)];
    memset(build, 0, sizeof(build));
    if (buildId) _snprintf(build, sizeof(build) - 1u, "%s", buildId);
    if (memcmp(build, g_rec.build, sizeof(build)) != 0) {
        memset(&g_rec, 0, sizeof(g_rec));
        memcpy(g_rec.build, build, sizeof(build));
    }
    memcpy(g_rec.magic, "ALSB", 4u);
    if (g_rec.count != 0u) g_rec.lastFailed = g_rec.phase;
    g_before = g_rec;
    if (setting == SAFE_BOOT_FORCE) g_why = SBW_FORCED;
    else if (g_rec.count >= kSafeBootLimit) g_why = SBW_FAILED_BOOTS;
}

SafeBootWhy SafeBoot_Why() { return g_why; }
SafeBootPhase SafeBoot_LastFailed() { return static_cast<SafeBootPhase>(g_rec.lastFailed); }

const char* SafeBoot_PhaseName(int phase) {
    static const char* const kNames[SBP_COUNT] = {
        "sin anotar", "ajustes", "parches de kernel", "red", "AmpJack", "USB y Bluetooth",
        "mando virtual", "panel de la Guia", "captura de audio", "voz", "primeros segundos"
    };
    return (phase >= 0 && phase < SBP_COUNT) ? kNames[phase] : "?";
}

void SafeBoot_Begin() {
    if (g_why != SBW_NORMAL || g_path[0] == '\0') return;
    if (g_rec.count < 255u) ++g_rec.count;
    g_rec.phase = SBP_UNKNOWN;
    if (Save()) InterlockedExchange(&g_pending, 1);
}

void SafeBoot_Enter(int phase) {
    if (InterlockedCompareExchange(&g_pending, 0, 0) == 0) return;
    g_rec.phase = static_cast<unsigned char>(phase);
    if (g_before.count != 0u) Save();
}

void SafeBoot_Stable() {
    if (g_why == SBW_FAILED_BOOTS) {
        if (g_rec.count < kSafeBootLimit) return;
        g_rec.count = static_cast<unsigned char>(kSafeBootLimit - 1u);
        g_rec.phase = g_rec.lastFailed;
        Save();
        return;
    }
    if (!Take()) return;
    g_rec.count = 0u;
    g_rec.phase = SBP_UNKNOWN;
    g_rec.lastFailed = SBP_UNKNOWN;
    Save();
}

void SafeBoot_Undo() {
    if (!Take()) return;
    g_rec = g_before;
    Save();
}

void SafeBoot_Crashed() {
    if (Take()) Save();
}

void SafeBoot_Clear() {
    InterlockedExchange(&g_pending, 0);
    g_rec.count = 0u;
    g_rec.phase = SBP_UNKNOWN;
    g_rec.lastFailed = SBP_UNKNOWN;
    Save();
}

unsigned long SafeBoot_Pack(int setting) {
    return 0x80000000ul | (static_cast<unsigned long>(setting & 15) << 20) |
           (static_cast<unsigned long>(g_why) << 16) |
           (static_cast<unsigned long>(g_rec.lastFailed) << 8) | g_rec.count;
}
