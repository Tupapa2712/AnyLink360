// SPDX-License-Identifier: GPL-3.0-or-later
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
    bool DisconnectControllerMac(const char* macStr);     // solo ese mando
    bool SetAudioProfileMode(unsigned long mode);
    bool GetUsbAudioStatus(AnyLinkUsbAudioStatus& outStatus);
    bool GetUsbEnetStatus(AnyLinkUsbEnetStatus& outStatus);
    bool SetUsbEthEnabled(bool enabled);
    bool GetWirelessStatus(AnyLinkWirelessStatus& outStatus);
    bool SetAudioOutputMode(unsigned long mode);
    bool SetUsbAudioVolume(unsigned long volumePercent);
    bool SetUsbAudioMute(bool muted);
    bool SetUsbChannelMode(unsigned long mode);
    bool SetMicMonitor(bool enabled);
    bool StartChannelTest(unsigned long msPerChannel);
    bool GetHidStatus(AnyLinkHidStatus& outStatus);
    bool GetMousehookStatus(AnyLinkMousehookStatus& outStatus);
    bool SetMousehookOption(unsigned long option, unsigned long value);
    bool SetHidOptions(unsigned long mask);
    bool SetRemap(unsigned long target, unsigned long physicalButton);
    bool ResetRemap();
    bool SaveRemap();
    bool SetRemapAxis(unsigned long axis, unsigned long source, unsigned long invert);
    bool SetSwapAB(unsigned long enabled);
    bool SetLsToDpad(unsigned long enabled);
    bool GetLsToDpad(bool& outEnabled);
    bool SetGuitarMode(unsigned long enabled);
    bool SetVibrationScale(unsigned long percent);
    bool GetVibrationScale(unsigned long& outPercent);
    bool SetImpulseTriggers(unsigned long enabled);
    bool GetImpulseTriggers(bool& outEnabled);
    bool GetPluginReleaseVersion(unsigned long& outVersion);
    bool GetPluginBuildVariant(unsigned long& outVariant);
    bool GetPluginPath(char* outPath, unsigned long outSize);
    bool ReloadFirmware(const char* hintAppsDir, char* outFoundPath, unsigned long outSize);
    bool GetRemapExt(AnyLinkRemapExt& outExt);
    bool SetLanguage(unsigned long language);
    bool SetTheme(unsigned long theme);
    bool SetManagerAdvanced(unsigned long enabled);
    bool SetDs4Audio(unsigned long enabled);
    bool SetCloudGamingMode(unsigned long enabled);
    bool GetCloudGamingMode(bool& outEnabled);
    bool SetCloudExitFixes(unsigned long enabled);
    bool GetCloudExitFixes(bool& outEnabled);
    bool SetKbmEnabled(unsigned long enabled);
    bool SetKbmSensitivity(unsigned long value);
    bool SetKbmDeadzone(unsigned long value);
    bool SetKbmInvertY(unsigned long enabled);
    bool SetKbmInvertX(unsigned long enabled);
    bool SetKbmMouseToStick(unsigned long enabled);
    bool SetKbmMousehook(unsigned long enabled);
    bool SupportsKbmMouseOptions() const;
    bool SupportsKbmMousehook() const;
    bool SetKbmKey(unsigned long action, unsigned long keyUsage);
    bool SetKbmMouse(unsigned long action, unsigned long button);
    bool ResetKbm();
    bool SetKbmPreset(unsigned long preset);
    bool SetKbmSensitivityY(unsigned long value);
    bool SetKbmSmoothing(unsigned long value);
    bool GetKbmProfiles(char* outText, unsigned long outSize);
    bool SaveKbmProfile(unsigned long titleId, const char* name);
    bool LoadKbmProfile(unsigned long titleId);
    bool DeleteKbmProfile(unsigned long titleId);
    bool DuplicateKbmProfile(unsigned long srcTitleId, unsigned long dstTitleId, const char* name);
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

    // Informe de dispositivo (op = ANYLINK_DEVREP_*). Devuelve lo que responde el
    // plugin; outInfo.magic queda a 0 si el plugin no tiene la funcion.
    bool DeviceReport(unsigned long op, unsigned long arg, AnyLinkDevReportInfo& outInfo);

    // Fase 6 (op = ANYLINK_PERIPH_*). En QUERY, scope es el TitleID del perfil.
    // Falso tambien si el plugin es anterior y no tiene la funcion.
    bool QueryPeriph(unsigned long index, unsigned long scope, AnyLinkPeriphInfo& outInfo);
    bool ChangePeriph(unsigned long op, const AnyLinkPeriphProfile& profile);

    // Mandos y su mapeo (ANYLINK_PADMAP_*). titleId: de que juego se quiere el modo; 0 = el actual.
    bool QueryPad(unsigned long index, unsigned long titleId, AnyLinkPadMapInfo& outInfo);
    // READ y WRITE usan ioInfo.text, textLen y value; el resto, solo value.
    bool PadMapOp(unsigned long op, unsigned long arg, AnyLinkPadMapInfo& ioInfo);

    // Fase 7 (ANYLINK_FLAG_*). Falso si no hay plugin o es anterior.
    bool GetConfigFlag(unsigned long id, bool& outValue);
    bool SetConfigFlag(unsigned long id, bool value);
    // ANYLINK_GUITAR_*. value: ajuste nuevo o QUERY; al volver, el que quedo.
    bool GuitarOption(unsigned long option, unsigned long& value);
    // WifiUiState; 0 sin adaptador, con wifi=0 o si el plugin es anterior.
    unsigned int WifiState();
    unsigned int TetherState();         // TetherUiState; 0 apagado o si el plugin es anterior
    // Texto de [DIAG-NEWDEV]. false: no hay tantos, o el plugin es anterior.
    bool NewDevice(unsigned long index, char* out, unsigned long cap);
    // Pantalla Wi-Fi (6.0 W8). Con un plugin anterior HasWifi es falso y el resto no hace nada.
    bool HasWifi() const { return m_attached && m_pWifiInfo && m_pWifiList && m_pWifiDo; }
    bool WifiInfo(AnyLinkWifiInfo& out);
    int  WifiList(unsigned long kind, AnyLinkWifiNet* out, int cap);
    // Guardados con su estado (BT_LINK_*); 0 con un plugin que no lo sabe decir.
    int  BtDevices(AnyLinkBtDevice* out, int cap);
    // Corta ese dispositivo y no lo vuelve a llamar solo. Con un plugin anterior a esto, lo de antes.
    bool BtDisconnect(const char* macStr, bool audio);
    // ANYLINK_WIFI_R_*; 0xFF si no se pudo llamar.
    // Arranque seguro: 0 si el plugin no lo tiene (ver ANYLINK_ORD_SAFE_BOOT).
    unsigned long SafeBoot(unsigned long op, unsigned long arg);
    unsigned long Cloud(unsigned long op, unsigned long arg);      // 0: plugin anterior
    unsigned long DevRestart(unsigned long op, unsigned long arg); // 0: plugin anterior
    unsigned int WifiDo(unsigned long op, unsigned long value, const AnyLinkWifiRequest* request);

    // Lee las últimas líneas del log sin bloquear (llamar solo al abrir Diagnóstico o refrescar).
    bool ReadLogTail(char lines[10][120], int& outLineCount);
    // Ultimos cap-1 bytes del log (para el informe de problema).
    bool ReadLogRaw(char* out, size_t cap);

