#pragma once

#include "../src/anylink_ipc.h"

class AnyLinkIpcClient {
public:
    AnyLinkIpcClient();

    bool TryAttach();
    bool IsAttached() const { return m_attached; }

    bool PollStatus(AnyLinkIpcStatus& outStatus);
    bool StartScan();
    bool StopScan();
    bool ConnectDevice(const char* macStr);
    bool DisconnectDevice();
    bool SetVolume(unsigned long volumePercent);
    bool SetMute(bool muted);
    bool SetTestTone(bool enable);
    bool SaveConfig();
    bool ForgetSavedDevice();
    bool ForgetDeviceByMac(const char* macStr);
    bool SetAudioProfileMode(unsigned long mode);
    bool GetUsbAudioStatus(AnyLinkUsbAudioStatus& outStatus);
    bool SetAudioOutputMode(unsigned long mode);
    bool SetUsbAudioVolume(unsigned long volumePercent);
    bool SetUsbAudioMute(bool muted);
    bool SetUsbChannelMode(unsigned long mode);
    bool SetMicMonitor(bool enabled);
    bool StartChannelTest(unsigned long msPerChannel);
    bool GetHidStatus(AnyLinkHidStatus& outStatus);
    bool SetHidOptions(unsigned long mask);
    bool SetRemap(unsigned long target, unsigned long physicalButton);
    bool ResetRemap();
    bool SaveRemap();
    bool SetRemapAxis(unsigned long axis, unsigned long source, unsigned long invert);
    bool SetSwapAB(unsigned long enabled);
    bool GetRemapExt(AnyLinkRemapExt& outExt);
    bool SetLanguage(unsigned long language);
    bool SetTheme(unsigned long theme);
    bool SetManagerAdvanced(unsigned long enabled);
    bool SetKbmEnabled(unsigned long enabled);
    bool SetKbmSensitivity(unsigned long value);
    bool SetKbmDeadzone(unsigned long value);
    bool SetKbmInvertY(unsigned long enabled);
    bool SetKbmKey(unsigned long action, unsigned long keyUsage);
    bool SetKbmMouse(unsigned long action, unsigned long button);
    bool ResetKbm();
    bool DisconnectControllers();
    bool PrepareExit();
    bool FactoryReset();

    // Emulacion por titulo (listas de texto con lineas "0xXXXXXXXX").
    bool GetTitleExceptions(char* outText, unsigned long outSize);
    bool GetSeenTitles(char* outText, unsigned long outSize);
    bool SetTitleException(unsigned long titleId, unsigned long excluded);
    bool RemoveTitleException(unsigned long titleId);
    bool GetCurrentTitleId(unsigned long& outId);
    bool SetGuideSuppress(unsigned long suppress);

    // Lee las últimas líneas del log sin bloquear (llamar solo al abrir Diagnóstico o refrescar).
    bool ReadLogTail(char lines[10][120], int& outLineCount);

private:
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetVersion)();
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetStatus)(struct AnyLinkIpcStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetUsbStatus)(struct AnyLinkUsbAudioStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetHidStatus)(struct AnyLinkHidStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnNoArg)();
    typedef unsigned long (ANYLINK_IPC_CALL *FnStr)(const char* s);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlong)(unsigned long v);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlongUlong)(unsigned long a, unsigned long b);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlongUlongUlong)(unsigned long a, unsigned long b, unsigned long c);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetRemapExt)(struct AnyLinkRemapExt* outExt);
    typedef unsigned long (ANYLINK_IPC_CALL *FnStrUlong)(char* s, unsigned long n);

    bool         m_attached;
    FnGetVersion m_pGetVersion;
    FnGetStatus  m_pGetStatus;
    FnNoArg      m_pStartScan;
    FnNoArg      m_pStopScan;
    FnStr        m_pConnectDevice;
    FnNoArg      m_pDisconnectDevice;
    FnUlong      m_pSetVolume;
    FnUlong      m_pSetMute;
    FnUlong      m_pStartTestTone;
    FnNoArg      m_pSaveConfig;
    FnNoArg      m_pForgetSavedDevice;
    FnStr        m_pForgetDeviceByMac;
    FnUlong      m_pSetAudioProfileMode;
    FnGetUsbStatus m_pGetUsbAudioStatus;
    FnUlong      m_pSetAudioOutputMode;
    FnUlong      m_pSetUsbAudioVolume;
    FnUlong      m_pSetUsbAudioMute;
    FnUlong      m_pSetUsbChannelMode;
    FnUlong      m_pSetMicMonitor;
    FnUlong      m_pStartChannelTest;
    FnGetHidStatus m_pGetHidStatus;
    FnUlong      m_pSetHidOptions;
    FnUlongUlong m_pSetRemap;
    FnNoArg      m_pResetRemap;
    FnNoArg      m_pSaveRemap;
    FnUlongUlongUlong m_pSetRemapAxis;
    FnUlong      m_pSetSwapAB;
    FnGetRemapExt m_pGetRemapExt;
    FnUlong      m_pSetLanguage;
    FnUlong      m_pSetTheme;
    FnUlong      m_pSetManagerAdvanced;
    FnUlong      m_pSetKbmEnabled;
    FnUlong      m_pSetKbmSensitivity;
    FnUlong      m_pSetKbmDeadzone;
    FnUlong      m_pSetKbmInvertY;
    FnUlongUlong m_pSetKbmKey;
    FnUlongUlong m_pSetKbmMouse;
    FnNoArg      m_pResetKbm;
    FnNoArg      m_pDisconnectControllers;
    FnNoArg      m_pPrepareExit;
    FnNoArg      m_pFactoryReset;
    FnStrUlong   m_pGetTitleExceptions;
    FnStrUlong   m_pGetSeenTitles;
    FnUlongUlong m_pSetTitleException;
    FnUlong      m_pRemoveTitleException;
    FnNoArg      m_pGetCurrentTitleId;
    FnUlong      m_pSetGuideSuppress;
};
