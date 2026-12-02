#include "krnl_usbd.h"
#include "bt360_log.h"
#include "bt360_remap.h"
#include "bt360_xinput.h"
#include "bt360_audio.h"
#include "bt360_host.h"
#include "hci_transport_xb360.h"
#include "btstack_port_xb360.h"

#define BT360_VERSION_STR "0.4.0-phase2b-3"

static volatile BOOL g_workerRunning = FALSE;

static VOID BtWorkerThread(PVOID Param) {
    LARGE_INTEGER_K sleep1ms;
    LARGE_INTEGER_K sleep2ms;
    DWORD           lastLogFlushTick = 0;
    (void)Param;

    /* 1 ms tick while streaming A2DP audio (silky smooth SBC cadence), 2 ms otherwise */
    sleep1ms.QuadPart = -10000LL;
    sleep2ms.QuadPart = -20000LL;

    BtLog_Init();
    BtLog_Printf("============================================================");
    BtLog_Printf("BT360 System Plugin v%s iniciado", BT360_VERSION_STR);
    if (XboxKrnlVersion != NULL) {
        BtLog_Printf("Kernel Xbox 360: %u.%u.%u.%u",
                     (unsigned)XboxKrnlVersion->Major,
                     (unsigned)XboxKrnlVersion->Minor,
                     (unsigned)XboxKrnlVersion->Build,
                     (unsigned)XboxKrnlVersion->Qfe);
    }
    BtLog_Printf("Arquitectura: BTstack estatico (Classic HID + BLE HOGP) | Cero CRT en DISPATCH_LEVEL.");

    /* Apply UsbdSecPatch & register USB driver immediately (before bootWait) without resetting USB/Wi-Fi */
    BtRemap_Init();
    BtUsb_RegisterDriver();

    /* Wait briefly for XAM to finish boot initialization before installing XInput/XAM hooks */
    {
        LARGE_INTEGER_K bootWait;
        bootWait.QuadPart = -15000000LL; /* 1.5 s */
        KeDelayExecutionThread(0, FALSE, &bootWait);
    }

    BtXInput_Init();
    BtHost_Init();
    BtLog_FlushToDisk();

    while (g_workerRunning) {
        DWORD now = GetTickCount();

        BtUsb_PollPassive();
        BtPort_RunLoopTick();
        BtHost_TickPassive();

        /* Flush log ring buffer to /Hdd1/bt360.log: every 15000 ms while streaming A2DP (avoids SATA HDD stalls!), 1000 ms otherwise */
        {
            DWORD flushInterval = (BtAudio_GetState() == BT360_AUDIO_STATE_STREAMING) ? 15000u : 1000u;
            if (now - lastLogFlushTick >= flushInterval) {
                lastLogFlushTick = now;
                BtLog_FlushToDisk();
            }
        }

        KeDelayExecutionThread(0, FALSE, (BtAudio_GetState() == BT360_AUDIO_STATE_STREAMING) ? &sleep1ms : &sleep2ms);
    }
}

BOOL APIENTRY DllMain(HANDLE hModule, DWORD dwReason, LPVOID lpReserved) {
    HANDLE   hThread = NULL;
    ULONG    tid     = 0;
    NTSTATUS st;

    (void)hModule;
    (void)lpReserved;

    if (dwReason == DLL_PROCESS_ATTACH) {
        g_workerRunning = TRUE;

        /*
         * Persistent system thread (survives title switches) pinned to Core 2 (HW Thread 4),
         * keeping Core 0 completely free for games and emulators. 48 KB stack for BTstack.
         */
        st = ExCreateThread(
            &hThread,
            0xC000u, /* 48 KB stack */
            &tid,
            XapiThreadStartup,
            BtWorkerThread,
            NULL,
            EX_CREATE_FLAG_SUSPENDED | EX_CREATE_FLAG_SYSTEM
        );

        if (NT_SUCCESS(st) && hThread != NULL) {
            XSetThreadProcessor(hThread, 4);
            SetThreadPriority(hThread, THREAD_PRIORITY_HIGHEST);
            ResumeThread(hThread);
            NtClose(hThread);
        } else {
            g_workerRunning = FALSE;
            return FALSE;
        }
    }

    return TRUE;
}
