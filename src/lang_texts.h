// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Textos del plugin, para leer y corregir. NO se compila en el plugin: despues de tocar
// algo hay que ejecutar
//   python scripts\gen_lang.py
// que escribe src\lang_utf8.inc, la version UTF-8 comprimida que si va dentro.
// test_lang_texts compara las dos y falla si no dicen lo mismo.
#include "lang.h"

// Indice: LangText. Las 9 lenguas completas; EN es el idioma por defecto.
static const wchar_t* const kLangSource[LANG_COUNT][LT_COUNT] = {
    // ------------------------------------------------------------------ EN
    {
        L"AnyLink 360 loaded", // LT_LOADED
        L"AnyLink 360 safe mode", // LT_SAFE_MODE
        L"AnyLink 360: USB Bluetooth error (see log)", // LT_BT_ERROR
        L"AnyLink 360: USB audio connected", // LT_USB_AUDIO_ON
        L"AnyLink 360: USB audio disconnected", // LT_USB_AUDIO_OFF
        L"AnyLink 360: USB/HID plugin conflict (see Manager)", // LT_CONFLICT
        L"AnyLink 360: %.34s connected", // LT_HID_CONNECTED
        L"AnyLink 360: %.34s disconnected", // LT_HID_DISCONNECTED
        L"AnyLink 360: HID error: %s", // LT_HID_FAILED
        L"AnyLink 360: HID slots full (max %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360: Bluetooth device disconnected", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360: Bluetooth controller limit reached", // LT_BT_LIMIT
        L"AnyLink 360: Bluetooth ACL OK", // LT_BT_ACL_OK
        L"AnyLink 360: Bluetooth error (see log)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360: Bluetooth audio channel closed", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360: Bluetooth A2DP audio active", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360: HFP/SCO not supported, returning to A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360: AVDTP/Bluetooth timeout", // LT_BT_TIMEOUT
        L"AnyLink 360: protected error (see log)", // LT_ERR_PROTECTED
        L"AnyLink 360: disconnecting BT controllers", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360: factory values restored", // LT_FACTORY_RESTORED
        L"AnyLink 360: BT adapter ready", // LT_BT_ADAPTER_READY
        L"AnyLink 360: error starting BT scan", // LT_BT_SCAN_ERROR
        L"AnyLink 360: Bluetooth scan timeout", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360: scan complete (%d found)", // LT_BT_SCAN_DONE
        L"AnyLink 360: missing firmware in Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360: Bluetooth adapter detected", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360: Bluetooth adapter disconnected", // LT_BT_ADAPTER_LOST
        L"AnyLink 360: safe mode (boot.lock). Reboot for normal start", // LT_SAFE_MODE_AUTO
        L"AnyLink 360: Bluetooth dongle not detected. Plug it in again", // LT_BT_RECONNECT_ADAPTER
        L"Sound", // LT_GP_SOUND
        L"Microphone", // LT_GP_MIC
        L"Bluetooth status unavailable.", // LT_GP_BT_UNAVAILABLE
        L"No saved devices.", // LT_GP_NO_SAVED
        L"Disconnect", // LT_GP_DISCONNECT
        L"Connect", // LT_GP_CONNECT
        L"Switch", // LT_GP_CHANGE
        L"Device %d/%d\n%s\n%s\nStatus: %s\nType: %s", // LT_GP_DEVICE_FMT
        L"Connected", // LT_GP_CONNECTED
        L"Disconnected", // LT_GP_DISCONNECTED
        L"Audio", // LT_GP_TYPE_AUDIO
        L"Sound Volume", // LT_GP_VOL_TITLE
        L"Up +10", // LT_GP_VOL_UP
        L"Down -10", // LT_GP_VOL_DOWN
        L"Mute", // LT_GP_MUTE
        L"ON", // LT_GP_ON
        L"Microphone: %u%%  %s", // LT_GP_MIC_FMT
        L"BT: %s\nSound: BT %u%% / USB %u%%\nMicrophone: %u%%%s", // LT_GP_MAIN_FMT
        L"connected", // LT_GP_ST_CONNECTED
        L"ready", // LT_GP_ST_READY
        L"no adapter", // LT_GP_ST_NO_ADAPTER
        L"Disconnect BT Pads", // LT_GP_DISCONNECT_PADS
        L"Audio / Mic", // LT_GP_AUDIO_MIC
        L"Open Manager", // LT_GP_OPEN_MANAGER
        L"AnyLink 360 Manager not found on HDD/USB.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink: Cloud mode (no AmpJack and no Bluetooth audio)", // LT_CLOUD_MODE
        L"the USB port did not accept it", // LT_HID_ERR_USB
        L"its data could not be read", // LT_HID_ERR_DESC
        L"it has no buttons to read", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360: AmpJack GIP audio active", // LT_AJ_AUDIO
        L"AnyLink 360: Xbox Wireless Adapter ready", // LT_AJ_XW_READY
        L"AnyLink 360: Xbox Wireless Adapter firmware missing", // LT_AJ_XW_NO_FW
        L"Copy xone_dongle_02fe.bin to Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Copy xone_dongle_02e6.bin to Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360: Xbox controller connected", // LT_AJ_PAD_ON
        L"AnyLink 360: All 4 controller slots are full", // LT_AJ_SLOTS_FULL
        L"AnyLink 360: Headset microphone muted", // LT_AJ_MIC_OFF
        L"AnyLink 360: Headset microphone unmuted", // LT_AJ_MIC_ON
        L"AnyLink 360: failed boots, minimal start (%d). See Manager", // LT_SAFE_BOOT
        L"AnyLink 360: the XeUnshackle USB patch is not active", // LT_SEC_MISSING
        L"AnyLink 360: automatic mapping for %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360: game profile %.30s", // LT_PROFILE_ON
        L"AnyLink 360: update undone. Restart the console", // LT_UPDATE_UNDONE
        L"AnyLink 360: not enough memory for USB audio, retrying", // LT_MEM_LOW_AUDIO
        L"AnyLink 360: not enough memory for Wi-Fi, retrying", // LT_MEM_LOW_WIFI
        L"AnyLink 360: low memory, USB Ethernet off. Replug it later", // LT_MEM_LOW_ENET
        L"AnyLink 360: not enough memory for phone link, retrying", // LT_MEM_LOW_TETHER
        L"AnyLink 360: another plugin uses the Guide, panel off", // LT_YIELD_GUIDE
        L"AnyLink 360: another plugin runs the pads, AnyLink pads off", // LT_YIELD_PADS
        L"Quick panel", // LT_PN_PANEL
        L"Output", // LT_PN_OUTPUT
        L"Mic volume", // LT_PN_GAIN
        L"Level now", // LT_PN_LEVEL
        L"Input", // LT_PN_INPUT
        L"More settings in Manager", // LT_PN_MORE
        L"Connecting", // LT_PN_CONNECTING
        L"Disconnecting", // LT_PN_CLOSING
        L"Failed", // LT_PN_FAILED
        L"Press the button on the controller", // LT_PN_PRESS
        L"Pair new device", // LT_PN_PAIR
        L"Searching", // LT_PN_SEARCHING
        L"Search again", // LT_PN_AGAIN
        L"Remove", // LT_PN_REMOVE
        L"Disconnect it?", // LT_PN_ASK_OFF
        L"Remove it? The pairing is erased", // LT_PN_ASK_DEL
        L"Yes", // LT_PN_YES
        L"No", // LT_PN_NO
        L"Off", // LT_PN_OFF
        L"Exit", // LT_PN_EXIT
        L"Back", // LT_PN_BACK
        L"Reconnect", // LT_PN_RECONNECT
        L"Network", // LT_PN_NETWORK
        L"Signal", // LT_PN_SIGNAL
        L"Adjust", // LT_PN_ADJUST
        L"None", // LT_PN_NONE
        L"Auto", // LT_PN_AUTO
        L"Restart devices", // LT_PN_RESTART
        L"All", // LT_PN_ALL
        L"USB audio", // LT_PN_USB_AUDIO
        L"USB controllers", // LT_PN_USB_PADS
        L"Restart? Your pad may drop", // LT_PN_ASK_RST
        L"Wait", // LT_PN_WAIT
        L"Ready", // LT_PN_READY
        L"Shared, skipped", // LT_PN_SHARED
        L"Unplug it 10 s", // LT_PN_UNPLUG
        L"Not in cloud gaming", // LT_PN_NOT_CLOUD
        L"Update in progress", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ ES
    {
        L"AnyLink 360 cargado", // LT_LOADED
        L"AnyLink 360 en modo seguro", // LT_SAFE_MODE
        L"AnyLink 360: error USB Bluetooth (ver log)", // LT_BT_ERROR
        L"AnyLink 360: audio USB conectado", // LT_USB_AUDIO_ON
        L"AnyLink 360: audio USB desconectado", // LT_USB_AUDIO_OFF
        L"AnyLink 360: conflicto de plugins USB/HID (ver Manager)", // LT_CONFLICT
        L"AnyLink 360: %.34s conectado", // LT_HID_CONNECTED
        L"AnyLink 360: %.34s desconectado", // LT_HID_DISCONNECTED
        L"AnyLink 360: error HID: %s", // LT_HID_FAILED
        L"AnyLink 360: slots HID llenos (máx. %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360: dispositivo Bluetooth desconectado", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360: límite de mandos BT alcanzado", // LT_BT_LIMIT
        L"AnyLink 360: ACL Bluetooth OK", // LT_BT_ACL_OK
        L"AnyLink 360: error Bluetooth (ver log)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360: canal de audio BT cerrado", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360: audio Bluetooth A2DP activo", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360: HFP/SCO no compatible, volviendo a A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360: tiempo agotado AVDTP/Bluetooth", // LT_BT_TIMEOUT
        L"AnyLink 360: error protegido (ver log)", // LT_ERR_PROTECTED
        L"AnyLink 360: desconectando mandos BT", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360: valores de fábrica restaurados", // LT_FACTORY_RESTORED
        L"AnyLink 360: adaptador BT listo", // LT_BT_ADAPTER_READY
        L"AnyLink 360: error al iniciar la búsqueda BT", // LT_BT_SCAN_ERROR
        L"AnyLink 360: tiempo de búsqueda Bluetooth agotado", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360: búsqueda completa (%d encontrados)", // LT_BT_SCAN_DONE
        L"AnyLink 360: falta firmware en Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360: adaptador Bluetooth detectado", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360: adaptador Bluetooth desconectado", // LT_BT_ADAPTER_LOST
        L"AnyLink 360: modo seguro (boot.lock). Reinicia para salir", // LT_SAFE_MODE_AUTO
        L"AnyLink 360: no se ve el dongle Bluetooth. Reconéctalo", // LT_BT_RECONNECT_ADAPTER
        L"Sonido", // LT_GP_SOUND
        L"Micrófono", // LT_GP_MIC
        L"Estado Bluetooth no disponible.", // LT_GP_BT_UNAVAILABLE
        L"No hay dispositivos guardados.", // LT_GP_NO_SAVED
        L"Desconectar", // LT_GP_DISCONNECT
        L"Conectar", // LT_GP_CONNECT
        L"Cambiar", // LT_GP_CHANGE
        L"Dispositivo %d/%d\n%s\n%s\nEstado: %s\nTipo: %s", // LT_GP_DEVICE_FMT
        L"Conectado", // LT_GP_CONNECTED
        L"Desconectado", // LT_GP_DISCONNECTED
        L"Audio", // LT_GP_TYPE_AUDIO
        L"Volumen de sonido", // LT_GP_VOL_TITLE
        L"Subir +10", // LT_GP_VOL_UP
        L"Bajar -10", // LT_GP_VOL_DOWN
        L"Silenciar", // LT_GP_MUTE
        L"ON", // LT_GP_ON
        L"Micrófono: %u%%  %s", // LT_GP_MIC_FMT
        L"BT: %s\nSonido: BT %u%% / USB %u%%\nMicrófono: %u%%%s", // LT_GP_MAIN_FMT
        L"conectado", // LT_GP_ST_CONNECTED
        L"listo", // LT_GP_ST_READY
        L"sin adaptador", // LT_GP_ST_NO_ADAPTER
        L"Desconectar mandos BT", // LT_GP_DISCONNECT_PADS
        L"Sonido / Mic", // LT_GP_AUDIO_MIC
        L"Abrir Manager", // LT_GP_OPEN_MANAGER
        L"No se encontró AnyLink 360 Manager en HDD/USB.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink: modo Cloud (sin AmpJack y sin audio Bluetooth)", // LT_CLOUD_MODE
        L"el puerto USB no lo aceptó", // LT_HID_ERR_USB
        L"no se pudieron leer sus datos", // LT_HID_ERR_DESC
        L"no tiene botones que leer", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360: audio GIP de AmpJack activo", // LT_AJ_AUDIO
        L"AnyLink 360: Xbox Wireless Adapter listo", // LT_AJ_XW_READY
        L"AnyLink 360: falta el firmware del Xbox Wireless Adapter", // LT_AJ_XW_NO_FW
        L"Copia xone_dongle_02fe.bin en Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Copia xone_dongle_02e6.bin en Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360: mando Xbox conectado", // LT_AJ_PAD_ON
        L"AnyLink 360: los 4 puestos de mando están ocupados", // LT_AJ_SLOTS_FULL
        L"AnyLink 360: micrófono del auricular silenciado", // LT_AJ_MIC_OFF
        L"AnyLink 360: micrófono del auricular activado", // LT_AJ_MIC_ON
        L"AnyLink 360: fallos, arranque mínimo (%d). Ver Manager", // LT_SAFE_BOOT
        L"AnyLink 360: el parche USB de XeUnshackle no está activo", // LT_SEC_MISSING
        L"AnyLink 360: mapeo automático para %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360: perfil de juego %.30s", // LT_PROFILE_ON
        L"AnyLink 360: actualización deshecha. Reinicia la consola", // LT_UPDATE_UNDONE
        L"AnyLink 360: falta memoria para el audio USB, se reintentará", // LT_MEM_LOW_AUDIO
        L"AnyLink 360: falta memoria para el Wi-Fi, se reintentará", // LT_MEM_LOW_WIFI
        L"AnyLink 360: falta memoria. Reconecta luego el Ethernet USB", // LT_MEM_LOW_ENET
        L"AnyLink 360: falta memoria para la red del móvil, reintento", // LT_MEM_LOW_TETHER
        L"AnyLink 360: otro plugin usa la Guía, panel apagado", // LT_YIELD_GUIDE
        L"AnyLink 360: otro plugin lleva los mandos, AnyLink no", // LT_YIELD_PADS
        L"Panel rápido", // LT_PN_PANEL
        L"Salida", // LT_PN_OUTPUT
        L"Ganancia", // LT_PN_GAIN
        L"Nivel actual", // LT_PN_LEVEL
        L"Entrada", // LT_PN_INPUT
        L"Más ajustes en el Manager", // LT_PN_MORE
        L"Conectando", // LT_PN_CONNECTING
        L"Desconectando", // LT_PN_CLOSING
        L"Falló", // LT_PN_FAILED
        L"Pulsa el botón del mando", // LT_PN_PRESS
        L"Emparejar nuevo", // LT_PN_PAIR
        L"Buscando", // LT_PN_SEARCHING
        L"Buscar otra vez", // LT_PN_AGAIN
        L"Quitar", // LT_PN_REMOVE
        L"¿Desconectarlo?", // LT_PN_ASK_OFF
        L"¿Quitarlo? Borra el emparejamiento", // LT_PN_ASK_DEL
        L"Sí", // LT_PN_YES
        L"No", // LT_PN_NO
        L"No", // LT_PN_OFF
        L"Salir", // LT_PN_EXIT
        L"Volver", // LT_PN_BACK
        L"Reconectar", // LT_PN_RECONNECT
        L"Red", // LT_PN_NETWORK
        L"Señal", // LT_PN_SIGNAL
        L"Ajustar", // LT_PN_ADJUST
        L"Ninguna", // LT_PN_NONE
        L"Auto", // LT_PN_AUTO
        L"Reiniciar dispositivos", // LT_PN_RESTART
        L"Todos", // LT_PN_ALL
        L"Audio USB", // LT_PN_USB_AUDIO
        L"Mandos USB", // LT_PN_USB_PADS
        L"¿Reiniciar? Tu mando puede cortarse", // LT_PN_ASK_RST
        L"Espera", // LT_PN_WAIT
        L"Listo", // LT_PN_READY
        L"Compartido, no", // LT_PN_SHARED
        L"Quítalo 10 s", // LT_PN_UNPLUG
        L"No en juego en la nube", // LT_PN_NOT_CLOUD
        L"Actualización en marcha", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ PT
    {
        L"AnyLink 360 carregado", // LT_LOADED
        L"AnyLink 360 em modo seguro", // LT_SAFE_MODE
        L"AnyLink 360: erro USB Bluetooth (ver log)", // LT_BT_ERROR
        L"AnyLink 360: áudio USB ligado", // LT_USB_AUDIO_ON
        L"AnyLink 360: áudio USB desligado", // LT_USB_AUDIO_OFF
        L"AnyLink 360: conflito de plugins USB/HID (ver Manager)", // LT_CONFLICT
        L"AnyLink 360: %.34s ligado", // LT_HID_CONNECTED
        L"AnyLink 360: %.34s desligado", // LT_HID_DISCONNECTED
        L"AnyLink 360: erro HID: %s", // LT_HID_FAILED
        L"AnyLink 360: slots HID cheios (máx. %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360: dispositivo Bluetooth desligado", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360: limite de comandos BT atingido", // LT_BT_LIMIT
        L"AnyLink 360: ACL Bluetooth OK", // LT_BT_ACL_OK
        L"AnyLink 360: erro Bluetooth (ver log)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360: canal de áudio BT fechado", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360: áudio Bluetooth A2DP ativo", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360: HFP/SCO não suportado, a voltar a A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360: tempo esgotado AVDTP/Bluetooth", // LT_BT_TIMEOUT
        L"AnyLink 360: erro protegido (ver log)", // LT_ERR_PROTECTED
        L"AnyLink 360: a desligar comandos BT", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360: valores de fábrica restaurados", // LT_FACTORY_RESTORED
        L"AnyLink 360: adaptador BT pronto", // LT_BT_ADAPTER_READY
        L"AnyLink 360: erro ao iniciar a procura BT", // LT_BT_SCAN_ERROR
        L"AnyLink 360: tempo de procura Bluetooth esgotado", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360: procura concluída (%d encontrados)", // LT_BT_SCAN_DONE
        L"AnyLink 360: falta firmware em Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360: adaptador Bluetooth detetado", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360: adaptador Bluetooth desligado", // LT_BT_ADAPTER_LOST
        L"AnyLink 360: modo seguro (boot.lock). Reinicie para sair", // LT_SAFE_MODE_AUTO
        L"AnyLink 360: dongle Bluetooth não detetado. Volte a ligá-lo", // LT_BT_RECONNECT_ADAPTER
        L"Som", // LT_GP_SOUND
        L"Microfone", // LT_GP_MIC
        L"Estado do Bluetooth indisponível.", // LT_GP_BT_UNAVAILABLE
        L"Nenhum dispositivo guardado.", // LT_GP_NO_SAVED
        L"Desligar", // LT_GP_DISCONNECT
        L"Ligar", // LT_GP_CONNECT
        L"Mudar", // LT_GP_CHANGE
        L"Dispositivo %d/%d\n%s\n%s\nEstado: %s\nTipo: %s", // LT_GP_DEVICE_FMT
        L"Ligado", // LT_GP_CONNECTED
        L"Desligado", // LT_GP_DISCONNECTED
        L"Áudio", // LT_GP_TYPE_AUDIO
        L"Volume do som", // LT_GP_VOL_TITLE
        L"Aumentar +10", // LT_GP_VOL_UP
        L"Diminuir -10", // LT_GP_VOL_DOWN
        L"Silenciar", // LT_GP_MUTE
        L"ON", // LT_GP_ON
        L"Microfone: %u%%  %s", // LT_GP_MIC_FMT
        L"BT: %s\nSom: BT %u%% / USB %u%%\nMicrofone: %u%%%s", // LT_GP_MAIN_FMT
        L"ligado", // LT_GP_ST_CONNECTED
        L"pronto", // LT_GP_ST_READY
        L"sem adaptador", // LT_GP_ST_NO_ADAPTER
        L"Desligar comandos BT", // LT_GP_DISCONNECT_PADS
        L"Som / Mic", // LT_GP_AUDIO_MIC
        L"Abrir Manager", // LT_GP_OPEN_MANAGER
        L"AnyLink 360 Manager não encontrado em HDD/USB.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink: modo Cloud (sem AmpJack e sem áudio Bluetooth)", // LT_CLOUD_MODE
        L"a porta USB não o aceitou", // LT_HID_ERR_USB
        L"não foi possível ler os seus dados", // LT_HID_ERR_DESC
        L"não tem botões para ler", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360: áudio GIP do AmpJack ativo", // LT_AJ_AUDIO
        L"AnyLink 360: Xbox Wireless Adapter pronto", // LT_AJ_XW_READY
        L"AnyLink 360: falta o firmware do Xbox Wireless Adapter", // LT_AJ_XW_NO_FW
        L"Copie xone_dongle_02fe.bin para Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Copie xone_dongle_02e6.bin para Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360: comando Xbox ligado", // LT_AJ_PAD_ON
        L"AnyLink 360: os 4 lugares de comando estão ocupados", // LT_AJ_SLOTS_FULL
        L"AnyLink 360: microfone do auscultador silenciado", // LT_AJ_MIC_OFF
        L"AnyLink 360: microfone do auscultador ativado", // LT_AJ_MIC_ON
        L"AnyLink 360: falhas, início mínimo (%d). Ver Manager", // LT_SAFE_BOOT
        L"AnyLink 360: o patch USB do XeUnshackle não está ativo", // LT_SEC_MISSING
        L"AnyLink 360: mapeamento automático: %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360: perfil de jogo %.30s", // LT_PROFILE_ON
        L"AnyLink 360: atualização anulada. Reinicie a consola", // LT_UPDATE_UNDONE
        L"AnyLink 360: falta memória para o áudio USB, a repetir", // LT_MEM_LOW_AUDIO
        L"AnyLink 360: falta memória para o Wi-Fi, a repetir", // LT_MEM_LOW_WIFI
        L"AnyLink 360: falta memória. Ligue depois a Ethernet USB", // LT_MEM_LOW_ENET
        L"AnyLink 360: falta memória (rede do telemóvel), a repetir", // LT_MEM_LOW_TETHER
        L"AnyLink 360: outro plugin usa o Guia, painel desligado", // LT_YIELD_GUIDE
        L"AnyLink 360: outro plugin gere os comandos, AnyLink não", // LT_YIELD_PADS
        L"Painel rápido", // LT_PN_PANEL
        L"Saída", // LT_PN_OUTPUT
        L"Ganho", // LT_PN_GAIN
        L"Nível atual", // LT_PN_LEVEL
        L"Entrada", // LT_PN_INPUT
        L"Mais opções no Manager", // LT_PN_MORE
        L"Ligando", // LT_PN_CONNECTING
        L"Desligando", // LT_PN_CLOSING
        L"Falhou", // LT_PN_FAILED
        L"Prima o botão do comando", // LT_PN_PRESS
        L"Emparelhar novo", // LT_PN_PAIR
        L"A procurar", // LT_PN_SEARCHING
        L"Procurar de novo", // LT_PN_AGAIN
        L"Remover", // LT_PN_REMOVE
        L"Desligar?", // LT_PN_ASK_OFF
        L"Remover? Apaga o emparelhamento", // LT_PN_ASK_DEL
        L"Sim", // LT_PN_YES
        L"Não", // LT_PN_NO
        L"Não", // LT_PN_OFF
        L"Sair", // LT_PN_EXIT
        L"Voltar", // LT_PN_BACK
        L"Religar", // LT_PN_RECONNECT
        L"Rede", // LT_PN_NETWORK
        L"Sinal", // LT_PN_SIGNAL
        L"Ajustar", // LT_PN_ADJUST
        L"Nenhuma", // LT_PN_NONE
        L"Auto", // LT_PN_AUTO
        L"Reiniciar dispositivos", // LT_PN_RESTART
        L"Todos", // LT_PN_ALL
        L"Áudio USB", // LT_PN_USB_AUDIO
        L"Comandos USB", // LT_PN_USB_PADS
        L"Reiniciar? O comando pode cair", // LT_PN_ASK_RST
        L"Espera", // LT_PN_WAIT
        L"Pronto", // LT_PN_READY
        L"Partilhado, não", // LT_PN_SHARED
        L"Retira-o 10 s", // LT_PN_UNPLUG
        L"Não em jogo na nuvem", // LT_PN_NOT_CLOUD
        L"Atualização em curso", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ FR
    {
        L"AnyLink 360 chargé", // LT_LOADED
        L"AnyLink 360 en mode sans échec", // LT_SAFE_MODE
        L"AnyLink 360 : erreur USB Bluetooth (voir log)", // LT_BT_ERROR
        L"AnyLink 360 : audio USB connecté", // LT_USB_AUDIO_ON
        L"AnyLink 360 : audio USB déconnecté", // LT_USB_AUDIO_OFF
        L"AnyLink 360 : conflit de plugins USB/HID (voir Manager)", // LT_CONFLICT
        L"AnyLink 360 : %.34s connecté", // LT_HID_CONNECTED
        L"AnyLink 360 : %.34s déconnecté", // LT_HID_DISCONNECTED
        L"AnyLink 360 : erreur HID : %s", // LT_HID_FAILED
        L"AnyLink 360 : slots HID pleins (max %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360 : périphérique Bluetooth déconnecté", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360 : limite de manettes BT atteinte", // LT_BT_LIMIT
        L"AnyLink 360 : ACL Bluetooth OK", // LT_BT_ACL_OK
        L"AnyLink 360 : erreur Bluetooth (voir log)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360 : canal audio BT fermé", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360 : audio Bluetooth A2DP actif", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360 : HFP/SCO non pris en charge, retour à A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360 : délai AVDTP/Bluetooth dépassé", // LT_BT_TIMEOUT
        L"AnyLink 360 : erreur protégée (voir log)", // LT_ERR_PROTECTED
        L"AnyLink 360 : déconnexion des manettes BT", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360 : valeurs d'usine restaurées", // LT_FACTORY_RESTORED
        L"AnyLink 360 : adaptateur BT prêt", // LT_BT_ADAPTER_READY
        L"AnyLink 360 : erreur au démarrage de la recherche BT", // LT_BT_SCAN_ERROR
        L"AnyLink 360 : délai de recherche Bluetooth dépassé", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360 : recherche terminée (%d trouvés)", // LT_BT_SCAN_DONE
        L"AnyLink 360 : firmware absent de Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360 : adaptateur Bluetooth détecté", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360 : adaptateur Bluetooth déconnecté", // LT_BT_ADAPTER_LOST
        L"AnyLink 360 : mode sans échec (boot.lock). Redémarrez", // LT_SAFE_MODE_AUTO
        L"AnyLink 360 : dongle Bluetooth non détecté. Rebranchez-le", // LT_BT_RECONNECT_ADAPTER
        L"Son", // LT_GP_SOUND
        L"Microphone", // LT_GP_MIC
        L"État Bluetooth indisponible.", // LT_GP_BT_UNAVAILABLE
        L"Aucun appareil enregistré.", // LT_GP_NO_SAVED
        L"Déconnecter", // LT_GP_DISCONNECT
        L"Connecter", // LT_GP_CONNECT
        L"Changer", // LT_GP_CHANGE
        L"Appareil %d/%d\n%s\n%s\nÉtat : %s\nType : %s", // LT_GP_DEVICE_FMT
        L"Connecté", // LT_GP_CONNECTED
        L"Déconnecté", // LT_GP_DISCONNECTED
        L"Audio", // LT_GP_TYPE_AUDIO
        L"Volume du son", // LT_GP_VOL_TITLE
        L"Augmenter +10", // LT_GP_VOL_UP
        L"Baisser -10", // LT_GP_VOL_DOWN
        L"Muet", // LT_GP_MUTE
        L"ON", // LT_GP_ON
        L"Microphone : %u%%  %s", // LT_GP_MIC_FMT
        L"BT : %s\nSon : BT %u%% / USB %u%%\nMicrophone : %u%%%s", // LT_GP_MAIN_FMT
        L"connecté", // LT_GP_ST_CONNECTED
        L"prêt", // LT_GP_ST_READY
        L"pas d'adaptateur", // LT_GP_ST_NO_ADAPTER
        L"Déconnecter manettes BT", // LT_GP_DISCONNECT_PADS
        L"Son / Micro", // LT_GP_AUDIO_MIC
        L"Ouvrir Manager", // LT_GP_OPEN_MANAGER
        L"AnyLink 360 Manager introuvable sur HDD/USB.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink : mode Cloud (sans AmpJack et sans audio Bluetooth)", // LT_CLOUD_MODE
        L"le port USB l'a refusé", // LT_HID_ERR_USB
        L"ses données sont illisibles", // LT_HID_ERR_DESC
        L"il n'a aucun bouton à lire", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360 : audio GIP AmpJack actif", // LT_AJ_AUDIO
        L"AnyLink 360 : Xbox Wireless Adapter prêt", // LT_AJ_XW_READY
        L"AnyLink 360 : firmware du Xbox Wireless Adapter manquant", // LT_AJ_XW_NO_FW
        L"Copiez xone_dongle_02fe.bin dans Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Copiez xone_dongle_02e6.bin dans Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360 : manette Xbox connectée", // LT_AJ_PAD_ON
        L"AnyLink 360 : les 4 places de manette sont occupées", // LT_AJ_SLOTS_FULL
        L"AnyLink 360 : micro du casque coupé", // LT_AJ_MIC_OFF
        L"AnyLink 360 : micro du casque activé", // LT_AJ_MIC_ON
        L"AnyLink 360 : échecs, démarrage minimal (%d). Voir Manager", // LT_SAFE_BOOT
        L"AnyLink 360 : le patch USB de XeUnshackle n'est pas actif", // LT_SEC_MISSING
        L"AnyLink 360 : mappage automatique : %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360 : profil de jeu %.30s", // LT_PROFILE_ON
        L"AnyLink 360 : mise à jour annulée. Redémarrez la console", // LT_UPDATE_UNDONE
        L"AnyLink 360 : mémoire insuffisante (audio USB), nouvel essai", // LT_MEM_LOW_AUDIO
        L"AnyLink 360 : mémoire insuffisante (Wi-Fi), nouvel essai", // LT_MEM_LOW_WIFI
        L"AnyLink 360 : mémoire faible. Rebranchez l'Ethernet USB", // LT_MEM_LOW_ENET
        L"AnyLink 360 : mémoire insuffisante (téléphone), nouvel essai", // LT_MEM_LOW_TETHER
        L"AnyLink 360 : un autre plugin gère le Guide, panneau éteint", // LT_YIELD_GUIDE
        L"AnyLink 360 : un autre plugin gère les manettes, pas AnyLink", // LT_YIELD_PADS
        L"Panneau rapide", // LT_PN_PANEL
        L"Sortie", // LT_PN_OUTPUT
        L"Gain", // LT_PN_GAIN
        L"Niveau actuel", // LT_PN_LEVEL
        L"Entrée", // LT_PN_INPUT
        L"Plus d'options : Manager", // LT_PN_MORE
        L"Connexion", // LT_PN_CONNECTING
        L"Déconnexion", // LT_PN_CLOSING
        L"Échec", // LT_PN_FAILED
        L"Appuyez sur le bouton de la manette", // LT_PN_PRESS
        L"Associer un appareil", // LT_PN_PAIR
        L"Recherche", // LT_PN_SEARCHING
        L"Chercher encore", // LT_PN_AGAIN
        L"Supprimer", // LT_PN_REMOVE
        L"Déconnecter ?", // LT_PN_ASK_OFF
        L"Supprimer ? Association effacée", // LT_PN_ASK_DEL
        L"Oui", // LT_PN_YES
        L"Non", // LT_PN_NO
        L"Non", // LT_PN_OFF
        L"Sortir", // LT_PN_EXIT
        L"Retour", // LT_PN_BACK
        L"Reconnecter", // LT_PN_RECONNECT
        L"Réseau", // LT_PN_NETWORK
        L"Signal", // LT_PN_SIGNAL
        L"Régler", // LT_PN_ADJUST
        L"Aucun", // LT_PN_NONE
        L"Auto", // LT_PN_AUTO
        L"Redémarrer périphériques", // LT_PN_RESTART
        L"Tous", // LT_PN_ALL
        L"Audio USB", // LT_PN_USB_AUDIO
        L"Manettes USB", // LT_PN_USB_PADS
        L"Redémarrer ? La manette peut couper", // LT_PN_ASK_RST
        L"Patientez", // LT_PN_WAIT
        L"Prêt", // LT_PN_READY
        L"Partagé, ignoré", // LT_PN_SHARED
        L"Débranchez 10 s", // LT_PN_UNPLUG
        L"Pas en jeu cloud", // LT_PN_NOT_CLOUD
        L"Mise à jour en cours", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ RU
    {
        L"AnyLink 360 загружен", // LT_LOADED
        L"AnyLink 360: безопасный режим", // LT_SAFE_MODE
        L"AnyLink 360: ошибка USB Bluetooth (см. лог)", // LT_BT_ERROR
        L"AnyLink 360: USB-аудио подключено", // LT_USB_AUDIO_ON
        L"AnyLink 360: USB-аудио отключено", // LT_USB_AUDIO_OFF
        L"AnyLink 360: конфликт плагинов USB/HID (см. Manager)", // LT_CONFLICT
        L"AnyLink 360: %.34s подключен", // LT_HID_CONNECTED
        L"AnyLink 360: %.34s отключен", // LT_HID_DISCONNECTED
        L"AnyLink 360: ошибка HID: %s", // LT_HID_FAILED
        L"AnyLink 360: слоты HID заняты (макс. %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360: устройство Bluetooth отключено", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360: достигнут лимит геймпадов BT", // LT_BT_LIMIT
        L"AnyLink 360: ACL Bluetooth OK", // LT_BT_ACL_OK
        L"AnyLink 360: ошибка Bluetooth (см. лог)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360: канал аудио BT закрыт", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360: аудио BT A2DP работает", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360: HFP/SCO не поддерживается, возврат к A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360: время ожидания AVDTP/Bluetooth истекло", // LT_BT_TIMEOUT
        L"AnyLink 360: защищенная ошибка (см. лог)", // LT_ERR_PROTECTED
        L"AnyLink 360: отключение геймпадов BT", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360: заводские настройки восстановлены", // LT_FACTORY_RESTORED
        L"AnyLink 360: адаптер BT готов", // LT_BT_ADAPTER_READY
        L"AnyLink 360: ошибка запуска поиска BT", // LT_BT_SCAN_ERROR
        L"AnyLink 360: время поиска Bluetooth истекло", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360: поиск завершен (найдено: %d)", // LT_BT_SCAN_DONE
        L"AnyLink 360: нет прошивки в Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360: адаптер Bluetooth обнаружен", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360: адаптер Bluetooth отключен", // LT_BT_ADAPTER_LOST
        L"AnyLink 360: безопасный режим (boot.lock). Перезагрузите", // LT_SAFE_MODE_AUTO
        L"AnyLink 360: адаптер Bluetooth не найден. Переподключите", // LT_BT_RECONNECT_ADAPTER
        L"Звук", // LT_GP_SOUND
        L"Микрофон", // LT_GP_MIC
        L"Состояние Bluetooth недоступно.", // LT_GP_BT_UNAVAILABLE
        L"Нет сохраненных устройств.", // LT_GP_NO_SAVED
        L"Отключить", // LT_GP_DISCONNECT
        L"Подключить", // LT_GP_CONNECT
        L"Сменить", // LT_GP_CHANGE
        L"Устройство %d/%d\n%s\n%s\nСостояние: %s\nТип: %s", // LT_GP_DEVICE_FMT
        L"Подключено", // LT_GP_CONNECTED
        L"Отключено", // LT_GP_DISCONNECTED
        L"Аудио", // LT_GP_TYPE_AUDIO
        L"Громкость звука", // LT_GP_VOL_TITLE
        L"Громче +10", // LT_GP_VOL_UP
        L"Тише -10", // LT_GP_VOL_DOWN
        L"Без звука", // LT_GP_MUTE
        L"ВКЛ", // LT_GP_ON
        L"Микрофон: %u%%  %s", // LT_GP_MIC_FMT
        L"BT: %s\nЗвук: BT %u%% / USB %u%%\nМикрофон: %u%%%s", // LT_GP_MAIN_FMT
        L"подключено", // LT_GP_ST_CONNECTED
        L"готов", // LT_GP_ST_READY
        L"нет адаптера", // LT_GP_ST_NO_ADAPTER
        L"Отключить геймпады BT", // LT_GP_DISCONNECT_PADS
        L"Звук / Мик.", // LT_GP_AUDIO_MIC
        L"Открыть Manager", // LT_GP_OPEN_MANAGER
        L"AnyLink 360 Manager не найден на HDD/USB.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink: режим Cloud (без AmpJack и без аудио Bluetooth)", // LT_CLOUD_MODE
        L"порт USB не принял его", // LT_HID_ERR_USB
        L"не удалось прочитать его данные", // LT_HID_ERR_DESC
        L"у него нет кнопок для чтения", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360: аудио AmpJack GIP работает", // LT_AJ_AUDIO
        L"AnyLink 360: Xbox Wireless Adapter готов", // LT_AJ_XW_READY
        L"AnyLink 360: нет прошивки Xbox Wireless Adapter", // LT_AJ_XW_NO_FW
        L"Скопируйте xone_dongle_02fe.bin в Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Скопируйте xone_dongle_02e6.bin в Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360: геймпад Xbox подключен", // LT_AJ_PAD_ON
        L"AnyLink 360: все 4 места для геймпадов заняты", // LT_AJ_SLOTS_FULL
        L"AnyLink 360: микрофон гарнитуры выключен", // LT_AJ_MIC_OFF
        L"AnyLink 360: микрофон гарнитуры включен", // LT_AJ_MIC_ON
        L"AnyLink 360: сбои, минимальный запуск (%d). См. Manager", // LT_SAFE_BOOT
        L"AnyLink 360: USB-патч XeUnshackle не активен", // LT_SEC_MISSING
        L"AnyLink 360: автораскладка для %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360: профиль игры %.30s", // LT_PROFILE_ON
        L"AnyLink 360: обновление отменено. Перезапустите консоль", // LT_UPDATE_UNDONE
        L"AnyLink 360: не хватает памяти для USB-звука, будет повтор", // LT_MEM_LOW_AUDIO
        L"AnyLink 360: не хватает памяти для Wi-Fi, будет повтор", // LT_MEM_LOW_WIFI
        L"AnyLink 360: мало памяти. Подключите USB Ethernet позже", // LT_MEM_LOW_ENET
        L"AnyLink 360: мало памяти для сети телефона, будет повтор", // LT_MEM_LOW_TETHER
        L"AnyLink 360: Guide занят другим плагином, панель откл.", // LT_YIELD_GUIDE
        L"AnyLink 360: геймпадами управляет другой плагин", // LT_YIELD_PADS
        L"Панель", // LT_PN_PANEL
        L"Выход звука", // LT_PN_OUTPUT
        L"Усиление", // LT_PN_GAIN
        L"Уровень", // LT_PN_LEVEL
        L"Вход", // LT_PN_INPUT
        L"Еще настройки в Manager", // LT_PN_MORE
        L"Подключение", // LT_PN_CONNECTING
        L"Отключение", // LT_PN_CLOSING
        L"Ошибка", // LT_PN_FAILED
        L"Нажмите кнопку на геймпаде", // LT_PN_PRESS
        L"Новое устройство", // LT_PN_PAIR
        L"Поиск", // LT_PN_SEARCHING
        L"Искать снова", // LT_PN_AGAIN
        L"Удалить", // LT_PN_REMOVE
        L"Отключить?", // LT_PN_ASK_OFF
        L"Удалить? Сопряжение будет стерто", // LT_PN_ASK_DEL
        L"Да", // LT_PN_YES
        L"Нет", // LT_PN_NO
        L"Выкл", // LT_PN_OFF
        L"Выход", // LT_PN_EXIT
        L"Назад", // LT_PN_BACK
        L"Подключить", // LT_PN_RECONNECT
        L"Сеть", // LT_PN_NETWORK
        L"Сигнал", // LT_PN_SIGNAL
        L"Изменить", // LT_PN_ADJUST
        L"Нет", // LT_PN_NONE
        L"Авто", // LT_PN_AUTO
        L"Перезапуск устройств", // LT_PN_RESTART
        L"Все", // LT_PN_ALL
        L"USB-звук", // LT_PN_USB_AUDIO
        L"USB-геймпады", // LT_PN_USB_PADS
        L"Перезапустить? Геймпад отключится", // LT_PN_ASK_RST
        L"Ждите", // LT_PN_WAIT
        L"Готово", // LT_PN_READY
        L"Общий, пропуск", // LT_PN_SHARED
        L"Выньте на 10 с", // LT_PN_UNPLUG
        L"Не в облачной игре", // LT_PN_NOT_CLOUD
        L"Идёт обновление", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ PL
    {
        L"AnyLink 360 załadowany", // LT_LOADED
        L"AnyLink 360: tryb bezpieczny", // LT_SAFE_MODE
        L"AnyLink 360: błąd USB Bluetooth (patrz log)", // LT_BT_ERROR
        L"AnyLink 360: audio USB podłączone", // LT_USB_AUDIO_ON
        L"AnyLink 360: audio USB odłączone", // LT_USB_AUDIO_OFF
        L"AnyLink 360: konflikt pluginów USB/HID (patrz Manager)", // LT_CONFLICT
        L"AnyLink 360: %.34s podłączony", // LT_HID_CONNECTED
        L"AnyLink 360: %.34s odłączony", // LT_HID_DISCONNECTED
        L"AnyLink 360: błąd HID: %s", // LT_HID_FAILED
        L"AnyLink 360: sloty HID pełne (maks. %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360: urządzenie Bluetooth odłączone", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360: osiągnięto limit kontrolerów BT", // LT_BT_LIMIT
        L"AnyLink 360: ACL Bluetooth OK", // LT_BT_ACL_OK
        L"AnyLink 360: błąd Bluetooth (patrz log)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360: kanał audio BT zamknięty", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360: audio Bluetooth A2DP aktywne", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360: HFP/SCO nieobsługiwane, powrót do A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360: przekroczono limit czasu AVDTP/Bluetooth", // LT_BT_TIMEOUT
        L"AnyLink 360: błąd chroniony (patrz log)", // LT_ERR_PROTECTED
        L"AnyLink 360: odłączanie kontrolerów BT", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360: przywrócono ustawienia fabryczne", // LT_FACTORY_RESTORED
        L"AnyLink 360: adapter BT gotowy", // LT_BT_ADAPTER_READY
        L"AnyLink 360: błąd uruchamiania wyszukiwania BT", // LT_BT_SCAN_ERROR
        L"AnyLink 360: przekroczono czas wyszukiwania Bluetooth", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360: wyszukiwanie zakończone (znaleziono: %d)", // LT_BT_SCAN_DONE
        L"AnyLink 360: brak firmware w Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360: wykryto adapter Bluetooth", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360: adapter Bluetooth odłączony", // LT_BT_ADAPTER_LOST
        L"AnyLink 360: tryb bezpieczny (boot.lock). Zrestartuj", // LT_SAFE_MODE_AUTO
        L"AnyLink 360: nie wykryto adaptera Bluetooth. Podłącz znów", // LT_BT_RECONNECT_ADAPTER
        L"Dźwięk", // LT_GP_SOUND
        L"Mikrofon", // LT_GP_MIC
        L"Stan Bluetooth niedostępny.", // LT_GP_BT_UNAVAILABLE
        L"Brak zapisanych urządzeń.", // LT_GP_NO_SAVED
        L"Rozłącz", // LT_GP_DISCONNECT
        L"Połącz", // LT_GP_CONNECT
        L"Zmień", // LT_GP_CHANGE
        L"Urządzenie %d/%d\n%s\n%s\nStan: %s\nTyp: %s", // LT_GP_DEVICE_FMT
        L"Połączono", // LT_GP_CONNECTED
        L"Rozłączono", // LT_GP_DISCONNECTED
        L"Audio", // LT_GP_TYPE_AUDIO
        L"Głośność dźwięku", // LT_GP_VOL_TITLE
        L"Głośniej +10", // LT_GP_VOL_UP
        L"Ciszej -10", // LT_GP_VOL_DOWN
        L"Wycisz", // LT_GP_MUTE
        L"WŁ.", // LT_GP_ON
        L"Mikrofon: %u%%  %s", // LT_GP_MIC_FMT
        L"BT: %s\nDźwięk: BT %u%% / USB %u%%\nMikrofon: %u%%%s", // LT_GP_MAIN_FMT
        L"połączono", // LT_GP_ST_CONNECTED
        L"gotowy", // LT_GP_ST_READY
        L"brak adaptera", // LT_GP_ST_NO_ADAPTER
        L"Rozłącz pady BT", // LT_GP_DISCONNECT_PADS
        L"Dźwięk / Mik.", // LT_GP_AUDIO_MIC
        L"Otwórz Manager", // LT_GP_OPEN_MANAGER
        L"Nie znaleziono AnyLink 360 Manager na HDD/USB.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink: tryb Cloud (bez AmpJack i bez audio Bluetooth)", // LT_CLOUD_MODE
        L"port USB go nie przyjął", // LT_HID_ERR_USB
        L"nie udało się odczytać jego danych", // LT_HID_ERR_DESC
        L"nie ma przycisków do odczytu", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360: audio GIP AmpJack aktywne", // LT_AJ_AUDIO
        L"AnyLink 360: Xbox Wireless Adapter gotowy", // LT_AJ_XW_READY
        L"AnyLink 360: brak firmware Xbox Wireless Adapter", // LT_AJ_XW_NO_FW
        L"Skopiuj xone_dongle_02fe.bin do Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Skopiuj xone_dongle_02e6.bin do Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360: pad Xbox podłączony", // LT_AJ_PAD_ON
        L"AnyLink 360: wszystkie 4 miejsca na pady są zajęte", // LT_AJ_SLOTS_FULL
        L"AnyLink 360: mikrofon słuchawek wyciszony", // LT_AJ_MIC_OFF
        L"AnyLink 360: mikrofon słuchawek włączony", // LT_AJ_MIC_ON
        L"AnyLink 360: błędy, minimalny start (%d). Patrz Manager", // LT_SAFE_BOOT
        L"AnyLink 360: łatka USB XeUnshackle nie jest aktywna", // LT_SEC_MISSING
        L"AnyLink 360: mapowanie automatyczne: %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360: profil gry %.30s", // LT_PROFILE_ON
        L"AnyLink 360: aktualizacja cofnięta. Zrestartuj konsolę", // LT_UPDATE_UNDONE
        L"AnyLink 360: za mało pamięci na dźwięk USB, ponowna próba", // LT_MEM_LOW_AUDIO
        L"AnyLink 360: za mało pamięci na Wi-Fi, ponowna próba", // LT_MEM_LOW_WIFI
        L"AnyLink 360: mało pamięci. Podłącz Ethernet USB później", // LT_MEM_LOW_ENET
        L"AnyLink 360: za mało pamięci na sieć telefonu, ponawiam", // LT_MEM_LOW_TETHER
        L"AnyLink 360: inny plugin używa Guide, panel wyłączony", // LT_YIELD_GUIDE
        L"AnyLink 360: inny plugin obsługuje pady, AnyLink nie", // LT_YIELD_PADS
        L"Szybki panel", // LT_PN_PANEL
        L"Wyjście", // LT_PN_OUTPUT
        L"Czułość", // LT_PN_GAIN
        L"Poziom teraz", // LT_PN_LEVEL
        L"Wejście", // LT_PN_INPUT
        L"Więcej opcji w Managerze", // LT_PN_MORE
        L"Łączenie", // LT_PN_CONNECTING
        L"Rozłączanie", // LT_PN_CLOSING
        L"Błąd", // LT_PN_FAILED
        L"Naciśnij przycisk na padzie", // LT_PN_PRESS
        L"Sparuj nowe", // LT_PN_PAIR
        L"Szukanie", // LT_PN_SEARCHING
        L"Szukaj ponownie", // LT_PN_AGAIN
        L"Usuń", // LT_PN_REMOVE
        L"Rozłączyć?", // LT_PN_ASK_OFF
        L"Usunąć? Kasuje sparowanie", // LT_PN_ASK_DEL
        L"Tak", // LT_PN_YES
        L"Nie", // LT_PN_NO
        L"Wył.", // LT_PN_OFF
        L"Wyjdź", // LT_PN_EXIT
        L"Wstecz", // LT_PN_BACK
        L"Połącz", // LT_PN_RECONNECT
        L"Sieć", // LT_PN_NETWORK
        L"Sygnał", // LT_PN_SIGNAL
        L"Zmień", // LT_PN_ADJUST
        L"Brak", // LT_PN_NONE
        L"Auto", // LT_PN_AUTO
        L"Uruchom ponownie USB", // LT_PN_RESTART
        L"Wszystkie", // LT_PN_ALL
        L"Audio USB", // LT_PN_USB_AUDIO
        L"Pady USB", // LT_PN_USB_PADS
        L"Restart? Pad może się rozłączyć", // LT_PN_ASK_RST
        L"Czekaj", // LT_PN_WAIT
        L"Gotowe", // LT_PN_READY
        L"Wspólny, nie", // LT_PN_SHARED
        L"Odłącz na 10 s", // LT_PN_UNPLUG
        L"Nie w grze w chmurze", // LT_PN_NOT_CLOUD
        L"Trwa aktualizacja", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ DE
    {
        L"AnyLink 360 geladen", // LT_LOADED
        L"AnyLink 360 im abgesicherten Modus", // LT_SAFE_MODE
        L"AnyLink 360: USB-Bluetooth-Fehler (siehe Log)", // LT_BT_ERROR
        L"AnyLink 360: USB-Audio verbunden", // LT_USB_AUDIO_ON
        L"AnyLink 360: USB-Audio getrennt", // LT_USB_AUDIO_OFF
        L"AnyLink 360: USB/HID-Plugin-Konflikt (siehe Manager)", // LT_CONFLICT
        L"AnyLink 360: %.34s verbunden", // LT_HID_CONNECTED
        L"AnyLink 360: %.34s getrennt", // LT_HID_DISCONNECTED
        L"AnyLink 360: HID-Fehler: %s", // LT_HID_FAILED
        L"AnyLink 360: HID-Slots voll (max. %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360: Bluetooth-Gerät getrennt", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360: Limit der BT-Controller erreicht", // LT_BT_LIMIT
        L"AnyLink 360: Bluetooth ACL OK", // LT_BT_ACL_OK
        L"AnyLink 360: Bluetooth-Fehler (siehe Log)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360: BT-Audiokanal geschlossen", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360: Bluetooth-A2DP-Audio aktiv", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360: HFP/SCO nicht unterstützt, zurück zu A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360: AVDTP/Bluetooth-Zeitüberschreitung", // LT_BT_TIMEOUT
        L"AnyLink 360: abgefangener Fehler (siehe Log)", // LT_ERR_PROTECTED
        L"AnyLink 360: BT-Controller werden getrennt", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360: Werkseinstellungen wiederhergestellt", // LT_FACTORY_RESTORED
        L"AnyLink 360: BT-Adapter bereit", // LT_BT_ADAPTER_READY
        L"AnyLink 360: Fehler beim Starten der BT-Suche", // LT_BT_SCAN_ERROR
        L"AnyLink 360: Zeitüberschreitung bei der Bluetooth-Suche", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360: Suche abgeschlossen (%d gefunden)", // LT_BT_SCAN_DONE
        L"AnyLink 360: Firmware fehlt in Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360: Bluetooth-Adapter erkannt", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360: Bluetooth-Adapter getrennt", // LT_BT_ADAPTER_LOST
        L"AnyLink 360: abgesichert (boot.lock). Bitte neu starten", // LT_SAFE_MODE_AUTO
        L"AnyLink 360: Bluetooth-Dongle fehlt. Neu einstecken", // LT_BT_RECONNECT_ADAPTER
        L"Ton", // LT_GP_SOUND
        L"Mikrofon", // LT_GP_MIC
        L"Bluetooth-Status nicht verfügbar.", // LT_GP_BT_UNAVAILABLE
        L"Keine gespeicherten Geräte.", // LT_GP_NO_SAVED
        L"Trennen", // LT_GP_DISCONNECT
        L"Verbinden", // LT_GP_CONNECT
        L"Wechseln", // LT_GP_CHANGE
        L"Gerät %d/%d\n%s\n%s\nStatus: %s\nTyp: %s", // LT_GP_DEVICE_FMT
        L"Verbunden", // LT_GP_CONNECTED
        L"Getrennt", // LT_GP_DISCONNECTED
        L"Audio", // LT_GP_TYPE_AUDIO
        L"Lautstärke", // LT_GP_VOL_TITLE
        L"Lauter +10", // LT_GP_VOL_UP
        L"Leiser -10", // LT_GP_VOL_DOWN
        L"Stumm", // LT_GP_MUTE
        L"AN", // LT_GP_ON
        L"Mikrofon: %u%%  %s", // LT_GP_MIC_FMT
        L"BT: %s\nTon: BT %u%% / USB %u%%\nMikrofon: %u%%%s", // LT_GP_MAIN_FMT
        L"verbunden", // LT_GP_ST_CONNECTED
        L"bereit", // LT_GP_ST_READY
        L"kein Adapter", // LT_GP_ST_NO_ADAPTER
        L"BT-Controller trennen", // LT_GP_DISCONNECT_PADS
        L"Ton / Mikro", // LT_GP_AUDIO_MIC
        L"Manager öffnen", // LT_GP_OPEN_MANAGER
        L"AnyLink 360 Manager auf HDD/USB nicht gefunden.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink: Cloud-Modus (ohne AmpJack und ohne Bluetooth-Audio)", // LT_CLOUD_MODE
        L"der USB-Anschluss hat es abgelehnt", // LT_HID_ERR_USB
        L"seine Daten sind nicht lesbar", // LT_HID_ERR_DESC
        L"es hat keine lesbaren Tasten", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360: AmpJack-GIP-Audio aktiv", // LT_AJ_AUDIO
        L"AnyLink 360: Xbox Wireless Adapter bereit", // LT_AJ_XW_READY
        L"AnyLink 360: Firmware des Xbox Wireless Adapter fehlt", // LT_AJ_XW_NO_FW
        L"Kopiere xone_dongle_02fe.bin nach Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Kopiere xone_dongle_02e6.bin nach Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360: Xbox-Controller verbunden", // LT_AJ_PAD_ON
        L"AnyLink 360: alle 4 Controller-Plätze sind belegt", // LT_AJ_SLOTS_FULL
        L"AnyLink 360: Headset-Mikrofon stummgeschaltet", // LT_AJ_MIC_OFF
        L"AnyLink 360: Headset-Mikrofon eingeschaltet", // LT_AJ_MIC_ON
        L"AnyLink 360: Fehler, Minimalstart (%d). Siehe Manager", // LT_SAFE_BOOT
        L"AnyLink 360: Der USB-Patch von XeUnshackle ist nicht aktiv", // LT_SEC_MISSING
        L"AnyLink 360: autom. Belegung für %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360: Spielprofil %.30s", // LT_PROFILE_ON
        L"AnyLink 360: Update zurückgenommen. Konsole neu starten", // LT_UPDATE_UNDONE
        L"AnyLink 360: zu wenig Speicher für USB-Audio, neuer Versuch", // LT_MEM_LOW_AUDIO
        L"AnyLink 360: zu wenig Speicher für WLAN, neuer Versuch", // LT_MEM_LOW_WIFI
        L"AnyLink 360: wenig Speicher. USB-Ethernet später einstecken", // LT_MEM_LOW_ENET
        L"AnyLink 360: wenig Speicher für Handy-Netz, neuer Versuch", // LT_MEM_LOW_TETHER
        L"AnyLink 360: anderes Plugin nutzt den Guide, Panel aus", // LT_YIELD_GUIDE
        L"AnyLink 360: anderes Plugin steuert die Pads, AnyLink nicht", // LT_YIELD_PADS
        L"Schnellpanel", // LT_PN_PANEL
        L"Ausgabe", // LT_PN_OUTPUT
        L"Pegel", // LT_PN_GAIN
        L"Pegel jetzt", // LT_PN_LEVEL
        L"Eingang", // LT_PN_INPUT
        L"Mehr Optionen im Manager", // LT_PN_MORE
        L"Verbinde", // LT_PN_CONNECTING
        L"Trenne", // LT_PN_CLOSING
        L"Fehler", // LT_PN_FAILED
        L"Taste am Controller drücken", // LT_PN_PRESS
        L"Neues Gerät koppeln", // LT_PN_PAIR
        L"Suche läuft", // LT_PN_SEARCHING
        L"Erneut suchen", // LT_PN_AGAIN
        L"Entfernen", // LT_PN_REMOVE
        L"Trennen?", // LT_PN_ASK_OFF
        L"Entfernen? Kopplung wird gelöscht", // LT_PN_ASK_DEL
        L"Ja", // LT_PN_YES
        L"Nein", // LT_PN_NO
        L"Aus", // LT_PN_OFF
        L"Ende", // LT_PN_EXIT
        L"Zurück", // LT_PN_BACK
        L"Verbinden", // LT_PN_RECONNECT
        L"Netz", // LT_PN_NETWORK
        L"Signal", // LT_PN_SIGNAL
        L"Ändern", // LT_PN_ADJUST
        L"Keine", // LT_PN_NONE
        L"Auto", // LT_PN_AUTO
        L"Geräte neu starten", // LT_PN_RESTART
        L"Alle", // LT_PN_ALL
        L"USB-Audio", // LT_PN_USB_AUDIO
        L"USB-Controller", // LT_PN_USB_PADS
        L"Neu starten? Pad kann abfallen", // LT_PN_ASK_RST
        L"Warten", // LT_PN_WAIT
        L"Bereit", // LT_PN_READY
        L"Geteilt, nicht", // LT_PN_SHARED
        L"10 s abziehen", // LT_PN_UNPLUG
        L"Nicht beim Cloud-Spiel", // LT_PN_NOT_CLOUD
        L"Update läuft", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ ZH
    {
        L"AnyLink 360 已加载", // LT_LOADED
        L"AnyLink 360 安全模式", // LT_SAFE_MODE
        L"AnyLink 360：USB 蓝牙错误（请看日志）", // LT_BT_ERROR
        L"AnyLink 360：USB 音频已连接", // LT_USB_AUDIO_ON
        L"AnyLink 360：USB 音频已断开", // LT_USB_AUDIO_OFF
        L"AnyLink 360：USB/HID 插件冲突（请看 Manager）", // LT_CONFLICT
        L"AnyLink 360：%.34s 已连接", // LT_HID_CONNECTED
        L"AnyLink 360：%.34s 已断开", // LT_HID_DISCONNECTED
        L"AnyLink 360：HID 错误：%s", // LT_HID_FAILED
        L"AnyLink 360：HID 设备已满（最多 %u）", // LT_HID_SLOT_LIMIT
        L"AnyLink 360：蓝牙设备已断开", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360：蓝牙手柄数量已满", // LT_BT_LIMIT
        L"AnyLink 360：蓝牙 ACL 正常", // LT_BT_ACL_OK
        L"AnyLink 360：蓝牙错误（请看日志）", // LT_BT_ERROR_GENERIC
        L"AnyLink 360：蓝牙音频已关闭", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360：蓝牙 A2DP 音频已打开", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360：不支持 HFP/SCO，返回 A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360：AVDTP/蓝牙超时", // LT_BT_TIMEOUT
        L"AnyLink 360：程序错误（请看日志）", // LT_ERR_PROTECTED
        L"AnyLink 360：正在断开蓝牙手柄", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360：已恢复出厂设置", // LT_FACTORY_RESTORED
        L"AnyLink 360：蓝牙适配器已就绪", // LT_BT_ADAPTER_READY
        L"AnyLink 360：无法开始蓝牙搜索", // LT_BT_SCAN_ERROR
        L"AnyLink 360：蓝牙搜索超时", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360：搜索完成（找到 %d 个）", // LT_BT_SCAN_DONE
        L"AnyLink 360：Apps\\AnyLink 360\\firmware 中缺少固件", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360：已检测到蓝牙适配器", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360：蓝牙适配器已断开", // LT_BT_ADAPTER_LOST
        L"AnyLink 360：安全模式（boot.lock）。重新开机后恢复正常", // LT_SAFE_MODE_AUTO
        L"AnyLink 360：未检测到蓝牙适配器。请重新插入", // LT_BT_RECONNECT_ADAPTER
        L"声音", // LT_GP_SOUND
        L"麦克风", // LT_GP_MIC
        L"无法读取蓝牙。", // LT_GP_BT_UNAVAILABLE
        L"没有已保存的设备。", // LT_GP_NO_SAVED
        L"断开", // LT_GP_DISCONNECT
        L"连接", // LT_GP_CONNECT
        L"切换", // LT_GP_CHANGE
        L"设备 %d/%d\n%s\n%s\n连接：%s\n类型：%s", // LT_GP_DEVICE_FMT
        L"已连接", // LT_GP_CONNECTED
        L"未连接", // LT_GP_DISCONNECTED
        L"音频", // LT_GP_TYPE_AUDIO
        L"音量", // LT_GP_VOL_TITLE
        L"调高 +10", // LT_GP_VOL_UP
        L"调低 -10", // LT_GP_VOL_DOWN
        L"静音", // LT_GP_MUTE
        L"开", // LT_GP_ON
        L"麦克风：%u%%  %s", // LT_GP_MIC_FMT
        L"蓝牙：%s\n声音：蓝牙 %u%% / USB %u%%\n麦克风：%u%%%s", // LT_GP_MAIN_FMT
        L"已连接", // LT_GP_ST_CONNECTED
        L"就绪", // LT_GP_ST_READY
        L"无适配器", // LT_GP_ST_NO_ADAPTER
        L"断开蓝牙手柄", // LT_GP_DISCONNECT_PADS
        L"音频 / 麦克风", // LT_GP_AUDIO_MIC
        L"打开 Manager", // LT_GP_OPEN_MANAGER
        L"在硬盘/USB 上未找到 AnyLink 360 Manager。", // LT_GP_MGR_NOT_FOUND
        L"AnyLink：云游戏模式（无 AmpJack 和蓝牙音频）", // LT_CLOUD_MODE
        L"USB 端口不接受该设备", // LT_HID_ERR_USB
        L"无法读取其数据", // LT_HID_ERR_DESC
        L"没有可读取的按键", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360：AmpJack GIP 音频已打开", // LT_AJ_AUDIO
        L"AnyLink 360：Xbox 无线适配器已就绪", // LT_AJ_XW_READY
        L"AnyLink 360：缺少 Xbox 无线适配器固件", // LT_AJ_XW_NO_FW
        L"请将 xone_dongle_02fe.bin 复制到 Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"请将 xone_dongle_02e6.bin 复制到 Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360：Xbox 手柄已连接", // LT_AJ_PAD_ON
        L"AnyLink 360：4 个手柄位置已满", // LT_AJ_SLOTS_FULL
        L"AnyLink 360：耳机麦克风已静音", // LT_AJ_MIC_OFF
        L"AnyLink 360：耳机麦克风已打开", // LT_AJ_MIC_ON
        L"AnyLink 360：开机失败，最简模式（%d）。请看 Manager", // LT_SAFE_BOOT
        L"AnyLink 360：XeUnshackle 的 USB 补丁未打开", // LT_SEC_MISSING
        L"AnyLink 360：%.23s 已自动映射", // LT_PAD_AUTO_MAP
        L"AnyLink 360：游戏配置 %.30s", // LT_PROFILE_ON
        L"AnyLink 360：更新已取消。请重新开机", // LT_UPDATE_UNDONE
        L"AnyLink 360：USB 音频系统资源不足，正在重试", // LT_MEM_LOW_AUDIO
        L"AnyLink 360：Wi-Fi 系统资源不足，正在重试", // LT_MEM_LOW_WIFI
        L"AnyLink 360：系统资源不足，USB 以太网已关闭。请以后重新插入", // LT_MEM_LOW_ENET
        L"AnyLink 360：手机网络系统资源不足，正在重试", // LT_MEM_LOW_TETHER
        L"AnyLink 360：其他插件正在使用 Guide，面板已关闭", // LT_YIELD_GUIDE
        L"AnyLink 360：其他插件正在管理手柄，AnyLink 手柄已关闭", // LT_YIELD_PADS
        L"快捷面板", // LT_PN_PANEL
        L"输出", // LT_PN_OUTPUT
        L"麦克风音量", // LT_PN_GAIN
        L"当前音量", // LT_PN_LEVEL
        L"输入", // LT_PN_INPUT
        L"更多设置请打开 Manager", // LT_PN_MORE
        L"正在连接", // LT_PN_CONNECTING
        L"正在断开", // LT_PN_CLOSING
        L"失败", // LT_PN_FAILED
        L"请按手柄上的按键", // LT_PN_PRESS
        L"配对新设备", // LT_PN_PAIR
        L"正在搜索", // LT_PN_SEARCHING
        L"重新搜索", // LT_PN_AGAIN
        L"移除", // LT_PN_REMOVE
        L"断开连接吗?", // LT_PN_ASK_OFF
        L"移除吗? 配对将被删除", // LT_PN_ASK_DEL
        L"是", // LT_PN_YES
        L"否", // LT_PN_NO
        L"关", // LT_PN_OFF
        L"退出", // LT_PN_EXIT
        L"返回", // LT_PN_BACK
        L"重新连接", // LT_PN_RECONNECT
        L"网络", // LT_PN_NETWORK
        L"信号", // LT_PN_SIGNAL
        L"调整", // LT_PN_ADJUST
        L"无", // LT_PN_NONE
        L"自动", // LT_PN_AUTO
        L"重启设备", // LT_PN_RESTART
        L"全部", // LT_PN_ALL
        L"USB 音频", // LT_PN_USB_AUDIO
        L"USB 手柄", // LT_PN_USB_PADS
        L"重启吗? 您的手柄可能断开", // LT_PN_ASK_RST
        L"等待", // LT_PN_WAIT
        L"就绪", // LT_PN_READY
        L"共用, 已跳过", // LT_PN_SHARED
        L"请拔下 10 秒", // LT_PN_UNPLUG
        L"云游戏中不可用", // LT_PN_NOT_CLOUD
        L"正在更新", // LT_PN_NOT_UPDATE
    },
    // ------------------------------------------------------------------ DA
    {
        L"AnyLink 360 indlæst", // LT_LOADED
        L"AnyLink 360 fejlsikret tilstand", // LT_SAFE_MODE
        L"AnyLink 360: USB-Bluetooth-fejl (se log)", // LT_BT_ERROR
        L"AnyLink 360: USB-lyd tilsluttet", // LT_USB_AUDIO_ON
        L"AnyLink 360: USB-lyd afbrudt", // LT_USB_AUDIO_OFF
        L"AnyLink 360: USB/HID-pluginkonflikt (se Manager)", // LT_CONFLICT
        L"AnyLink 360: %.34s tilsluttet", // LT_HID_CONNECTED
        L"AnyLink 360: %.34s afbrudt", // LT_HID_DISCONNECTED
        L"AnyLink 360: HID-fejl: %s", // LT_HID_FAILED
        L"AnyLink 360: HID-pladser fyldt (maks. %u)", // LT_HID_SLOT_LIMIT
        L"AnyLink 360: Bluetooth-enhed afbrudt", // LT_BT_DEVICE_DISCONNECTED
        L"AnyLink 360: Grænse for BT-controllere nået", // LT_BT_LIMIT
        L"AnyLink 360: Bluetooth ACL OK", // LT_BT_ACL_OK
        L"AnyLink 360: Bluetooth-fejl (se log)", // LT_BT_ERROR_GENERIC
        L"AnyLink 360: Bluetooth-lydkanal lukket", // LT_BT_AUDIO_CLOSED
        L"AnyLink 360: Bluetooth A2DP-lyd aktiv", // LT_BT_AUDIO_ACTIVE
        L"AnyLink 360: HFP/SCO støttes ikke, tilbage til A2DP", // LT_BT_HFP_FALLBACK
        L"AnyLink 360: AVDTP/Bluetooth-timeout", // LT_BT_TIMEOUT
        L"AnyLink 360: beskyttet fejl (se log)", // LT_ERR_PROTECTED
        L"AnyLink 360: afbryder BT-controllere", // LT_BT_DISCONNECT_PADS
        L"AnyLink 360: fabriksindstillinger gendannet", // LT_FACTORY_RESTORED
        L"AnyLink 360: BT-adapter klar", // LT_BT_ADAPTER_READY
        L"AnyLink 360: fejl ved start af BT-søgning", // LT_BT_SCAN_ERROR
        L"AnyLink 360: timeout for Bluetooth-søgning", // LT_BT_SCAN_TIMEOUT
        L"AnyLink 360: søgning fuldført (%d fundet)", // LT_BT_SCAN_DONE
        L"AnyLink 360: firmware mangler i Apps\\AnyLink 360\\firmware", // LT_BT_FIRMWARE_MISSING
        L"AnyLink 360: Bluetooth-adapter fundet", // LT_BT_ADAPTER_DETECTED
        L"AnyLink 360: Bluetooth-adapter afbrudt", // LT_BT_ADAPTER_LOST
        L"AnyLink 360: fejlsikret (boot.lock). Genstart konsollen", // LT_SAFE_MODE_AUTO
        L"AnyLink 360: Bluetooth-dongle ikke fundet. Sæt den i igen", // LT_BT_RECONNECT_ADAPTER
        L"Lyd", // LT_GP_SOUND
        L"Mikrofon", // LT_GP_MIC
        L"Bluetooth-status ikke tilgængelig.", // LT_GP_BT_UNAVAILABLE
        L"Ingen gemte enheder.", // LT_GP_NO_SAVED
        L"Afbryd", // LT_GP_DISCONNECT
        L"Forbind", // LT_GP_CONNECT
        L"Skift", // LT_GP_CHANGE
        L"Enhed %d/%d\n%s\n%s\nStatus: %s\nType: %s", // LT_GP_DEVICE_FMT
        L"Forbundet", // LT_GP_CONNECTED
        L"Afbrudt", // LT_GP_DISCONNECTED
        L"Lyd", // LT_GP_TYPE_AUDIO
        L"Lydstyrke", // LT_GP_VOL_TITLE
        L"Højere +10", // LT_GP_VOL_UP
        L"Lavere -10", // LT_GP_VOL_DOWN
        L"Lydløs", // LT_GP_MUTE
        L"TIL", // LT_GP_ON
        L"Mikrofon: %u%%  %s", // LT_GP_MIC_FMT
        L"BT: %s\nLyd: BT %u%% / USB %u%%\nMikrofon: %u%%%s", // LT_GP_MAIN_FMT
        L"forbundet", // LT_GP_ST_CONNECTED
        L"klar", // LT_GP_ST_READY
        L"ingen adapter", // LT_GP_ST_NO_ADAPTER
        L"Afbryd BT-controllere", // LT_GP_DISCONNECT_PADS
        L"Lyd / Mikro", // LT_GP_AUDIO_MIC
        L"Åbn Manager", // LT_GP_OPEN_MANAGER
        L"AnyLink 360 Manager blev ikke fundet på HDD/USB.", // LT_GP_MGR_NOT_FOUND
        L"AnyLink: Cloud-tilstand (uden AmpJack og Bluetooth-lyd)", // LT_CLOUD_MODE
        L"USB-porten afviste enheden", // LT_HID_ERR_USB
        L"dens data kunne ikke læses", // LT_HID_ERR_DESC
        L"den har ingen knapper at læse", // LT_HID_ERR_NO_INPUT
        L"AnyLink 360: AmpJack GIP-lyd aktiv", // LT_AJ_AUDIO
        L"AnyLink 360: Xbox Wireless Adapter klar", // LT_AJ_XW_READY
        L"AnyLink 360: Firmware til Xbox Wireless Adapter mangler", // LT_AJ_XW_NO_FW
        L"Kopier xone_dongle_02fe.bin til Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02FE
        L"Kopier xone_dongle_02e6.bin til Apps\\AnyLink 360\\firmware", // LT_AJ_COPY_02E6
        L"AnyLink 360: Xbox-controller tilsluttet", // LT_AJ_PAD_ON
        L"AnyLink 360: alle 4 controllerpladser er optaget", // LT_AJ_SLOTS_FULL
        L"AnyLink 360: Headset-mikrofon slået fra", // LT_AJ_MIC_OFF
        L"AnyLink 360: Headset-mikrofon slået til", // LT_AJ_MIC_ON
        L"AnyLink 360: opstartsfejl, minimal start (%d). Se Manager", // LT_SAFE_BOOT
        L"AnyLink 360: XeUnshackle USB-patchen er ikke aktiv", // LT_SEC_MISSING
        L"AnyLink 360: automatisk tildeling: %.23s", // LT_PAD_AUTO_MAP
        L"AnyLink 360: spilprofil %.30s", // LT_PROFILE_ON
        L"AnyLink 360: opdatering fortrudt. Genstart konsollen", // LT_UPDATE_UNDONE
        L"AnyLink 360: for lidt hukommelse til USB-lyd, prøver igen", // LT_MEM_LOW_AUDIO
        L"AnyLink 360: for lidt hukommelse til Wi-Fi, prøver igen", // LT_MEM_LOW_WIFI
        L"AnyLink 360: lav hukommelse. Tilslut USB-Ethernet senere", // LT_MEM_LOW_ENET
        L"AnyLink 360: lav hukommelse til mobilnet, prøver igen", // LT_MEM_LOW_TETHER
        L"AnyLink 360: et andet plugin bruger Guide, panel fra", // LT_YIELD_GUIDE
        L"AnyLink 360: andet plugin styrer controllere, AnyLink fra", // LT_YIELD_PADS
        L"Hurtigpanel", // LT_PN_PANEL
        L"Udgang", // LT_PN_OUTPUT
        L"Mikrofonstyrke", // LT_PN_GAIN
        L"Niveau nu", // LT_PN_LEVEL
        L"Indgang", // LT_PN_INPUT
        L"Flere valg i Manager", // LT_PN_MORE
        L"Forbinder", // LT_PN_CONNECTING
        L"Afbryder", // LT_PN_CLOSING
        L"Fejlede", // LT_PN_FAILED
        L"Tryk på knappen på controlleren", // LT_PN_PRESS
        L"Par ny enhed", // LT_PN_PAIR
        L"Søger", // LT_PN_SEARCHING
        L"Søg igen", // LT_PN_AGAIN
        L"Fjern", // LT_PN_REMOVE
        L"Afbryd?", // LT_PN_ASK_OFF
        L"Fjern? Parringen slettes", // LT_PN_ASK_DEL
        L"Ja", // LT_PN_YES
        L"Nej", // LT_PN_NO
        L"Fra", // LT_PN_OFF
        L"Afslut", // LT_PN_EXIT
        L"Tilbage", // LT_PN_BACK
        L"Forbind igen", // LT_PN_RECONNECT
        L"Netværk", // LT_PN_NETWORK
        L"Signal", // LT_PN_SIGNAL
        L"Juster", // LT_PN_ADJUST
        L"Ingen", // LT_PN_NONE
        L"Auto", // LT_PN_AUTO
        L"Genstart enheder", // LT_PN_RESTART
        L"Alle", // LT_PN_ALL
        L"USB-lyd", // LT_PN_USB_AUDIO
        L"USB-controllere", // LT_PN_USB_PADS
        L"Genstart? Controller kan afbrydes", // LT_PN_ASK_RST
        L"Vent", // LT_PN_WAIT
        L"Klar", // LT_PN_READY
        L"Delt, udeladt", // LT_PN_SHARED
        L"Tag ud i 10 s", // LT_PN_UNPLUG
        L"Ikke under cloud-spil", // LT_PN_NOT_CLOUD
        L"Opdatering i gang", // LT_PN_NOT_UPDATE
    }
};
