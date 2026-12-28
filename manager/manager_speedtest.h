// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Test de velocidad de Internet del Manager (Fase E).
// Todo el trabajo de red se ejecuta en un hilo worker; la UI solo lee una
// instantanea protegida y puede cancelar de inmediato con B.

enum AnyLinkSpeedTestState {
    ANYLINK_SPEED_IDLE = 0,
    ANYLINK_SPEED_PING = 1,
    ANYLINK_SPEED_DOWNLOAD = 2,
    ANYLINK_SPEED_DONE = 3,
    ANYLINK_SPEED_CANCELLED = 4,
    ANYLINK_SPEED_ERROR = 5
};

struct AnyLinkSpeedTestSnapshot {
    unsigned long  state;
    unsigned long  progress;       // 0..100
    unsigned long  pingSamplesDone;
    unsigned long  pingSamplesTotal;
    unsigned long  pingMs;         // promedio
    unsigned long  pingMinMs;
    unsigned long  pingMaxMs;
    unsigned long  pingLastMs;
    unsigned long long downloadBytes;
    unsigned long long downloadTotal;
    unsigned long  downloadMs;
    unsigned long  downloadMbpsX100; // Mbps * 100 (2 decimales)
    char           server[64];
    char           message[320];   // mensaje de ui_msg.h, sin traducir
    char           errorText[320];
};

void AnyLinkSpeedTest_Init();
bool AnyLinkSpeedTest_Start();
void AnyLinkSpeedTest_Cancel();
void AnyLinkSpeedTest_Shutdown();
bool AnyLinkSpeedTest_IsBusy();
void AnyLinkSpeedTest_GetSnapshot(AnyLinkSpeedTestSnapshot& out);