private:
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetVersion)();
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetStatus)(struct AnyLinkIpcStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetUsbStatus)(struct AnyLinkUsbAudioStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetWirelessStatus)(struct AnyLinkWirelessStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetUsbEnetStatus)(struct AnyLinkUsbEnetStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetHidStatus)(struct AnyLinkHidStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetMousehookStatus)(struct AnyLinkMousehookStatus* outStatus);
    typedef unsigned long (ANYLINK_IPC_CALL *FnNoArg)();
    typedef unsigned long (ANYLINK_IPC_CALL *FnStr)(const char* s);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlong)(unsigned long v);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlongUlong)(unsigned long a, unsigned long b);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlongUlongUlong)(unsigned long a, unsigned long b, unsigned long c);
    typedef unsigned long (ANYLINK_IPC_CALL *FnGetRemapExt)(struct AnyLinkRemapExt* outExt);
    typedef unsigned long (ANYLINK_IPC_CALL *FnStrUlong)(char* s, unsigned long n);
    typedef unsigned long (ANYLINK_IPC_CALL *FnConstStrUlong)(const char* s, unsigned long n);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlongConstStr)(unsigned long a, const char* s);
    typedef unsigned long (ANYLINK_IPC_CALL *FnUlongUlongConstStr)(unsigned long a, unsigned long b, const char* s);
    typedef unsigned long (ANYLINK_IPC_CALL *FnDeviceReport)(unsigned long op, unsigned long arg, struct AnyLinkDevReportInfo* outInfo);
    typedef unsigned long (ANYLINK_IPC_CALL *FnPeriph)(unsigned long op, unsigned long arg, struct AnyLinkPeriphInfo* ioInfo);
    typedef unsigned long (ANYLINK_IPC_CALL *FnPadMap)(unsigned long op, unsigned long arg, struct AnyLinkPadMapInfo* ioInfo);
    typedef unsigned long (ANYLINK_IPC_CALL *FnWifiInfo)(struct AnyLinkWifiInfo* ioInfo);
    typedef unsigned long (ANYLINK_IPC_CALL *FnWifiList)(unsigned long kind, unsigned long index, struct AnyLinkWifiNet* outNet);
    typedef unsigned long (ANYLINK_IPC_CALL *FnBtDevice)(unsigned long op, unsigned long arg, struct AnyLinkBtDevice* io);
    typedef unsigned long (ANYLINK_IPC_CALL *FnWifiDo)(unsigned long op, unsigned long value, const struct AnyLinkWifiRequest* request);
    typedef unsigned long (ANYLINK_IPC_CALL *FnReloadFw)(const char* hint, char* outPath, unsigned long outSize);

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
    FnStr        m_pDisconnectControllerMac;
    FnUlong      m_pSetAudioProfileMode;
    FnGetUsbStatus m_pGetUsbAudioStatus;
    FnGetWirelessStatus m_pGetWirelessStatus;
    FnGetUsbEnetStatus m_pGetUsbEnetStatus;
    FnUlong      m_pSetUsbEthEnabled;
    FnReloadFw   m_pReloadFirmware;
    FnUlong      m_pSetAudioOutputMode;
    FnUlong      m_pSetUsbAudioVolume;
    FnUlong      m_pSetUsbAudioMute;
    FnUlong      m_pSetUsbChannelMode;
    FnUlong      m_pSetMicMonitor;
    FnUlong      m_pStartChannelTest;
    FnGetHidStatus m_pGetHidStatus;
    FnGetMousehookStatus m_pGetMousehookStatus;
    FnUlongUlong m_pSetMousehookOption;
    FnUlong      m_pSetHidOptions;
    FnUlongUlong m_pSetRemap;
    FnNoArg      m_pResetRemap;
    FnNoArg      m_pSaveRemap;
    FnUlongUlongUlong m_pSetRemapAxis;
    FnUlong      m_pSetSwapAB;
    FnUlong      m_pSetGuitarMode;
    FnGetRemapExt m_pGetRemapExt;
    FnUlong      m_pSetLanguage;
    FnUlong      m_pSetTheme;
    FnUlong      m_pSetManagerAdvanced;
    FnUlong      m_pSetDs4Audio;
    FnUlong      m_pSetCloudGamingMode;
    FnNoArg      m_pGetCloudGamingMode;
    FnUlong      m_pSetCloudExitFixes;
    FnNoArg      m_pGetCloudExitFixes;
    FnUlong      m_pSetKbmEnabled;
    FnUlong      m_pSetKbmSensitivity;
    FnUlong      m_pSetKbmDeadzone;
    FnUlong      m_pSetKbmInvertY;
    FnUlong      m_pSetKbmInvertX;
    FnUlong      m_pSetKbmMouseToStick;
    FnUlong      m_pSetKbmMousehook;
    FnUlongUlong m_pSetKbmKey;
    FnUlongUlong m_pSetKbmMouse;
    FnNoArg      m_pResetKbm;
    FnUlong      m_pSetKbmPreset;
    FnUlong      m_pSetKbmSensitivityY;
    FnUlong      m_pSetKbmSmoothing;
    FnStrUlong   m_pGetKbmProfiles;
    FnUlongConstStr m_pSaveKbmProfile;
    FnUlong      m_pLoadKbmProfile;
    FnUlong      m_pDeleteKbmProfile;
    FnUlongUlongConstStr m_pDuplicateKbmProfile;
    FnNoArg      m_pDisconnectControllers;
    FnNoArg      m_pPrepareExit;
    FnNoArg      m_pFactoryReset;
    FnStrUlong   m_pGetTitleExceptions;
    FnStrUlong   m_pGetSeenTitles;
    FnUlongUlong m_pSetTitleException;
    FnUlong      m_pRemoveTitleException;
    FnNoArg      m_pGetCurrentTitleId;
    FnUlong      m_pSetGuideSuppress;
    FnUlong      m_pSetLsToDpad;
    FnNoArg      m_pGetLsToDpad;
    FnUlong      m_pSetVibrationScale;
    FnNoArg      m_pGetVibrationScale;
    FnUlong      m_pSetImpulseTriggers;
    FnNoArg      m_pGetImpulseTriggers;
    FnNoArg      m_pGetReleaseVersion;
    FnNoArg      m_pGetBuildVariant;
    FnStrUlong   m_pGetPluginPath;
    FnDeviceReport m_pDeviceReport;
    FnPeriph     m_pPeriph;
    FnPadMap     m_pPadMap;
    FnUlongUlong m_pConfigFlag;
    FnUlongUlong m_pGuitarOption;
    FnUlong      m_pWifiGet;
    typedef unsigned long (ANYLINK_IPC_CALL *FnNewDevice)(unsigned long index, char* text, unsigned long cap);
    FnNewDevice  m_pNewDevice;
    FnWifiInfo   m_pWifiInfo;
    FnWifiList   m_pWifiList;
    FnBtDevice   m_pBtDevice;
    FnWifiDo     m_pWifiDo;
    FnUlongUlong m_pSafeBoot;
    FnUlongUlong m_pCloud;
    FnUlongUlong m_pDevRestart;
};
