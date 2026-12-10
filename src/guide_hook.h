#pragma once

#include "usb_bt_detector.h"
#include "audio_manager_ui.h"
#include "xbox_hooks.h"

// Título completo del panel de configuración dentro de la Guía Xbox (cabe sin truncarse)
static const wchar_t* const kGuideMenuFullTitle = L"AnyLink 360 - Bluetooth y Audio";

// Etiqueta visible en la pestaña Multimedia de la Guía Xbox
static const wchar_t* const kGuideMenuButtonLabel = L"Configurar BT y Audio";

// Integra el manager de AnyLink 360 en el menú Guía (hud.xex) mediante detours PowerPC
// con trampolín en .text y hooks XEX2 encadenados (compatible con Stealth Servers).
class GuideMenuHook {
public:
    GuideMenuHook();

    // Instala los hooks encadenados en hud.xex / xam.xex (714, 855, 857, 858, 867, 863, 421).
    bool Install(AudioManagerUI* uiController);

    // Restaura todos los trampolines e IAT hooks originales (SafeShutdown).
    void Uninstall();

    // Devuelve true una vez cuando el usuario pulsa la opción en la Guía Xbox.
    bool ConsumeOpenMenuRequest();

    void UpdateAdapterState(const DetectedBtDevice& device);
    bool IsInstalled() const { return m_installed; }

private:
    bool m_installed;
    DetectedBtDevice m_lastDevice;

    IatHookRecord        m_hookMsgBox;         // hud.xex -> xam.xex@714 (XamShowMessageBoxUI)
    TrampolineHookRecord m_trampMsgBox;        // Fallback trampolín en .text para xam.xex@714
    IatHookRecord        m_hookSceneCreate;    // hud.xex -> xam.xex@855 (XuiSceneCreate)
    IatHookRecord        m_hookSceneNavFirst;  // hud.xex -> xam.xex@857 (XuiSceneNavigateFirst)
    IatHookRecord        m_hookSceneNavFwd;    // hud.xex -> xam.xex@858 (XuiSceneNavigateForward)
    TrampolineHookRecord m_trampXuiSetText;    // xam.xex@867 (XuiTextElementSetText)
    TrampolineHookRecord m_trampXuiSendMsg;    // xam.xex@863 (XuiSendMessage)
    TrampolineHookRecord m_trampBubbleMsg;     // xam.xex@802 (XuiBubbleMessage)
    IatHookRecord        m_hookXuiSetText;     // Fallback IAT si trampolín @867 aborta
    IatHookRecord        m_hookXuiSendMsg;     // Fallback IAT si trampolín @863 aborta
    IatHookRecord        m_hookBubbleMsg;      // Fallback IAT si trampolín @802 aborta
    IatHookRecord        m_hookLaunchTitleEx;  // hud.xex -> xam.xex@421 (XamLoaderLaunchTitleEx)
};
