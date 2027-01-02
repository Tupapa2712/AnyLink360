// SPDX-License-Identifier: GPL-3.0-or-later
// Archivo en UTF-8 con BOM. Los textos van como L"" porque el compilador del
// XDK pasa los literales normales a la pagina de codigos del PC; en el primer
// uso se convierten una sola vez a UTF-8, que es lo que dibuja el renderer.
#include "i18n.h"

#include <stdlib.h>

namespace {

const wchar_t* const kTexts[ML_COUNT][MT_COUNT] = {
    // ---------------------------------------------------------------- EN
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"BLUETOOTH AUDIO", // MT_HUB_AUDIO_BT
        L"USB AUDIO", // MT_HUB_AUDIO_USB
        L"CONTROLS & PERIPHERALS", // MT_HUB_CONTROLS
        L"DIAGNOSTICS", // MT_HUB_DIAG
        L"SETTINGS", // MT_HUB_CONFIG
        L"LANGUAGE", // MT_LANGUAGE
        L"USB HID CAPTURE", // MT_CTRL_CAPTURE
        L"BATTERY", // MT_CTRL_BATTERY
        L"VIRTUAL XINPUT PAD", // MT_CTRL_VIRTUAL
        L"GENERIC HID (EXP.)", // MT_CTRL_GENERIC
        L"KEYBOARD / MOUSE", // MT_CTRL_KBM
        L"CONTROLLER TESTER / VIBRATION", // MT_CTRL_TEST
        L"REMAP BUTTONS", // MT_CTRL_REMAP
        L"ON", // MT_ON
        L"OFF", // MT_OFF
        L"AUTO", // MT_DEFAULT
        L"NONE", // MT_NONE
        L"ENABLED", // MT_ENABLED
        L"DISABLED", // MT_DISABLED
        L"NOT REPORTED", // MT_NO_REPORT
        L"WIRED", // MT_WIRED
        L"REMAP CONTROLS", // MT_REMAP_TITLE
        L"Press the button to assign...", // MT_REMAP_WAIT
        L"Assigned", // MT_REMAP_DONE
        L"No button detected (timeout)", // MT_REMAP_TIMEOUT
        L"RESET TO AUTO", // MT_REMAP_RESET
        L"SELECT", // MT_PROMPT_SELECT
        L"BACK", // MT_PROMPT_BACK
        L"CHANGE", // MT_PROMPT_CHANGE
        L"FORGET BT", // MT_PROMPT_FORGET
        L"CAPTURE", // MT_PROMPT_CAPTURE
        L"RESET", // MT_PROMPT_RESET
        L"SETTINGS SAVED", // MT_TOAST_SAVED
        L"RECONNECT THE DEVICE", // MT_TOAST_REPLUG
        L"REMAP RESET", // MT_TOAST_RESET
        L"HID CAPTURE OFF. Enable it in row 1 and reconnect.", // MT_CAPTURE_OFF
        L"NO HID CONTROLLER CONNECTED (USB / BT)", // MT_NO_HID
        L"BLUETOOTH A2DP / HFP & AUDIO CONTROL", // MT_HUB_SUBTITLE
        L"EXIT", // MT_EXIT
        L"[PRESS A]", // MT_PRESS_A
        L"READY", // MT_READY
        L"INIT", // MT_INIT
        L"WAITING", // MT_WAITING
        L"ACTIVE", // MT_ACTIVE
        L"FREE", // MT_FREE
        L"CONNECTED", // MT_CONNECTED
        L"UNAVAILABLE", // MT_UNAVAILABLE
        L"PLUGIN ACTIVE: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"WARNING: PLUGIN AnyLink360.xex NOT FOUND", // MT_PLUGIN_NOT_FOUND
        L"PLUGIN ON DISK - REBOOT CONSOLE", // MT_PLUGIN_ON_DISK
        L"LOAD AnyLink360.xex IN DASHLAUNCH (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"PRESS (A) TO RETRY OR (B) TO GO BACK", // MT_PLUGIN_RETRY_HINT
        L"SCAN BT DEVICES", // MT_BT_SCAN
        L"STOP BT SCAN", // MT_BT_STOP_SCAN
        L"[SCANNING...]", // MT_BT_SCANNING
        L"DISCONNECT DEVICE", // MT_BT_DISCONNECT
        L"FORGET SAVED", // MT_BT_FORGET
        L"CONNECT", // MT_PROMPT_CONNECT
        L"DISCONNECT", // MT_PROMPT_DISCONNECT
        L"L/R AUDIO OUTPUT & HFP MIC INPUT", // MT_AUDIO_HDR
        L"BLUETOOTH VOLUME", // MT_AUDIO_VOL
        L"MUTE AUDIO", // MT_AUDIO_MUTE
        L"A2DP / HFP MODE", // MT_AUDIO_PROFILE
        L"440 HZ TONE", // MT_AUDIO_TONE
        L"SAVE CONFIG.INI", // MT_AUDIO_SAVE
        L"USB DEVICE", // MT_USB_DEVICE
        L"USB CHANNELS", // MT_USB_CHANNELS
        L"USB VOLUME", // MT_USB_VOL
        L"MUTE USB", // MT_USB_MUTE
        L"OUTPUT ROUTE", // MT_USB_OUTPUT
        L"TEST CHANNELS", // MT_USB_TEST
        L"REFRESH LOG", // MT_DIAG_REFRESH
        L"LATEST LINES OF AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"SAVE CONFIGURATION", // MT_CFG_SAVE
        L"RECONNECT LAST BT", // MT_CFG_RECONNECT
        L"FORGET SAVED BT", // MT_CFG_FORGET
        L"VERIFY IPC", // MT_CFG_IPC
        L"THEME / COLOR", // MT_THEME
        L"EXIT TO DASHBOARD", // MT_CFG_EXIT
        L"GREEN", // MT_THEME_GREEN
        L"BLUE", // MT_THEME_BLUE
        L"RED", // MT_THEME_RED
        L"ORANGE", // MT_THEME_ORANGE
        L"PURPLE", // MT_THEME_PURPLE
        L"GAMEPAD TESTER & VIBRATION", // MT_TESTER_TITLE
        L"HOLD X: VIBRATE  |  HOLD Y: CLEAR MIN/MAX  |  HOLD B: BACK", // MT_TESTER_HOLD_HINT
        L"VIBRATING SELECTED PLAYER (0.7 S)", // MT_TESTER_VIB_TOAST
        L"NO CONTROLLER ON THIS PORT", // MT_TESTER_NO_PAD
        L"A = CAPTURE | LEFT/RIGHT = CHANGE | X = RESET", // MT_REMAP_HINT
        L"DISCONNECT BT CONTROLLERS", // MT_CTRL_DISCONNECT_PADS
        L"RESET BUTTON MAPPING", // MT_CTRL_RESET_REMAP
        L"FACTORY RESET (ALL + BT)", // MT_CFG_FACTORY_RESET
        L"DISCONNECTING BT CONTROLLERS...", // MT_TOAST_PADS_DISCONNECTED
        L"PRESS A AGAIN TO CONFIRM FACTORY RESET", // MT_TOAST_FACTORY_CONFIRM
        L"FACTORY RESET DONE - ALL BT FORGOTTEN", // MT_TOAST_FACTORY_DONE
        L"DISC. PADS", // MT_PROMPT_DISC_PADS
        L"Device forgotten and erased", // MT_TOAST_FORGOTTEN
        L"Could not forget device", // MT_TOAST_FORGET_FAIL
        L"Saved device forgotten (clean config)", // MT_TOAST_FORGOTTEN_CONFIG
        L"Error forgetting device", // MT_TOAST_FORGET_CONFIG_FAIL
        L"Disconnecting BT device...", // MT_TOAST_DISCONNECTING
        L"Stopping BT scan...", // MT_TOAST_STOP_SCAN
        L"Searching for devices...", // MT_TOAST_SCANNING
        L"BT adapter not ready", // MT_TOAST_ADAPTER_NOT_READY
        L"Disconnecting active link...", // MT_TOAST_DISCONNECTING_LINK
        L"Starting ACL/AVDTP link...", // MT_TOAST_CONNECTING_LINK
        L"Could not start connection", // MT_TOAST_CONNECT_FAIL
        L"Audio muted", // MT_TOAST_AUDIO_MUTED
        L"Audio unmuted", // MT_TOAST_AUDIO_UNMUTED
        L"CHAT MODE: HFP + MIC (8KHZ SCO)", // MT_TOAST_PROFILE_CHAT
        L"GAME MODE: A2DP STEREO (48KHZ)", // MT_TOAST_PROFILE_GAME
        L"440HZ TONE ON", // MT_TOAST_TONE_ON
        L"440HZ TONE OFF", // MT_TOAST_TONE_OFF
        L"Audio and profile saved to config.ini", // MT_TOAST_AUDIO_SAVED
        L"USB AUDIO: use a UAC1 DAC/headset and reconnect", // MT_TOAST_USB_DAC_HINT
        L"USB audio muted", // MT_TOAST_USB_MUTED
        L"USB audio unmuted", // MT_TOAST_USB_UNMUTED
        L"Testing USB channels (600 ms each)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI SAVED (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"HID CAPTURE ENABLED: RECONNECT THE CONTROLLER", // MT_TOAST_HID_ON
        L"HID CAPTURE DISABLED", // MT_TOAST_HID_OFF
        L"VIRTUAL XINPUT PAD ENABLED", // MT_TOAST_PAD_ON
        L"VIRTUAL XINPUT PAD DISABLED", // MT_TOAST_PAD_OFF
        L"GENERIC HID ON: RECONNECT THE CONTROLLER", // MT_TOAST_GENERIC_ON
        L"GENERIC HID OFF", // MT_TOAST_GENERIC_OFF
        L"KEYBOARD/MOUSE HID ON: RECONNECT (EXPERIMENTAL)", // MT_TOAST_KBM_ON
        L"KEYBOARD/MOUSE HID OFF", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG UPDATED", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI SAVED", // MT_TOAST_CONFIG_SAVED
        L"RECONNECTING LAST DEVICE...", // MT_TOAST_RECONNECTING
        L"NO PREVIOUS DEVICE IN CONFIG.INI", // MT_TOAST_NO_PREV
        L"IPC v3.1 ACTIVE (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"PLUGIN NOT DETECTED", // MT_TOAST_PLUGIN_MISSING
        L"CONNECTED (INITIALIZING...)  %04X:%04X", // MT_DEV_INIT_FORMAT
        L"NOT DETECTED - CONNECT A UAC1 DAC/HEADSET", // MT_DEV_NOT_DETECTED
        L"NO ERRORS", // MT_NO_ERRORS
        L"[NO CONTROLLER]", // MT_PAD_NONE
        L"CONTROLLER", // MT_TAG_PAD
        L"KEYBOARD", // MT_TAG_KEYBOARD
        L"MOUSE", // MT_TAG_MOUSE
        L"[Audio] ", // MT_TAG_AUDIO
        L"CONNECTING ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL CONNECTED", // MT_STATE_ACL_CONNECTED
        L"A2DP AUDIO ACTIVE", // MT_STATUS_A2DP_ACTIVE
        L"LINK ERROR", // MT_STATUS_LINK_ERROR
        L"AUTO USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"BT ONLY", // MT_ROUTE_BT_ONLY
        L"USB ONLY", // MT_ROUTE_USB_ONLY
        L"USB AUDIO DISABLED (usb_audio_enabled=0 in config.ini)", // MT_USB_AUDIO_DISABLED
        L"AnyLink360.log NOT FOUND in Apps\\AnyLink 360", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u DEVICES", // MT_DEVICES_FORMAT
        L"GUIDED REMAP (WIZARD)", // MT_REMAP_WIZARD
        L"SWAP A / B", // MT_REMAP_SWAP_AB
        L"GUIDED REMAP STARTED", // MT_WIZ_START
        L"STEP SKIPPED", // MT_WIZ_SKIP
        L"GUIDED REMAP COMPLETE", // MT_WIZ_DONE
        L"X = SKIP NOW", // MT_WIZ_SKIP_NOW
        L"%u S LEFT", // MT_WIZ_SECONDS
        L"LEFT STICK: MOVE RIGHT", // MT_AXIS_LX
        L"LEFT STICK: MOVE UP", // MT_AXIS_LY
        L"RIGHT STICK: MOVE RIGHT", // MT_AXIS_RX
        L"RIGHT STICK: MOVE UP", // MT_AXIS_RY
        L"A / B SWAPPED", // MT_TOAST_SWAP_AB_ON
        L"A / B RESTORED", // MT_TOAST_SWAP_AB_OFF
        L"GUIDED REMAP CANCELLED", // MT_WIZ_CANCELLED
        L"WAITING", // MT_STATE_IDLE
        L"OPENING L2CAP...", // MT_STATE_OPENING_L2CAP
        L"NEGOTIATING AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"HFP/SCO VOICE ACTIVE", // MT_STATE_HFP_ACTIVE
        L"UNKNOWN", // MT_STATE_UNKNOWN
        L"ADAPTER: %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"VOL/MUTE/MODE", // MT_CFG_SAVE_HINT
        L"[STARTING]", // MT_STATE_STARTING
        L"NEUTRAL", // MT_STATE_NEUTRAL
        L"COMPOSITE", // MT_TAG_COMPOSITE
        L"ADVANCED MODE", // MT_ADVANCED_MODE
        L"ADVANCED MODE ON", // MT_ADVANCED_ON
        L"ADVANCED MODE OFF", // MT_ADVANCED_OFF
        L"CONNECT A CONTROLLER (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"KEYBOARD & MOUSE", // MT_KBM_TITLE
        L"ENABLE KEYBOARD / MOUSE", // MT_KBM_ENABLE
        L"MOUSE SENSITIVITY", // MT_KBM_SENS
        L"MOUSE DEADZONE", // MT_KBM_DEAD
        L"INVERT MOUSE Y", // MT_KBM_INVERT
        L"REMAP KEYBOARD", // MT_KBM_REMAP_KEYS
        L"REMAP MOUSE", // MT_KBM_REMAP_MOUSE
        L"RESET KEYBOARD / MOUSE", // MT_KBM_RESET
        L"PRESS A KEY...", // MT_KBM_PRESS_KEY
        L"PRESS A MOUSE BUTTON...", // MT_KBM_PRESS_MOUSE
        L"KEYBOARD/MOUSE MAPPER ON (RECONNECT IF NEEDED)", // MT_KBM_MAP_ON
        L"KEYBOARD/MOUSE MAPPER OFF", // MT_KBM_MAP_OFF
        L"ANALOG STICK TEST", // MT_ANALOG_TITLE
        L"LEFT STICK", // MT_ANALOG_LEFT
        L"RIGHT STICK", // MT_ANALOG_RIGHT
        L"MOVE THE STICKS AND TRIGGERS", // MT_ANALOG_HINT
        L"DEADZONE", // MT_ANALOG_DZ
        L"INSIDE", // MT_ANALOG_INSIDE
        L"OUTSIDE", // MT_ANALOG_OUTSIDE
        L"FOLLOW THE DOT (CIRCULAR TEST)", // MT_ANALOG_FOLLOW
        L"CONTROLLER LAYOUT GALLERY", // MT_LAYOUTS_TITLE
        L"LEFT/RIGHT OR A: CHANGE DESIGN", // MT_LAYOUTS_HINT
        L"TARGET SKIPPED (OFF)", // MT_REMAP_TARGET_OFF
        L"TARGET RESET (AUTO)", // MT_REMAP_TARGET_AUTO
        L"EXCEPTION REMOVED", // MT_EXC_REMOVED
        L"TITLE EXCLUDED (EMULATION OFF)", // MT_EXC_ADDED
        L"LIST UPDATED", // MT_LIST_UPDATED
        L"HOLD START+BACK 2S: CANCEL  |  WAIT 8S: SKIP", // MT_WIZ_HOLD_CANCEL
        L"DS4/PS5 USB AUDIO", // MT_DS4_AUDIO
        L"LEFT STICK -> D-PAD (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"LEFT STICK -> D-PAD ON", // MT_TOAST_LS_DPAD_ON
        L"LEFT STICK -> D-PAD OFF", // MT_TOAST_LS_DPAD_OFF
        L"SETUP WIZARD / FULL INSTALLER", // MT_INST_MENU_ITEM
        L"SETUP WIZARD v6.1", // MT_INST_TITLE
        L"1/5  SELECT LANGUAGE", // MT_INST_STEP_LANG
        L"2/5  CONSOLE TYPE", // MT_INST_STEP_HACK
        L"3/5  SOURCE & OPTIONS", // MT_INST_STEP_OPTS
        L"4/5  DASHLAUNCH SLOTS", // MT_INST_STEP_SLOTS
        L"5/5  INSTALLING ANYLINK 360", // MT_INST_STEP_RUN
        L"Choose your language to begin setup (updates live).", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini on Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini on Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Experimental)", // MT_INST_HACK_PP
        L"INSTALL SOURCE", // MT_INST_SRC
        L"GITHUB (ONLINE)", // MT_INST_SRC_ONLINE
        L"LOCAL FILES (OFFLINE)", // MT_INST_SRC_LOCAL
        L"TARGET DRIVE", // MT_INST_DRIVE
        L"ENABLE USB ETHERNET (1G / 100M)", // MT_INST_USB_ETH
        L"PLUGIN SLOT", // MT_INST_SLOT_LABEL
        L"AUTO (FIRST FREE)", // MT_INST_SLOT_AUTO
        L"REMOVE MARKED PLUGINS", // MT_INST_RM_CONFLICTS
        L"START INSTALLATION NOW", // MT_INST_START_BTN
        L"NEXT", // MT_INST_NEXT
        L"SKIP TO MANAGER", // MT_INST_SKIP
        L"REBOOT CONSOLE", // MT_INST_REBOOT
        L"RETRY", // MT_INST_RETRY
        L"OPEN MANAGER", // MT_INST_OPEN_MGR
        L"AUTO-DETECTED", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3: AnyLink360.xex and launch.ini are installed on Hdd1:.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle: AnyLink360.xex goes on Hdd1:, launch.ini is saved on Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader: AnyLink360.xex and pploader.ini go inside Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Previous AnyLink version detected -> will be replaced with the latest version.", // MT_INST_OLD_FOUND
        L"Conflicting plugins found: go up to mark the ones to remove.", // MT_INST_CONFLICTS_FOUND
        L"UPDATE AVAILABLE ON GITHUB", // MT_INST_UPD_TITLE
        L"A newer version of AnyLink 360 is available. Install now or skip for later?", // MT_INST_UPD_BODY
        L"INSTALL UPDATE NOW", // MT_INST_UPD_NOW
        L"SKIP FOR NOW", // MT_INST_UPD_SKIP
        L"FREE", // MT_INST_SLOT_FREE
        L"CONFLICT", // MT_INST_SLOT_CONFLICT
        L"CLOUD GAMING MODE (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"RESTART REQUIRED", // MT_CLOUD_MODE_RESTART
        L"Cloud gaming mode ON. AmpJack and Bluetooth audio cannot be used in this mode. Restart the console to apply.", // MT_CLOUD_MODE_ON
        L"Cloud gaming mode OFF. AmpJack and Bluetooth audio can be used again. Restart the console to apply.", // MT_CLOUD_MODE_OFF
        L"INVERT MOUSE X", // MT_KBM_INVERT_X
        L"MOUSE TO RIGHT STICK", // MT_KBM_MOUSE_TO_STICK
        L"CLOUD EXIT FIXES (EXPERIMENTAL)", // MT_CLOUD_EXIT_FIX_LABEL
        L"DIRECT AIM (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"ADD AnyLink360.xex TO Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER DID NOT LOAD AnyLink360.xex - SEE manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"TITLE ID", // MT_MH_TITLE_ID
        L"CAMERA", // MT_MH_CAMERA
        L"CAMERA FOUND", // MT_MH_CAMERA_MATCHED
        L"NO CAMERA", // MT_MH_NO_CAMERA
        L"KBM INPUT", // MT_MH_KBM_INPUT
        L"CAMERA LINES", // MT_MH_CAMERA_LINES
        L"LAST USE", // MT_MH_LAST_USE
        L"REFRESH", // MT_MH_REFRESH
        L"STATUS REFRESHED", // MT_MH_REFRESHED
        L"DEVICE REPORT", // MT_DEVREP_TITLE
        L"GENERATE", // MT_DEVREP_GENERATE
        L"NO DEVICES SEEN", // MT_DEVREP_EMPTY
        L"PRESS BUTTONS ON THE DEVICE DURING THE CAPTURE", // MT_DEVREP_HINT
        L"CAPTURING", // MT_DEVREP_CAPTURING
        L"WRITING REPORT", // MT_DEVREP_WRITING
        L"SAVED", // MT_DEVREP_SAVED
        L"REPORT FAILED", // MT_DEVREP_ERROR
        L"NOT IN USE", // MT_DEVREP_UNUSED
        L"FIRMWARE MISSING", // MT_BT_FW_MISSING
        L"AIC8800 FIRMWARE MISSING. INSTALL IT FROM THE ANYLINK PACKAGE", // MT_BT_FW_AIC_MISSING
        L"AIC8800 FIRMWARE DAMAGED. DELETE AnyLink\\firmware\\aic8800 IF YOU HAVE IT AND REINSTALL", // MT_BT_FW_AIC_CORRUPT
        L"AIC8800 FIRMWARE LOAD FAILED. UNPLUG THE ADAPTER AND PLUG IT BACK IN", // MT_BT_FW_AIC_FAILED
        L"WI-FI: STARTING THE ADAPTER", // MT_WIFI_STARTING
        L"WI-FI: AIC8800 FIRMWARE MISSING. INSTALL IT FROM THE ANYLINK PACKAGE", // MT_WIFI_FW_MISSING
        L"WI-FI: AIC8800 FIRMWARE DAMAGED. DELETE AnyLink\\firmware\\aic8800 IF YOU HAVE IT AND REINSTALL", // MT_WIFI_FW_CORRUPT
        L"WI-FI: ADAPTER ERROR. UNPLUG IT AND PLUG IT BACK IN", // MT_WIFI_ERROR
        L"WI-FI: SEARCHING FOR NETWORKS", // MT_WIFI_SEARCHING
        L"WI-FI: NO SAVED NETWORK. CHOOSE ONE IN THE WI-FI MENU", // MT_WIFI_NO_NETWORK
        L"WI-FI: CONNECTING", // MT_WIFI_CONNECTING
        L"WI-FI: WRONG PASSWORD. OPEN THE NETWORK IN THE WI-FI MENU AND CHANGE IT", // MT_WIFI_WRONG_KEY
        L"WI-FI: SAVED NETWORK NOT IN RANGE", // MT_WIFI_NOT_FOUND
        L"WI-FI: THE NETWORK SECURITY DOES NOT MATCH WHAT IS SAVED OR IS NOT SUPPORTED", // MT_WIFI_SECURITY
        L"WI-FI: CONNECTION LOST, TRYING AGAIN", // MT_WIFI_RETRYING
        L"WI-FI: CONNECTED", // MT_WIFI_CONNECTED
        L"WI-FI: ADAPTER FILES MISSING OR DAMAGED. REINSTALL ANYLINK OR COPY ITS firmware FOLDER AGAIN", // MT_WIFI_FW_REPAIR
        L"WI-FI: OFF", // MT_WIFI_OFF
        L"WI-FI: CHOOSE A NETWORK. NONE OF THE SAVED ONES CONNECTS ON ITS OWN", // MT_WIFI_PICK_NETWORK
        L"WI-FI: NO DRIVER WORKED WITH THIS ADAPTER. TRY ANOTHER USB PORT AND RESTART THE CONSOLE", // MT_WIFI_NO_DRIVER
        L"WI-FI: NOT ENOUGH MEMORY, IT WILL RETRY ON ITS OWN", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"ADAPTER", // MT_WIFI_ADAPTER
        L"COUNTRY", // MT_WIFI_COUNTRY
        L"SAVED NETWORKS", // MT_WIFI_SAVED_NETS
        L"SEARCH FOR NETWORKS", // MT_WIFI_SCAN
        L"SEARCHING...", // MT_WIFI_SCANNING
        L"HIDDEN NETWORK", // MT_WIFI_HIDDEN
        L"OPEN", // MT_WIFI_OPEN
        L"BUSINESS", // MT_WIFI_BUSINESS
        L"CONNECT AUTOMATICALLY", // MT_WIFI_AUTOJOIN
        L"SECURITY", // MT_WIFI_SECURITY_ROW
        L"CHANGE PASSWORD", // MT_WIFI_CHANGE_PASS
        L"FORGET THIS NETWORK", // MT_WIFI_FORGET
        L"MANUAL", // MT_WIFI_MANUAL
        L"SIGNAL", // MT_WIFI_SIGNAL
        L"WI-FI: NO ADAPTER. PLUG IN A COMPATIBLE USB WI-FI ADAPTER", // MT_WIFI_NO_ADAPTER
        L"RESTART THE CONSOLE TO FINISH TURNING WI-FI ON", // MT_WIFI_RESTART_ON
        L"NO NETWORKS FOUND. MOVE THE ADAPTER CLOSER TO THE ROUTER AND SEARCH AGAIN", // MT_WIFI_EMPTY
        L"NO SAVED NETWORKS YET. GO BACK AND CHOOSE ONE FROM THE LIST", // MT_WIFI_EMPTY_SAVED
        L"THE PLUGIN NOW RUNNING IS OLDER THAN THIS MANAGER AND HAS NO WI-FI MENU. UPDATE IT FROM SETTINGS AND RESTART THE CONSOLE", // MT_WIFI_OLD_PLUGIN
        L"THE COUNTRY YOU ARE IN DECIDES WHICH CHANNELS AND POWER ARE ALLOWED. AUTO IS THE SAFE CHOICE", // MT_WIFI_COUNTRY_HINT
        L"COUNTRY SAVED. RESTART THE CONSOLE TO APPLY IT", // MT_WIFI_COUNTRY_SAVED
        L"SEARCHING CUTS THE CONNECTION FOR A FEW SECONDS", // MT_WIFI_SCAN_HINT
        L"NETWORK SAVED. CONNECTING...", // MT_WIFI_JOINING
        L"NETWORK FORGOTTEN", // MT_WIFI_FORGOTTEN
        L"THE SAVED PASSWORD WILL BE DELETED. PRESS A AGAIN TO CONFIRM", // MT_WIFI_FORGET_ASK
        L"PASSWORD NOT VALID: 8 TO 63 LETTERS, NUMBERS OR SYMBOLS, WITHOUT ACCENTS", // MT_WIFI_BAD_PASS
        L"THAT NAME IS NOT VALID: IT CAN TAKE UP TO 32 CHARACTERS", // MT_WIFI_BAD_SSID
        L"THE CONSOLE KEYBOARD COULD NOT OPEN. TRY AGAIN", // MT_WIFI_KB_FAIL
        L"THERE IS NO ROOM FOR MORE NETWORKS. FORGET ONE FIRST", // MT_WIFI_FULL
        L"IT COULD NOT BE DONE. TRY AGAIN IN A FEW SECONDS", // MT_WIFI_FAILED
        L"wifi.ini COULD NOT BE SAVED. CHECK THE FREE SPACE ON THE DRIVE", // MT_WIFI_FILE_ERROR
        L"THIS ADAPTER HAS ONLY ONE DRIVER: THERE IS NOTHING TO CHOOSE", // MT_WIFI_ONE_DRIVER
        L"THAT DRIVER ALREADY FAILED. RESTART THE CONSOLE TO TRY IT AGAIN", // MT_WIFI_DRIVER_TRIED
        L"THIS NETWORK USES OLD SECURITY (WEP, WPA OR TKIP). SET THE ROUTER TO WPA2 OR WPA3", // MT_WIFI_B_OLD
        L"THIS NETWORK REQUIRES WPA3 AND THIS ADAPTER CANNOT USE IT. ALLOW WPA2 ON THE ROUTER", // MT_WIFI_B_WPA3
        L"THIS ROUTER USES AN EARLY FORM OF WPA3 (NO H2E). UPDATE IT OR ALLOW WPA2", // MT_WIFI_B_H2E
        L"THIS KIND OF NETWORK IS NOT SUPPORTED. IT WORKS WITH OPEN, WPA2 AND WPA3 HOME NETWORKS", // MT_WIFI_B_OTHER
        L"Wi-Fi password", // MT_WIFI_KB_PASS
        L"8 to 63 characters", // MT_WIFI_KB_PASS_HINT
        L"8 to 63 characters, or empty if it has no password", // MT_WIFI_KB_PASS_OPEN
        L"Network name", // MT_WIFI_KB_SSID
        L"Exactly as in the router, with the same capital letters", // MT_WIFI_KB_SSID_HINT
        L"DIRECT AIM SENSITIVITY", // MT_MH_SENS
        L"DIRECT AIM INVERT X", // MT_MH_INVERT_X
        L"DIRECT AIM INVERT Y", // MT_MH_INVERT_Y
        L"STATUS", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"REJECTED WRITES", // MT_MH_REJECTED
        L"LAST GAME", // MT_MH_LAST_GAME
        L"LAST GAME YAW / PITCH", // MT_MH_LAST_ANGLES
        L"CAMERA FILE LINES", // MT_MH_FILE
        L"IMPORT FROM Usb0:\\", // MT_MH_IMPORT_USB
        L"IMPORT FROM Hdd1:\\", // MT_MH_IMPORT_HDD
        L"NEW %u  INVALID %u  REPEATED %u  NO ROOM %u", // MT_MH_IMPORTED
        L"FILE NOT FOUND", // MT_MH_NO_FILE
        L"NO CAMERA LINES", // MT_MH_NO_LINES
        L"COULD NOT SAVE", // MT_MH_SAVE_FAIL
        L"CAMERA ACTIVE", // MT_MHR_OK
        L"NO TITLE", // MT_MHR_NO_TITLE
        L"NO LINE FOR THIS TITLE", // MT_MHR_NO_LINE
        L"OTHER VERSION OR STAMP", // MT_MHR_OTHER_BUILD
        L"EXECUTABLE NOT READABLE", // MT_MHR_IDENTITY
        L"INVALID LINE", // MT_MHR_BAD_LINE
        L"ADDRESS REJECTED", // MT_MHR_ADDRESS
        L"UNSTABLE POINTER", // MT_MHR_POINTER
        L"VALUE NOT PLAUSIBLE", // MT_MHR_VALUE
        L"WRITE BLOCKED", // MT_MHR_WRITE
        L"KBM INACTIVE", // MT_MHR_KBM_OFF
        L"CLOUD MODE", // MT_MHR_CLOUD
        L"SAFE MODE", // MT_MHR_SAFE
        L"WHEELS / GUITARS / PEDALS", // MT_PERIPH_TITLE
        L"DEVICE", // MT_PERIPH_DEVICE
        L"DEVICE TYPE", // MT_PERIPH_TYPE
        L"GAMEPAD", // MT_PERIPH_GAMEPAD
        L"GUITAR", // MT_PERIPH_GUITAR
        L"DRUMS", // MT_PERIPH_DRUMS
        L"WHEEL", // MT_PERIPH_WHEEL
        L"PEDALS", // MT_PERIPH_PEDALS
        L"SAVE FOR", // MT_PERIPH_SCOPE
        L"ALL GAMES", // MT_PERIPH_ALL_GAMES
        L"STEERING", // MT_PERIPH_STEER
        L"ACCELERATOR", // MT_PERIPH_ACCEL
        L"BRAKE", // MT_PERIPH_BRAKE
        L"CLUTCH", // MT_PERIPH_CLUTCH
        L"CLUTCH OUTPUT", // MT_PERIPH_CLUTCH_OUT
        L"DEAD ZONE", // MT_PERIPH_DEADZONE
        L"STEERING SENSITIVITY", // MT_PERIPH_SENS
        L"GEAR UP BUTTON (RB)", // MT_PERIPH_GEAR_UP
        L"GEAR DOWN BUTTON (LB)", // MT_PERIPH_GEAR_DOWN
        L"SAVE", // MT_PERIPH_SAVE
        L"DELETE PROFILE", // MT_PERIPH_DELETE
        L"NO USB / BT CONTROLLER CONNECTED", // MT_PERIPH_NO_DEVICE
        L"CENTER THE WHEEL OR RELEASE THE PEDAL, THEN PRESS A", // MT_PERIPH_REST
        L"TURN FULLY TO BOTH SIDES, THEN PRESS A", // MT_PERIPH_MOVE_STEER
        L"PRESS THE PEDAL FULLY, THEN PRESS A", // MT_PERIPH_MOVE_PEDAL
        L"NOT ENOUGH MOVEMENT", // MT_PERIPH_NO_MOVE
        L"PROFILE DELETED", // MT_PERIPH_DELETED
        L"NOT SAVED", // MT_PERIPH_UNSAVED
        L"Detected", // MT_WLS_DETECTED
        L"Firmware missing", // MT_WLS_FW_MISSING
        L"FW error", // MT_WLS_FW_ERROR
        L"Ready", // MT_READY_WORD
        L"Not connected", // MT_NOT_CONNECTED
        L"Unavailable (kernel != 17559)", // MT_ENET_UNSUPPORTED
        L"Hook conflict", // MT_ENET_HOOK
        L"Waiting for adapter", // MT_ENET_WAITING
        L"Initializing", // MT_ENET_INIT
        L"Link down (no cable)", // MT_ENET_LINKDOWN
        L"Connected", // MT_ENET_CONNECTED
        L"Disabled", // MT_ENET_DISABLED
        L"SPEED TEST", // MT_SPEEDTEST
        L"Plugin not active; local files checked.", // MT_FW_LOCAL_ONLY
        L"Plugin detected canonical firmware.", // MT_FW_PLUGIN_OK
        L"Plugin did not detect firmware at that path.", // MT_FW_PLUGIN_NO
        L"Wait for the current operation to finish.", // MT_WAIT_OPERATION
        L"DS4/DualSense USB audio ON (replug controller).", // MT_DS4_ON
        L"DS4/DualSense USB audio OFF (default).", // MT_DS4_OFF
        L"Restart console to apply USB Ethernet", // MT_RESTART_USBETH
        L"CANCEL", // MT_CANCEL
        L"VERIFY PLUGIN", // MT_VERIFY_PLUGIN
        L"INSTALL PACK", // MT_INSTALL_PACK
        L"RETRY", // MT_RETRY
        L"START", // MT_START
        L"INTERNET SPEED TEST", // MT_SPD_HEADER
        L"Server", // MT_SPD_SERVER
        L"PING (TCP)", // MT_SPD_PING
        L"DOWNLOAD (HTTPS)", // MT_SPD_DOWNLOAD
        L"MEASURING PING...", // MT_SPD_MEAS_PING
        L"MEASURING DOWNLOAD...", // MT_SPD_MEAS_DL
        L"COMPLETED", // MT_SPD_COMPLETED
        L"CANCELLED", // MT_SPD_CANCELLED
        L"ERROR", // MT_ERROR_WORD
        L"Samples", // MT_SPD_SAMPLES
        L"Last", // MT_SPD_LAST
        L"Downloaded", // MT_SPD_DOWNLOADED
        L"Progress", // MT_PROGRESS
        L"Average", // MT_SPD_AVERAGE
        L"Press A to start the test.", // MT_SPD_PRESS_A
        L"RESTART", // MT_RESTART_WORD
        L"RESTARTING", // MT_RESTARTING
        L"PER-GAME EMULATION", // MT_EXC_TITLE
        L"UPDATE", // MT_UPDATE_TITLE
        L"EXCLUDE / INCLUDE", // MT_EXC_TOGGLE
        L"REMOVE", // MT_REMOVE
        L"REFRESH", // MT_REFRESH
        L"CHECK", // MT_CHECK
        L"VIBRATION", // MT_VIBRATION
        L"IMPULSE TRIGGERS", // MT_IMPULSE
        L"UPDATE (GITHUB)", // MT_CFG_UPDATE
        L"FIRMWARE (GITHUB)", // MT_CFG_FIRMWARE
        L"CONFIRM [A]", // MT_CONFIRM_A
        L"[ALL + BT]", // MT_ALL_BT
        L"GUITAR MODE: ON", // MT_GUITAR_ON
        L"GUITAR MODE: OFF", // MT_GUITAR_OFF
        L"PROFILE SAVED", // MT_PROFILE_SAVED
        L"PROFILE LOADED", // MT_PROFILE_LOADED
        L"PROFILE DELETED", // MT_PROFILE_DELETED
        L"NO PROFILE", // MT_NO_PROFILE
        L"MIC MONITOR ON", // MT_MIC_MONITOR_ON
        L"MIC MONITOR OFF", // MT_MIC_MONITOR_OFF
        L"GUIDE PANEL ON", // MT_GUIDE_ON
        L"GUIDE PANEL OFF", // MT_GUIDE_OFF
        L"PLUGIN LOADED, NO IPC REPLY", // MT_PS_NO_IPC
        L"Update the Manager and plugin, then restart.", // MT_PS_NO_IPC_HINT
        L"NOT LISTED IN THE INI", // MT_PS_NOT_LISTED
        L"Press X to repair.", // MT_PS_NOT_LISTED_HINT
        L"ALL 5 SLOTS IN USE", // MT_PS_SLOTS_BUSY
        L"Free one plugin slot in the ini, then repair.", // MT_PS_SLOTS_BUSY_HINT
        L"LISTED, BUT .XEX MISSING", // MT_PS_XEX_MISSING
        L"LISTED, NOT LOADED", // MT_PS_NOT_LOADED
        L"Restart. Still off: check DashLaunch or variant.", // MT_PS_NOT_LOADED_DL
        L"Run XeUnShackle again, then open the Manager.", // MT_PS_NOT_LOADED_XE
        L"Run Peer Pressure + pploader again.", // MT_PS_NOT_LOADED_PP
        L"REPAIR", // MT_REPAIR
        L"REPAIR PLUGIN", // MT_CFG_REPAIR
        L"Preparing installation...", // MT_IMSG_START
        L"Getting and checking the plugin...", // MT_IMSG_PLUGIN
        L"Saving Manager and settings...", // MT_IMSG_FINAL
        L"Storage not available or not writable. Nothing changed.", // MT_IERR_STORAGE
        L"Cannot read the ini safely. Nothing changed.", // MT_IERR_INI_READ
        L"That slot holds another plugin. Choose another one.", // MT_IERR_SLOT_FOREIGN
        L"All 5 slots hold other plugins. Free one and retry.", // MT_IERR_SLOTS_FULL
        L"Plugin file not found. Nothing changed.", // MT_IERR_SOURCE
        L"Plugin file damaged. Nothing changed.", // MT_IERR_DAMAGED
        L"File is for another variant. Nothing changed.", // MT_IERR_VARIANT
        L"Could not copy the plugin (disk full?). Previous one kept.", // MT_IERR_XEX_WRITE
        L"Plugin copied, but the ini was not changed. Retry.", // MT_IERR_INI_WRITE
        L"Restore failed: use the .bak file next to it.", // MT_IERR_RESTORE
        L"Installer error. Check the Manager log.", // MT_IERR_OTHER
        L"Done. Press A to restart the console.", // MT_IDONE
        L"Done, but this package lacks some files. Use Update to complete it.", // MT_IDONE_MISSING
        L"PROBLEM REPORT (QR)", // MT_REPORT_TITLE
        L"Nothing is sent. Scan the code or copy report.txt.", // MT_REPORT_HINT
        L"Saved: Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"Could not save report.txt", // MT_REPORT_SAVE_FAIL
        L"Text too long for a QR code. Use report.txt.", // MT_REPORT_NO_QR
        L"CHECK UPDATES ON START", // MT_CFG_UPDATE_CHECK
        L"TECHNICAL SETTINGS", // MT_CFG_ADV_HDR
        L"Change only if asked. Default is safe.", // MT_ADV_WARN
        L"BLE KEEPALIVE", // MT_ADV_BLE_KEEPALIVE
        L"BT WORKER BY EVENT", // MT_ADV_BT_WORKER
        L"SWITCH PRO MINIMAL INIT", // MT_ADV_SWITCH_INIT
        L"VERBOSE DIAGNOSTICS", // MT_ADV_DIAG
        L"SAFE CLOUD EXIT (PAUSE HOOKS)", // MT_ADV_CLOUD_EXIT
        L"Could not change the setting.", // MT_FLAG_FAIL
        L"BT/HID/audio keep working; only USB Ethernet is off (%s).", // MT_ENET_D_CONFLICT
        L"Needs kernel 17559 and valid signatures; nothing was patched.", // MT_ENET_D_UNSUPPORTED
        L"Plug a supported ASIX/RTL8153 USB adapter.", // MT_ENET_D_WAITING
        L"Starting the USB Ethernet adapter...", // MT_ENET_D_INIT
        L"Adapter ready; plug the Ethernet cable.", // MT_ENET_D_LINKDOWN
        L"Restart the console to apply the change.", // MT_ENET_D_RESTART
        L"Turn on USB ETHERNET (17559) in Settings and restart.", // MT_ENET_D_ENABLE
        L"Could not start the firmware download.", // MT_FW_START_FAIL
        L"UNKNOWN", // MT_UPD_UNKNOWN
        L"Ready to check for updates.", // MT_UPD_READY
        L"FIRMWARE: GitHub Releases", // MT_FWS_SOURCE
        L"FILES", // MT_FWS_FILES
        L"MISSING", // MT_FWS_MISSING
        L"EXACT PATH", // MT_FWS_PATH
        L"PLUGIN: NOT ACTIVE (restart to load the firmware)", // MT_FWS_NOT_ACTIVE
        L"PLUGIN: DETECTED", // MT_FWS_DETECTED
        L"PLUGIN: NO BT ADAPTER (install the pack and plug the dongle)", // MT_FWS_NO_ADAPTER
        L"PLUGIN: NOT DETECTED (check path/drive)", // MT_FWS_NOT_DETECTED
        L"PLUGIN: press [X] to check detection now.", // MT_FWS_PRESS_X
        L"Press [A] to install the pack or [X] to verify.", // MT_FWS_PRESS_A
        L"Redistributable firmware only (Realtek/Broadcom/Intel/MTK). The Xbox Wireless Adapter is set up with the PC installer.", // MT_FWS_REDIST
        L"MOUSE %s", // MT_KBM_MOUSE_AXIS
        L"SMOOTHING", // MT_KBM_SMOOTHING
        L"PROFILE TITLEID", // MT_KBM_PROFILE_ID
        L"NEW", // MT_KBM_NEW
        L"SAVE / DUPLICATE", // MT_KBM_SAVE_PROFILE
        L"LOAD PROFILE", // MT_KBM_LOAD_PROFILE
        L"DELETE PROFILE", // MT_KBM_DELETE_PROFILE
        L"GUITAR MODE", // MT_GUITAR_LABEL
        L"EMULATION OFF", // MT_EMU_OFF
        L"RB4 GUITAR: EFFECTS SWITCH", // MT_RB4_PICKUP
        L"RB4 GUITAR: TYPE", // MT_RB4_SUBTYPE
        L"RB4 GUITAR: TILT ON", // MT_RB4_TILT_ON
        L"RB4 GUITAR: TILT OFF", // MT_RB4_TILT_OFF
        L"Cancelled", // MT_M_CANCELLED
        L"Unknown error", // MT_M_UNKNOWN_ERROR
        L"network/TLS error", // MT_M_NET_ERROR
        L"%s is empty", // MT_M_FILE_EMPTY
        L"%s is empty or too large", // MT_M_FILE_EMPTY_BIG
        L"%s: invalid field: %s", // MT_M_FIELD_INVALID
        L"%s: missing field: %s", // MT_M_FIELD_MISSING
        L"%s: %s", // MT_M_PREFIXED
        L"Invalid firmware pack", // MT_M_PACK_INVALID
        L"The firmware pack is too small or too large", // MT_M_PACK_SIZE_RANGE
        L"Could not read the firmware pack", // MT_M_PACK_READ
        L"The firmware pack is cut short (%s)", // MT_M_PACK_TRUNCATED
        L"header", // MT_M_PART_HEADER
        L"file name", // MT_M_PART_NAME
        L"file size", // MT_M_PART_LENGTH
        L"The firmware pack is cut short or has a file that is too large", // MT_M_PACK_TRUNC_BIG
        L"The file is not an AnyLink firmware pack", // MT_M_PACK_MAGIC
        L"Unsupported pack version: %lu", // MT_M_PACK_VERSION
        L"The pack has an invalid number of files", // MT_M_PACK_COUNT
        L"The pack has %lu files; firmware.txt expected %lu", // MT_M_PACK_COUNT_DIFF
        L"The pack has a file name that is not allowed", // MT_M_PACK_NAME_BAD
        L"The pack has a duplicate file", // MT_M_PACK_DUP
        L"The pack has extra data at the end", // MT_M_PACK_EXTRA
        L"Could not open the downloaded pack", // MT_M_PACK_OPEN
        L"Could not read the size of the pack", // MT_M_PACK_SIZE_READ
        L"Invalid pack size", // MT_M_PACK_SIZE_BAD
        L"The path is too long", // MT_M_PATH_LONG
        L"Could not read %s from the pack", // MT_M_PACK_READ_FILE
        L"Could not write %s", // MT_M_WRITE_FILE
        L"Could not create a temporary file", // MT_M_TEMP_CREATE
        L"Could not finish writing the downloaded file", // MT_M_TEMP_CLOSE
        L"Download of %s: %s", // MT_M_DOWNLOAD_OF
        L"Wrong SHA256 for %s", // MT_M_SHA_BAD
        L"Could not prepare the folder %s", // MT_M_PREPARE_DIR
        L"Checking firmware.txt on GitHub Releases...", // MT_M_FW_CHECKING
        L"Downloading %s...", // MT_M_DOWNLOADING
        L"Checking SHA256 and unpacking the pack...", // MT_M_FW_VERIFYING
        L"The pack size does not match firmware.txt", // MT_M_FW_SIZE_DIFF
        L"Installing %lu firmware files...", // MT_M_FW_INSTALLING
        L"Firmware updated (%lu files). Restart the console to load it.", // MT_M_FW_DONE
        L"Ready to download the firmware pack from GitHub Releases.", // MT_M_FW_READY
        L"Starting the firmware pack download...", // MT_M_FW_STARTING
        L"Could not start the background task", // MT_M_THREAD_FAIL
        L"The address does not use HTTPS", // MT_M_URL_NOT_HTTPS
        L"Invalid server name", // MT_M_HOST_BAD
        L"Invalid port", // MT_M_PORT_BAD
        L"The address is too long", // MT_M_URL_LONG
        L"The address is empty", // MT_M_URL_EMPTY
        L"DNS could not find %s", // MT_M_DNS_FAIL
        L"No DNS reply for %s", // MT_M_DNS_NO_REPLY
        L"Could not load the certificate %s", // MT_M_CERT_FAIL
        L"The download is too large", // MT_M_DL_TOO_BIG
        L"The version file is too large", // MT_M_LIST_TOO_BIG
        L"Could not write the file", // MT_M_WRITE_FAIL
        L"Could not prepare the TLS connection", // MT_M_TLS_INIT
        L"%s could not connect to %s", // MT_M_CONNECT_FAIL
        L"%s could not connect to %s: %s", // MT_M_CONNECT_FAIL_WHY
        L"TLS negotiation with %s failed: %s", // MT_M_TLS_HANDSHAKE
        L"The HTTP request is too long", // MT_M_REQ_LONG
        L"TLS could not send the request%s%s", // MT_M_TLS_SEND
        L"TLS could not read the reply%s%s", // MT_M_TLS_READ
        L"TLS cut the download%s%s", // MT_M_TLS_CUT
        L"The HTTP reply is incomplete", // MT_M_HTTP_INCOMPLETE
        L"Invalid HTTP reply", // MT_M_HTTP_BAD
        L"The server sent an invalid file size", // MT_M_HTTP_LENGTH
        L"The server replied in a format that is not supported (chunked)", // MT_M_HTTP_CHUNKED
        L"The server redirected without giving an address", // MT_M_REDIR_NO_LOC
        L"The redirected address is too long", // MT_M_REDIR_LONG
        L"Too many redirects", // MT_M_REDIR_MANY
        L"Could not follow the redirect", // MT_M_REDIR_BAD
        L"The redirect does not use HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Incomplete download (%lu/%lu bytes)", // MT_M_DL_INCOMPLETE
        L"Invalid download destination", // MT_M_DEST_BAD
        L"The downloaded file has a wrong SHA256; nothing was changed", // MT_M_SHA_UNTOUCHED
        L"Could not replace %s (%s)", // MT_M_REPLACE_FAIL
        L"Checking GitHub Releases...", // MT_M_UPD_CHECKING
        L"Plugin not found. Turn AnyLink on or check launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"The console type is not clear. Choose it in CONSOLE TYPE: RGH/JTAG, XeUnshackle or Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"You already have the latest version (v%s)", // MT_M_UPD_LATEST
        L"Could not prepare the Manager restart", // MT_M_UPD_RELAUNCH_FAIL
        L"Internal updater error", // MT_M_UPD_INTERNAL
        L"Starting the update...", // MT_M_UPD_STARTING
        L"Could not start the updated Manager", // MT_M_UPD_LAUNCH_FAIL
        L"The Manager update was left incomplete", // MT_M_UPD_STATE_BAD
        L"Ready to measure ping and HTTPS download.", // MT_M_SPD_READY
        L"Measuring latency (TCP ping, 3 samples)...", // MT_M_SPD_PING
        L"Measuring download speed (HTTPS)...", // MT_M_SPD_DOWN
        L"Ping to %s failed: %s", // MT_M_SPD_PING_FAIL
        L"%s failed (%d)", // MT_M_CALL_FAIL
        L"Invalid IP address %s", // MT_M_IP_BAD
        L"The download was too short (%llu bytes)", // MT_M_SPD_SHORT
        L"Could not start the network", // MT_M_NET_INIT
        L"Error during the test (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Test cancelled.", // MT_M_SPD_CANCELLED
        L"The test failed", // MT_M_SPD_FAILED
        L"Ping: %lu ms / Download: %lu.%02lu Mbps", // MT_M_SPD_RESULT
        L"Starting the speed test...", // MT_M_SPD_STARTING
        L"STEREO", // MT_STEREO
        L"MIC", // MT_MIC_TAG
        L"MIC TEST", // MT_MIC_TAG_TEST
        L"OUT L", // MT_VU_OUT_L
        L"OUT R", // MT_VU_OUT_R
        L"MIC MONITOR", // MT_MIC_MONITOR
        L"UP", // MT_DIR_UP
        L"DOWN", // MT_DIR_DOWN
        L"LEFT", // MT_DIR_LEFT
        L"RIGHT", // MT_DIR_RIGHT
        L"DPAD UP", // MT_DPAD_UP
        L"DPAD DOWN", // MT_DPAD_DOWN
        L"DPAD LEFT", // MT_DPAD_LEFT
        L"DPAD RIGHT", // MT_DPAD_RIGHT
        L"DPAD", // MT_DPAD
        L"SPACE", // MT_KEY_SPACE
        L"GUIDE", // MT_GUIDE_BTN
        L"STICK", // MT_STICK
        L"STICK L", // MT_STICK_L
        L"STICK R", // MT_STICK_R
        L"BUTTONS", // MT_FACE_BUTTONS
        L"HOME / CAPTURE", // MT_HOME_CAPTURE
        L"C BUTTONS", // MT_C_BUTTONS
        L"SLIDER", // MT_AXIS_SLIDER
        L"DIAL", // MT_AXIS_DIAL
        L"PRESET", // MT_KBM_PRESET
        L"Shooter", // MT_PRESET_SHOOTER
        L"Classic", // MT_PRESET_CLASSIC
        L"Custom", // MT_PRESET_CUSTOM
        L"Xenia Default (no profile)", // MT_KBM_NO_PROFILE
        L"Y inverted", // MT_KBM_Y_INVERTED
        L"Y normal", // MT_KBM_Y_NORMAL
        L"By default ALL controllers are emulated as Xbox 360. A = exclude/include, X = remove, Y = refresh.", // MT_EXC_HINT
        L"EXCEPTIONS (emulation OFF) / TITLES SEEN", // MT_EXC_HEADER
        L"No titles yet. Start an app once with the plugin on and press Y.", // MT_EXC_EMPTY
        L"SEEN", // MT_EXC_SEEN
        L"titles: %u", // MT_EXC_COUNT
        L"GUIDE QUICK PANEL", // MT_GUIDE_PANEL
        L"NO ADAPTER", // MT_BTS_NO_ADAPTER
        L"STARTING: adapter connected", // MT_BTS_ATTACHED
        L"ERROR: could not recover the adapter", // MT_BTS_RECOVERY_FAIL
        L"STARTING: reloading the adapter", // MT_BTS_RECOVERY
        L"STARTING: the adapter does not answer", // MT_BTS_INIT_FAIL
        L"FIRMWARE FAILED: %s", // MT_BTS_FW_FAILED
        L"FIRMWARE MISSING: %s", // MT_BTS_FW_MISSING
        L"FIRMWARE DAMAGED: %s", // MT_BTS_FW_CORRUPT
        L"STARTING: loading firmware", // MT_BTS_FW_SENDING
        L"AICSemi adapter in storage mode (unplug it and plug it back in)", // MT_BTS_AIC_STORAGE
        L"could not open %s", // MT_BTR_OPEN
        L"could not load %s", // MT_BTR_LOAD
        L"damaged file: %s", // MT_BTR_BAD_FILE
        L"not found in %s (%s)", // MT_BTR_NOT_FOUND
        L"firmware already running", // MT_BTR_ACTIVE
        L"no answer to %s", // MT_BTR_NO_REPLY
        L"no firmware known for this chip (%s)", // MT_BTR_NO_MAP
        L"recovery failed; waiting 30 s", // MT_BTR_WAIT
        L"firmware is being loaded again", // MT_BTR_RELOAD
        L"3 of 3 attempts used; no more USB resets", // MT_BTR_EXHAUSTED
        L"CD/storage mode; the mode switch is off or used up", // MT_BTR_STORAGE
        L"USB send timed out (%s)", // MT_BTE_TIMEOUT
        L"USB send failed (%s)", // MT_BTE_SEND
        L"adapter USB error (%s)", // MT_BTE_ADAPTER
        L"audio stopped after 20 USB errors (%s)", // MT_BTE_STOPPED
        L"HID driver in conflict: %s. Remove it from %s and restart.", // MT_HID_CONFLICT
        L"XeUnshackle: UsbdSecPatch is active (compatible).", // MT_HID_XEUNSHACKLE
        L"No HID drivers in conflict.", // MT_HID_NO_CONFLICT
        L"STARTING: firmware loaded", // MT_BTS_FW_LOADED
        L"STARTING: no firmware needed", // MT_BTS_FW_NONE
        L"ERROR: the adapter does not answer (3/3)", // MT_BTS_NO_ANSWER
        L"ERROR: the adapter could not start", // MT_BTS_HCI_FAIL
        L"the adapter could not be opened", // MT_BTR_NO_OPEN
        L"no high-speed USB; try another port or without a hub", // MT_BTR_SLOW_PORT
        L"the firmware started, but Bluetooth did not appear", // MT_BTR_NO_BT
        L"the firmware did not start", // MT_BTR_NO_START
        L"no attempts left; restart the console", // MT_BTR_USED_UP
        L"not enough memory", // MT_BTR_MEMORY
        L"this chip version is not supported", // MT_BTR_CHIP
        L"install the AnyLink firmware and reconnect", // MT_BTR_COPY
        L"MAY CLASH", // MT_INST_SLOT_WARN
        L"ANYLINK ADAPTS", // MT_INST_SLOT_YIELD
        L"COMPATIBLE", // MT_INST_SLOT_OK
        L"The pploader.ini on the USB drive is used and hides the one on the hard drive.", // MT_INST_USB_INI
        L"Safe start after failed boots", // MT_SB_LABEL
        L"AUTOMATIC", // MT_SB_AUTO
        L"ALWAYS MINIMAL", // MT_SB_ALWAYS
        L"Make the next start normal", // MT_SB_CLEAR
        L"The next start will be normal. Restart the console.", // MT_SB_CLEARED
        L"Unfinished starts in a row: %u", // MT_SB_NORMAL
        L"Minimal start: previous boots stopped at: %s", // MT_SB_FAILED
        L"Minimal start because this setting asks for it.", // MT_SB_FORCED
        L"not recorded", // MT_SBP_UNKNOWN
        L"settings files", // MT_SBP_SETTINGS
        L"kernel patches", // MT_SBP_KERNEL
        L"network", // MT_SBP_NETWORK
        L"wireless headset (AmpJack)", // MT_SBP_AMPJACK
        L"USB and Bluetooth", // MT_SBP_USB
        L"virtual controller", // MT_SBP_PADS
        L"Guide panel", // MT_SBP_GUIDE
        L"audio capture", // MT_SBP_AUDIO
        L"voice", // MT_SBP_VOICE
        L"first seconds after start", // MT_SBP_FIRST_SECONDS
        L"The XeUnshackle USB patch is not active. Run XeUnshackle again.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE AND MAPPING", // MT_PADS_TITLE
        L"MAPPING IN USE", // MT_PADS_SOURCE
        L"BUILT IN", // MT_PADS_SRC_PARSER
        L"KNOWN PAD LIST", // MT_PADS_SRC_BASE
        L"YOURS", // MT_PADS_SRC_USER
        L"YOURS, THIS GAME", // MT_PADS_SRC_GAME
        L"RESET THIS PAD'S MAPPING", // MT_PADS_RESET
        L"MAPPING RESET", // MT_PADS_RESET_DONE
        L"WII / GAMECUBE MODE", // MT_PADS_MODE
        L"EMULATOR", // MT_PADS_EMULATOR
        L"WII REMOTE POSITION", // MT_PADS_ORIENT
        L"UPRIGHT", // MT_PADS_VERTICAL
        L"SIDEWAYS", // MT_PADS_HORIZONTAL
        L"SHAKING PRESSES", // MT_PADS_SHAKE
        L"FORCE NEEDED TO SHAKE", // MT_PADS_SHAKE_LEVEL
        L"TILTING MOVES THE STICK", // MT_PADS_TILT
        L"INVERTED", // MT_PADS_INVERTED
        L"SHAKE IN EMULATORS", // MT_PADS_EMU_SHAKE
        L"USE THE KNOWN PAD LIST", // MT_PADS_BASE
        L"NEW PAD NOTICE", // MT_PADS_NOTICE
        L"AUTO: emulator mode only in emulators AnyLink knows. Other pads do not change.", // MT_PADS_HINT_MODE
        L"The Xbox 360 does not read motion: AnyLink turns it into a button or a stick.", // MT_PADS_HINT_MOTION
        L"UPDATE EVERYTHING", // MT_SET_ROW_ALL
        L"CONSOLE TYPE", // MT_SET_ROW_HACK
        L"CHANNEL", // MT_SET_ROW_CHANNEL
        L"DASHBOARD", // MT_SET_ROW_DASH
        L"INSTALL AN OLDER VERSION", // MT_SET_ROW_OLDER
        L"GO BACK TO THE PREVIOUS VERSION", // MT_SET_ROW_BACK
        L"AUTOMATIC", // MT_SET_AUTO
        L"OTHER", // MT_SET_OTHER
        L"STABLE", // MT_SET_STABLE
        L"TEST", // MT_SET_TEST
        L"CONFIRM", // MT_SET_ACCEPT
        L"Press A again to use it anyway.", // MT_SET_AGAIN
        L"This console looks like %s (%s) and you chose %s. With the wrong type AnyLink will not load. Confirm only if you are sure.", // MT_SET_HACK_WARN
        L"Detected: %s (%s)", // MT_SET_FOUND
        L"The cover images are copied when Aurora has added AnyLink 360 Manager to its list.", // MT_SET_DASH_AURORA
        L"This dashboard has no documented image folder: nothing is written to it.", // MT_SET_DASH_NONE
        L"ANYLINK 360 IS INCOMPLETE", // MT_SET_FIX_TITLE
        L"Some files are missing or from another version. Download them now?", // MT_SET_FIX_BODY
        L"From v%s to v%s (%s), about %s MB. Plugin, Manager, firmware and the rest change together, and the current version is kept as a backup.", // MT_M_SET_NEW
        L"This is OLDER: from v%s to v%s (%s), about %s MB. Newer settings may be ignored. The current version is kept as a backup. Install it?", // MT_M_SET_DOWN_ASK
        L"You have v%s, but some files are missing or from another version. Complete it now (about %s MB)?", // MT_M_SET_FIX
        L"The published version (v%s) is older than yours. Nothing changes.", // MT_M_SET_OLDER
        L"v%s is a test version. Choose the test channel to install it.", // MT_M_SET_IS_TEST
        L"v%s cannot be installed directly over your version. Use the PC installer.", // MT_M_SET_TOO_OLD
        L"That release has no file list (update_manifest.json), so it cannot be installed safely. Nothing changed.", // MT_M_SET_NO_LIST
        L"Some files of v%s are missing, but that version is not published. Use its package or the PC installer.", // MT_M_SET_NOT_PUBLISHED
        L"The release data does not match (%s). Nothing changed.", // MT_M_SET_BAD_LIST
        L"The signature of the release is not valid. Nothing changed.", // MT_M_SET_BAD_SIG
        L"A file is damaged or incomplete: %s. Nothing changed.", // MT_M_SET_SOURCE
        L"Could not write %s (disk full or removed?). The installed version is untouched.", // MT_M_SET_WRITE
        L"Not enough free space on %s. Nothing changed.", // MT_M_SET_SPACE
        L"The installation did not finish and the previous version is back (%s).", // MT_M_SET_UNDONE
        L"Not everything could be restored (%s). Do not turn the console off: open the Manager again, or use the PC installer.", // MT_M_SET_BROKEN
        L"Everything is on v%s. Restart the console to load it.", // MT_M_SET_DONE
        L"Back on v%s. Restart the console to load it.", // MT_M_SET_WENT_BACK
        L"Back on v%s. Your later changes to launch.ini or pploader.ini are kept; at most, the AnyLink line changed. Restart the console.", // MT_M_SET_BACK_KEPT
        L"Back on v%s. Your changed launch.ini or pploader.ini could not be adapted: it is saved next to it as .bak and the earlier one is back. Restart the console.", // MT_M_SET_BACK_SAVED
        L"A drive used by that installation is missing (for example the USB). Connect it and try again. Nothing changed.", // MT_M_SET_NO_DRIVE
        L"There is no complete copy of a previous version.", // MT_M_SET_NO_BACK
        L"Go back to v%s? Your settings, mappings and paired devices stay. The Manager will reopen and the console needs a restart.", // MT_M_SET_BACK_ASK
        L"Downloading and checking: %s", // MT_M_SET_DOWNLOADING
        L"Installing v%s. Do not turn the console off.", // MT_M_SET_APPLYING
        L"The Manager will reopen to finish.", // MT_M_SET_RELAUNCH
        L"The pending installation could not be finished and was cancelled. The installed version is untouched.", // MT_M_SET_JOB_FAIL
        L"Choose the version with left and right, then press A.", // MT_M_SET_PICK
        L"There are no older published versions.", // MT_M_SET_NO_OLDER
        L"The plugin in this package is from another version. Nothing changed. Copy the whole package again.", // MT_IERR_MIXED
        L"MAPPING WIZARD", // MT_PADWIZ_TITLE
        L"TYPE", // MT_PADWIZ_KIND
        L"GAMEPAD", // MT_PADWIZ_K_PAD
        L"GUITAR", // MT_PADWIZ_K_GUITAR
        L"DRUMS", // MT_PADWIZ_K_DRUMS
        L"WHEEL", // MT_PADWIZ_K_WHEEL
        L"ARCADE STICK", // MT_PADWIZ_K_STICK
        L"THIS MODEL", // MT_PADWIZ_S_MODEL
        L"THIS MODEL, %s ONLY", // MT_PADWIZ_S_BUS
        L"ONLY THIS ONE", // MT_PADWIZ_S_ONE
        L"GAME", // MT_PADWIZ_GAME
        L"PRESS EACH BUTTON", // MT_PADWIZ_START
        L"EXPORT FOR RETROBAT", // MT_PADWIZ_EXPORT
        L"DELETE THIS MAPPING", // MT_PADWIZ_DELETE
        L"[A AGAIN]", // MT_PADWIZ_SURE
        L"Press each button as the drawing asks. Nothing is saved until the end.", // MT_PADWIZ_HINT
        L"This controller already has a more specific mapping. Delete it to save for more controllers.", // MT_PADWIZ_SCOPE_HINT
        L"Release everything and leave the controller still. If nothing happens, press and release any button.", // MT_PADWIZ_REST
        L"PRESS AND RELEASE", // MT_PADWIZ_PRESS
        L"Hold 1 s: skip", // MT_PADWIZ_HELP_SKIP
        L"Hold two buttons 1 s: go back", // MT_PADWIZ_HELP_BACK
        L"Hold two buttons 3 s: cancel", // MT_PADWIZ_HELP_CANCEL
        L"With another controller: X skip, Y back, B cancel", // MT_PADWIZ_HELP_OTHER
        L"You can press two buttons together.", // MT_PADWIZ_PAIR
        L"Already used by: %s", // MT_PADWIZ_USED
        L"TEST THE CONTROLLER", // MT_PADWIZ_REVIEW
        L"Hold 1 s:  A save   X back   B cancel", // MT_PADWIZ_REVIEW_KEYS
        L"Hold any button 1 s: save", // MT_PADWIZ_REVIEW_NO_A
        L"MAPPING SAVED", // MT_PADWIZ_SAVED
        L"COULD NOT SAVE. The previous mapping is intact.", // MT_PADWIZ_SAVE_FAIL
        L"CANCELLED. Nothing was saved.", // MT_PADWIZ_CANCELLED
        L"CONTROLLER DISCONNECTED. Nothing was saved.", // MT_PADWIZ_LOST
        L"MAPPING DELETED", // MT_PADWIZ_DELETED
        L"SAVED: %s", // MT_PADWIZ_EXPORTED
        L"RetroBat already knows this controller: no file needed.", // MT_PADWIZ_EXP_KNOWN
        L"Map the controller first.", // MT_PADWIZ_EXP_NO_MAP
        L"SAVED", // MT_PADWIZ_SAVED_BADGE
        L"RAW", // MT_PADTEST_RAW
        L"MAPPED", // MT_PADTEST_MAPPED
        L"This controller already arrives in Xbox format: there is nothing raw to show.", // MT_PADTEST_NO_RAW
        L"LEFT STICK", // MT_PAD_LS
        L"RIGHT STICK", // MT_PAD_RS
        L"UP", // MT_PAD_UP
        L"DOWN", // MT_PAD_DOWN
        L"LEFT", // MT_PAD_LEFT
        L"RIGHT", // MT_PAD_RIGHT
        L"PRESS", // MT_PAD_CLICK
        L"GREEN FRET", // MT_PAD_FRET_G
        L"RED FRET", // MT_PAD_FRET_R
        L"YELLOW FRET", // MT_PAD_FRET_Y
        L"BLUE FRET", // MT_PAD_FRET_B
        L"ORANGE FRET", // MT_PAD_FRET_O
        L"STRUM UP", // MT_PAD_STRUM_UP
        L"STRUM DOWN", // MT_PAD_STRUM_DOWN
        L"WHAMMY BAR", // MT_PAD_WHAMMY
        L"TILT UP", // MT_PAD_TILT
        L"RED DRUM", // MT_PAD_DRUM_R
        L"YELLOW DRUM", // MT_PAD_DRUM_Y
        L"BLUE DRUM", // MT_PAD_DRUM_B
        L"GREEN DRUM", // MT_PAD_DRUM_G
        L"YELLOW CYMBAL", // MT_PAD_CYM_Y
        L"BLUE CYMBAL", // MT_PAD_CYM_B
        L"GREEN CYMBAL", // MT_PAD_CYM_G
        L"KICK PEDAL", // MT_PAD_KICK
        L"STEER LEFT", // MT_PAD_STEER_L
        L"STEER RIGHT", // MT_PAD_STEER_R
        L"ACCELERATOR", // MT_PAD_GAS
        L"BRAKE", // MT_PAD_BRAKE
        L"CLUTCH", // MT_PAD_CLUTCH
        L"ON-SCREEN KEYBOARD", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"CONSOLE", // MT_OSK_SYSTEM
        L"SHIFT", // MT_OSK_SHIFT
        L"SPACE", // MT_OSK_SPACE
        L"DELETE", // MT_OSK_DELETE
        L"SHOW", // MT_OSK_SHOW
        L"HIDE", // MT_OSK_HIDE
        L"OK", // MT_OSK_OK
        L"CANCEL", // MT_OSK_CANCEL
        L"CONSOLE KEYBOARD", // MT_OSK_USE_CONSOLE
        L"A: TYPE   X: DELETE   Y: SPACE   LB/RB: PAGE", // MT_OSK_HELP1
        L"LT/RT: CURSOR   L3: SHIFT   R3: LAYOUT   START: OK   B: CANCEL", // MT_OSK_HELP2
        L"HOLD A ON A LETTER FOR ACCENTS", // MT_OSK_HOLD
        L"NOTHING ELSE FITS", // MT_OSK_FULL
        L"ONLY LETTERS WITHOUT ACCENTS, NUMBERS AND SYMBOLS HERE", // MT_OSK_BASIC
        L"MINIMUM CHARACTERS: %d", // MT_OSK_SHORT
        L"CONTROLLER DISCONNECTED: KEYBOARD CLOSED", // MT_OSK_LOST
        L"THE GUIDE OPENED: KEYBOARD CLOSED", // MT_OSK_GUIDE
        L"THE KEYBOARD FAILED: USING THE CONSOLE ONE", // MT_OSK_FAIL
        L"GAME PROFILES", // MT_PROF_TITLE
        L"USE PROFILES", // MT_PROF_ENABLE
        L"NOTICE WHEN IT CHANGES", // MT_PROF_NOTICE
        L"NEW PROFILE", // MT_PROF_NEW
        L"TYPE THE TITLE ID", // MT_PROF_TYPE_ID
        L"The 8 characters of the title ID: 0-9 and A-F.", // MT_PROF_ID_HINT
        L"NAME", // MT_PROF_NAME
        L"The name of the game, to recognise it in the list.", // MT_PROF_NAME_HINT
        L"COPY", // MT_PROF_COPY
        L"[Y AGAIN]", // MT_PROF_SURE_Y
        L"ALREADY HAS ONE", // MT_PROF_HAS
        L"DAMAGED", // MT_PROF_BAD
        L"Damaged file: the game uses the global settings. Delete it and create it again.", // MT_PROF_DAMAGED
        L"THE PROFILE IS FULL. Nothing was changed.", // MT_PROF_FULL
        L"Changes nothing yet.", // MT_PROF_NOTHING
        L"Ignored lines: %u", // MT_PROF_IGNORED
        L"A profile keeps only what changes in one game. Everything else stays as in the global settings.", // MT_PROF_LIST_HINT
        L"It is applied when the game opens and removed when you leave it.", // MT_PROF_PRIORITY
        L"Choose the game for the new profile. If it already has one, it opens.", // MT_PROF_PICK
        L"Choose the game that gets the copy. If it already has a profile, it is replaced.", // MT_PROF_PICK_COPY
        L"The last game opened is at the top. If yours is missing, open it once or type its ID.", // MT_PROF_PICK_HINT
        L"APPLIES TO", // MT_PROF_SECTION
        L"ALL CONTROLLERS", // MT_PROF_ALL_PADS
        L"GLOBAL", // MT_PROF_GLOBAL
        L"BUTTON %s", // MT_PROF_BUTTON
        L"CURVE", // MT_PROF_CURVE
        L"LINEAR", // MT_PROF_LINEAR
        L"SOFT", // MT_PROF_SOFT
        L"FAST", // MT_PROF_FAST
        L"INVERT %s", // MT_PROF_INVERT
        L"STARTS AT", // MT_PROF_TRIG_START
        L"FULL AT", // MT_PROF_FULL_PRESS
        L"MOUSE CURVE", // MT_PROF_MOUSE_CURVE
        L"KEY FOR %s", // MT_PROF_KEY
        L"KEY 2 FOR %s", // MT_PROF_KEY2
        L"MOUSE BUTTON FOR %s", // MT_PROF_MOUSE
        L"TEST", // MT_PROF_TEST
        L"TEST: press anything and see what the game gets. Hold B for one second to finish.", // MT_PROF_TEST_HINT
        L"Left and right change the value. X goes back to the global one. It is saved by itself.", // MT_PROF_EDIT_HINT
        L"Keyboard and mouse have no preview: try them in the game. The mapping must be on in KEYBOARD & MOUSE.", // MT_PROF_KBM_NOTE
        L"PAIR A BLUETOOTH CONTROLLER", // MT_HUB_WIZ_BT
        L"CONNECT TO WI-FI", // MT_HUB_WIZ_WIFI
        L"STEP %d OF %d: %s", // MT_WZ_STEP
        L"ADAPTER", // MT_WZ_S_ADAPTER
        L"CONTROLLER TYPE", // MT_WZ_S_TYPE
        L"PAIRING MODE", // MT_WZ_S_HOWTO
        L"SEARCH", // MT_WZ_S_SEARCH
        L"CHOOSE AND CONNECT", // MT_WZ_S_PICK
        L"TEST", // MT_WZ_S_TEST
        L"DONE", // MT_WZ_S_DONE
        L"IF IT FAILS", // MT_WZ_S_HELP
        L"NETWORK", // MT_WZ_S_NETWORK
        L"CONNECTION", // MT_WZ_S_CONNECT
        L"CONTINUE", // MT_WZ_CONTINUE
        L"TRY AGAIN", // MT_WZ_RETRY
        L"FINISH", // MT_WZ_FINISH
        L"The AnyLink plugin is not running. Open Settings and choose Install or repair.", // MT_WZ_NO_PLUGIN
        L"No Bluetooth adapter found. Plug a USB Bluetooth adapter into the console and wait a few seconds.", // MT_WZ_BT_NONE
        L"The adapter needs a firmware file that is missing: %s. Install it from Settings > Firmware, or copy it to Apps\\AnyLink 360\\firmware. Then unplug the adapter and plug it in again.", // MT_WZ_BT_FW
        L"The AIC8800 firmware is missing or damaged (%s). Copy the firmware\\aic8800 folder of the AnyLink package to Apps\\AnyLink 360\\firmware and plug the adapter in again.", // MT_WZ_BT_FW_AIC
        L"The firmware did not load (%s). Unplug the adapter, plug it in again and check the log in Diagnostics.", // MT_WZ_BT_FW_FAIL
        L"The adapter is starting. Wait a few seconds. If it stays like this, unplug it and plug it in again.", // MT_WZ_BT_LOADING
        L"The adapter is busy with Bluetooth audio and cannot search. Press X to disconnect the audio. Your controllers stay connected.", // MT_WZ_BT_AUDIO
        L"The adapter is busy searching. Wait until it finishes.", // MT_WZ_BT_BUSY
        L"The adapter is ready.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"OTHER BLUETOOTH DEVICE", // MT_WZ_T_OTHER
        L"CABLE OR RECEIVER ONLY", // MT_WZ_T_CABLE
        L"Unplug the cable. If it is on, hold PS until it turns off. Then hold SHARE and PS together until the light bar flashes quickly.", // MT_WZ_HOW_DS4
        L"Unplug the cable and turn it off. Hold CREATE (top left of the touch pad) and PS together until the light bar blinks.", // MT_WZ_HOW_DS5
        L"Unplug the cable. Hold the small SYNC button on the top edge, next to the USB port, until the lights at the bottom start moving. It is not shown in the drawing.", // MT_WZ_HOW_SWITCH
        L"Slide the Joy-Con off the console. Hold the small SYNC button on its rail until the lights start moving. Pair one Joy-Con at a time. It is not shown in the drawing.", // MT_WZ_HOW_JOYCON
        L"Press the red SYNC button: on a Wii Remote it is under the battery cover; on a Wii U Pro, on the back. Use SYNC, not 1 + 2: AnyLink pairs with SYNC. The lights blink while it can be found.", // MT_WZ_HOW_WII
        L"Only models with Bluetooth work. Turn it on with the Xbox button, then hold the small pair button on the top edge until the Xbox button blinks quickly. It connects by itself.", // MT_WZ_HOW_XBOX
        L"First connect it to the console with its USB cable and wait a few seconds: AnyLink stores the adapter's address in it. Then unplug the cable and press PS. It connects by itself.", // MT_WZ_HOW_DS3
        L"The mode depends on the model: check its manual. On many: turn it on holding START + B (Android) or START + Y (Switch), then hold the pair button for 3 seconds until the lights run.", // MT_WZ_HOW_8BITDO
        L"Check the controller's manual to put it in pairing (discoverable) mode, and then continue.", // MT_WZ_HOW_OTHER
        L"These are not paired here: Xbox 360 controllers (console wireless or cable); Xbox One without Bluetooth (USB cable or Xbox Wireless Adapter); 2.4 GHz pads, also 8BitDo 2.4G (their own USB receiver); GameCube (USB adapter).", // MT_WZ_HOW_CABLE
        L"Searching. Keep the controller in pairing mode.", // MT_WZ_BT_SEARCHING
        L"Waiting for the controller to connect. Then press any of its buttons.", // MT_WZ_BT_WAITING
        L"Connecting to %s. Keep the controller close.", // MT_WZ_BT_CONNECTING
        L"Press every button and move the sticks. Hold B for 1 second to finish.", // MT_WZ_BT_TEST
        L"Choose your controller and press A.", // MT_WZ_BT_PICK
        L"PAIRED", // MT_WZ_BT_PAIRED
        L"Choose the pairing to delete. Nothing is deleted until you confirm.", // MT_WZ_BT_PICK_OLD
        L"There are no saved pairings.", // MT_WZ_BT_NO_SAVED
        L"Delete the pairing of %s? You will have to pair it again.", // MT_WZ_BT_CONFIRM
        L"YES, DELETE", // MT_WZ_BT_DELETE
        L"Controller paired and saved. Next time, just turn it on.", // MT_WZ_BT_SAVED
        L"The controller is connected. If it does not reconnect when you turn it on, repeat the wizard.", // MT_WZ_BT_LINKED
        L"PAIR ANOTHER", // MT_WZ_BT_AGAIN
        L"No controller was found.", // MT_WZ_BT_FAIL_NONE
        L"The controller did not connect.", // MT_WZ_BT_FAIL_CONNECT
        L"The controller disconnected during the test.", // MT_WZ_BT_FAIL_LOST
        L"- Bring it closer to the adapter and move away or turn off other controllers.", // MT_WZ_BT_TIP_NEAR
        L"- Reset the controller (see its manual) and put it in pairing mode again.", // MT_WZ_BT_TIP_RESET
        L"- If it was paired before, delete the old pairing with Y.", // MT_WZ_BT_TIP_OLD
        L"OLD PAIRINGS", // MT_WZ_BT_OLD
        L"Wi-Fi is off. Turning it on lets AnyLink use a compatible USB Wi-Fi adapter as the console's network. It takes effect after restarting the console, and you can turn it off again in the Wi-Fi screen.", // MT_WZ_W_OFF
        L"TURN WI-FI ON", // MT_WZ_W_ENABLE
        L"Wi-Fi is turned on. Restart the console and open this wizard again.", // MT_WZ_W_RESTART
        L"No compatible USB Wi-Fi adapter found. AnyLink does not drive the console's internal Wi-Fi: that one is set up in the Xbox 360 settings.", // MT_WZ_W_NO_ADAPTER
        L"No driver worked with this adapter. Plug it in again or restart the console. You can also choose the driver in the Wi-Fi screen (Y).", // MT_WZ_W_NO_DRIVER
        L"The adapter's firmware is missing or damaged. Install it from Settings > Firmware and plug the adapter in again.", // MT_WZ_W_FW
        L"The adapter is not answering. Unplug it and plug it in again.", // MT_WZ_W_ERROR
        L"The console is low on memory. AnyLink retries on its own; closing the game helps.", // MT_WZ_W_MEMORY
        L"The adapter is starting. Wait a few seconds.", // MT_WZ_W_STARTING
        L"Adapter %04X:%04X ready, driver %s, firmware loaded.", // MT_WZ_W_READY
        L"With a network cable connected, the console keeps using the cable. Wi-Fi is used when there is no cable.", // MT_WZ_W_PREFER_CABLE
        L"Wi-Fi has priority over the network cable (net_prefer=wifi in config.ini).", // MT_WZ_W_PREFER_WIFI
        L"WI-FI SCREEN", // MT_WZ_W_SCREEN
        L"Choose your network and press A.", // MT_WZ_W_PICK
        L"Network: %s", // MT_WZ_W_JOINING
        L"Joined. Testing address (DHCP), names (DNS) and Internet.", // MT_WZ_W_TESTING
        L"Connected and the Internet works. The network is saved.", // MT_WZ_W_OK
        L"Joined the network, but the console is using the cable, so Internet over Wi-Fi was not tested. Unplug the cable and press X to test it.", // MT_WZ_W_CABLE
        L"There is an address, but the name server (DNS) does not answer. Check that the router has Internet and the DNS setting of the console.", // MT_WZ_W_DNS
        L"DNS answers, but the test server did not. Internet may well work: that server can be down or blocked on your network.", // MT_WZ_W_NOREPLY
        L"The network answered with a different page. It may require signing in with a browser, which the console cannot do.", // MT_WZ_W_PORTAL
        L"The password seems to be wrong. Press A to type it again.", // MT_WZ_W_KEY
        L"The signal is too weak or the network stopped answering. Move the adapter or the router closer.", // MT_WZ_W_SIGNAL
        L"The router rejected the connection (code %u). Check its filters and device limit.", // MT_WZ_W_REJECTED
        L"Joined the network, but the router gave no address (DHCP). Restart the router or check its device limit.", // MT_WZ_W_DHCP
        L"The adapter stopped or was unplugged.", // MT_WZ_W_LOST
        L"The network did not finish connecting in time. Try again closer to the router.", // MT_WZ_W_TIMEOUT
        L"KEEP NETWORK", // MT_WZ_W_KEEP
        L"DISCARD", // MT_WZ_W_DISCARD
        L"BACKUP AND RESTORE", // MT_BK_TITLE
        L"Save your AnyLink settings to a file and put them back later, on this console or another one.", // MT_BK_INTRO
        L"CREATE A BACKUP", // MT_BK_NEW
        L"RESTORE A BACKUP", // MT_BK_RESTORE
        L"A restore is waiting. It is applied when the console restarts. Settings you change before that may be lost.", // MT_BK_PENDING
        L"REMOVE THE PENDING RESTORE", // MT_BK_DROP
        L"Save to", // MT_BK_WHERE
        L"Passwords and pairings", // MT_BK_SECRETS
        L"Wi-Fi passwords and controller pairings are NOT saved. The names of your networks and controllers are.", // MT_BK_NO_SECRETS
        L"Passwords and pairings are saved encrypted with a phrase that you choose. If you forget it, nobody can recover them.", // MT_BK_WITH_SECRETS
        L"CREATE", // MT_BK_CREATE
        L"BACKUP PHRASE", // MT_BK_PHRASE
        L"TYPE THE PHRASE AGAIN", // MT_BK_PHRASE_AGAIN
        L"At least 8 characters. A few unrelated words are better than one short password.", // MT_BK_PHRASE_HINT
        L"The phrase needs at least 8 characters.", // MT_BK_PHRASE_SHORT
        L"The two phrases are not the same. Nothing was saved.", // MT_BK_PHRASE_DIFF
        L"Working. Do not remove the drive.", // MT_BK_WORKING
        L"Backup saved in:", // MT_BK_DONE
        L"It has no passwords or pairings.", // MT_BK_DONE_PLAIN
        L"Passwords and pairings are encrypted. Keep the phrase: AnyLink does not store it.", // MT_BK_DONE_SEALED
        L"Lines AnyLink does not recognize and left out, in case they are private: %u", // MT_BK_OMITTED
        L"Lines AnyLink does not recognize, saved only in the encrypted part when possible: %u", // MT_BK_OMITTED_SEALED
        L"There are no backups. AnyLink looks for them in %s on every drive.", // MT_BK_EMPTY
        L"Choose a backup. The ones marked (auto) were made before a restore.", // MT_BK_PICK
        L"auto", // MT_BK_AUTO
        L"It has no passwords or pairings. What you have now stays.", // MT_BK_HAS_PLAIN
        L"It has encrypted passwords and pairings. Without the phrase you can restore the rest.", // MT_BK_HAS_SEALED
        L"Paired devices: %s", // MT_BK_PADS
        L"Settings", // MT_BK_I_SETTINGS
        L"Wi-Fi networks", // MT_BK_I_WIFI
        L"Game profiles", // MT_BK_I_PROFILES
        L"Controller mappings", // MT_BK_I_MAPPINGS
        L"Bluetooth pairings", // MT_BK_I_PAIRING
        L"ENTER THE PHRASE", // MT_BK_ENTER_PHRASE
        L"RESTORE WHAT IS ON", // MT_BK_APPLY
        L"Turn on at least one part.", // MT_BK_NONE_MARKED
        L"It was made by a newer AnyLink. Some settings may not work here.", // MT_BK_W_NEWER
        L"It has things this version does not know. Unknown settings are kept as they are; unknown files are skipped.", // MT_BK_W_UNKNOWN
        L"The console type or dashboard is different. The ones of this console stay.", // MT_BK_W_CONSOLE
        L"The pairings were made with another Bluetooth adapter. Those controllers must be paired again.", // MT_BK_W_ADAPTER
        L"Networks that will ask for their password again: %u", // MT_BK_W_NO_KEY
        L"Not everything fits. What you have now stays and some items are left out.", // MT_BK_W_FULL
        L"First, your settings are copied to another file on the AnyLink drive. The restore is applied when the console restarts: until then nothing changes, and what you change now may be lost.", // MT_BK_CONFIRM
        L"That copy has no passwords or pairings. This restore does not delete them.", // MT_BK_CONFIRM_PLAIN
        L"In that copy, passwords and pairings are encrypted with the same phrase.", // MT_BK_CONFIRM_SEALED
        L"RESTORE", // MT_BK_PREPARE
        L"Ready. Restart the console to apply it. If something is not right afterwards, restore the backup marked (auto).", // MT_BK_READY
        L"LATER", // MT_BK_LATER
        L"REMOVE", // MT_BK_REMOVE
        L"Cancelled. Nothing was changed.", // MT_BK_E_CANCEL
        L"Everything is already the same. There is nothing to restore.", // MT_BK_E_NOTHING
        L"The current AnyLink settings could not be read. Nothing was changed.", // MT_BK_E_READ
        L"The drive is not there or does not allow writing. Check it and try again.", // MT_BK_E_DRIVE
        L"There is not enough free space on the drive. Nothing was changed.", // MT_BK_E_SPACE
        L"The file could not be written. The drive may be full, protected or removed. Your settings were not changed.", // MT_BK_E_WRITE
        L"The console did not give random numbers, so nothing was encrypted or saved.", // MT_BK_E_RANDOM
        L"It is too big for a backup.", // MT_BK_E_BIG
        L"The phrase is wrong, or the encrypted part was altered. Nothing encrypted was restored.", // MT_BK_E_PHRASE
        L"This backup is damaged. Nothing was changed.", // MT_BK_E_DAMAGED
        L"This backup needs a newer AnyLink. Update and try again.", // MT_BK_E_NEWER
        L"This file is not an AnyLink backup.", // MT_BK_E_OTHER
        L"AnyLink is installing or updating. Finish that first and try again.", // MT_BK_E_BUSY
        L"Phone internet over USB", // MT_TETHER
        L"Uses the data or Wi-Fi of an Android phone. Turn on USB tethering on the phone after the console has started. Experimental.", // MT_TETHER_HINT
        L"Restart the console to apply it. Not available in safe mode or Cloud mode.", // MT_TETHER_RESTART
        L"No phone. Plug it in and turn on USB tethering.", // MT_TETHER_NONE
        L"Phone found, starting...", // MT_TETHER_STARTING
        L"Connected through the phone.", // MT_TETHER_CONNECTED
        L"The phone answers, but says it has no connection.", // MT_TETHER_NO_DATA
        L"Wi-Fi is in use and goes first.", // MT_TETHER_WAIT_WIFI
        L"The phone did not start. Turn USB tethering off and on again.", // MT_TETHER_ERROR
        L"Not enough memory. It will retry on its own.", // MT_TETHER_LOW_MEMORY
        L"Not available on this console or in this start.", // MT_TETHER_UNAVAILABLE
        L"NEW DEVICE, NOT IN THE TABLES", // MT_NEWDEV
        L"This start: normal.", // MT_CG_NOW_NORMAL
        L"This start: Cloud mode", // MT_CG_NOW_CLOUD
        L"Cloud mode", // MT_CG_MODE
        L"ONE TIME", // MT_CG_ONCE
        L"ALWAYS", // MT_CG_ALWAYS
        L"All of AnyLink works, but GodStix and NexusPlay games may not start or may freeze the console.", // MT_CG_H_OFF
        L"The next start is for playing in the cloud. The one after that is normal again, without touching anything.", // MT_CG_H_ONCE
        L"Every start is for playing in the cloud until you change it here.", // MT_CG_H_ALWAYS
        L"In Cloud mode there is no game sound on Bluetooth or USB headphones, no AmpJack, no USB Wi-Fi and no Guide panel, and controllers that are not Xbox do not reach the game.", // MT_CG_LOSES
        L"Changes count from the next start. When you finish a cloud game, do not go back to the dashboard: turn the console off completely. Leaving the game can end in a red ring.", // MT_CG_AFTER
        L"Test: also start", // MT_CG_TEST
        L"NOTHING", // MT_CG_T_NONE
        L"USB PATCHES", // MT_CG_T_KERNEL
        L"CONTROLLERS", // MT_CG_T_PADS
        L"GUIDE PANEL", // MT_CG_T_GUIDE
        L"Leave it on NOTHING to play. It is for finding out which part of AnyLink gets in the way: Cloud mode starts with this one part added. If the game does not start or the console freezes, turn it off and note which part it was.", // MT_CG_TEST_HELP
        L"CONNECTING", // MT_BT_ST_CONNECTING
        L"DISCONNECTING", // MT_BT_ST_CLOSING
        L"FAILED", // MT_BT_ST_FAILED
        L"Press the button on the controller", // MT_BT_PRESS_PAD
        L"SCREEN SHAPE", // MT_CFG_SCREEN_SHAPE
        L"TEXT SIZE", // MT_CFG_TEXT_SIZE
        L"NORMAL", // MT_TEXT_NORMAL
        L"LARGE", // MT_TEXT_LARGE
        L"Does it look right? If you do not confirm, the previous setting comes back in %u s.", // MT_SCREEN_ASK
        L"KEEP", // MT_SCREEN_KEEP
        L"PREVIOUS SCREEN SETTING RESTORED", // MT_SCREEN_REVERTED
        L"RESTART DEVICES", // MT_DV_TITLE
        L"ALL", // MT_DV_ALL
        L"USB AUDIO", // MT_DV_AUDIO
        L"USB CONTROLLERS", // MT_DV_PADS
        L"WAIT", // MT_DV_WAIT
        L"NONE", // MT_DV_ABSENT
        L"READY", // MT_DV_READY
        L"SHARED", // MT_DV_SHARED
        L"NO ANSWER", // MT_DV_NO_ANSWER
        L"Restarts the USB devices that AnyLink 360 handles, without unplugging them. USB drives, hubs, and Xbox 360 and Xbox One controllers are never touched.", // MT_DV_HELP
        L"A device did not come back. The console cannot cut the power to a USB port: turn the console off, unplug the device for 10 seconds, plug it in again and turn it on.", // MT_DV_POWER
        L"Restart now? Sound, network or controllers can stop for up to half a minute. They come back on their own.", // MT_DV_ASK
        L"The controller you are using depends on it and will disconnect. If it does not come back, press its button.", // MT_DV_ASK_PAD
        L"NO", // MT_DV_NO
        L"YES", // MT_DV_YES
        L"Restarting. You can leave this screen: it finishes on its own.", // MT_DV_RUNNING
        L"Not possible in Cloud mode or during a cloud game.", // MT_DV_CLOUD
        L"An update is downloading or copying. Try again when it finishes.", // MT_DV_UPDATE
        L"The console is still starting. Try again in a few seconds.", // MT_DV_BOOT
        L"SHARED: part of that device does not belong to AnyLink 360, a USB drive for example. It was not touched.", // MT_DV_SHARED_HELP
        L"Closing the devices. The console restarts now.", // MT_DV_CLOSING
        L"MANAGER SOUNDS", // MT_CFG_SOUNDS
        L"SOUND VOLUME", // MT_CFG_SOUND_VOLUME
        L"CONSOLE PLUGINS", // MT_PL_TITLE
        L"LOADED", // MT_PL_LOADED
        L"DISABLED", // MT_PL_OFF
        L"NO FILE", // MT_PL_MISSING
        L"%s reads this file when the console starts.", // MT_PL_READS
        L"Not in use: %s is read first.", // MT_PL_SHADOW
        L"No launch.ini or pploader.ini was found on the hard drive, USB or memory units. If yours is on a USB drive, plug it in and open this screen again.", // MT_PL_NONE
        L"A disables the selected plugin, or enables it again. Its file is not deleted.", // MT_PL_HELP
        L"Disable this plugin? It stays in this list so you can enable it again, and a copy of the ini is saved as .anylink.bak. Applies on restart.", // MT_PL_ASK_OFF
        L"Enable this plugin again? It returns to its slot, or to the first free one. Applies on restart.", // MT_PL_ASK_ON
        L"This is AnyLink. After restarting, its controllers, Bluetooth and network will not work: keep an Xbox 360 controller at hand. To enable it again, open this Manager and come back to this screen.", // MT_PL_ASK_SELF
        L"YES, DISABLE", // MT_PL_YES_OFF
        L"YES, ENABLE", // MT_PL_YES_ON
        L"Saved. It applies when the console restarts.", // MT_PL_DONE
        L"With ABadAvatar or XeUnshackle, run the exploit again after restarting.", // MT_PL_RERUN
        L"This launch.ini is in the console's internal flash and AnyLink does not write there. Change it with DashLaunch.", // MT_PL_FLASH
        L"The file changed since it was read. Nothing was touched; check the list and try again.", // MT_PL_E_CHANGED
        L"All 5 slots are in use. Disable another plugin first.", // MT_PL_E_FULL
        L"This ini cannot be read or edited safely: damaged, UTF-16 or larger than 16 KB. Nothing was touched.", // MT_PL_E_READ
        L"The change could not be saved. Check that the drive has free space and is not write-protected.", // MT_PL_E_WRITE
        L"Console date is out of sync (e.g. 2005). Press Y in Speed Test to sync clock.", // MT_M_TLS_CLOCK_BAD
        L"SYNC CLOCK", // MT_CLOCK_SYNC_BTN
        L"SYNCING CLOCK...", // MT_CLOCK_SYNCING
        L"CLOCK SYNCED", // MT_CLOCK_SYNC_OK
        L"CLOCK SYNC FAILED", // MT_CLOCK_SYNC_FAIL
        L"DASHBOARD ON EXIT", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- ES
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"AUDIO BLUETOOTH", // MT_HUB_AUDIO_BT
        L"AUDIO USB", // MT_HUB_AUDIO_USB
        L"CONTROLES Y PERIFÉRICOS", // MT_HUB_CONTROLS
        L"DIAGNÓSTICO", // MT_HUB_DIAG
        L"CONFIGURACIÓN", // MT_HUB_CONFIG
        L"IDIOMA", // MT_LANGUAGE
        L"CAPTURA HID USB", // MT_CTRL_CAPTURE
        L"BATERÍA", // MT_CTRL_BATTERY
        L"MANDO VIRTUAL XINPUT", // MT_CTRL_VIRTUAL
        L"HID GENÉRICO (EXP.)", // MT_CTRL_GENERIC
        L"TECLADO / RATÓN", // MT_CTRL_KBM
        L"TESTER DE MANDO / VIBRACIÓN", // MT_CTRL_TEST
        L"REMAPEAR BOTONES", // MT_CTRL_REMAP
        L"ON", // MT_ON
        L"OFF", // MT_OFF
        L"AUTO", // MT_DEFAULT
        L"NINGUNO", // MT_NONE
        L"ACTIVADA", // MT_ENABLED
        L"DESACTIVADA", // MT_DISABLED
        L"NO REPORTA", // MT_NO_REPORT
        L"POR CABLE", // MT_WIRED
        L"REMAPEAR CONTROLES", // MT_REMAP_TITLE
        L"Pulsa el botón a asignar...", // MT_REMAP_WAIT
        L"Asignado", // MT_REMAP_DONE
        L"No se detectó botón (tiempo agotado)", // MT_REMAP_TIMEOUT
        L"RESTABLECER AUTO", // MT_REMAP_RESET
        L"SELECCIONAR", // MT_PROMPT_SELECT
        L"ATRÁS", // MT_PROMPT_BACK
        L"CAMBIAR", // MT_PROMPT_CHANGE
        L"OLVIDAR BT", // MT_PROMPT_FORGET
        L"CAPTURAR", // MT_PROMPT_CAPTURE
        L"REINICIAR", // MT_PROMPT_RESET
        L"AJUSTES GUARDADOS", // MT_TOAST_SAVED
        L"RECONECTA EL DISPOSITIVO", // MT_TOAST_REPLUG
        L"REMAPEO REINICIADO", // MT_TOAST_RESET
        L"CAPTURA HID APAGADA. Actívala en la fila 1 y reconecta.", // MT_CAPTURE_OFF
        L"SIN MANDO HID CONECTADO (USB / BT)", // MT_NO_HID
        L"CONTROL BLUETOOTH A2DP / HFP Y AUDIO", // MT_HUB_SUBTITLE
        L"SALIR", // MT_EXIT
        L"[PULSA A]", // MT_PRESS_A
        L"LISTO", // MT_READY
        L"INIT", // MT_INIT
        L"ESPERANDO", // MT_WAITING
        L"ACTIVO", // MT_ACTIVE
        L"LIBRE", // MT_FREE
        L"CONECTADO", // MT_CONNECTED
        L"NO DISPONIBLE", // MT_UNAVAILABLE
        L"PLUGIN ACTIVO: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"AVISO: PLUGIN AnyLink360.xex NO DETECTADO", // MT_PLUGIN_NOT_FOUND
        L"PLUGIN EN DISCO - REINICIA CONSOLA", // MT_PLUGIN_ON_DISK
        L"CARGA AnyLink360.xex EN DASHLAUNCH (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"PULSA (A) PARA REINTENTAR O (B) PARA VOLVER", // MT_PLUGIN_RETRY_HINT
        L"BUSCAR DISPOSITIVOS BT", // MT_BT_SCAN
        L"DETENER BÚSQUEDA BT", // MT_BT_STOP_SCAN
        L"[ESCANEANDO...]", // MT_BT_SCANNING
        L"DESCONECTAR DISPOSITIVO", // MT_BT_DISCONNECT
        L"OLVIDAR GUARDADO", // MT_BT_FORGET
        L"CONECTAR", // MT_PROMPT_CONNECT
        L"DESCONECTAR", // MT_PROMPT_DISCONNECT
        L"SALIDA AUDIO L/R Y MICRÓFONO HFP", // MT_AUDIO_HDR
        L"VOLUMEN BLUETOOTH", // MT_AUDIO_VOL
        L"SILENCIAR AUDIO", // MT_AUDIO_MUTE
        L"MODO A2DP / HFP", // MT_AUDIO_PROFILE
        L"TONO 440 HZ", // MT_AUDIO_TONE
        L"GUARDAR CONFIG.INI", // MT_AUDIO_SAVE
        L"DISPOSITIVO USB", // MT_USB_DEVICE
        L"CANALES USB", // MT_USB_CHANNELS
        L"VOLUMEN USB", // MT_USB_VOL
        L"SILENCIAR USB", // MT_USB_MUTE
        L"RUTA DE SALIDA", // MT_USB_OUTPUT
        L"PROBAR CANALES", // MT_USB_TEST
        L"ACTUALIZAR LOG", // MT_DIAG_REFRESH
        L"ÚLTIMAS LÍNEAS DE AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"GUARDAR CONFIGURACIÓN", // MT_CFG_SAVE
        L"RECONECTAR ÚLTIMO BT", // MT_CFG_RECONNECT
        L"OLVIDAR GUARDADO", // MT_CFG_FORGET
        L"VERIFICAR IPC", // MT_CFG_IPC
        L"TEMA / COLOR", // MT_THEME
        L"SALIR AL DASHBOARD", // MT_CFG_EXIT
        L"VERDE", // MT_THEME_GREEN
        L"AZUL", // MT_THEME_BLUE
        L"ROJO", // MT_THEME_RED
        L"NARANJA", // MT_THEME_ORANGE
        L"MORADO", // MT_THEME_PURPLE
        L"TESTER DE MANDO Y VIBRACIÓN", // MT_TESTER_TITLE
        L"MANTÉN X: VIBRAR  |  MANTÉN Y: BORRAR MÍN/MÁX  |  MANTÉN B: ATRÁS", // MT_TESTER_HOLD_HINT
        L"VIBRANDO JUGADOR SELECCIONADO (0.7 S)", // MT_TESTER_VIB_TOAST
        L"SIN MANDO EN ESTE PUERTO", // MT_TESTER_NO_PAD
        L"A = CAPTURAR | IZQ/DER = CAMBIAR | X = RESET", // MT_REMAP_HINT
        L"DESCONECTAR MANDOS BT", // MT_CTRL_DISCONNECT_PADS
        L"RESTAURAR MAPEO DE FÁBRICA", // MT_CTRL_RESET_REMAP
        L"RESTAURAR FÁBRICA (TODO + BT)", // MT_CFG_FACTORY_RESET
        L"DESCONECTANDO MANDOS BT...", // MT_TOAST_PADS_DISCONNECTED
        L"PULSA A OTRA VEZ PARA RESTABLECER", // MT_TOAST_FACTORY_CONFIRM
        L"FÁBRICA RESTAURADA - BT OLVIDADOS", // MT_TOAST_FACTORY_DONE
        L"DESC. MANDOS", // MT_PROMPT_DISC_PADS
        L"DISPOSITIVO OLVIDADO Y BORRADO", // MT_TOAST_FORGOTTEN
        L"NO SE PUDO OLVIDAR DISPOSITIVO", // MT_TOAST_FORGET_FAIL
        L"DISPOSITIVO GUARDADO OLVIDADO (CONFIG LIMPIO)", // MT_TOAST_FORGOTTEN_CONFIG
        L"ERROR AL OLVIDAR DISPOSITIVO", // MT_TOAST_FORGET_CONFIG_FAIL
        L"DESCONECTANDO DISPOSITIVO BT...", // MT_TOAST_DISCONNECTING
        L"DETENIENDO ESCANEO BT...", // MT_TOAST_STOP_SCAN
        L"BUSCANDO DISPOSITIVOS...", // MT_TOAST_SCANNING
        L"ADAPTADOR BT NO LISTO", // MT_TOAST_ADAPTER_NOT_READY
        L"DESCONECTANDO ENLACE ACTIVO...", // MT_TOAST_DISCONNECTING_LINK
        L"INICIANDO ENLACE ACL/AVDTP...", // MT_TOAST_CONNECTING_LINK
        L"NO SE PUDO INICIAR CONEXIÓN", // MT_TOAST_CONNECT_FAIL
        L"AUDIO SILENCIADO (MUTE)", // MT_TOAST_AUDIO_MUTED
        L"AUDIO REACTIVADO", // MT_TOAST_AUDIO_UNMUTED
        L"MODO CHAT: HFP + MICRÓFONO (8KHZ SCO)", // MT_TOAST_PROFILE_CHAT
        L"MODO JUEGO: A2DP ESTÉREO (48KHZ)", // MT_TOAST_PROFILE_GAME
        L"TONO 440HZ ACTIVO", // MT_TOAST_TONE_ON
        L"TONO 440HZ DETENIDO", // MT_TOAST_TONE_OFF
        L"AUDIO Y PERFIL GUARDADOS EN CONFIG.INI", // MT_TOAST_AUDIO_SAVED
        L"AUDIO USB: USA UN DAC/AURICULAR UAC1 Y RECONÉCTALO", // MT_TOAST_USB_DAC_HINT
        L"AUDIO USB SILENCIADO", // MT_TOAST_USB_MUTED
        L"AUDIO USB REACTIVADO", // MT_TOAST_USB_UNMUTED
        L"PROBANDO CANALES USB (600 ms c/u)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI GUARDADO (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"CAPTURA HID ACTIVADA: RECONECTA EL MANDO", // MT_TOAST_HID_ON
        L"CAPTURA HID DESACTIVADA", // MT_TOAST_HID_OFF
        L"MANDO VIRTUAL XINPUT ACTIVADO", // MT_TOAST_PAD_ON
        L"MANDO VIRTUAL XINPUT DESACTIVADO", // MT_TOAST_PAD_OFF
        L"HID GENÉRICO ON: RECONECTA EL MANDO", // MT_TOAST_GENERIC_ON
        L"HID GENÉRICO OFF", // MT_TOAST_GENERIC_OFF
        L"TECLADO/RATÓN HID ON: RECONECTA (EXPERIMENTAL)", // MT_TOAST_KBM_ON
        L"TECLADO/RATÓN HID OFF", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG ACTUALIZADO", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI GUARDADO", // MT_TOAST_CONFIG_SAVED
        L"RECONECTANDO ÚLTIMO DISPOSITIVO...", // MT_TOAST_RECONNECTING
        L"SIN DISPOSITIVO PREVIO EN CONFIG.INI", // MT_TOAST_NO_PREV
        L"IPC v3.1 ACTIVA (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"PLUGIN NO DETECTADO", // MT_TOAST_PLUGIN_MISSING
        L"CONECTADO (INICIALIZANDO...)  %04X:%04X", // MT_DEV_INIT_FORMAT
        L"NO DETECTADO - CONECTA UN DAC/AURICULAR UAC1", // MT_DEV_NOT_DETECTED
        L"SIN ERRORES", // MT_NO_ERRORS
        L"[SIN MANDO]", // MT_PAD_NONE
        L"MANDO", // MT_TAG_PAD
        L"TECLADO", // MT_TAG_KEYBOARD
        L"RATÓN", // MT_TAG_MOUSE
        L"[Audio] ", // MT_TAG_AUDIO
        L"CONECTANDO ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL CONECTADO", // MT_STATE_ACL_CONNECTED
        L"AUDIO A2DP ACTIVO", // MT_STATUS_A2DP_ACTIVE
        L"ERROR DE ENLACE", // MT_STATUS_LINK_ERROR
        L"AUTO USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"SOLO BT", // MT_ROUTE_BT_ONLY
        L"SOLO USB", // MT_ROUTE_USB_ONLY
        L"AUDIO USB DESACTIVADO (usb_audio_enabled=0 en config.ini)", // MT_USB_AUDIO_DISABLED
        L"NO SE ENCONTRÓ Apps\\AnyLink 360\\AnyLink360.log", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u DISPOSITIVOS", // MT_DEVICES_FORMAT
        L"REMAPEO GUIADO (ASISTENTE)", // MT_REMAP_WIZARD
        L"INVERTIR A / B", // MT_REMAP_SWAP_AB
        L"ASISTENTE INICIADO", // MT_WIZ_START
        L"PASO OMITIDO", // MT_WIZ_SKIP
        L"REMAPEO GUIADO COMPLETO", // MT_WIZ_DONE
        L"X = OMITIR AHORA", // MT_WIZ_SKIP_NOW
        L"%u S RESTANTES", // MT_WIZ_SECONDS
        L"STICK IZQ: MOVER DERECHA", // MT_AXIS_LX
        L"STICK IZQ: MOVER ARRIBA", // MT_AXIS_LY
        L"STICK DER: MOVER DERECHA", // MT_AXIS_RX
        L"STICK DER: MOVER ARRIBA", // MT_AXIS_RY
        L"A / B INVERTIDOS", // MT_TOAST_SWAP_AB_ON
        L"A / B RESTAURADOS", // MT_TOAST_SWAP_AB_OFF
        L"REMAPEO GUIADO CANCELADO", // MT_WIZ_CANCELLED
        L"EN ESPERA", // MT_STATE_IDLE
        L"ABRIENDO L2CAP...", // MT_STATE_OPENING_L2CAP
        L"NEGOCIANDO AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"VOZ HFP/SCO ACTIVA", // MT_STATE_HFP_ACTIVE
        L"DESCONOCIDO", // MT_STATE_UNKNOWN
        L"ADAPTADOR: %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"VOL/MUTE/MODO", // MT_CFG_SAVE_HINT
        L"[INICIANDO]", // MT_STATE_STARTING
        L"REPOSO", // MT_STATE_NEUTRAL
        L"COMPUESTO", // MT_TAG_COMPOSITE
        L"MODO AVANZADO", // MT_ADVANCED_MODE
        L"MODO AVANZADO ACTIVADO", // MT_ADVANCED_ON
        L"MODO AVANZADO DESACTIVADO", // MT_ADVANCED_OFF
        L"CONECTA UN MANDO (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"TECLADO Y RATÓN", // MT_KBM_TITLE
        L"ACTIVAR TECLADO / RATÓN", // MT_KBM_ENABLE
        L"SENSIBILIDAD DEL RATÓN", // MT_KBM_SENS
        L"ZONA MUERTA DEL RATÓN", // MT_KBM_DEAD
        L"INVERTIR RATÓN Y", // MT_KBM_INVERT
        L"REMAPEAR TECLADO", // MT_KBM_REMAP_KEYS
        L"REMAPEAR RATÓN", // MT_KBM_REMAP_MOUSE
        L"RESTABLECER TECLADO / RATÓN", // MT_KBM_RESET
        L"PULSA UNA TECLA...", // MT_KBM_PRESS_KEY
        L"PULSA UN BOTÓN DEL RATÓN...", // MT_KBM_PRESS_MOUSE
        L"MAPEADOR TECLADO/RATÓN ON (RECONECTA SI HACE FALTA)", // MT_KBM_MAP_ON
        L"MAPEADOR TECLADO/RATÓN OFF", // MT_KBM_MAP_OFF
        L"TEST DE ANALÓGICOS", // MT_ANALOG_TITLE
        L"STICK IZQUIERDO", // MT_ANALOG_LEFT
        L"STICK DERECHO", // MT_ANALOG_RIGHT
        L"MUEVE LOS STICKS Y GATILLOS", // MT_ANALOG_HINT
        L"ZONA MUERTA", // MT_ANALOG_DZ
        L"DENTRO", // MT_ANALOG_INSIDE
        L"FUERA", // MT_ANALOG_OUTSIDE
        L"SIGUE EL PUNTO (TEST CIRCULAR)", // MT_ANALOG_FOLLOW
        L"GALERÍA DE DISEÑOS DE MANDO", // MT_LAYOUTS_TITLE
        L"IZQ/DER O A: CAMBIAR DISEÑO", // MT_LAYOUTS_HINT
        L"BOTÓN OMITIDO (OFF)", // MT_REMAP_TARGET_OFF
        L"BOTÓN RESTABLECIDO (AUTO)", // MT_REMAP_TARGET_AUTO
        L"EXCEPCIÓN ELIMINADA", // MT_EXC_REMOVED
        L"TÍTULO EXCLUIDO (EMULACIÓN OFF)", // MT_EXC_ADDED
        L"LISTA ACTUALIZADA", // MT_LIST_UPDATED
        L"MANTÉN START+BACK 2S: CANCELAR  |  ESPERA 8S: OMITIR", // MT_WIZ_HOLD_CANCEL
        L"AUDIO USB DS4/PS5", // MT_DS4_AUDIO
        L"STICK IZQ -> CRUCETA (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"STICK IZQ -> CRUCETA ON", // MT_TOAST_LS_DPAD_ON
        L"STICK IZQ -> CRUCETA OFF", // MT_TOAST_LS_DPAD_OFF
        L"INSTALADOR COMPLETO / ASISTENTE", // MT_INST_MENU_ITEM
        L"INSTALADOR ANYLINK 360 v6.1", // MT_INST_TITLE
        L"1/5  SELECCIONA TU IDIOMA", // MT_INST_STEP_LANG
        L"2/5  TIPO DE CONSOLA / HACK", // MT_INST_STEP_HACK
        L"3/5  ORIGEN Y OPCIONES", // MT_INST_STEP_OPTS
        L"4/5  SLOTS DE DASHLAUNCH", // MT_INST_STEP_SLOTS
        L"5/5  INSTALANDO ANYLINK 360", // MT_INST_STEP_RUN
        L"Elige tu idioma para comenzar (cambia al instante).", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini en Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini en Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Experimental)", // MT_INST_HACK_PP
        L"ORIGEN DE ARCHIVOS", // MT_INST_SRC
        L"GITHUB (EN LÍNEA)", // MT_INST_SRC_ONLINE
        L"ARCHIVOS LOCALES (SIN INTERNET)", // MT_INST_SRC_LOCAL
        L"UNIDAD DE DESTINO", // MT_INST_DRIVE
        L"ACTIVAR USB ETHERNET (1G / 100M)", // MT_INST_USB_ETH
        L"SLOT DE PLUGIN", // MT_INST_SLOT_LABEL
        L"AUTO (PRIMER HUECO LIBRE)", // MT_INST_SLOT_AUTO
        L"QUITAR PLUGINS MARCADOS", // MT_INST_RM_CONFLICTS
        L"COMENZAR INSTALACIÓN AHORA", // MT_INST_START_BTN
        L"SIGUIENTE", // MT_INST_NEXT
        L"IR AL MANAGER", // MT_INST_SKIP
        L"REINICIAR CONSOLA", // MT_INST_REBOOT
        L"REINTENTAR", // MT_INST_RETRY
        L"ABRIR MANAGER", // MT_INST_OPEN_MGR
        L"DETECTADO", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3: AnyLink360.xex y launch.ini se instalan en Hdd1:.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle: AnyLink360.xex va en Hdd1: y launch.ini se guarda en Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader: AnyLink360.xex y pploader.ini se instalan en Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Versión anterior de AnyLink detectada -> se reemplazará por la última versión.", // MT_INST_OLD_FOUND
        L"Hay plugins que chocan: sube y marca los que quieras quitar.", // MT_INST_CONFLICTS_FOUND
        L"ACTUALIZACIÓN DISPONIBLE EN GITHUB", // MT_INST_UPD_TITLE
        L"Hay una versión nueva de AnyLink 360 disponible. ¿Instalar ahora u omitir?", // MT_INST_UPD_BODY
        L"INSTALAR ACTUALIZACIÓN", // MT_INST_UPD_NOW
        L"OMITIR POR AHORA", // MT_INST_UPD_SKIP
        L"LIBRE", // MT_INST_SLOT_FREE
        L"CONFLICTO", // MT_INST_SLOT_CONFLICT
        L"MODO CLOUD GAMING (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"REINICIO REQUERIDO", // MT_CLOUD_MODE_RESTART
        L"Modo cloud gaming ACTIVADO: AmpJack y el audio Bluetooth no se pueden usar en este modo. Reinicia la consola para aplicar.", // MT_CLOUD_MODE_ON
        L"Modo cloud gaming DESACTIVADO: AmpJack y el audio Bluetooth ya se pueden usar. Reinicia la consola para aplicar.", // MT_CLOUD_MODE_OFF
        L"INVERTIR RATÓN X", // MT_KBM_INVERT_X
        L"RATÓN A STICK DERECHO", // MT_KBM_MOUSE_TO_STICK
        L"ARREGLOS DE SALIDA CLOUD (EXPERIMENTAL)", // MT_CLOUD_EXIT_FIX_LABEL
        L"APUNTADO DIRECTO (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"AGREGA AnyLink360.xex A Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER NO CARGÓ AnyLink360.xex - VER manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"ID DEL TÍTULO", // MT_MH_TITLE_ID
        L"CÁMARA", // MT_MH_CAMERA
        L"CÁMARA ENCONTRADA", // MT_MH_CAMERA_MATCHED
        L"SIN CÁMARA", // MT_MH_NO_CAMERA
        L"ENTRADA TECLADO/RATÓN", // MT_MH_KBM_INPUT
        L"LÍNEAS DE CÁMARA", // MT_MH_CAMERA_LINES
        L"ÚLTIMO USO", // MT_MH_LAST_USE
        L"ACTUALIZAR", // MT_MH_REFRESH
        L"ESTADO ACTUALIZADO", // MT_MH_REFRESHED
        L"INFORME DE DISPOSITIVO", // MT_DEVREP_TITLE
        L"GENERAR", // MT_DEVREP_GENERATE
        L"NINGUN DISPOSITIVO VISTO", // MT_DEVREP_EMPTY
        L"PULSA BOTONES DEL DISPOSITIVO DURANTE LA CAPTURA", // MT_DEVREP_HINT
        L"CAPTURANDO", // MT_DEVREP_CAPTURING
        L"ESCRIBIENDO INFORME", // MT_DEVREP_WRITING
        L"GUARDADO", // MT_DEVREP_SAVED
        L"FALLÓ EL INFORME", // MT_DEVREP_ERROR
        L"SIN USAR", // MT_DEVREP_UNUSED
        L"FALTA FIRMWARE", // MT_BT_FW_MISSING
        L"FALTA EL FIRMWARE AIC8800. INSTÁLALO DESDE EL PAQUETE DE ANYLINK", // MT_BT_FW_AIC_MISSING
        L"FIRMWARE AIC8800 DAÑADO. BORRA AnyLink\\firmware\\aic8800 SI EXISTE Y REINSTALA", // MT_BT_FW_AIC_CORRUPT
        L"FALLÓ LA CARGA DEL FIRMWARE AIC8800. DESENCHUFA EL ADAPTADOR Y VUELVE A ENCHUFARLO", // MT_BT_FW_AIC_FAILED
        L"WI-FI: ARRANCANDO EL ADAPTADOR", // MT_WIFI_STARTING
        L"WI-FI: FALTA EL FIRMWARE AIC8800. INSTÁLALO DESDE EL PAQUETE DE ANYLINK", // MT_WIFI_FW_MISSING
        L"WI-FI: FIRMWARE AIC8800 DAÑADO. BORRA AnyLink\\firmware\\aic8800 SI EXISTE Y REINSTALA", // MT_WIFI_FW_CORRUPT
        L"WI-FI: ERROR DEL ADAPTADOR. DESENCHÚFALO Y VUELVE A ENCHUFARLO", // MT_WIFI_ERROR
        L"WI-FI: BUSCANDO REDES", // MT_WIFI_SEARCHING
        L"WI-FI: NO HAY RED GUARDADA. ELIGE UNA EN EL MENÚ WI-FI", // MT_WIFI_NO_NETWORK
        L"WI-FI: CONECTANDO", // MT_WIFI_CONNECTING
        L"WI-FI: CLAVE INCORRECTA. ABRE LA RED EN EL MENÚ WI-FI Y CÁMBIALA", // MT_WIFI_WRONG_KEY
        L"WI-FI: LA RED GUARDADA NO ESTÁ A LA VISTA", // MT_WIFI_NOT_FOUND
        L"WI-FI: LA SEGURIDAD DE LA RED NO COINCIDE CON LO GUARDADO O NO SE ADMITE", // MT_WIFI_SECURITY
        L"WI-FI: CONEXIÓN PERDIDA, REINTENTANDO", // MT_WIFI_RETRYING
        L"WI-FI: CONECTADO", // MT_WIFI_CONNECTED
        L"WI-FI: FALTAN ARCHIVOS DEL ADAPTADOR O ESTÁN DAÑADOS. REINSTALA ANYLINK O COPIA DE NUEVO SU CARPETA firmware", // MT_WIFI_FW_REPAIR
        L"WI-FI: APAGADO", // MT_WIFI_OFF
        L"WI-FI: ELIGE UNA RED. NINGUNA DE LAS GUARDADAS SE CONECTA SOLA", // MT_WIFI_PICK_NETWORK
        L"WI-FI: NINGÚN DRIVER FUNCIONÓ CON ESTE ADAPTADOR. PRUEBA OTRO PUERTO USB Y REINICIA LA CONSOLA", // MT_WIFI_NO_DRIVER
        L"WI-FI: FALTA MEMORIA, SE REINTENTA SOLO", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"ADAPTADOR", // MT_WIFI_ADAPTER
        L"PAÍS", // MT_WIFI_COUNTRY
        L"REDES GUARDADAS", // MT_WIFI_SAVED_NETS
        L"BUSCAR REDES", // MT_WIFI_SCAN
        L"BUSCANDO...", // MT_WIFI_SCANNING
        L"RED OCULTA", // MT_WIFI_HIDDEN
        L"ABIERTA", // MT_WIFI_OPEN
        L"EMPRESA", // MT_WIFI_BUSINESS
        L"CONECTAR SIEMPRE", // MT_WIFI_AUTOJOIN
        L"SEGURIDAD", // MT_WIFI_SECURITY_ROW
        L"CAMBIAR CLAVE", // MT_WIFI_CHANGE_PASS
        L"OLVIDAR ESTA RED", // MT_WIFI_FORGET
        L"MANUAL", // MT_WIFI_MANUAL
        L"SEÑAL", // MT_WIFI_SIGNAL
        L"WI-FI: NO HAY ADAPTADOR. CONECTA UN ADAPTADOR WI-FI USB COMPATIBLE", // MT_WIFI_NO_ADAPTER
        L"REINICIA LA CONSOLA PARA TERMINAR DE ENCENDER EL WI-FI", // MT_WIFI_RESTART_ON
        L"NO SE VE NINGUNA RED. ACERCA EL ADAPTADOR AL ROUTER Y BUSCA OTRA VEZ", // MT_WIFI_EMPTY
        L"AÚN NO HAY REDES GUARDADAS. VUELVE ATRÁS Y ELIGE UNA DE LA LISTA", // MT_WIFI_EMPTY_SAVED
        L"EL PLUGIN ACTIVO ES MÁS ANTIGUO QUE ESTE MANAGER Y NO TIENE MENÚ WI-FI. ACTUALÍZALO DESDE AJUSTES Y REINICIA LA CONSOLA", // MT_WIFI_OLD_PLUGIN
        L"EL PAÍS DONDE ESTÁS DECIDE QUÉ CANALES Y POTENCIA SE PERMITEN. AUTO ES LO MÁS SEGURO", // MT_WIFI_COUNTRY_HINT
        L"PAÍS GUARDADO. REINICIA LA CONSOLA PARA APLICARLO", // MT_WIFI_COUNTRY_SAVED
        L"AL BUSCAR SE CORTA LA CONEXIÓN UNOS SEGUNDOS", // MT_WIFI_SCAN_HINT
        L"RED GUARDADA. CONECTANDO...", // MT_WIFI_JOINING
        L"RED OLVIDADA", // MT_WIFI_FORGOTTEN
        L"SE BORRARÁ LA CLAVE GUARDADA. PULSA A OTRA VEZ PARA CONFIRMAR", // MT_WIFI_FORGET_ASK
        L"CLAVE NO VÁLIDA: DE 8 A 63 LETRAS, NÚMEROS O SÍMBOLOS, SIN ACENTOS NI Ñ", // MT_WIFI_BAD_PASS
        L"ESE NOMBRE NO ES VÁLIDO: CABEN HASTA 32 CARACTERES", // MT_WIFI_BAD_SSID
        L"NO SE PUDO ABRIR EL TECLADO DE LA CONSOLA. PRUEBA OTRA VEZ", // MT_WIFI_KB_FAIL
        L"NO CABEN MÁS REDES. OLVIDA UNA ANTES", // MT_WIFI_FULL
        L"NO SE PUDO HACER. PRUEBA OTRA VEZ EN UNOS SEGUNDOS", // MT_WIFI_FAILED
        L"NO SE PUDO GUARDAR wifi.ini. REVISA EL ESPACIO LIBRE DE LA UNIDAD", // MT_WIFI_FILE_ERROR
        L"ESTE ADAPTADOR SOLO TIENE UN DRIVER: NO HAY NADA QUE ELEGIR", // MT_WIFI_ONE_DRIVER
        L"ESE DRIVER YA FALLÓ. REINICIA LA CONSOLA PARA VOLVER A PROBARLO", // MT_WIFI_DRIVER_TRIED
        L"ESTA RED USA UNA SEGURIDAD ANTIGUA (WEP, WPA O TKIP). PON EL ROUTER EN WPA2 O WPA3", // MT_WIFI_B_OLD
        L"ESTA RED EXIGE WPA3 Y ESTE ADAPTADOR NO PUEDE USARLO. PERMITE WPA2 EN EL ROUTER", // MT_WIFI_B_WPA3
        L"ESTE ROUTER USA UNA FORMA ANTIGUA DE WPA3 (SIN H2E). ACTUALÍZALO O PERMITE WPA2", // MT_WIFI_B_H2E
        L"ESTE TIPO DE RED NO SE ADMITE. SIRVEN LAS REDES DE CASA ABIERTAS, WPA2 Y WPA3", // MT_WIFI_B_OTHER
        L"Clave del Wi-Fi", // MT_WIFI_KB_PASS
        L"De 8 a 63 caracteres", // MT_WIFI_KB_PASS_HINT
        L"De 8 a 63 caracteres, o vacía si no tiene clave", // MT_WIFI_KB_PASS_OPEN
        L"Nombre de la red", // MT_WIFI_KB_SSID
        L"Igual que en el router, con las mismas mayúsculas", // MT_WIFI_KB_SSID_HINT
        L"SENSIBILIDAD APUNTADO DIRECTO", // MT_MH_SENS
        L"APUNTADO DIRECTO: INVERTIR X", // MT_MH_INVERT_X
        L"APUNTADO DIRECTO: INVERTIR Y", // MT_MH_INVERT_Y
        L"ESTADO", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"ESCRITURAS RECHAZADAS", // MT_MH_REJECTED
        L"ÚLTIMO JUEGO", // MT_MH_LAST_GAME
        L"ÚLTIMO JUEGO: YAW / PITCH", // MT_MH_LAST_ANGLES
        L"LÍNEAS DEL ARCHIVO", // MT_MH_FILE
        L"IMPORTAR DE Usb0:\\", // MT_MH_IMPORT_USB
        L"IMPORTAR DE Hdd1:\\", // MT_MH_IMPORT_HDD
        L"NUEVAS %u  NO VÁLIDAS %u  REPETIDAS %u  SIN SITIO %u", // MT_MH_IMPORTED
        L"ARCHIVO NO ENCONTRADO", // MT_MH_NO_FILE
        L"SIN LÍNEAS DE CÁMARA", // MT_MH_NO_LINES
        L"NO SE PUDO GUARDAR", // MT_MH_SAVE_FAIL
        L"CÁMARA ACTIVA", // MT_MHR_OK
        L"SIN TÍTULO", // MT_MHR_NO_TITLE
        L"SIN LÍNEA PARA ESTE TÍTULO", // MT_MHR_NO_LINE
        L"OTRA VERSIÓN O STAMP", // MT_MHR_OTHER_BUILD
        L"EJECUTABLE ILEGIBLE", // MT_MHR_IDENTITY
        L"LÍNEA NO VÁLIDA", // MT_MHR_BAD_LINE
        L"DIRECCIÓN RECHAZADA", // MT_MHR_ADDRESS
        L"PUNTERO INESTABLE", // MT_MHR_POINTER
        L"VALOR NO PLAUSIBLE", // MT_MHR_VALUE
        L"ESCRITURA BLOQUEADA", // MT_MHR_WRITE
        L"KBM INACTIVO", // MT_MHR_KBM_OFF
        L"MODO CLOUD", // MT_MHR_CLOUD
        L"MODO SEGURO", // MT_MHR_SAFE
        L"VOLANTES / GUITARRAS / PEDALES", // MT_PERIPH_TITLE
        L"DISPOSITIVO", // MT_PERIPH_DEVICE
        L"TIPO DE DISPOSITIVO", // MT_PERIPH_TYPE
        L"MANDO", // MT_PERIPH_GAMEPAD
        L"GUITARRA", // MT_PERIPH_GUITAR
        L"BATERÍA", // MT_PERIPH_DRUMS
        L"VOLANTE", // MT_PERIPH_WHEEL
        L"PEDALES", // MT_PERIPH_PEDALS
        L"GUARDAR PARA", // MT_PERIPH_SCOPE
        L"TODOS LOS JUEGOS", // MT_PERIPH_ALL_GAMES
        L"DIRECCIÓN", // MT_PERIPH_STEER
        L"ACELERADOR", // MT_PERIPH_ACCEL
        L"FRENO", // MT_PERIPH_BRAKE
        L"EMBRAGUE", // MT_PERIPH_CLUTCH
        L"SALIDA DEL EMBRAGUE", // MT_PERIPH_CLUTCH_OUT
        L"ZONA MUERTA", // MT_PERIPH_DEADZONE
        L"SENSIBILIDAD DEL VOLANTE", // MT_PERIPH_SENS
        L"BOTÓN SUBIR MARCHA (RB)", // MT_PERIPH_GEAR_UP
        L"BOTÓN BAJAR MARCHA (LB)", // MT_PERIPH_GEAR_DOWN
        L"GUARDAR", // MT_PERIPH_SAVE
        L"BORRAR PERFIL", // MT_PERIPH_DELETE
        L"NO HAY MANDO USB / BT CONECTADO", // MT_PERIPH_NO_DEVICE
        L"CENTRA EL VOLANTE O SUELTA EL PEDAL Y PULSA A", // MT_PERIPH_REST
        L"GIRA A FONDO A LOS DOS LADOS Y PULSA A", // MT_PERIPH_MOVE_STEER
        L"PISA EL PEDAL A FONDO Y PULSA A", // MT_PERIPH_MOVE_PEDAL
        L"MOVIMIENTO INSUFICIENTE", // MT_PERIPH_NO_MOVE
        L"PERFIL BORRADO", // MT_PERIPH_DELETED
        L"SIN GUARDAR", // MT_PERIPH_UNSAVED
        L"Detectado", // MT_WLS_DETECTED
        L"Firmware faltante", // MT_WLS_FW_MISSING
        L"Error FW", // MT_WLS_FW_ERROR
        L"Listo", // MT_READY_WORD
        L"No conectado", // MT_NOT_CONNECTED
        L"No disponible (kernel != 17559)", // MT_ENET_UNSUPPORTED
        L"Conflicto de hook", // MT_ENET_HOOK
        L"Esperando adaptador", // MT_ENET_WAITING
        L"Inicializando", // MT_ENET_INIT
        L"Enlace caído (sin cable)", // MT_ENET_LINKDOWN
        L"Conectado", // MT_ENET_CONNECTED
        L"Desactivado", // MT_ENET_DISABLED
        L"TEST DE VELOCIDAD", // MT_SPEEDTEST
        L"Plugin no activo; archivos locales verificados.", // MT_FW_LOCAL_ONLY
        L"El plugin detectó el firmware.", // MT_FW_PLUGIN_OK
        L"El plugin aún no detecta firmware en esa ruta.", // MT_FW_PLUGIN_NO
        L"Espera a que termine la operación actual.", // MT_WAIT_OPERATION
        L"Audio DS4/DualSense USB ON (reconecta el mando).", // MT_DS4_ON
        L"Audio DS4/DualSense USB OFF (por defecto).", // MT_DS4_OFF
        L"Reinicia la consola para aplicar USB Ethernet", // MT_RESTART_USBETH
        L"CANCELAR", // MT_CANCEL
        L"VERIFICAR PLUGIN", // MT_VERIFY_PLUGIN
        L"INSTALAR PACK", // MT_INSTALL_PACK
        L"REPETIR", // MT_RETRY
        L"INICIAR", // MT_START
        L"PRUEBA DE INTERNET", // MT_SPD_HEADER
        L"Servidor", // MT_SPD_SERVER
        L"PING (TCP)", // MT_SPD_PING
        L"DESCARGA (HTTPS)", // MT_SPD_DOWNLOAD
        L"MIDIENDO PING...", // MT_SPD_MEAS_PING
        L"MIDIENDO DESCARGA...", // MT_SPD_MEAS_DL
        L"COMPLETADO", // MT_SPD_COMPLETED
        L"CANCELADO", // MT_SPD_CANCELLED
        L"ERROR", // MT_ERROR_WORD
        L"Muestras", // MT_SPD_SAMPLES
        L"Último", // MT_SPD_LAST
        L"Descargado", // MT_SPD_DOWNLOADED
        L"Progreso", // MT_PROGRESS
        L"Promedio", // MT_SPD_AVERAGE
        L"Pulsa A para iniciar el test.", // MT_SPD_PRESS_A
        L"REINICIAR", // MT_RESTART_WORD
        L"REINICIANDO", // MT_RESTARTING
        L"EMULACIÓN POR TÍTULO", // MT_EXC_TITLE
        L"ACTUALIZAR", // MT_UPDATE_TITLE
        L"EXCLUIR / INCLUIR", // MT_EXC_TOGGLE
        L"QUITAR", // MT_REMOVE
        L"ACTUALIZAR", // MT_REFRESH
        L"COMPROBAR", // MT_CHECK
        L"VIBRACIÓN", // MT_VIBRATION
        L"GATILLOS DE IMPULSO", // MT_IMPULSE
        L"ACTUALIZAR (GITHUB)", // MT_CFG_UPDATE
        L"FIRMWARE (GITHUB)", // MT_CFG_FIRMWARE
        L"CONFIRMA [A]", // MT_CONFIRM_A
        L"[TODO + BT]", // MT_ALL_BT
        L"MODO GUITARRA: ON", // MT_GUITAR_ON
        L"MODO GUITARRA: OFF", // MT_GUITAR_OFF
        L"PERFIL GUARDADO", // MT_PROFILE_SAVED
        L"PERFIL CARGADO", // MT_PROFILE_LOADED
        L"PERFIL BORRADO", // MT_PROFILE_DELETED
        L"SIN PERFIL", // MT_NO_PROFILE
        L"MONITOR DE MIC ON", // MT_MIC_MONITOR_ON
        L"MONITOR DE MIC OFF", // MT_MIC_MONITOR_OFF
        L"PANEL DE GUÍA ON", // MT_GUIDE_ON
        L"PANEL DE GUÍA OFF", // MT_GUIDE_OFF
        L"PLUGIN CARGADO, IPC SIN RESPUESTA", // MT_PS_NO_IPC
        L"Actualiza Manager y plugin y reinicia.", // MT_PS_NO_IPC_HINT
        L"NO LISTADO EN EL INI", // MT_PS_NOT_LISTED
        L"Pulsa X para reparar.", // MT_PS_NOT_LISTED_HINT
        L"LOS 5 SLOTS OCUPADOS", // MT_PS_SLOTS_BUSY
        L"Libera un slot en el ini y repara.", // MT_PS_SLOTS_BUSY_HINT
        L"LISTADO, PERO FALTA EL .XEX", // MT_PS_XEX_MISSING
        L"LISTADO Y NO CARGADO", // MT_PS_NOT_LOADED
        L"Reinicia. Si sigue: revisa DashLaunch o variante.", // MT_PS_NOT_LOADED_DL
        L"Ejecuta XeUnShackle otra vez y abre el Manager.", // MT_PS_NOT_LOADED_XE
        L"Ejecuta Peer Pressure + pploader otra vez.", // MT_PS_NOT_LOADED_PP
        L"REPARAR", // MT_REPAIR
        L"REPARAR PLUGIN", // MT_CFG_REPAIR
        L"Preparando la instalación...", // MT_IMSG_START
        L"Obteniendo y comprobando el plugin...", // MT_IMSG_PLUGIN
        L"Guardando Manager y ajustes...", // MT_IMSG_FINAL
        L"Unidad no disponible o sin escritura. No se cambió nada.", // MT_IERR_STORAGE
        L"No se puede leer el ini con seguridad. No se cambió nada.", // MT_IERR_INI_READ
        L"Ese slot lo usa otro plugin. Elige otro.", // MT_IERR_SLOT_FOREIGN
        L"Los 5 slots tienen otros plugins. Libera uno y repite.", // MT_IERR_SLOTS_FULL
        L"No se encuentra el archivo del plugin. Nada cambiado.", // MT_IERR_SOURCE
        L"El archivo del plugin está dañado. Nada cambiado.", // MT_IERR_DAMAGED
        L"El archivo es de otra variante. Nada cambiado.", // MT_IERR_VARIANT
        L"No se pudo copiar el plugin (¿disco lleno?). Sigue el anterior.", // MT_IERR_XEX_WRITE
        L"Plugin copiado, pero el ini no cambió. Repite.", // MT_IERR_INI_WRITE
        L"No se pudo restaurar: usa el archivo .bak de al lado.", // MT_IERR_RESTORE
        L"Error del instalador. Revisa el log del Manager.", // MT_IERR_OTHER
        L"Listo. Pulsa A para reiniciar la consola.", // MT_IDONE
        L"Listo, pero a este paquete le faltan archivos. Usa Actualizar para completarlo.", // MT_IDONE_MISSING
        L"INFORME DE PROBLEMA (QR)", // MT_REPORT_TITLE
        L"No se envía nada. Escanea el código o copia report.txt.", // MT_REPORT_HINT
        L"Guardado: Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"No se pudo guardar report.txt", // MT_REPORT_SAVE_FAIL
        L"Texto demasiado largo para QR. Usa report.txt.", // MT_REPORT_NO_QR
        L"BUSCAR ACTUALIZACIONES AL ABRIR", // MT_CFG_UPDATE_CHECK
        L"AJUSTES TÉCNICOS", // MT_CFG_ADV_HDR
        L"Cambia solo si te lo piden. El valor por defecto es seguro.", // MT_ADV_WARN
        L"MANTENER ENLACE BLE", // MT_ADV_BLE_KEEPALIVE
        L"WORKER BT POR EVENTO", // MT_ADV_BT_WORKER
        L"INICIO MÍNIMO SWITCH PRO", // MT_ADV_SWITCH_INIT
        L"DIAGNÓSTICO DETALLADO", // MT_ADV_DIAG
        L"SALIDA SEGURA DE CLOUD (PAUSAR GANCHOS)", // MT_ADV_CLOUD_EXIT
        L"No se pudo cambiar el ajuste.", // MT_FLAG_FAIL
        L"BT/HID/Audio siguen activos; solo se desactiva USB Ethernet (%s).", // MT_ENET_D_CONFLICT
        L"Requiere kernel 17559 y firmas válidas; no se parcheó nada.", // MT_ENET_D_UNSUPPORTED
        L"Conecta un adaptador ASIX/RTL8153 compatible por USB.", // MT_ENET_D_WAITING
        L"Inicializando el adaptador Ethernet USB...", // MT_ENET_D_INIT
        L"Adaptador listo; conecta el cable Ethernet.", // MT_ENET_D_LINKDOWN
        L"Reinicia la consola para aplicar el cambio.", // MT_ENET_D_RESTART
        L"Activa USB ETHERNET (17559) en Configuración y reinicia.", // MT_ENET_D_ENABLE
        L"No se pudo iniciar la descarga de firmware.", // MT_FW_START_FAIL
        L"DESCONOCIDA", // MT_UPD_UNKNOWN
        L"Listo para comprobar actualizaciones.", // MT_UPD_READY
        L"FIRMWARE: GitHub Releases (canónico)", // MT_FWS_SOURCE
        L"ARCHIVOS", // MT_FWS_FILES
        L"FALTA", // MT_FWS_MISSING
        L"RUTA EXACTA", // MT_FWS_PATH
        L"PLUGIN: NO ACTIVO (reinicia para que cargue el firmware)", // MT_FWS_NOT_ACTIVE
        L"PLUGIN: DETECTADO", // MT_FWS_DETECTED
        L"PLUGIN: SIN ADAPTADOR BT (instala el pack y conecta el dongle)", // MT_FWS_NO_ADAPTER
        L"PLUGIN: NO DETECTADO (revisa ruta/unidad)", // MT_FWS_NOT_DETECTED
        L"PLUGIN: pulsa [X] para verificar la detección.", // MT_FWS_PRESS_X
        L"Pulsa [A] para instalar el pack o [X] para verificar.", // MT_FWS_PRESS_A
        L"Solo firmware redistribuible (Realtek/Broadcom/Intel/MTK). El Xbox Wireless Adapter se instala desde el instalador de PC.", // MT_FWS_REDIST
        L"RATÓN %s", // MT_KBM_MOUSE_AXIS
        L"SUAVIZADO", // MT_KBM_SMOOTHING
        L"PERFIL TITLEID", // MT_KBM_PROFILE_ID
        L"NUEVO", // MT_KBM_NEW
        L"GUARDAR / DUPLICAR", // MT_KBM_SAVE_PROFILE
        L"CARGAR PERFIL", // MT_KBM_LOAD_PROFILE
        L"BORRAR PERFIL", // MT_KBM_DELETE_PROFILE
        L"MODO GUITARRA", // MT_GUITAR_LABEL
        L"EMULACIÓN OFF", // MT_EMU_OFF
        L"GUITARRA RB4: EFECTOS", // MT_RB4_PICKUP
        L"GUITARRA RB4: TIPO", // MT_RB4_SUBTYPE
        L"GUITARRA RB4: INCLINAR ON", // MT_RB4_TILT_ON
        L"GUITARRA RB4: INCLINAR OFF", // MT_RB4_TILT_OFF
        L"Cancelado", // MT_M_CANCELLED
        L"Error desconocido", // MT_M_UNKNOWN_ERROR
        L"error de red/TLS", // MT_M_NET_ERROR
        L"%s está vacío", // MT_M_FILE_EMPTY
        L"%s está vacío o es demasiado grande", // MT_M_FILE_EMPTY_BIG
        L"%s: campo no válido: %s", // MT_M_FIELD_INVALID
        L"%s: falta el campo: %s", // MT_M_FIELD_MISSING
        L"%s: %s", // MT_M_PREFIXED
        L"Paquete de firmware no válido", // MT_M_PACK_INVALID
        L"El paquete de firmware es demasiado pequeño o demasiado grande", // MT_M_PACK_SIZE_RANGE
        L"No se pudo leer el paquete de firmware", // MT_M_PACK_READ
        L"El paquete de firmware está incompleto (%s)", // MT_M_PACK_TRUNCATED
        L"cabecera", // MT_M_PART_HEADER
        L"nombre de archivo", // MT_M_PART_NAME
        L"tamaño de archivo", // MT_M_PART_LENGTH
        L"El paquete de firmware está incompleto o tiene un archivo demasiado grande", // MT_M_PACK_TRUNC_BIG
        L"El archivo no es un paquete de firmware de AnyLink", // MT_M_PACK_MAGIC
        L"Versión de paquete no compatible: %lu", // MT_M_PACK_VERSION
        L"El paquete tiene un número de archivos no válido", // MT_M_PACK_COUNT
        L"El paquete tiene %lu archivos; firmware.txt esperaba %lu", // MT_M_PACK_COUNT_DIFF
        L"El paquete tiene un nombre de archivo no permitido", // MT_M_PACK_NAME_BAD
        L"El paquete tiene un archivo repetido", // MT_M_PACK_DUP
        L"El paquete tiene datos de más al final", // MT_M_PACK_EXTRA
        L"No se pudo abrir el paquete descargado", // MT_M_PACK_OPEN
        L"No se pudo leer el tamaño del paquete", // MT_M_PACK_SIZE_READ
        L"Tamaño de paquete no válido", // MT_M_PACK_SIZE_BAD
        L"La ruta es demasiado larga", // MT_M_PATH_LONG
        L"No se pudo leer %s del paquete", // MT_M_PACK_READ_FILE
        L"No se pudo escribir %s", // MT_M_WRITE_FILE
        L"No se pudo crear un archivo temporal", // MT_M_TEMP_CREATE
        L"No se pudo terminar de guardar el archivo descargado", // MT_M_TEMP_CLOSE
        L"Descarga de %s: %s", // MT_M_DOWNLOAD_OF
        L"SHA256 incorrecto en %s", // MT_M_SHA_BAD
        L"No se pudo preparar la carpeta %s", // MT_M_PREPARE_DIR
        L"Consultando firmware.txt en GitHub Releases...", // MT_M_FW_CHECKING
        L"Descargando %s...", // MT_M_DOWNLOADING
        L"Verificando SHA256 y extrayendo el paquete...", // MT_M_FW_VERIFYING
        L"El tamaño del paquete no coincide con firmware.txt", // MT_M_FW_SIZE_DIFF
        L"Instalando %lu archivos de firmware...", // MT_M_FW_INSTALLING
        L"Firmware actualizado (%lu archivos). Reinicia la consola para cargarlo.", // MT_M_FW_DONE
        L"Listo para descargar el paquete de firmware desde GitHub Releases.", // MT_M_FW_READY
        L"Iniciando la descarga del paquete de firmware...", // MT_M_FW_STARTING
        L"No se pudo iniciar la tarea en segundo plano", // MT_M_THREAD_FAIL
        L"La dirección no usa HTTPS", // MT_M_URL_NOT_HTTPS
        L"Nombre de servidor no válido", // MT_M_HOST_BAD
        L"Puerto no válido", // MT_M_PORT_BAD
        L"La dirección es demasiado larga", // MT_M_URL_LONG
        L"La dirección está vacía", // MT_M_URL_EMPTY
        L"El DNS no encontró %s", // MT_M_DNS_FAIL
        L"El DNS no respondió para %s", // MT_M_DNS_NO_REPLY
        L"No se pudo cargar el certificado %s", // MT_M_CERT_FAIL
        L"La descarga es demasiado grande", // MT_M_DL_TOO_BIG
        L"El archivo de versión es demasiado grande", // MT_M_LIST_TOO_BIG
        L"No se pudo escribir el archivo", // MT_M_WRITE_FAIL
        L"No se pudo preparar la conexión TLS", // MT_M_TLS_INIT
        L"%s no pudo conectar con %s", // MT_M_CONNECT_FAIL
        L"%s no pudo conectar con %s: %s", // MT_M_CONNECT_FAIL_WHY
        L"Falló la negociación TLS con %s: %s", // MT_M_TLS_HANDSHAKE
        L"La petición HTTP es demasiado larga", // MT_M_REQ_LONG
        L"TLS no pudo enviar la petición%s%s", // MT_M_TLS_SEND
        L"TLS no pudo leer la respuesta%s%s", // MT_M_TLS_READ
        L"TLS cortó la descarga%s%s", // MT_M_TLS_CUT
        L"La respuesta HTTP está incompleta", // MT_M_HTTP_INCOMPLETE
        L"Respuesta HTTP no válida", // MT_M_HTTP_BAD
        L"El servidor envió un tamaño de archivo no válido", // MT_M_HTTP_LENGTH
        L"El servidor respondió en un formato no compatible (chunked)", // MT_M_HTTP_CHUNKED
        L"El servidor redirigió sin dar una dirección", // MT_M_REDIR_NO_LOC
        L"La dirección redirigida es demasiado larga", // MT_M_REDIR_LONG
        L"Demasiadas redirecciones", // MT_M_REDIR_MANY
        L"No se pudo seguir la redirección", // MT_M_REDIR_BAD
        L"La redirección no usa HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Descarga incompleta (%lu/%lu bytes)", // MT_M_DL_INCOMPLETE
        L"Destino de descarga no válido", // MT_M_DEST_BAD
        L"El SHA256 del archivo descargado es incorrecto; no se cambió nada", // MT_M_SHA_UNTOUCHED
        L"No se pudo reemplazar %s (%s)", // MT_M_REPLACE_FAIL
        L"Consultando GitHub Releases...", // MT_M_UPD_CHECKING
        L"No se encontró el plugin. Activa AnyLink o revisa launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"El tipo de consola no está claro. Elígelo en TIPO DE CONSOLA: RGH/JTAG, XeUnshackle o Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"Ya tienes la última versión (v%s)", // MT_M_UPD_LATEST
        L"No se pudo preparar el reinicio del Manager", // MT_M_UPD_RELAUNCH_FAIL
        L"Error interno del actualizador", // MT_M_UPD_INTERNAL
        L"Iniciando la actualización...", // MT_M_UPD_STARTING
        L"No se pudo iniciar el Manager actualizado", // MT_M_UPD_LAUNCH_FAIL
        L"La actualización del Manager quedó incompleta", // MT_M_UPD_STATE_BAD
        L"Listo para medir ping y descarga HTTPS.", // MT_M_SPD_READY
        L"Midiendo latencia (ping TCP, 3 muestras)...", // MT_M_SPD_PING
        L"Midiendo velocidad de descarga (HTTPS)...", // MT_M_SPD_DOWN
        L"Falló el ping a %s: %s", // MT_M_SPD_PING_FAIL
        L"Falló %s (%d)", // MT_M_CALL_FAIL
        L"Dirección IP no válida %s", // MT_M_IP_BAD
        L"La descarga fue demasiado corta (%llu bytes)", // MT_M_SPD_SHORT
        L"No se pudo iniciar la red", // MT_M_NET_INIT
        L"Error durante la prueba (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Prueba cancelada.", // MT_M_SPD_CANCELLED
        L"La prueba falló", // MT_M_SPD_FAILED
        L"Ping: %lu ms / Descarga: %lu.%02lu Mbps", // MT_M_SPD_RESULT
        L"Iniciando la prueba de velocidad...", // MT_M_SPD_STARTING
        L"ESTÉREO", // MT_STEREO
        L"MIC", // MT_MIC_TAG
        L"PRUEBA MIC", // MT_MIC_TAG_TEST
        L"SAL. I", // MT_VU_OUT_L
        L"SAL. D", // MT_VU_OUT_R
        L"OÍR MI MICRÓFONO", // MT_MIC_MONITOR
        L"ARRIBA", // MT_DIR_UP
        L"ABAJO", // MT_DIR_DOWN
        L"IZQUIERDA", // MT_DIR_LEFT
        L"DERECHA", // MT_DIR_RIGHT
        L"CRUCETA ARRIBA", // MT_DPAD_UP
        L"CRUCETA ABAJO", // MT_DPAD_DOWN
        L"CRUCETA IZQUIERDA", // MT_DPAD_LEFT
        L"CRUCETA DERECHA", // MT_DPAD_RIGHT
        L"CRUCETA", // MT_DPAD
        L"ESPACIO", // MT_KEY_SPACE
        L"GUÍA", // MT_GUIDE_BTN
        L"STICK", // MT_STICK
        L"STICK IZQ.", // MT_STICK_L
        L"STICK DER.", // MT_STICK_R
        L"BOTONES", // MT_FACE_BUTTONS
        L"HOME / CAPTURA", // MT_HOME_CAPTURE
        L"BOTONES C", // MT_C_BUTTONS
        L"DESLIZADOR", // MT_AXIS_SLIDER
        L"DIAL", // MT_AXIS_DIAL
        L"PREAJUSTE", // MT_KBM_PRESET
        L"Disparos", // MT_PRESET_SHOOTER
        L"Clásico", // MT_PRESET_CLASSIC
        L"Personalizado", // MT_PRESET_CUSTOM
        L"Xenia Default (sin perfil)", // MT_KBM_NO_PROFILE
        L"Y invertido", // MT_KBM_Y_INVERTED
        L"Y normal", // MT_KBM_Y_NORMAL
        L"Por defecto TODOS los mandos se emulan como Xbox 360. A = excluir/incluir, X = quitar, Y = refrescar.", // MT_EXC_HINT
        L"EXCEPCIONES (emulación OFF) / TÍTULOS VISTOS", // MT_EXC_HEADER
        L"Aún no hay títulos. Inicia una app una vez con el plugin activo y pulsa Y.", // MT_EXC_EMPTY
        L"VISTO", // MT_EXC_SEEN
        L"títulos: %u", // MT_EXC_COUNT
        L"PANEL RÁPIDO DE LA GUÍA", // MT_GUIDE_PANEL
        L"SIN ADAPTADOR", // MT_BTS_NO_ADAPTER
        L"INICIANDO: adaptador conectado", // MT_BTS_ATTACHED
        L"ERROR: no se pudo recuperar el adaptador", // MT_BTS_RECOVERY_FAIL
        L"INICIANDO: recargando el adaptador", // MT_BTS_RECOVERY
        L"INICIANDO: el adaptador no responde", // MT_BTS_INIT_FAIL
        L"FALLO DEL FIRMWARE: %s", // MT_BTS_FW_FAILED
        L"FALTA FIRMWARE: %s", // MT_BTS_FW_MISSING
        L"FIRMWARE DAÑADO: %s", // MT_BTS_FW_CORRUPT
        L"INICIANDO: cargando firmware", // MT_BTS_FW_SENDING
        L"Adaptador AICSemi en modo almacenamiento (desenchúfalo y vuelve a enchufarlo)", // MT_BTS_AIC_STORAGE
        L"no se pudo abrir %s", // MT_BTR_OPEN
        L"no se pudo cargar %s", // MT_BTR_LOAD
        L"archivo dañado: %s", // MT_BTR_BAD_FILE
        L"no está en %s (%s)", // MT_BTR_NOT_FOUND
        L"firmware ya en marcha", // MT_BTR_ACTIVE
        L"sin respuesta a %s", // MT_BTR_NO_REPLY
        L"no hay firmware conocido para este chip (%s)", // MT_BTR_NO_MAP
        L"falló la recuperación; espera de 30 s", // MT_BTR_WAIT
        L"se vuelve a cargar el firmware", // MT_BTR_RELOAD
        L"3 de 3 intentos agotados; sin más reinicios USB", // MT_BTR_EXHAUSTED
        L"modo CD/almacenamiento; el cambio de modo está apagado o agotado", // MT_BTR_STORAGE
        L"tiempo de envío USB agotado (%s)", // MT_BTE_TIMEOUT
        L"falló el envío USB (%s)", // MT_BTE_SEND
        L"error USB del adaptador (%s)", // MT_BTE_ADAPTER
        L"audio detenido tras 20 errores USB (%s)", // MT_BTE_STOPPED
        L"Driver HID en conflicto: %s. Quítalo de %s y reinicia.", // MT_HID_CONFLICT
        L"XeUnshackle: UsbdSecPatch activo (compatible).", // MT_HID_XEUNSHACKLE
        L"No hay drivers HID en conflicto.", // MT_HID_NO_CONFLICT
        L"INICIANDO: firmware cargado", // MT_BTS_FW_LOADED
        L"INICIANDO: no necesita firmware", // MT_BTS_FW_NONE
        L"ERROR: el adaptador no responde (3/3)", // MT_BTS_NO_ANSWER
        L"ERROR: el adaptador no pudo iniciarse", // MT_BTS_HCI_FAIL
        L"no se pudo abrir el adaptador", // MT_BTR_NO_OPEN
        L"sin USB de alta velocidad; prueba otro puerto o sin hub", // MT_BTR_SLOW_PORT
        L"el firmware arrancó, pero no apareció el Bluetooth", // MT_BTR_NO_BT
        L"el firmware no arrancó", // MT_BTR_NO_START
        L"intentos agotados; reinicia la consola", // MT_BTR_USED_UP
        L"falta memoria", // MT_BTR_MEMORY
        L"esta versión del chip no es compatible", // MT_BTR_CHIP
        L"instala el firmware de AnyLink y reconecta", // MT_BTR_COPY
        L"PUEDE CHOCAR", // MT_INST_SLOT_WARN
        L"ANYLINK SE ADAPTA", // MT_INST_SLOT_YIELD
        L"COMPATIBLE", // MT_INST_SLOT_OK
        L"Se usa el pploader.ini del USB, que tapa al del disco duro.", // MT_INST_USB_INI
        L"Arranque seguro tras fallos", // MT_SB_LABEL
        L"AUTOMÁTICO", // MT_SB_AUTO
        L"SIEMPRE MÍNIMO", // MT_SB_ALWAYS
        L"Hacer normal el próximo arranque", // MT_SB_CLEAR
        L"El próximo arranque será normal. Reinicia la consola.", // MT_SB_CLEARED
        L"Arranques seguidos sin terminar: %u", // MT_SB_NORMAL
        L"Arranque mínimo: los anteriores se pararon en: %s", // MT_SB_FAILED
        L"Arranque mínimo porque así lo pide este ajuste.", // MT_SB_FORCED
        L"sin anotar", // MT_SBP_UNKNOWN
        L"archivos de ajustes", // MT_SBP_SETTINGS
        L"parches de kernel", // MT_SBP_KERNEL
        L"red", // MT_SBP_NETWORK
        L"auricular inalámbrico (AmpJack)", // MT_SBP_AMPJACK
        L"USB y Bluetooth", // MT_SBP_USB
        L"mando virtual", // MT_SBP_PADS
        L"panel de la Guía", // MT_SBP_GUIDE
        L"captura de audio", // MT_SBP_AUDIO
        L"voz", // MT_SBP_VOICE
        L"primeros segundos", // MT_SBP_FIRST_SECONDS
        L"El parche USB de XeUnshackle no está activo. Vuelve a ejecutar XeUnshackle.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE Y MAPEO", // MT_PADS_TITLE
        L"MAPEO EN USO", // MT_PADS_SOURCE
        L"DE ANYLINK", // MT_PADS_SRC_PARSER
        L"LISTA DE MANDOS CONOCIDOS", // MT_PADS_SRC_BASE
        L"EL TUYO", // MT_PADS_SRC_USER
        L"EL TUYO, ESTE JUEGO", // MT_PADS_SRC_GAME
        L"RESTABLECER EL MAPEO DE ESTE MANDO", // MT_PADS_RESET
        L"MAPEO RESTABLECIDO", // MT_PADS_RESET_DONE
        L"MODO WII / GAMECUBE", // MT_PADS_MODE
        L"EMULADOR", // MT_PADS_EMULATOR
        L"POSICIÓN DEL MANDO DE WII", // MT_PADS_ORIENT
        L"VERTICAL", // MT_PADS_VERTICAL
        L"HORIZONTAL", // MT_PADS_HORIZONTAL
        L"AGITAR PULSA", // MT_PADS_SHAKE
        L"FUERZA PARA AGITAR", // MT_PADS_SHAKE_LEVEL
        L"INCLINAR MUEVE EL STICK", // MT_PADS_TILT
        L"INVERTIDO", // MT_PADS_INVERTED
        L"AGITAR EN EMULADORES", // MT_PADS_EMU_SHAKE
        L"USAR LA LISTA DE MANDOS CONOCIDOS", // MT_PADS_BASE
        L"AVISO DE MANDO NUEVO", // MT_PADS_NOTICE
        L"AUTO: modo Emulador solo en los emuladores que AnyLink conoce. Los demás mandos no cambian.", // MT_PADS_HINT_MODE
        L"La Xbox 360 no lee el movimiento: AnyLink lo convierte en un botón o un stick.", // MT_PADS_HINT_MOTION
        L"ACTUALIZAR TODO", // MT_SET_ROW_ALL
        L"TIPO DE CONSOLA", // MT_SET_ROW_HACK
        L"CANAL", // MT_SET_ROW_CHANNEL
        L"DASHBOARD", // MT_SET_ROW_DASH
        L"INSTALAR UNA VERSIÓN ANTERIOR", // MT_SET_ROW_OLDER
        L"VOLVER A LA VERSIÓN ANTERIOR", // MT_SET_ROW_BACK
        L"AUTOMÁTICO", // MT_SET_AUTO
        L"OTRO", // MT_SET_OTHER
        L"ESTABLE", // MT_SET_STABLE
        L"PRUEBAS", // MT_SET_TEST
        L"CONFIRMAR", // MT_SET_ACCEPT
        L"Pulsa A otra vez para usarla igualmente.", // MT_SET_AGAIN
        L"Esta consola parece %s (%s) y elegiste %s. Con el tipo equivocado AnyLink no carga. Confirma solo si lo tienes claro.", // MT_SET_HACK_WARN
        L"Detectado: %s (%s)", // MT_SET_FOUND
        L"Las imágenes se copian cuando Aurora ya ha añadido AnyLink 360 Manager a su lista.", // MT_SET_DASH_AURORA
        L"Este dashboard no tiene una carpeta de imágenes documentada: no se escribe nada en él.", // MT_SET_DASH_NONE
        L"ANYLINK 360 ESTÁ INCOMPLETO", // MT_SET_FIX_TITLE
        L"Faltan archivos o son de otra versión. ¿Descargarlos ahora?", // MT_SET_FIX_BODY
        L"De v%s a v%s (%s), unos %s MB. Plugin, Manager, firmware y lo demás cambian a la vez, y la versión actual queda guardada.", // MT_M_SET_NEW
        L"Es MÁS ANTIGUA: de v%s a v%s (%s), unos %s MB. Puede ignorar ajustes nuevos. La versión actual queda guardada. ¿Instalarla?", // MT_M_SET_DOWN_ASK
        L"Tienes la v%s, pero faltan archivos o son de otra versión. ¿Completarla ahora (unos %s MB)?", // MT_M_SET_FIX
        L"La versión publicada (v%s) es anterior a la tuya. No se cambia nada.", // MT_M_SET_OLDER
        L"La v%s es una versión de pruebas. Elige el canal de pruebas para instalarla.", // MT_M_SET_IS_TEST
        L"La v%s no se puede instalar directamente sobre tu versión. Usa el instalador de PC.", // MT_M_SET_TOO_OLD
        L"Esa versión no lleva la lista de archivos (update_manifest.json) y no se puede instalar con seguridad. No se cambió nada.", // MT_M_SET_NO_LIST
        L"Faltan archivos de la v%s, pero esa versión no está publicada. Usa su paquete o el instalador de PC.", // MT_M_SET_NOT_PUBLISHED
        L"Los datos de la versión no cuadran (%s). No se cambió nada.", // MT_M_SET_BAD_LIST
        L"La firma de la versión no es válida. No se cambió nada.", // MT_M_SET_BAD_SIG
        L"Un archivo está dañado o incompleto: %s. No se cambió nada.", // MT_M_SET_SOURCE
        L"No se pudo escribir %s (¿disco lleno o retirado?). La versión instalada sigue igual.", // MT_M_SET_WRITE
        L"No hay espacio libre suficiente en %s. No se cambió nada.", // MT_M_SET_SPACE
        L"La instalación no terminó y se recuperó la versión anterior (%s).", // MT_M_SET_UNDONE
        L"No se pudo restaurar todo (%s). No apagues la consola: abre otra vez el Manager o usa el instalador de PC.", // MT_M_SET_BROKEN
        L"Todo está en la v%s. Reinicia la consola para cargarla.", // MT_M_SET_DONE
        L"De vuelta en la v%s. Reinicia la consola para cargarla.", // MT_M_SET_WENT_BACK
        L"De vuelta en la v%s. Tus cambios posteriores en launch.ini o pploader.ini se conservan; como mucho cambió la línea de AnyLink. Reinicia la consola.", // MT_M_SET_BACK_KEPT
        L"De vuelta en la v%s. Tu launch.ini o pploader.ini modificado no se pudo adaptar: queda al lado como .bak y vuelve el de antes. Reinicia la consola.", // MT_M_SET_BACK_SAVED
        L"Falta una unidad que usaba esa instalación (por ejemplo, el USB). Conéctala y repite. No cambió nada.", // MT_M_SET_NO_DRIVE
        L"No hay ninguna copia completa de una versión anterior.", // MT_M_SET_NO_BACK
        L"¿Volver a la v%s? Tus ajustes, mapeos y dispositivos emparejados se quedan. El Manager se vuelve a abrir y hay que reiniciar la consola.", // MT_M_SET_BACK_ASK
        L"Descargando y comprobando: %s", // MT_M_SET_DOWNLOADING
        L"Instalando la v%s. No apagues la consola.", // MT_M_SET_APPLYING
        L"El Manager se vuelve a abrir para terminar.", // MT_M_SET_RELAUNCH
        L"La instalación pendiente no se pudo terminar y se canceló. La versión instalada sigue igual.", // MT_M_SET_JOB_FAIL
        L"Elige la versión con izquierda y derecha, y pulsa A.", // MT_M_SET_PICK
        L"No hay versiones anteriores publicadas.", // MT_M_SET_NO_OLDER
        L"El plugin de este paquete es de otra versión. No se cambió nada. Copia otra vez el paquete entero.", // MT_IERR_MIXED
        L"ASISTENTE DE MAPEO", // MT_PADWIZ_TITLE
        L"TIPO", // MT_PADWIZ_KIND
        L"MANDO", // MT_PADWIZ_K_PAD
        L"GUITARRA", // MT_PADWIZ_K_GUITAR
        L"BATERÍA", // MT_PADWIZ_K_DRUMS
        L"VOLANTE", // MT_PADWIZ_K_WHEEL
        L"PALANCA ARCADE", // MT_PADWIZ_K_STICK
        L"ESTE MODELO", // MT_PADWIZ_S_MODEL
        L"ESTE MODELO, SOLO %s", // MT_PADWIZ_S_BUS
        L"SOLO ESTE MANDO", // MT_PADWIZ_S_ONE
        L"JUEGO", // MT_PADWIZ_GAME
        L"PULSAR CADA BOTÓN", // MT_PADWIZ_START
        L"EXPORTAR PARA RETROBAT", // MT_PADWIZ_EXPORT
        L"BORRAR ESTE MAPEO", // MT_PADWIZ_DELETE
        L"[A OTRA VEZ]", // MT_PADWIZ_SURE
        L"Pulsa cada botón que pide el dibujo. No se guarda nada hasta el final.", // MT_PADWIZ_HINT
        L"Este mando ya tiene un mapeo más concreto. Bórralo para guardar para más mandos.", // MT_PADWIZ_SCOPE_HINT
        L"Suelta todo y deja el mando quieto. Si no pasa nada, pulsa y suelta cualquier botón.", // MT_PADWIZ_REST
        L"PULSA Y SUELTA", // MT_PADWIZ_PRESS
        L"Mantener 1 s: saltar", // MT_PADWIZ_HELP_SKIP
        L"Mantener dos botones 1 s: volver", // MT_PADWIZ_HELP_BACK
        L"Mantener dos botones 3 s: cancelar", // MT_PADWIZ_HELP_CANCEL
        L"Con otro mando: X saltar, Y volver, B cancelar", // MT_PADWIZ_HELP_OTHER
        L"Puedes pulsar dos botones a la vez.", // MT_PADWIZ_PAIR
        L"Ya lo usa: %s", // MT_PADWIZ_USED
        L"PRUEBA EL MANDO", // MT_PADWIZ_REVIEW
        L"Mantener 1 s:  A guardar   X volver   B cancelar", // MT_PADWIZ_REVIEW_KEYS
        L"Mantener cualquier botón 1 s: guardar", // MT_PADWIZ_REVIEW_NO_A
        L"MAPEO GUARDADO", // MT_PADWIZ_SAVED
        L"NO SE PUDO GUARDAR. El mapeo anterior sigue igual.", // MT_PADWIZ_SAVE_FAIL
        L"CANCELADO. No se ha guardado nada.", // MT_PADWIZ_CANCELLED
        L"MANDO DESCONECTADO. No se ha guardado nada.", // MT_PADWIZ_LOST
        L"MAPEO BORRADO", // MT_PADWIZ_DELETED
        L"GUARDADO: %s", // MT_PADWIZ_EXPORTED
        L"RetroBat ya conoce este mando: no hace falta archivo.", // MT_PADWIZ_EXP_KNOWN
        L"Primero mapea el mando.", // MT_PADWIZ_EXP_NO_MAP
        L"GUARDADO", // MT_PADWIZ_SAVED_BADGE
        L"CRUDO", // MT_PADTEST_RAW
        L"MAPEADO", // MT_PADTEST_MAPPED
        L"Este mando ya llega en formato Xbox: no hay datos crudos que enseñar.", // MT_PADTEST_NO_RAW
        L"STICK IZQUIERDO", // MT_PAD_LS
        L"STICK DERECHO", // MT_PAD_RS
        L"ARRIBA", // MT_PAD_UP
        L"ABAJO", // MT_PAD_DOWN
        L"IZQUIERDA", // MT_PAD_LEFT
        L"DERECHA", // MT_PAD_RIGHT
        L"PULSAR", // MT_PAD_CLICK
        L"TRASTE VERDE", // MT_PAD_FRET_G
        L"TRASTE ROJO", // MT_PAD_FRET_R
        L"TRASTE AMARILLO", // MT_PAD_FRET_Y
        L"TRASTE AZUL", // MT_PAD_FRET_B
        L"TRASTE NARANJA", // MT_PAD_FRET_O
        L"PÚA ARRIBA", // MT_PAD_STRUM_UP
        L"PÚA ABAJO", // MT_PAD_STRUM_DOWN
        L"PALANCA DE TRÉMOLO", // MT_PAD_WHAMMY
        L"INCLINAR ARRIBA", // MT_PAD_TILT
        L"PARCHE ROJO", // MT_PAD_DRUM_R
        L"PARCHE AMARILLO", // MT_PAD_DRUM_Y
        L"PARCHE AZUL", // MT_PAD_DRUM_B
        L"PARCHE VERDE", // MT_PAD_DRUM_G
        L"PLATILLO AMARILLO", // MT_PAD_CYM_Y
        L"PLATILLO AZUL", // MT_PAD_CYM_B
        L"PLATILLO VERDE", // MT_PAD_CYM_G
        L"PEDAL DE BOMBO", // MT_PAD_KICK
        L"GIRAR A LA IZQUIERDA", // MT_PAD_STEER_L
        L"GIRAR A LA DERECHA", // MT_PAD_STEER_R
        L"ACELERADOR", // MT_PAD_GAS
        L"FRENO", // MT_PAD_BRAKE
        L"EMBRAGUE", // MT_PAD_CLUTCH
        L"TECLADO EN PANTALLA", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"CONSOLA", // MT_OSK_SYSTEM
        L"MAYÚS", // MT_OSK_SHIFT
        L"ESPACIO", // MT_OSK_SPACE
        L"BORRAR", // MT_OSK_DELETE
        L"VER", // MT_OSK_SHOW
        L"OCULTAR", // MT_OSK_HIDE
        L"ACEPTAR", // MT_OSK_OK
        L"CANCELAR", // MT_OSK_CANCEL
        L"TECLADO DE CONSOLA", // MT_OSK_USE_CONSOLE
        L"A: ESCRIBIR   X: BORRAR   Y: ESPACIO   LB/RB: PÁGINA", // MT_OSK_HELP1
        L"LT/RT: CURSOR   L3: MAYÚS   R3: IDIOMA   START: ACEPTAR   B: CANCELAR", // MT_OSK_HELP2
        L"MANTÉN A EN UNA LETRA PARA LOS ACENTOS", // MT_OSK_HOLD
        L"NO CABE NADA MÁS", // MT_OSK_FULL
        L"AQUÍ SOLO LETRAS SIN ACENTO NI Ñ, NÚMEROS Y SÍMBOLOS", // MT_OSK_BASIC
        L"MÍNIMO DE CARACTERES: %d", // MT_OSK_SHORT
        L"MANDO DESCONECTADO: TECLADO CERRADO", // MT_OSK_LOST
        L"SE ABRIÓ LA GUÍA: TECLADO CERRADO", // MT_OSK_GUIDE
        L"FALLÓ EL TECLADO: SE USA EL DE LA CONSOLA", // MT_OSK_FAIL
        L"PERFILES POR JUEGO", // MT_PROF_TITLE
        L"USAR PERFILES", // MT_PROF_ENABLE
        L"AVISO AL CAMBIAR", // MT_PROF_NOTICE
        L"PERFIL NUEVO", // MT_PROF_NEW
        L"ESCRIBIR EL TITLE ID", // MT_PROF_TYPE_ID
        L"Los 8 caracteres del title ID: 0-9 y A-F.", // MT_PROF_ID_HINT
        L"NOMBRE", // MT_PROF_NAME
        L"El nombre del juego, para reconocerlo en la lista.", // MT_PROF_NAME_HINT
        L"COPIAR", // MT_PROF_COPY
        L"[Y OTRA VEZ]", // MT_PROF_SURE_Y
        L"YA TIENE", // MT_PROF_HAS
        L"DAÑADO", // MT_PROF_BAD
        L"Archivo dañado: el juego usa los ajustes globales. Bórralo y créalo de nuevo.", // MT_PROF_DAMAGED
        L"EL PERFIL ESTÁ LLENO. No se ha cambiado nada.", // MT_PROF_FULL
        L"Aún no cambia nada.", // MT_PROF_NOTHING
        L"Líneas ignoradas: %u", // MT_PROF_IGNORED
        L"Un perfil guarda solo lo que cambia en un juego. Lo demás sigue como en los ajustes globales.", // MT_PROF_LIST_HINT
        L"Se aplica al abrir el juego y se quita al salir de él.", // MT_PROF_PRIORITY
        L"Elige el juego del perfil nuevo. Si ya tiene uno, se abre.", // MT_PROF_PICK
        L"Elige el juego que recibe la copia. Si ya tiene un perfil, se sustituye.", // MT_PROF_PICK_COPY
        L"El último juego abierto está arriba. Si falta el tuyo, ábrelo una vez o escribe su ID.", // MT_PROF_PICK_HINT
        L"SE APLICA A", // MT_PROF_SECTION
        L"TODOS LOS MANDOS", // MT_PROF_ALL_PADS
        L"GLOBAL", // MT_PROF_GLOBAL
        L"BOTÓN %s", // MT_PROF_BUTTON
        L"CURVA", // MT_PROF_CURVE
        L"LINEAL", // MT_PROF_LINEAR
        L"SUAVE", // MT_PROF_SOFT
        L"RÁPIDA", // MT_PROF_FAST
        L"INVERTIR %s", // MT_PROF_INVERT
        L"EMPIEZA EN", // MT_PROF_TRIG_START
        L"A FONDO EN", // MT_PROF_FULL_PRESS
        L"CURVA DEL RATÓN", // MT_PROF_MOUSE_CURVE
        L"TECLA PARA %s", // MT_PROF_KEY
        L"TECLA 2 PARA %s", // MT_PROF_KEY2
        L"BOTÓN DEL RATÓN PARA %s", // MT_PROF_MOUSE
        L"PROBAR", // MT_PROF_TEST
        L"PRUEBA: pulsa lo que quieras y mira lo que recibe el juego. Mantén B un segundo para acabar.", // MT_PROF_TEST_HINT
        L"Izquierda y derecha cambian el valor. X vuelve al global. Se guarda solo.", // MT_PROF_EDIT_HINT
        L"El teclado y el ratón no tienen vista previa: pruébalos en el juego. El mapeo debe estar activado en TECLADO Y RATÓN.", // MT_PROF_KBM_NOTE
        L"EMPAREJAR MANDO BLUETOOTH", // MT_HUB_WIZ_BT
        L"CONECTAR A WI-FI", // MT_HUB_WIZ_WIFI
        L"PASO %d DE %d: %s", // MT_WZ_STEP
        L"ADAPTADOR", // MT_WZ_S_ADAPTER
        L"TIPO DE MANDO", // MT_WZ_S_TYPE
        L"MODO DE EMPAREJAR", // MT_WZ_S_HOWTO
        L"BÚSQUEDA", // MT_WZ_S_SEARCH
        L"ELEGIR Y CONECTAR", // MT_WZ_S_PICK
        L"PRUEBA", // MT_WZ_S_TEST
        L"TERMINADO", // MT_WZ_S_DONE
        L"SI ALGO FALLA", // MT_WZ_S_HELP
        L"RED", // MT_WZ_S_NETWORK
        L"CONEXIÓN", // MT_WZ_S_CONNECT
        L"CONTINUAR", // MT_WZ_CONTINUE
        L"REINTENTAR", // MT_WZ_RETRY
        L"TERMINAR", // MT_WZ_FINISH
        L"El plugin de AnyLink no está activo. Abre Configuración y elige Instalar o reparar.", // MT_WZ_NO_PLUGIN
        L"No se encuentra ningún adaptador Bluetooth. Conecta uno USB a la consola y espera unos segundos.", // MT_WZ_BT_NONE
        L"Al adaptador le falta un archivo de firmware: %s. Instálalo en Configuración > Firmware o cópialo en Apps\\AnyLink 360\\firmware. Después desenchufa el adaptador y vuelve a enchufarlo.", // MT_WZ_BT_FW
        L"El firmware del AIC8800 falta o está dañado (%s). Copia la carpeta firmware\\aic8800 del paquete de AnyLink en Apps\\AnyLink 360\\firmware y vuelve a enchufar el adaptador.", // MT_WZ_BT_FW_AIC
        L"El firmware no se cargó (%s). Desenchufa el adaptador, vuelve a enchufarlo y mira el registro en Diagnóstico.", // MT_WZ_BT_FW_FAIL
        L"El adaptador está cargando. Espera unos segundos. Si no cambia, desenchúfalo y vuelve a enchufarlo.", // MT_WZ_BT_LOADING
        L"El adaptador está ocupado con el audio Bluetooth y no puede buscar. Pulsa X para desconectar el audio. Tus mandos siguen conectados.", // MT_WZ_BT_AUDIO
        L"El adaptador está ocupado buscando. Espera a que termine.", // MT_WZ_BT_BUSY
        L"El adaptador está listo.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"OTRO MANDO BLUETOOTH", // MT_WZ_T_OTHER
        L"SOLO CABLE O RECEPTOR", // MT_WZ_T_CABLE
        L"Desenchufa el cable. Si está encendido, mantén PS hasta que se apague. Después mantén SHARE y PS a la vez hasta que la barra de luz parpadee rápido.", // MT_WZ_HOW_DS4
        L"Desenchufa el cable y apágalo. Mantén CREAR (arriba a la izquierda del panel táctil) y PS a la vez hasta que la barra de luz parpadee.", // MT_WZ_HOW_DS5
        L"Desenchufa el cable. Mantén el botón pequeño SYNC del borde superior, junto al puerto USB, hasta que las luces de abajo empiecen a moverse. No sale en el dibujo.", // MT_WZ_HOW_SWITCH
        L"Separa el Joy-Con de la consola. Mantén el botón pequeño SYNC del riel hasta que las luces empiecen a moverse. Empareja los Joy-Con de uno en uno. No sale en el dibujo.", // MT_WZ_HOW_JOYCON
        L"Pulsa el botón rojo SYNC: en el Wii Remote está bajo la tapa de las pilas; en el Wii U Pro, detrás. Usa SYNC y no 1 + 2: AnyLink empareja con SYNC. Las luces parpadean mientras se puede encontrar.", // MT_WZ_HOW_WII
        L"Solo valen los modelos con Bluetooth. Enciéndelo con el botón Xbox y mantén el botón pequeño de emparejar del borde superior hasta que el botón Xbox parpadee rápido. Se conecta solo.", // MT_WZ_HOW_XBOX
        L"Primero conéctalo a la consola con su cable USB y espera unos segundos: AnyLink le graba la dirección del adaptador. Después quita el cable y pulsa PS. Se conecta solo.", // MT_WZ_HOW_DS3
        L"El modo depende del modelo: consulta su manual. En muchos: enciéndelo con START + B (Android) o START + Y (Switch) y mantén el botón de emparejar 3 segundos hasta que las luces corran.", // MT_WZ_HOW_8BITDO
        L"Consulta el manual del mando para ponerlo en modo de emparejamiento (visible) y después continúa.", // MT_WZ_HOW_OTHER
        L"Estos no se emparejan aquí: mandos de Xbox 360 (inalámbrico de la consola o cable); Xbox One sin Bluetooth (cable USB o Xbox Wireless Adapter); mandos de 2,4 GHz, también 8BitDo 2.4G (su receptor USB); GameCube (adaptador USB).", // MT_WZ_HOW_CABLE
        L"Buscando. Mantén el mando en modo de emparejar.", // MT_WZ_BT_SEARCHING
        L"Esperando a que el mando se conecte. Después pulsa cualquiera de sus botones.", // MT_WZ_BT_WAITING
        L"Conectando con %s. Mantén el mando cerca.", // MT_WZ_BT_CONNECTING
        L"Pulsa todos los botones y mueve los sticks. Mantén B 1 segundo para terminar.", // MT_WZ_BT_TEST
        L"Elige tu mando y pulsa A.", // MT_WZ_BT_PICK
        L"EMPAREJADO", // MT_WZ_BT_PAIRED
        L"Elige el emparejamiento que quieres borrar. No se borra nada hasta que confirmes.", // MT_WZ_BT_PICK_OLD
        L"No hay emparejamientos guardados.", // MT_WZ_BT_NO_SAVED
        L"¿Borrar el emparejamiento de %s? Tendrás que emparejarlo otra vez.", // MT_WZ_BT_CONFIRM
        L"SÍ, BORRAR", // MT_WZ_BT_DELETE
        L"Mando emparejado y guardado. La próxima vez solo enciéndelo.", // MT_WZ_BT_SAVED
        L"El mando está conectado. Si al encenderlo otro día no se reconecta, repite el asistente.", // MT_WZ_BT_LINKED
        L"OTRO MANDO", // MT_WZ_BT_AGAIN
        L"No se ha encontrado ningún mando.", // MT_WZ_BT_FAIL_NONE
        L"El mando no llegó a conectarse.", // MT_WZ_BT_FAIL_CONNECT
        L"El mando se desconectó durante la prueba.", // MT_WZ_BT_FAIL_LOST
        L"- Acércalo al adaptador y aleja o apaga otros mandos.", // MT_WZ_BT_TIP_NEAR
        L"- Reinicia el mando (consulta su manual) y vuelve a ponerlo a emparejar.", // MT_WZ_BT_TIP_RESET
        L"- Si ya estuvo emparejado, borra el emparejamiento viejo con Y.", // MT_WZ_BT_TIP_OLD
        L"BORRAR VIEJOS", // MT_WZ_BT_OLD
        L"El Wi-Fi está apagado. Al activarlo, AnyLink usa un adaptador Wi-Fi USB compatible como red de la consola. Hace efecto al reiniciar la consola y se puede volver a apagar en la pantalla Wi-Fi.", // MT_WZ_W_OFF
        L"ACTIVAR WI-FI", // MT_WZ_W_ENABLE
        L"El Wi-Fi está activado. Reinicia la consola y vuelve a abrir este asistente.", // MT_WZ_W_RESTART
        L"No hay ningún adaptador Wi-Fi USB compatible. AnyLink no maneja el Wi-Fi interno de la consola: ese se configura en los ajustes de la Xbox 360.", // MT_WZ_W_NO_ADAPTER
        L"Ningún driver funcionó con este adaptador. Vuelve a enchufarlo o reinicia la consola. También puedes elegir el driver en la pantalla Wi-Fi (Y).", // MT_WZ_W_NO_DRIVER
        L"Falta el firmware del adaptador o está dañado. Instálalo en Configuración > Firmware y vuelve a enchufar el adaptador.", // MT_WZ_W_FW
        L"El adaptador no responde. Desenchúfalo y vuelve a enchufarlo.", // MT_WZ_W_ERROR
        L"A la consola le falta memoria. AnyLink lo reintenta solo; cerrar el juego ayuda.", // MT_WZ_W_MEMORY
        L"El adaptador está cargando. Espera unos segundos.", // MT_WZ_W_STARTING
        L"Adaptador %04X:%04X listo, driver %s, firmware cargado.", // MT_WZ_W_READY
        L"Con un cable de red conectado, la consola sigue usando el cable. El Wi-Fi se usa cuando no hay cable.", // MT_WZ_W_PREFER_CABLE
        L"El Wi-Fi tiene prioridad sobre el cable de red (net_prefer=wifi en config.ini).", // MT_WZ_W_PREFER_WIFI
        L"PANTALLA WI-FI", // MT_WZ_W_SCREEN
        L"Elige tu red y pulsa A.", // MT_WZ_W_PICK
        L"Red: %s", // MT_WZ_W_JOINING
        L"Conectado a la red. Probando dirección (DHCP), nombres (DNS) e internet.", // MT_WZ_W_TESTING
        L"Conectado y con internet. La red ha quedado guardada.", // MT_WZ_W_OK
        L"Conectado a la red, pero la consola está usando el cable y no se probó internet por Wi-Fi. Quita el cable y pulsa X para probarlo.", // MT_WZ_W_CABLE
        L"Hay dirección, pero el servidor de nombres (DNS) no responde. Comprueba que el router tiene internet y el DNS configurado en la consola.", // MT_WZ_W_DNS
        L"El DNS responde, pero el servidor de prueba no. Puede que internet funcione: ese servidor puede estar caído o bloqueado en tu red.", // MT_WZ_W_NOREPLY
        L"La red contestó con otra página. Puede que pida iniciar sesión desde un navegador, algo que la consola no puede hacer.", // MT_WZ_W_PORTAL
        L"La contraseña parece incorrecta. Pulsa A para escribirla otra vez.", // MT_WZ_W_KEY
        L"La señal es demasiado débil o la red dejó de responder. Acerca el adaptador o el router.", // MT_WZ_W_SIGNAL
        L"El router rechazó la conexión (código %u). Revisa sus filtros y el límite de dispositivos.", // MT_WZ_W_REJECTED
        L"Conectado a la red, pero el router no dio dirección (DHCP). Reinicia el router o revisa su límite de dispositivos.", // MT_WZ_W_DHCP
        L"El adaptador dejó de funcionar o se desenchufó.", // MT_WZ_W_LOST
        L"La red no terminó de conectar a tiempo. Vuelve a intentarlo más cerca del router.", // MT_WZ_W_TIMEOUT
        L"GUARDAR RED", // MT_WZ_W_KEEP
        L"DESCARTAR", // MT_WZ_W_DISCARD
        L"RESPALDO Y RESTAURACIÓN", // MT_BK_TITLE
        L"Guarda tus ajustes de AnyLink en un archivo y recupéralos después, en esta consola o en otra.", // MT_BK_INTRO
        L"CREAR UN RESPALDO", // MT_BK_NEW
        L"RESTAURAR UN RESPALDO", // MT_BK_RESTORE
        L"Hay una restauración esperando. Se aplica al reiniciar la consola. Lo que cambies antes se puede perder.", // MT_BK_PENDING
        L"QUITAR LA RESTAURACIÓN EN ESPERA", // MT_BK_DROP
        L"Guardar en", // MT_BK_WHERE
        L"Contraseñas y emparejamientos", // MT_BK_SECRETS
        L"NO se guardan las contraseñas Wi-Fi ni los emparejamientos de los mandos. Los nombres de tus redes y mandos sí.", // MT_BK_NO_SECRETS
        L"Las contraseñas y los emparejamientos se guardan cifrados con una frase que eliges tú. Si la olvidas, nadie puede recuperarlos.", // MT_BK_WITH_SECRETS
        L"CREAR", // MT_BK_CREATE
        L"FRASE DEL RESPALDO", // MT_BK_PHRASE
        L"ESCRIBE LA FRASE OTRA VEZ", // MT_BK_PHRASE_AGAIN
        L"Al menos 8 caracteres. Mejor varias palabras sin relación que una contraseña corta.", // MT_BK_PHRASE_HINT
        L"La frase necesita al menos 8 caracteres.", // MT_BK_PHRASE_SHORT
        L"Las dos frases no son iguales. No se ha guardado nada.", // MT_BK_PHRASE_DIFF
        L"Trabajando. No quites la unidad.", // MT_BK_WORKING
        L"Respaldo guardado en:", // MT_BK_DONE
        L"No lleva contraseñas ni emparejamientos.", // MT_BK_DONE_PLAIN
        L"Las contraseñas y los emparejamientos van cifrados. Guarda la frase: AnyLink no la conserva.", // MT_BK_DONE_SEALED
        L"Líneas que AnyLink no reconoce y se han dejado fuera, por si son privadas: %u", // MT_BK_OMITTED
        L"Líneas que AnyLink no reconoce, guardadas solo en la parte cifrada cuando es posible: %u", // MT_BK_OMITTED_SEALED
        L"No hay respaldos. AnyLink los busca en %s de cada unidad.", // MT_BK_EMPTY
        L"Elige un respaldo. Los marcados (auto) se hicieron antes de una restauración.", // MT_BK_PICK
        L"auto", // MT_BK_AUTO
        L"No lleva contraseñas ni emparejamientos. Los que tengas ahora se quedan.", // MT_BK_HAS_PLAIN
        L"Lleva contraseñas y emparejamientos cifrados. Sin la frase puedes restaurar lo demás.", // MT_BK_HAS_SEALED
        L"Dispositivos emparejados: %s", // MT_BK_PADS
        L"Ajustes", // MT_BK_I_SETTINGS
        L"Redes Wi-Fi", // MT_BK_I_WIFI
        L"Perfiles por juego", // MT_BK_I_PROFILES
        L"Mapeos de mandos", // MT_BK_I_MAPPINGS
        L"Emparejamientos Bluetooth", // MT_BK_I_PAIRING
        L"ESCRIBIR LA FRASE", // MT_BK_ENTER_PHRASE
        L"RESTAURAR LO ACTIVADO", // MT_BK_APPLY
        L"Activa al menos una parte.", // MT_BK_NONE_MARKED
        L"Lo hizo un AnyLink más nuevo. Puede que algún ajuste no sirva aquí.", // MT_BK_W_NEWER
        L"Trae cosas que esta versión no conoce. Los ajustes desconocidos se conservan tal cual; los archivos desconocidos se saltan.", // MT_BK_W_UNKNOWN
        L"El tipo de consola o el dashboard son otros. Se quedan los de esta consola.", // MT_BK_W_CONSOLE
        L"Los emparejamientos son de otro adaptador Bluetooth. Habrá que volver a emparejar esos mandos.", // MT_BK_W_ADAPTER
        L"Redes que volverán a pedir la contraseña: %u", // MT_BK_W_NO_KEY
        L"No cabe todo. Lo que ya tienes se queda y algo del respaldo se deja fuera.", // MT_BK_W_FULL
        L"Antes se copian tus ajustes de ahora en otro archivo de la unidad de AnyLink. La restauración se aplica al reiniciar la consola: hasta entonces no cambia nada, y lo que cambies ahora se puede perder.", // MT_BK_CONFIRM
        L"Esa copia no lleva contraseñas ni emparejamientos. Esta restauración no los borra.", // MT_BK_CONFIRM_PLAIN
        L"En esa copia, las contraseñas y los emparejamientos van cifrados con la misma frase.", // MT_BK_CONFIRM_SEALED
        L"RESTAURAR", // MT_BK_PREPARE
        L"Listo. Reinicia la consola para aplicarlo. Si después algo no va bien, restaura el respaldo marcado (auto).", // MT_BK_READY
        L"MÁS TARDE", // MT_BK_LATER
        L"QUITAR", // MT_BK_REMOVE
        L"Cancelado. No se ha cambiado nada.", // MT_BK_E_CANCEL
        L"Ya está todo igual. No hay nada que restaurar.", // MT_BK_E_NOTHING
        L"No se han podido leer los ajustes actuales de AnyLink. No se ha cambiado nada.", // MT_BK_E_READ
        L"La unidad no está o no deja escribir. Revísala y vuelve a probar.", // MT_BK_E_DRIVE
        L"No hay sitio libre en la unidad. No se ha cambiado nada.", // MT_BK_E_SPACE
        L"No se ha podido escribir. La unidad puede estar llena, protegida o quitada. Tus ajustes no han cambiado.", // MT_BK_E_WRITE
        L"La consola no ha dado números al azar, así que no se ha cifrado ni guardado nada.", // MT_BK_E_RANDOM
        L"Es demasiado grande para un respaldo.", // MT_BK_E_BIG
        L"La frase no es correcta o la parte cifrada está alterada. No se ha restaurado nada cifrado.", // MT_BK_E_PHRASE
        L"Este respaldo está dañado. No se ha cambiado nada.", // MT_BK_E_DAMAGED
        L"Este respaldo necesita un AnyLink más nuevo. Actualiza y vuelve a probar.", // MT_BK_E_NEWER
        L"Este archivo no es un respaldo de AnyLink.", // MT_BK_E_OTHER
        L"AnyLink se está instalando o actualizando. Termina eso antes y vuelve a probar.", // MT_BK_E_BUSY
        L"Internet del móvil por USB", // MT_TETHER
        L"Usa los datos o el Wi-Fi de un móvil Android. Activa el anclaje USB en el móvil con la consola ya encendida. Experimental.", // MT_TETHER_HINT
        L"Reinicia la consola para aplicarlo. No funciona en modo seguro ni en modo Cloud.", // MT_TETHER_RESTART
        L"Sin móvil. Enchúfalo y activa el anclaje USB.", // MT_TETHER_NONE
        L"Móvil encontrado, iniciando...", // MT_TETHER_STARTING
        L"Conectado por el móvil.", // MT_TETHER_CONNECTED
        L"El móvil contesta, pero dice que no tiene conexión.", // MT_TETHER_NO_DATA
        L"El Wi-Fi está en uso y va primero.", // MT_TETHER_WAIT_WIFI
        L"El móvil no arrancó. Apaga y enciende el anclaje USB.", // MT_TETHER_ERROR
        L"Falta memoria. Se reintenta solo.", // MT_TETHER_LOW_MEMORY
        L"No disponible en esta consola o en este arranque.", // MT_TETHER_UNAVAILABLE
        L"DISPOSITIVO NUEVO, SIN TABLA", // MT_NEWDEV
        L"Este arranque: normal.", // MT_CG_NOW_NORMAL
        L"Este arranque: modo Cloud", // MT_CG_NOW_CLOUD
        L"Modo Cloud", // MT_CG_MODE
        L"UNA VEZ", // MT_CG_ONCE
        L"SIEMPRE", // MT_CG_ALWAYS
        L"Funciona todo AnyLink, pero los juegos de GodStix y NexusPlay pueden no abrir o congelar la consola.", // MT_CG_H_OFF
        L"El próximo arranque es para jugar en la nube. El siguiente vuelve a ser normal sin tocar nada.", // MT_CG_H_ONCE
        L"Todos los arranques son para jugar en la nube hasta que lo cambies aquí.", // MT_CG_H_ALWAYS
        L"En modo Cloud no hay sonido del juego por auriculares Bluetooth o USB, ni AmpJack, ni Wi-Fi USB, ni panel de la Guía, y los mandos que no son de Xbox no llegan al juego.", // MT_CG_LOSES
        L"Los cambios cuentan desde el próximo arranque. Al terminar un juego de la nube no vuelvas al dashboard: apaga del todo la consola. Salir del juego puede acabar en luz roja.", // MT_CG_AFTER
        L"Prueba: iniciar también", // MT_CG_TEST
        L"NADA", // MT_CG_T_NONE
        L"PARCHES USB", // MT_CG_T_KERNEL
        L"MANDOS", // MT_CG_T_PADS
        L"PANEL GUÍA", // MT_CG_T_GUIDE
        L"Para jugar, déjalo en NADA. Sirve para saber qué parte de AnyLink estorba: el modo Cloud arranca con esta parte de más. Si el juego no abre o la consola se congela, apágala y apunta cuál era.", // MT_CG_TEST_HELP
        L"CONECTANDO", // MT_BT_ST_CONNECTING
        L"DESCONECTANDO", // MT_BT_ST_CLOSING
        L"FALLÓ", // MT_BT_ST_FAILED
        L"Pulsa el botón del mando", // MT_BT_PRESS_PAD
        L"FORMA DE LA PANTALLA", // MT_CFG_SCREEN_SHAPE
        L"TAMAÑO DEL TEXTO", // MT_CFG_TEXT_SIZE
        L"NORMAL", // MT_TEXT_NORMAL
        L"GRANDE", // MT_TEXT_LARGE
        L"¿Se ve bien? Sin confirmar, en %u s vuelve lo anterior.", // MT_SCREEN_ASK
        L"MANTENER", // MT_SCREEN_KEEP
        L"AJUSTE DE PANTALLA ANTERIOR RESTAURADO", // MT_SCREEN_REVERTED
        L"REINICIAR DISPOSITIVOS", // MT_DV_TITLE
        L"TODOS", // MT_DV_ALL
        L"AUDIO USB", // MT_DV_AUDIO
        L"MANDOS USB", // MT_DV_PADS
        L"ESPERA", // MT_DV_WAIT
        L"NO HAY", // MT_DV_ABSENT
        L"LISTO", // MT_DV_READY
        L"COMPARTIDO", // MT_DV_SHARED
        L"SIN RESPUESTA", // MT_DV_NO_ANSWER
        L"Reinicia los dispositivos USB que maneja AnyLink 360, sin desenchufarlos. Nunca toca memorias USB, hubs ni mandos de Xbox 360 y Xbox One.", // MT_DV_HELP
        L"Un dispositivo no ha vuelto. La consola no puede cortar la corriente de un puerto USB: apágala, desenchufa el dispositivo 10 segundos, vuelve a enchufarlo y enciéndela.", // MT_DV_POWER
        L"¿Reiniciar ahora? El sonido, la red o los mandos pueden cortarse hasta medio minuto. Vuelven solos.", // MT_DV_ASK
        L"El mando que estás usando depende de esto y se va a desconectar. Si no vuelve, pulsa su botón.", // MT_DV_ASK_PAD
        L"NO", // MT_DV_NO
        L"SÍ", // MT_DV_YES
        L"Reiniciando. Puedes salir de esta pantalla: termina solo.", // MT_DV_RUNNING
        L"No se puede en modo Cloud ni durante un juego de la nube.", // MT_DV_CLOUD
        L"Hay una actualización descargándose o copiándose. Prueba cuando termine.", // MT_DV_UPDATE
        L"La consola todavía está arrancando. Prueba en unos segundos.", // MT_DV_BOOT
        L"COMPARTIDO: una parte de ese dispositivo no es de AnyLink 360, por ejemplo una memoria USB. No se ha tocado.", // MT_DV_SHARED_HELP
        L"Cerrando los dispositivos. La consola se reinicia ya.", // MT_DV_CLOSING
        L"SONIDOS DEL MANAGER", // MT_CFG_SOUNDS
        L"VOLUMEN DE LOS SONIDOS", // MT_CFG_SOUND_VOLUME
        L"PLUGINS DE LA CONSOLA", // MT_PL_TITLE
        L"CARGADO", // MT_PL_LOADED
        L"DESACTIVADO", // MT_PL_OFF
        L"SIN ARCHIVO", // MT_PL_MISSING
        L"%s lee este archivo al encender.", // MT_PL_READS
        L"No se usa: antes se lee %s.", // MT_PL_SHADOW
        L"No hay ningún launch.ini ni pploader.ini en el disco, los USB o las memorias. Si el tuyo está en un USB, conéctalo y vuelve a abrir esta pantalla.", // MT_PL_NONE
        L"A desactiva el plugin elegido o lo vuelve a activar. Su archivo no se borra.", // MT_PL_HELP
        L"¿Desactivar este plugin? Se queda en esta lista para volver a activarlo y se guarda una copia del ini como .anylink.bak. Se aplica al reiniciar.", // MT_PL_ASK_OFF
        L"¿Volver a activar este plugin? Vuelve a su slot o, si está ocupado, al primero libre. Se aplica al reiniciar.", // MT_PL_ASK_ON
        L"Es AnyLink. Al reiniciar dejan de funcionar sus mandos, Bluetooth y red: ten a mano un mando de Xbox 360. Para volver a activarlo, abre este Manager y entra en esta pantalla.", // MT_PL_ASK_SELF
        L"SÍ, DESACTIVAR", // MT_PL_YES_OFF
        L"SÍ, ACTIVAR", // MT_PL_YES_ON
        L"Guardado. Se aplica al reiniciar la consola.", // MT_PL_DONE
        L"Con ABadAvatar o XeUnshackle, repite el exploit después de reiniciar.", // MT_PL_RERUN
        L"Este launch.ini está en la memoria flash de la consola y AnyLink no escribe ahí. Cámbialo con DashLaunch.", // MT_PL_FLASH
        L"El archivo cambió desde que se leyó. No se tocó nada; revisa la lista y repite.", // MT_PL_E_CHANGED
        L"Los 5 slots están ocupados. Desactiva antes otro plugin.", // MT_PL_E_FULL
        L"Este ini no se puede leer o editar con seguridad: dañado, en UTF-16 o de más de 16 KB. No se tocó nada.", // MT_PL_E_READ
        L"No se pudo guardar el cambio. Mira que la unidad tenga espacio y no esté protegida contra escritura.", // MT_PL_E_WRITE
        L"La fecha de la consola está desajustada (ej. 2005). Pulsa Y en Test de velocidad para sincronizar el reloj.", // MT_M_TLS_CLOCK_BAD
        L"SINCRONIZAR RELOJ", // MT_CLOCK_SYNC_BTN
        L"SINCRONIZANDO RELOJ...", // MT_CLOCK_SYNCING
        L"RELOJ SINCRONIZADO", // MT_CLOCK_SYNC_OK
        L"ERROR AL SINCRONIZAR RELOJ", // MT_CLOCK_SYNC_FAIL
        L"DASHBOARD AL SALIR", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- PT
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"ÁUDIO BLUETOOTH", // MT_HUB_AUDIO_BT
        L"ÁUDIO USB", // MT_HUB_AUDIO_USB
        L"COMANDOS E PERIFÉRICOS", // MT_HUB_CONTROLS
        L"DIAGNÓSTICO", // MT_HUB_DIAG
        L"CONFIGURAÇÃO", // MT_HUB_CONFIG
        L"IDIOMA", // MT_LANGUAGE
        L"CAPTURA HID USB", // MT_CTRL_CAPTURE
        L"BATERIA", // MT_CTRL_BATTERY
        L"COMANDO VIRTUAL XINPUT", // MT_CTRL_VIRTUAL
        L"HID GENÉRICO (EXP.)", // MT_CTRL_GENERIC
        L"TECLADO / RATO", // MT_CTRL_KBM
        L"TESTER DE COMANDO / VIBRAÇÃO", // MT_CTRL_TEST
        L"REMAPEAR BOTÕES", // MT_CTRL_REMAP
        L"ON", // MT_ON
        L"OFF", // MT_OFF
        L"AUTO", // MT_DEFAULT
        L"NENHUM", // MT_NONE
        L"ATIVADA", // MT_ENABLED
        L"DESATIVADA", // MT_DISABLED
        L"NÃO REPORTA", // MT_NO_REPORT
        L"POR CABO", // MT_WIRED
        L"REMAPEAR COMANDOS", // MT_REMAP_TITLE
        L"Prima o botão a atribuir...", // MT_REMAP_WAIT
        L"Atribuído", // MT_REMAP_DONE
        L"Nenhum botão detetado (tempo esgotado)", // MT_REMAP_TIMEOUT
        L"REPOR AUTO", // MT_REMAP_RESET
        L"SELECIONAR", // MT_PROMPT_SELECT
        L"VOLTAR", // MT_PROMPT_BACK
        L"ALTERAR", // MT_PROMPT_CHANGE
        L"ESQUECER BT", // MT_PROMPT_FORGET
        L"CAPTURAR", // MT_PROMPT_CAPTURE
        L"REINICIAR", // MT_PROMPT_RESET
        L"DEFINIÇÕES GUARDADAS", // MT_TOAST_SAVED
        L"RECONECTE O DISPOSITIVO", // MT_TOAST_REPLUG
        L"REMAPEAMENTO REINICIADO", // MT_TOAST_RESET
        L"CAPTURA HID DESLIGADA. Ative na linha 1 e reconecte.", // MT_CAPTURE_OFF
        L"SEM COMANDO HID LIGADO (USB / BT)", // MT_NO_HID
        L"CONTROLO BLUETOOTH A2DP / HFP E ÁUDIO", // MT_HUB_SUBTITLE
        L"SAIR", // MT_EXIT
        L"[PRIMA A]", // MT_PRESS_A
        L"PRONTO", // MT_READY
        L"INIT", // MT_INIT
        L"A AGUARDAR", // MT_WAITING
        L"ATIVO", // MT_ACTIVE
        L"LIVRE", // MT_FREE
        L"LIGADO", // MT_CONNECTED
        L"INDISPONÍVEL", // MT_UNAVAILABLE
        L"PLUGIN ATIVO: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"AVISO: PLUGIN AnyLink360.xex NÃO DETETADO", // MT_PLUGIN_NOT_FOUND
        L"PLUGIN NO DISCO - REINICIE A CONSOLA", // MT_PLUGIN_ON_DISK
        L"CARREGUE AnyLink360.xex NO DASHLAUNCH (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"PRIMA (A) PARA TENTAR DE NOVO OU (B) PARA VOLTAR", // MT_PLUGIN_RETRY_HINT
        L"PROCURAR DISPOSITIVOS BT", // MT_BT_SCAN
        L"PARAR PROCURA BT", // MT_BT_STOP_SCAN
        L"[A PROCURAR...]", // MT_BT_SCANNING
        L"DESLIGAR DISPOSITIVO", // MT_BT_DISCONNECT
        L"ESQUECER GUARDADO", // MT_BT_FORGET
        L"LIGAR", // MT_PROMPT_CONNECT
        L"DESLIGAR", // MT_PROMPT_DISCONNECT
        L"SAÍDA ÁUDIO L/R E MICROFONE HFP", // MT_AUDIO_HDR
        L"VOLUME BLUETOOTH", // MT_AUDIO_VOL
        L"SILENCIAR ÁUDIO", // MT_AUDIO_MUTE
        L"MODO A2DP / HFP", // MT_AUDIO_PROFILE
        L"TOM 440 HZ", // MT_AUDIO_TONE
        L"GUARDAR CONFIG.INI", // MT_AUDIO_SAVE
        L"DISPOSITIVO USB", // MT_USB_DEVICE
        L"CANAIS USB", // MT_USB_CHANNELS
        L"VOLUME USB", // MT_USB_VOL
        L"SILENCIAR USB", // MT_USB_MUTE
        L"ROTA DE SAÍDA", // MT_USB_OUTPUT
        L"TESTAR CANAIS", // MT_USB_TEST
        L"ATUALIZAR LOG", // MT_DIAG_REFRESH
        L"ÚLTIMAS LINHAS DE AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"GUARDAR CONFIGURAÇÃO", // MT_CFG_SAVE
        L"RELIGAR ÚLTIMO BT", // MT_CFG_RECONNECT
        L"ESQUECER GUARDADO", // MT_CFG_FORGET
        L"VERIFICAR IPC", // MT_CFG_IPC
        L"TEMA / COR", // MT_THEME
        L"SAIR PARA DASHBOARD", // MT_CFG_EXIT
        L"VERDE", // MT_THEME_GREEN
        L"AZUL", // MT_THEME_BLUE
        L"VERMELHO", // MT_THEME_RED
        L"LARANJA", // MT_THEME_ORANGE
        L"ROXO", // MT_THEME_PURPLE
        L"TESTER DE COMANDO E VIBRAÇÃO", // MT_TESTER_TITLE
        L"MANTER X: VIBRAR  |  MANTER Y: LIMPAR MÍN/MÁX  |  MANTER B: VOLTAR", // MT_TESTER_HOLD_HINT
        L"A VIBRAR JOGADOR SELECIONADO (0.7 S)", // MT_TESTER_VIB_TOAST
        L"SEM COMANDO NESTA PORTA", // MT_TESTER_NO_PAD
        L"A = CAPTURAR | ESQ/DIR = ALTERAR | X = RESET", // MT_REMAP_HINT
        L"DESLIGAR COMANDOS BT", // MT_CTRL_DISCONNECT_PADS
        L"REPOR MAPEAMENTO DE FÁBRICA", // MT_CTRL_RESET_REMAP
        L"REPOR DE FÁBRICA (TUDO + BT)", // MT_CFG_FACTORY_RESET
        L"A DESLIGAR COMANDOS BT...", // MT_TOAST_PADS_DISCONNECTED
        L"PRIMA A OUTRA VEZ PARA CONFIRMAR A REPOSIÇÃO", // MT_TOAST_FACTORY_CONFIRM
        L"FÁBRICA REPOSTA - BT ESQUECIDOS", // MT_TOAST_FACTORY_DONE
        L"DESL. COM.", // MT_PROMPT_DISC_PADS
        L"DISPOSITIVO ESQUECIDO E APAGADO", // MT_TOAST_FORGOTTEN
        L"NÃO FOI POSSÍVEL ESQUECER", // MT_TOAST_FORGET_FAIL
        L"DISPOSITIVO GUARDADO ESQUECIDO (CONFIG LIMPO)", // MT_TOAST_FORGOTTEN_CONFIG
        L"ERRO AO ESQUECER DISPOSITIVO", // MT_TOAST_FORGET_CONFIG_FAIL
        L"A DESLIGAR DISPOSITIVO BT...", // MT_TOAST_DISCONNECTING
        L"A PARAR PROCURA BT...", // MT_TOAST_STOP_SCAN
        L"A PROCURAR DISPOSITIVOS...", // MT_TOAST_SCANNING
        L"ADAPTADOR BT NÃO PRONTO", // MT_TOAST_ADAPTER_NOT_READY
        L"A DESLIGAR LIGAÇÃO ATIVA...", // MT_TOAST_DISCONNECTING_LINK
        L"A INICIAR LIGAÇÃO ACL/AVDTP...", // MT_TOAST_CONNECTING_LINK
        L"NÃO FOI POSSÍVEL INICIAR A LIGAÇÃO", // MT_TOAST_CONNECT_FAIL
        L"ÁUDIO SILENCIADO", // MT_TOAST_AUDIO_MUTED
        L"ÁUDIO REATIVADO", // MT_TOAST_AUDIO_UNMUTED
        L"MODO CHAT: HFP + MICROFONE (8KHZ SCO)", // MT_TOAST_PROFILE_CHAT
        L"MODO JOGO: A2DP ESTÉREO (48KHZ)", // MT_TOAST_PROFILE_GAME
        L"TOM 440HZ ATIVO", // MT_TOAST_TONE_ON
        L"TOM 440HZ PARADO", // MT_TOAST_TONE_OFF
        L"ÁUDIO E PERFIL GUARDADOS EM CONFIG.INI", // MT_TOAST_AUDIO_SAVED
        L"ÁUDIO USB: USE UM DAC/HEADSET UAC1 E RECONECTE", // MT_TOAST_USB_DAC_HINT
        L"ÁUDIO USB SILENCIADO", // MT_TOAST_USB_MUTED
        L"ÁUDIO USB REATIVADO", // MT_TOAST_USB_UNMUTED
        L"A TESTAR CANAIS USB (600 ms cada)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI GUARDADO (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"CAPTURA HID ATIVADA: RECONECTE O COMANDO", // MT_TOAST_HID_ON
        L"CAPTURA HID DESATIVADA", // MT_TOAST_HID_OFF
        L"COMANDO VIRTUAL XINPUT ATIVADO", // MT_TOAST_PAD_ON
        L"COMANDO VIRTUAL XINPUT DESATIVADO", // MT_TOAST_PAD_OFF
        L"HID GENÉRICO ON: RECONECTE O COMANDO", // MT_TOAST_GENERIC_ON
        L"HID GENÉRICO OFF", // MT_TOAST_GENERIC_OFF
        L"TECLADO/RATO HID ON: RECONECTE (EXPERIMENTAL)", // MT_TOAST_KBM_ON
        L"TECLADO/RATO HID OFF", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG ATUALIZADO", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI GUARDADO", // MT_TOAST_CONFIG_SAVED
        L"A RECONECTAR ÚLTIMO DISPOSITIVO...", // MT_TOAST_RECONNECTING
        L"SEM DISPOSITIVO PRÉVIO EM CONFIG.INI", // MT_TOAST_NO_PREV
        L"IPC v3.1 ATIVA (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"PLUGIN NÃO DETETADO", // MT_TOAST_PLUGIN_MISSING
        L"LIGADO (A INICIAR...)  %04X:%04X", // MT_DEV_INIT_FORMAT
        L"NÃO DETETADO - LIGUE UM DAC/HEADSET UAC1", // MT_DEV_NOT_DETECTED
        L"SEM ERROS", // MT_NO_ERRORS
        L"[SEM COMANDO]", // MT_PAD_NONE
        L"COMANDO", // MT_TAG_PAD
        L"TECLADO", // MT_TAG_KEYBOARD
        L"RATO", // MT_TAG_MOUSE
        L"[Áudio] ", // MT_TAG_AUDIO
        L"A LIGAR ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL LIGADO", // MT_STATE_ACL_CONNECTED
        L"ÁUDIO A2DP ATIVO", // MT_STATUS_A2DP_ACTIVE
        L"ERRO DE LIGAÇÃO", // MT_STATUS_LINK_ERROR
        L"AUTO USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"APENAS BT", // MT_ROUTE_BT_ONLY
        L"APENAS USB", // MT_ROUTE_USB_ONLY
        L"ÁUDIO USB DESATIVADO (usb_audio_enabled=0 em config.ini)", // MT_USB_AUDIO_DISABLED
        L"AnyLink360.log NÃO ENCONTRADO em Apps\\AnyLink 360", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u DISPOSITIVOS", // MT_DEVICES_FORMAT
        L"REMAPEAMENTO GUIADO (ASSISTENTE)", // MT_REMAP_WIZARD
        L"INVERTER A / B", // MT_REMAP_SWAP_AB
        L"ASSISTENTE INICIADO", // MT_WIZ_START
        L"PASSO OMITIDO", // MT_WIZ_SKIP
        L"REMAPEAMENTO GUIADO COMPLETO", // MT_WIZ_DONE
        L"X = OMITIR AGORA", // MT_WIZ_SKIP_NOW
        L"%u S RESTANTES", // MT_WIZ_SECONDS
        L"ANALÓGICO ESQ: MOVER DIREITA", // MT_AXIS_LX
        L"ANALÓGICO ESQ: MOVER CIMA", // MT_AXIS_LY
        L"ANALÓGICO DIR: MOVER DIREITA", // MT_AXIS_RX
        L"ANALÓGICO DIR: MOVER CIMA", // MT_AXIS_RY
        L"A / B INVERTIDOS", // MT_TOAST_SWAP_AB_ON
        L"A / B RESTAURADOS", // MT_TOAST_SWAP_AB_OFF
        L"REMAPEAMENTO GUIADO CANCELADO", // MT_WIZ_CANCELLED
        L"EM ESPERA", // MT_STATE_IDLE
        L"A ABRIR L2CAP...", // MT_STATE_OPENING_L2CAP
        L"A NEGOCIAR AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"VOZ HFP/SCO ATIVA", // MT_STATE_HFP_ACTIVE
        L"DESCONHECIDO", // MT_STATE_UNKNOWN
        L"ADAPTADOR: %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"VOL/MUTE/MODO", // MT_CFG_SAVE_HINT
        L"[A INICIAR]", // MT_STATE_STARTING
        L"REPOUSO", // MT_STATE_NEUTRAL
        L"COMPOSTO", // MT_TAG_COMPOSITE
        L"MODO AVANÇADO", // MT_ADVANCED_MODE
        L"MODO AVANÇADO ATIVADO", // MT_ADVANCED_ON
        L"MODO AVANÇADO DESATIVADO", // MT_ADVANCED_OFF
        L"LIGUE UM COMANDO (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"TECLADO E RATO", // MT_KBM_TITLE
        L"ATIVAR TECLADO / RATO", // MT_KBM_ENABLE
        L"SENSIBILIDADE DO RATO", // MT_KBM_SENS
        L"ZONA MORTA DO RATO", // MT_KBM_DEAD
        L"INVERTER RATO Y", // MT_KBM_INVERT
        L"REMAPEAR TECLADO", // MT_KBM_REMAP_KEYS
        L"REMAPEAR RATO", // MT_KBM_REMAP_MOUSE
        L"RESTAURAR TECLADO / RATO", // MT_KBM_RESET
        L"PRIMA UMA TECLA...", // MT_KBM_PRESS_KEY
        L"PRIMA UM BOTÃO DO RATO...", // MT_KBM_PRESS_MOUSE
        L"MAPEADOR TECLADO/RATO ON (RECONECTE SE PRECISO)", // MT_KBM_MAP_ON
        L"MAPEADOR TECLADO/RATO OFF", // MT_KBM_MAP_OFF
        L"TESTE DE ANALÓGICOS", // MT_ANALOG_TITLE
        L"ANALÓGICO ESQUERDO", // MT_ANALOG_LEFT
        L"ANALÓGICO DIREITO", // MT_ANALOG_RIGHT
        L"MOVA OS ANALÓGICOS E GATILHOS", // MT_ANALOG_HINT
        L"ZONA MORTA", // MT_ANALOG_DZ
        L"DENTRO", // MT_ANALOG_INSIDE
        L"FORA", // MT_ANALOG_OUTSIDE
        L"SIGA O PONTO (TESTE CIRCULAR)", // MT_ANALOG_FOLLOW
        L"GALERIA DE MODELOS DE COMANDO", // MT_LAYOUTS_TITLE
        L"ESQ/DIR OU A: MUDAR O MODELO", // MT_LAYOUTS_HINT
        L"BOTÃO OMITIDO (OFF)", // MT_REMAP_TARGET_OFF
        L"BOTÃO REPOSTO (AUTO)", // MT_REMAP_TARGET_AUTO
        L"EXCEÇÃO REMOVIDA", // MT_EXC_REMOVED
        L"TÍTULO EXCLUÍDO (EMULAÇÃO OFF)", // MT_EXC_ADDED
        L"LISTA ATUALIZADA", // MT_LIST_UPDATED
        L"MANTENHA START+BACK 2S: CANCELAR  |  ESPERE 8S: OMITIR", // MT_WIZ_HOLD_CANCEL
        L"ÁUDIO USB DS4/PS5", // MT_DS4_AUDIO
        L"ANALÓGICO ESQ -> D-PAD (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"ANALÓGICO ESQ -> D-PAD ON", // MT_TOAST_LS_DPAD_ON
        L"ANALÓGICO ESQ -> D-PAD OFF", // MT_TOAST_LS_DPAD_OFF
        L"INSTALADOR COMPLETO / ASSISTENTE", // MT_INST_MENU_ITEM
        L"INSTALADOR ANYLINK 360 v6.1", // MT_INST_TITLE
        L"1/5  SELECIONE O IDIOMA", // MT_INST_STEP_LANG
        L"2/5  TIPO DE CONSOLA / HACK", // MT_INST_STEP_HACK
        L"3/5  ORIGEM E OPÇÕES", // MT_INST_STEP_OPTS
        L"4/5  SLOTS DO DASHLAUNCH", // MT_INST_STEP_SLOTS
        L"5/5  A INSTALAR ANYLINK 360", // MT_INST_STEP_RUN
        L"Escolha o idioma para começar (muda de imediato).", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini em Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini em Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Experimental)", // MT_INST_HACK_PP
        L"ORIGEM DOS FICHEIROS", // MT_INST_SRC
        L"GITHUB (ONLINE)", // MT_INST_SRC_ONLINE
        L"FICHEIROS LOCAIS (OFFLINE)", // MT_INST_SRC_LOCAL
        L"UNIDADE DE DESTINO", // MT_INST_DRIVE
        L"ATIVAR USB ETHERNET (1G / 100M)", // MT_INST_USB_ETH
        L"SLOT DO PLUGIN", // MT_INST_SLOT_LABEL
        L"AUTO (PRIMEIRO LIVRE)", // MT_INST_SLOT_AUTO
        L"REMOVER PLUGINS MARCADOS", // MT_INST_RM_CONFLICTS
        L"INICIAR INSTALAÇÃO AGORA", // MT_INST_START_BTN
        L"SEGUINTE", // MT_INST_NEXT
        L"IR AO MANAGER", // MT_INST_SKIP
        L"REINICIAR CONSOLA", // MT_INST_REBOOT
        L"TENTAR NOVAMENTE", // MT_INST_RETRY
        L"ABRIR MANAGER", // MT_INST_OPEN_MGR
        L"DETETADO", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3: AnyLink360.xex e launch.ini são instalados em Hdd1:.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle: AnyLink360.xex vai em Hdd1: e launch.ini em Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader: AnyLink360.xex e pploader.ini vão em Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Versão anterior do AnyLink detetada -> será substituída pela mais recente.", // MT_INST_OLD_FOUND
        L"Há plugins em conflito: suba e marque os que quer remover.", // MT_INST_CONFLICTS_FOUND
        L"ATUALIZAÇÃO DISPONÍVEL NO GITHUB", // MT_INST_UPD_TITLE
        L"Está disponível uma nova versão do AnyLink 360. Instalar agora ou ignorar?", // MT_INST_UPD_BODY
        L"INSTALAR ATUALIZAÇÃO", // MT_INST_UPD_NOW
        L"IGNORAR POR AGORA", // MT_INST_UPD_SKIP
        L"LIVRE", // MT_INST_SLOT_FREE
        L"CONFLITO", // MT_INST_SLOT_CONFLICT
        L"MODO CLOUD GAMING (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"REINÍCIO NECESSÁRIO", // MT_CLOUD_MODE_RESTART
        L"Modo cloud gaming ATIVADO: AmpJack e o áudio Bluetooth não podem ser usados neste modo. Reinicie a consola para aplicar.", // MT_CLOUD_MODE_ON
        L"Modo cloud gaming DESATIVADO: AmpJack e o áudio Bluetooth já podem ser usados. Reinicie a consola para aplicar.", // MT_CLOUD_MODE_OFF
        L"INVERTER RATO X", // MT_KBM_INVERT_X
        L"RATO PARA ANALÓGICO DIREITO", // MT_KBM_MOUSE_TO_STICK
        L"CORREÇÕES DE SAÍDA CLOUD (EXPERIMENTAL)", // MT_CLOUD_EXIT_FIX_LABEL
        L"MIRA DIRETA (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"ADICIONE AnyLink360.xex EM Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"O PPLOADER NÃO CARREGOU AnyLink360.xex - VEJA manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"ID DO TÍTULO", // MT_MH_TITLE_ID
        L"CÂMARA", // MT_MH_CAMERA
        L"CÂMARA ENCONTRADA", // MT_MH_CAMERA_MATCHED
        L"SEM CÂMARA", // MT_MH_NO_CAMERA
        L"ENTRADA TECLADO/RATO", // MT_MH_KBM_INPUT
        L"LINHAS DE CÂMARA", // MT_MH_CAMERA_LINES
        L"ÚLTIMO USO", // MT_MH_LAST_USE
        L"ATUALIZAR", // MT_MH_REFRESH
        L"ESTADO ATUALIZADO", // MT_MH_REFRESHED
        L"RELATÓRIO DO DISPOSITIVO", // MT_DEVREP_TITLE
        L"GERAR", // MT_DEVREP_GENERATE
        L"NENHUM DISPOSITIVO VISTO", // MT_DEVREP_EMPTY
        L"PRIMA BOTÕES DO DISPOSITIVO DURANTE A CAPTURA", // MT_DEVREP_HINT
        L"A CAPTURAR", // MT_DEVREP_CAPTURING
        L"A ESCREVER RELATÓRIO", // MT_DEVREP_WRITING
        L"GUARDADO", // MT_DEVREP_SAVED
        L"FALHA NO RELATÓRIO", // MT_DEVREP_ERROR
        L"SEM USO", // MT_DEVREP_UNUSED
        L"FALTA FIRMWARE", // MT_BT_FW_MISSING
        L"FALTA O FIRMWARE AIC8800. INSTALE-O A PARTIR DO PACOTE DO ANYLINK", // MT_BT_FW_AIC_MISSING
        L"FIRMWARE AIC8800 DANIFICADO. APAGUE AnyLink\\firmware\\aic8800 SE EXISTIR E REINSTALE", // MT_BT_FW_AIC_CORRUPT
        L"FALHA AO CARREGAR O FIRMWARE AIC8800. DESLIGUE O ADAPTADOR E VOLTE A LIGÁ-LO", // MT_BT_FW_AIC_FAILED
        L"WI-FI: A INICIAR O ADAPTADOR", // MT_WIFI_STARTING
        L"WI-FI: FALTA O FIRMWARE AIC8800. INSTALE-O A PARTIR DO PACOTE DO ANYLINK", // MT_WIFI_FW_MISSING
        L"WI-FI: FIRMWARE AIC8800 DANIFICADO. APAGUE AnyLink\\firmware\\aic8800 SE EXISTIR E REINSTALE", // MT_WIFI_FW_CORRUPT
        L"WI-FI: ERRO DO ADAPTADOR. DESLIGUE-O E VOLTE A LIGÁ-LO", // MT_WIFI_ERROR
        L"WI-FI: A PROCURAR REDES", // MT_WIFI_SEARCHING
        L"WI-FI: NENHUMA REDE GUARDADA. ESCOLHA UMA NO MENU WI-FI", // MT_WIFI_NO_NETWORK
        L"WI-FI: A LIGAR", // MT_WIFI_CONNECTING
        L"WI-FI: PALAVRA-PASSE INCORRETA. ABRA A REDE NO MENU WI-FI E ALTERE-A", // MT_WIFI_WRONG_KEY
        L"WI-FI: A REDE GUARDADA NÃO ESTÁ AO ALCANCE", // MT_WIFI_NOT_FOUND
        L"WI-FI: A SEGURANÇA DA REDE NÃO CORRESPONDE À GUARDADA OU NÃO É SUPORTADA", // MT_WIFI_SECURITY
        L"WI-FI: LIGAÇÃO PERDIDA, A TENTAR DE NOVO", // MT_WIFI_RETRYING
        L"WI-FI: LIGADO", // MT_WIFI_CONNECTED
        L"WI-FI: FICHEIROS DO ADAPTADOR EM FALTA OU DANIFICADOS. REINSTALE O ANYLINK OU COPIE DE NOVO A PASTA firmware", // MT_WIFI_FW_REPAIR
        L"WI-FI: DESLIGADO", // MT_WIFI_OFF
        L"WI-FI: ESCOLHA UMA REDE. NENHUMA DAS GUARDADAS SE LIGA SOZINHA", // MT_WIFI_PICK_NETWORK
        L"WI-FI: NENHUM DRIVER FUNCIONOU COM ESTE ADAPTADOR. EXPERIMENTE OUTRA PORTA USB E REINICIE A CONSOLA", // MT_WIFI_NO_DRIVER
        L"WI-FI: FALTA MEMÓRIA, TENTA DE NOVO SOZINHO", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"ADAPTADOR", // MT_WIFI_ADAPTER
        L"PAÍS", // MT_WIFI_COUNTRY
        L"REDES GUARDADAS", // MT_WIFI_SAVED_NETS
        L"PROCURAR REDES", // MT_WIFI_SCAN
        L"A PROCURAR...", // MT_WIFI_SCANNING
        L"REDE OCULTA", // MT_WIFI_HIDDEN
        L"ABERTA", // MT_WIFI_OPEN
        L"EMPRESA", // MT_WIFI_BUSINESS
        L"LIGAR AUTOMATICAMENTE", // MT_WIFI_AUTOJOIN
        L"SEGURANÇA", // MT_WIFI_SECURITY_ROW
        L"ALTERAR PALAVRA-PASSE", // MT_WIFI_CHANGE_PASS
        L"ESQUECER ESTA REDE", // MT_WIFI_FORGET
        L"MANUAL", // MT_WIFI_MANUAL
        L"SINAL", // MT_WIFI_SIGNAL
        L"WI-FI: SEM ADAPTADOR. LIGUE UM ADAPTADOR WI-FI USB COMPATÍVEL", // MT_WIFI_NO_ADAPTER
        L"REINICIE A CONSOLA PARA ACABAR DE LIGAR O WI-FI", // MT_WIFI_RESTART_ON
        L"NENHUMA REDE ENCONTRADA. APROXIME O ADAPTADOR DO ROUTER E PROCURE DE NOVO", // MT_WIFI_EMPTY
        L"AINDA NÃO HÁ REDES GUARDADAS. VOLTE ATRÁS E ESCOLHA UMA DA LISTA", // MT_WIFI_EMPTY_SAVED
        L"O PLUGIN ATIVO É MAIS ANTIGO DO QUE ESTE MANAGER E NÃO TEM MENU WI-FI. ATUALIZE-O NA CONFIGURAÇÃO E REINICIE A CONSOLA", // MT_WIFI_OLD_PLUGIN
        L"O PAÍS ONDE ESTÁ DEFINE OS CANAIS E A POTÊNCIA PERMITIDOS. AUTO É O MAIS SEGURO", // MT_WIFI_COUNTRY_HINT
        L"PAÍS GUARDADO. REINICIE A CONSOLA PARA APLICAR", // MT_WIFI_COUNTRY_SAVED
        L"A PROCURA INTERROMPE A LIGAÇÃO DURANTE ALGUNS SEGUNDOS", // MT_WIFI_SCAN_HINT
        L"REDE GUARDADA. A LIGAR...", // MT_WIFI_JOINING
        L"REDE ESQUECIDA", // MT_WIFI_FORGOTTEN
        L"A PALAVRA-PASSE GUARDADA SERÁ APAGADA. PRIMA A OUTRA VEZ PARA CONFIRMAR", // MT_WIFI_FORGET_ASK
        L"PALAVRA-PASSE INVÁLIDA: DE 8 A 63 LETRAS, NÚMEROS OU SÍMBOLOS, SEM ACENTOS", // MT_WIFI_BAD_PASS
        L"ESSE NOME NÃO É VÁLIDO: CABEM ATÉ 32 CARACTERES", // MT_WIFI_BAD_SSID
        L"NÃO FOI POSSÍVEL ABRIR O TECLADO DA CONSOLA. TENTE DE NOVO", // MT_WIFI_KB_FAIL
        L"NÃO CABEM MAIS REDES. ESQUEÇA UMA ANTES", // MT_WIFI_FULL
        L"NÃO FOI POSSÍVEL. TENTE DE NOVO EM ALGUNS SEGUNDOS", // MT_WIFI_FAILED
        L"NÃO FOI POSSÍVEL GUARDAR wifi.ini. VERIFIQUE O ESPAÇO LIVRE DA UNIDADE", // MT_WIFI_FILE_ERROR
        L"ESTE ADAPTADOR SÓ TEM UM DRIVER: NÃO HÁ O QUE ESCOLHER", // MT_WIFI_ONE_DRIVER
        L"ESSE DRIVER JÁ FALHOU. REINICIE A CONSOLA PARA TENTAR DE NOVO", // MT_WIFI_DRIVER_TRIED
        L"ESTA REDE USA SEGURANÇA ANTIGA (WEP, WPA OU TKIP). MUDE O ROUTER PARA WPA2 OU WPA3", // MT_WIFI_B_OLD
        L"ESTA REDE EXIGE WPA3 E ESTE ADAPTADOR NÃO O SUPORTA. PERMITA WPA2 NO ROUTER", // MT_WIFI_B_WPA3
        L"ESTE ROUTER USA UMA FORMA ANTIGA DE WPA3 (SEM H2E). ATUALIZE-O OU PERMITA WPA2", // MT_WIFI_B_H2E
        L"ESTE TIPO DE REDE NÃO É SUPORTADO. SERVEM REDES DOMÉSTICAS ABERTAS, WPA2 E WPA3", // MT_WIFI_B_OTHER
        L"Palavra-passe do Wi-Fi", // MT_WIFI_KB_PASS
        L"De 8 a 63 caracteres", // MT_WIFI_KB_PASS_HINT
        L"De 8 a 63 caracteres, ou vazio se não tiver palavra-passe", // MT_WIFI_KB_PASS_OPEN
        L"Nome da rede", // MT_WIFI_KB_SSID
        L"Igual ao do router, com as mesmas maiúsculas", // MT_WIFI_KB_SSID_HINT
        L"SENSIBILIDADE DA MIRA DIRETA", // MT_MH_SENS
        L"MIRA DIRETA: INVERTER X", // MT_MH_INVERT_X
        L"MIRA DIRETA: INVERTER Y", // MT_MH_INVERT_Y
        L"ESTADO", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"ESCRITAS REJEITADAS", // MT_MH_REJECTED
        L"ÚLTIMO JOGO", // MT_MH_LAST_GAME
        L"ÚLTIMO JOGO: YAW / PITCH", // MT_MH_LAST_ANGLES
        L"LINHAS DO FICHEIRO", // MT_MH_FILE
        L"IMPORTAR DE Usb0:\\", // MT_MH_IMPORT_USB
        L"IMPORTAR DE Hdd1:\\", // MT_MH_IMPORT_HDD
        L"NOVAS %u  INVÁLIDAS %u  REPETIDAS %u  SEM ESPAÇO %u", // MT_MH_IMPORTED
        L"FICHEIRO NÃO ENCONTRADO", // MT_MH_NO_FILE
        L"SEM LINHAS DE CÂMARA", // MT_MH_NO_LINES
        L"NÃO FOI POSSÍVEL GUARDAR", // MT_MH_SAVE_FAIL
        L"CÂMARA ATIVA", // MT_MHR_OK
        L"SEM TÍTULO", // MT_MHR_NO_TITLE
        L"SEM LINHA PARA ESTE TÍTULO", // MT_MHR_NO_LINE
        L"OUTRA VERSÃO OU STAMP", // MT_MHR_OTHER_BUILD
        L"EXECUTÁVEL ILEGÍVEL", // MT_MHR_IDENTITY
        L"LINHA INVÁLIDA", // MT_MHR_BAD_LINE
        L"ENDEREÇO REJEITADO", // MT_MHR_ADDRESS
        L"PONTEIRO INSTÁVEL", // MT_MHR_POINTER
        L"VALOR NÃO PLAUSÍVEL", // MT_MHR_VALUE
        L"ESCRITA BLOQUEADA", // MT_MHR_WRITE
        L"KBM INATIVO", // MT_MHR_KBM_OFF
        L"MODO CLOUD", // MT_MHR_CLOUD
        L"MODO SEGURO", // MT_MHR_SAFE
        L"VOLANTES / GUITARRAS / PEDAIS", // MT_PERIPH_TITLE
        L"DISPOSITIVO", // MT_PERIPH_DEVICE
        L"TIPO DE DISPOSITIVO", // MT_PERIPH_TYPE
        L"COMANDO", // MT_PERIPH_GAMEPAD
        L"GUITARRA", // MT_PERIPH_GUITAR
        L"BATERIA", // MT_PERIPH_DRUMS
        L"VOLANTE", // MT_PERIPH_WHEEL
        L"PEDAIS", // MT_PERIPH_PEDALS
        L"GUARDAR PARA", // MT_PERIPH_SCOPE
        L"TODOS OS JOGOS", // MT_PERIPH_ALL_GAMES
        L"DIREÇÃO", // MT_PERIPH_STEER
        L"ACELERADOR", // MT_PERIPH_ACCEL
        L"TRAVÃO", // MT_PERIPH_BRAKE
        L"EMBRAIAGEM", // MT_PERIPH_CLUTCH
        L"SAÍDA DA EMBRAIAGEM", // MT_PERIPH_CLUTCH_OUT
        L"ZONA MORTA", // MT_PERIPH_DEADZONE
        L"SENSIBILIDADE DO VOLANTE", // MT_PERIPH_SENS
        L"BOTÃO SUBIR MUDANÇA (RB)", // MT_PERIPH_GEAR_UP
        L"BOTÃO REDUZIR MUDANÇA (LB)", // MT_PERIPH_GEAR_DOWN
        L"GUARDAR", // MT_PERIPH_SAVE
        L"APAGAR PERFIL", // MT_PERIPH_DELETE
        L"NENHUM COMANDO USB / BT LIGADO", // MT_PERIPH_NO_DEVICE
        L"CENTRE O VOLANTE OU SOLTE O PEDAL E PRIMA A", // MT_PERIPH_REST
        L"RODE ATÉ AO FIM PARA OS DOIS LADOS E PRIMA A", // MT_PERIPH_MOVE_STEER
        L"CARREGUE NO PEDAL ATÉ AO FIM E PRIMA A", // MT_PERIPH_MOVE_PEDAL
        L"MOVIMENTO INSUFICIENTE", // MT_PERIPH_NO_MOVE
        L"PERFIL APAGADO", // MT_PERIPH_DELETED
        L"NÃO GUARDADO", // MT_PERIPH_UNSAVED
        L"Detectado", // MT_WLS_DETECTED
        L"Firmware em falta", // MT_WLS_FW_MISSING
        L"Erro de FW", // MT_WLS_FW_ERROR
        L"Pronto", // MT_READY_WORD
        L"Não ligado", // MT_NOT_CONNECTED
        L"Indisponível (kernel != 17559)", // MT_ENET_UNSUPPORTED
        L"Conflito de hook", // MT_ENET_HOOK
        L"A aguardar adaptador", // MT_ENET_WAITING
        L"A inicializar", // MT_ENET_INIT
        L"Sem ligação (sem cabo)", // MT_ENET_LINKDOWN
        L"Ligado", // MT_ENET_CONNECTED
        L"Desativado", // MT_ENET_DISABLED
        L"TESTE DE VELOCIDADE", // MT_SPEEDTEST
        L"Plugin inativo; ficheiros locais verificados.", // MT_FW_LOCAL_ONLY
        L"O plugin detetou o firmware.", // MT_FW_PLUGIN_OK
        L"O plugin ainda não deteta firmware nesse caminho.", // MT_FW_PLUGIN_NO
        L"Aguarde o fim da operação atual.", // MT_WAIT_OPERATION
        L"Áudio DS4/DualSense USB ON (religue o comando).", // MT_DS4_ON
        L"Áudio DS4/DualSense USB OFF (predefinido).", // MT_DS4_OFF
        L"Reinicie a consola para aplicar USB Ethernet", // MT_RESTART_USBETH
        L"CANCELAR", // MT_CANCEL
        L"VERIFICAR PLUGIN", // MT_VERIFY_PLUGIN
        L"INSTALAR PACK", // MT_INSTALL_PACK
        L"REPETIR", // MT_RETRY
        L"INICIAR", // MT_START
        L"TESTE DE INTERNET", // MT_SPD_HEADER
        L"Servidor", // MT_SPD_SERVER
        L"PING (TCP)", // MT_SPD_PING
        L"TRANSFERÊNCIA (HTTPS)", // MT_SPD_DOWNLOAD
        L"A MEDIR PING...", // MT_SPD_MEAS_PING
        L"A MEDIR TRANSFERÊNCIA...", // MT_SPD_MEAS_DL
        L"CONCLUÍDO", // MT_SPD_COMPLETED
        L"CANCELADO", // MT_SPD_CANCELLED
        L"ERRO", // MT_ERROR_WORD
        L"Amostras", // MT_SPD_SAMPLES
        L"Último", // MT_SPD_LAST
        L"Transferido", // MT_SPD_DOWNLOADED
        L"Progresso", // MT_PROGRESS
        L"Média", // MT_SPD_AVERAGE
        L"Prima A para iniciar o teste.", // MT_SPD_PRESS_A
        L"REINICIAR", // MT_RESTART_WORD
        L"A REINICIAR", // MT_RESTARTING
        L"EMULAÇÃO POR JOGO", // MT_EXC_TITLE
        L"ATUALIZAR", // MT_UPDATE_TITLE
        L"EXCLUIR / INCLUIR", // MT_EXC_TOGGLE
        L"REMOVER", // MT_REMOVE
        L"ATUALIZAR LISTA", // MT_REFRESH
        L"VERIFICAR", // MT_CHECK
        L"VIBRAÇÃO", // MT_VIBRATION
        L"GATILHOS DE IMPULSO", // MT_IMPULSE
        L"ATUALIZAR (GITHUB)", // MT_CFG_UPDATE
        L"FIRMWARE (GITHUB)", // MT_CFG_FIRMWARE
        L"CONFIRME [A]", // MT_CONFIRM_A
        L"[TUDO + BT]", // MT_ALL_BT
        L"MODO GUITARRA: ON", // MT_GUITAR_ON
        L"MODO GUITARRA: OFF", // MT_GUITAR_OFF
        L"PERFIL GUARDADO", // MT_PROFILE_SAVED
        L"PERFIL CARREGADO", // MT_PROFILE_LOADED
        L"PERFIL APAGADO", // MT_PROFILE_DELETED
        L"SEM PERFIL", // MT_NO_PROFILE
        L"MONITOR DE MIC ON", // MT_MIC_MONITOR_ON
        L"MONITOR DE MIC OFF", // MT_MIC_MONITOR_OFF
        L"PAINEL DO GUIA ON", // MT_GUIDE_ON
        L"PAINEL DO GUIA OFF", // MT_GUIDE_OFF
        L"PLUGIN CARREGADO, IPC SEM RESPOSTA", // MT_PS_NO_IPC
        L"Atualize Manager e plugin e reinicie.", // MT_PS_NO_IPC_HINT
        L"NÃO LISTADO NO INI", // MT_PS_NOT_LISTED
        L"Prima X para reparar.", // MT_PS_NOT_LISTED_HINT
        L"OS 5 SLOTS OCUPADOS", // MT_PS_SLOTS_BUSY
        L"Liberte um slot no ini e repare.", // MT_PS_SLOTS_BUSY_HINT
        L"LISTADO, MAS FALTA O .XEX", // MT_PS_XEX_MISSING
        L"LISTADO E NÃO CARREGADO", // MT_PS_NOT_LOADED
        L"Reinicie. Se persistir: veja DashLaunch ou variante.", // MT_PS_NOT_LOADED_DL
        L"Execute o XeUnShackle de novo e abra o Manager.", // MT_PS_NOT_LOADED_XE
        L"Execute Peer Pressure + pploader de novo.", // MT_PS_NOT_LOADED_PP
        L"REPARAR", // MT_REPAIR
        L"REPARAR PLUGIN", // MT_CFG_REPAIR
        L"A preparar a instalação...", // MT_IMSG_START
        L"A obter e verificar o plugin...", // MT_IMSG_PLUGIN
        L"A guardar Manager e definições...", // MT_IMSG_FINAL
        L"Unidade indisponível ou sem escrita. Nada mudou.", // MT_IERR_STORAGE
        L"Não é possível ler o ini. Nada mudou.", // MT_IERR_INI_READ
        L"Esse slot tem outro plugin. Escolha outro.", // MT_IERR_SLOT_FOREIGN
        L"Os 5 slots têm outros plugins. Liberte um.", // MT_IERR_SLOTS_FULL
        L"Ficheiro do plugin em falta. Nada mudou.", // MT_IERR_SOURCE
        L"Ficheiro do plugin danificado. Nada mudou.", // MT_IERR_DAMAGED
        L"Ficheiro de outra variante. Nada mudou.", // MT_IERR_VARIANT
        L"Falha ao copiar (disco cheio?). Mantido o anterior.", // MT_IERR_XEX_WRITE
        L"Plugin copiado, mas o ini não mudou. Repita.", // MT_IERR_INI_WRITE
        L"Falha ao restaurar: use o ficheiro .bak.", // MT_IERR_RESTORE
        L"Erro do instalador. Veja o log do Manager.", // MT_IERR_OTHER
        L"Concluído. Prima A para reiniciar.", // MT_IDONE
        L"Pronto, mas faltam arquivos neste pacote. Use Atualizar para completar.", // MT_IDONE_MISSING
        L"RELATÓRIO DE PROBLEMA (QR)", // MT_REPORT_TITLE
        L"Nada é enviado. Leia o código ou copie report.txt.", // MT_REPORT_HINT
        L"Guardado: Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"Não foi possível guardar report.txt", // MT_REPORT_SAVE_FAIL
        L"Texto longo demais para QR. Use report.txt.", // MT_REPORT_NO_QR
        L"PROCURAR ATUALIZAÇÕES AO ABRIR", // MT_CFG_UPDATE_CHECK
        L"DEFINIÇÕES TÉCNICAS", // MT_CFG_ADV_HDR
        L"Altere só se pedirem. O padrão é seguro.", // MT_ADV_WARN
        L"MANTER LIGAÇÃO BLE", // MT_ADV_BLE_KEEPALIVE
        L"WORKER BT POR EVENTO", // MT_ADV_BT_WORKER
        L"INÍCIO MÍNIMO SWITCH PRO", // MT_ADV_SWITCH_INIT
        L"DIAGNÓSTICO DETALHADO", // MT_ADV_DIAG
        L"SAÍDA SEGURA DO CLOUD (PAUSAR HOOKS)", // MT_ADV_CLOUD_EXIT
        L"Não foi possível alterar.", // MT_FLAG_FAIL
        L"BT/HID/Áudio continuam ativos; só a USB Ethernet fica desligada (%s).", // MT_ENET_D_CONFLICT
        L"Requer kernel 17559 e assinaturas válidas; nada foi alterado.", // MT_ENET_D_UNSUPPORTED
        L"Ligue um adaptador ASIX/RTL8153 compatível por USB.", // MT_ENET_D_WAITING
        L"A inicializar o adaptador Ethernet USB...", // MT_ENET_D_INIT
        L"Adaptador pronto; ligue o cabo Ethernet.", // MT_ENET_D_LINKDOWN
        L"Reinicie a consola para aplicar a mudança.", // MT_ENET_D_RESTART
        L"Ative USB ETHERNET (17559) nas Definições e reinicie.", // MT_ENET_D_ENABLE
        L"Não foi possível iniciar a transferência do firmware.", // MT_FW_START_FAIL
        L"DESCONHECIDA", // MT_UPD_UNKNOWN
        L"Pronto para procurar atualizações.", // MT_UPD_READY
        L"FIRMWARE: GitHub Releases", // MT_FWS_SOURCE
        L"FICHEIROS", // MT_FWS_FILES
        L"FALTA", // MT_FWS_MISSING
        L"CAMINHO EXATO", // MT_FWS_PATH
        L"PLUGIN: INATIVO (reinicie para carregar o firmware)", // MT_FWS_NOT_ACTIVE
        L"PLUGIN: DETETADO", // MT_FWS_DETECTED
        L"PLUGIN: SEM ADAPTADOR BT (instale o pacote e ligue o dongle)", // MT_FWS_NO_ADAPTER
        L"PLUGIN: NÃO DETETADO (veja caminho/unidade)", // MT_FWS_NOT_DETECTED
        L"PLUGIN: prima [X] para verificar.", // MT_FWS_PRESS_X
        L"Prima [A] para instalar ou [X] para verificar.", // MT_FWS_PRESS_A
        L"Só firmware redistribuível. O Xbox Wireless Adapter instala-se pelo instalador de PC.", // MT_FWS_REDIST
        L"RATO %s", // MT_KBM_MOUSE_AXIS
        L"SUAVIZAÇÃO", // MT_KBM_SMOOTHING
        L"PERFIL TITLEID", // MT_KBM_PROFILE_ID
        L"NOVO", // MT_KBM_NEW
        L"GUARDAR / DUPLICAR", // MT_KBM_SAVE_PROFILE
        L"CARREGAR PERFIL", // MT_KBM_LOAD_PROFILE
        L"APAGAR PERFIL", // MT_KBM_DELETE_PROFILE
        L"MODO GUITARRA", // MT_GUITAR_LABEL
        L"EMULAÇÃO OFF", // MT_EMU_OFF
        L"GUITARRA RB4: EFEITOS", // MT_RB4_PICKUP
        L"GUITARRA RB4: TIPO", // MT_RB4_SUBTYPE
        L"GUITARRA RB4: INCLINAR ON", // MT_RB4_TILT_ON
        L"GUITARRA RB4: INCLINAR OFF", // MT_RB4_TILT_OFF
        L"Cancelado", // MT_M_CANCELLED
        L"Erro desconhecido", // MT_M_UNKNOWN_ERROR
        L"erro de rede/TLS", // MT_M_NET_ERROR
        L"%s está vazio", // MT_M_FILE_EMPTY
        L"%s está vazio ou é demasiado grande", // MT_M_FILE_EMPTY_BIG
        L"%s: campo inválido: %s", // MT_M_FIELD_INVALID
        L"%s: falta o campo: %s", // MT_M_FIELD_MISSING
        L"%s: %s", // MT_M_PREFIXED
        L"Pacote de firmware inválido", // MT_M_PACK_INVALID
        L"O pacote de firmware é demasiado pequeno ou demasiado grande", // MT_M_PACK_SIZE_RANGE
        L"Não foi possível ler o pacote de firmware", // MT_M_PACK_READ
        L"O pacote de firmware está incompleto (%s)", // MT_M_PACK_TRUNCATED
        L"cabeçalho", // MT_M_PART_HEADER
        L"nome do ficheiro", // MT_M_PART_NAME
        L"tamanho do ficheiro", // MT_M_PART_LENGTH
        L"O pacote de firmware está incompleto ou tem um ficheiro demasiado grande", // MT_M_PACK_TRUNC_BIG
        L"O ficheiro não é um pacote de firmware do AnyLink", // MT_M_PACK_MAGIC
        L"Versão do pacote não suportada: %lu", // MT_M_PACK_VERSION
        L"O pacote tem um número de ficheiros inválido", // MT_M_PACK_COUNT
        L"O pacote tem %lu ficheiros; o firmware.txt esperava %lu", // MT_M_PACK_COUNT_DIFF
        L"O pacote tem um nome de ficheiro não permitido", // MT_M_PACK_NAME_BAD
        L"O pacote tem um ficheiro repetido", // MT_M_PACK_DUP
        L"O pacote tem dados a mais no fim", // MT_M_PACK_EXTRA
        L"Não foi possível abrir o pacote transferido", // MT_M_PACK_OPEN
        L"Não foi possível ler o tamanho do pacote", // MT_M_PACK_SIZE_READ
        L"Tamanho do pacote inválido", // MT_M_PACK_SIZE_BAD
        L"O caminho é demasiado longo", // MT_M_PATH_LONG
        L"Não foi possível ler %s do pacote", // MT_M_PACK_READ_FILE
        L"Não foi possível escrever %s", // MT_M_WRITE_FILE
        L"Não foi possível criar um ficheiro temporário", // MT_M_TEMP_CREATE
        L"Não foi possível acabar de guardar o ficheiro transferido", // MT_M_TEMP_CLOSE
        L"Transferência de %s: %s", // MT_M_DOWNLOAD_OF
        L"SHA256 incorreto em %s", // MT_M_SHA_BAD
        L"Não foi possível preparar a pasta %s", // MT_M_PREPARE_DIR
        L"A consultar firmware.txt no GitHub Releases...", // MT_M_FW_CHECKING
        L"A transferir %s...", // MT_M_DOWNLOADING
        L"A verificar o SHA256 e a extrair o pacote...", // MT_M_FW_VERIFYING
        L"O tamanho do pacote não coincide com o firmware.txt", // MT_M_FW_SIZE_DIFF
        L"A instalar %lu ficheiros de firmware...", // MT_M_FW_INSTALLING
        L"Firmware atualizado (%lu ficheiros). Reinicie a consola para o carregar.", // MT_M_FW_DONE
        L"Pronto para transferir o pacote de firmware do GitHub Releases.", // MT_M_FW_READY
        L"A iniciar a transferência do pacote de firmware...", // MT_M_FW_STARTING
        L"Não foi possível iniciar a tarefa em segundo plano", // MT_M_THREAD_FAIL
        L"O endereço não usa HTTPS", // MT_M_URL_NOT_HTTPS
        L"Nome de servidor inválido", // MT_M_HOST_BAD
        L"Porta inválida", // MT_M_PORT_BAD
        L"O endereço é demasiado longo", // MT_M_URL_LONG
        L"O endereço está vazio", // MT_M_URL_EMPTY
        L"O DNS não encontrou %s", // MT_M_DNS_FAIL
        L"O DNS não respondeu para %s", // MT_M_DNS_NO_REPLY
        L"Não foi possível carregar o certificado %s", // MT_M_CERT_FAIL
        L"A transferência é demasiado grande", // MT_M_DL_TOO_BIG
        L"O ficheiro de versão é demasiado grande", // MT_M_LIST_TOO_BIG
        L"Não foi possível escrever o ficheiro", // MT_M_WRITE_FAIL
        L"Não foi possível preparar a ligação TLS", // MT_M_TLS_INIT
        L"%s não conseguiu ligar a %s", // MT_M_CONNECT_FAIL
        L"%s não conseguiu ligar a %s: %s", // MT_M_CONNECT_FAIL_WHY
        L"A negociação TLS com %s falhou: %s", // MT_M_TLS_HANDSHAKE
        L"O pedido HTTP é demasiado longo", // MT_M_REQ_LONG
        L"O TLS não conseguiu enviar o pedido%s%s", // MT_M_TLS_SEND
        L"O TLS não conseguiu ler a resposta%s%s", // MT_M_TLS_READ
        L"O TLS interrompeu a transferência%s%s", // MT_M_TLS_CUT
        L"A resposta HTTP está incompleta", // MT_M_HTTP_INCOMPLETE
        L"Resposta HTTP inválida", // MT_M_HTTP_BAD
        L"O servidor enviou um tamanho de ficheiro inválido", // MT_M_HTTP_LENGTH
        L"O servidor respondeu num formato não suportado (chunked)", // MT_M_HTTP_CHUNKED
        L"O servidor redirecionou sem indicar um endereço", // MT_M_REDIR_NO_LOC
        L"O endereço redirecionado é demasiado longo", // MT_M_REDIR_LONG
        L"Demasiados redirecionamentos", // MT_M_REDIR_MANY
        L"Não foi possível seguir o redirecionamento", // MT_M_REDIR_BAD
        L"O redirecionamento não usa HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Transferência incompleta (%lu/%lu bytes)", // MT_M_DL_INCOMPLETE
        L"Destino da transferência inválido", // MT_M_DEST_BAD
        L"O SHA256 do ficheiro transferido está incorreto; nada foi alterado", // MT_M_SHA_UNTOUCHED
        L"Não foi possível substituir %s (%s)", // MT_M_REPLACE_FAIL
        L"A consultar o GitHub Releases...", // MT_M_UPD_CHECKING
        L"Plugin não encontrado. Ative o AnyLink ou verifique o launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"O tipo de console não está claro. Escolha em TIPO DE CONSOLE: RGH/JTAG, XeUnshackle ou Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"Já tem a versão mais recente (v%s)", // MT_M_UPD_LATEST
        L"Não foi possível preparar o reinício do Manager", // MT_M_UPD_RELAUNCH_FAIL
        L"Erro interno do atualizador", // MT_M_UPD_INTERNAL
        L"A iniciar a atualização...", // MT_M_UPD_STARTING
        L"Não foi possível iniciar o Manager atualizado", // MT_M_UPD_LAUNCH_FAIL
        L"A atualização do Manager ficou incompleta", // MT_M_UPD_STATE_BAD
        L"Pronto para medir o ping e a transferência HTTPS.", // MT_M_SPD_READY
        L"A medir a latência (ping TCP, 3 amostras)...", // MT_M_SPD_PING
        L"A medir a velocidade de transferência (HTTPS)...", // MT_M_SPD_DOWN
        L"O ping para %s falhou: %s", // MT_M_SPD_PING_FAIL
        L"%s falhou (%d)", // MT_M_CALL_FAIL
        L"Endereço IP inválido %s", // MT_M_IP_BAD
        L"A transferência foi demasiado curta (%llu bytes)", // MT_M_SPD_SHORT
        L"Não foi possível iniciar a rede", // MT_M_NET_INIT
        L"Erro durante o teste (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Teste cancelado.", // MT_M_SPD_CANCELLED
        L"O teste falhou", // MT_M_SPD_FAILED
        L"Ping: %lu ms / Transferência: %lu.%02lu Mbps", // MT_M_SPD_RESULT
        L"A iniciar o teste de velocidade...", // MT_M_SPD_STARTING
        L"ESTÉREO", // MT_STEREO
        L"MIC", // MT_MIC_TAG
        L"TESTE MIC", // MT_MIC_TAG_TEST
        L"SAÍDA E", // MT_VU_OUT_L
        L"SAÍDA D", // MT_VU_OUT_R
        L"OUVIR O MEU MICROFONE", // MT_MIC_MONITOR
        L"CIMA", // MT_DIR_UP
        L"BAIXO", // MT_DIR_DOWN
        L"ESQUERDA", // MT_DIR_LEFT
        L"DIREITA", // MT_DIR_RIGHT
        L"CRUZETA CIMA", // MT_DPAD_UP
        L"CRUZETA BAIXO", // MT_DPAD_DOWN
        L"CRUZETA ESQUERDA", // MT_DPAD_LEFT
        L"CRUZETA DIREITA", // MT_DPAD_RIGHT
        L"CRUZETA", // MT_DPAD
        L"ESPAÇO", // MT_KEY_SPACE
        L"GUIA", // MT_GUIDE_BTN
        L"ANALÓGICO", // MT_STICK
        L"ANAL. ESQ.", // MT_STICK_L
        L"ANAL. DIR.", // MT_STICK_R
        L"BOTÕES", // MT_FACE_BUTTONS
        L"HOME / CAPTURA", // MT_HOME_CAPTURE
        L"BOTÕES C", // MT_C_BUTTONS
        L"CURSOR", // MT_AXIS_SLIDER
        L"BOTÃO ROTATIVO", // MT_AXIS_DIAL
        L"PREDEFINIÇÃO", // MT_KBM_PRESET
        L"Tiro", // MT_PRESET_SHOOTER
        L"Clássico", // MT_PRESET_CLASSIC
        L"Personalizado", // MT_PRESET_CUSTOM
        L"Xenia Default (sem perfil)", // MT_KBM_NO_PROFILE
        L"Y invertido", // MT_KBM_Y_INVERTED
        L"Y normal", // MT_KBM_Y_NORMAL
        L"Por predefinição TODOS os comandos são emulados como Xbox 360. A = excluir/incluir, X = remover, Y = atualizar.", // MT_EXC_HINT
        L"EXCEÇÕES (emulação OFF) / TÍTULOS VISTOS", // MT_EXC_HEADER
        L"Ainda não há títulos. Inicie uma app uma vez com o plugin ativo e prima Y.", // MT_EXC_EMPTY
        L"VISTO", // MT_EXC_SEEN
        L"títulos: %u", // MT_EXC_COUNT
        L"PAINEL RÁPIDO DO GUIA", // MT_GUIDE_PANEL
        L"SEM ADAPTADOR", // MT_BTS_NO_ADAPTER
        L"A INICIAR: adaptador ligado", // MT_BTS_ATTACHED
        L"ERRO: não foi possível recuperar o adaptador", // MT_BTS_RECOVERY_FAIL
        L"A INICIAR: a recarregar o adaptador", // MT_BTS_RECOVERY
        L"A INICIAR: o adaptador não responde", // MT_BTS_INIT_FAIL
        L"O FIRMWARE FALHOU: %s", // MT_BTS_FW_FAILED
        L"FALTA FIRMWARE: %s", // MT_BTS_FW_MISSING
        L"FIRMWARE DANIFICADO: %s", // MT_BTS_FW_CORRUPT
        L"A INICIAR: a carregar o firmware", // MT_BTS_FW_SENDING
        L"Adaptador AICSemi em modo de armazenamento (desconecte e conecte de novo)", // MT_BTS_AIC_STORAGE
        L"não foi possível abrir %s", // MT_BTR_OPEN
        L"não foi possível carregar %s", // MT_BTR_LOAD
        L"ficheiro danificado: %s", // MT_BTR_BAD_FILE
        L"não está em %s (%s)", // MT_BTR_NOT_FOUND
        L"firmware já em execução", // MT_BTR_ACTIVE
        L"sem resposta a %s", // MT_BTR_NO_REPLY
        L"não há firmware conhecido para este chip (%s)", // MT_BTR_NO_MAP
        L"a recuperação falhou; espera de 30 s", // MT_BTR_WAIT
        L"o firmware está a ser recarregado", // MT_BTR_RELOAD
        L"3 de 3 tentativas esgotadas; sem mais reinícios USB", // MT_BTR_EXHAUSTED
        L"modo CD/armazenamento; a mudança de modo está desligada ou esgotada", // MT_BTR_STORAGE
        L"tempo de envio USB esgotado (%s)", // MT_BTE_TIMEOUT
        L"o envio USB falhou (%s)", // MT_BTE_SEND
        L"erro USB do adaptador (%s)", // MT_BTE_ADAPTER
        L"áudio parado após 20 erros USB (%s)", // MT_BTE_STOPPED
        L"Driver HID em conflito: %s. Remova-o de %s e reinicie.", // MT_HID_CONFLICT
        L"XeUnshackle: UsbdSecPatch ativo (compatível).", // MT_HID_XEUNSHACKLE
        L"Não há drivers HID em conflito.", // MT_HID_NO_CONFLICT
        L"A INICIAR: firmware carregado", // MT_BTS_FW_LOADED
        L"A INICIAR: não precisa de firmware", // MT_BTS_FW_NONE
        L"ERRO: o adaptador não responde (3/3)", // MT_BTS_NO_ANSWER
        L"ERRO: o adaptador não conseguiu iniciar", // MT_BTS_HCI_FAIL
        L"não foi possível abrir o adaptador", // MT_BTR_NO_OPEN
        L"sem USB de alta velocidade; experimente outra porta ou sem hub", // MT_BTR_SLOW_PORT
        L"o firmware arrancou, mas o Bluetooth não apareceu", // MT_BTR_NO_BT
        L"o firmware não arrancou", // MT_BTR_NO_START
        L"tentativas esgotadas; reinicie a consola", // MT_BTR_USED_UP
        L"falta memória", // MT_BTR_MEMORY
        L"esta versão do chip não é suportada", // MT_BTR_CHIP
        L"instale o firmware do AnyLink e reconecte", // MT_BTR_COPY
        L"PODE ENTRAR EM CONFLITO", // MT_INST_SLOT_WARN
        L"O ANYLINK ADAPTA-SE", // MT_INST_SLOT_YIELD
        L"COMPATÍVEL", // MT_INST_SLOT_OK
        L"É usado o pploader.ini da USB, que oculta o do disco rígido.", // MT_INST_USB_INI
        L"Início seguro após falhas", // MT_SB_LABEL
        L"AUTOMÁTICO", // MT_SB_AUTO
        L"SEMPRE MÍNIMO", // MT_SB_ALWAYS
        L"Tornar normal o próximo início", // MT_SB_CLEAR
        L"O próximo início será normal. Reinicie a consola.", // MT_SB_CLEARED
        L"Inícios seguidos por terminar: %u", // MT_SB_NORMAL
        L"Início mínimo: os anteriores pararam em: %s", // MT_SB_FAILED
        L"Início mínimo porque esta definição o pede.", // MT_SB_FORCED
        L"sem registo", // MT_SBP_UNKNOWN
        L"ficheiros de definições", // MT_SBP_SETTINGS
        L"patches do kernel", // MT_SBP_KERNEL
        L"rede", // MT_SBP_NETWORK
        L"auscultador sem fios (AmpJack)", // MT_SBP_AMPJACK
        L"USB e Bluetooth", // MT_SBP_USB
        L"comando virtual", // MT_SBP_PADS
        L"painel do Guia", // MT_SBP_GUIDE
        L"captura de áudio", // MT_SBP_AUDIO
        L"voz", // MT_SBP_VOICE
        L"primeiros segundos", // MT_SBP_FIRST_SECONDS
        L"O patch USB do XeUnshackle não está ativo. Execute o XeUnshackle de novo.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE E MAPEAMENTO", // MT_PADS_TITLE
        L"MAPEAMENTO EM USO", // MT_PADS_SOURCE
        L"DO ANYLINK", // MT_PADS_SRC_PARSER
        L"LISTA DE CONTROLES CONHECIDOS", // MT_PADS_SRC_BASE
        L"O SEU", // MT_PADS_SRC_USER
        L"O SEU, ESTE JOGO", // MT_PADS_SRC_GAME
        L"REDEFINIR O MAPEAMENTO DESTE CONTROLE", // MT_PADS_RESET
        L"MAPEAMENTO REDEFINIDO", // MT_PADS_RESET_DONE
        L"MODO WII / GAMECUBE", // MT_PADS_MODE
        L"EMULADOR", // MT_PADS_EMULATOR
        L"POSIÇÃO DO WII REMOTE", // MT_PADS_ORIENT
        L"VERTICAL", // MT_PADS_VERTICAL
        L"HORIZONTAL", // MT_PADS_HORIZONTAL
        L"AGITAR PRESSIONA", // MT_PADS_SHAKE
        L"FORÇA PARA AGITAR", // MT_PADS_SHAKE_LEVEL
        L"INCLINAR MOVE O ANALÓGICO", // MT_PADS_TILT
        L"INVERTIDO", // MT_PADS_INVERTED
        L"AGITAR EM EMULADORES", // MT_PADS_EMU_SHAKE
        L"USAR A LISTA DE CONTROLES CONHECIDOS", // MT_PADS_BASE
        L"AVISO DE CONTROLE NOVO", // MT_PADS_NOTICE
        L"AUTO: modo Emulador só nos emuladores que o AnyLink conhece. Os outros controles não mudam.", // MT_PADS_HINT_MODE
        L"O Xbox 360 não lê o movimento: o AnyLink o converte em botão ou analógico.", // MT_PADS_HINT_MOTION
        L"ATUALIZAR TUDO", // MT_SET_ROW_ALL
        L"TIPO DE CONSOLE", // MT_SET_ROW_HACK
        L"CANAL", // MT_SET_ROW_CHANNEL
        L"DASHBOARD", // MT_SET_ROW_DASH
        L"INSTALAR UMA VERSÃO ANTERIOR", // MT_SET_ROW_OLDER
        L"VOLTAR À VERSÃO ANTERIOR", // MT_SET_ROW_BACK
        L"AUTOMÁTICO", // MT_SET_AUTO
        L"OUTRO", // MT_SET_OTHER
        L"ESTÁVEL", // MT_SET_STABLE
        L"TESTES", // MT_SET_TEST
        L"CONFIRMAR", // MT_SET_ACCEPT
        L"Pressione A de novo para usar mesmo assim.", // MT_SET_AGAIN
        L"Este console parece %s (%s) e você escolheu %s. Com o tipo errado o AnyLink não carrega. Confirme só se tiver certeza.", // MT_SET_HACK_WARN
        L"Detectado: %s (%s)", // MT_SET_FOUND
        L"As imagens são copiadas quando o Aurora já adicionou o AnyLink 360 Manager à lista.", // MT_SET_DASH_AURORA
        L"Este dashboard não tem uma pasta de imagens documentada: nada é gravado nele.", // MT_SET_DASH_NONE
        L"ANYLINK 360 ESTÁ INCOMPLETO", // MT_SET_FIX_TITLE
        L"Faltam arquivos ou são de outra versão. Baixar agora?", // MT_SET_FIX_BODY
        L"De v%s para v%s (%s), cerca de %s MB. Plugin, Manager, firmware e o resto mudam juntos, e a versão atual fica guardada.", // MT_M_SET_NEW
        L"É MAIS ANTIGA: de v%s para v%s (%s), cerca de %s MB. Pode ignorar ajustes novos. A versão atual fica guardada. Instalar?", // MT_M_SET_DOWN_ASK
        L"Você tem a v%s, mas faltam arquivos ou são de outra versão. Completar agora (cerca de %s MB)?", // MT_M_SET_FIX
        L"A versão publicada (v%s) é anterior à sua. Nada muda.", // MT_M_SET_OLDER
        L"A v%s é uma versão de testes. Escolha o canal de testes para instalar.", // MT_M_SET_IS_TEST
        L"A v%s não pode ser instalada diretamente sobre a sua. Use o instalador de PC.", // MT_M_SET_TOO_OLD
        L"Essa versão não traz a lista de arquivos (update_manifest.json) e não pode ser instalada com segurança. Nada mudou.", // MT_M_SET_NO_LIST
        L"Faltam arquivos da v%s, mas essa versão não está publicada. Use o pacote dela ou o instalador de PC.", // MT_M_SET_NOT_PUBLISHED
        L"Os dados da versão não conferem (%s). Nada mudou.", // MT_M_SET_BAD_LIST
        L"A assinatura da versão não é válida. Nada mudou.", // MT_M_SET_BAD_SIG
        L"Um arquivo está danificado ou incompleto: %s. Nada mudou.", // MT_M_SET_SOURCE
        L"Não foi possível gravar %s (disco cheio ou removido?). A versão instalada continua igual.", // MT_M_SET_WRITE
        L"Não há espaço livre suficiente em %s. Nada mudou.", // MT_M_SET_SPACE
        L"A instalação não terminou e a versão anterior foi recuperada (%s).", // MT_M_SET_UNDONE
        L"Nem tudo pôde ser restaurado (%s). Não desligue o console: abra o Manager de novo ou use o instalador de PC.", // MT_M_SET_BROKEN
        L"Tudo está na v%s. Reinicie o console para carregar.", // MT_M_SET_DONE
        L"De volta à v%s. Reinicie o console para carregar.", // MT_M_SET_WENT_BACK
        L"De volta à v%s. Suas alterações posteriores no launch.ini ou pploader.ini foram mantidas; no máximo mudou a linha do AnyLink. Reinicie o console.", // MT_M_SET_BACK_KEPT
        L"De volta à v%s. Seu launch.ini ou pploader.ini alterado não pôde ser adaptado: ficou ao lado como .bak e o anterior voltou. Reinicie o console.", // MT_M_SET_BACK_SAVED
        L"Falta uma unidade usada por essa instalação (por exemplo, o USB). Conecte-a e tente de novo. Nada mudou.", // MT_M_SET_NO_DRIVE
        L"Não há nenhuma cópia completa de uma versão anterior.", // MT_M_SET_NO_BACK
        L"Voltar à v%s? Seus ajustes, mapeamentos e dispositivos pareados ficam. O Manager reabre e é preciso reiniciar o console.", // MT_M_SET_BACK_ASK
        L"Baixando e verificando: %s", // MT_M_SET_DOWNLOADING
        L"Instalando a v%s. Não desligue o console.", // MT_M_SET_APPLYING
        L"O Manager vai reabrir para terminar.", // MT_M_SET_RELAUNCH
        L"A instalação pendente não pôde ser concluída e foi cancelada. A versão instalada continua igual.", // MT_M_SET_JOB_FAIL
        L"Escolha a versão com esquerda e direita e pressione A.", // MT_M_SET_PICK
        L"Não há versões anteriores publicadas.", // MT_M_SET_NO_OLDER
        L"O plugin deste pacote é de outra versão. Nada mudou. Copie o pacote inteiro de novo.", // MT_IERR_MIXED
        L"ASSISTENTE DE MAPEAMENTO", // MT_PADWIZ_TITLE
        L"TIPO", // MT_PADWIZ_KIND
        L"CONTROLE", // MT_PADWIZ_K_PAD
        L"GUITARRA", // MT_PADWIZ_K_GUITAR
        L"BATERIA", // MT_PADWIZ_K_DRUMS
        L"VOLANTE", // MT_PADWIZ_K_WHEEL
        L"CONTROLE ARCADE", // MT_PADWIZ_K_STICK
        L"ESTE MODELO", // MT_PADWIZ_S_MODEL
        L"ESTE MODELO, SÓ %s", // MT_PADWIZ_S_BUS
        L"SÓ ESTE CONTROLE", // MT_PADWIZ_S_ONE
        L"JOGO", // MT_PADWIZ_GAME
        L"PRESSIONAR CADA BOTÃO", // MT_PADWIZ_START
        L"EXPORTAR PARA RETROBAT", // MT_PADWIZ_EXPORT
        L"APAGAR ESTE MAPEAMENTO", // MT_PADWIZ_DELETE
        L"[A DE NOVO]", // MT_PADWIZ_SURE
        L"Pressione cada botão que o desenho pede. Nada é salvo até o fim.", // MT_PADWIZ_HINT
        L"Este controle já tem um mapeamento mais específico. Apague-o para salvar para mais controles.", // MT_PADWIZ_SCOPE_HINT
        L"Solte tudo e deixe o controle parado. Se nada acontecer, pressione e solte qualquer botão.", // MT_PADWIZ_REST
        L"PRESSIONE E SOLTE", // MT_PADWIZ_PRESS
        L"Segurar 1 s: pular", // MT_PADWIZ_HELP_SKIP
        L"Segurar dois botões 1 s: voltar", // MT_PADWIZ_HELP_BACK
        L"Segurar dois botões 3 s: cancelar", // MT_PADWIZ_HELP_CANCEL
        L"Com outro controle: X pular, Y voltar, B cancelar", // MT_PADWIZ_HELP_OTHER
        L"Pode pressionar dois botões ao mesmo tempo.", // MT_PADWIZ_PAIR
        L"Já usado por: %s", // MT_PADWIZ_USED
        L"TESTE O CONTROLE", // MT_PADWIZ_REVIEW
        L"Segurar 1 s:  A salvar   X voltar   B cancelar", // MT_PADWIZ_REVIEW_KEYS
        L"Segurar qualquer botão 1 s: salvar", // MT_PADWIZ_REVIEW_NO_A
        L"MAPEAMENTO SALVO", // MT_PADWIZ_SAVED
        L"NÃO FOI POSSÍVEL SALVAR. O mapeamento anterior continua igual.", // MT_PADWIZ_SAVE_FAIL
        L"CANCELADO. Nada foi salvo.", // MT_PADWIZ_CANCELLED
        L"CONTROLE DESCONECTADO. Nada foi salvo.", // MT_PADWIZ_LOST
        L"MAPEAMENTO APAGADO", // MT_PADWIZ_DELETED
        L"SALVO: %s", // MT_PADWIZ_EXPORTED
        L"O RetroBat já conhece este controle: não precisa de arquivo.", // MT_PADWIZ_EXP_KNOWN
        L"Mapeie o controle primeiro.", // MT_PADWIZ_EXP_NO_MAP
        L"SALVO", // MT_PADWIZ_SAVED_BADGE
        L"BRUTO", // MT_PADTEST_RAW
        L"MAPEADO", // MT_PADTEST_MAPPED
        L"Este controle já chega em formato Xbox: não há dados brutos.", // MT_PADTEST_NO_RAW
        L"ANALÓGICO ESQUERDO", // MT_PAD_LS
        L"ANALÓGICO DIREITO", // MT_PAD_RS
        L"CIMA", // MT_PAD_UP
        L"BAIXO", // MT_PAD_DOWN
        L"ESQUERDA", // MT_PAD_LEFT
        L"DIREITA", // MT_PAD_RIGHT
        L"PRESSIONAR", // MT_PAD_CLICK
        L"TRASTE VERDE", // MT_PAD_FRET_G
        L"TRASTE VERMELHO", // MT_PAD_FRET_R
        L"TRASTE AMARELO", // MT_PAD_FRET_Y
        L"TRASTE AZUL", // MT_PAD_FRET_B
        L"TRASTE LARANJA", // MT_PAD_FRET_O
        L"PALHETA PARA CIMA", // MT_PAD_STRUM_UP
        L"PALHETA PARA BAIXO", // MT_PAD_STRUM_DOWN
        L"ALAVANCA", // MT_PAD_WHAMMY
        L"INCLINAR PARA CIMA", // MT_PAD_TILT
        L"TAMBOR VERMELHO", // MT_PAD_DRUM_R
        L"TAMBOR AMARELO", // MT_PAD_DRUM_Y
        L"TAMBOR AZUL", // MT_PAD_DRUM_B
        L"TAMBOR VERDE", // MT_PAD_DRUM_G
        L"PRATO AMARELO", // MT_PAD_CYM_Y
        L"PRATO AZUL", // MT_PAD_CYM_B
        L"PRATO VERDE", // MT_PAD_CYM_G
        L"PEDAL DE BUMBO", // MT_PAD_KICK
        L"VIRAR À ESQUERDA", // MT_PAD_STEER_L
        L"VIRAR À DIREITA", // MT_PAD_STEER_R
        L"ACELERADOR", // MT_PAD_GAS
        L"FREIO", // MT_PAD_BRAKE
        L"EMBREAGEM", // MT_PAD_CLUTCH
        L"TECLADO NO ECRÃ", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"CONSOLA", // MT_OSK_SYSTEM
        L"MAIÚS", // MT_OSK_SHIFT
        L"ESPAÇO", // MT_OSK_SPACE
        L"APAGAR", // MT_OSK_DELETE
        L"VER", // MT_OSK_SHOW
        L"OCULTAR", // MT_OSK_HIDE
        L"ACEITAR", // MT_OSK_OK
        L"CANCELAR", // MT_OSK_CANCEL
        L"TECLADO DA CONSOLA", // MT_OSK_USE_CONSOLE
        L"A: ESCREVER   X: APAGAR   Y: ESPAÇO   LB/RB: PÁGINA", // MT_OSK_HELP1
        L"LT/RT: CURSOR   L3: MAIÚS   R3: IDIOMA   START: ACEITAR   B: CANCELAR", // MT_OSK_HELP2
        L"MANTÉM A NUMA LETRA PARA OS ACENTOS", // MT_OSK_HOLD
        L"NÃO CABE MAIS NADA", // MT_OSK_FULL
        L"AQUI SÓ LETRAS SEM ACENTOS, NÚMEROS E SÍMBOLOS", // MT_OSK_BASIC
        L"MÍNIMO DE CARACTERES: %d", // MT_OSK_SHORT
        L"COMANDO DESLIGADO: TECLADO FECHADO", // MT_OSK_LOST
        L"O GUIA ABRIU-SE: TECLADO FECHADO", // MT_OSK_GUIDE
        L"O TECLADO FALHOU: A USAR O DA CONSOLA", // MT_OSK_FAIL
        L"PERFIS POR JOGO", // MT_PROF_TITLE
        L"USAR PERFIS", // MT_PROF_ENABLE
        L"AVISO AO MUDAR", // MT_PROF_NOTICE
        L"PERFIL NOVO", // MT_PROF_NEW
        L"ESCREVER O TITLE ID", // MT_PROF_TYPE_ID
        L"Os 8 caracteres do title ID: 0-9 e A-F.", // MT_PROF_ID_HINT
        L"NOME", // MT_PROF_NAME
        L"O nome do jogo, para o reconhecer na lista.", // MT_PROF_NAME_HINT
        L"COPIAR", // MT_PROF_COPY
        L"[Y DE NOVO]", // MT_PROF_SURE_Y
        L"JÁ TEM", // MT_PROF_HAS
        L"DANIFICADO", // MT_PROF_BAD
        L"Ficheiro danificado: o jogo usa os ajustes globais. Apague-o e crie-o de novo.", // MT_PROF_DAMAGED
        L"O PERFIL ESTÁ CHEIO. Nada foi mudado.", // MT_PROF_FULL
        L"Ainda não muda nada.", // MT_PROF_NOTHING
        L"Linhas ignoradas: %u", // MT_PROF_IGNORED
        L"Um perfil guarda só o que muda num jogo. O resto fica como nos ajustes globais.", // MT_PROF_LIST_HINT
        L"É aplicado ao abrir o jogo e retirado ao sair dele.", // MT_PROF_PRIORITY
        L"Escolha o jogo do perfil novo. Se já tiver um, ele é aberto.", // MT_PROF_PICK
        L"Escolha o jogo que recebe a cópia. Se já tiver um perfil, é substituído.", // MT_PROF_PICK_COPY
        L"O último jogo aberto está em cima. Se faltar o seu, abra-o uma vez ou escreva o ID.", // MT_PROF_PICK_HINT
        L"APLICA-SE A", // MT_PROF_SECTION
        L"TODOS OS COMANDOS", // MT_PROF_ALL_PADS
        L"GLOBAL", // MT_PROF_GLOBAL
        L"BOTÃO %s", // MT_PROF_BUTTON
        L"CURVA", // MT_PROF_CURVE
        L"LINEAR", // MT_PROF_LINEAR
        L"SUAVE", // MT_PROF_SOFT
        L"RÁPIDA", // MT_PROF_FAST
        L"INVERTER %s", // MT_PROF_INVERT
        L"COMEÇA EM", // MT_PROF_TRIG_START
        L"A FUNDO EM", // MT_PROF_FULL_PRESS
        L"CURVA DO RATO", // MT_PROF_MOUSE_CURVE
        L"TECLA PARA %s", // MT_PROF_KEY
        L"TECLA 2 PARA %s", // MT_PROF_KEY2
        L"BOTÃO DO RATO PARA %s", // MT_PROF_MOUSE
        L"TESTAR", // MT_PROF_TEST
        L"TESTE: pressione o que quiser e veja o que o jogo recebe. Mantenha B um segundo para acabar.", // MT_PROF_TEST_HINT
        L"Esquerda e direita mudam o valor. X volta ao global. Guarda-se sozinho.", // MT_PROF_EDIT_HINT
        L"O teclado e o rato não têm pré-visualização: teste-os no jogo. O mapeamento deve estar ligado em TECLADO E RATO.", // MT_PROF_KBM_NOTE
        L"EMPARELHAR COMANDO BLUETOOTH", // MT_HUB_WIZ_BT
        L"LIGAR AO WI-FI", // MT_HUB_WIZ_WIFI
        L"PASSO %d DE %d: %s", // MT_WZ_STEP
        L"ADAPTADOR", // MT_WZ_S_ADAPTER
        L"TIPO DE COMANDO", // MT_WZ_S_TYPE
        L"MODO DE EMPARELHAR", // MT_WZ_S_HOWTO
        L"PROCURA", // MT_WZ_S_SEARCH
        L"ESCOLHER E LIGAR", // MT_WZ_S_PICK
        L"TESTE", // MT_WZ_S_TEST
        L"CONCLUÍDO", // MT_WZ_S_DONE
        L"SE FALHAR", // MT_WZ_S_HELP
        L"REDE", // MT_WZ_S_NETWORK
        L"LIGAÇÃO", // MT_WZ_S_CONNECT
        L"CONTINUAR", // MT_WZ_CONTINUE
        L"REPETIR", // MT_WZ_RETRY
        L"CONCLUIR", // MT_WZ_FINISH
        L"O plugin AnyLink não está ativo. Abre as Definições e escolhe Instalar ou reparar.", // MT_WZ_NO_PLUGIN
        L"Nenhum adaptador Bluetooth encontrado. Liga um adaptador USB à consola e espera uns segundos.", // MT_WZ_BT_NONE
        L"Falta um ficheiro de firmware do adaptador: %s. Instala-o em Definições > Firmware ou copia-o para Apps\\AnyLink 360\\firmware. Depois desliga e volta a ligar o adaptador.", // MT_WZ_BT_FW
        L"O firmware do AIC8800 falta ou está danificado (%s). Copia a pasta firmware\\aic8800 do pacote AnyLink para Apps\\AnyLink 360\\firmware e volta a ligar o adaptador.", // MT_WZ_BT_FW_AIC
        L"O firmware não carregou (%s). Desliga o adaptador, volta a ligá-lo e vê o registo em Diagnóstico.", // MT_WZ_BT_FW_FAIL
        L"O adaptador está a iniciar. Espera uns segundos. Se não mudar, desliga-o e volta a ligá-lo.", // MT_WZ_BT_LOADING
        L"O adaptador está ocupado com áudio Bluetooth e não pode procurar. Prime X para desligar o áudio. Os teus comandos continuam ligados.", // MT_WZ_BT_AUDIO
        L"O adaptador está ocupado a procurar. Espera que termine.", // MT_WZ_BT_BUSY
        L"O adaptador está pronto.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"OUTRO COMANDO BLUETOOTH", // MT_WZ_T_OTHER
        L"SÓ CABO OU RECETOR", // MT_WZ_T_CABLE
        L"Desliga o cabo. Se estiver ligado, mantém PS até se apagar. Depois mantém SHARE e PS até a barra de luz piscar depressa.", // MT_WZ_HOW_DS4
        L"Desliga o cabo e o comando. Mantém CREATE (acima do painel tátil, à esquerda) e PS até a barra de luz piscar.", // MT_WZ_HOW_DS5
        L"Desliga o cabo. Mantém o botão pequeno SYNC no topo, junto à porta USB, até as luzes de baixo começarem a mover-se. Não aparece no desenho.", // MT_WZ_HOW_SWITCH
        L"Separa o Joy-Con. Mantém o botão pequeno SYNC na calha até as luzes começarem a mover-se. Emparelha um Joy-Con de cada vez. Não aparece no desenho.", // MT_WZ_HOW_JOYCON
        L"Prime o botão vermelho SYNC: no Wii Remote está sob a tampa das pilhas; no Wii U Pro, atrás. Usa SYNC e não 1 + 2: o AnyLink emparelha com SYNC. As luzes piscam enquanto é visível.", // MT_WZ_HOW_WII
        L"Só servem os modelos com Bluetooth. Liga-o com o botão Xbox e mantém o botão de emparelhar no topo até o botão Xbox piscar depressa. Liga-se sozinho.", // MT_WZ_HOW_XBOX
        L"Primeiro liga-o à consola com o cabo USB e espera uns segundos: o AnyLink grava nele o endereço do adaptador. Depois tira o cabo e prime PS. Liga-se sozinho.", // MT_WZ_HOW_DS3
        L"O modo depende do modelo: consulta o manual. Em muitos: liga-o com START + B (Android) ou START + Y (Switch) e mantém o botão de emparelhar 3 segundos até as luzes correrem.", // MT_WZ_HOW_8BITDO
        L"Consulta o manual do comando para o pôr em modo de emparelhamento (visível) e continua.", // MT_WZ_HOW_OTHER
        L"Estes não se emparelham aqui: comandos Xbox 360 (sem fios da consola ou cabo); Xbox One sem Bluetooth (cabo USB ou Xbox Wireless Adapter); comandos de 2,4 GHz (o seu recetor USB); GameCube (adaptador USB).", // MT_WZ_HOW_CABLE
        L"A procurar. Mantém o comando em modo de emparelhar.", // MT_WZ_BT_SEARCHING
        L"À espera que o comando se ligue. Depois prime um dos seus botões.", // MT_WZ_BT_WAITING
        L"A ligar a %s. Mantém o comando perto.", // MT_WZ_BT_CONNECTING
        L"Prime todos os botões e move os sticks. Mantém B 1 segundo para terminar.", // MT_WZ_BT_TEST
        L"Escolhe o teu comando e prime A.", // MT_WZ_BT_PICK
        L"EMPARELHADO", // MT_WZ_BT_PAIRED
        L"Escolhe o emparelhamento a apagar. Nada é apagado sem confirmares.", // MT_WZ_BT_PICK_OLD
        L"Não há emparelhamentos guardados.", // MT_WZ_BT_NO_SAVED
        L"Apagar o emparelhamento de %s? Terás de o emparelhar outra vez.", // MT_WZ_BT_CONFIRM
        L"SIM, APAGAR", // MT_WZ_BT_DELETE
        L"Comando emparelhado e guardado. Da próxima vez basta ligá-lo.", // MT_WZ_BT_SAVED
        L"O comando está ligado. Se não voltar a ligar quando o acenderes, repete o assistente.", // MT_WZ_BT_LINKED
        L"OUTRO COMANDO", // MT_WZ_BT_AGAIN
        L"Nenhum comando foi encontrado.", // MT_WZ_BT_FAIL_NONE
        L"O comando não chegou a ligar.", // MT_WZ_BT_FAIL_CONNECT
        L"O comando desligou-se durante o teste.", // MT_WZ_BT_FAIL_LOST
        L"- Aproxima-o do adaptador e afasta ou desliga outros comandos.", // MT_WZ_BT_TIP_NEAR
        L"- Reinicia o comando (vê o manual) e volta a pô-lo a emparelhar.", // MT_WZ_BT_TIP_RESET
        L"- Se já esteve emparelhado, apaga o emparelhamento antigo com Y.", // MT_WZ_BT_TIP_OLD
        L"APAGAR ANTIGOS", // MT_WZ_BT_OLD
        L"O Wi-Fi está desligado. Ao ativá-lo, o AnyLink usa um adaptador Wi-Fi USB compatível como rede da consola. Só tem efeito após reiniciar e podes desligá-lo no ecrã Wi-Fi.", // MT_WZ_W_OFF
        L"ATIVAR WI-FI", // MT_WZ_W_ENABLE
        L"O Wi-Fi está ativado. Reinicia a consola e volta a abrir este assistente.", // MT_WZ_W_RESTART
        L"Nenhum adaptador Wi-Fi USB compatível. O AnyLink não controla o Wi-Fi interno da consola: esse configura-se nas definições da Xbox 360.", // MT_WZ_W_NO_ADAPTER
        L"Nenhum driver funcionou com este adaptador. Volta a ligá-lo ou reinicia a consola. Também podes escolher o driver no ecrã Wi-Fi (Y).", // MT_WZ_W_NO_DRIVER
        L"O firmware do adaptador falta ou está danificado. Instala-o em Definições > Firmware e volta a ligar o adaptador.", // MT_WZ_W_FW
        L"O adaptador não responde. Desliga-o e volta a ligá-lo.", // MT_WZ_W_ERROR
        L"A consola tem pouca memória. O AnyLink tenta de novo sozinho; fechar o jogo ajuda.", // MT_WZ_W_MEMORY
        L"O adaptador está a iniciar. Espera uns segundos.", // MT_WZ_W_STARTING
        L"Adaptador %04X:%04X pronto, driver %s, firmware carregado.", // MT_WZ_W_READY
        L"Com um cabo de rede ligado, a consola continua a usar o cabo. O Wi-Fi é usado quando não há cabo.", // MT_WZ_W_PREFER_CABLE
        L"O Wi-Fi tem prioridade sobre o cabo de rede (net_prefer=wifi no config.ini).", // MT_WZ_W_PREFER_WIFI
        L"ECRÃ WI-FI", // MT_WZ_W_SCREEN
        L"Escolhe a tua rede e prime A.", // MT_WZ_W_PICK
        L"Rede: %s", // MT_WZ_W_JOINING
        L"Ligado à rede. A testar endereço (DHCP), nomes (DNS) e Internet.", // MT_WZ_W_TESTING
        L"Ligado e com Internet. A rede ficou guardada.", // MT_WZ_W_OK
        L"Ligado à rede, mas a consola está a usar o cabo e a Internet por Wi-Fi não foi testada. Tira o cabo e prime X.", // MT_WZ_W_CABLE
        L"Há endereço, mas o servidor de nomes (DNS) não responde. Verifica se o router tem Internet e o DNS da consola.", // MT_WZ_W_DNS
        L"O DNS responde, mas o servidor de teste não. A Internet pode funcionar: esse servidor pode estar em baixo ou bloqueado na tua rede.", // MT_WZ_W_NOREPLY
        L"A rede respondeu com outra página. Pode exigir início de sessão num navegador, o que a consola não consegue.", // MT_WZ_W_PORTAL
        L"A palavra-passe parece errada. Prime A para a escrever de novo.", // MT_WZ_W_KEY
        L"O sinal é fraco ou a rede deixou de responder. Aproxima o adaptador ou o router.", // MT_WZ_W_SIGNAL
        L"O router rejeitou a ligação (código %u). Vê os filtros e o limite de dispositivos.", // MT_WZ_W_REJECTED
        L"Ligado à rede, mas o router não deu endereço (DHCP). Reinicia o router ou vê o limite de dispositivos.", // MT_WZ_W_DHCP
        L"O adaptador parou ou foi desligado.", // MT_WZ_W_LOST
        L"A rede não ligou a tempo. Tenta de novo mais perto do router.", // MT_WZ_W_TIMEOUT
        L"GUARDAR REDE", // MT_WZ_W_KEEP
        L"DESCARTAR", // MT_WZ_W_DISCARD
        L"BACKUP E RESTAURAÇÃO", // MT_BK_TITLE
        L"Guarda os teus ajustes do AnyLink num ficheiro e recupera-os depois, nesta consola ou noutra.", // MT_BK_INTRO
        L"CRIAR UM BACKUP", // MT_BK_NEW
        L"RESTAURAR UM BACKUP", // MT_BK_RESTORE
        L"Há uma restauração à espera. É aplicada ao reiniciar a consola. O que mudares antes pode perder-se.", // MT_BK_PENDING
        L"REMOVER A RESTAURAÇÃO EM ESPERA", // MT_BK_DROP
        L"Guardar em", // MT_BK_WHERE
        L"Palavras-passe e emparelhamentos", // MT_BK_SECRETS
        L"NÃO se guardam as palavras-passe Wi-Fi nem os emparelhamentos dos comandos. Os nomes das redes e dos comandos sim.", // MT_BK_NO_SECRETS
        L"As palavras-passe e os emparelhamentos são guardados cifrados com uma frase escolhida por ti. Se a esqueceres, ninguém os recupera.", // MT_BK_WITH_SECRETS
        L"CRIAR", // MT_BK_CREATE
        L"FRASE DO BACKUP", // MT_BK_PHRASE
        L"ESCREVE A FRASE OUTRA VEZ", // MT_BK_PHRASE_AGAIN
        L"Pelo menos 8 caracteres. Várias palavras sem relação são melhores do que uma palavra-passe curta.", // MT_BK_PHRASE_HINT
        L"A frase precisa de pelo menos 8 caracteres.", // MT_BK_PHRASE_SHORT
        L"As duas frases não são iguais. Nada foi guardado.", // MT_BK_PHRASE_DIFF
        L"A trabalhar. Não retires a unidade.", // MT_BK_WORKING
        L"Backup guardado em:", // MT_BK_DONE
        L"Não inclui palavras-passe nem emparelhamentos.", // MT_BK_DONE_PLAIN
        L"As palavras-passe e os emparelhamentos vão cifrados. Guarda a frase: o AnyLink não a conserva.", // MT_BK_DONE_SEALED
        L"Linhas que o AnyLink não reconhece e ficaram de fora, caso sejam privadas: %u", // MT_BK_OMITTED
        L"Linhas que o AnyLink não reconhece, guardadas só na parte cifrada quando é possível: %u", // MT_BK_OMITTED_SEALED
        L"Não há backups. O AnyLink procura-os em %s de cada unidade.", // MT_BK_EMPTY
        L"Escolhe um backup. Os marcados (auto) foram feitos antes de uma restauração.", // MT_BK_PICK
        L"auto", // MT_BK_AUTO
        L"Não inclui palavras-passe nem emparelhamentos. Os que tens agora ficam.", // MT_BK_HAS_PLAIN
        L"Inclui palavras-passe e emparelhamentos cifrados. Sem a frase podes restaurar o resto.", // MT_BK_HAS_SEALED
        L"Dispositivos emparelhados: %s", // MT_BK_PADS
        L"Ajustes", // MT_BK_I_SETTINGS
        L"Redes Wi-Fi", // MT_BK_I_WIFI
        L"Perfis por jogo", // MT_BK_I_PROFILES
        L"Mapeamentos de comandos", // MT_BK_I_MAPPINGS
        L"Emparelhamentos Bluetooth", // MT_BK_I_PAIRING
        L"ESCREVER A FRASE", // MT_BK_ENTER_PHRASE
        L"RESTAURAR O QUE ESTÁ ATIVO", // MT_BK_APPLY
        L"Ativa pelo menos uma parte.", // MT_BK_NONE_MARKED
        L"Foi feito por um AnyLink mais recente. Algum ajuste pode não servir aqui.", // MT_BK_W_NEWER
        L"Traz coisas que esta versão não conhece. Os ajustes desconhecidos ficam tal como estão; os ficheiros desconhecidos são ignorados.", // MT_BK_W_UNKNOWN
        L"O tipo de consola ou o dashboard são outros. Ficam os desta consola.", // MT_BK_W_CONSOLE
        L"Os emparelhamentos são de outro adaptador Bluetooth. Será preciso voltar a emparelhar esses comandos.", // MT_BK_W_ADAPTER
        L"Redes que voltarão a pedir a palavra-passe: %u", // MT_BK_W_NO_KEY
        L"Não cabe tudo. O que já tens fica e algo do backup é deixado de fora.", // MT_BK_W_FULL
        L"Antes copiam-se os teus ajustes atuais para outro ficheiro na unidade do AnyLink. A restauração é aplicada ao reiniciar a consola: até lá nada muda, e o que mudares agora pode perder-se.", // MT_BK_CONFIRM
        L"Essa cópia não inclui palavras-passe nem emparelhamentos. Esta restauração não os apaga.", // MT_BK_CONFIRM_PLAIN
        L"Nessa cópia, as palavras-passe e os emparelhamentos vão cifrados com a mesma frase.", // MT_BK_CONFIRM_SEALED
        L"RESTAURAR", // MT_BK_PREPARE
        L"Pronto. Reinicia a consola para o aplicar. Se depois algo não estiver bem, restaura o backup marcado (auto).", // MT_BK_READY
        L"MAIS TARDE", // MT_BK_LATER
        L"REMOVER", // MT_BK_REMOVE
        L"Cancelado. Nada foi alterado.", // MT_BK_E_CANCEL
        L"Já está tudo igual. Não há nada para restaurar.", // MT_BK_E_NOTHING
        L"Não foi possível ler os ajustes atuais do AnyLink. Nada foi alterado.", // MT_BK_E_READ
        L"A unidade não está ou não deixa escrever. Verifica-a e tenta outra vez.", // MT_BK_E_DRIVE
        L"Não há espaço livre na unidade. Nada foi alterado.", // MT_BK_E_SPACE
        L"Não foi possível escrever. A unidade pode estar cheia, protegida ou retirada. Os teus ajustes não mudaram.", // MT_BK_E_WRITE
        L"A consola não deu números aleatórios, por isso nada foi cifrado nem guardado.", // MT_BK_E_RANDOM
        L"É demasiado grande para um backup.", // MT_BK_E_BIG
        L"A frase não está certa ou a parte cifrada foi alterada. Nada cifrado foi restaurado.", // MT_BK_E_PHRASE
        L"Este backup está danificado. Nada foi alterado.", // MT_BK_E_DAMAGED
        L"Este backup precisa de um AnyLink mais recente. Atualiza e tenta outra vez.", // MT_BK_E_NEWER
        L"Este ficheiro não é um backup do AnyLink.", // MT_BK_E_OTHER
        L"O AnyLink está a ser instalado ou atualizado. Termina isso primeiro e tenta outra vez.", // MT_BK_E_BUSY
        L"Internet do telemóvel por USB", // MT_TETHER
        L"Usa os dados ou o Wi-Fi de um telemóvel Android. Ativa a partilha USB no telemóvel com a consola já ligada. Experimental.", // MT_TETHER_HINT
        L"Reinicia a consola para aplicar. Não funciona em modo seguro nem em modo Cloud.", // MT_TETHER_RESTART
        L"Sem telemóvel. Liga-o e ativa a partilha USB.", // MT_TETHER_NONE
        L"Telemóvel encontrado, a iniciar...", // MT_TETHER_STARTING
        L"Ligado através do telemóvel.", // MT_TETHER_CONNECTED
        L"O telemóvel responde, mas diz que não tem ligação.", // MT_TETHER_NO_DATA
        L"O Wi-Fi está em uso e tem prioridade.", // MT_TETHER_WAIT_WIFI
        L"O telemóvel não arrancou. Desliga e liga a partilha USB.", // MT_TETHER_ERROR
        L"Falta memória. Tenta de novo sozinho.", // MT_TETHER_LOW_MEMORY
        L"Não disponível nesta consola ou neste arranque.", // MT_TETHER_UNAVAILABLE
        L"DISPOSITIVO NOVO, SEM TABELA", // MT_NEWDEV
        L"Este arranque: normal.", // MT_CG_NOW_NORMAL
        L"Este arranque: modo Cloud", // MT_CG_NOW_CLOUD
        L"Modo Cloud", // MT_CG_MODE
        L"UMA VEZ", // MT_CG_ONCE
        L"SEMPRE", // MT_CG_ALWAYS
        L"Funciona todo o AnyLink, mas os jogos do GodStix e do NexusPlay podem não abrir ou congelar a consola.", // MT_CG_H_OFF
        L"O próximo arranque é para jogar na nuvem. O seguinte volta a ser normal sem mexer em nada.", // MT_CG_H_ONCE
        L"Todos os arranques são para jogar na nuvem até mudares aqui.", // MT_CG_H_ALWAYS
        L"No modo Cloud não há som do jogo em auscultadores Bluetooth ou USB, nem AmpJack, nem Wi-Fi USB, nem painel do Guia, e os comandos que não são Xbox não chegam ao jogo.", // MT_CG_LOSES
        L"As mudanças contam a partir do próximo arranque. Ao acabar um jogo da nuvem não voltes ao dashboard: desliga a consola por completo. Sair do jogo pode acabar em luz vermelha.", // MT_CG_AFTER
        L"Teste: iniciar também", // MT_CG_TEST
        L"NADA", // MT_CG_T_NONE
        L"PATCHES USB", // MT_CG_T_KERNEL
        L"COMANDOS", // MT_CG_T_PADS
        L"PAINEL GUIA", // MT_CG_T_GUIDE
        L"Para jogar, deixa em NADA. Serve para saber que parte do AnyLink atrapalha: o modo Cloud arranca com esta parte a mais. Se o jogo não abrir ou a consola congelar, desliga-a e anota qual era.", // MT_CG_TEST_HELP
        L"A LIGAR", // MT_BT_ST_CONNECTING
        L"A DESLIGAR", // MT_BT_ST_CLOSING
        L"FALHOU", // MT_BT_ST_FAILED
        L"Prima o botão do comando", // MT_BT_PRESS_PAD
        L"FORMATO DO ECRÃ", // MT_CFG_SCREEN_SHAPE
        L"TAMANHO DO TEXTO", // MT_CFG_TEXT_SIZE
        L"NORMAL", // MT_TEXT_NORMAL
        L"GRANDE", // MT_TEXT_LARGE
        L"Vê-se bem? Se não confirmar, volta ao anterior em %u s.", // MT_SCREEN_ASK
        L"MANTER", // MT_SCREEN_KEEP
        L"DEFINIÇÃO DE ECRÃ ANTERIOR REPOSTA", // MT_SCREEN_REVERTED
        L"REINICIAR DISPOSITIVOS", // MT_DV_TITLE
        L"TODOS", // MT_DV_ALL
        L"ÁUDIO USB", // MT_DV_AUDIO
        L"COMANDOS USB", // MT_DV_PADS
        L"ESPERA", // MT_DV_WAIT
        L"NÃO HÁ", // MT_DV_ABSENT
        L"PRONTO", // MT_DV_READY
        L"PARTILHADO", // MT_DV_SHARED
        L"SEM RESPOSTA", // MT_DV_NO_ANSWER
        L"Reinicia os dispositivos USB que o AnyLink 360 controla, sem os desligar da porta. Nunca toca em pens USB, hubs nem comandos de Xbox 360 e Xbox One.", // MT_DV_HELP
        L"Um dispositivo não voltou. A consola não consegue cortar a corrente de uma porta USB: desliga-a, retira o dispositivo 10 segundos, volta a ligá-lo e liga a consola.", // MT_DV_POWER
        L"Reiniciar agora? O som, a rede ou os comandos podem parar até meio minuto. Voltam sozinhos.", // MT_DV_ASK
        L"O comando que estás a usar depende disto e vai desligar-se. Se não voltar, carrega no botão dele.", // MT_DV_ASK_PAD
        L"NÃO", // MT_DV_NO
        L"SIM", // MT_DV_YES
        L"A reiniciar. Podes sair deste ecrã: termina sozinho.", // MT_DV_RUNNING
        L"Não é possível no modo Cloud nem durante um jogo na nuvem.", // MT_DV_CLOUD
        L"Há uma atualização a ser transferida ou copiada. Tenta quando terminar.", // MT_DV_UPDATE
        L"A consola ainda está a arrancar. Tenta daqui a uns segundos.", // MT_DV_BOOT
        L"PARTILHADO: uma parte desse dispositivo não é do AnyLink 360, por exemplo uma pen USB. Não foi tocado.", // MT_DV_SHARED_HELP
        L"A fechar os dispositivos. A consola reinicia já.", // MT_DV_CLOSING
        L"SONS DO MANAGER", // MT_CFG_SOUNDS
        L"VOLUME DOS SONS", // MT_CFG_SOUND_VOLUME
        L"PLUGINS DA CONSOLA", // MT_PL_TITLE
        L"CARREGADO", // MT_PL_LOADED
        L"DESATIVADO", // MT_PL_OFF
        L"SEM FICHEIRO", // MT_PL_MISSING
        L"O %s lê este ficheiro ao ligar.", // MT_PL_READS
        L"Não é usado: antes é lido %s.", // MT_PL_SHADOW
        L"Não há nenhum launch.ini nem pploader.ini no disco, nos USB ou nas memórias. Se o teu está num USB, liga-o e volta a abrir este ecrã.", // MT_PL_NONE
        L"A desativa o plugin escolhido ou volta a ativá-lo. O ficheiro não é apagado.", // MT_PL_HELP
        L"Desativar este plugin? Fica nesta lista para o voltares a ativar e é guardada uma cópia do ini como .anylink.bak. Aplica-se ao reiniciar.", // MT_PL_ASK_OFF
        L"Voltar a ativar este plugin? Regressa ao seu slot ou, se estiver ocupado, ao primeiro livre. Aplica-se ao reiniciar.", // MT_PL_ASK_ON
        L"É o AnyLink. Ao reiniciar, os seus comandos, Bluetooth e rede deixam de funcionar: tem à mão um comando Xbox 360. Para o voltares a ativar, abre este Manager e entra neste ecrã.", // MT_PL_ASK_SELF
        L"SIM, DESATIVAR", // MT_PL_YES_OFF
        L"SIM, ATIVAR", // MT_PL_YES_ON
        L"Guardado. Aplica-se ao reiniciar a consola.", // MT_PL_DONE
        L"Com ABadAvatar ou XeUnshackle, repete o exploit depois de reiniciar.", // MT_PL_RERUN
        L"Este launch.ini está na memória flash da consola e o AnyLink não escreve aí. Altera-o com o DashLaunch.", // MT_PL_FLASH
        L"O ficheiro mudou desde que foi lido. Nada foi alterado; vê a lista e repete.", // MT_PL_E_CHANGED
        L"Os 5 slots estão ocupados. Desativa antes outro plugin.", // MT_PL_E_FULL
        L"Este ini não pode ser lido ou editado com segurança: danificado, em UTF-16 ou com mais de 16 KB. Nada foi alterado.", // MT_PL_E_READ
        L"Não foi possível guardar a alteração. Verifica se a unidade tem espaço e não está protegida contra escrita.", // MT_PL_E_WRITE
        L"A data da consola está desajustada (ex. 2005). Prime Y no Teste de velocidade para sincronizar o relógio.", // MT_M_TLS_CLOCK_BAD
        L"SINCRONIZAR RELÓGIO", // MT_CLOCK_SYNC_BTN
        L"A SINCRONIZAR RELÓGIO...", // MT_CLOCK_SYNCING
        L"RELÓGIO SINCRONIZADO", // MT_CLOCK_SYNC_OK
        L"ERRO AO SINCRONIZAR RELÓGIO", // MT_CLOCK_SYNC_FAIL
        L"DASHBOARD AO SAIR", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- FR
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"AUDIO BLUETOOTH", // MT_HUB_AUDIO_BT
        L"AUDIO USB", // MT_HUB_AUDIO_USB
        L"MANETTES ET PÉRIPHÉRIQUES", // MT_HUB_CONTROLS
        L"DIAGNOSTIC", // MT_HUB_DIAG
        L"CONFIGURATION", // MT_HUB_CONFIG
        L"LANGUE", // MT_LANGUAGE
        L"CAPTURE HID USB", // MT_CTRL_CAPTURE
        L"BATTERIE", // MT_CTRL_BATTERY
        L"MANETTE VIRTUELLE XINPUT", // MT_CTRL_VIRTUAL
        L"HID GÉNÉRIQUE (EXP.)", // MT_CTRL_GENERIC
        L"CLAVIER / SOURIS", // MT_CTRL_KBM
        L"TESTEUR MANETTE / VIBRATION", // MT_CTRL_TEST
        L"REMAPPER LES BOUTONS", // MT_CTRL_REMAP
        L"ON", // MT_ON
        L"OFF", // MT_OFF
        L"AUTO", // MT_DEFAULT
        L"AUCUN", // MT_NONE
        L"ACTIVÉE", // MT_ENABLED
        L"DÉSACTIVÉE", // MT_DISABLED
        L"NON COMMUNIQUÉ", // MT_NO_REPORT
        L"PAR CÂBLE", // MT_WIRED
        L"REMAPPER LES CONTRÔLES", // MT_REMAP_TITLE
        L"Appuyez sur le bouton à assigner...", // MT_REMAP_WAIT
        L"Assigné", // MT_REMAP_DONE
        L"Aucun bouton détecté (délai dépassé)", // MT_REMAP_TIMEOUT
        L"RÉINITIALISER AUTO", // MT_REMAP_RESET
        L"SÉLECTIONNER", // MT_PROMPT_SELECT
        L"RETOUR", // MT_PROMPT_BACK
        L"CHANGER", // MT_PROMPT_CHANGE
        L"OUBLIER BT", // MT_PROMPT_FORGET
        L"CAPTURER", // MT_PROMPT_CAPTURE
        L"RÉINITIALISER", // MT_PROMPT_RESET
        L"RÉGLAGES ENREGISTRÉS", // MT_TOAST_SAVED
        L"RECONNECTEZ L'APPAREIL", // MT_TOAST_REPLUG
        L"REMAP RÉINITIALISÉ", // MT_TOAST_RESET
        L"CAPTURE HID DÉSACTIVÉE. Activez-la ligne 1 et reconnectez.", // MT_CAPTURE_OFF
        L"AUCUNE MANETTE HID CONNECTÉE (USB / BT)", // MT_NO_HID
        L"CONTRÔLE BLUETOOTH A2DP / HFP & AUDIO", // MT_HUB_SUBTITLE
        L"QUITTER", // MT_EXIT
        L"[APPUYEZ A]", // MT_PRESS_A
        L"PRÊT", // MT_READY
        L"INIT", // MT_INIT
        L"EN ATTENTE", // MT_WAITING
        L"ACTIF", // MT_ACTIVE
        L"LIBRE", // MT_FREE
        L"CONNECTÉ", // MT_CONNECTED
        L"INDISPONIBLE", // MT_UNAVAILABLE
        L"PLUGIN ACTIF: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"ALERTE: PLUGIN AnyLink360.xex NON DÉTECTÉ", // MT_PLUGIN_NOT_FOUND
        L"PLUGIN SUR DISQUE - REDÉMARREZ", // MT_PLUGIN_ON_DISK
        L"CHARGEZ AnyLink360.xex DANS DASHLAUNCH (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"APPUYEZ (A) POUR RÉESSAYER OU (B) RETOUR", // MT_PLUGIN_RETRY_HINT
        L"CHERCHER APPAREILS BT", // MT_BT_SCAN
        L"ARRÊTER RECHERCHE BT", // MT_BT_STOP_SCAN
        L"[RECHERCHE...]", // MT_BT_SCANNING
        L"DÉCONNECTER APPAREIL", // MT_BT_DISCONNECT
        L"OUBLIER L'APPAREIL", // MT_BT_FORGET
        L"CONNECTER", // MT_PROMPT_CONNECT
        L"DÉCONNECTER", // MT_PROMPT_DISCONNECT
        L"SORTIE AUDIO G/D & MICRO HFP", // MT_AUDIO_HDR
        L"VOLUME BLUETOOTH", // MT_AUDIO_VOL
        L"COUPER LE SON", // MT_AUDIO_MUTE
        L"MODE A2DP / HFP", // MT_AUDIO_PROFILE
        L"TONALITÉ 440 HZ", // MT_AUDIO_TONE
        L"SAUVER CONFIG.INI", // MT_AUDIO_SAVE
        L"PÉRIPHÉRIQUE USB", // MT_USB_DEVICE
        L"CANAUX USB", // MT_USB_CHANNELS
        L"VOLUME USB", // MT_USB_VOL
        L"MUET USB", // MT_USB_MUTE
        L"SORTIE AUDIO", // MT_USB_OUTPUT
        L"TESTER CANAUX", // MT_USB_TEST
        L"RAFRAÎCHIR LOG", // MT_DIAG_REFRESH
        L"DERNIÈRES LIGNES DE AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"SAUVEGARDER CONFIG", // MT_CFG_SAVE
        L"RECONNECTER DERNIER BT", // MT_CFG_RECONNECT
        L"OUBLIER LE BT ENREGISTRÉ", // MT_CFG_FORGET
        L"VÉRIFIER IPC", // MT_CFG_IPC
        L"THÈME / COULEUR", // MT_THEME
        L"QUITTER AU DASHBOARD", // MT_CFG_EXIT
        L"VERT", // MT_THEME_GREEN
        L"BLEU", // MT_THEME_BLUE
        L"ROUGE", // MT_THEME_RED
        L"ORANGE", // MT_THEME_ORANGE
        L"VIOLET", // MT_THEME_PURPLE
        L"TESTEUR DE MANETTE & VIBRATION", // MT_TESTER_TITLE
        L"MAINTENIR X: VIBRER  |  Y: EFFACER MIN/MAX  |  B: RETOUR", // MT_TESTER_HOLD_HINT
        L"VIBRATION DU JOUEUR CHOISI (0.7 S)", // MT_TESTER_VIB_TOAST
        L"AUCUNE MANETTE SUR CE PORT", // MT_TESTER_NO_PAD
        L"A = CAPTURER | GAUCHE/DROITE = CHANGER | X = RESET", // MT_REMAP_HINT
        L"DÉCONNECTER MANETTES BT", // MT_CTRL_DISCONNECT_PADS
        L"RÉINIT. MAPPAGE BOUTONS", // MT_CTRL_RESET_REMAP
        L"RÉINIT. USINE (TOUT + BT)", // MT_CFG_FACTORY_RESET
        L"DÉCONNEXION MANETTES BT...", // MT_TOAST_PADS_DISCONNECTED
        L"APPUYEZ ENCORE A POUR CONFIRMER RESET", // MT_TOAST_FACTORY_CONFIRM
        L"CONFIG USINE RÉINITIALISÉE - BT OUBLIÉS", // MT_TOAST_FACTORY_DONE
        L"DÉC. MANETTES", // MT_PROMPT_DISC_PADS
        L"APPAREIL OUBLIÉ ET EFFACÉ", // MT_TOAST_FORGOTTEN
        L"IMPOSSIBLE D'OUBLIER L'APPAREIL", // MT_TOAST_FORGET_FAIL
        L"APPAREIL ENREGISTRÉ OUBLIÉ (CONFIG PROPRE)", // MT_TOAST_FORGOTTEN_CONFIG
        L"ERREUR EN OUBLIANT L'APPAREIL", // MT_TOAST_FORGET_CONFIG_FAIL
        L"DÉCONNEXION APPAREIL BT...", // MT_TOAST_DISCONNECTING
        L"ARRÊT DU SCAN BT...", // MT_TOAST_STOP_SCAN
        L"RECHERCHE D'APPAREILS...", // MT_TOAST_SCANNING
        L"ADAPTATEUR BT NON PRÊT", // MT_TOAST_ADAPTER_NOT_READY
        L"DÉCONNEXION DU LIEN ACTIF...", // MT_TOAST_DISCONNECTING_LINK
        L"DÉMARRAGE DU LIEN ACL/AVDTP...", // MT_TOAST_CONNECTING_LINK
        L"IMPOSSIBLE DE DÉMARRER LA CONNEXION", // MT_TOAST_CONNECT_FAIL
        L"AUDIO MUET", // MT_TOAST_AUDIO_MUTED
        L"AUDIO RÉACTIVÉ", // MT_TOAST_AUDIO_UNMUTED
        L"MODE CHAT : HFP + MICRO (8KHZ SCO)", // MT_TOAST_PROFILE_CHAT
        L"MODE JEU : A2DP STÉRÉO (48KHZ)", // MT_TOAST_PROFILE_GAME
        L"TONALITÉ 440HZ ACTIVE", // MT_TOAST_TONE_ON
        L"TONALITÉ 440HZ ARRÊTÉE", // MT_TOAST_TONE_OFF
        L"AUDIO ET PROFIL ENREGISTRÉS DANS CONFIG.INI", // MT_TOAST_AUDIO_SAVED
        L"AUDIO USB : UTILISEZ UN DAC/CASQUE UAC1 ET RECONNECTEZ", // MT_TOAST_USB_DAC_HINT
        L"AUDIO USB MUET", // MT_TOAST_USB_MUTED
        L"AUDIO USB RÉACTIVÉ", // MT_TOAST_USB_UNMUTED
        L"TEST DES CANAUX USB (600 ms chacun)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI ENREGISTRÉ (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"CAPTURE HID ACTIVÉE : RECONNECTEZ LA MANETTE", // MT_TOAST_HID_ON
        L"CAPTURE HID DÉSACTIVÉE", // MT_TOAST_HID_OFF
        L"MANETTE VIRTUELLE XINPUT ACTIVÉE", // MT_TOAST_PAD_ON
        L"MANETTE VIRTUELLE XINPUT DÉSACTIVÉE", // MT_TOAST_PAD_OFF
        L"HID GÉNÉRIQUE ON : RECONNECTEZ LA MANETTE", // MT_TOAST_GENERIC_ON
        L"HID GÉNÉRIQUE OFF", // MT_TOAST_GENERIC_OFF
        L"CLAVIER/SOURIS HID ON : RECONNECTEZ (EXPÉRIMENTAL)", // MT_TOAST_KBM_ON
        L"CLAVIER/SOURIS HID OFF", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG MIS À JOUR", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI ENREGISTRÉ", // MT_TOAST_CONFIG_SAVED
        L"RECONNEXION DU DERNIER APPAREIL...", // MT_TOAST_RECONNECTING
        L"AUCUN APPAREIL PRÉCÉDENT DANS CONFIG.INI", // MT_TOAST_NO_PREV
        L"IPC v3.1 ACTIVE (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"PLUGIN NON DÉTECTÉ", // MT_TOAST_PLUGIN_MISSING
        L"CONNECTÉ (INITIALISATION...)  %04X:%04X", // MT_DEV_INIT_FORMAT
        L"NON DÉTECTÉ - CONNECTEZ UN DAC/CASQUE UAC1", // MT_DEV_NOT_DETECTED
        L"AUCUNE ERREUR", // MT_NO_ERRORS
        L"[AUCUNE MANETTE]", // MT_PAD_NONE
        L"MANETTE", // MT_TAG_PAD
        L"CLAVIER", // MT_TAG_KEYBOARD
        L"SOURIS", // MT_TAG_MOUSE
        L"[Audio] ", // MT_TAG_AUDIO
        L"CONNEXION ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL CONNECTÉ", // MT_STATE_ACL_CONNECTED
        L"AUDIO A2DP ACTIF", // MT_STATUS_A2DP_ACTIVE
        L"ERREUR DE LIEN", // MT_STATUS_LINK_ERROR
        L"AUTO USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"BT SEUL", // MT_ROUTE_BT_ONLY
        L"USB SEUL", // MT_ROUTE_USB_ONLY
        L"AUDIO USB DÉSACTIVÉ (usb_audio_enabled=0 dans config.ini)", // MT_USB_AUDIO_DISABLED
        L"AnyLink360.log INTROUVABLE DANS Apps\\AnyLink 360", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u APPAREILS", // MT_DEVICES_FORMAT
        L"REMAP GUIDÉ (ASSISTANT)", // MT_REMAP_WIZARD
        L"INVERSER A / B", // MT_REMAP_SWAP_AB
        L"ASSISTANT DÉMARRÉ", // MT_WIZ_START
        L"ÉTAPE IGNORÉE", // MT_WIZ_SKIP
        L"REMAP GUIDÉ TERMINÉ", // MT_WIZ_DONE
        L"X = IGNORER", // MT_WIZ_SKIP_NOW
        L"RESTE %u S", // MT_WIZ_SECONDS
        L"STICK GAUCHE: DROITE", // MT_AXIS_LX
        L"STICK GAUCHE: HAUT", // MT_AXIS_LY
        L"STICK DROIT: DROITE", // MT_AXIS_RX
        L"STICK DROIT: HAUT", // MT_AXIS_RY
        L"A / B INVERSÉS", // MT_TOAST_SWAP_AB_ON
        L"A / B RESTAURÉS", // MT_TOAST_SWAP_AB_OFF
        L"REMAP GUIDÉ ANNULÉ", // MT_WIZ_CANCELLED
        L"EN ATTENTE", // MT_STATE_IDLE
        L"OUVERTURE L2CAP...", // MT_STATE_OPENING_L2CAP
        L"NÉGOCIATION AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"VOIX HFP/SCO ACTIVE", // MT_STATE_HFP_ACTIVE
        L"INCONNU", // MT_STATE_UNKNOWN
        L"ADAPTATEUR : %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"VOL/MUTE/MODE", // MT_CFG_SAVE_HINT
        L"[DÉMARRAGE]", // MT_STATE_STARTING
        L"REPOS", // MT_STATE_NEUTRAL
        L"COMPOSITE", // MT_TAG_COMPOSITE
        L"MODE AVANCÉ", // MT_ADVANCED_MODE
        L"MODE AVANCÉ ACTIVÉ", // MT_ADVANCED_ON
        L"MODE AVANCÉ DÉSACTIVÉ", // MT_ADVANCED_OFF
        L"CONNECTEZ UNE MANETTE (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"CLAVIER ET SOURIS", // MT_KBM_TITLE
        L"ACTIVER CLAVIER / SOURIS", // MT_KBM_ENABLE
        L"SENSIBILITÉ SOURIS", // MT_KBM_SENS
        L"ZONE MORTE SOURIS", // MT_KBM_DEAD
        L"INVERSER AXE Y", // MT_KBM_INVERT
        L"REMAPPER CLAVIER", // MT_KBM_REMAP_KEYS
        L"REMAPPER SOURIS", // MT_KBM_REMAP_MOUSE
        L"RÉINITIALISER CLAVIER / SOURIS", // MT_KBM_RESET
        L"APPUYEZ SUR UNE TOUCHE...", // MT_KBM_PRESS_KEY
        L"APPUYEZ SUR UN BOUTON...", // MT_KBM_PRESS_MOUSE
        L"MAPPEUR CLAVIER/SOURIS ON (RECONNECTEZ SI BESOIN)", // MT_KBM_MAP_ON
        L"MAPPEUR CLAVIER/SOURIS OFF", // MT_KBM_MAP_OFF
        L"TEST DES STICKS", // MT_ANALOG_TITLE
        L"STICK GAUCHE", // MT_ANALOG_LEFT
        L"STICK DROIT", // MT_ANALOG_RIGHT
        L"BOUGEZ LES STICKS ET GÂCHETTES", // MT_ANALOG_HINT
        L"ZONE MORTE", // MT_ANALOG_DZ
        L"DEDANS", // MT_ANALOG_INSIDE
        L"DEHORS", // MT_ANALOG_OUTSIDE
        L"SUIVEZ LE POINT (TEST CIRCULAIRE)", // MT_ANALOG_FOLLOW
        L"GALERIE DE MANETTES", // MT_LAYOUTS_TITLE
        L"GAUCHE/DROITE OU A : CHANGER", // MT_LAYOUTS_HINT
        L"BOUTON IGNORÉ (OFF)", // MT_REMAP_TARGET_OFF
        L"BOUTON RÉINITIALISÉ (AUTO)", // MT_REMAP_TARGET_AUTO
        L"EXCEPTION SUPPRIMÉE", // MT_EXC_REMOVED
        L"TITRE EXCLU (ÉMULATION OFF)", // MT_EXC_ADDED
        L"LISTE MISE À JOUR", // MT_LIST_UPDATED
        L"MAINTENEZ START+BACK 2S : ANNULER  |  8S : IGNORER", // MT_WIZ_HOLD_CANCEL
        L"AUDIO USB DS4/PS5", // MT_DS4_AUDIO
        L"STICK GAUCHE -> CROIX (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"STICK GAUCHE -> CROIX ON", // MT_TOAST_LS_DPAD_ON
        L"STICK GAUCHE -> CROIX OFF", // MT_TOAST_LS_DPAD_OFF
        L"ASSISTANT / INSTALLATEUR COMPLET", // MT_INST_MENU_ITEM
        L"INSTALLATEUR ANYLINK 360 v6.1", // MT_INST_TITLE
        L"1/5  CHOISIR LA LANGUE", // MT_INST_STEP_LANG
        L"2/5  TYPE DE CONSOLE / HACK", // MT_INST_STEP_HACK
        L"3/5  SOURCE ET OPTIONS", // MT_INST_STEP_OPTS
        L"4/5  SLOTS DASHLAUNCH", // MT_INST_STEP_SLOTS
        L"5/5  INSTALLATION ANYLINK 360", // MT_INST_STEP_RUN
        L"Choisissez votre langue pour commencer (direct).", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini sur Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini sur Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Expérimental)", // MT_INST_HACK_PP
        L"SOURCE DES FICHIERS", // MT_INST_SRC
        L"GITHUB (EN LIGNE)", // MT_INST_SRC_ONLINE
        L"FICHIERS LOCAUX (HORS LIGNE)", // MT_INST_SRC_LOCAL
        L"DISQUE CIBLE", // MT_INST_DRIVE
        L"ACTIVER USB ETHERNET (1G / 100M)", // MT_INST_USB_ETH
        L"SLOT DU PLUGIN", // MT_INST_SLOT_LABEL
        L"AUTO (PREMIER LIBRE)", // MT_INST_SLOT_AUTO
        L"RETIRER LES PLUGINS COCHÉS", // MT_INST_RM_CONFLICTS
        L"DÉMARRER L'INSTALLATION", // MT_INST_START_BTN
        L"SUIVANT", // MT_INST_NEXT
        L"PASSER AU MANAGER", // MT_INST_SKIP
        L"REDÉMARRER CONSOLE", // MT_INST_REBOOT
        L"RÉESSAYER", // MT_INST_RETRY
        L"OUVRIR MANAGER", // MT_INST_OPEN_MGR
        L"DÉTECTÉ", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3 : AnyLink360.xex et launch.ini sont installés sur Hdd1:.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle : AnyLink360.xex sur Hdd1:, launch.ini sur Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader : AnyLink360.xex et pploader.ini dans Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Ancienne version d'AnyLink détectée -> sera remplacée par la dernière.", // MT_INST_OLD_FOUND
        L"Plugins en conflit : montez et cochez ceux à retirer.", // MT_INST_CONFLICTS_FOUND
        L"MISE À JOUR DISPONIBLE SUR GITHUB", // MT_INST_UPD_TITLE
        L"Une nouvelle version d'AnyLink 360 est disponible. Installer ou ignorer ?", // MT_INST_UPD_BODY
        L"INSTALLER LA MISE À JOUR", // MT_INST_UPD_NOW
        L"IGNORER POUR L'INSTANT", // MT_INST_UPD_SKIP
        L"LIBRE", // MT_INST_SLOT_FREE
        L"CONFLIT", // MT_INST_SLOT_CONFLICT
        L"MODE CLOUD GAMING (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"REDÉMARRAGE REQUIS", // MT_CLOUD_MODE_RESTART
        L"Mode cloud gaming ACTIVÉ : AmpJack et l'audio Bluetooth ne peuvent pas être utilisés dans ce mode. Redémarrez la console pour appliquer.", // MT_CLOUD_MODE_ON
        L"Mode cloud gaming DÉSACTIVÉ : AmpJack et l'audio Bluetooth peuvent être utilisés de nouveau. Redémarrez la console pour appliquer.", // MT_CLOUD_MODE_OFF
        L"INVERSER AXE X", // MT_KBM_INVERT_X
        L"SOURIS VERS STICK DROIT", // MT_KBM_MOUSE_TO_STICK
        L"CORRECTIFS DE SORTIE CLOUD (EXPÉRIMENTAL)", // MT_CLOUD_EXIT_FIX_LABEL
        L"VISÉE DIRECTE (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"AJOUTEZ AnyLink360.xex DANS Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER N'A PAS CHARGÉ AnyLink360.xex - VOIR manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"ID DU TITRE", // MT_MH_TITLE_ID
        L"CAMÉRA", // MT_MH_CAMERA
        L"CAMÉRA TROUVÉE", // MT_MH_CAMERA_MATCHED
        L"AUCUNE CAMÉRA", // MT_MH_NO_CAMERA
        L"ENTRÉE CLAVIER/SOURIS", // MT_MH_KBM_INPUT
        L"LIGNES DE CAMÉRA", // MT_MH_CAMERA_LINES
        L"DERNIÈRE UTILISATION", // MT_MH_LAST_USE
        L"ACTUALISER", // MT_MH_REFRESH
        L"ÉTAT ACTUALISÉ", // MT_MH_REFRESHED
        L"RAPPORT D'APPAREIL", // MT_DEVREP_TITLE
        L"GÉNÉRER", // MT_DEVREP_GENERATE
        L"AUCUN APPAREIL DÉTECTÉ", // MT_DEVREP_EMPTY
        L"APPUYEZ SUR LES BOUTONS DE L'APPAREIL PENDANT LA CAPTURE", // MT_DEVREP_HINT
        L"CAPTURE EN COURS", // MT_DEVREP_CAPTURING
        L"ÉCRITURE DU RAPPORT", // MT_DEVREP_WRITING
        L"ENREGISTRÉ", // MT_DEVREP_SAVED
        L"ÉCHEC DU RAPPORT", // MT_DEVREP_ERROR
        L"NON UTILISÉ", // MT_DEVREP_UNUSED
        L"FIRMWARE MANQUANT", // MT_BT_FW_MISSING
        L"FIRMWARE AIC8800 MANQUANT. INSTALLEZ-LE DEPUIS LE PAQUET ANYLINK", // MT_BT_FW_AIC_MISSING
        L"FIRMWARE AIC8800 ENDOMMAGÉ. SUPPRIMEZ AnyLink\\firmware\\aic8800 ET RÉINSTALLEZ", // MT_BT_FW_AIC_CORRUPT
        L"ÉCHEC DU CHARGEMENT DU FIRMWARE AIC8800. DÉBRANCHEZ PUIS REBRANCHEZ L'ADAPTATEUR", // MT_BT_FW_AIC_FAILED
        L"WI-FI: DÉMARRAGE DE L'ADAPTATEUR", // MT_WIFI_STARTING
        L"WI-FI: FIRMWARE AIC8800 MANQUANT. INSTALLEZ-LE DEPUIS LE PAQUET ANYLINK", // MT_WIFI_FW_MISSING
        L"WI-FI: FIRMWARE AIC8800 ENDOMMAGÉ. SUPPRIMEZ AnyLink\\firmware\\aic8800 ET RÉINSTALLEZ", // MT_WIFI_FW_CORRUPT
        L"WI-FI: ERREUR DE L'ADAPTATEUR. DÉBRANCHEZ-LE PUIS REBRANCHEZ-LE", // MT_WIFI_ERROR
        L"WI-FI: RECHERCHE DE RÉSEAUX", // MT_WIFI_SEARCHING
        L"WI-FI: AUCUN RÉSEAU ENREGISTRÉ. CHOISISSEZ-EN UN DANS LE MENU WI-FI", // MT_WIFI_NO_NETWORK
        L"WI-FI: CONNEXION EN COURS", // MT_WIFI_CONNECTING
        L"WI-FI: MOT DE PASSE INCORRECT. OUVREZ LE RÉSEAU DANS LE MENU WI-FI ET CHANGEZ-LE", // MT_WIFI_WRONG_KEY
        L"WI-FI: LE RÉSEAU ENREGISTRÉ N'EST PAS À PORTÉE", // MT_WIFI_NOT_FOUND
        L"WI-FI: LA SÉCURITÉ DU RÉSEAU NE CORRESPOND PAS À CELLE ENREGISTRÉE OU N'EST PAS PRISE EN CHARGE", // MT_WIFI_SECURITY
        L"WI-FI: CONNEXION PERDUE, NOUVEL ESSAI", // MT_WIFI_RETRYING
        L"WI-FI: CONNECTÉ", // MT_WIFI_CONNECTED
        L"WI-FI: FICHIERS DE L'ADAPTATEUR MANQUANTS OU ENDOMMAGÉS. RÉINSTALLEZ ANYLINK OU RECOPIEZ SON DOSSIER firmware", // MT_WIFI_FW_REPAIR
        L"WI-FI: DÉSACTIVÉ", // MT_WIFI_OFF
        L"WI-FI: CHOISISSEZ UN RÉSEAU. AUCUN RÉSEAU ENREGISTRÉ NE SE CONNECTE TOUT SEUL", // MT_WIFI_PICK_NETWORK
        L"WI-FI: AUCUN PILOTE NE FONCTIONNE AVEC CET ADAPTATEUR. ESSAYEZ UN AUTRE PORT USB ET REDÉMARREZ LA CONSOLE", // MT_WIFI_NO_DRIVER
        L"WI-FI : MÉMOIRE INSUFFISANTE, NOUVEL ESSAI AUTOMATIQUE", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"ADAPTATEUR", // MT_WIFI_ADAPTER
        L"PAYS", // MT_WIFI_COUNTRY
        L"RÉSEAUX ENREGISTRÉS", // MT_WIFI_SAVED_NETS
        L"CHERCHER DES RÉSEAUX", // MT_WIFI_SCAN
        L"RECHERCHE...", // MT_WIFI_SCANNING
        L"RÉSEAU MASQUÉ", // MT_WIFI_HIDDEN
        L"OUVERT", // MT_WIFI_OPEN
        L"ENTREPRISE", // MT_WIFI_BUSINESS
        L"CONNEXION AUTOMATIQUE", // MT_WIFI_AUTOJOIN
        L"SÉCURITÉ", // MT_WIFI_SECURITY_ROW
        L"CHANGER LE MOT DE PASSE", // MT_WIFI_CHANGE_PASS
        L"OUBLIER CE RÉSEAU", // MT_WIFI_FORGET
        L"MANUEL", // MT_WIFI_MANUAL
        L"SIGNAL", // MT_WIFI_SIGNAL
        L"WI-FI: AUCUN ADAPTATEUR. BRANCHEZ UN ADAPTATEUR WI-FI USB COMPATIBLE", // MT_WIFI_NO_ADAPTER
        L"REDÉMARREZ LA CONSOLE POUR FINIR D'ACTIVER LE WI-FI", // MT_WIFI_RESTART_ON
        L"AUCUN RÉSEAU TROUVÉ. RAPPROCHEZ L'ADAPTATEUR DU ROUTEUR ET CHERCHEZ À NOUVEAU", // MT_WIFI_EMPTY
        L"AUCUN RÉSEAU ENREGISTRÉ. REVENEZ EN ARRIÈRE ET CHOISISSEZ-EN UN DANS LA LISTE", // MT_WIFI_EMPTY_SAVED
        L"LE PLUGIN ACTIF EST PLUS ANCIEN QUE CE MANAGER ET N'A PAS DE MENU WI-FI. METTEZ-LE À JOUR DANS LES RÉGLAGES ET REDÉMARREZ LA CONSOLE", // MT_WIFI_OLD_PLUGIN
        L"LE PAYS OÙ VOUS ÊTES FIXE LES CANAUX ET LA PUISSANCE AUTORISÉS. AUTO EST LE CHOIX LE PLUS SÛR", // MT_WIFI_COUNTRY_HINT
        L"PAYS ENREGISTRÉ. REDÉMARREZ LA CONSOLE POUR L'APPLIQUER", // MT_WIFI_COUNTRY_SAVED
        L"LA RECHERCHE COUPE LA CONNEXION QUELQUES SECONDES", // MT_WIFI_SCAN_HINT
        L"RÉSEAU ENREGISTRÉ. CONNEXION...", // MT_WIFI_JOINING
        L"RÉSEAU OUBLIÉ", // MT_WIFI_FORGOTTEN
        L"LE MOT DE PASSE ENREGISTRÉ SERA EFFACÉ. APPUYEZ ENCORE SUR A POUR CONFIRMER", // MT_WIFI_FORGET_ASK
        L"MOT DE PASSE NON VALIDE : 8 À 63 LETTRES, CHIFFRES OU SYMBOLES, SANS ACCENTS", // MT_WIFI_BAD_PASS
        L"CE NOM N'EST PAS VALIDE : 32 CARACTÈRES AU MAXIMUM", // MT_WIFI_BAD_SSID
        L"LE CLAVIER DE LA CONSOLE NE S'EST PAS OUVERT. RÉESSAYEZ", // MT_WIFI_KB_FAIL
        L"PLUS DE PLACE POUR D'AUTRES RÉSEAUX. OUBLIEZ-EN UN D'ABORD", // MT_WIFI_FULL
        L"ÉCHEC. RÉESSAYEZ DANS QUELQUES SECONDES", // MT_WIFI_FAILED
        L"IMPOSSIBLE D'ENREGISTRER wifi.ini. VÉRIFIEZ L'ESPACE LIBRE DU DISQUE", // MT_WIFI_FILE_ERROR
        L"CET ADAPTATEUR N'A QU'UN SEUL PILOTE : IL N'Y A RIEN À CHOISIR", // MT_WIFI_ONE_DRIVER
        L"CE PILOTE A DÉJÀ ÉCHOUÉ. REDÉMARREZ LA CONSOLE POUR LE RÉESSAYER", // MT_WIFI_DRIVER_TRIED
        L"CE RÉSEAU UTILISE UNE ANCIENNE SÉCURITÉ (WEP, WPA OU TKIP). RÉGLEZ LE ROUTEUR SUR WPA2 OU WPA3", // MT_WIFI_B_OLD
        L"CE RÉSEAU EXIGE LE WPA3 ET CET ADAPTATEUR NE LE GÈRE PAS. AUTORISEZ LE WPA2 SUR LE ROUTEUR", // MT_WIFI_B_WPA3
        L"CE ROUTEUR UTILISE UNE ANCIENNE FORME DE WPA3 (SANS H2E). METTEZ-LE À JOUR OU AUTORISEZ LE WPA2", // MT_WIFI_B_H2E
        L"CE TYPE DE RÉSEAU N'EST PAS PRIS EN CHARGE. UTILISEZ UN RÉSEAU DOMESTIQUE OUVERT, WPA2 OU WPA3", // MT_WIFI_B_OTHER
        L"Mot de passe Wi-Fi", // MT_WIFI_KB_PASS
        L"De 8 à 63 caractères", // MT_WIFI_KB_PASS_HINT
        L"De 8 à 63 caractères, ou vide s'il n'y a pas de mot de passe", // MT_WIFI_KB_PASS_OPEN
        L"Nom du réseau", // MT_WIFI_KB_SSID
        L"Comme dans le routeur, avec les mêmes majuscules", // MT_WIFI_KB_SSID_HINT
        L"SENSIBILITÉ VISÉE DIRECTE", // MT_MH_SENS
        L"VISÉE DIRECTE : INVERSER X", // MT_MH_INVERT_X
        L"VISÉE DIRECTE : INVERSER Y", // MT_MH_INVERT_Y
        L"ÉTAT", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"ÉCRITURES REFUSÉES", // MT_MH_REJECTED
        L"DERNIER JEU", // MT_MH_LAST_GAME
        L"DERNIER JEU : YAW / PITCH", // MT_MH_LAST_ANGLES
        L"LIGNES DU FICHIER", // MT_MH_FILE
        L"IMPORTER DE Usb0:\\", // MT_MH_IMPORT_USB
        L"IMPORTER DE Hdd1:\\", // MT_MH_IMPORT_HDD
        L"NOUVELLES %u  INVALIDES %u  DOUBLONS %u  SANS PLACE %u", // MT_MH_IMPORTED
        L"FICHIER INTROUVABLE", // MT_MH_NO_FILE
        L"AUCUNE LIGNE DE CAMÉRA", // MT_MH_NO_LINES
        L"ENREGISTREMENT IMPOSSIBLE", // MT_MH_SAVE_FAIL
        L"CAMÉRA ACTIVE", // MT_MHR_OK
        L"AUCUN TITRE", // MT_MHR_NO_TITLE
        L"AUCUNE LIGNE POUR CE TITRE", // MT_MHR_NO_LINE
        L"AUTRE VERSION OU STAMP", // MT_MHR_OTHER_BUILD
        L"EXÉCUTABLE ILLISIBLE", // MT_MHR_IDENTITY
        L"LIGNE INVALIDE", // MT_MHR_BAD_LINE
        L"ADRESSE REFUSÉE", // MT_MHR_ADDRESS
        L"POINTEUR INSTABLE", // MT_MHR_POINTER
        L"VALEUR NON PLAUSIBLE", // MT_MHR_VALUE
        L"ÉCRITURE BLOQUÉE", // MT_MHR_WRITE
        L"KBM INACTIF", // MT_MHR_KBM_OFF
        L"MODE CLOUD", // MT_MHR_CLOUD
        L"MODE SANS ÉCHEC", // MT_MHR_SAFE
        L"VOLANTS / GUITARES / PÉDALIERS", // MT_PERIPH_TITLE
        L"PÉRIPHÉRIQUE", // MT_PERIPH_DEVICE
        L"TYPE DE PÉRIPHÉRIQUE", // MT_PERIPH_TYPE
        L"MANETTE", // MT_PERIPH_GAMEPAD
        L"GUITARE", // MT_PERIPH_GUITAR
        L"BATTERIE", // MT_PERIPH_DRUMS
        L"VOLANT", // MT_PERIPH_WHEEL
        L"PÉDALIER", // MT_PERIPH_PEDALS
        L"ENREGISTRER POUR", // MT_PERIPH_SCOPE
        L"TOUS LES JEUX", // MT_PERIPH_ALL_GAMES
        L"DIRECTION", // MT_PERIPH_STEER
        L"ACCÉLÉRATEUR", // MT_PERIPH_ACCEL
        L"FREIN", // MT_PERIPH_BRAKE
        L"EMBRAYAGE", // MT_PERIPH_CLUTCH
        L"SORTIE EMBRAYAGE", // MT_PERIPH_CLUTCH_OUT
        L"ZONE MORTE", // MT_PERIPH_DEADZONE
        L"SENSIBILITÉ DU VOLANT", // MT_PERIPH_SENS
        L"BOUTON VITESSE SUP. (RB)", // MT_PERIPH_GEAR_UP
        L"BOUTON VITESSE INF. (LB)", // MT_PERIPH_GEAR_DOWN
        L"ENREGISTRER", // MT_PERIPH_SAVE
        L"SUPPRIMER LE PROFIL", // MT_PERIPH_DELETE
        L"AUCUNE MANETTE USB / BT CONNECTÉE", // MT_PERIPH_NO_DEVICE
        L"CENTREZ LE VOLANT OU RELÂCHEZ LA PÉDALE PUIS APPUYEZ SUR A", // MT_PERIPH_REST
        L"TOURNEZ À FOND DES DEUX CÔTÉS PUIS APPUYEZ SUR A", // MT_PERIPH_MOVE_STEER
        L"ENFONCEZ LA PÉDALE À FOND PUIS APPUYEZ SUR A", // MT_PERIPH_MOVE_PEDAL
        L"MOUVEMENT INSUFFISANT", // MT_PERIPH_NO_MOVE
        L"PROFIL SUPPRIMÉ", // MT_PERIPH_DELETED
        L"NON ENREGISTRÉ", // MT_PERIPH_UNSAVED
        L"Détecté", // MT_WLS_DETECTED
        L"Firmware manquant", // MT_WLS_FW_MISSING
        L"Erreur FW", // MT_WLS_FW_ERROR
        L"Prêt", // MT_READY_WORD
        L"Non connecté", // MT_NOT_CONNECTED
        L"Indisponible (kernel != 17559)", // MT_ENET_UNSUPPORTED
        L"Conflit de hook", // MT_ENET_HOOK
        L"En attente de l'adaptateur", // MT_ENET_WAITING
        L"Initialisation", // MT_ENET_INIT
        L"Lien coupé (pas de câble)", // MT_ENET_LINKDOWN
        L"Connecté", // MT_ENET_CONNECTED
        L"Désactivé", // MT_ENET_DISABLED
        L"TEST DE DÉBIT", // MT_SPEEDTEST
        L"Plugin inactif ; fichiers locaux vérifiés.", // MT_FW_LOCAL_ONLY
        L"Le plugin a détecté le firmware.", // MT_FW_PLUGIN_OK
        L"Le plugin ne détecte pas de firmware à ce chemin.", // MT_FW_PLUGIN_NO
        L"Attendez la fin de l'opération en cours.", // MT_WAIT_OPERATION
        L"Audio DS4/DualSense USB ON (rebranchez la manette).", // MT_DS4_ON
        L"Audio DS4/DualSense USB OFF (par défaut).", // MT_DS4_OFF
        L"Redémarrez la console pour appliquer USB Ethernet", // MT_RESTART_USBETH
        L"ANNULER", // MT_CANCEL
        L"VÉRIFIER PLUGIN", // MT_VERIFY_PLUGIN
        L"INSTALLER LE PACK", // MT_INSTALL_PACK
        L"RÉESSAYER", // MT_RETRY
        L"DÉMARRER", // MT_START
        L"TEST INTERNET", // MT_SPD_HEADER
        L"Serveur", // MT_SPD_SERVER
        L"PING (TCP)", // MT_SPD_PING
        L"DÉBIT (HTTPS)", // MT_SPD_DOWNLOAD
        L"MESURE DU PING...", // MT_SPD_MEAS_PING
        L"MESURE DU DÉBIT...", // MT_SPD_MEAS_DL
        L"TERMINÉ", // MT_SPD_COMPLETED
        L"ANNULÉ", // MT_SPD_CANCELLED
        L"ERREUR", // MT_ERROR_WORD
        L"Mesures", // MT_SPD_SAMPLES
        L"Dernier", // MT_SPD_LAST
        L"Téléchargé", // MT_SPD_DOWNLOADED
        L"Progression", // MT_PROGRESS
        L"Moyenne", // MT_SPD_AVERAGE
        L"Appuyez sur A pour lancer le test.", // MT_SPD_PRESS_A
        L"REDÉMARRER", // MT_RESTART_WORD
        L"REDÉMARRAGE", // MT_RESTARTING
        L"ÉMULATION PAR JEU", // MT_EXC_TITLE
        L"MISE À JOUR", // MT_UPDATE_TITLE
        L"EXCLURE / INCLURE", // MT_EXC_TOGGLE
        L"RETIRER", // MT_REMOVE
        L"ACTUALISER", // MT_REFRESH
        L"VÉRIFIER", // MT_CHECK
        L"VIBRATION", // MT_VIBRATION
        L"GÂCHETTES À IMPULSION", // MT_IMPULSE
        L"MISE À JOUR (GITHUB)", // MT_CFG_UPDATE
        L"FIRMWARE (GITHUB)", // MT_CFG_FIRMWARE
        L"CONFIRMER [A]", // MT_CONFIRM_A
        L"[TOUT + BT]", // MT_ALL_BT
        L"MODE GUITARE : ON", // MT_GUITAR_ON
        L"MODE GUITARE : OFF", // MT_GUITAR_OFF
        L"PROFIL ENREGISTRÉ", // MT_PROFILE_SAVED
        L"PROFIL CHARGÉ", // MT_PROFILE_LOADED
        L"PROFIL SUPPRIMÉ", // MT_PROFILE_DELETED
        L"AUCUN PROFIL", // MT_NO_PROFILE
        L"RETOUR MICRO ON", // MT_MIC_MONITOR_ON
        L"RETOUR MICRO OFF", // MT_MIC_MONITOR_OFF
        L"PANNEAU GUIDE ON", // MT_GUIDE_ON
        L"PANNEAU GUIDE OFF", // MT_GUIDE_OFF
        L"PLUGIN CHARGÉ, IPC SANS RÉPONSE", // MT_PS_NO_IPC
        L"Mettez à jour Manager et plugin puis redémarrez.", // MT_PS_NO_IPC_HINT
        L"ABSENT DU FICHIER INI", // MT_PS_NOT_LISTED
        L"Appuyez sur X pour réparer.", // MT_PS_NOT_LISTED_HINT
        L"LES 5 SLOTS SONT PRIS", // MT_PS_SLOTS_BUSY
        L"Libérez un slot dans l'ini puis réparez.", // MT_PS_SLOTS_BUSY_HINT
        L"LISTÉ, MAIS .XEX ABSENT", // MT_PS_XEX_MISSING
        L"LISTÉ MAIS NON CHARGÉ", // MT_PS_NOT_LOADED
        L"Redémarrez. Sinon : vérifiez DashLaunch ou variante.", // MT_PS_NOT_LOADED_DL
        L"Relancez XeUnShackle puis ouvrez le Manager.", // MT_PS_NOT_LOADED_XE
        L"Relancez Peer Pressure + pploader.", // MT_PS_NOT_LOADED_PP
        L"RÉPARER", // MT_REPAIR
        L"RÉPARER LE PLUGIN", // MT_CFG_REPAIR
        L"Préparation de l'installation...", // MT_IMSG_START
        L"Récupération et contrôle du plugin...", // MT_IMSG_PLUGIN
        L"Enregistrement du Manager et des réglages...", // MT_IMSG_FINAL
        L"Stockage absent ou en lecture seule. Rien n'a changé.", // MT_IERR_STORAGE
        L"Lecture de l'ini impossible. Rien n'a changé.", // MT_IERR_INI_READ
        L"Ce slot contient un autre plugin. Choisissez-en un autre.", // MT_IERR_SLOT_FOREIGN
        L"Les 5 slots sont pris. Libérez-en un.", // MT_IERR_SLOTS_FULL
        L"Fichier du plugin introuvable. Rien n'a changé.", // MT_IERR_SOURCE
        L"Fichier du plugin endommagé. Rien n'a changé.", // MT_IERR_DAMAGED
        L"Fichier d'une autre variante. Rien n'a changé.", // MT_IERR_VARIANT
        L"Copie impossible (disque plein ?). Ancien conservé.", // MT_IERR_XEX_WRITE
        L"Plugin copié, mais ini inchangé. Réessayez.", // MT_IERR_INI_WRITE
        L"Restauration impossible : utilisez le fichier .bak.", // MT_IERR_RESTORE
        L"Erreur d'installation. Voir le log du Manager.", // MT_IERR_OTHER
        L"Terminé. Appuyez sur A pour redémarrer.", // MT_IDONE
        L"Terminé, mais il manque des fichiers à ce paquet. Utilisez Mettre à jour pour le compléter.", // MT_IDONE_MISSING
        L"RAPPORT DE PROBLÈME (QR)", // MT_REPORT_TITLE
        L"Rien n'est envoyé. Scannez ou copiez report.txt.", // MT_REPORT_HINT
        L"Enregistré : Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"Impossible d'enregistrer report.txt", // MT_REPORT_SAVE_FAIL
        L"Texte trop long pour un QR. Utilisez report.txt.", // MT_REPORT_NO_QR
        L"CHERCHER LES MÀJ AU LANCEMENT", // MT_CFG_UPDATE_CHECK
        L"RÉGLAGES TECHNIQUES", // MT_CFG_ADV_HDR
        L"Ne changez que sur demande. Le défaut est sûr.", // MT_ADV_WARN
        L"MAINTIEN DU LIEN BLE", // MT_ADV_BLE_KEEPALIVE
        L"WORKER BT PAR ÉVÉNEMENT", // MT_ADV_BT_WORKER
        L"INIT MINIMALE SWITCH PRO", // MT_ADV_SWITCH_INIT
        L"DIAGNOSTIC DÉTAILLÉ", // MT_ADV_DIAG
        L"SORTIE CLOUD SÛRE (HOOKS EN PAUSE)", // MT_ADV_CLOUD_EXIT
        L"Impossible de changer le réglage.", // MT_FLAG_FAIL
        L"BT/HID/audio restent actifs ; seul USB Ethernet est coupé (%s).", // MT_ENET_D_CONFLICT
        L"Kernel 17559 et signatures valides requis ; rien n'a été modifié.", // MT_ENET_D_UNSUPPORTED
        L"Branchez un adaptateur USB ASIX/RTL8153 compatible.", // MT_ENET_D_WAITING
        L"Initialisation de l'adaptateur Ethernet USB...", // MT_ENET_D_INIT
        L"Adaptateur prêt ; branchez le câble Ethernet.", // MT_ENET_D_LINKDOWN
        L"Redémarrez la console pour appliquer.", // MT_ENET_D_RESTART
        L"Activez USB ETHERNET (17559) dans les réglages et redémarrez.", // MT_ENET_D_ENABLE
        L"Impossible de lancer le téléchargement du firmware.", // MT_FW_START_FAIL
        L"INCONNUE", // MT_UPD_UNKNOWN
        L"Prêt à chercher des mises à jour.", // MT_UPD_READY
        L"FIRMWARE : GitHub Releases", // MT_FWS_SOURCE
        L"FICHIERS", // MT_FWS_FILES
        L"ABSENT", // MT_FWS_MISSING
        L"CHEMIN EXACT", // MT_FWS_PATH
        L"PLUGIN : INACTIF (redémarrez pour charger le firmware)", // MT_FWS_NOT_ACTIVE
        L"PLUGIN : DÉTECTÉ", // MT_FWS_DETECTED
        L"PLUGIN : PAS D'ADAPTATEUR BT (installez le pack, branchez le dongle)", // MT_FWS_NO_ADAPTER
        L"PLUGIN : NON DÉTECTÉ (vérifiez le chemin)", // MT_FWS_NOT_DETECTED
        L"PLUGIN : appuyez sur [X] pour vérifier.", // MT_FWS_PRESS_X
        L"[A] pour installer le pack, [X] pour vérifier.", // MT_FWS_PRESS_A
        L"Firmware redistribuable seulement. Le Xbox Wireless Adapter s'installe depuis le PC.", // MT_FWS_REDIST
        L"SOURIS %s", // MT_KBM_MOUSE_AXIS
        L"LISSAGE", // MT_KBM_SMOOTHING
        L"PROFIL TITLEID", // MT_KBM_PROFILE_ID
        L"NOUVEAU", // MT_KBM_NEW
        L"ENREGISTRER / DUPLIQUER", // MT_KBM_SAVE_PROFILE
        L"CHARGER LE PROFIL", // MT_KBM_LOAD_PROFILE
        L"SUPPRIMER LE PROFIL", // MT_KBM_DELETE_PROFILE
        L"MODE GUITARE", // MT_GUITAR_LABEL
        L"ÉMULATION OFF", // MT_EMU_OFF
        L"GUITARE RB4 : EFFETS", // MT_RB4_PICKUP
        L"GUITARE RB4 : TYPE", // MT_RB4_SUBTYPE
        L"GUITARE RB4 : INCLINER ON", // MT_RB4_TILT_ON
        L"GUITARE RB4 : INCLINER OFF", // MT_RB4_TILT_OFF
        L"Annulé", // MT_M_CANCELLED
        L"Erreur inconnue", // MT_M_UNKNOWN_ERROR
        L"erreur réseau/TLS", // MT_M_NET_ERROR
        L"%s est vide", // MT_M_FILE_EMPTY
        L"%s est vide ou trop volumineux", // MT_M_FILE_EMPTY_BIG
        L"%s : champ non valide : %s", // MT_M_FIELD_INVALID
        L"%s : champ manquant : %s", // MT_M_FIELD_MISSING
        L"%s : %s", // MT_M_PREFIXED
        L"Pack de firmware non valide", // MT_M_PACK_INVALID
        L"Le pack de firmware est trop petit ou trop volumineux", // MT_M_PACK_SIZE_RANGE
        L"Impossible de lire le pack de firmware", // MT_M_PACK_READ
        L"Le pack de firmware est incomplet (%s)", // MT_M_PACK_TRUNCATED
        L"en-tête", // MT_M_PART_HEADER
        L"nom de fichier", // MT_M_PART_NAME
        L"taille du fichier", // MT_M_PART_LENGTH
        L"Le pack de firmware est incomplet ou contient un fichier trop volumineux", // MT_M_PACK_TRUNC_BIG
        L"Le fichier n'est pas un pack de firmware AnyLink", // MT_M_PACK_MAGIC
        L"Version de pack non prise en charge : %lu", // MT_M_PACK_VERSION
        L"Le pack contient un nombre de fichiers non valide", // MT_M_PACK_COUNT
        L"Le pack contient %lu fichiers ; firmware.txt en attendait %lu", // MT_M_PACK_COUNT_DIFF
        L"Le pack contient un nom de fichier non autorisé", // MT_M_PACK_NAME_BAD
        L"Le pack contient un fichier en double", // MT_M_PACK_DUP
        L"Le pack contient des données en trop à la fin", // MT_M_PACK_EXTRA
        L"Impossible d'ouvrir le pack téléchargé", // MT_M_PACK_OPEN
        L"Impossible de lire la taille du pack", // MT_M_PACK_SIZE_READ
        L"Taille du pack non valide", // MT_M_PACK_SIZE_BAD
        L"Le chemin est trop long", // MT_M_PATH_LONG
        L"Impossible de lire %s dans le pack", // MT_M_PACK_READ_FILE
        L"Impossible d'écrire %s", // MT_M_WRITE_FILE
        L"Impossible de créer un fichier temporaire", // MT_M_TEMP_CREATE
        L"Impossible de terminer l'écriture du fichier téléchargé", // MT_M_TEMP_CLOSE
        L"Téléchargement de %s : %s", // MT_M_DOWNLOAD_OF
        L"SHA256 incorrect pour %s", // MT_M_SHA_BAD
        L"Impossible de préparer le dossier %s", // MT_M_PREPARE_DIR
        L"Consultation de firmware.txt sur GitHub Releases...", // MT_M_FW_CHECKING
        L"Téléchargement de %s...", // MT_M_DOWNLOADING
        L"Vérification du SHA256 et extraction du pack...", // MT_M_FW_VERIFYING
        L"La taille du pack ne correspond pas à firmware.txt", // MT_M_FW_SIZE_DIFF
        L"Installation de %lu fichiers de firmware...", // MT_M_FW_INSTALLING
        L"Firmware mis à jour (%lu fichiers). Redémarrez la console pour le charger.", // MT_M_FW_DONE
        L"Prêt à télécharger le pack de firmware depuis GitHub Releases.", // MT_M_FW_READY
        L"Démarrage du téléchargement du pack de firmware...", // MT_M_FW_STARTING
        L"Impossible de démarrer la tâche en arrière-plan", // MT_M_THREAD_FAIL
        L"L'adresse n'utilise pas HTTPS", // MT_M_URL_NOT_HTTPS
        L"Nom de serveur non valide", // MT_M_HOST_BAD
        L"Port non valide", // MT_M_PORT_BAD
        L"L'adresse est trop longue", // MT_M_URL_LONG
        L"L'adresse est vide", // MT_M_URL_EMPTY
        L"Le DNS n'a pas trouvé %s", // MT_M_DNS_FAIL
        L"Aucune réponse du DNS pour %s", // MT_M_DNS_NO_REPLY
        L"Impossible de charger le certificat %s", // MT_M_CERT_FAIL
        L"Le téléchargement est trop volumineux", // MT_M_DL_TOO_BIG
        L"Le fichier de version est trop volumineux", // MT_M_LIST_TOO_BIG
        L"Impossible d'écrire le fichier", // MT_M_WRITE_FAIL
        L"Impossible de préparer la connexion TLS", // MT_M_TLS_INIT
        L"%s n'a pas pu se connecter à %s", // MT_M_CONNECT_FAIL
        L"%s n'a pas pu se connecter à %s : %s", // MT_M_CONNECT_FAIL_WHY
        L"Échec de la négociation TLS avec %s : %s", // MT_M_TLS_HANDSHAKE
        L"La requête HTTP est trop longue", // MT_M_REQ_LONG
        L"TLS n'a pas pu envoyer la requête%s%s", // MT_M_TLS_SEND
        L"TLS n'a pas pu lire la réponse%s%s", // MT_M_TLS_READ
        L"TLS a interrompu le téléchargement%s%s", // MT_M_TLS_CUT
        L"La réponse HTTP est incomplète", // MT_M_HTTP_INCOMPLETE
        L"Réponse HTTP non valide", // MT_M_HTTP_BAD
        L"Le serveur a envoyé une taille de fichier non valide", // MT_M_HTTP_LENGTH
        L"Le serveur a répondu dans un format non pris en charge (chunked)", // MT_M_HTTP_CHUNKED
        L"Le serveur a redirigé sans donner d'adresse", // MT_M_REDIR_NO_LOC
        L"L'adresse de redirection est trop longue", // MT_M_REDIR_LONG
        L"Trop de redirections", // MT_M_REDIR_MANY
        L"Impossible de suivre la redirection", // MT_M_REDIR_BAD
        L"La redirection n'utilise pas HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Téléchargement incomplet (%lu/%lu octets)", // MT_M_DL_INCOMPLETE
        L"Destination du téléchargement non valide", // MT_M_DEST_BAD
        L"Le SHA256 du fichier téléchargé est incorrect ; rien n'a été modifié", // MT_M_SHA_UNTOUCHED
        L"Impossible de remplacer %s (%s)", // MT_M_REPLACE_FAIL
        L"Consultation de GitHub Releases...", // MT_M_UPD_CHECKING
        L"Plugin introuvable. Activez AnyLink ou vérifiez launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"Le type de console n'est pas clair. Choisissez-le dans TYPE DE CONSOLE : RGH/JTAG, XeUnshackle ou Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"Vous avez déjà la dernière version (v%s)", // MT_M_UPD_LATEST
        L"Impossible de préparer le redémarrage du Manager", // MT_M_UPD_RELAUNCH_FAIL
        L"Erreur interne du programme de mise à jour", // MT_M_UPD_INTERNAL
        L"Démarrage de la mise à jour...", // MT_M_UPD_STARTING
        L"Impossible de lancer le Manager mis à jour", // MT_M_UPD_LAUNCH_FAIL
        L"La mise à jour du Manager est restée incomplète", // MT_M_UPD_STATE_BAD
        L"Prêt à mesurer le ping et le débit HTTPS.", // MT_M_SPD_READY
        L"Mesure de la latence (ping TCP, 3 mesures)...", // MT_M_SPD_PING
        L"Mesure du débit de téléchargement (HTTPS)...", // MT_M_SPD_DOWN
        L"Échec du ping vers %s : %s", // MT_M_SPD_PING_FAIL
        L"Échec de %s (%d)", // MT_M_CALL_FAIL
        L"Adresse IP non valide %s", // MT_M_IP_BAD
        L"Le téléchargement était trop court (%llu octets)", // MT_M_SPD_SHORT
        L"Impossible d'initialiser le réseau", // MT_M_NET_INIT
        L"Erreur pendant le test (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Test annulé.", // MT_M_SPD_CANCELLED
        L"Le test a échoué", // MT_M_SPD_FAILED
        L"Ping : %lu ms / Débit : %lu.%02lu Mbit/s", // MT_M_SPD_RESULT
        L"Démarrage du test de débit...", // MT_M_SPD_STARTING
        L"STÉRÉO", // MT_STEREO
        L"MIC", // MT_MIC_TAG
        L"TEST MIC", // MT_MIC_TAG_TEST
        L"SORTIE G", // MT_VU_OUT_L
        L"SORTIE D", // MT_VU_OUT_R
        L"ÉCOUTER MON MICRO", // MT_MIC_MONITOR
        L"HAUT", // MT_DIR_UP
        L"BAS", // MT_DIR_DOWN
        L"GAUCHE", // MT_DIR_LEFT
        L"DROITE", // MT_DIR_RIGHT
        L"CROIX HAUT", // MT_DPAD_UP
        L"CROIX BAS", // MT_DPAD_DOWN
        L"CROIX GAUCHE", // MT_DPAD_LEFT
        L"CROIX DROITE", // MT_DPAD_RIGHT
        L"CROIX", // MT_DPAD
        L"ESPACE", // MT_KEY_SPACE
        L"GUIDE", // MT_GUIDE_BTN
        L"STICK", // MT_STICK
        L"STICK G", // MT_STICK_L
        L"STICK D", // MT_STICK_R
        L"BOUTONS", // MT_FACE_BUTTONS
        L"HOME / CAPTURE", // MT_HOME_CAPTURE
        L"BOUTONS C", // MT_C_BUTTONS
        L"CURSEUR", // MT_AXIS_SLIDER
        L"MOLETTE", // MT_AXIS_DIAL
        L"PRÉRÉGLAGE", // MT_KBM_PRESET
        L"Tir", // MT_PRESET_SHOOTER
        L"Classique", // MT_PRESET_CLASSIC
        L"Personnalisé", // MT_PRESET_CUSTOM
        L"Xenia Default (sans profil)", // MT_KBM_NO_PROFILE
        L"Y inversé", // MT_KBM_Y_INVERTED
        L"Y normal", // MT_KBM_Y_NORMAL
        L"Par défaut TOUTES les manettes sont émulées en Xbox 360. A = exclure/inclure, X = retirer, Y = rafraîchir.", // MT_EXC_HINT
        L"EXCEPTIONS (émulation OFF) / TITRES VUS", // MT_EXC_HEADER
        L"Aucun titre pour l'instant. Lancez une app une fois avec le plugin actif et appuyez sur Y.", // MT_EXC_EMPTY
        L"VU", // MT_EXC_SEEN
        L"titres : %u", // MT_EXC_COUNT
        L"PANNEAU RAPIDE DU GUIDE", // MT_GUIDE_PANEL
        L"PAS D'ADAPTATEUR", // MT_BTS_NO_ADAPTER
        L"DÉMARRAGE : adaptateur branché", // MT_BTS_ATTACHED
        L"ERREUR : impossible de rétablir l'adaptateur", // MT_BTS_RECOVERY_FAIL
        L"DÉMARRAGE : rechargement de l'adaptateur", // MT_BTS_RECOVERY
        L"DÉMARRAGE : l'adaptateur ne répond pas", // MT_BTS_INIT_FAIL
        L"ÉCHEC DU FIRMWARE : %s", // MT_BTS_FW_FAILED
        L"FIRMWARE MANQUANT : %s", // MT_BTS_FW_MISSING
        L"FIRMWARE ENDOMMAGÉ : %s", // MT_BTS_FW_CORRUPT
        L"DÉMARRAGE : chargement du firmware", // MT_BTS_FW_SENDING
        L"Adaptateur AICSemi en mode stockage (débranchez-le et rebranchez-le)", // MT_BTS_AIC_STORAGE
        L"impossible d'ouvrir %s", // MT_BTR_OPEN
        L"impossible de charger %s", // MT_BTR_LOAD
        L"fichier endommagé : %s", // MT_BTR_BAD_FILE
        L"introuvable dans %s (%s)", // MT_BTR_NOT_FOUND
        L"firmware déjà actif", // MT_BTR_ACTIVE
        L"aucune réponse à %s", // MT_BTR_NO_REPLY
        L"aucun firmware connu pour cette puce (%s)", // MT_BTR_NO_MAP
        L"échec du rétablissement ; attente de 30 s", // MT_BTR_WAIT
        L"le firmware est rechargé", // MT_BTR_RELOAD
        L"3 essais sur 3 épuisés ; plus de réinitialisation USB", // MT_BTR_EXHAUSTED
        L"mode CD/stockage ; le changement de mode est désactivé ou épuisé", // MT_BTR_STORAGE
        L"délai d'envoi USB dépassé (%s)", // MT_BTE_TIMEOUT
        L"échec de l'envoi USB (%s)", // MT_BTE_SEND
        L"erreur USB de l'adaptateur (%s)", // MT_BTE_ADAPTER
        L"audio arrêté après 20 erreurs USB (%s)", // MT_BTE_STOPPED
        L"Pilote HID en conflit : %s. Retirez-le de %s et redémarrez.", // MT_HID_CONFLICT
        L"XeUnshackle : UsbdSecPatch actif (compatible).", // MT_HID_XEUNSHACKLE
        L"Aucun pilote HID en conflit.", // MT_HID_NO_CONFLICT
        L"DÉMARRAGE : firmware chargé", // MT_BTS_FW_LOADED
        L"DÉMARRAGE : aucun firmware requis", // MT_BTS_FW_NONE
        L"ERREUR : l'adaptateur ne répond pas (3/3)", // MT_BTS_NO_ANSWER
        L"ERREUR : l'adaptateur n'a pas pu démarrer", // MT_BTS_HCI_FAIL
        L"impossible d'ouvrir l'adaptateur", // MT_BTR_NO_OPEN
        L"pas d'USB haute vitesse ; essayez un autre port ou sans hub", // MT_BTR_SLOW_PORT
        L"le firmware a démarré, mais le Bluetooth n'est pas apparu", // MT_BTR_NO_BT
        L"le firmware n'a pas démarré", // MT_BTR_NO_START
        L"essais épuisés ; redémarrez la console", // MT_BTR_USED_UP
        L"mémoire insuffisante", // MT_BTR_MEMORY
        L"cette version de la puce n'est pas prise en charge", // MT_BTR_CHIP
        L"installez le firmware AnyLink et rebranchez", // MT_BTR_COPY
        L"CONFLIT POSSIBLE", // MT_INST_SLOT_WARN
        L"ANYLINK S'ADAPTE", // MT_INST_SLOT_YIELD
        L"COMPATIBLE", // MT_INST_SLOT_OK
        L"Le pploader.ini de la clé USB est utilisé et masque celui du disque dur.", // MT_INST_USB_INI
        L"Démarrage sûr après échecs", // MT_SB_LABEL
        L"AUTOMATIQUE", // MT_SB_AUTO
        L"TOUJOURS MINIMAL", // MT_SB_ALWAYS
        L"Rendre normal le prochain démarrage", // MT_SB_CLEAR
        L"Le prochain démarrage sera normal. Redémarrez la console.", // MT_SB_CLEARED
        L"Démarrages inachevés à la suite : %u", // MT_SB_NORMAL
        L"Démarrage minimal : les précédents se sont arrêtés à : %s", // MT_SB_FAILED
        L"Démarrage minimal car ce réglage le demande.", // MT_SB_FORCED
        L"non enregistré", // MT_SBP_UNKNOWN
        L"fichiers de réglages", // MT_SBP_SETTINGS
        L"patchs du noyau", // MT_SBP_KERNEL
        L"réseau", // MT_SBP_NETWORK
        L"casque sans fil (AmpJack)", // MT_SBP_AMPJACK
        L"USB et Bluetooth", // MT_SBP_USB
        L"manette virtuelle", // MT_SBP_PADS
        L"panneau du Guide", // MT_SBP_GUIDE
        L"capture audio", // MT_SBP_AUDIO
        L"voix", // MT_SBP_VOICE
        L"premières secondes", // MT_SBP_FIRST_SECONDS
        L"Le patch USB de XeUnshackle n'est pas actif. Relancez XeUnshackle.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE ET MAPPAGE", // MT_PADS_TITLE
        L"MAPPAGE UTILISÉ", // MT_PADS_SOURCE
        L"INTÉGRÉ", // MT_PADS_SRC_PARSER
        L"LISTE DE MANETTES CONNUES", // MT_PADS_SRC_BASE
        L"LE VÔTRE", // MT_PADS_SRC_USER
        L"LE VÔTRE, CE JEU", // MT_PADS_SRC_GAME
        L"RÉINITIALISER LE MAPPAGE DE CETTE MANETTE", // MT_PADS_RESET
        L"MAPPAGE RÉINITIALISÉ", // MT_PADS_RESET_DONE
        L"MODE WII / GAMECUBE", // MT_PADS_MODE
        L"ÉMULATEUR", // MT_PADS_EMULATOR
        L"POSITION DE LA WIIMOTE", // MT_PADS_ORIENT
        L"VERTICALE", // MT_PADS_VERTICAL
        L"HORIZONTALE", // MT_PADS_HORIZONTAL
        L"SECOUER APPUIE SUR", // MT_PADS_SHAKE
        L"FORCE POUR SECOUER", // MT_PADS_SHAKE_LEVEL
        L"INCLINER BOUGE LE STICK", // MT_PADS_TILT
        L"INVERSÉ", // MT_PADS_INVERTED
        L"SECOUER DANS LES ÉMULATEURS", // MT_PADS_EMU_SHAKE
        L"UTILISER LA LISTE DE MANETTES CONNUES", // MT_PADS_BASE
        L"AVIS DE NOUVELLE MANETTE", // MT_PADS_NOTICE
        L"AUTO : mode Émulateur seulement dans les émulateurs connus. Les autres manettes ne changent pas.", // MT_PADS_HINT_MODE
        L"La Xbox 360 ne lit pas le mouvement : AnyLink le convertit en bouton ou en stick.", // MT_PADS_HINT_MOTION
        L"TOUT METTRE À JOUR", // MT_SET_ROW_ALL
        L"TYPE DE CONSOLE", // MT_SET_ROW_HACK
        L"CANAL", // MT_SET_ROW_CHANNEL
        L"DASHBOARD", // MT_SET_ROW_DASH
        L"INSTALLER UNE VERSION ANTÉRIEURE", // MT_SET_ROW_OLDER
        L"REVENIR À LA VERSION PRÉCÉDENTE", // MT_SET_ROW_BACK
        L"AUTOMATIQUE", // MT_SET_AUTO
        L"AUTRE", // MT_SET_OTHER
        L"STABLE", // MT_SET_STABLE
        L"TEST", // MT_SET_TEST
        L"CONFIRMER", // MT_SET_ACCEPT
        L"Appuyez encore sur A pour l'utiliser quand même.", // MT_SET_AGAIN
        L"Cette console semble être %s (%s) et vous avez choisi %s. Avec le mauvais type, AnyLink ne se charge pas. Confirmez seulement si vous êtes sûr.", // MT_SET_HACK_WARN
        L"Détecté : %s (%s)", // MT_SET_FOUND
        L"Les images sont copiées une fois qu'Aurora a ajouté AnyLink 360 Manager à sa liste.", // MT_SET_DASH_AURORA
        L"Ce dashboard n'a pas de dossier d'images documenté : rien n'y est écrit.", // MT_SET_DASH_NONE
        L"ANYLINK 360 EST INCOMPLET", // MT_SET_FIX_TITLE
        L"Des fichiers manquent ou viennent d'une autre version. Les télécharger maintenant ?", // MT_SET_FIX_BODY
        L"De v%s à v%s (%s), environ %s Mo. Plugin, Manager, firmware et le reste changent ensemble, et la version actuelle est sauvegardée.", // MT_M_SET_NEW
        L"Elle est PLUS ANCIENNE : de v%s à v%s (%s), environ %s Mo. Des réglages récents peuvent être ignorés. La version actuelle est sauvegardée. L'installer ?", // MT_M_SET_DOWN_ASK
        L"Vous avez la v%s, mais des fichiers manquent ou viennent d'une autre version. La compléter maintenant (environ %s Mo) ?", // MT_M_SET_FIX
        L"La version publiée (v%s) est antérieure à la vôtre. Rien ne change.", // MT_M_SET_OLDER
        L"La v%s est une version de test. Choisissez le canal de test pour l'installer.", // MT_M_SET_IS_TEST
        L"La v%s ne peut pas être installée directement sur votre version. Utilisez l'installateur PC.", // MT_M_SET_TOO_OLD
        L"Cette version n'a pas de liste de fichiers (update_manifest.json) et ne peut pas être installée sans risque. Rien n'a changé.", // MT_M_SET_NO_LIST
        L"Il manque des fichiers de la v%s, mais cette version n'est pas publiée. Utilisez son paquet ou l'installateur PC.", // MT_M_SET_NOT_PUBLISHED
        L"Les données de la version ne concordent pas (%s). Rien n'a changé.", // MT_M_SET_BAD_LIST
        L"La signature de la version n'est pas valide. Rien n'a changé.", // MT_M_SET_BAD_SIG
        L"Un fichier est endommagé ou incomplet : %s. Rien n'a changé.", // MT_M_SET_SOURCE
        L"Impossible d'écrire %s (disque plein ou retiré ?). La version installée est intacte.", // MT_M_SET_WRITE
        L"Pas assez d'espace libre sur %s. Rien n'a changé.", // MT_M_SET_SPACE
        L"L'installation n'a pas abouti et la version précédente est rétablie (%s).", // MT_M_SET_UNDONE
        L"Tout n'a pas pu être restauré (%s). N'éteignez pas la console : rouvrez le Manager ou utilisez l'installateur PC.", // MT_M_SET_BROKEN
        L"Tout est en v%s. Redémarrez la console pour la charger.", // MT_M_SET_DONE
        L"Retour à la v%s. Redémarrez la console pour la charger.", // MT_M_SET_WENT_BACK
        L"Retour à la v%s. Vos changements ultérieurs dans launch.ini ou pploader.ini sont conservés ; au plus, la ligne d'AnyLink a changé. Redémarrez la console.", // MT_M_SET_BACK_KEPT
        L"Retour à la v%s. Votre launch.ini ou pploader.ini modifié n'a pas pu être adapté : il reste à côté en .bak et l'ancien est revenu. Redémarrez la console.", // MT_M_SET_BACK_SAVED
        L"Il manque un lecteur utilisé par cette installation (par exemple l'USB). Branchez-le et réessayez. Rien n'a changé.", // MT_M_SET_NO_DRIVE
        L"Il n'y a pas de copie complète d'une version précédente.", // MT_M_SET_NO_BACK
        L"Revenir à la v%s ? Vos réglages, mappages et appareils associés restent. Le Manager se rouvre et il faut redémarrer la console.", // MT_M_SET_BACK_ASK
        L"Téléchargement et vérification : %s", // MT_M_SET_DOWNLOADING
        L"Installation de la v%s. N'éteignez pas la console.", // MT_M_SET_APPLYING
        L"Le Manager va se rouvrir pour terminer.", // MT_M_SET_RELAUNCH
        L"L'installation en attente n'a pas pu se terminer et a été annulée. La version installée est intacte.", // MT_M_SET_JOB_FAIL
        L"Choisissez la version avec gauche et droite, puis appuyez sur A.", // MT_M_SET_PICK
        L"Aucune version antérieure publiée.", // MT_M_SET_NO_OLDER
        L"Le plugin de ce paquet vient d'une autre version. Rien n'a changé. Copiez à nouveau le paquet entier.", // MT_IERR_MIXED
        L"ASSISTANT DE MAPPAGE", // MT_PADWIZ_TITLE
        L"TYPE", // MT_PADWIZ_KIND
        L"MANETTE", // MT_PADWIZ_K_PAD
        L"GUITARE", // MT_PADWIZ_K_GUITAR
        L"BATTERIE", // MT_PADWIZ_K_DRUMS
        L"VOLANT", // MT_PADWIZ_K_WHEEL
        L"STICK ARCADE", // MT_PADWIZ_K_STICK
        L"CE MODÈLE", // MT_PADWIZ_S_MODEL
        L"CE MODÈLE, %s SEULEMENT", // MT_PADWIZ_S_BUS
        L"CETTE MANETTE", // MT_PADWIZ_S_ONE
        L"JEU", // MT_PADWIZ_GAME
        L"APPUYER SUR CHAQUE TOUCHE", // MT_PADWIZ_START
        L"EXPORTER POUR RETROBAT", // MT_PADWIZ_EXPORT
        L"SUPPRIMER CE MAPPAGE", // MT_PADWIZ_DELETE
        L"[A ENCORE]", // MT_PADWIZ_SURE
        L"Appuyez sur chaque touche demandée par le dessin. Rien n'est enregistré avant la fin.", // MT_PADWIZ_HINT
        L"Cette manette a déjà un mappage plus précis. Supprimez-le pour enregistrer pour d'autres manettes.", // MT_PADWIZ_SCOPE_HINT
        L"Relâchez tout et ne bougez plus la manette. Si rien ne se passe, appuyez sur une touche et relâchez-la.", // MT_PADWIZ_REST
        L"APPUYEZ ET RELÂCHEZ", // MT_PADWIZ_PRESS
        L"Maintenir 1 s : passer", // MT_PADWIZ_HELP_SKIP
        L"Maintenir deux touches 1 s : retour", // MT_PADWIZ_HELP_BACK
        L"Maintenir deux touches 3 s : annuler", // MT_PADWIZ_HELP_CANCEL
        L"Avec une autre manette : X passer, Y retour, B annuler", // MT_PADWIZ_HELP_OTHER
        L"Vous pouvez appuyer sur deux touches à la fois.", // MT_PADWIZ_PAIR
        L"Déjà utilisé par : %s", // MT_PADWIZ_USED
        L"ESSAYEZ LA MANETTE", // MT_PADWIZ_REVIEW
        L"Maintenir 1 s :  A enregistrer   X retour   B annuler", // MT_PADWIZ_REVIEW_KEYS
        L"Maintenir une touche 1 s : enregistrer", // MT_PADWIZ_REVIEW_NO_A
        L"MAPPAGE ENREGISTRÉ", // MT_PADWIZ_SAVED
        L"ENREGISTREMENT IMPOSSIBLE. L'ancien mappage est intact.", // MT_PADWIZ_SAVE_FAIL
        L"ANNULÉ. Rien n'a été enregistré.", // MT_PADWIZ_CANCELLED
        L"MANETTE DÉCONNECTÉE. Rien n'a été enregistré.", // MT_PADWIZ_LOST
        L"MAPPAGE SUPPRIMÉ", // MT_PADWIZ_DELETED
        L"ENREGISTRÉ : %s", // MT_PADWIZ_EXPORTED
        L"RetroBat connaît déjà cette manette : aucun fichier nécessaire.", // MT_PADWIZ_EXP_KNOWN
        L"Mappez d'abord la manette.", // MT_PADWIZ_EXP_NO_MAP
        L"ENREGISTRÉ", // MT_PADWIZ_SAVED_BADGE
        L"BRUT", // MT_PADTEST_RAW
        L"MAPPÉ", // MT_PADTEST_MAPPED
        L"Cette manette arrive déjà au format Xbox : aucune donnée brute.", // MT_PADTEST_NO_RAW
        L"STICK GAUCHE", // MT_PAD_LS
        L"STICK DROIT", // MT_PAD_RS
        L"HAUT", // MT_PAD_UP
        L"BAS", // MT_PAD_DOWN
        L"GAUCHE", // MT_PAD_LEFT
        L"DROITE", // MT_PAD_RIGHT
        L"CLIC", // MT_PAD_CLICK
        L"TOUCHE VERTE", // MT_PAD_FRET_G
        L"TOUCHE ROUGE", // MT_PAD_FRET_R
        L"TOUCHE JAUNE", // MT_PAD_FRET_Y
        L"TOUCHE BLEUE", // MT_PAD_FRET_B
        L"TOUCHE ORANGE", // MT_PAD_FRET_O
        L"GRATTER VERS LE HAUT", // MT_PAD_STRUM_UP
        L"GRATTER VERS LE BAS", // MT_PAD_STRUM_DOWN
        L"VIBRATO", // MT_PAD_WHAMMY
        L"INCLINER VERS LE HAUT", // MT_PAD_TILT
        L"CAISSE ROUGE", // MT_PAD_DRUM_R
        L"CAISSE JAUNE", // MT_PAD_DRUM_Y
        L"CAISSE BLEUE", // MT_PAD_DRUM_B
        L"CAISSE VERTE", // MT_PAD_DRUM_G
        L"CYMBALE JAUNE", // MT_PAD_CYM_Y
        L"CYMBALE BLEUE", // MT_PAD_CYM_B
        L"CYMBALE VERTE", // MT_PAD_CYM_G
        L"PÉDALE DE GROSSE CAISSE", // MT_PAD_KICK
        L"TOURNER À GAUCHE", // MT_PAD_STEER_L
        L"TOURNER À DROITE", // MT_PAD_STEER_R
        L"ACCÉLÉRATEUR", // MT_PAD_GAS
        L"FREIN", // MT_PAD_BRAKE
        L"EMBRAYAGE", // MT_PAD_CLUTCH
        L"CLAVIER À L'ÉCRAN", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"CONSOLE", // MT_OSK_SYSTEM
        L"MAJ", // MT_OSK_SHIFT
        L"ESPACE", // MT_OSK_SPACE
        L"EFFACER", // MT_OSK_DELETE
        L"VOIR", // MT_OSK_SHOW
        L"MASQUER", // MT_OSK_HIDE
        L"VALIDER", // MT_OSK_OK
        L"ANNULER", // MT_OSK_CANCEL
        L"CLAVIER CONSOLE", // MT_OSK_USE_CONSOLE
        L"A : ÉCRIRE   X : EFFACER   Y : ESPACE   LB/RB : PAGE", // MT_OSK_HELP1
        L"LT/RT : CURSEUR   L3 : MAJ   R3 : LANGUE   START : VALIDER   B : ANNULER", // MT_OSK_HELP2
        L"MAINTENIR A SUR UNE LETTRE : ACCENTS", // MT_OSK_HOLD
        L"PLUS DE PLACE", // MT_OSK_FULL
        L"ICI SEULEMENT LETTRES SANS ACCENT, CHIFFRES ET SYMBOLES", // MT_OSK_BASIC
        L"MINIMUM DE CARACTÈRES : %d", // MT_OSK_SHORT
        L"MANETTE DÉCONNECTÉE : CLAVIER FERMÉ", // MT_OSK_LOST
        L"GUIDE OUVERT : CLAVIER FERMÉ", // MT_OSK_GUIDE
        L"PANNE DU CLAVIER : CELUI DE LA CONSOLE", // MT_OSK_FAIL
        L"PROFILS PAR JEU", // MT_PROF_TITLE
        L"UTILISER LES PROFILS", // MT_PROF_ENABLE
        L"AVIS AU CHANGEMENT", // MT_PROF_NOTICE
        L"NOUVEAU PROFIL", // MT_PROF_NEW
        L"SAISIR LE TITLE ID", // MT_PROF_TYPE_ID
        L"Les 8 caractères du title ID : 0-9 et A-F.", // MT_PROF_ID_HINT
        L"NOM", // MT_PROF_NAME
        L"Le nom du jeu, pour le reconnaître dans la liste.", // MT_PROF_NAME_HINT
        L"COPIER", // MT_PROF_COPY
        L"[Y ENCORE]", // MT_PROF_SURE_Y
        L"EN A DÉJÀ UN", // MT_PROF_HAS
        L"ENDOMMAGÉ", // MT_PROF_BAD
        L"Fichier endommagé : le jeu utilise les réglages globaux. Supprimez-le et recréez-le.", // MT_PROF_DAMAGED
        L"LE PROFIL EST PLEIN. Rien n'a été changé.", // MT_PROF_FULL
        L"Ne change rien pour l'instant.", // MT_PROF_NOTHING
        L"Lignes ignorées : %u", // MT_PROF_IGNORED
        L"Un profil ne garde que ce qui change dans un jeu. Le reste suit les réglages globaux.", // MT_PROF_LIST_HINT
        L"Il s'applique à l'ouverture du jeu et se retire quand vous le quittez.", // MT_PROF_PRIORITY
        L"Choisissez le jeu du nouveau profil. S'il en a déjà un, il s'ouvre.", // MT_PROF_PICK
        L"Choisissez le jeu qui reçoit la copie. S'il a déjà un profil, il est remplacé.", // MT_PROF_PICK_COPY
        L"Le dernier jeu ouvert est en haut. S'il manque le vôtre, ouvrez-le une fois ou saisissez son ID.", // MT_PROF_PICK_HINT
        L"S'APPLIQUE À", // MT_PROF_SECTION
        L"TOUTES LES MANETTES", // MT_PROF_ALL_PADS
        L"GLOBAL", // MT_PROF_GLOBAL
        L"TOUCHE %s", // MT_PROF_BUTTON
        L"COURBE", // MT_PROF_CURVE
        L"LINÉAIRE", // MT_PROF_LINEAR
        L"DOUCE", // MT_PROF_SOFT
        L"RAPIDE", // MT_PROF_FAST
        L"INVERSER %s", // MT_PROF_INVERT
        L"COMMENCE À", // MT_PROF_TRIG_START
        L"À FOND À", // MT_PROF_FULL_PRESS
        L"COURBE DE LA SOURIS", // MT_PROF_MOUSE_CURVE
        L"CLAVIER : %s", // MT_PROF_KEY
        L"CLAVIER 2 : %s", // MT_PROF_KEY2
        L"BOUTON SOURIS : %s", // MT_PROF_MOUSE
        L"TESTER", // MT_PROF_TEST
        L"TEST : appuyez et voyez ce que reçoit le jeu. Maintenez B une seconde pour finir.", // MT_PROF_TEST_HINT
        L"Gauche et droite changent la valeur. X revient au réglage global. Tout s'enregistre seul.", // MT_PROF_EDIT_HINT
        L"Pas d'aperçu pour le clavier et la souris : essayez-les dans le jeu. Le mappage doit être activé dans CLAVIER ET SOURIS.", // MT_PROF_KBM_NOTE
        L"ASSOCIER UNE MANETTE BLUETOOTH", // MT_HUB_WIZ_BT
        L"SE CONNECTER AU WI-FI", // MT_HUB_WIZ_WIFI
        L"ÉTAPE %d SUR %d : %s", // MT_WZ_STEP
        L"ADAPTATEUR", // MT_WZ_S_ADAPTER
        L"TYPE DE MANETTE", // MT_WZ_S_TYPE
        L"MODE D'ASSOCIATION", // MT_WZ_S_HOWTO
        L"RECHERCHE", // MT_WZ_S_SEARCH
        L"CHOISIR ET CONNECTER", // MT_WZ_S_PICK
        L"TEST", // MT_WZ_S_TEST
        L"TERMINÉ", // MT_WZ_S_DONE
        L"EN CAS D'ÉCHEC", // MT_WZ_S_HELP
        L"RÉSEAU", // MT_WZ_S_NETWORK
        L"CONNEXION", // MT_WZ_S_CONNECT
        L"CONTINUER", // MT_WZ_CONTINUE
        L"RÉESSAYER", // MT_WZ_RETRY
        L"TERMINER", // MT_WZ_FINISH
        L"Le plugin AnyLink n'est pas actif. Ouvrez les Réglages puis Installer ou réparer.", // MT_WZ_NO_PLUGIN
        L"Aucun adaptateur Bluetooth détecté. Branchez un adaptateur USB sur la console et patientez.", // MT_WZ_BT_NONE
        L"Il manque un fichier de firmware à l'adaptateur : %s. Installez-le depuis Réglages > Firmware ou copiez-le dans Apps\\AnyLink 360\\firmware, puis rebranchez l'adaptateur.", // MT_WZ_BT_FW
        L"Le firmware AIC8800 est absent ou abîmé (%s). Copiez le dossier firmware\\aic8800 du paquet AnyLink dans Apps\\AnyLink 360\\firmware puis rebranchez l'adaptateur.", // MT_WZ_BT_FW_AIC
        L"Le firmware ne s'est pas chargé (%s). Rebranchez l'adaptateur et consultez le journal dans Diagnostic.", // MT_WZ_BT_FW_FAIL
        L"L'adaptateur démarre. Patientez quelques secondes. Si rien ne change, rebranchez-le.", // MT_WZ_BT_LOADING
        L"L'adaptateur est occupé par l'audio Bluetooth. Appuyez sur X pour couper l'audio. Vos manettes restent connectées.", // MT_WZ_BT_AUDIO
        L"L'adaptateur est occupé à chercher. Attendez qu'il termine.", // MT_WZ_BT_BUSY
        L"L'adaptateur est prêt.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"AUTRE MANETTE BLUETOOTH", // MT_WZ_T_OTHER
        L"CÂBLE OU RÉCEPTEUR SEULEMENT", // MT_WZ_T_CABLE
        L"Débranchez le câble. Si elle est allumée, maintenez PS jusqu'à l'extinction. Maintenez ensuite SHARE et PS jusqu'au clignotement rapide de la barre lumineuse.", // MT_WZ_HOW_DS4
        L"Débranchez le câble et éteignez-la. Maintenez CREATE (à gauche du pavé tactile) et PS jusqu'au clignotement de la barre lumineuse.", // MT_WZ_HOW_DS5
        L"Débranchez le câble. Maintenez le petit bouton SYNC sur la tranche supérieure, près du port USB, jusqu'au défilement des voyants. Il n'est pas sur le dessin.", // MT_WZ_HOW_SWITCH
        L"Détachez le Joy-Con. Maintenez le petit bouton SYNC sur le rail jusqu'au défilement des voyants. Un seul Joy-Con à la fois. Il n'est pas sur le dessin.", // MT_WZ_HOW_JOYCON
        L"Appuyez sur le bouton rouge SYNC : sous le cache des piles (Wii Remote) ou au dos (Wii U Pro). Utilisez SYNC, pas 1 + 2 : AnyLink associe avec SYNC. Les voyants clignotent pendant la détection.", // MT_WZ_HOW_WII
        L"Seuls les modèles Bluetooth conviennent. Allumez-la avec le bouton Xbox puis maintenez le bouton d'association sur la tranche jusqu'au clignotement rapide. Elle se connecte seule.", // MT_WZ_HOW_XBOX
        L"Branchez-la d'abord à la console avec son câble USB et patientez : AnyLink y enregistre l'adresse de l'adaptateur. Débranchez puis appuyez sur PS. Elle se connecte seule.", // MT_WZ_HOW_DS3
        L"Le mode dépend du modèle : voir son manuel. Souvent : allumez avec START + B (Android) ou START + Y (Switch), puis maintenez le bouton d'association 3 secondes.", // MT_WZ_HOW_8BITDO
        L"Consultez le manuel de la manette pour la mettre en mode d'association (visible), puis continuez.", // MT_WZ_HOW_OTHER
        L"Sans association ici : manettes Xbox 360 (sans-fil de la console ou câble) ; Xbox One sans Bluetooth (câble USB ou Xbox Wireless Adapter) ; manettes 2,4 GHz (leur récepteur USB) ; GameCube (adaptateur USB).", // MT_WZ_HOW_CABLE
        L"Recherche. Gardez la manette en mode d'association.", // MT_WZ_BT_SEARCHING
        L"En attente de la connexion de la manette. Appuyez ensuite sur un de ses boutons.", // MT_WZ_BT_WAITING
        L"Connexion à %s. Gardez la manette proche.", // MT_WZ_BT_CONNECTING
        L"Appuyez sur tous les boutons et bougez les sticks. Maintenez B 1 seconde pour finir.", // MT_WZ_BT_TEST
        L"Choisissez votre manette et appuyez sur A.", // MT_WZ_BT_PICK
        L"ASSOCIÉE", // MT_WZ_BT_PAIRED
        L"Choisissez l'association à supprimer. Rien n'est supprimé sans confirmation.", // MT_WZ_BT_PICK_OLD
        L"Aucune association enregistrée.", // MT_WZ_BT_NO_SAVED
        L"Supprimer l'association de %s ? Il faudra l'associer de nouveau.", // MT_WZ_BT_CONFIRM
        L"OUI, SUPPRIMER", // MT_WZ_BT_DELETE
        L"Manette associée et enregistrée. La prochaine fois, allumez-la simplement.", // MT_WZ_BT_SAVED
        L"La manette est connectée. Si elle ne se reconnecte pas à l'allumage, relancez l'assistant.", // MT_WZ_BT_LINKED
        L"UNE AUTRE", // MT_WZ_BT_AGAIN
        L"Aucune manette trouvée.", // MT_WZ_BT_FAIL_NONE
        L"La manette ne s'est pas connectée.", // MT_WZ_BT_FAIL_CONNECT
        L"La manette s'est déconnectée pendant le test.", // MT_WZ_BT_FAIL_LOST
        L"- Rapprochez-la de l'adaptateur et éloignez ou éteignez les autres manettes.", // MT_WZ_BT_TIP_NEAR
        L"- Réinitialisez la manette (voir son manuel) et relancez l'association.", // MT_WZ_BT_TIP_RESET
        L"- Si elle a déjà été associée, supprimez l'ancienne association avec Y.", // MT_WZ_BT_TIP_OLD
        L"ANCIENNES", // MT_WZ_BT_OLD
        L"Le Wi-Fi est désactivé. Activé, AnyLink utilise un adaptateur Wi-Fi USB compatible comme réseau de la console. Effet après redémarrage ; désactivable dans l'écran Wi-Fi.", // MT_WZ_W_OFF
        L"ACTIVER LE WI-FI", // MT_WZ_W_ENABLE
        L"Le Wi-Fi est activé. Redémarrez la console puis rouvrez cet assistant.", // MT_WZ_W_RESTART
        L"Aucun adaptateur Wi-Fi USB compatible. AnyLink ne gère pas le Wi-Fi interne de la console : il se règle dans les paramètres de la Xbox 360.", // MT_WZ_W_NO_ADAPTER
        L"Aucun pilote n'a fonctionné. Rebranchez l'adaptateur ou redémarrez. Vous pouvez aussi choisir le pilote dans l'écran Wi-Fi (Y).", // MT_WZ_W_NO_DRIVER
        L"Le firmware de l'adaptateur est absent ou abîmé. Installez-le depuis Réglages > Firmware et rebranchez-le.", // MT_WZ_W_FW
        L"L'adaptateur ne répond pas. Rebranchez-le.", // MT_WZ_W_ERROR
        L"La console manque de mémoire. AnyLink réessaie tout seul ; fermer le jeu aide.", // MT_WZ_W_MEMORY
        L"L'adaptateur démarre. Patientez quelques secondes.", // MT_WZ_W_STARTING
        L"Adaptateur %04X:%04X prêt, pilote %s, firmware chargé.", // MT_WZ_W_READY
        L"Avec un câble réseau branché, la console reste sur le câble. Le Wi-Fi sert quand il n'y a pas de câble.", // MT_WZ_W_PREFER_CABLE
        L"Le Wi-Fi est prioritaire sur le câble réseau (net_prefer=wifi dans config.ini).", // MT_WZ_W_PREFER_WIFI
        L"ÉCRAN WI-FI", // MT_WZ_W_SCREEN
        L"Choisissez votre réseau et appuyez sur A.", // MT_WZ_W_PICK
        L"Réseau : %s", // MT_WZ_W_JOINING
        L"Réseau rejoint. Test de l'adresse (DHCP), des noms (DNS) et d'Internet.", // MT_WZ_W_TESTING
        L"Connecté, Internet fonctionne. Le réseau est enregistré.", // MT_WZ_W_OK
        L"Réseau rejoint, mais la console utilise le câble : Internet en Wi-Fi non testé. Débranchez le câble et appuyez sur X.", // MT_WZ_W_CABLE
        L"Adresse obtenue, mais le serveur de noms (DNS) ne répond pas. Vérifiez la connexion du routeur et le DNS de la console.", // MT_WZ_W_DNS
        L"Le DNS répond mais pas le serveur de test. Internet peut fonctionner : ce serveur peut être en panne ou bloqué chez vous.", // MT_WZ_W_NOREPLY
        L"Le réseau a renvoyé une autre page. Il demande peut-être une connexion par navigateur, impossible sur la console.", // MT_WZ_W_PORTAL
        L"Le mot de passe semble faux. Appuyez sur A pour le retaper.", // MT_WZ_W_KEY
        L"Signal trop faible ou réseau muet. Rapprochez l'adaptateur ou le routeur.", // MT_WZ_W_SIGNAL
        L"Le routeur a refusé la connexion (code %u). Vérifiez ses filtres et sa limite d'appareils.", // MT_WZ_W_REJECTED
        L"Réseau rejoint, mais aucune adresse reçue (DHCP). Redémarrez le routeur ou vérifiez sa limite d'appareils.", // MT_WZ_W_DHCP
        L"L'adaptateur s'est arrêté ou a été débranché.", // MT_WZ_W_LOST
        L"La connexion n'a pas abouti à temps. Réessayez plus près du routeur.", // MT_WZ_W_TIMEOUT
        L"GARDER LE RÉSEAU", // MT_WZ_W_KEEP
        L"ABANDONNER", // MT_WZ_W_DISCARD
        L"SAUVEGARDE ET RESTAURATION", // MT_BK_TITLE
        L"Enregistrez vos réglages AnyLink dans un fichier et remettez-les plus tard, sur cette console ou une autre.", // MT_BK_INTRO
        L"CRÉER UNE SAUVEGARDE", // MT_BK_NEW
        L"RESTAURER UNE SAUVEGARDE", // MT_BK_RESTORE
        L"Une restauration est en attente. Elle sera appliquée au redémarrage. Ce que vous changez avant peut être perdu.", // MT_BK_PENDING
        L"RETIRER LA RESTAURATION EN ATTENTE", // MT_BK_DROP
        L"Enregistrer sur", // MT_BK_WHERE
        L"Mots de passe et appairages", // MT_BK_SECRETS
        L"Les mots de passe Wi-Fi et les appairages des manettes ne sont PAS enregistrés. Les noms de vos réseaux et manettes le sont.", // MT_BK_NO_SECRETS
        L"Les mots de passe et appairages sont chiffrés avec une phrase que vous choisissez. Si vous l'oubliez, personne ne peut les récupérer.", // MT_BK_WITH_SECRETS
        L"CRÉER", // MT_BK_CREATE
        L"PHRASE DE LA SAUVEGARDE", // MT_BK_PHRASE
        L"SAISISSEZ LA PHRASE À NOUVEAU", // MT_BK_PHRASE_AGAIN
        L"Au moins 8 caractères. Plusieurs mots sans rapport valent mieux qu'un mot de passe court.", // MT_BK_PHRASE_HINT
        L"La phrase doit avoir au moins 8 caractères.", // MT_BK_PHRASE_SHORT
        L"Les deux phrases sont différentes. Rien n'a été enregistré.", // MT_BK_PHRASE_DIFF
        L"En cours. Ne retirez pas le support.", // MT_BK_WORKING
        L"Sauvegarde enregistrée dans :", // MT_BK_DONE
        L"Elle ne contient ni mots de passe ni appairages.", // MT_BK_DONE_PLAIN
        L"Les mots de passe et appairages sont chiffrés. Gardez la phrase : AnyLink ne la conserve pas.", // MT_BK_DONE_SEALED
        L"Lignes non reconnues par AnyLink et laissées de côté, au cas où elles seraient privées : %u", // MT_BK_OMITTED
        L"Lignes non reconnues par AnyLink, gardées seulement dans la partie chiffrée si possible : %u", // MT_BK_OMITTED_SEALED
        L"Aucune sauvegarde. AnyLink les cherche dans %s sur chaque support.", // MT_BK_EMPTY
        L"Choisissez une sauvegarde. Celles marquées (auto) datent d'avant une restauration.", // MT_BK_PICK
        L"auto", // MT_BK_AUTO
        L"Elle ne contient ni mots de passe ni appairages. Ceux d'ici sont conservés.", // MT_BK_HAS_PLAIN
        L"Elle contient des mots de passe et appairages chiffrés. Sans la phrase, vous pouvez restaurer le reste.", // MT_BK_HAS_SEALED
        L"Appareils appairés : %s", // MT_BK_PADS
        L"Réglages", // MT_BK_I_SETTINGS
        L"Réseaux Wi-Fi", // MT_BK_I_WIFI
        L"Profils par jeu", // MT_BK_I_PROFILES
        L"Configurations des manettes", // MT_BK_I_MAPPINGS
        L"Appairages Bluetooth", // MT_BK_I_PAIRING
        L"SAISIR LA PHRASE", // MT_BK_ENTER_PHRASE
        L"RESTAURER CE QUI EST ACTIVÉ", // MT_BK_APPLY
        L"Activez au moins une partie.", // MT_BK_NONE_MARKED
        L"Créée par un AnyLink plus récent. Certains réglages peuvent ne pas servir ici.", // MT_BK_W_NEWER
        L"Elle contient des éléments inconnus ici. Les réglages inconnus sont gardés tels quels ; les fichiers inconnus sont ignorés.", // MT_BK_W_UNKNOWN
        L"Le type de console ou le dashboard diffère. Ceux de cette console sont gardés.", // MT_BK_W_CONSOLE
        L"Les appairages viennent d'un autre adaptateur Bluetooth. Il faudra réappairer ces manettes.", // MT_BK_W_ADAPTER
        L"Réseaux dont il faudra ressaisir le mot de passe : %u", // MT_BK_W_NO_KEY
        L"Tout ne tient pas. Ce que vous avez reste et certains éléments sont laissés.", // MT_BK_W_FULL
        L"Vos réglages actuels sont d'abord copiés dans un autre fichier sur le support d'AnyLink. La restauration est appliquée au redémarrage : rien ne change avant, et ce que vous modifiez maintenant peut être perdu.", // MT_BK_CONFIRM
        L"Cette copie n'a ni mots de passe ni appairages. Cette restauration ne les efface pas.", // MT_BK_CONFIRM_PLAIN
        L"Dans cette copie, mots de passe et appairages sont chiffrés avec la même phrase.", // MT_BK_CONFIRM_SEALED
        L"RESTAURER", // MT_BK_PREPARE
        L"Prêt. Redémarrez la console pour l'appliquer. En cas de problème ensuite, restaurez la sauvegarde marquée (auto).", // MT_BK_READY
        L"PLUS TARD", // MT_BK_LATER
        L"RETIRER", // MT_BK_REMOVE
        L"Annulé. Rien n'a été modifié.", // MT_BK_E_CANCEL
        L"Tout est déjà identique. Rien à restaurer.", // MT_BK_E_NOTHING
        L"Impossible de lire les réglages actuels d'AnyLink. Rien n'a été modifié.", // MT_BK_E_READ
        L"Le support est absent ou refuse l'écriture. Vérifiez-le et réessayez.", // MT_BK_E_DRIVE
        L"Pas assez d'espace libre sur le support. Rien n'a été modifié.", // MT_BK_E_SPACE
        L"Écriture impossible. Le support est peut-être plein, protégé ou retiré. Vos réglages n'ont pas changé.", // MT_BK_E_WRITE
        L"La console n'a pas fourni de nombres aléatoires : rien n'a été chiffré ni enregistré.", // MT_BK_E_RANDOM
        L"C'est trop gros pour une sauvegarde.", // MT_BK_E_BIG
        L"Phrase incorrecte ou partie chiffrée modifiée. Rien de chiffré n'a été restauré.", // MT_BK_E_PHRASE
        L"Cette sauvegarde est endommagée. Rien n'a été modifié.", // MT_BK_E_DAMAGED
        L"Cette sauvegarde demande un AnyLink plus récent. Mettez à jour et réessayez.", // MT_BK_E_NEWER
        L"Ce fichier n'est pas une sauvegarde AnyLink.", // MT_BK_E_OTHER
        L"AnyLink est en cours d'installation ou de mise à jour. Terminez d'abord, puis réessayez.", // MT_BK_E_BUSY
        L"Internet du téléphone par USB", // MT_TETHER
        L"Utilise les données ou le Wi-Fi d'un téléphone Android. Activez le partage USB du téléphone une fois la console démarrée. Expérimental.", // MT_TETHER_HINT
        L"Redémarrez la console pour l'appliquer. Indisponible en mode sans échec ou en mode Cloud.", // MT_TETHER_RESTART
        L"Pas de téléphone. Branchez-le et activez le partage USB.", // MT_TETHER_NONE
        L"Téléphone trouvé, démarrage...", // MT_TETHER_STARTING
        L"Connecté par le téléphone.", // MT_TETHER_CONNECTED
        L"Le téléphone répond, mais dit qu'il n'a pas de connexion.", // MT_TETHER_NO_DATA
        L"Le Wi-Fi est utilisé et passe en premier.", // MT_TETHER_WAIT_WIFI
        L"Le téléphone n'a pas démarré. Désactivez puis réactivez le partage USB.", // MT_TETHER_ERROR
        L"Mémoire insuffisante. Nouvel essai automatique.", // MT_TETHER_LOW_MEMORY
        L"Indisponible sur cette console ou pour ce démarrage.", // MT_TETHER_UNAVAILABLE
        L"NOUVEL APPAREIL, HORS TABLES", // MT_NEWDEV
        L"Ce démarrage : normal.", // MT_CG_NOW_NORMAL
        L"Ce démarrage : mode Cloud", // MT_CG_NOW_CLOUD
        L"Mode Cloud", // MT_CG_MODE
        L"UNE FOIS", // MT_CG_ONCE
        L"TOUJOURS", // MT_CG_ALWAYS
        L"Tout AnyLink fonctionne, mais les jeux GodStix et NexusPlay peuvent ne pas démarrer ou figer la console.", // MT_CG_H_OFF
        L"Le prochain démarrage sert à jouer dans le cloud. Le suivant redevient normal tout seul.", // MT_CG_H_ONCE
        L"Tous les démarrages servent à jouer dans le cloud jusqu'à ce que vous le changiez ici.", // MT_CG_H_ALWAYS
        L"En mode Cloud : pas de son du jeu sur casque Bluetooth ou USB, ni AmpJack, ni Wi-Fi USB, ni panneau du Guide, et les manettes non Xbox n'atteignent pas le jeu.", // MT_CG_LOSES
        L"Les changements comptent au prochain démarrage. Après un jeu cloud, ne revenez pas au dashboard, éteignez complètement la console. Quitter le jeu peut finir en anneau rouge.", // MT_CG_AFTER
        L"Test : démarrer aussi", // MT_CG_TEST
        L"RIEN", // MT_CG_T_NONE
        L"PATCHS USB", // MT_CG_T_KERNEL
        L"MANETTES", // MT_CG_T_PADS
        L"PANNEAU GUIDE", // MT_CG_T_GUIDE
        L"Pour jouer, laissez sur RIEN. Sert à trouver quelle partie d'AnyLink gêne. Le mode Cloud démarre avec cette partie en plus. Si le jeu ne démarre pas ou si la console se fige, éteignez-la et notez laquelle.", // MT_CG_TEST_HELP
        L"CONNEXION", // MT_BT_ST_CONNECTING
        L"DÉCONNEXION", // MT_BT_ST_CLOSING
        L"ÉCHEC", // MT_BT_ST_FAILED
        L"Appuyez sur le bouton de la manette", // MT_BT_PRESS_PAD
        L"FORMAT DE L'ÉCRAN", // MT_CFG_SCREEN_SHAPE
        L"TAILLE DU TEXTE", // MT_CFG_TEXT_SIZE
        L"NORMALE", // MT_TEXT_NORMAL
        L"GRANDE", // MT_TEXT_LARGE
        L"L'image est correcte ? Sans confirmation, retour au réglage précédent dans %u s.", // MT_SCREEN_ASK
        L"CONSERVER", // MT_SCREEN_KEEP
        L"RÉGLAGE D'ÉCRAN PRÉCÉDENT RÉTABLI", // MT_SCREEN_REVERTED
        L"REDÉMARRER APPAREILS", // MT_DV_TITLE
        L"TOUS", // MT_DV_ALL
        L"AUDIO USB", // MT_DV_AUDIO
        L"MANETTES USB", // MT_DV_PADS
        L"ATTENDEZ", // MT_DV_WAIT
        L"AUCUN", // MT_DV_ABSENT
        L"PRÊT", // MT_DV_READY
        L"PARTAGÉ", // MT_DV_SHARED
        L"SANS RÉPONSE", // MT_DV_NO_ANSWER
        L"Redémarre les appareils USB gérés par AnyLink 360, sans les débrancher. Les clés USB, les hubs et les manettes Xbox 360 et Xbox One ne sont jamais touchés.", // MT_DV_HELP
        L"Un appareil n'est pas revenu. La console ne peut pas couper le courant d'un port USB : éteignez-la, débranchez l'appareil 10 secondes, rebranchez-le et rallumez-la.", // MT_DV_POWER
        L"Redémarrer maintenant ? Le son, le réseau ou les manettes peuvent s'arrêter jusqu'à une demi-minute. Tout revient seul.", // MT_DV_ASK
        L"La manette que vous utilisez en dépend et va se déconnecter. Si elle ne revient pas, appuyez sur son bouton.", // MT_DV_ASK_PAD
        L"NON", // MT_DV_NO
        L"OUI", // MT_DV_YES
        L"Redémarrage en cours. Vous pouvez quitter cet écran, il se termine seul.", // MT_DV_RUNNING
        L"Impossible en mode Cloud ou pendant un jeu cloud.", // MT_DV_CLOUD
        L"Une mise à jour est en cours de téléchargement ou de copie. Réessayez ensuite.", // MT_DV_UPDATE
        L"La console démarre encore. Réessayez dans quelques secondes.", // MT_DV_BOOT
        L"PARTAGÉ : une partie de cet appareil n'appartient pas à AnyLink 360, une clé USB par exemple. Il n'a pas été touché.", // MT_DV_SHARED_HELP
        L"Fermeture des appareils. La console redémarre.", // MT_DV_CLOSING
        L"SONS DU MANAGER", // MT_CFG_SOUNDS
        L"VOLUME DES SONS", // MT_CFG_SOUND_VOLUME
        L"PLUGINS DE LA CONSOLE", // MT_PL_TITLE
        L"CHARGÉ", // MT_PL_LOADED
        L"DÉSACTIVÉ", // MT_PL_OFF
        L"SANS FICHIER", // MT_PL_MISSING
        L"%s lit ce fichier au démarrage.", // MT_PL_READS
        L"Non utilisé : %s est lu avant.", // MT_PL_SHADOW
        L"Aucun launch.ini ni pploader.ini sur le disque, les clés USB ou les unités mémoire. Si le vôtre est sur une clé USB, branchez-la et rouvrez cet écran.", // MT_PL_NONE
        L"A désactive le plugin choisi ou le réactive. Son fichier n'est pas supprimé.", // MT_PL_HELP
        L"Désactiver ce plugin ? Il reste dans cette liste pour le réactiver et une copie du ini est gardée en .anylink.bak. Appliqué au redémarrage.", // MT_PL_ASK_OFF
        L"Réactiver ce plugin ? Il reprend son slot ou, s'il est occupé, le premier libre. Appliqué au redémarrage.", // MT_PL_ASK_ON
        L"C'est AnyLink. Au redémarrage, ses manettes, le Bluetooth et le réseau ne marcheront plus : gardez une manette Xbox 360. Pour le réactiver, ouvrez ce Manager et revenez à cet écran.", // MT_PL_ASK_SELF
        L"OUI, DÉSACTIVER", // MT_PL_YES_OFF
        L"OUI, ACTIVER", // MT_PL_YES_ON
        L"Enregistré. Appliqué au redémarrage de la console.", // MT_PL_DONE
        L"Avec ABadAvatar ou XeUnshackle, relancez l'exploit après le redémarrage.", // MT_PL_RERUN
        L"Ce launch.ini est dans la mémoire flash de la console et AnyLink n'y écrit pas. Modifiez-le avec DashLaunch.", // MT_PL_FLASH
        L"Le fichier a changé depuis sa lecture. Rien n'a été modifié ; vérifiez la liste et recommencez.", // MT_PL_E_CHANGED
        L"Les 5 slots sont occupés. Désactivez d'abord un autre plugin.", // MT_PL_E_FULL
        L"Ce ini ne peut pas être lu ou modifié sans risque : abîmé, en UTF-16 ou de plus de 16 Ko. Rien n'a été modifié.", // MT_PL_E_READ
        L"Impossible d'enregistrer. Vérifiez que l'unité a de la place et n'est pas protégée en écriture.", // MT_PL_E_WRITE
        L"La date de la console est incorrecte (ex. 2005). Appuyez sur Y dans Test de vitesse pour synchroniser.", // MT_M_TLS_CLOCK_BAD
        L"SYNCHRO HORLOGE", // MT_CLOCK_SYNC_BTN
        L"SYNCHRO HORLOGE...", // MT_CLOCK_SYNCING
        L"HORLOGE SYNCHRONISÉE", // MT_CLOCK_SYNC_OK
        L"ÉCHEC SYNCHRO HORLOGE", // MT_CLOCK_SYNC_FAIL
        L"DASHBOARD À LA SORTIE", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- RU
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"АУДИО BLUETOOTH", // MT_HUB_AUDIO_BT
        L"АУДИО USB", // MT_HUB_AUDIO_USB
        L"ГЕЙМПАДЫ И УСТРОЙСТВА", // MT_HUB_CONTROLS
        L"ДИАГНОСТИКА", // MT_HUB_DIAG
        L"НАСТРОЙКИ", // MT_HUB_CONFIG
        L"ЯЗЫК", // MT_LANGUAGE
        L"ЗАХВАТ USB HID", // MT_CTRL_CAPTURE
        L"БАТАРЕЯ", // MT_CTRL_BATTERY
        L"ВИРТУАЛЬНЫЙ ГЕЙМПАД XINPUT", // MT_CTRL_VIRTUAL
        L"УНИВЕРС. HID (ЭКСП.)", // MT_CTRL_GENERIC
        L"КЛАВИАТУРА / МЫШЬ", // MT_CTRL_KBM
        L"ТЕСТ ГЕЙМПАДА / ВИБРАЦИЯ", // MT_CTRL_TEST
        L"ПЕРЕНАЗНАЧИТЬ КНОПКИ", // MT_CTRL_REMAP
        L"ВКЛ", // MT_ON
        L"ВЫКЛ", // MT_OFF
        L"АВТО", // MT_DEFAULT
        L"НЕТ", // MT_NONE
        L"ВКЛЮЧЕНО", // MT_ENABLED
        L"ВЫКЛЮЧЕНО", // MT_DISABLED
        L"НЕТ ДАННЫХ", // MT_NO_REPORT
        L"ПО КАБЕЛЮ", // MT_WIRED
        L"ПЕРЕНАЗНАЧЕНИЕ УПРАВЛЕНИЯ", // MT_REMAP_TITLE
        L"Нажмите кнопку для назначения...", // MT_REMAP_WAIT
        L"Назначено", // MT_REMAP_DONE
        L"Кнопка не обнаружена (время вышло)", // MT_REMAP_TIMEOUT
        L"СБРОСИТЬ НА АВТО", // MT_REMAP_RESET
        L"ВЫБРАТЬ", // MT_PROMPT_SELECT
        L"НАЗАД", // MT_PROMPT_BACK
        L"ИЗМЕНИТЬ", // MT_PROMPT_CHANGE
        L"ЗАБЫТЬ BT", // MT_PROMPT_FORGET
        L"ЗАХВАТ", // MT_PROMPT_CAPTURE
        L"СБРОС", // MT_PROMPT_RESET
        L"НАСТРОЙКИ СОХРАНЕНЫ", // MT_TOAST_SAVED
        L"ПЕРЕПОДКЛЮЧИТЕ УСТРОЙСТВО", // MT_TOAST_REPLUG
        L"НАЗНАЧЕНИЯ СБРОШЕНЫ", // MT_TOAST_RESET
        L"ЗАХВАТ HID ВЫКЛ. Включите его в строке 1 и подключите снова.", // MT_CAPTURE_OFF
        L"НЕТ ГЕЙМПАДА HID (USB / BT)", // MT_NO_HID
        L"BLUETOOTH A2DP / HFP И УПРАВЛЕНИЕ ЗВУКОМ", // MT_HUB_SUBTITLE
        L"ВЫХОД", // MT_EXIT
        L"[НАЖМИТЕ A]", // MT_PRESS_A
        L"ГОТОВО", // MT_READY
        L"ЗАПУСК", // MT_INIT
        L"ОЖИДАНИЕ", // MT_WAITING
        L"АКТИВНО", // MT_ACTIVE
        L"СВОБОДНО", // MT_FREE
        L"ПОДКЛЮЧЕНО", // MT_CONNECTED
        L"НЕДОСТУПНО", // MT_UNAVAILABLE
        L"ПЛАГИН АКТИВЕН: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"ВНИМАНИЕ: ПЛАГИН AnyLink360.xex НЕ НАЙДЕН", // MT_PLUGIN_NOT_FOUND
        L"ПЛАГИН НА ДИСКЕ - ПЕРЕЗАГРУЗИТЕ КОНСОЛЬ", // MT_PLUGIN_ON_DISK
        L"ДОБАВЬТЕ AnyLink360.xex В DASHLAUNCH (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"(A) - ПОВТОРИТЬ, (B) - ВЕРНУТЬСЯ", // MT_PLUGIN_RETRY_HINT
        L"ПОИСК УСТРОЙСТВ BT", // MT_BT_SCAN
        L"ОСТАНОВИТЬ ПОИСК BT", // MT_BT_STOP_SCAN
        L"[ПОИСК...]", // MT_BT_SCANNING
        L"ОТКЛЮЧИТЬ УСТРОЙСТВО", // MT_BT_DISCONNECT
        L"ЗАБЫТЬ СОХРАНЕННОЕ", // MT_BT_FORGET
        L"ПОДКЛЮЧИТЬ", // MT_PROMPT_CONNECT
        L"ОТКЛЮЧИТЬ", // MT_PROMPT_DISCONNECT
        L"АУДИОВЫХОД L/R И МИКРОФОН HFP", // MT_AUDIO_HDR
        L"ГРОМКОСТЬ BLUETOOTH", // MT_AUDIO_VOL
        L"БЕЗ ЗВУКА", // MT_AUDIO_MUTE
        L"РЕЖИМ A2DP / HFP", // MT_AUDIO_PROFILE
        L"ТОН 440 ГЦ", // MT_AUDIO_TONE
        L"СОХРАНИТЬ CONFIG.INI", // MT_AUDIO_SAVE
        L"УСТРОЙСТВО USB", // MT_USB_DEVICE
        L"КАНАЛЫ USB", // MT_USB_CHANNELS
        L"ГРОМКОСТЬ USB", // MT_USB_VOL
        L"USB БЕЗ ЗВУКА", // MT_USB_MUTE
        L"ВЫХОД ЗВУКА", // MT_USB_OUTPUT
        L"ПРОВЕРИТЬ КАНАЛЫ", // MT_USB_TEST
        L"ОБНОВИТЬ ЖУРНАЛ", // MT_DIAG_REFRESH
        L"ПОСЛЕДНИЕ СТРОКИ AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"СОХРАНИТЬ НАСТРОЙКИ", // MT_CFG_SAVE
        L"ПОДКЛЮЧИТЬ ПОСЛЕДНЕЕ BT", // MT_CFG_RECONNECT
        L"ЗАБЫТЬ СОХРАНЕННОЕ BT", // MT_CFG_FORGET
        L"ПРОВЕРИТЬ IPC", // MT_CFG_IPC
        L"ТЕМА / ЦВЕТ", // MT_THEME
        L"ВЫЙТИ В DASHBOARD", // MT_CFG_EXIT
        L"ЗЕЛЕНЫЙ", // MT_THEME_GREEN
        L"СИНИЙ", // MT_THEME_BLUE
        L"КРАСНЫЙ", // MT_THEME_RED
        L"ОРАНЖЕВЫЙ", // MT_THEME_ORANGE
        L"ФИОЛЕТОВЫЙ", // MT_THEME_PURPLE
        L"ТЕСТ ГЕЙМПАДА И ВИБРАЦИИ", // MT_TESTER_TITLE
        L"ДЕРЖАТЬ X: ВИБРАЦИЯ  |  Y: СБРОС МИН/МАКС  |  B: НАЗАД", // MT_TESTER_HOLD_HINT
        L"ВИБРАЦИЯ У ВЫБРАННОГО ИГРОКА (0,7 С)", // MT_TESTER_VIB_TOAST
        L"НЕТ ГЕЙМПАДА НА ЭТОМ ПОРТУ", // MT_TESTER_NO_PAD
        L"A = ЗАХВАТ | ВЛЕВО/ВПРАВО = ИЗМЕНИТЬ | X = СБРОС", // MT_REMAP_HINT
        L"ОТКЛЮЧИТЬ ГЕЙМПАДЫ BT", // MT_CTRL_DISCONNECT_PADS
        L"СБРОСИТЬ НАЗНАЧЕНИЯ КНОПОК", // MT_CTRL_RESET_REMAP
        L"ПОЛНЫЙ СБРОС (ВСЕ + BT)", // MT_CFG_FACTORY_RESET
        L"ОТКЛЮЧЕНИЕ ГЕЙМПАДОВ BT...", // MT_TOAST_PADS_DISCONNECTED
        L"НАЖМИТЕ A ЕЩЕ РАЗ ДЛЯ ПОЛНОГО СБРОСА", // MT_TOAST_FACTORY_CONFIRM
        L"ПОЛНЫЙ СБРОС ВЫПОЛНЕН - ВСЕ BT ЗАБЫТЫ", // MT_TOAST_FACTORY_DONE
        L"ОТКЛ. ГЕЙМПАДЫ", // MT_PROMPT_DISC_PADS
        L"Устройство забыто и удалено", // MT_TOAST_FORGOTTEN
        L"Не удалось забыть устройство", // MT_TOAST_FORGET_FAIL
        L"Сохраненное устройство забыто (настройки очищены)", // MT_TOAST_FORGOTTEN_CONFIG
        L"Ошибка при удалении устройства", // MT_TOAST_FORGET_CONFIG_FAIL
        L"Отключение устройства BT...", // MT_TOAST_DISCONNECTING
        L"Остановка поиска BT...", // MT_TOAST_STOP_SCAN
        L"Поиск устройств...", // MT_TOAST_SCANNING
        L"Адаптер BT не готов", // MT_TOAST_ADAPTER_NOT_READY
        L"Отключение активного соединения...", // MT_TOAST_DISCONNECTING_LINK
        L"Установка соединения ACL/AVDTP...", // MT_TOAST_CONNECTING_LINK
        L"Не удалось начать подключение", // MT_TOAST_CONNECT_FAIL
        L"Звук выключен", // MT_TOAST_AUDIO_MUTED
        L"Звук включен", // MT_TOAST_AUDIO_UNMUTED
        L"РЕЖИМ ЧАТА: HFP + МИКРОФОН (8 КГЦ SCO)", // MT_TOAST_PROFILE_CHAT
        L"РЕЖИМ ИГРЫ: A2DP СТЕРЕО (48 КГЦ)", // MT_TOAST_PROFILE_GAME
        L"ТОН 440 ГЦ ВКЛ", // MT_TOAST_TONE_ON
        L"ТОН 440 ГЦ ВЫКЛ", // MT_TOAST_TONE_OFF
        L"Звук и профиль сохранены в config.ini", // MT_TOAST_AUDIO_SAVED
        L"АУДИО USB: подключите ЦАП или гарнитуру UAC1 заново", // MT_TOAST_USB_DAC_HINT
        L"Звук USB выключен", // MT_TOAST_USB_MUTED
        L"Звук USB включен", // MT_TOAST_USB_UNMUTED
        L"Проверка каналов USB (по 600 мс)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI СОХРАНЕН (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"ЗАХВАТ HID ВКЛЮЧЕН: ПЕРЕПОДКЛЮЧИТЕ ГЕЙМПАД", // MT_TOAST_HID_ON
        L"ЗАХВАТ HID ВЫКЛЮЧЕН", // MT_TOAST_HID_OFF
        L"ВИРТУАЛЬНЫЙ ГЕЙМПАД XINPUT ВКЛЮЧЕН", // MT_TOAST_PAD_ON
        L"ВИРТУАЛЬНЫЙ ГЕЙМПАД XINPUT ВЫКЛЮЧЕН", // MT_TOAST_PAD_OFF
        L"УНИВЕРС. HID ВКЛ: ПОДКЛЮЧИТЕ ГЕЙМПАД СНОВА", // MT_TOAST_GENERIC_ON
        L"УНИВЕРС. HID ВЫКЛ", // MT_TOAST_GENERIC_OFF
        L"КЛАВИАТУРА/МЫШЬ HID ВКЛ: ПЕРЕПОДКЛЮЧИТЕ (ЭКСП.)", // MT_TOAST_KBM_ON
        L"КЛАВИАТУРА/МЫШЬ HID ВЫКЛ", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG ОБНОВЛЕН", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI СОХРАНЕН", // MT_TOAST_CONFIG_SAVED
        L"ПОДКЛЮЧЕНИЕ ПОСЛЕДНЕГО УСТРОЙСТВА...", // MT_TOAST_RECONNECTING
        L"В CONFIG.INI НЕТ ПРЕДЫДУЩЕГО УСТРОЙСТВА", // MT_TOAST_NO_PREV
        L"IPC v3.1 АКТИВЕН (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"ПЛАГИН НЕ ОБНАРУЖЕН", // MT_TOAST_PLUGIN_MISSING
        L"ПОДКЛЮЧЕНО (ЗАПУСК...)  %04X:%04X", // MT_DEV_INIT_FORMAT
        L"НЕ НАЙДЕНО - ПОДКЛЮЧИТЕ ЦАП/ГАРНИТУРУ UAC1", // MT_DEV_NOT_DETECTED
        L"НЕТ ОШИБОК", // MT_NO_ERRORS
        L"[НЕТ ГЕЙМПАДА]", // MT_PAD_NONE
        L"ГЕЙМПАД", // MT_TAG_PAD
        L"КЛАВИАТУРА", // MT_TAG_KEYBOARD
        L"МЫШЬ", // MT_TAG_MOUSE
        L"[Аудио] ", // MT_TAG_AUDIO
        L"ПОДКЛЮЧЕНИЕ ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL ПОДКЛЮЧЕН", // MT_STATE_ACL_CONNECTED
        L"ЗВУК A2DP АКТИВЕН", // MT_STATUS_A2DP_ACTIVE
        L"ОШИБКА СОЕДИНЕНИЯ", // MT_STATUS_LINK_ERROR
        L"АВТО USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"ТОЛЬКО BT", // MT_ROUTE_BT_ONLY
        L"ТОЛЬКО USB", // MT_ROUTE_USB_ONLY
        L"АУДИО USB ВЫКЛЮЧЕНО (usb_audio_enabled=0 в config.ini)", // MT_USB_AUDIO_DISABLED
        L"AnyLink360.log НЕ НАЙДЕН в Apps\\AnyLink 360", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | УСТРОЙСТВ: %u", // MT_DEVICES_FORMAT
        L"НАЗНАЧЕНИЕ ПО ШАГАМ (МАСТЕР)", // MT_REMAP_WIZARD
        L"ОБМЕНЯТЬ A / B", // MT_REMAP_SWAP_AB
        L"МАСТЕР ЗАПУЩЕН", // MT_WIZ_START
        L"ШАГ ПРОПУЩЕН", // MT_WIZ_SKIP
        L"НАЗНАЧЕНИЕ ЗАВЕРШЕНО", // MT_WIZ_DONE
        L"X = ПРОПУСТИТЬ", // MT_WIZ_SKIP_NOW
        L"ОСТАЛОСЬ %u С", // MT_WIZ_SECONDS
        L"ЛЕВЫЙ СТИК: ВПРАВО", // MT_AXIS_LX
        L"ЛЕВЫЙ СТИК: ВВЕРХ", // MT_AXIS_LY
        L"ПРАВЫЙ СТИК: ВПРАВО", // MT_AXIS_RX
        L"ПРАВЫЙ СТИК: ВВЕРХ", // MT_AXIS_RY
        L"A / B ОБМЕНЯНЫ", // MT_TOAST_SWAP_AB_ON
        L"A / B ВОССТАНОВЛЕНЫ", // MT_TOAST_SWAP_AB_OFF
        L"НАЗНАЧЕНИЕ ОТМЕНЕНО", // MT_WIZ_CANCELLED
        L"ОЖИДАНИЕ", // MT_STATE_IDLE
        L"ОТКРЫТИЕ L2CAP...", // MT_STATE_OPENING_L2CAP
        L"СОГЛАСОВАНИЕ AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"ГОЛОС HFP/SCO АКТИВЕН", // MT_STATE_HFP_ACTIVE
        L"НЕИЗВЕСТНО", // MT_STATE_UNKNOWN
        L"АДАПТЕР: %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"ГРОМКОСТЬ/ЗВУК/РЕЖИМ", // MT_CFG_SAVE_HINT
        L"[ЗАПУСК]", // MT_STATE_STARTING
        L"НЕЙТРАЛЬНО", // MT_STATE_NEUTRAL
        L"СОСТАВНОЕ", // MT_TAG_COMPOSITE
        L"РАСШИРЕННЫЙ РЕЖИМ", // MT_ADVANCED_MODE
        L"РАСШИРЕННЫЙ РЕЖИМ ВКЛ", // MT_ADVANCED_ON
        L"РАСШИРЕННЫЙ РЕЖИМ ВЫКЛ", // MT_ADVANCED_OFF
        L"ПОДКЛЮЧИТЕ ГЕЙМПАД (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"КЛАВИАТУРА И МЫШЬ", // MT_KBM_TITLE
        L"ВКЛЮЧИТЬ КЛАВИАТУРУ / МЫШЬ", // MT_KBM_ENABLE
        L"ЧУВСТВИТЕЛЬНОСТЬ МЫШИ", // MT_KBM_SENS
        L"МЕРТВАЯ ЗОНА МЫШИ", // MT_KBM_DEAD
        L"ИНВЕРСИЯ МЫШИ Y", // MT_KBM_INVERT
        L"ПЕРЕНАЗНАЧИТЬ КЛАВИАТУРУ", // MT_KBM_REMAP_KEYS
        L"ПЕРЕНАЗНАЧИТЬ МЫШЬ", // MT_KBM_REMAP_MOUSE
        L"СБРОСИТЬ КЛАВИАТУРУ / МЫШЬ", // MT_KBM_RESET
        L"НАЖМИТЕ КЛАВИШУ...", // MT_KBM_PRESS_KEY
        L"НАЖМИТЕ КНОПКУ МЫШИ...", // MT_KBM_PRESS_MOUSE
        L"КЛАВИАТУРА/МЫШЬ ВКЛ (ПРИ НЕОБХОДИМОСТИ ПЕРЕПОДКЛЮЧИТЕ)", // MT_KBM_MAP_ON
        L"КЛАВИАТУРА/МЫШЬ ВЫКЛ", // MT_KBM_MAP_OFF
        L"ТЕСТ СТИКОВ", // MT_ANALOG_TITLE
        L"ЛЕВЫЙ СТИК", // MT_ANALOG_LEFT
        L"ПРАВЫЙ СТИК", // MT_ANALOG_RIGHT
        L"ДВИГАЙТЕ СТИКИ И КУРКИ", // MT_ANALOG_HINT
        L"МЕРТВАЯ ЗОНА", // MT_ANALOG_DZ
        L"ВНУТРИ", // MT_ANALOG_INSIDE
        L"СНАРУЖИ", // MT_ANALOG_OUTSIDE
        L"СЛЕДУЙТЕ ЗА ТОЧКОЙ (КРУГОВОЙ ТЕСТ)", // MT_ANALOG_FOLLOW
        L"ГАЛЕРЕЯ ВИДОВ ГЕЙМПАДА", // MT_LAYOUTS_TITLE
        L"ВЛЕВО/ВПРАВО ИЛИ A: СМЕНИТЬ ВИД", // MT_LAYOUTS_HINT
        L"КНОПКА ПРОПУЩЕНА (ВЫКЛ)", // MT_REMAP_TARGET_OFF
        L"КНОПКА СБРОШЕНА (АВТО)", // MT_REMAP_TARGET_AUTO
        L"ИСКЛЮЧЕНИЕ УДАЛЕНО", // MT_EXC_REMOVED
        L"ИГРА ИСКЛЮЧЕНА (ЭМУЛЯЦИЯ ВЫКЛ)", // MT_EXC_ADDED
        L"СПИСОК ОБНОВЛЕН", // MT_LIST_UPDATED
        L"START+BACK 2 С: ОТМЕНА  |  ЖДИТЕ 8 С: ПРОПУСК", // MT_WIZ_HOLD_CANCEL
        L"АУДИО USB DS4/PS5", // MT_DS4_AUDIO
        L"ЛЕВЫЙ СТИК -> КРЕСТОВИНА (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"ЛЕВЫЙ СТИК -> КРЕСТОВИНА ВКЛ", // MT_TOAST_LS_DPAD_ON
        L"ЛЕВЫЙ СТИК -> КРЕСТОВИНА ВЫКЛ", // MT_TOAST_LS_DPAD_OFF
        L"МАСТЕР УСТАНОВКИ", // MT_INST_MENU_ITEM
        L"МАСТЕР УСТАНОВКИ v6.1", // MT_INST_TITLE
        L"1/5  ВЫБЕРИТЕ ЯЗЫК", // MT_INST_STEP_LANG
        L"2/5  ТИП КОНСОЛИ", // MT_INST_STEP_HACK
        L"3/5  ИСТОЧНИК И ПАРАМЕТРЫ", // MT_INST_STEP_OPTS
        L"4/5  СЛОТЫ DASHLAUNCH", // MT_INST_STEP_SLOTS
        L"5/5  УСТАНОВКА ANYLINK 360", // MT_INST_STEP_RUN
        L"Выберите язык для начала установки (меняется сразу).", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini на Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini на Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Эксперимент)", // MT_INST_HACK_PP
        L"ИСТОЧНИК ФАЙЛОВ", // MT_INST_SRC
        L"GITHUB (ОНЛАЙН)", // MT_INST_SRC_ONLINE
        L"ЛОКАЛЬНЫЕ ФАЙЛЫ (БЕЗ СЕТИ)", // MT_INST_SRC_LOCAL
        L"ЦЕЛЕВОЙ ДИСК", // MT_INST_DRIVE
        L"ВКЛЮЧИТЬ USB ETHERNET (1G / 100M)", // MT_INST_USB_ETH
        L"СЛОТ ПЛАГИНА", // MT_INST_SLOT_LABEL
        L"АВТО (ПЕРВЫЙ СВОБОДНЫЙ)", // MT_INST_SLOT_AUTO
        L"УДАЛИТЬ ОТМЕЧЕННЫЕ ПЛАГИНЫ", // MT_INST_RM_CONFLICTS
        L"НАЧАТЬ УСТАНОВКУ", // MT_INST_START_BTN
        L"ДАЛЕЕ", // MT_INST_NEXT
        L"ПЕРЕЙТИ В MANAGER", // MT_INST_SKIP
        L"ПЕРЕЗАГРУЗИТЬ КОНСОЛЬ", // MT_INST_REBOOT
        L"ПОВТОРИТЬ", // MT_INST_RETRY
        L"ОТКРЫТЬ MANAGER", // MT_INST_OPEN_MGR
        L"ОПРЕДЕЛЕНО", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3: AnyLink360.xex и launch.ini устанавливаются на Hdd1:.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle: AnyLink360.xex на Hdd1:, launch.ini сохраняется в Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader: AnyLink360.xex и pploader.ini помещаются в Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Найдена старая версия AnyLink -> будет заменена последней.", // MT_INST_OLD_FOUND
        L"Есть конфликтующие плагины: поднимитесь и отметьте, что убрать.", // MT_INST_CONFLICTS_FOUND
        L"ДОСТУПНО ОБНОВЛЕНИЕ НА GITHUB", // MT_INST_UPD_TITLE
        L"Доступна новая версия AnyLink 360. Установить сейчас или пропустить?", // MT_INST_UPD_BODY
        L"УСТАНОВИТЬ ОБНОВЛЕНИЕ", // MT_INST_UPD_NOW
        L"ПОКА ПРОПУСТИТЬ", // MT_INST_UPD_SKIP
        L"СВОБОДЕН", // MT_INST_SLOT_FREE
        L"КОНФЛИКТ", // MT_INST_SLOT_CONFLICT
        L"РЕЖИМ CLOUD GAMING (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"ТРЕБУЕТСЯ ПЕРЕЗАГРУЗКА", // MT_CLOUD_MODE_RESTART
        L"Режим cloud gaming ВКЛЮЧЕН. AmpJack и звук Bluetooth в этом режиме недоступны. Перезагрузите консоль, чтобы применить.", // MT_CLOUD_MODE_ON
        L"Режим cloud gaming ВЫКЛЮЧЕН. AmpJack и звук Bluetooth снова доступны. Перезагрузите консоль, чтобы применить.", // MT_CLOUD_MODE_OFF
        L"ИНВЕРСИЯ МЫШИ X", // MT_KBM_INVERT_X
        L"МЫШЬ НА ПРАВЫЙ СТИК", // MT_KBM_MOUSE_TO_STICK
        L"ИСПРАВЛЕНИЯ ВЫХОДА ИЗ CLOUD (ЭКСПЕРИМЕНТ)", // MT_CLOUD_EXIT_FIX_LABEL
        L"ПРЯМОЕ ПРИЦЕЛИВАНИЕ (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"ДОБАВЬТЕ AnyLink360.xex В Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER НЕ ЗАГРУЗИЛ AnyLink360.xex - СМ. manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"ID ИГРЫ", // MT_MH_TITLE_ID
        L"КАМЕРА", // MT_MH_CAMERA
        L"КАМЕРА НАЙДЕНА", // MT_MH_CAMERA_MATCHED
        L"НЕТ КАМЕРЫ", // MT_MH_NO_CAMERA
        L"ВВОД КЛАВИАТУРА/МЫШЬ", // MT_MH_KBM_INPUT
        L"СТРОКИ КАМЕРЫ", // MT_MH_CAMERA_LINES
        L"ПОСЛЕДНЕЕ ИСПОЛЬЗОВАНИЕ", // MT_MH_LAST_USE
        L"ОБНОВИТЬ", // MT_MH_REFRESH
        L"СОСТОЯНИЕ ОБНОВЛЕНО", // MT_MH_REFRESHED
        L"ОТЧЕТ ОБ УСТРОЙСТВЕ", // MT_DEVREP_TITLE
        L"СОЗДАТЬ", // MT_DEVREP_GENERATE
        L"УСТРОЙСТВА НЕ ОБНАРУЖЕНЫ", // MT_DEVREP_EMPTY
        L"НАЖИМАЙТЕ КНОПКИ УСТРОЙСТВА ВО ВРЕМЯ ЗАХВАТА", // MT_DEVREP_HINT
        L"ИДЕТ ЗАХВАТ", // MT_DEVREP_CAPTURING
        L"ЗАПИСЬ ОТЧЕТА", // MT_DEVREP_WRITING
        L"СОХРАНЕНО", // MT_DEVREP_SAVED
        L"ОШИБКА ОТЧЕТА", // MT_DEVREP_ERROR
        L"НЕ ИСПОЛЬЗУЕТСЯ", // MT_DEVREP_UNUSED
        L"НЕТ ПРОШИВКИ", // MT_BT_FW_MISSING
        L"НЕТ ПРОШИВКИ AIC8800. УСТАНОВИТЕ ЕЕ ИЗ ПАКЕТА ANYLINK", // MT_BT_FW_AIC_MISSING
        L"ПРОШИВКА AIC8800 ПОВРЕЖДЕНА. УДАЛИТЕ AnyLink\\firmware\\aic8800 И ПЕРЕУСТАНОВИТЕ", // MT_BT_FW_AIC_CORRUPT
        L"НЕ УДАЛОСЬ ЗАГРУЗИТЬ ПРОШИВКУ AIC8800. ОТКЛЮЧИТЕ АДАПТЕР И ПОДКЛЮЧИТЕ СНОВА", // MT_BT_FW_AIC_FAILED
        L"WI-FI: ЗАПУСК АДАПТЕРА", // MT_WIFI_STARTING
        L"WI-FI: НЕТ ПРОШИВКИ AIC8800. УСТАНОВИТЕ ЕЕ ИЗ ПАКЕТА ANYLINK", // MT_WIFI_FW_MISSING
        L"WI-FI: ПРОШИВКА AIC8800 ПОВРЕЖДЕНА. УДАЛИТЕ AnyLink\\firmware\\aic8800 И ПЕРЕУСТАНОВИТЕ", // MT_WIFI_FW_CORRUPT
        L"WI-FI: ОШИБКА АДАПТЕРА. ОТКЛЮЧИТЕ ЕГО И ПОДКЛЮЧИТЕ СНОВА", // MT_WIFI_ERROR
        L"WI-FI: ПОИСК СЕТЕЙ", // MT_WIFI_SEARCHING
        L"WI-FI: НЕТ СОХРАНЕННОЙ СЕТИ. ВЫБЕРИТЕ ЕЕ В МЕНЮ WI-FI", // MT_WIFI_NO_NETWORK
        L"WI-FI: ПОДКЛЮЧЕНИЕ", // MT_WIFI_CONNECTING
        L"WI-FI: НЕВЕРНЫЙ ПАРОЛЬ. ОТКРОЙТЕ СЕТЬ В МЕНЮ WI-FI И СМЕНИТЕ ЕГО", // MT_WIFI_WRONG_KEY
        L"WI-FI: СОХРАНЕННАЯ СЕТЬ НЕ ВИДНА", // MT_WIFI_NOT_FOUND
        L"WI-FI: ЗАЩИТА СЕТИ НЕ СОВПАДАЕТ С СОХРАНЕННОЙ ИЛИ НЕ ПОДДЕРЖИВАЕТСЯ", // MT_WIFI_SECURITY
        L"WI-FI: СОЕДИНЕНИЕ ПОТЕРЯНО, ПОВТОРНАЯ ПОПЫТКА", // MT_WIFI_RETRYING
        L"WI-FI: ПОДКЛЮЧЕНО", // MT_WIFI_CONNECTED
        L"WI-FI: ФАЙЛЫ АДАПТЕРА ОТСУТСТВУЮТ ИЛИ ПОВРЕЖДЕНЫ. ПЕРЕУСТАНОВИТЕ ANYLINK ИЛИ СКОПИРУЙТЕ ЗАНОВО ПАПКУ firmware", // MT_WIFI_FW_REPAIR
        L"WI-FI: ВЫКЛЮЧЕН", // MT_WIFI_OFF
        L"WI-FI: ВЫБЕРИТЕ СЕТЬ. НИ ОДНА ИЗ СОХРАНЕННЫХ НЕ ПОДКЛЮЧАЕТСЯ САМА", // MT_WIFI_PICK_NETWORK
        L"WI-FI: НИ ОДИН ДРАЙВЕР НЕ ПОДОШЕЛ К ЭТОМУ АДАПТЕРУ. ПОПРОБУЙТЕ ДРУГОЙ ПОРТ USB И ПЕРЕЗАГРУЗИТЕ КОНСОЛЬ", // MT_WIFI_NO_DRIVER
        L"WI-FI: НЕ ХВАТАЕТ ПАМЯТИ, ПОВТОР БУДЕТ АВТОМАТИЧЕСКИ", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"АДАПТЕР", // MT_WIFI_ADAPTER
        L"СТРАНА", // MT_WIFI_COUNTRY
        L"СОХРАНЕННЫЕ СЕТИ", // MT_WIFI_SAVED_NETS
        L"ИСКАТЬ СЕТИ", // MT_WIFI_SCAN
        L"ПОИСК...", // MT_WIFI_SCANNING
        L"СКРЫТАЯ СЕТЬ", // MT_WIFI_HIDDEN
        L"ОТКРЫТАЯ", // MT_WIFI_OPEN
        L"КОРПОРАТИВНАЯ", // MT_WIFI_BUSINESS
        L"ПОДКЛЮЧАТЬСЯ АВТОМАТИЧЕСКИ", // MT_WIFI_AUTOJOIN
        L"ЗАЩИТА", // MT_WIFI_SECURITY_ROW
        L"СМЕНИТЬ ПАРОЛЬ", // MT_WIFI_CHANGE_PASS
        L"ЗАБЫТЬ ЭТУ СЕТЬ", // MT_WIFI_FORGET
        L"ВРУЧНУЮ", // MT_WIFI_MANUAL
        L"СИГНАЛ", // MT_WIFI_SIGNAL
        L"WI-FI: НЕТ АДАПТЕРА. ПОДКЛЮЧИТЕ СОВМЕСТИМЫЙ USB-АДАПТЕР WI-FI", // MT_WIFI_NO_ADAPTER
        L"ПЕРЕЗАГРУЗИТЕ КОНСОЛЬ, ЧТОБЫ WI-FI ВКЛЮЧИЛСЯ", // MT_WIFI_RESTART_ON
        L"СЕТИ НЕ НАЙДЕНЫ. ПОДНЕСИТЕ АДАПТЕР БЛИЖЕ К РОУТЕРУ И ПОВТОРИТЕ ПОИСК", // MT_WIFI_EMPTY
        L"СОХРАНЕННЫХ СЕТЕЙ ПОКА НЕТ. ВЕРНИТЕСЬ И ВЫБЕРИТЕ СЕТЬ ИЗ СПИСКА", // MT_WIFI_EMPTY_SAVED
        L"ЗАПУЩЕННЫЙ ПЛАГИН СТАРШЕ ЭТОГО MANAGER, В НЕМ НЕТ МЕНЮ WI-FI. ОБНОВИТЕ ЕГО В НАСТРОЙКАХ И ПЕРЕЗАГРУЗИТЕ КОНСОЛЬ", // MT_WIFI_OLD_PLUGIN
        L"СТРАНА ОПРЕДЕЛЯЕТ РАЗРЕШЕННЫЕ КАНАЛЫ И МОЩНОСТЬ. АВТО - САМЫЙ НАДЕЖНЫЙ ВАРИАНТ", // MT_WIFI_COUNTRY_HINT
        L"СТРАНА СОХРАНЕНА. ПЕРЕЗАГРУЗИТЕ КОНСОЛЬ, ЧТОБЫ ПРИМЕНИТЬ", // MT_WIFI_COUNTRY_SAVED
        L"НА ВРЕМЯ ПОИСКА СВЯЗЬ ПРЕРВЕТСЯ НА НЕСКОЛЬКО СЕКУНД", // MT_WIFI_SCAN_HINT
        L"СЕТЬ СОХРАНЕНА. ПОДКЛЮЧЕНИЕ...", // MT_WIFI_JOINING
        L"СЕТЬ ЗАБЫТА", // MT_WIFI_FORGOTTEN
        L"СОХРАНЕННЫЙ ПАРОЛЬ БУДЕТ УДАЛЕН. НАЖМИТЕ A ЕЩЕ РАЗ ДЛЯ ПОДТВЕРЖДЕНИЯ", // MT_WIFI_FORGET_ASK
        L"НЕВЕРНЫЙ ПАРОЛЬ: ОТ 8 ДО 63 ЛАТИНСКИХ БУКВ, ЦИФР ИЛИ СИМВОЛОВ", // MT_WIFI_BAD_PASS
        L"НЕВЕРНОЕ ИМЯ: НЕ БОЛЕЕ 32 СИМВОЛОВ", // MT_WIFI_BAD_SSID
        L"НЕ УДАЛОСЬ ОТКРЫТЬ КЛАВИАТУРУ КОНСОЛИ. ПОПРОБУЙТЕ ЕЩЕ РАЗ", // MT_WIFI_KB_FAIL
        L"МЕСТА ДЛЯ СЕТЕЙ БОЛЬШЕ НЕТ. СНАЧАЛА УДАЛИТЕ ОДНУ", // MT_WIFI_FULL
        L"НЕ УДАЛОСЬ. ПОВТОРИТЕ ЧЕРЕЗ НЕСКОЛЬКО СЕКУНД", // MT_WIFI_FAILED
        L"НЕ УДАЛОСЬ СОХРАНИТЬ wifi.ini. ПРОВЕРЬТЕ СВОБОДНОЕ МЕСТО НА ДИСКЕ", // MT_WIFI_FILE_ERROR
        L"У ЭТОГО АДАПТЕРА ТОЛЬКО ОДИН ДРАЙВЕР, ВЫБИРАТЬ НЕ ИЗ ЧЕГО", // MT_WIFI_ONE_DRIVER
        L"ЭТОТ ДРАЙВЕР УЖЕ НЕ СРАБОТАЛ. ПЕРЕЗАГРУЗИТЕ КОНСОЛЬ, ЧТОБЫ ПОВТОРИТЬ", // MT_WIFI_DRIVER_TRIED
        L"У ЭТОЙ СЕТИ УСТАРЕВШАЯ ЗАЩИТА (WEP, WPA ИЛИ TKIP). ВКЛЮЧИТЕ В РОУТЕРЕ WPA2 ИЛИ WPA3", // MT_WIFI_B_OLD
        L"СЕТЬ ТРЕБУЕТ WPA3, А ЭТОТ АДАПТЕР ЕГО НЕ ПОДДЕРЖИВАЕТ. РАЗРЕШИТЕ WPA2 В РОУТЕРЕ", // MT_WIFI_B_WPA3
        L"ЭТОТ РОУТЕР ИСПОЛЬЗУЕТ СТАРЫЙ ВАРИАНТ WPA3 (БЕЗ H2E). ОБНОВИТЕ ЕГО ИЛИ РАЗРЕШИТЕ WPA2", // MT_WIFI_B_H2E
        L"ТАКОЙ ТИП СЕТИ НЕ ПОДДЕРЖИВАЕТСЯ. ПОДХОДЯТ ДОМАШНИЕ СЕТИ: ОТКРЫТЫЕ, WPA2 И WPA3", // MT_WIFI_B_OTHER
        L"Пароль Wi-Fi", // MT_WIFI_KB_PASS
        L"От 8 до 63 символов", // MT_WIFI_KB_PASS_HINT
        L"От 8 до 63 символов или пусто, если пароля нет", // MT_WIFI_KB_PASS_OPEN
        L"Имя сети", // MT_WIFI_KB_SSID
        L"Точно как в роутере, с теми же заглавными буквами", // MT_WIFI_KB_SSID_HINT
        L"ЧУВСТВИТЕЛЬНОСТЬ ПРЯМОГО ПРИЦЕЛА", // MT_MH_SENS
        L"ПРЯМОЙ ПРИЦЕЛ: ИНВЕРСИЯ X", // MT_MH_INVERT_X
        L"ПРЯМОЙ ПРИЦЕЛ: ИНВЕРСИЯ Y", // MT_MH_INVERT_Y
        L"СОСТОЯНИЕ", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"ОТКЛОНЕННЫЕ ЗАПИСИ", // MT_MH_REJECTED
        L"ПОСЛЕДНЯЯ ИГРА", // MT_MH_LAST_GAME
        L"ПОСЛЕДНЯЯ ИГРА: YAW / PITCH", // MT_MH_LAST_ANGLES
        L"СТРОКИ ФАЙЛА", // MT_MH_FILE
        L"ИМПОРТ ИЗ Usb0:\\", // MT_MH_IMPORT_USB
        L"ИМПОРТ ИЗ Hdd1:\\", // MT_MH_IMPORT_HDD
        L"НОВЫХ %u  ОШИБОЧНЫХ %u  ПОВТОРОВ %u  НЕТ МЕСТА %u", // MT_MH_IMPORTED
        L"ФАЙЛ НЕ НАЙДЕН", // MT_MH_NO_FILE
        L"НЕТ СТРОК КАМЕРЫ", // MT_MH_NO_LINES
        L"НЕ УДАЛОСЬ СОХРАНИТЬ", // MT_MH_SAVE_FAIL
        L"КАМЕРА АКТИВНА", // MT_MHR_OK
        L"НЕТ ИГРЫ", // MT_MHR_NO_TITLE
        L"НЕТ СТРОКИ ДЛЯ ЭТОЙ ИГРЫ", // MT_MHR_NO_LINE
        L"ДРУГАЯ ВЕРСИЯ ИЛИ STAMP", // MT_MHR_OTHER_BUILD
        L"ФАЙЛ ИГРЫ НЕ ЧИТАЕТСЯ", // MT_MHR_IDENTITY
        L"НЕВЕРНАЯ СТРОКА", // MT_MHR_BAD_LINE
        L"АДРЕС ОТКЛОНЕН", // MT_MHR_ADDRESS
        L"НЕСТАБИЛЬНЫЙ УКАЗАТЕЛЬ", // MT_MHR_POINTER
        L"НЕПРАВДОПОДОБНОЕ ЗНАЧЕНИЕ", // MT_MHR_VALUE
        L"ЗАПИСЬ ЗАБЛОКИРОВАНА", // MT_MHR_WRITE
        L"KBM НЕ АКТИВЕН", // MT_MHR_KBM_OFF
        L"РЕЖИМ CLOUD", // MT_MHR_CLOUD
        L"БЕЗОПАСНЫЙ РЕЖИМ", // MT_MHR_SAFE
        L"РУЛИ / ГИТАРЫ / ПЕДАЛИ", // MT_PERIPH_TITLE
        L"УСТРОЙСТВО", // MT_PERIPH_DEVICE
        L"ТИП УСТРОЙСТВА", // MT_PERIPH_TYPE
        L"ГЕЙМПАД", // MT_PERIPH_GAMEPAD
        L"ГИТАРА", // MT_PERIPH_GUITAR
        L"УДАРНЫЕ", // MT_PERIPH_DRUMS
        L"РУЛЬ", // MT_PERIPH_WHEEL
        L"ПЕДАЛИ", // MT_PERIPH_PEDALS
        L"СОХРАНИТЬ ДЛЯ", // MT_PERIPH_SCOPE
        L"ВСЕ ИГРЫ", // MT_PERIPH_ALL_GAMES
        L"РУЛЕНИЕ", // MT_PERIPH_STEER
        L"ГАЗ", // MT_PERIPH_ACCEL
        L"ТОРМОЗ", // MT_PERIPH_BRAKE
        L"СЦЕПЛЕНИЕ", // MT_PERIPH_CLUTCH
        L"ВЫХОД СЦЕПЛЕНИЯ", // MT_PERIPH_CLUTCH_OUT
        L"МЕРТВАЯ ЗОНА", // MT_PERIPH_DEADZONE
        L"ЧУВСТВИТЕЛЬНОСТЬ РУЛЯ", // MT_PERIPH_SENS
        L"КНОПКА ПЕРЕДАЧА ВВЕРХ (RB)", // MT_PERIPH_GEAR_UP
        L"КНОПКА ПЕРЕДАЧА ВНИЗ (LB)", // MT_PERIPH_GEAR_DOWN
        L"СОХРАНИТЬ", // MT_PERIPH_SAVE
        L"УДАЛИТЬ ПРОФИЛЬ", // MT_PERIPH_DELETE
        L"НЕТ ГЕЙМПАДА USB / BT", // MT_PERIPH_NO_DEVICE
        L"ПОСТАВЬТЕ РУЛЬ ПРЯМО ИЛИ ОТПУСТИТЕ ПЕДАЛЬ И НАЖМИТЕ A", // MT_PERIPH_REST
        L"ПОВЕРНИТЕ ДО УПОРА В ОБЕ СТОРОНЫ И НАЖМИТЕ A", // MT_PERIPH_MOVE_STEER
        L"ВЫЖМИТЕ ПЕДАЛЬ ДО УПОРА И НАЖМИТЕ A", // MT_PERIPH_MOVE_PEDAL
        L"СЛИШКОМ МАЛОЕ ДВИЖЕНИЕ", // MT_PERIPH_NO_MOVE
        L"ПРОФИЛЬ УДАЛЕН", // MT_PERIPH_DELETED
        L"НЕ СОХРАНЕНО", // MT_PERIPH_UNSAVED
        L"Обнаружено", // MT_WLS_DETECTED
        L"Нет прошивки", // MT_WLS_FW_MISSING
        L"Ошибка прошивки", // MT_WLS_FW_ERROR
        L"Готово", // MT_READY_WORD
        L"Не подключено", // MT_NOT_CONNECTED
        L"Недоступно (kernel != 17559)", // MT_ENET_UNSUPPORTED
        L"Конфликт перехвата", // MT_ENET_HOOK
        L"Ожидание адаптера", // MT_ENET_WAITING
        L"Запуск", // MT_ENET_INIT
        L"Нет связи (нет кабеля)", // MT_ENET_LINKDOWN
        L"Подключено", // MT_ENET_CONNECTED
        L"Выключено", // MT_ENET_DISABLED
        L"ТЕСТ СКОРОСТИ", // MT_SPEEDTEST
        L"Плагин не активен; проверены локальные файлы.", // MT_FW_LOCAL_ONLY
        L"Плагин обнаружил прошивку.", // MT_FW_PLUGIN_OK
        L"Плагин не нашел прошивку по этому пути.", // MT_FW_PLUGIN_NO
        L"Дождитесь окончания текущей операции.", // MT_WAIT_OPERATION
        L"Аудио USB DS4/DualSense ВКЛ (переподключите геймпад).", // MT_DS4_ON
        L"Аудио USB DS4/DualSense ВЫКЛ (по умолчанию).", // MT_DS4_OFF
        L"Перезагрузите консоль, чтобы применить USB Ethernet", // MT_RESTART_USBETH
        L"ОТМЕНА", // MT_CANCEL
        L"ПРОВЕРИТЬ ПЛАГИН", // MT_VERIFY_PLUGIN
        L"УСТАНОВИТЬ ПАКЕТ", // MT_INSTALL_PACK
        L"ПОВТОРИТЬ", // MT_RETRY
        L"НАЧАТЬ", // MT_START
        L"СКОРОСТЬ ИНТЕРНЕТА", // MT_SPD_HEADER
        L"Сервер", // MT_SPD_SERVER
        L"ПИНГ (TCP)", // MT_SPD_PING
        L"ЗАГРУЗКА (HTTPS)", // MT_SPD_DOWNLOAD
        L"ИЗМЕРЕНИЕ ПИНГА...", // MT_SPD_MEAS_PING
        L"ИЗМЕРЕНИЕ ЗАГРУЗКИ...", // MT_SPD_MEAS_DL
        L"ЗАВЕРШЕНО", // MT_SPD_COMPLETED
        L"ОТМЕНЕНО", // MT_SPD_CANCELLED
        L"ОШИБКА", // MT_ERROR_WORD
        L"Замеры", // MT_SPD_SAMPLES
        L"Последний", // MT_SPD_LAST
        L"Загружено", // MT_SPD_DOWNLOADED
        L"Ход", // MT_PROGRESS
        L"Среднее", // MT_SPD_AVERAGE
        L"Нажмите A, чтобы начать тест.", // MT_SPD_PRESS_A
        L"ПЕРЕЗАГРУЗИТЬ", // MT_RESTART_WORD
        L"ПЕРЕЗАГРУЗКА", // MT_RESTARTING
        L"ЭМУЛЯЦИЯ ПО ИГРАМ", // MT_EXC_TITLE
        L"ОБНОВИТЬ", // MT_UPDATE_TITLE
        L"ИСКЛЮЧЕНИЕ ДА/НЕТ", // MT_EXC_TOGGLE
        L"УБРАТЬ", // MT_REMOVE
        L"ОБНОВИТЬ", // MT_REFRESH
        L"ПРОВЕРИТЬ", // MT_CHECK
        L"ВИБРАЦИЯ", // MT_VIBRATION
        L"ИМПУЛЬСНЫЕ КУРКИ", // MT_IMPULSE
        L"ОБНОВИТЬ (GITHUB)", // MT_CFG_UPDATE
        L"ПРОШИВКА (GITHUB)", // MT_CFG_FIRMWARE
        L"ПОДТВЕРДИТЬ [A]", // MT_CONFIRM_A
        L"[ВСЕ + BT]", // MT_ALL_BT
        L"РЕЖИМ ГИТАРЫ: ВКЛ", // MT_GUITAR_ON
        L"РЕЖИМ ГИТАРЫ: ВЫКЛ", // MT_GUITAR_OFF
        L"ПРОФИЛЬ СОХРАНЕН", // MT_PROFILE_SAVED
        L"ПРОФИЛЬ ЗАГРУЖЕН", // MT_PROFILE_LOADED
        L"ПРОФИЛЬ УДАЛЕН", // MT_PROFILE_DELETED
        L"НЕТ ПРОФИЛЯ", // MT_NO_PROFILE
        L"МОНИТОР МИКРОФОНА ВКЛ", // MT_MIC_MONITOR_ON
        L"МОНИТОР МИКРОФОНА ВЫКЛ", // MT_MIC_MONITOR_OFF
        L"ПАНЕЛЬ GUIDE ВКЛ", // MT_GUIDE_ON
        L"ПАНЕЛЬ GUIDE ВЫКЛ", // MT_GUIDE_OFF
        L"ПЛАГИН ЗАГРУЖЕН, IPC НЕ ОТВЕЧАЕТ", // MT_PS_NO_IPC
        L"Обновите Manager и плагин, затем перезагрузите.", // MT_PS_NO_IPC_HINT
        L"НЕТ В ФАЙЛЕ INI", // MT_PS_NOT_LISTED
        L"Нажмите X для исправления.", // MT_PS_NOT_LISTED_HINT
        L"ВСЕ 5 СЛОТОВ ЗАНЯТЫ", // MT_PS_SLOTS_BUSY
        L"Освободите слот в ini и повторите.", // MT_PS_SLOTS_BUSY_HINT
        L"В СПИСКЕ, НО НЕТ .XEX", // MT_PS_XEX_MISSING
        L"В СПИСКЕ, НО НЕ ЗАГРУЖЕН", // MT_PS_NOT_LOADED
        L"Перезагрузите или проверьте DashLaunch и вариант.", // MT_PS_NOT_LOADED_DL
        L"Запустите XeUnShackle снова и откройте Manager.", // MT_PS_NOT_LOADED_XE
        L"Запустите Peer Pressure + pploader снова.", // MT_PS_NOT_LOADED_PP
        L"ИСПРАВИТЬ", // MT_REPAIR
        L"ИСПРАВИТЬ ПЛАГИН", // MT_CFG_REPAIR
        L"Подготовка установки...", // MT_IMSG_START
        L"Получение и проверка плагина...", // MT_IMSG_PLUGIN
        L"Сохранение Manager и настроек...", // MT_IMSG_FINAL
        L"Диск недоступен или защищен от записи. Ничего не изменено.", // MT_IERR_STORAGE
        L"Не удалось прочитать ini. Ничего не изменено.", // MT_IERR_INI_READ
        L"В этом слоте другой плагин. Выберите другой.", // MT_IERR_SLOT_FOREIGN
        L"Все 5 слотов заняты. Освободите один и повторите.", // MT_IERR_SLOTS_FULL
        L"Файл плагина не найден. Ничего не изменено.", // MT_IERR_SOURCE
        L"Файл плагина поврежден. Ничего не изменено.", // MT_IERR_DAMAGED
        L"Файл для другого варианта. Ничего не изменено.", // MT_IERR_VARIANT
        L"Не удалось скопировать (диск полон?). Прежний сохранен.", // MT_IERR_XEX_WRITE
        L"Плагин скопирован, но ini не изменен. Повторите.", // MT_IERR_INI_WRITE
        L"Не удалось восстановить: используйте файл .bak рядом.", // MT_IERR_RESTORE
        L"Ошибка установщика. Проверьте журнал Manager.", // MT_IERR_OTHER
        L"Готово. Нажмите A для перезагрузки.", // MT_IDONE
        L"Готово, но в пакете не хватает файлов. Дополните через обновление.", // MT_IDONE_MISSING
        L"ОТЧЕТ О ПРОБЛЕМЕ (QR)", // MT_REPORT_TITLE
        L"Ничего не отправляется. QR-код или report.txt.", // MT_REPORT_HINT
        L"Сохранено: Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"Не удалось сохранить report.txt", // MT_REPORT_SAVE_FAIL
        L"Слишком длинно для QR. Откройте report.txt.", // MT_REPORT_NO_QR
        L"ПРОВЕРЯТЬ ОБНОВЛЕНИЯ ПРИ ЗАПУСКЕ", // MT_CFG_UPDATE_CHECK
        L"ТЕХНИЧЕСКИЕ НАСТРОЙКИ", // MT_CFG_ADV_HDR
        L"Меняйте только по просьбе. По умолчанию безопасно.", // MT_ADV_WARN
        L"ПОДДЕРЖАНИЕ СВЯЗИ BLE", // MT_ADV_BLE_KEEPALIVE
        L"РАБОТА BT ПО СОБЫТИЯМ", // MT_ADV_BT_WORKER
        L"МИНИМАЛЬНЫЙ ЗАПУСК SWITCH PRO", // MT_ADV_SWITCH_INIT
        L"ПОДРОБНАЯ ДИАГНОСТИКА", // MT_ADV_DIAG
        L"БЕЗОПАСНЫЙ ВЫХОД ИЗ CLOUD (ПАУЗА ХУКОВ)", // MT_ADV_CLOUD_EXIT
        L"Не удалось изменить настройку.", // MT_FLAG_FAIL
        L"BT/HID/аудио работают; выключен только USB Ethernet (%s).", // MT_ENET_D_CONFLICT
        L"Нужны kernel 17559 и верные сигнатуры; ничего не изменено.", // MT_ENET_D_UNSUPPORTED
        L"Подключите совместимый USB-адаптер ASIX/RTL8153.", // MT_ENET_D_WAITING
        L"Запуск адаптера USB Ethernet...", // MT_ENET_D_INIT
        L"Адаптер готов; подключите кабель Ethernet.", // MT_ENET_D_LINKDOWN
        L"Перезагрузите консоль, чтобы применить.", // MT_ENET_D_RESTART
        L"Включите USB ETHERNET (17559) в настройках и перезагрузите.", // MT_ENET_D_ENABLE
        L"Не удалось начать загрузку прошивок.", // MT_FW_START_FAIL
        L"НЕИЗВЕСТНО", // MT_UPD_UNKNOWN
        L"Готово к проверке обновлений.", // MT_UPD_READY
        L"ПРОШИВКА: GitHub Releases", // MT_FWS_SOURCE
        L"ФАЙЛЫ", // MT_FWS_FILES
        L"НЕТ", // MT_FWS_MISSING
        L"ТОЧНЫЙ ПУТЬ", // MT_FWS_PATH
        L"ПЛАГИН: НЕ АКТИВЕН (перезагрузите для загрузки прошивки)", // MT_FWS_NOT_ACTIVE
        L"ПЛАГИН: ОБНАРУЖЕНО", // MT_FWS_DETECTED
        L"ПЛАГИН: НЕТ АДАПТЕРА BT (установите пакет и подключите)", // MT_FWS_NO_ADAPTER
        L"ПЛАГИН: НЕ ОБНАРУЖЕНО (проверьте путь/диск)", // MT_FWS_NOT_DETECTED
        L"ПЛАГИН: нажмите [X] для проверки.", // MT_FWS_PRESS_X
        L"[A] установить пакет, [X] проверить.", // MT_FWS_PRESS_A
        L"Только свободные прошивки (Realtek/Broadcom/Intel/MTK). Xbox Wireless Adapter настраивается установщиком на ПК.", // MT_FWS_REDIST
        L"МЫШЬ %s", // MT_KBM_MOUSE_AXIS
        L"СГЛАЖИВАНИЕ", // MT_KBM_SMOOTHING
        L"ПРОФИЛЬ TITLEID", // MT_KBM_PROFILE_ID
        L"НОВЫЙ", // MT_KBM_NEW
        L"СОХРАНИТЬ / КОПИЯ", // MT_KBM_SAVE_PROFILE
        L"ЗАГРУЗИТЬ ПРОФИЛЬ", // MT_KBM_LOAD_PROFILE
        L"УДАЛИТЬ ПРОФИЛЬ", // MT_KBM_DELETE_PROFILE
        L"РЕЖИМ ГИТАРЫ", // MT_GUITAR_LABEL
        L"ЭМУЛЯЦИЯ ВЫКЛ", // MT_EMU_OFF
        L"ГИТАРА RB4: ЭФФЕКТЫ", // MT_RB4_PICKUP
        L"ГИТАРА RB4: ТИП", // MT_RB4_SUBTYPE
        L"ГИТАРА RB4: НАКЛОН ВКЛ", // MT_RB4_TILT_ON
        L"ГИТАРА RB4: НАКЛОН ВЫКЛ", // MT_RB4_TILT_OFF
        L"Отменено", // MT_M_CANCELLED
        L"Неизвестная ошибка", // MT_M_UNKNOWN_ERROR
        L"ошибка сети/TLS", // MT_M_NET_ERROR
        L"Файл %s пуст", // MT_M_FILE_EMPTY
        L"Файл %s пуст или слишком велик", // MT_M_FILE_EMPTY_BIG
        L"%s: неверное поле: %s", // MT_M_FIELD_INVALID
        L"%s: нет поля: %s", // MT_M_FIELD_MISSING
        L"%s: %s", // MT_M_PREFIXED
        L"Неверный пакет прошивок", // MT_M_PACK_INVALID
        L"Пакет прошивок слишком мал или слишком велик", // MT_M_PACK_SIZE_RANGE
        L"Не удалось прочитать пакет прошивок", // MT_M_PACK_READ
        L"Пакет прошивок неполный (%s)", // MT_M_PACK_TRUNCATED
        L"заголовок", // MT_M_PART_HEADER
        L"имя файла", // MT_M_PART_NAME
        L"размер файла", // MT_M_PART_LENGTH
        L"Пакет прошивок неполный или содержит слишком большой файл", // MT_M_PACK_TRUNC_BIG
        L"Это не пакет прошивок AnyLink", // MT_M_PACK_MAGIC
        L"Версия пакета не поддерживается: %lu", // MT_M_PACK_VERSION
        L"Неверное число файлов в пакете", // MT_M_PACK_COUNT
        L"Файлов в пакете: %lu; в firmware.txt указано: %lu", // MT_M_PACK_COUNT_DIFF
        L"В пакете есть недопустимое имя файла", // MT_M_PACK_NAME_BAD
        L"В пакете есть повторяющийся файл", // MT_M_PACK_DUP
        L"В конце пакета есть лишние данные", // MT_M_PACK_EXTRA
        L"Не удалось открыть загруженный пакет", // MT_M_PACK_OPEN
        L"Не удалось узнать размер пакета", // MT_M_PACK_SIZE_READ
        L"Неверный размер пакета", // MT_M_PACK_SIZE_BAD
        L"Слишком длинный путь", // MT_M_PATH_LONG
        L"Не удалось прочитать %s из пакета", // MT_M_PACK_READ_FILE
        L"Не удалось записать %s", // MT_M_WRITE_FILE
        L"Не удалось создать временный файл", // MT_M_TEMP_CREATE
        L"Не удалось сохранить загруженный файл", // MT_M_TEMP_CLOSE
        L"Загрузка %s: %s", // MT_M_DOWNLOAD_OF
        L"Неверный SHA256: %s", // MT_M_SHA_BAD
        L"Не удалось подготовить папку %s", // MT_M_PREPARE_DIR
        L"Проверка firmware.txt в GitHub Releases...", // MT_M_FW_CHECKING
        L"Загрузка %s...", // MT_M_DOWNLOADING
        L"Проверка SHA256 и распаковка пакета...", // MT_M_FW_VERIFYING
        L"Размер пакета не совпадает с firmware.txt", // MT_M_FW_SIZE_DIFF
        L"Установка файлов прошивки: %lu...", // MT_M_FW_INSTALLING
        L"Прошивки обновлены (файлов: %lu). Перезагрузите консоль, чтобы применить их.", // MT_M_FW_DONE
        L"Можно загрузить пакет прошивок из GitHub Releases.", // MT_M_FW_READY
        L"Начинается загрузка пакета прошивок...", // MT_M_FW_STARTING
        L"Не удалось запустить фоновую задачу", // MT_M_THREAD_FAIL
        L"Адрес не использует HTTPS", // MT_M_URL_NOT_HTTPS
        L"Неверное имя сервера", // MT_M_HOST_BAD
        L"Неверный порт", // MT_M_PORT_BAD
        L"Слишком длинный адрес", // MT_M_URL_LONG
        L"Пустой адрес", // MT_M_URL_EMPTY
        L"DNS не нашел %s", // MT_M_DNS_FAIL
        L"DNS не ответил для %s", // MT_M_DNS_NO_REPLY
        L"Не удалось загрузить сертификат %s", // MT_M_CERT_FAIL
        L"Загружаемый файл слишком велик", // MT_M_DL_TOO_BIG
        L"Файл версии слишком велик", // MT_M_LIST_TOO_BIG
        L"Не удалось записать файл", // MT_M_WRITE_FAIL
        L"Не удалось подготовить соединение TLS", // MT_M_TLS_INIT
        L"%s: не удалось подключиться к %s", // MT_M_CONNECT_FAIL
        L"%s: не удалось подключиться к %s: %s", // MT_M_CONNECT_FAIL_WHY
        L"Ошибка согласования TLS с %s: %s", // MT_M_TLS_HANDSHAKE
        L"Слишком длинный запрос HTTP", // MT_M_REQ_LONG
        L"TLS не смог отправить запрос%s%s", // MT_M_TLS_SEND
        L"TLS не смог прочитать ответ%s%s", // MT_M_TLS_READ
        L"TLS прервал загрузку%s%s", // MT_M_TLS_CUT
        L"Неполный ответ HTTP", // MT_M_HTTP_INCOMPLETE
        L"Неверный ответ HTTP", // MT_M_HTTP_BAD
        L"Сервер прислал неверный размер файла", // MT_M_HTTP_LENGTH
        L"Сервер ответил в неподдерживаемом формате (chunked)", // MT_M_HTTP_CHUNKED
        L"Сервер перенаправил, не указав адрес", // MT_M_REDIR_NO_LOC
        L"Слишком длинный адрес перенаправления", // MT_M_REDIR_LONG
        L"Слишком много перенаправлений", // MT_M_REDIR_MANY
        L"Не удалось выполнить перенаправление", // MT_M_REDIR_BAD
        L"Перенаправление не использует HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Неполная загрузка (%lu/%lu байт)", // MT_M_DL_INCOMPLETE
        L"Неверное место загрузки", // MT_M_DEST_BAD
        L"Неверный SHA256 загруженного файла; ничего не изменено", // MT_M_SHA_UNTOUCHED
        L"Не удалось заменить %s (%s)", // MT_M_REPLACE_FAIL
        L"Проверка GitHub Releases...", // MT_M_UPD_CHECKING
        L"Плагин не найден. Включите AnyLink или проверьте launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"Тип консоли не ясен. Укажите его в пункте ТИП КОНСОЛИ: RGH/JTAG, XeUnshackle или Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"У вас уже последняя версия (v%s)", // MT_M_UPD_LATEST
        L"Не удалось подготовить перезапуск Manager", // MT_M_UPD_RELAUNCH_FAIL
        L"Внутренняя ошибка обновления", // MT_M_UPD_INTERNAL
        L"Начинается обновление...", // MT_M_UPD_STARTING
        L"Не удалось запустить обновленный Manager", // MT_M_UPD_LAUNCH_FAIL
        L"Обновление Manager не завершено", // MT_M_UPD_STATE_BAD
        L"Можно измерить пинг и скорость загрузки HTTPS.", // MT_M_SPD_READY
        L"Измерение задержки (пинг TCP, 3 замера)...", // MT_M_SPD_PING
        L"Измерение скорости загрузки (HTTPS)...", // MT_M_SPD_DOWN
        L"Ошибка пинга %s: %s", // MT_M_SPD_PING_FAIL
        L"Ошибка %s (%d)", // MT_M_CALL_FAIL
        L"Неверный IP-адрес %s", // MT_M_IP_BAD
        L"Загружено слишком мало данных (%llu байт)", // MT_M_SPD_SHORT
        L"Не удалось запустить сеть", // MT_M_NET_INIT
        L"Ошибка во время теста (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Тест отменен.", // MT_M_SPD_CANCELLED
        L"Тест не удался", // MT_M_SPD_FAILED
        L"Пинг: %lu мс / Загрузка: %lu.%02lu Мбит/с", // MT_M_SPD_RESULT
        L"Начинается тест скорости...", // MT_M_SPD_STARTING
        L"СТЕРЕО", // MT_STEREO
        L"МИК", // MT_MIC_TAG
        L"ТЕСТ МИК", // MT_MIC_TAG_TEST
        L"ВЫХ. Л", // MT_VU_OUT_L
        L"ВЫХ. П", // MT_VU_OUT_R
        L"СЛЫШАТЬ СВОЙ МИКРОФОН", // MT_MIC_MONITOR
        L"ВВЕРХ", // MT_DIR_UP
        L"ВНИЗ", // MT_DIR_DOWN
        L"ВЛЕВО", // MT_DIR_LEFT
        L"ВПРАВО", // MT_DIR_RIGHT
        L"КРЕСТ. ВВЕРХ", // MT_DPAD_UP
        L"КРЕСТ. ВНИЗ", // MT_DPAD_DOWN
        L"КРЕСТ. ВЛЕВО", // MT_DPAD_LEFT
        L"КРЕСТ. ВПРАВО", // MT_DPAD_RIGHT
        L"КРЕСТ.", // MT_DPAD
        L"ПРОБЕЛ", // MT_KEY_SPACE
        L"GUIDE", // MT_GUIDE_BTN
        L"СТИК", // MT_STICK
        L"СТИК Л", // MT_STICK_L
        L"СТИК П", // MT_STICK_R
        L"КНОПКИ", // MT_FACE_BUTTONS
        L"HOME / СНИМОК", // MT_HOME_CAPTURE
        L"КНОПКИ C", // MT_C_BUTTONS
        L"ПОЛЗУНОК", // MT_AXIS_SLIDER
        L"РУЧКА", // MT_AXIS_DIAL
        L"ПРЕСЕТ", // MT_KBM_PRESET
        L"Шутер", // MT_PRESET_SHOOTER
        L"Классика", // MT_PRESET_CLASSIC
        L"Свой", // MT_PRESET_CUSTOM
        L"Xenia Default (без профиля)", // MT_KBM_NO_PROFILE
        L"Y инверсия", // MT_KBM_Y_INVERTED
        L"Y обычная", // MT_KBM_Y_NORMAL
        L"По умолчанию ВСЕ геймпады эмулируются как Xbox 360. A = исключить/включить, X = убрать, Y = обновить.", // MT_EXC_HINT
        L"ИСКЛЮЧЕНИЯ (эмуляция ВЫКЛ) / ЗАМЕЧЕННЫЕ ИГРЫ", // MT_EXC_HEADER
        L"Игр пока нет. Запустите приложение один раз с включенным плагином и нажмите Y.", // MT_EXC_EMPTY
        L"ЗАМЕЧЕНО", // MT_EXC_SEEN
        L"игр: %u", // MT_EXC_COUNT
        L"БЫСТРАЯ ПАНЕЛЬ GUIDE", // MT_GUIDE_PANEL
        L"НЕТ АДАПТЕРА", // MT_BTS_NO_ADAPTER
        L"ЗАПУСК: адаптер подключен", // MT_BTS_ATTACHED
        L"ОШИБКА: не удалось восстановить адаптер", // MT_BTS_RECOVERY_FAIL
        L"ЗАПУСК: перезагрузка адаптера", // MT_BTS_RECOVERY
        L"ЗАПУСК: адаптер не отвечает", // MT_BTS_INIT_FAIL
        L"ОШИБКА ПРОШИВКИ: %s", // MT_BTS_FW_FAILED
        L"НЕТ ПРОШИВКИ: %s", // MT_BTS_FW_MISSING
        L"ПРОШИВКА ПОВРЕЖДЕНА: %s", // MT_BTS_FW_CORRUPT
        L"ЗАПУСК: загрузка прошивки", // MT_BTS_FW_SENDING
        L"Адаптер AICSemi в режиме накопителя (отключите и подключите снова)", // MT_BTS_AIC_STORAGE
        L"не удалось открыть %s", // MT_BTR_OPEN
        L"не удалось загрузить %s", // MT_BTR_LOAD
        L"файл поврежден: %s", // MT_BTR_BAD_FILE
        L"нет в папке %s (%s)", // MT_BTR_NOT_FOUND
        L"прошивка уже работает", // MT_BTR_ACTIVE
        L"нет ответа на %s", // MT_BTR_NO_REPLY
        L"для этого чипа прошивка неизвестна (%s)", // MT_BTR_NO_MAP
        L"восстановить не удалось; пауза 30 с", // MT_BTR_WAIT
        L"прошивка загружается заново", // MT_BTR_RELOAD
        L"3 из 3 попыток исчерпаны; сбросов USB больше не будет", // MT_BTR_EXHAUSTED
        L"режим CD/накопителя; смена режима выключена или исчерпана", // MT_BTR_STORAGE
        L"время отправки по USB истекло (%s)", // MT_BTE_TIMEOUT
        L"ошибка отправки по USB (%s)", // MT_BTE_SEND
        L"ошибка USB адаптера (%s)", // MT_BTE_ADAPTER
        L"звук остановлен после 20 ошибок USB (%s)", // MT_BTE_STOPPED
        L"Конфликт драйвера HID: %s. Удалите его из %s и перезагрузите.", // MT_HID_CONFLICT
        L"XeUnshackle: UsbdSecPatch включен (совместим).", // MT_HID_XEUNSHACKLE
        L"Конфликтов драйверов HID нет.", // MT_HID_NO_CONFLICT
        L"ЗАПУСК: прошивка загружена", // MT_BTS_FW_LOADED
        L"ЗАПУСК: прошивка не нужна", // MT_BTS_FW_NONE
        L"ОШИБКА: адаптер не отвечает (3/3)", // MT_BTS_NO_ANSWER
        L"ОШИБКА: адаптер не запустился", // MT_BTS_HCI_FAIL
        L"не удалось открыть адаптер", // MT_BTR_NO_OPEN
        L"нет скоростного USB; попробуйте другой порт или без хаба", // MT_BTR_SLOW_PORT
        L"прошивка запущена, но Bluetooth не появился", // MT_BTR_NO_BT
        L"прошивка не запустилась", // MT_BTR_NO_START
        L"попытки исчерпаны; перезагрузите консоль", // MT_BTR_USED_UP
        L"не хватает памяти", // MT_BTR_MEMORY
        L"эта версия чипа не поддерживается", // MT_BTR_CHIP
        L"установите прошивки AnyLink и переподключите", // MT_BTR_COPY
        L"ВОЗМОЖЕН КОНФЛИКТ", // MT_INST_SLOT_WARN
        L"ANYLINK ПОДСТРОИТСЯ", // MT_INST_SLOT_YIELD
        L"СОВМЕСТИМ", // MT_INST_SLOT_OK
        L"Используется pploader.ini с USB; файл на жёстком диске не читается.", // MT_INST_USB_INI
        L"Безопасный запуск после сбоев", // MT_SB_LABEL
        L"АВТО", // MT_SB_AUTO
        L"ВСЕГДА МИНИМАЛЬНЫЙ", // MT_SB_ALWAYS
        L"Следующий запуск сделать обычным", // MT_SB_CLEAR
        L"Следующий запуск будет обычным. Перезагрузите консоль.", // MT_SB_CLEARED
        L"Незавершённых запусков подряд: %u", // MT_SB_NORMAL
        L"Минимальный запуск: прошлые остановились на этапе: %s", // MT_SB_FAILED
        L"Минимальный запуск, потому что так задано в настройке.", // MT_SB_FORCED
        L"не записано", // MT_SBP_UNKNOWN
        L"файлы настроек", // MT_SBP_SETTINGS
        L"патчи ядра", // MT_SBP_KERNEL
        L"сеть", // MT_SBP_NETWORK
        L"беспроводная гарнитура (AmpJack)", // MT_SBP_AMPJACK
        L"USB и Bluetooth", // MT_SBP_USB
        L"виртуальный геймпад", // MT_SBP_PADS
        L"панель Guide", // MT_SBP_GUIDE
        L"захват звука", // MT_SBP_AUDIO
        L"голос", // MT_SBP_VOICE
        L"первые секунды работы", // MT_SBP_FIRST_SECONDS
        L"USB-патч XeUnshackle не активен. Запустите XeUnshackle снова.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE И РАСКЛАДКА", // MT_PADS_TITLE
        L"ТЕКУЩАЯ РАСКЛАДКА", // MT_PADS_SOURCE
        L"ВСТРОЕННАЯ", // MT_PADS_SRC_PARSER
        L"СПИСОК ИЗВЕСТНЫХ ГЕЙМПАДОВ", // MT_PADS_SRC_BASE
        L"ВАША", // MT_PADS_SRC_USER
        L"ВАША, ЭТА ИГРА", // MT_PADS_SRC_GAME
        L"СБРОСИТЬ РАСКЛАДКУ ЭТОГО ГЕЙМПАДА", // MT_PADS_RESET
        L"РАСКЛАДКА СБРОШЕНА", // MT_PADS_RESET_DONE
        L"РЕЖИМ WII / GAMECUBE", // MT_PADS_MODE
        L"ЭМУЛЯТОР", // MT_PADS_EMULATOR
        L"ПОЛОЖЕНИЕ WII REMOTE", // MT_PADS_ORIENT
        L"ВЕРТИКАЛЬНО", // MT_PADS_VERTICAL
        L"ГОРИЗОНТАЛЬНО", // MT_PADS_HORIZONTAL
        L"ВСТРЯХИВАНИЕ НАЖИМАЕТ", // MT_PADS_SHAKE
        L"СИЛА ВСТРЯХИВАНИЯ", // MT_PADS_SHAKE_LEVEL
        L"НАКЛОН ДВИГАЕТ СТИК", // MT_PADS_TILT
        L"ИНВЕРСИЯ", // MT_PADS_INVERTED
        L"ВСТРЯХИВАНИЕ В ЭМУЛЯТОРАХ", // MT_PADS_EMU_SHAKE
        L"СПИСОК ИЗВЕСТНЫХ ГЕЙМПАДОВ", // MT_PADS_BASE
        L"УВЕДОМЛЕНИЕ О НОВОМ ГЕЙМПАДЕ", // MT_PADS_NOTICE
        L"АВТО: режим эмулятора только в известных AnyLink эмуляторах. Другие геймпады не меняются.", // MT_PADS_HINT_MODE
        L"Xbox 360 не читает движение: AnyLink превращает его в кнопку или стик.", // MT_PADS_HINT_MOTION
        L"ОБНОВИТЬ ВСЁ", // MT_SET_ROW_ALL
        L"ТИП КОНСОЛИ", // MT_SET_ROW_HACK
        L"КАНАЛ", // MT_SET_ROW_CHANNEL
        L"ОБОЛОЧКА", // MT_SET_ROW_DASH
        L"УСТАНОВИТЬ СТАРУЮ ВЕРСИЮ", // MT_SET_ROW_OLDER
        L"ВЕРНУТЬ ПРЕДЫДУЩУЮ ВЕРСИЮ", // MT_SET_ROW_BACK
        L"АВТО", // MT_SET_AUTO
        L"ДРУГАЯ", // MT_SET_OTHER
        L"СТАБИЛЬНЫЙ", // MT_SET_STABLE
        L"ТЕСТОВЫЙ", // MT_SET_TEST
        L"ПОДТВЕРДИТЬ", // MT_SET_ACCEPT
        L"Нажмите A ещё раз, чтобы всё равно выбрать.", // MT_SET_AGAIN
        L"Похоже, это %s (%s), а выбрано %s. С неверным типом AnyLink не загрузится. Подтверждайте, только если уверены.", // MT_SET_HACK_WARN
        L"Обнаружено: %s (%s)", // MT_SET_FOUND
        L"Обложки копируются, когда Aurora уже добавила AnyLink 360 Manager в свой список.", // MT_SET_DASH_AURORA
        L"У этой оболочки нет описанной папки для обложек: в неё ничего не пишется.", // MT_SET_DASH_NONE
        L"ANYLINK 360 УСТАНОВЛЕН НЕ ПОЛНОСТЬЮ", // MT_SET_FIX_TITLE
        L"Не хватает файлов или они от другой версии. Скачать сейчас?", // MT_SET_FIX_BODY
        L"С v%s на v%s (%s), около %s МБ. Плагин, Manager, прошивки и остальное меняются вместе, текущая версия сохраняется.", // MT_M_SET_NEW
        L"Это СТАРАЯ версия: с v%s на v%s (%s), около %s МБ. Новые настройки могут не учитываться. Текущая версия сохраняется. Установить?", // MT_M_SET_DOWN_ASK
        L"Установлена v%s, но не хватает файлов или они от другой версии. Дополнить сейчас (около %s МБ)?", // MT_M_SET_FIX
        L"Опубликованная версия (v%s) старше вашей. Ничего не меняется.", // MT_M_SET_OLDER
        L"v%s - тестовая версия. Чтобы установить её, выберите тестовый канал.", // MT_M_SET_IS_TEST
        L"v%s нельзя установить прямо поверх вашей версии. Используйте установщик для ПК.", // MT_M_SET_TOO_OLD
        L"В этом выпуске нет списка файлов (update_manifest.json), безопасно установить его нельзя. Ничего не изменено.", // MT_M_SET_NO_LIST
        L"Не хватает файлов v%s, но эта версия не опубликована. Используйте её пакет или установщик для ПК.", // MT_M_SET_NOT_PUBLISHED
        L"Данные выпуска не сходятся (%s). Ничего не изменено.", // MT_M_SET_BAD_LIST
        L"Подпись выпуска недействительна. Ничего не изменено.", // MT_M_SET_BAD_SIG
        L"Файл повреждён или неполон: %s. Ничего не изменено.", // MT_M_SET_SOURCE
        L"Не удалось записать %s (диск заполнен или извлечён?). Установленная версия не тронута.", // MT_M_SET_WRITE
        L"Недостаточно места на %s. Ничего не изменено.", // MT_M_SET_SPACE
        L"Установка не завершилась, прежняя версия возвращена (%s).", // MT_M_SET_UNDONE
        L"Не всё удалось восстановить (%s). Не выключайте консоль: снова откройте Manager или используйте установщик для ПК.", // MT_M_SET_BROKEN
        L"Всё обновлено до v%s. Перезагрузите консоль.", // MT_M_SET_DONE
        L"Возвращена v%s. Перезагрузите консоль.", // MT_M_SET_WENT_BACK
        L"Возвращена v%s. Ваши поздние изменения в launch.ini или pploader.ini сохранены; изменена могла быть только строка AnyLink. Перезагрузите консоль.", // MT_M_SET_BACK_KEPT
        L"Возвращена v%s. Ваш изменённый launch.ini или pploader.ini не удалось приспособить: он лежит рядом как .bak, а прежний возвращён. Перезагрузите консоль.", // MT_M_SET_BACK_SAVED
        L"Нет диска, который использовала эта установка (например, USB). Подключите его и повторите. Ничего не изменено.", // MT_M_SET_NO_DRIVE
        L"Полной копии предыдущей версии нет.", // MT_M_SET_NO_BACK
        L"Вернуть v%s? Настройки, раскладки и сопряжённые устройства сохранятся. Manager откроется заново, консоль нужно перезагрузить.", // MT_M_SET_BACK_ASK
        L"Загрузка и проверка: %s", // MT_M_SET_DOWNLOADING
        L"Установка v%s. Не выключайте консоль.", // MT_M_SET_APPLYING
        L"Manager откроется заново, чтобы закончить.", // MT_M_SET_RELAUNCH
        L"Отложенную установку не удалось завершить, она отменена. Установленная версия не тронута.", // MT_M_SET_JOB_FAIL
        L"Выберите версию влево/вправо и нажмите A.", // MT_M_SET_PICK
        L"Более старых версий не опубликовано.", // MT_M_SET_NO_OLDER
        L"Плагин в этом пакете от другой версии. Ничего не изменено. Скопируйте весь пакет заново.", // MT_IERR_MIXED
        L"МАСТЕР РАСКЛАДКИ", // MT_PADWIZ_TITLE
        L"ТИП", // MT_PADWIZ_KIND
        L"ГЕЙМПАД", // MT_PADWIZ_K_PAD
        L"ГИТАРА", // MT_PADWIZ_K_GUITAR
        L"УДАРНЫЕ", // MT_PADWIZ_K_DRUMS
        L"РУЛЬ", // MT_PADWIZ_K_WHEEL
        L"АРКАДНЫЙ СТИК", // MT_PADWIZ_K_STICK
        L"ЭТА МОДЕЛЬ", // MT_PADWIZ_S_MODEL
        L"ЭТА МОДЕЛЬ, ТОЛЬКО %s", // MT_PADWIZ_S_BUS
        L"ТОЛЬКО ЭТОТ", // MT_PADWIZ_S_ONE
        L"ИГРА", // MT_PADWIZ_GAME
        L"НАЖАТЬ КАЖДУЮ КНОПКУ", // MT_PADWIZ_START
        L"ЭКСПОРТ ДЛЯ RETROBAT", // MT_PADWIZ_EXPORT
        L"УДАЛИТЬ РАСКЛАДКУ", // MT_PADWIZ_DELETE
        L"[ЕЩЕ РАЗ A]", // MT_PADWIZ_SURE
        L"Нажимайте кнопки, которые показывает рисунок. До конца ничего не сохраняется.", // MT_PADWIZ_HINT
        L"У геймпада уже есть более точная раскладка. Удалите ее, чтобы сохранить для других.", // MT_PADWIZ_SCOPE_HINT
        L"Отпустите все и не двигайте геймпад. Если ничего не происходит, нажмите и отпустите любую кнопку.", // MT_PADWIZ_REST
        L"НАЖМИТЕ И ОТПУСТИТЕ", // MT_PADWIZ_PRESS
        L"Держать 1 с: пропустить", // MT_PADWIZ_HELP_SKIP
        L"Держать две кнопки 1 с: назад", // MT_PADWIZ_HELP_BACK
        L"Держать две кнопки 3 с: отмена", // MT_PADWIZ_HELP_CANCEL
        L"Другим геймпадом: X пропуск, Y назад, B отмена", // MT_PADWIZ_HELP_OTHER
        L"Можно нажать две кнопки вместе.", // MT_PADWIZ_PAIR
        L"Уже занято: %s", // MT_PADWIZ_USED
        L"ПРОВЕРЬТЕ ГЕЙМПАД", // MT_PADWIZ_REVIEW
        L"Держать 1 с:  A сохранить   X назад   B отмена", // MT_PADWIZ_REVIEW_KEYS
        L"Держать любую кнопку 1 с: сохранить", // MT_PADWIZ_REVIEW_NO_A
        L"РАСКЛАДКА СОХРАНЕНА", // MT_PADWIZ_SAVED
        L"НЕ УДАЛОСЬ СОХРАНИТЬ. Прежняя раскладка цела.", // MT_PADWIZ_SAVE_FAIL
        L"ОТМЕНЕНО. Ничего не сохранено.", // MT_PADWIZ_CANCELLED
        L"ГЕЙМПАД ОТКЛЮЧЕН. Ничего не сохранено.", // MT_PADWIZ_LOST
        L"РАСКЛАДКА УДАЛЕНА", // MT_PADWIZ_DELETED
        L"СОХРАНЕНО: %s", // MT_PADWIZ_EXPORTED
        L"RetroBat уже знает этот геймпад: файл не нужен.", // MT_PADWIZ_EXP_KNOWN
        L"Сначала настройте раскладку.", // MT_PADWIZ_EXP_NO_MAP
        L"ЕСТЬ", // MT_PADWIZ_SAVED_BADGE
        L"ИСХОДНОЕ", // MT_PADTEST_RAW
        L"ИТОГ", // MT_PADTEST_MAPPED
        L"Геймпад уже передает данные в формате Xbox: исходных данных нет.", // MT_PADTEST_NO_RAW
        L"ЛЕВЫЙ СТИК", // MT_PAD_LS
        L"ПРАВЫЙ СТИК", // MT_PAD_RS
        L"ВВЕРХ", // MT_PAD_UP
        L"ВНИЗ", // MT_PAD_DOWN
        L"ВЛЕВО", // MT_PAD_LEFT
        L"ВПРАВО", // MT_PAD_RIGHT
        L"НАЖАТЬ", // MT_PAD_CLICK
        L"ЗЕЛЕНЫЙ ЛАД", // MT_PAD_FRET_G
        L"КРАСНЫЙ ЛАД", // MT_PAD_FRET_R
        L"ЖЕЛТЫЙ ЛАД", // MT_PAD_FRET_Y
        L"СИНИЙ ЛАД", // MT_PAD_FRET_B
        L"ОРАНЖЕВЫЙ ЛАД", // MT_PAD_FRET_O
        L"БОЙ ВВЕРХ", // MT_PAD_STRUM_UP
        L"БОЙ ВНИЗ", // MT_PAD_STRUM_DOWN
        L"РЫЧАГ ТРЕМОЛО", // MT_PAD_WHAMMY
        L"ПОДНЯТЬ ГРИФ", // MT_PAD_TILT
        L"КРАСНЫЙ БАРАБАН", // MT_PAD_DRUM_R
        L"ЖЕЛТЫЙ БАРАБАН", // MT_PAD_DRUM_Y
        L"СИНИЙ БАРАБАН", // MT_PAD_DRUM_B
        L"ЗЕЛЕНЫЙ БАРАБАН", // MT_PAD_DRUM_G
        L"ЖЕЛТАЯ ТАРЕЛКА", // MT_PAD_CYM_Y
        L"СИНЯЯ ТАРЕЛКА", // MT_PAD_CYM_B
        L"ЗЕЛЕНАЯ ТАРЕЛКА", // MT_PAD_CYM_G
        L"ПЕДАЛЬ БОЧКИ", // MT_PAD_KICK
        L"РУЛЬ ВЛЕВО", // MT_PAD_STEER_L
        L"РУЛЬ ВПРАВО", // MT_PAD_STEER_R
        L"ГАЗ", // MT_PAD_GAS
        L"ТОРМОЗ", // MT_PAD_BRAKE
        L"СЦЕПЛЕНИЕ", // MT_PAD_CLUTCH
        L"ЭКРАННАЯ КЛАВИАТУРА", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"КОНСОЛЬ", // MT_OSK_SYSTEM
        L"ВЕРХНИЙ", // MT_OSK_SHIFT
        L"ПРОБЕЛ", // MT_OSK_SPACE
        L"СТЕРЕТЬ", // MT_OSK_DELETE
        L"ПОКАЗАТЬ", // MT_OSK_SHOW
        L"СКРЫТЬ", // MT_OSK_HIDE
        L"ГОТОВО", // MT_OSK_OK
        L"ОТМЕНА", // MT_OSK_CANCEL
        L"КЛАВИАТУРА КОНСОЛИ", // MT_OSK_USE_CONSOLE
        L"A: ВВОД   X: СТЕРЕТЬ   Y: ПРОБЕЛ   LB/RB: СТРАНИЦА", // MT_OSK_HELP1
        L"LT/RT: КУРСОР   L3: РЕГИСТР   R3: ЯЗЫК   START: ГОТОВО   B: ОТМЕНА", // MT_OSK_HELP2
        L"УДЕРЖИВАЙТЕ A НА БУКВЕ: ДРУГИЕ ЗНАКИ", // MT_OSK_HOLD
        L"БОЛЬШЕ НЕ ПОМЕЩАЕТСЯ", // MT_OSK_FULL
        L"ЗДЕСЬ ТОЛЬКО ЛАТИНИЦА, ЦИФРЫ И СИМВОЛЫ", // MT_OSK_BASIC
        L"МИНИМУМ СИМВОЛОВ: %d", // MT_OSK_SHORT
        L"ГЕЙМПАД ОТКЛЮЧЁН: КЛАВИАТУРА ЗАКРЫТА", // MT_OSK_LOST
        L"ОТКРЫТО МЕНЮ GUIDE: КЛАВИАТУРА ЗАКРЫТА", // MT_OSK_GUIDE
        L"СБОЙ КЛАВИАТУРЫ: ОТКРЫВАЕМ КОНСОЛЬНУЮ", // MT_OSK_FAIL
        L"ПРОФИЛИ ИГР", // MT_PROF_TITLE
        L"ИСПОЛЬЗОВАТЬ ПРОФИЛИ", // MT_PROF_ENABLE
        L"УВЕДОМЛЕНИЕ О СМЕНЕ", // MT_PROF_NOTICE
        L"НОВЫЙ ПРОФИЛЬ", // MT_PROF_NEW
        L"ВВЕСТИ TITLE ID", // MT_PROF_TYPE_ID
        L"8 символов title ID: 0-9 и A-F.", // MT_PROF_ID_HINT
        L"НАЗВАНИЕ", // MT_PROF_NAME
        L"Название игры, чтобы узнать ее в списке.", // MT_PROF_NAME_HINT
        L"КОПИЯ", // MT_PROF_COPY
        L"[ЕЩЕ РАЗ Y]", // MT_PROF_SURE_Y
        L"УЖЕ ЕСТЬ", // MT_PROF_HAS
        L"ПОВРЕЖДЕН", // MT_PROF_BAD
        L"Файл поврежден: игра использует общие настройки. Удалите его и создайте заново.", // MT_PROF_DAMAGED
        L"ПРОФИЛЬ ЗАПОЛНЕН. Ничего не изменено.", // MT_PROF_FULL
        L"Пока ничего не меняет.", // MT_PROF_NOTHING
        L"Пропущено строк: %u", // MT_PROF_IGNORED
        L"Профиль хранит только то, что меняется в одной игре. Остальное берется из общих настроек.", // MT_PROF_LIST_HINT
        L"Применяется при запуске игры и снимается при выходе.", // MT_PROF_PRIORITY
        L"Выберите игру для нового профиля. Если он уже есть, он откроется.", // MT_PROF_PICK
        L"Выберите игру для копии. Если у нее уже есть профиль, он будет заменен.", // MT_PROF_PICK_COPY
        L"Последняя игра вверху. Если вашей нет, запустите ее один раз или введите ID.", // MT_PROF_PICK_HINT
        L"ДЛЯ ЧЕГО", // MT_PROF_SECTION
        L"ВСЕ ГЕЙМПАДЫ", // MT_PROF_ALL_PADS
        L"ОБЩЕЕ", // MT_PROF_GLOBAL
        L"КНОПКА %s", // MT_PROF_BUTTON
        L"КРИВАЯ", // MT_PROF_CURVE
        L"ЛИНЕЙНАЯ", // MT_PROF_LINEAR
        L"МЯГКАЯ", // MT_PROF_SOFT
        L"БЫСТРАЯ", // MT_PROF_FAST
        L"ИНВЕРСИЯ %s", // MT_PROF_INVERT
        L"НАЧАЛО", // MT_PROF_TRIG_START
        L"ПОЛНЫЙ ХОД", // MT_PROF_FULL_PRESS
        L"КРИВАЯ МЫШИ", // MT_PROF_MOUSE_CURVE
        L"КЛАВИША: %s", // MT_PROF_KEY
        L"КЛАВИША 2: %s", // MT_PROF_KEY2
        L"КНОПКА МЫШИ: %s", // MT_PROF_MOUSE
        L"ТЕСТ", // MT_PROF_TEST
        L"ТЕСТ: нажимайте что угодно и смотрите, что получит игра. Удерживайте B секунду для выхода.", // MT_PROF_TEST_HINT
        L"Влево и вправо меняют значение. X возвращает общее. Сохраняется само.", // MT_PROF_EDIT_HINT
        L"Для клавиатуры и мыши нет просмотра: проверьте в игре. Назначение должно быть включено в разделе КЛАВИАТУРА И МЫШЬ.", // MT_PROF_KBM_NOTE
        L"ПОДКЛЮЧИТЬ BLUETOOTH-ГЕЙМПАД", // MT_HUB_WIZ_BT
        L"ПОДКЛЮЧИТЬСЯ К WI-FI", // MT_HUB_WIZ_WIFI
        L"ШАГ %d ИЗ %d: %s", // MT_WZ_STEP
        L"АДАПТЕР", // MT_WZ_S_ADAPTER
        L"ТИП ГЕЙМПАДА", // MT_WZ_S_TYPE
        L"РЕЖИМ СОПРЯЖЕНИЯ", // MT_WZ_S_HOWTO
        L"ПОИСК", // MT_WZ_S_SEARCH
        L"ВЫБОР И ПОДКЛЮЧЕНИЕ", // MT_WZ_S_PICK
        L"ПРОВЕРКА", // MT_WZ_S_TEST
        L"ГОТОВО", // MT_WZ_S_DONE
        L"ЕСЛИ НЕ ПОЛУЧИЛОСЬ", // MT_WZ_S_HELP
        L"СЕТЬ", // MT_WZ_S_NETWORK
        L"ПОДКЛЮЧЕНИЕ", // MT_WZ_S_CONNECT
        L"ДАЛЕЕ", // MT_WZ_CONTINUE
        L"ПОВТОРИТЬ", // MT_WZ_RETRY
        L"ЗАВЕРШИТЬ", // MT_WZ_FINISH
        L"Плагин AnyLink не запущен. Откройте настройки и выберите установку или восстановление.", // MT_WZ_NO_PLUGIN
        L"Адаптер Bluetooth не найден. Вставьте USB-адаптер в консоль и подождите несколько секунд.", // MT_WZ_BT_NONE
        L"Не хватает файла прошивки адаптера: %s. Установите его в Настройки > Firmware или скопируйте в Apps\\AnyLink 360\\firmware. Затем переподключите адаптер.", // MT_WZ_BT_FW
        L"Прошивка AIC8800 отсутствует или повреждена (%s). Скопируйте папку firmware\\aic8800 из пакета AnyLink в Apps\\AnyLink 360\\firmware и переподключите адаптер.", // MT_WZ_BT_FW_AIC
        L"Прошивка не загрузилась (%s). Переподключите адаптер и посмотрите журнал в Диагностике.", // MT_WZ_BT_FW_FAIL
        L"Адаптер запускается. Подождите несколько секунд. Если не меняется, переподключите его.", // MT_WZ_BT_LOADING
        L"Адаптер занят Bluetooth-звуком и не может искать. Нажмите X, чтобы отключить звук. Геймпады останутся подключены.", // MT_WZ_BT_AUDIO
        L"Адаптер занят поиском. Дождитесь окончания.", // MT_WZ_BT_BUSY
        L"Адаптер готов.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"ДРУГОЕ BLUETOOTH-УСТРОЙСТВО", // MT_WZ_T_OTHER
        L"ТОЛЬКО КАБЕЛЬ ИЛИ ПРИЁМНИК", // MT_WZ_T_CABLE
        L"Отключите кабель. Если геймпад включён, удерживайте PS до выключения. Затем держите SHARE и PS, пока панель не начнёт быстро мигать.", // MT_WZ_HOW_DS4
        L"Отключите кабель и выключите геймпад. Держите CREATE (слева от сенсорной панели) и PS, пока панель не замигает.", // MT_WZ_HOW_DS5
        L"Отключите кабель. Держите маленькую кнопку SYNC на верхнем торце у порта USB, пока огоньки внизу не побегут. На рисунке её не видно.", // MT_WZ_HOW_SWITCH
        L"Отсоедините Joy-Con. Держите маленькую кнопку SYNC на направляющей, пока огоньки не побегут. Подключайте по одному. На рисунке её не видно.", // MT_WZ_HOW_JOYCON
        L"Нажмите красную кнопку SYNC: у Wii Remote она под крышкой батареек, у Wii U Pro сзади. Нужна SYNC, а не 1 + 2: AnyLink сопрягает через SYNC. Пока мигают огоньки, геймпад виден.", // MT_WZ_HOW_WII
        L"Подходят только модели с Bluetooth. Включите кнопкой Xbox и держите кнопку сопряжения на верхнем торце, пока кнопка Xbox не начнёт быстро мигать. Подключится сам.", // MT_WZ_HOW_XBOX
        L"Сначала подключите кабелем USB к консоли и подождите: AnyLink запишет в геймпад адрес адаптера. Затем отключите кабель и нажмите PS. Подключится сам.", // MT_WZ_HOW_DS3
        L"Режим зависит от модели: смотрите инструкцию. Часто: включите с START + B (Android) или START + Y (Switch), затем 3 секунды держите кнопку сопряжения, пока не побегут огоньки.", // MT_WZ_HOW_8BITDO
        L"Переведите геймпад в режим сопряжения по его инструкции и продолжайте.", // MT_WZ_HOW_OTHER
        L"Здесь не сопрягаются: геймпады Xbox 360 (беспроводная связь консоли или кабель); Xbox One без Bluetooth (USB или Xbox Wireless Adapter); геймпады 2,4 ГГц (свой USB-приёмник); GameCube (USB-адаптер).", // MT_WZ_HOW_CABLE
        L"Идёт поиск. Не выходите из режима сопряжения.", // MT_WZ_BT_SEARCHING
        L"Ждём подключения геймпада. Затем нажмите на нём любую кнопку.", // MT_WZ_BT_WAITING
        L"Подключение к %s. Держите геймпад рядом.", // MT_WZ_BT_CONNECTING
        L"Нажмите все кнопки и подвигайте стики. Держите B 1 секунду, чтобы закончить.", // MT_WZ_BT_TEST
        L"Выберите свой геймпад и нажмите A.", // MT_WZ_BT_PICK
        L"СОПРЯЖЁН", // MT_WZ_BT_PAIRED
        L"Выберите сопряжение для удаления. Без подтверждения ничего не удаляется.", // MT_WZ_BT_PICK_OLD
        L"Сохранённых сопряжений нет.", // MT_WZ_BT_NO_SAVED
        L"Удалить сопряжение %s? Его придётся сопрягать заново.", // MT_WZ_BT_CONFIRM
        L"ДА, УДАЛИТЬ", // MT_WZ_BT_DELETE
        L"Геймпад сопряжён и сохранён. В следующий раз просто включите его.", // MT_WZ_BT_SAVED
        L"Геймпад подключён. Если при включении он не подключится снова, повторите мастер.", // MT_WZ_BT_LINKED
        L"ЕЩЁ ОДИН", // MT_WZ_BT_AGAIN
        L"Геймпад не найден.", // MT_WZ_BT_FAIL_NONE
        L"Геймпад не подключился.", // MT_WZ_BT_FAIL_CONNECT
        L"Геймпад отключился во время проверки.", // MT_WZ_BT_FAIL_LOST
        L"- Поднесите его ближе к адаптеру, другие геймпады уберите или выключите.", // MT_WZ_BT_TIP_NEAR
        L"- Сбросьте геймпад (см. инструкцию) и снова включите сопряжение.", // MT_WZ_BT_TIP_RESET
        L"- Если он уже сопрягался, удалите старое сопряжение кнопкой Y.", // MT_WZ_BT_TIP_OLD
        L"СТАРЫЕ", // MT_WZ_BT_OLD
        L"Wi-Fi выключен. Если включить, AnyLink будет использовать совместимый USB-адаптер Wi-Fi как сеть консоли. Нужна перезагрузка; выключить можно на экране Wi-Fi.", // MT_WZ_W_OFF
        L"ВКЛЮЧИТЬ WI-FI", // MT_WZ_W_ENABLE
        L"Wi-Fi включён. Перезагрузите консоль и снова откройте мастер.", // MT_WZ_W_RESTART
        L"Совместимый USB-адаптер Wi-Fi не найден. Встроенный Wi-Fi консоли AnyLink не управляет: он настраивается в параметрах Xbox 360.", // MT_WZ_W_NO_ADAPTER
        L"Ни один драйвер не подошёл. Переподключите адаптер или перезагрузите консоль. Драйвер можно выбрать на экране Wi-Fi (Y).", // MT_WZ_W_NO_DRIVER
        L"Прошивка адаптера отсутствует или повреждена. Установите её в Настройки > Firmware и переподключите адаптер.", // MT_WZ_W_FW
        L"Адаптер не отвечает. Переподключите его.", // MT_WZ_W_ERROR
        L"Консоли не хватает памяти. AnyLink повторит сам; закройте игру, это поможет.", // MT_WZ_W_MEMORY
        L"Адаптер запускается. Подождите несколько секунд.", // MT_WZ_W_STARTING
        L"Адаптер %04X:%04X готов, драйвер %s, прошивка загружена.", // MT_WZ_W_READY
        L"Пока подключён сетевой кабель, консоль работает по кабелю. Wi-Fi используется, когда кабеля нет.", // MT_WZ_W_PREFER_CABLE
        L"Wi-Fi имеет приоритет над кабелем (net_prefer=wifi в config.ini).", // MT_WZ_W_PREFER_WIFI
        L"ЭКРАН WI-FI", // MT_WZ_W_SCREEN
        L"Выберите свою сеть и нажмите A.", // MT_WZ_W_PICK
        L"Сеть: %s", // MT_WZ_W_JOINING
        L"Сеть подключена. Проверяем адрес (DHCP), имена (DNS) и Интернет.", // MT_WZ_W_TESTING
        L"Подключено, Интернет работает. Сеть сохранена.", // MT_WZ_W_OK
        L"Сеть подключена, но консоль работает по кабелю, и Интернет по Wi-Fi не проверен. Отключите кабель и нажмите X.", // MT_WZ_W_CABLE
        L"Адрес получен, но сервер имён (DNS) не отвечает. Проверьте Интернет на роутере и настройки DNS консоли.", // MT_WZ_W_DNS
        L"DNS отвечает, а проверочный сервер нет. Интернет может работать: сервер может быть недоступен или заблокирован в вашей сети.", // MT_WZ_W_NOREPLY
        L"Сеть вернула другую страницу. Возможно, нужен вход через браузер, чего консоль не умеет.", // MT_WZ_W_PORTAL
        L"Похоже, пароль неверный. Нажмите A и введите его снова.", // MT_WZ_W_KEY
        L"Слабый сигнал или сеть перестала отвечать. Поставьте адаптер или роутер ближе.", // MT_WZ_W_SIGNAL
        L"Роутер отклонил подключение (код %u). Проверьте фильтры и лимит устройств.", // MT_WZ_W_REJECTED
        L"Сеть подключена, но роутер не выдал адрес (DHCP). Перезагрузите роутер или проверьте лимит устройств.", // MT_WZ_W_DHCP
        L"Адаптер перестал работать или отключён.", // MT_WZ_W_LOST
        L"Подключение не завершилось вовремя. Повторите ближе к роутеру.", // MT_WZ_W_TIMEOUT
        L"ОСТАВИТЬ СЕТЬ", // MT_WZ_W_KEEP
        L"ОТМЕНИТЬ", // MT_WZ_W_DISCARD
        L"КОПИЯ И ВОССТАНОВЛЕНИЕ", // MT_BK_TITLE
        L"Сохраните настройки AnyLink в файл и верните их позже на этой или другой консоли.", // MT_BK_INTRO
        L"СОЗДАТЬ КОПИЮ", // MT_BK_NEW
        L"ВОССТАНОВИТЬ ИЗ КОПИИ", // MT_BK_RESTORE
        L"Восстановление ждёт перезагрузки консоли. Изменения, сделанные до неё, могут пропасть.", // MT_BK_PENDING
        L"ОТМЕНИТЬ ВОССТАНОВЛЕНИЕ", // MT_BK_DROP
        L"Куда сохранить", // MT_BK_WHERE
        L"Пароли и сопряжения", // MT_BK_SECRETS
        L"Пароли Wi-Fi и сопряжения геймпадов НЕ сохраняются. Названия сетей и геймпадов сохраняются.", // MT_BK_NO_SECRETS
        L"Пароли и сопряжения шифруются фразой, которую вы придумаете. Если забудете её, восстановить их не сможет никто.", // MT_BK_WITH_SECRETS
        L"СОЗДАТЬ", // MT_BK_CREATE
        L"ФРАЗА КОПИИ", // MT_BK_PHRASE
        L"ВВЕДИТЕ ФРАЗУ ЕЩЁ РАЗ", // MT_BK_PHRASE_AGAIN
        L"Не меньше 8 символов. Несколько не связанных слов лучше короткого пароля.", // MT_BK_PHRASE_HINT
        L"Во фразе должно быть не меньше 8 символов.", // MT_BK_PHRASE_SHORT
        L"Фразы не совпадают. Ничего не сохранено.", // MT_BK_PHRASE_DIFF
        L"Выполняется. Не отключайте накопитель.", // MT_BK_WORKING
        L"Копия сохранена в:", // MT_BK_DONE
        L"В ней нет паролей и сопряжений.", // MT_BK_DONE_PLAIN
        L"Пароли и сопряжения зашифрованы. Сохраните фразу: AnyLink её не хранит.", // MT_BK_DONE_SEALED
        L"Строк, которые AnyLink не распознал и не включил, вдруг они личные: %u", // MT_BK_OMITTED
        L"Нераспознанных строк, по возможности сохранённых только в зашифрованной части: %u", // MT_BK_OMITTED_SEALED
        L"Копий нет. AnyLink ищет их в %s на каждом накопителе.", // MT_BK_EMPTY
        L"Выберите копию. Отмеченные (авто) сделаны перед восстановлением.", // MT_BK_PICK
        L"авто", // MT_BK_AUTO
        L"В ней нет паролей и сопряжений. Текущие останутся.", // MT_BK_HAS_PLAIN
        L"В ней есть зашифрованные пароли и сопряжения. Без фразы можно вернуть всё остальное.", // MT_BK_HAS_SEALED
        L"Сопряжённые устройства: %s", // MT_BK_PADS
        L"Настройки", // MT_BK_I_SETTINGS
        L"Сети Wi-Fi", // MT_BK_I_WIFI
        L"Профили игр", // MT_BK_I_PROFILES
        L"Раскладки геймпадов", // MT_BK_I_MAPPINGS
        L"Сопряжения Bluetooth", // MT_BK_I_PAIRING
        L"ВВЕСТИ ФРАЗУ", // MT_BK_ENTER_PHRASE
        L"ВОССТАНОВИТЬ ВЫБРАННОЕ", // MT_BK_APPLY
        L"Включите хотя бы одну часть.", // MT_BK_NONE_MARKED
        L"Создана более новой AnyLink. Часть настроек может здесь не работать.", // MT_BK_W_NEWER
        L"Есть неизвестные этой версии данные. Неизвестные настройки сохраняются как есть, неизвестные файлы пропускаются.", // MT_BK_W_UNKNOWN
        L"Тип консоли или оболочка отличаются. Останутся данные этой консоли.", // MT_BK_W_CONSOLE
        L"Сопряжения сделаны с другим адаптером Bluetooth. Эти геймпады придётся сопрячь заново.", // MT_BK_W_ADAPTER
        L"Сетей, которые снова запросят пароль: %u", // MT_BK_W_NO_KEY
        L"Всё не помещается. Текущее останется, часть копии не войдёт.", // MT_BK_W_FULL
        L"Сначала текущие настройки копируются в другой файл на накопителе AnyLink. Восстановление применяется при перезагрузке: до неё ничего не меняется, а новые изменения могут пропасть.", // MT_BK_CONFIRM
        L"В этой копии нет паролей и сопряжений. Восстановление их не удаляет.", // MT_BK_CONFIRM_PLAIN
        L"В этой копии пароли и сопряжения зашифрованы той же фразой.", // MT_BK_CONFIRM_SEALED
        L"ВОССТАНОВИТЬ", // MT_BK_PREPARE
        L"Готово. Перезагрузите консоль, чтобы применить. Если что-то пойдёт не так, восстановите копию с отметкой (авто).", // MT_BK_READY
        L"ПОЗЖЕ", // MT_BK_LATER
        L"УБРАТЬ", // MT_BK_REMOVE
        L"Отменено. Ничего не изменено.", // MT_BK_E_CANCEL
        L"Всё уже совпадает. Восстанавливать нечего.", // MT_BK_E_NOTHING
        L"Не удалось прочитать текущие настройки AnyLink. Ничего не изменено.", // MT_BK_E_READ
        L"Накопителя нет или на него нельзя писать. Проверьте его и повторите.", // MT_BK_E_DRIVE
        L"На накопителе не хватает места. Ничего не изменено.", // MT_BK_E_SPACE
        L"Не удалось записать. Накопитель может быть заполнен, защищён или отключён. Настройки не изменены.", // MT_BK_E_WRITE
        L"Консоль не выдала случайных чисел, поэтому ничего не зашифровано и не сохранено.", // MT_BK_E_RANDOM
        L"Слишком большой объём для копии.", // MT_BK_E_BIG
        L"Фраза неверна или зашифрованная часть изменена. Ничего зашифрованного не восстановлено.", // MT_BK_E_PHRASE
        L"Эта копия повреждена. Ничего не изменено.", // MT_BK_E_DAMAGED
        L"Для этой копии нужна более новая AnyLink. Обновитесь и повторите.", // MT_BK_E_NEWER
        L"Этот файл не является копией AnyLink.", // MT_BK_E_OTHER
        L"AnyLink устанавливается или обновляется. Сначала завершите это, затем повторите.", // MT_BK_E_BUSY
        L"Интернет телефона по USB", // MT_TETHER
        L"Использует мобильные данные или Wi-Fi телефона Android. Включите USB-модем на телефоне после запуска консоли. Экспериментально.", // MT_TETHER_HINT
        L"Перезапустите консоль. Не работает в безопасном режиме и в режиме Cloud.", // MT_TETHER_RESTART
        L"Телефона нет. Подключите его и включите USB-модем.", // MT_TETHER_NONE
        L"Телефон найден, запуск...", // MT_TETHER_STARTING
        L"Подключено через телефон.", // MT_TETHER_CONNECTED
        L"Телефон отвечает, но сообщает, что связи нет.", // MT_TETHER_NO_DATA
        L"Используется Wi-Fi, он важнее.", // MT_TETHER_WAIT_WIFI
        L"Телефон не запустился. Выключите и включите USB-модем.", // MT_TETHER_ERROR
        L"Не хватает памяти. Повтор будет автоматически.", // MT_TETHER_LOW_MEMORY
        L"Недоступно на этой консоли или в этом запуске.", // MT_TETHER_UNAVAILABLE
        L"НОВОЕ УСТРОЙСТВО, НЕТ В ТАБЛИЦАХ", // MT_NEWDEV
        L"Этот запуск: обычный.", // MT_CG_NOW_NORMAL
        L"Этот запуск: режим Cloud", // MT_CG_NOW_CLOUD
        L"Режим Cloud", // MT_CG_MODE
        L"ОДИН РАЗ", // MT_CG_ONCE
        L"ВСЕГДА", // MT_CG_ALWAYS
        L"AnyLink работает полностью, но игры GodStix и NexusPlay могут не запуститься или подвесить консоль.", // MT_CG_H_OFF
        L"Следующий запуск будет для игры в облаке. Запуск после него снова будет обычным.", // MT_CG_H_ONCE
        L"Каждый запуск будет для игры в облаке, пока вы не измените это здесь.", // MT_CG_H_ALWAYS
        L"В режиме Cloud нет звука игры в наушниках Bluetooth и USB, нет AmpJack, USB Wi-Fi и панели Guide, а геймпады не от Xbox в игре не работают.", // MT_CG_LOSES
        L"Изменения действуют со следующего запуска. После облачной игры не возвращайтесь в дашборд, а полностью выключите консоль. Выход из игры может закончиться красным кольцом.", // MT_CG_AFTER
        L"Проверка: запустить ещё", // MT_CG_TEST
        L"НИЧЕГО", // MT_CG_T_NONE
        L"ПАТЧИ USB", // MT_CG_T_KERNEL
        L"ГЕЙМПАДЫ", // MT_CG_T_PADS
        L"ПАНЕЛЬ GUIDE", // MT_CG_T_GUIDE
        L"Для игры оставьте НИЧЕГО. Это нужно, чтобы узнать, какая часть AnyLink мешает: режим Cloud запускается с этой частью. Если игра не запустится или консоль зависнет, выключите её и запишите, что было выбрано.", // MT_CG_TEST_HELP
        L"ПОДКЛЮЧЕНИЕ", // MT_BT_ST_CONNECTING
        L"ОТКЛЮЧЕНИЕ", // MT_BT_ST_CLOSING
        L"ОШИБКА", // MT_BT_ST_FAILED
        L"Нажмите кнопку на геймпаде", // MT_BT_PRESS_PAD
        L"ФОРМАТ ЭКРАНА", // MT_CFG_SCREEN_SHAPE
        L"РАЗМЕР ТЕКСТА", // MT_CFG_TEXT_SIZE
        L"ОБЫЧНЫЙ", // MT_TEXT_NORMAL
        L"КРУПНЫЙ", // MT_TEXT_LARGE
        L"Всё видно правильно? Без подтверждения прежняя настройка вернётся через %u с.", // MT_SCREEN_ASK
        L"ОСТАВИТЬ", // MT_SCREEN_KEEP
        L"ПРЕЖНИЕ НАСТРОЙКИ ЭКРАНА ВОССТАНОВЛЕНЫ", // MT_SCREEN_REVERTED
        L"ПЕРЕЗАПУСК УСТРОЙСТВ", // MT_DV_TITLE
        L"ВСЕ", // MT_DV_ALL
        L"USB-ЗВУК", // MT_DV_AUDIO
        L"USB-ГЕЙМПАДЫ", // MT_DV_PADS
        L"ЖДИТЕ", // MT_DV_WAIT
        L"НЕТ", // MT_DV_ABSENT
        L"ГОТОВО", // MT_DV_READY
        L"ОБЩЕЕ", // MT_DV_SHARED
        L"НЕТ ОТВЕТА", // MT_DV_NO_ANSWER
        L"Перезапускает USB-устройства, с которыми работает AnyLink 360, без отключения от порта. USB-накопители, хабы и геймпады Xbox 360 и Xbox One не затрагиваются.", // MT_DV_HELP
        L"Устройство не вернулось. Консоль не может отключить питание USB-порта: выключите её, выньте устройство на 10 секунд, вставьте снова и включите консоль.", // MT_DV_POWER
        L"Перезапустить сейчас? Звук, сеть или геймпады могут пропасть на время до полуминуты. Они вернутся сами.", // MT_DV_ASK
        L"Ваш геймпад зависит от этого устройства и отключится. Если он не вернётся, нажмите его кнопку.", // MT_DV_ASK_PAD
        L"НЕТ", // MT_DV_NO
        L"ДА", // MT_DV_YES
        L"Идёт перезапуск. Можно выйти с этого экрана, всё завершится само.", // MT_DV_RUNNING
        L"Недоступно в режиме Cloud и во время облачной игры.", // MT_DV_CLOUD
        L"Обновление загружается или копируется. Повторите, когда оно закончится.", // MT_DV_UPDATE
        L"Консоль ещё запускается. Повторите через несколько секунд.", // MT_DV_BOOT
        L"ОБЩЕЕ: часть этого устройства не относится к AnyLink 360, например USB-накопитель. Оно не затронуто.", // MT_DV_SHARED_HELP
        L"Устройства закрываются. Консоль перезагружается.", // MT_DV_CLOSING
        L"ЗВУКИ MANAGER", // MT_CFG_SOUNDS
        L"ГРОМКОСТЬ ЗВУКОВ", // MT_CFG_SOUND_VOLUME
        L"ПЛАГИНЫ КОНСОЛИ", // MT_PL_TITLE
        L"ЗАГРУЖЕН", // MT_PL_LOADED
        L"ОТКЛЮЧЁН", // MT_PL_OFF
        L"НЕТ ФАЙЛА", // MT_PL_MISSING
        L"%s читает этот файл при запуске.", // MT_PL_READS
        L"Не используется: сначала читается %s.", // MT_PL_SHADOW
        L"На диске, USB и картах памяти нет launch.ini или pploader.ini. Если он на USB, подключите накопитель и откройте этот экран снова.", // MT_PL_NONE
        L"A отключает выбранный плагин или включает его снова. Файл не удаляется.", // MT_PL_HELP
        L"Отключить этот плагин? Он останется в списке, его можно включить снова. Копия ini сохраняется как .anylink.bak. Применится после перезапуска.", // MT_PL_ASK_OFF
        L"Включить этот плагин снова? Он вернётся в свой слот или в первый свободный. Применится после перезапуска.", // MT_PL_ASK_ON
        L"Это AnyLink. После перезапуска его геймпады, Bluetooth и сеть работать не будут: держите под рукой геймпад Xbox 360. Чтобы включить его снова, откройте Manager и этот экран.", // MT_PL_ASK_SELF
        L"ДА, ОТКЛЮЧИТЬ", // MT_PL_YES_OFF
        L"ДА, ВКЛЮЧИТЬ", // MT_PL_YES_ON
        L"Сохранено. Применится после перезапуска консоли.", // MT_PL_DONE
        L"С ABadAvatar или XeUnshackle запустите эксплойт снова после перезапуска.", // MT_PL_RERUN
        L"Этот launch.ini находится во флеш-памяти консоли, AnyLink туда не пишет. Измените его в DashLaunch.", // MT_PL_FLASH
        L"Файл изменился после чтения. Ничего не изменено; проверьте список и повторите.", // MT_PL_E_CHANGED
        L"Все 5 слотов заняты. Сначала отключите другой плагин.", // MT_PL_E_FULL
        L"Этот ini нельзя безопасно прочитать или изменить: повреждён, в UTF-16 или больше 16 КБ. Ничего не изменено.", // MT_PL_E_READ
        L"Не удалось сохранить изменение. Проверьте место на накопителе и защиту от записи.", // MT_PL_E_WRITE
        L"Дата консоли сбита (напр. 2005). Нажмите Y в тесте скорости для синхронизации.", // MT_M_TLS_CLOCK_BAD
        L"СИНХР. ЧАСЫ", // MT_CLOCK_SYNC_BTN
        L"СИНХР. ЧАСОВ...", // MT_CLOCK_SYNCING
        L"ЧАСЫ СИНХРОНИЗИРОВАНЫ", // MT_CLOCK_SYNC_OK
        L"ОШИБКА СИНХР. ЧАСОВ", // MT_CLOCK_SYNC_FAIL
        L"ОБОЛОЧКА ПРИ ВЫХОДЕ", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- PL
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"AUDIO BLUETOOTH", // MT_HUB_AUDIO_BT
        L"AUDIO USB", // MT_HUB_AUDIO_USB
        L"KONTROLERY I URZĄDZENIA", // MT_HUB_CONTROLS
        L"DIAGNOSTYKA", // MT_HUB_DIAG
        L"USTAWIENIA", // MT_HUB_CONFIG
        L"JĘZYK", // MT_LANGUAGE
        L"PRZECHWYTYWANIE USB HID", // MT_CTRL_CAPTURE
        L"BATERIA", // MT_CTRL_BATTERY
        L"WIRTUALNY PAD XINPUT", // MT_CTRL_VIRTUAL
        L"GENERYCZNY HID (EKSP.)", // MT_CTRL_GENERIC
        L"KLAWIATURA / MYSZ", // MT_CTRL_KBM
        L"TESTER PADA / WIBRACJE", // MT_CTRL_TEST
        L"PRZEMAPOWANIE PRZYCISKÓW", // MT_CTRL_REMAP
        L"WŁ.", // MT_ON
        L"WYŁ.", // MT_OFF
        L"AUTO", // MT_DEFAULT
        L"BRAK", // MT_NONE
        L"WŁĄCZONE", // MT_ENABLED
        L"WYŁĄCZONE", // MT_DISABLED
        L"BRAK DANYCH", // MT_NO_REPORT
        L"PRZEWODOWY", // MT_WIRED
        L"PRZEMAPOWANIE STEROWANIA", // MT_REMAP_TITLE
        L"Naciśnij przycisk do przypisania...", // MT_REMAP_WAIT
        L"Przypisano", // MT_REMAP_DONE
        L"Nie wykryto przycisku (limit czasu)", // MT_REMAP_TIMEOUT
        L"RESETUJ NA AUTO", // MT_REMAP_RESET
        L"WYBIERZ", // MT_PROMPT_SELECT
        L"WSTECZ", // MT_PROMPT_BACK
        L"ZMIEŃ", // MT_PROMPT_CHANGE
        L"USUŃ BT", // MT_PROMPT_FORGET
        L"PRZECHWYĆ", // MT_PROMPT_CAPTURE
        L"RESET", // MT_PROMPT_RESET
        L"USTAWIENIA ZAPISANE", // MT_TOAST_SAVED
        L"PODŁĄCZ URZĄDZENIE PONOWNIE", // MT_TOAST_REPLUG
        L"RESET PRZEMAPOWANIA", // MT_TOAST_RESET
        L"PRZECHWYTYWANIE HID WYŁ. Włącz w wierszu 1 i podłącz ponownie.", // MT_CAPTURE_OFF
        L"BRAK PADA HID (USB / BT)", // MT_NO_HID
        L"BLUETOOTH A2DP / HFP I STEROWANIE AUDIO", // MT_HUB_SUBTITLE
        L"WYJŚCIE", // MT_EXIT
        L"[NACIŚNIJ A]", // MT_PRESS_A
        L"GOTOWY", // MT_READY
        L"INICJALIZACJA", // MT_INIT
        L"OCZEKIWANIE", // MT_WAITING
        L"AKTYWNY", // MT_ACTIVE
        L"WOLNY", // MT_FREE
        L"POŁĄCZONY", // MT_CONNECTED
        L"NIEDOSTĘPNY", // MT_UNAVAILABLE
        L"PLUGIN AKTYWNY: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"OSTRZEŻENIE: NIE ZNALEZIONO PLUGINU AnyLink360.xex", // MT_PLUGIN_NOT_FOUND
        L"PLUGIN NA DYSKU - ZRESTARTUJ KONSOLĘ", // MT_PLUGIN_ON_DISK
        L"ZAŁADUJ AnyLink360.xex W DASHLAUNCH (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"NACIŚNIJ (A) ABY PONOWIĆ LUB (B) ABY WRÓCIĆ", // MT_PLUGIN_RETRY_HINT
        L"SKANUJ URZĄDZENIA BT", // MT_BT_SCAN
        L"ZATRZYMAJ SKANOWANIE BT", // MT_BT_STOP_SCAN
        L"[SKANOWANIE...]", // MT_BT_SCANNING
        L"ROZŁĄCZ URZĄDZENIE", // MT_BT_DISCONNECT
        L"USUŃ ZAPISANE", // MT_BT_FORGET
        L"POŁĄCZ", // MT_PROMPT_CONNECT
        L"ROZŁĄCZ", // MT_PROMPT_DISCONNECT
        L"WYJŚCIE AUDIO L/P I WEJŚCIE MIKROFONU HFP", // MT_AUDIO_HDR
        L"GŁOŚNOŚĆ BLUETOOTH", // MT_AUDIO_VOL
        L"WYCISZ AUDIO", // MT_AUDIO_MUTE
        L"TRYB A2DP / HFP", // MT_AUDIO_PROFILE
        L"TON 440 HZ", // MT_AUDIO_TONE
        L"ZAPISZ CONFIG.INI", // MT_AUDIO_SAVE
        L"URZĄDZENIE USB", // MT_USB_DEVICE
        L"KANAŁY USB", // MT_USB_CHANNELS
        L"GŁOŚNOŚĆ USB", // MT_USB_VOL
        L"WYCISZ USB", // MT_USB_MUTE
        L"TRASA WYJŚCIA", // MT_USB_OUTPUT
        L"TESTUJ KANAŁY", // MT_USB_TEST
        L"ODŚWIEŻ DZIENNIK", // MT_DIAG_REFRESH
        L"OSTATNIE LINIE AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"ZAPISZ KONFIGURACJĘ", // MT_CFG_SAVE
        L"PONOWNIE POŁĄCZ OSTATNIE BT", // MT_CFG_RECONNECT
        L"USUŃ ZAPISANE BT", // MT_CFG_FORGET
        L"SPRAWDŹ IPC", // MT_CFG_IPC
        L"MOTYW / KOLOR", // MT_THEME
        L"WYJDŹ DO PULPITU", // MT_CFG_EXIT
        L"ZIELONY", // MT_THEME_GREEN
        L"NIEBIESKI", // MT_THEME_BLUE
        L"CZERWONY", // MT_THEME_RED
        L"POMARAŃCZOWY", // MT_THEME_ORANGE
        L"FIOLETOWY", // MT_THEME_PURPLE
        L"TESTER PADA I WIBRACJE", // MT_TESTER_TITLE
        L"PRZYTRZYMAJ X: WIBRACJE | Y: ZERUJ MIN/MAKS | B: WSTECZ", // MT_TESTER_HOLD_HINT
        L"WIBRACJE WYBRANEGO GRACZA (0,7 S)", // MT_TESTER_VIB_TOAST
        L"BRAK PADA NA TYM PORCIE", // MT_TESTER_NO_PAD
        L"A = PRZECHWYĆ | LEWO/PRAWO = ZMIEŃ | X = RESET", // MT_REMAP_HINT
        L"ROZŁĄCZ PADY BT", // MT_CTRL_DISCONNECT_PADS
        L"RESETUJ MAPOWANIE PRZYCISKÓW", // MT_CTRL_RESET_REMAP
        L"RESET FABRYCZNY (WSZYSTKO + BT)", // MT_CFG_FACTORY_RESET
        L"ROZŁĄCZANIE PADÓW BT...", // MT_TOAST_PADS_DISCONNECTED
        L"NACIŚNIJ A PONOWNIE ABY POTWIERDZIĆ RESET", // MT_TOAST_FACTORY_CONFIRM
        L"RESET ZAKOŃCZONY - USUNIĘTO WSZYSTKIE BT", // MT_TOAST_FACTORY_DONE
        L"ROZŁĄCZ PADY", // MT_PROMPT_DISC_PADS
        L"Urządzenie usunięte i wyczyszczone", // MT_TOAST_FORGOTTEN
        L"Nie można usunąć urządzenia", // MT_TOAST_FORGET_FAIL
        L"Zapisane urządzenie usunięte (czysta konfiguracja)", // MT_TOAST_FORGOTTEN_CONFIG
        L"Błąd usuwania urządzenia", // MT_TOAST_FORGET_CONFIG_FAIL
        L"Rozłączanie urządzenia BT...", // MT_TOAST_DISCONNECTING
        L"Zatrzymywanie skanowania BT...", // MT_TOAST_STOP_SCAN
        L"Wyszukiwanie urządzeń...", // MT_TOAST_SCANNING
        L"Adapter BT nie jest gotowy", // MT_TOAST_ADAPTER_NOT_READY
        L"Rozłączanie aktywnego połączenia...", // MT_TOAST_DISCONNECTING_LINK
        L"Nawiązywanie połączenia ACL/AVDTP...", // MT_TOAST_CONNECTING_LINK
        L"Nie można nawiązać połączenia", // MT_TOAST_CONNECT_FAIL
        L"Dźwięk wyciszony", // MT_TOAST_AUDIO_MUTED
        L"Dźwięk włączony", // MT_TOAST_AUDIO_UNMUTED
        L"TRYB CZATU: HFP + MIKROFON (8 KHZ SCO)", // MT_TOAST_PROFILE_CHAT
        L"TRYB GRY: A2DP STEREO (48 KHZ)", // MT_TOAST_PROFILE_GAME
        L"TON 440HZ WŁ.", // MT_TOAST_TONE_ON
        L"TON 440HZ WYŁ.", // MT_TOAST_TONE_OFF
        L"Audio i profil zapisane w config.ini", // MT_TOAST_AUDIO_SAVED
        L"AUDIO USB: podłącz DAC/słuchawki UAC1 ponownie", // MT_TOAST_USB_DAC_HINT
        L"Dźwięk USB wyciszony", // MT_TOAST_USB_MUTED
        L"Dźwięk USB włączony", // MT_TOAST_USB_UNMUTED
        L"Testowanie kanałów USB (600 ms każdy)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI ZAPISANY (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"PRZECHWYTYWANIE HID WŁ.: PODŁĄCZ PAD PONOWNIE", // MT_TOAST_HID_ON
        L"PRZECHWYTYWANIE HID WYŁ.", // MT_TOAST_HID_OFF
        L"WIRTUALNY PAD XINPUT WŁ.", // MT_TOAST_PAD_ON
        L"WIRTUALNY PAD XINPUT WYŁ.", // MT_TOAST_PAD_OFF
        L"GENERYCZNY HID WŁ.: PODŁĄCZ PAD PONOWNIE", // MT_TOAST_GENERIC_ON
        L"GENERYCZNY HID WYŁ.", // MT_TOAST_GENERIC_OFF
        L"KLAWIATURA/MYSZ HID WŁ.: PODŁĄCZ PONOWNIE (EKSP.)", // MT_TOAST_KBM_ON
        L"KLAWIATURA/MYSZ HID WYŁ.", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG ZAKTUALIZOWANY", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI ZAPISANY", // MT_TOAST_CONFIG_SAVED
        L"PONOWNE ŁĄCZENIE OSTATNIEGO URZĄDZENIA...", // MT_TOAST_RECONNECTING
        L"BRAK POPRZEDNIEGO URZĄDZENIA W CONFIG.INI", // MT_TOAST_NO_PREV
        L"IPC v3.1 AKTYWNE (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"NIE WYKRYTO PLUGINU", // MT_TOAST_PLUGIN_MISSING
        L"POŁĄCZONY (INICJALIZACJA...) %04X:%04X", // MT_DEV_INIT_FORMAT
        L"NIE WYKRYTO - PODŁĄCZ DAC/SŁUCHAWKI UAC1", // MT_DEV_NOT_DETECTED
        L"BRAK BŁĘDÓW", // MT_NO_ERRORS
        L"[BRAK PADA]", // MT_PAD_NONE
        L"PAD", // MT_TAG_PAD
        L"KLAWIATURA", // MT_TAG_KEYBOARD
        L"MYSZ", // MT_TAG_MOUSE
        L"[Audio] ", // MT_TAG_AUDIO
        L"ŁĄCZENIE ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL POŁĄCZONY", // MT_STATE_ACL_CONNECTED
        L"AUDIO A2DP AKTYWNE", // MT_STATUS_A2DP_ACTIVE
        L"BŁĄD POŁĄCZENIA", // MT_STATUS_LINK_ERROR
        L"AUTO USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"TYLKO BT", // MT_ROUTE_BT_ONLY
        L"TYLKO USB", // MT_ROUTE_USB_ONLY
        L"AUDIO USB WYŁ. (usb_audio_enabled=0 w config.ini)", // MT_USB_AUDIO_DISABLED
        L"NIE ZNALEZIONO AnyLink360.log w Apps\\AnyLink 360", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u URZĄDZEŃ", // MT_DEVICES_FORMAT
        L"PRZEMAPOWANIE KROK PO KROKU (KREATOR)", // MT_REMAP_WIZARD
        L"ZAMIEŃ A / B", // MT_REMAP_SWAP_AB
        L"KREATOR ROZPOCZĘTY", // MT_WIZ_START
        L"KROK POMINIĘTY", // MT_WIZ_SKIP
        L"PRZEMAPOWANIE ZAKOŃCZONE", // MT_WIZ_DONE
        L"X = POMIŃ TERAZ", // MT_WIZ_SKIP_NOW
        L"POZOSTAŁO %u S", // MT_WIZ_SECONDS
        L"LEWY DRĄŻEK: PRZESUŃ W PRAWO", // MT_AXIS_LX
        L"LEWY DRĄŻEK: PRZESUŃ W GÓRĘ", // MT_AXIS_LY
        L"PRAWY DRĄŻEK: PRZESUŃ W PRAWO", // MT_AXIS_RX
        L"PRAWY DRĄŻEK: PRZESUŃ W GÓRĘ", // MT_AXIS_RY
        L"A / B ZAMIENIONE", // MT_TOAST_SWAP_AB_ON
        L"A / B PRZYWRÓCONE", // MT_TOAST_SWAP_AB_OFF
        L"PRZEMAPOWANIE ANULOWANE", // MT_WIZ_CANCELLED
        L"OCZEKIWANIE", // MT_STATE_IDLE
        L"OTWIERANIE L2CAP...", // MT_STATE_OPENING_L2CAP
        L"NEGOCJACJA AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"GŁOS HFP/SCO AKTYWNY", // MT_STATE_HFP_ACTIVE
        L"NIEZNANY", // MT_STATE_UNKNOWN
        L"ADAPTER: %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"GŁOŚNOŚĆ/WYCISZ/TRYB", // MT_CFG_SAVE_HINT
        L"[URUCHAMIANIE]", // MT_STATE_STARTING
        L"NEUTRALNY", // MT_STATE_NEUTRAL
        L"KOMPOZYTOWY", // MT_TAG_COMPOSITE
        L"TRYB ZAAWANSOWANY", // MT_ADVANCED_MODE
        L"TRYB ZAAWANSOWANY WŁ.", // MT_ADVANCED_ON
        L"TRYB ZAAWANSOWANY WYŁ.", // MT_ADVANCED_OFF
        L"PODŁĄCZ PAD (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"KLAWIATURA I MYSZ", // MT_KBM_TITLE
        L"WŁĄCZ KLAWIATURĘ / MYSZ", // MT_KBM_ENABLE
        L"CZUŁOŚĆ MYSZY", // MT_KBM_SENS
        L"MARTWA STREFA MYSZY", // MT_KBM_DEAD
        L"ODWRÓĆ OŚ Y MYSZY", // MT_KBM_INVERT
        L"PRZEMAPUJ KLAWIATURĘ", // MT_KBM_REMAP_KEYS
        L"PRZEMAPUJ MYSZ", // MT_KBM_REMAP_MOUSE
        L"RESETUJ KLAWIATURĘ / MYSZ", // MT_KBM_RESET
        L"NACIŚNIJ KLAWISZ...", // MT_KBM_PRESS_KEY
        L"NACIŚNIJ PRZYCISK MYSZY...", // MT_KBM_PRESS_MOUSE
        L"MAPPER KLAW./MYSZY WŁ. (PODŁĄCZ PONOWNIE JEŚLI TRZEBA)", // MT_KBM_MAP_ON
        L"MAPPER KLAW./MYSZY WYŁ.", // MT_KBM_MAP_OFF
        L"TEST DRĄŻKÓW ANALOGOWYCH", // MT_ANALOG_TITLE
        L"LEWY DRĄŻEK", // MT_ANALOG_LEFT
        L"PRAWY DRĄŻEK", // MT_ANALOG_RIGHT
        L"PORUSZ DRĄŻKAMI I SPUSTAMI", // MT_ANALOG_HINT
        L"MARTWA STREFA", // MT_ANALOG_DZ
        L"WEWNĄTRZ", // MT_ANALOG_INSIDE
        L"NA ZEWNĄTRZ", // MT_ANALOG_OUTSIDE
        L"PODĄŻAJ ZA KROPKĄ (TEST OKRĘŻNY)", // MT_ANALOG_FOLLOW
        L"GALERIA UKŁADÓW PADÓW", // MT_LAYOUTS_TITLE
        L"LEWO/PRAWO LUB A: ZMIEŃ WYGLĄD", // MT_LAYOUTS_HINT
        L"CEL POMINIĘTY (WYŁ.)", // MT_REMAP_TARGET_OFF
        L"CEL ZRESETOWANY (AUTO)", // MT_REMAP_TARGET_AUTO
        L"WYJĄTEK USUNIĘTY", // MT_EXC_REMOVED
        L"TYTUŁ WYŁĄCZONY (EMULACJA WYŁ.)", // MT_EXC_ADDED
        L"LISTA ZAKTUALIZOWANA", // MT_LIST_UPDATED
        L"PRZYTRZYMAJ START+BACK 2S: ANULUJ | 8S: POMIŃ", // MT_WIZ_HOLD_CANCEL
        L"AUDIO USB DS4/PS5", // MT_DS4_AUDIO
        L"LEWY DRĄŻEK -> KRZYŻAK (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"LEWY DRĄŻEK -> KRZYŻAK WŁ.", // MT_TOAST_LS_DPAD_ON
        L"LEWY DRĄŻEK -> KRZYŻAK WYŁ.", // MT_TOAST_LS_DPAD_OFF
        L"KREATOR / PEŁNY INSTALATOR", // MT_INST_MENU_ITEM
        L"INSTALATOR ANYLINK 360 v6.1", // MT_INST_TITLE
        L"1/5  WYBIERZ JĘZYK", // MT_INST_STEP_LANG
        L"2/5  TYP KONSOLI / HACK", // MT_INST_STEP_HACK
        L"3/5  ŹRÓDŁO I OPCJE", // MT_INST_STEP_OPTS
        L"4/5  SLOTY DASHLAUNCH", // MT_INST_STEP_SLOTS
        L"5/5  INSTALACJA ANYLINK 360", // MT_INST_STEP_RUN
        L"Wybierz język, aby rozpocząć konfigurację.", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini na Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini na Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Eksperyment.)", // MT_INST_HACK_PP
        L"ŹRÓDŁO PLIKÓW", // MT_INST_SRC
        L"GITHUB (ONLINE)", // MT_INST_SRC_ONLINE
        L"PLIKI LOKALNE (OFFLINE)", // MT_INST_SRC_LOCAL
        L"DYSK DOCELOWY", // MT_INST_DRIVE
        L"WŁĄCZ USB ETHERNET (1G / 100M)", // MT_INST_USB_ETH
        L"SLOT PLUGINU", // MT_INST_SLOT_LABEL
        L"AUTO (PIERWSZY WOLNY)", // MT_INST_SLOT_AUTO
        L"USUŃ ZAZNACZONE PLUGINY", // MT_INST_RM_CONFLICTS
        L"ROZPOCZNIJ INSTALACJĘ TERAZ", // MT_INST_START_BTN
        L"DALEJ", // MT_INST_NEXT
        L"PRZEJDŹ DO MANAGERA", // MT_INST_SKIP
        L"RESTARTUJ KONSOLĘ", // MT_INST_REBOOT
        L"PONÓW", // MT_INST_RETRY
        L"OTWÓRZ MANAGER", // MT_INST_OPEN_MGR
        L"WYKRYTO", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3: AnyLink360.xex i launch.ini zostaną zapisane na Hdd1:.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle: AnyLink360.xex na Hdd1:, launch.ini na Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader: AnyLink360.xex i pploader.ini w Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Wykryto starszą wersję AnyLink -> zostanie zastąpiona najnowszą.", // MT_INST_OLD_FOUND
        L"Są kolidujące pluginy: przejdź wyżej i zaznacz, które usunąć.", // MT_INST_CONFLICTS_FOUND
        L"DOSTĘPNA AKTUALIZACJA NA GITHUB", // MT_INST_UPD_TITLE
        L"Dostępna jest nowsza wersja AnyLink 360. Zainstalować teraz czy pominąć?", // MT_INST_UPD_BODY
        L"ZAINSTALUJ AKTUALIZACJĘ", // MT_INST_UPD_NOW
        L"POMIŃ NA RAZIE", // MT_INST_UPD_SKIP
        L"WOLNY", // MT_INST_SLOT_FREE
        L"KONFLIKT", // MT_INST_SLOT_CONFLICT
        L"TRYB CLOUD GAMING (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"WYMAGANY RESTART", // MT_CLOUD_MODE_RESTART
        L"Tryb cloud gaming WŁĄCZONY: AmpJack i audio Bluetooth nie mogą być używane w tym trybie. Zrestartuj konsolę, aby zastosować.", // MT_CLOUD_MODE_ON
        L"Tryb cloud gaming WYŁĄCZONY: AmpJack i audio Bluetooth są znów dostępne. Zrestartuj konsolę, aby zastosować.", // MT_CLOUD_MODE_OFF
        L"ODWRÓĆ OŚ X MYSZY", // MT_KBM_INVERT_X
        L"MYSZ NA PRAWY DRĄŻEK", // MT_KBM_MOUSE_TO_STICK
        L"POPRAWKI WYJŚCIA CLOUD (EKSPERYMENTALNE)", // MT_CLOUD_EXIT_FIX_LABEL
        L"CELOWANIE BEZPOŚREDNIE (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"DODAJ AnyLink360.xex DO Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER NIE ZAŁADOWAŁ AnyLink360.xex - ZOBACZ manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"ID TYTUŁU", // MT_MH_TITLE_ID
        L"KAMERA", // MT_MH_CAMERA
        L"KAMERA ZNALEZIONA", // MT_MH_CAMERA_MATCHED
        L"BRAK KAMERY", // MT_MH_NO_CAMERA
        L"WEJŚCIE KLAWIATURA/MYSZ", // MT_MH_KBM_INPUT
        L"LINIE KAMERY", // MT_MH_CAMERA_LINES
        L"OSTATNIE UŻYCIE", // MT_MH_LAST_USE
        L"ODŚWIEŻ", // MT_MH_REFRESH
        L"STAN ODŚWIEŻONY", // MT_MH_REFRESHED
        L"RAPORT URZĄDZENIA", // MT_DEVREP_TITLE
        L"UTWÓRZ", // MT_DEVREP_GENERATE
        L"NIE WYKRYTO URZĄDZEŃ", // MT_DEVREP_EMPTY
        L"NACISKAJ PRZYCISKI URZĄDZENIA PODCZAS PRZECHWYTYWANIA", // MT_DEVREP_HINT
        L"PRZECHWYTYWANIE", // MT_DEVREP_CAPTURING
        L"ZAPIS RAPORTU", // MT_DEVREP_WRITING
        L"ZAPISANO", // MT_DEVREP_SAVED
        L"BŁĄD RAPORTU", // MT_DEVREP_ERROR
        L"NIEUŻYWANE", // MT_DEVREP_UNUSED
        L"BRAK FIRMWARE", // MT_BT_FW_MISSING
        L"BRAK FIRMWARE AIC8800. ZAINSTALUJ GO Z PAKIETU ANYLINK", // MT_BT_FW_AIC_MISSING
        L"FIRMWARE AIC8800 USZKODZONY. USUŃ AnyLink\\firmware\\aic8800 I ZAINSTALUJ PONOWNIE", // MT_BT_FW_AIC_CORRUPT
        L"NIE UDAŁO SIĘ WCZYTAĆ FIRMWARE AIC8800. ODŁĄCZ ADAPTER I PODŁĄCZ PONOWNIE", // MT_BT_FW_AIC_FAILED
        L"WI-FI: URUCHAMIANIE ADAPTERA", // MT_WIFI_STARTING
        L"WI-FI: BRAK FIRMWARE AIC8800. ZAINSTALUJ GO Z PAKIETU ANYLINK", // MT_WIFI_FW_MISSING
        L"WI-FI: FIRMWARE AIC8800 USZKODZONY. USUŃ AnyLink\\firmware\\aic8800 I ZAINSTALUJ PONOWNIE", // MT_WIFI_FW_CORRUPT
        L"WI-FI: BŁĄD ADAPTERA. ODŁĄCZ GO I PODŁĄCZ PONOWNIE", // MT_WIFI_ERROR
        L"WI-FI: WYSZUKIWANIE SIECI", // MT_WIFI_SEARCHING
        L"WI-FI: BRAK ZAPISANEJ SIECI. WYBIERZ JĄ W MENU WI-FI", // MT_WIFI_NO_NETWORK
        L"WI-FI: ŁĄCZENIE", // MT_WIFI_CONNECTING
        L"WI-FI: BŁĘDNE HASŁO. OTWÓRZ SIEĆ W MENU WI-FI I JE ZMIEŃ", // MT_WIFI_WRONG_KEY
        L"WI-FI: ZAPISANA SIEĆ NIE JEST W ZASIĘGU", // MT_WIFI_NOT_FOUND
        L"WI-FI: ZABEZPIECZENIA SIECI NIE PASUJĄ DO ZAPISANYCH LUB NIE SĄ OBSŁUGIWANE", // MT_WIFI_SECURITY
        L"WI-FI: UTRACONO POŁĄCZENIE, PONAWIANIE", // MT_WIFI_RETRYING
        L"WI-FI: POŁĄCZONO", // MT_WIFI_CONNECTED
        L"WI-FI: BRAK PLIKÓW ADAPTERA LUB SĄ USZKODZONE. ZAINSTALUJ ANYLINK PONOWNIE LUB SKOPIUJ JESZCZE RAZ FOLDER firmware", // MT_WIFI_FW_REPAIR
        L"WI-FI: WYŁĄCZONE", // MT_WIFI_OFF
        L"WI-FI: WYBIERZ SIEĆ. ŻADNA Z ZAPISANYCH NIE ŁĄCZY SIĘ SAMA", // MT_WIFI_PICK_NETWORK
        L"WI-FI: ŻADEN STEROWNIK NIE ZADZIAŁAŁ Z TYM ADAPTEREM. SPRÓBUJ INNEGO PORTU USB I URUCHOM KONSOLĘ PONOWNIE", // MT_WIFI_NO_DRIVER
        L"WI-FI: ZA MAŁO PAMIĘCI, PONOWNA PRÓBA NASTĄPI SAMA", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"ADAPTER", // MT_WIFI_ADAPTER
        L"KRAJ", // MT_WIFI_COUNTRY
        L"ZAPISANE SIECI", // MT_WIFI_SAVED_NETS
        L"SZUKAJ SIECI", // MT_WIFI_SCAN
        L"SZUKANIE...", // MT_WIFI_SCANNING
        L"UKRYTA SIEĆ", // MT_WIFI_HIDDEN
        L"OTWARTA", // MT_WIFI_OPEN
        L"FIRMOWA", // MT_WIFI_BUSINESS
        L"ŁĄCZ AUTOMATYCZNIE", // MT_WIFI_AUTOJOIN
        L"ZABEZPIECZENIA", // MT_WIFI_SECURITY_ROW
        L"ZMIEŃ HASŁO", // MT_WIFI_CHANGE_PASS
        L"ZAPOMNIJ TĘ SIEĆ", // MT_WIFI_FORGET
        L"RĘCZNIE", // MT_WIFI_MANUAL
        L"SYGNAŁ", // MT_WIFI_SIGNAL
        L"WI-FI: BRAK ADAPTERA. PODŁĄCZ ZGODNY ADAPTER WI-FI USB", // MT_WIFI_NO_ADAPTER
        L"URUCHOM KONSOLĘ PONOWNIE, ABY WŁĄCZYĆ WI-FI", // MT_WIFI_RESTART_ON
        L"NIE ZNALEZIONO SIECI. ZBLIŻ ADAPTER DO ROUTERA I SZUKAJ PONOWNIE", // MT_WIFI_EMPTY
        L"NIE MA JESZCZE ZAPISANYCH SIECI. WRÓĆ I WYBIERZ JEDNĄ Z LISTY", // MT_WIFI_EMPTY_SAVED
        L"AKTYWNY PLUGIN JEST STARSZY NIŻ TEN MANAGER I NIE MA MENU WI-FI. ZAKTUALIZUJ GO W USTAWIENIACH I URUCHOM KONSOLĘ PONOWNIE", // MT_WIFI_OLD_PLUGIN
        L"KRAJ, W KTÓRYM JESTEŚ, OKREŚLA DOZWOLONE KANAŁY I MOC. AUTO TO BEZPIECZNY WYBÓR", // MT_WIFI_COUNTRY_HINT
        L"KRAJ ZAPISANY. URUCHOM KONSOLĘ PONOWNIE, ABY GO ZASTOSOWAĆ", // MT_WIFI_COUNTRY_SAVED
        L"SZUKANIE PRZERYWA POŁĄCZENIE NA KILKA SEKUND", // MT_WIFI_SCAN_HINT
        L"SIEĆ ZAPISANA. ŁĄCZENIE...", // MT_WIFI_JOINING
        L"SIEĆ USUNIĘTA", // MT_WIFI_FORGOTTEN
        L"ZAPISANE HASŁO ZOSTANIE USUNIĘTE. NACIŚNIJ A JESZCZE RAZ, ABY POTWIERDZIĆ", // MT_WIFI_FORGET_ASK
        L"NIEPRAWIDŁOWE HASŁO: OD 8 DO 63 LITER, CYFR LUB SYMBOLI, BEZ POLSKICH ZNAKÓW", // MT_WIFI_BAD_PASS
        L"TA NAZWA JEST NIEPRAWIDŁOWA: NAJWYŻEJ 32 ZNAKI", // MT_WIFI_BAD_SSID
        L"NIE UDAŁO SIĘ OTWORZYĆ KLAWIATURY KONSOLI. SPRÓBUJ PONOWNIE", // MT_WIFI_KB_FAIL
        L"BRAK MIEJSCA NA KOLEJNE SIECI. NAJPIERW USUŃ JEDNĄ", // MT_WIFI_FULL
        L"NIE UDAŁO SIĘ. SPRÓBUJ PONOWNIE ZA KILKA SEKUND", // MT_WIFI_FAILED
        L"NIE UDAŁO SIĘ ZAPISAĆ wifi.ini. SPRAWDŹ WOLNE MIEJSCE NA DYSKU", // MT_WIFI_FILE_ERROR
        L"TEN ADAPTER MA TYLKO JEDEN STEROWNIK: NIE MA CZEGO WYBIERAĆ", // MT_WIFI_ONE_DRIVER
        L"TEN STEROWNIK JUŻ ZAWIÓDŁ. URUCHOM KONSOLĘ PONOWNIE, ABY SPRÓBOWAĆ ZNOWU", // MT_WIFI_DRIVER_TRIED
        L"TA SIEĆ MA STARE ZABEZPIECZENIA (WEP, WPA LUB TKIP). USTAW W ROUTERZE WPA2 LUB WPA3", // MT_WIFI_B_OLD
        L"TA SIEĆ WYMAGA WPA3, A TEN ADAPTER GO NIE OBSŁUGUJE. ZEZWÓL NA WPA2 W ROUTERZE", // MT_WIFI_B_WPA3
        L"TEN ROUTER UŻYWA STARSZEJ ODMIANY WPA3 (BEZ H2E). ZAKTUALIZUJ GO LUB ZEZWÓL NA WPA2", // MT_WIFI_B_H2E
        L"TEN TYP SIECI NIE JEST OBSŁUGIWANY. DZIAŁAJĄ DOMOWE SIECI OTWARTE, WPA2 I WPA3", // MT_WIFI_B_OTHER
        L"Hasło Wi-Fi", // MT_WIFI_KB_PASS
        L"Od 8 do 63 znaków", // MT_WIFI_KB_PASS_HINT
        L"Od 8 do 63 znaków lub puste, jeśli nie ma hasła", // MT_WIFI_KB_PASS_OPEN
        L"Nazwa sieci", // MT_WIFI_KB_SSID
        L"Dokładnie jak w routerze, z tymi samymi wielkimi literami", // MT_WIFI_KB_SSID_HINT
        L"CZUŁOŚĆ CELOWANIA", // MT_MH_SENS
        L"CELOWANIE: ODWRÓĆ X", // MT_MH_INVERT_X
        L"CELOWANIE: ODWRÓĆ Y", // MT_MH_INVERT_Y
        L"STAN", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"ODRZUCONE ZAPISY", // MT_MH_REJECTED
        L"OSTATNIA GRA", // MT_MH_LAST_GAME
        L"OSTATNIA GRA: YAW / PITCH", // MT_MH_LAST_ANGLES
        L"LINIE PLIKU", // MT_MH_FILE
        L"IMPORT Z Usb0:\\", // MT_MH_IMPORT_USB
        L"IMPORT Z Hdd1:\\", // MT_MH_IMPORT_HDD
        L"NOWE %u  BŁĘDNE %u  POWTÓRZONE %u  BRAK MIEJSCA %u", // MT_MH_IMPORTED
        L"NIE ZNALEZIONO PLIKU", // MT_MH_NO_FILE
        L"BRAK LINII KAMERY", // MT_MH_NO_LINES
        L"NIE MOŻNA ZAPISAĆ", // MT_MH_SAVE_FAIL
        L"KAMERA AKTYWNA", // MT_MHR_OK
        L"BRAK GRY", // MT_MHR_NO_TITLE
        L"BRAK LINII DLA TEJ GRY", // MT_MHR_NO_LINE
        L"INNA WERSJA LUB STAMP", // MT_MHR_OTHER_BUILD
        L"NIE MOŻNA ODCZYTAĆ GRY", // MT_MHR_IDENTITY
        L"BŁĘDNA LINIA", // MT_MHR_BAD_LINE
        L"ADRES ODRZUCONY", // MT_MHR_ADDRESS
        L"NIESTABILNY WSKAŹNIK", // MT_MHR_POINTER
        L"NIEPRAWDOPODOBNA WARTOŚĆ", // MT_MHR_VALUE
        L"ZAPIS ZABLOKOWANY", // MT_MHR_WRITE
        L"KBM NIEAKTYWNE", // MT_MHR_KBM_OFF
        L"TRYB CLOUD", // MT_MHR_CLOUD
        L"TRYB BEZPIECZNY", // MT_MHR_SAFE
        L"KIEROWNICE / GITARY / PEDAŁY", // MT_PERIPH_TITLE
        L"URZĄDZENIE", // MT_PERIPH_DEVICE
        L"TYP URZĄDZENIA", // MT_PERIPH_TYPE
        L"PAD", // MT_PERIPH_GAMEPAD
        L"GITARA", // MT_PERIPH_GUITAR
        L"PERKUSJA", // MT_PERIPH_DRUMS
        L"KIEROWNICA", // MT_PERIPH_WHEEL
        L"PEDAŁY", // MT_PERIPH_PEDALS
        L"ZAPISZ DLA", // MT_PERIPH_SCOPE
        L"WSZYSTKIE GRY", // MT_PERIPH_ALL_GAMES
        L"SKRĘT", // MT_PERIPH_STEER
        L"GAZ", // MT_PERIPH_ACCEL
        L"HAMULEC", // MT_PERIPH_BRAKE
        L"SPRZĘGŁO", // MT_PERIPH_CLUTCH
        L"WYJŚCIE SPRZĘGŁA", // MT_PERIPH_CLUTCH_OUT
        L"MARTWA STREFA", // MT_PERIPH_DEADZONE
        L"CZUŁOŚĆ KIEROWNICY", // MT_PERIPH_SENS
        L"PRZYCISK BIEG W GÓRĘ (RB)", // MT_PERIPH_GEAR_UP
        L"PRZYCISK BIEG W DÓŁ (LB)", // MT_PERIPH_GEAR_DOWN
        L"ZAPISZ", // MT_PERIPH_SAVE
        L"USUŃ PROFIL", // MT_PERIPH_DELETE
        L"BRAK PADA USB / BT", // MT_PERIPH_NO_DEVICE
        L"WYŚRODKUJ KIEROWNICĘ LUB PUŚĆ PEDAŁ I NACIŚNIJ A", // MT_PERIPH_REST
        L"SKRĘĆ DO OPORU W OBIE STRONY I NACIŚNIJ A", // MT_PERIPH_MOVE_STEER
        L"WCIŚNIJ PEDAŁ DO OPORU I NACIŚNIJ A", // MT_PERIPH_MOVE_PEDAL
        L"ZA MAŁY RUCH", // MT_PERIPH_NO_MOVE
        L"PROFIL USUNIĘTY", // MT_PERIPH_DELETED
        L"NIEZAPISANE", // MT_PERIPH_UNSAVED
        L"Wykryty", // MT_WLS_DETECTED
        L"Brak firmware", // MT_WLS_FW_MISSING
        L"Błąd FW", // MT_WLS_FW_ERROR
        L"Gotowy", // MT_READY_WORD
        L"Niepodłączony", // MT_NOT_CONNECTED
        L"Niedostępne (kernel != 17559)", // MT_ENET_UNSUPPORTED
        L"Konflikt hooka", // MT_ENET_HOOK
        L"Oczekiwanie na adapter", // MT_ENET_WAITING
        L"Inicjalizacja", // MT_ENET_INIT
        L"Brak łącza (brak kabla)", // MT_ENET_LINKDOWN
        L"Połączono", // MT_ENET_CONNECTED
        L"Wyłączone", // MT_ENET_DISABLED
        L"TEST PRĘDKOŚCI", // MT_SPEEDTEST
        L"Plugin nieaktywny; sprawdzono pliki lokalne.", // MT_FW_LOCAL_ONLY
        L"Plugin wykrył firmware.", // MT_FW_PLUGIN_OK
        L"Plugin nie wykrył firmware w tej ścieżce.", // MT_FW_PLUGIN_NO
        L"Poczekaj na koniec bieżącej operacji.", // MT_WAIT_OPERATION
        L"Audio DS4/DualSense USB WŁ. (podłącz pada ponownie).", // MT_DS4_ON
        L"Audio DS4/DualSense USB WYŁ. (domyślnie).", // MT_DS4_OFF
        L"Uruchom konsolę ponownie, aby włączyć USB Ethernet", // MT_RESTART_USBETH
        L"ANULUJ", // MT_CANCEL
        L"SPRAWDŹ PLUGIN", // MT_VERIFY_PLUGIN
        L"INSTALUJ PAKIET", // MT_INSTALL_PACK
        L"PONÓW", // MT_RETRY
        L"START", // MT_START
        L"TEST INTERNETU", // MT_SPD_HEADER
        L"Serwer", // MT_SPD_SERVER
        L"PING (TCP)", // MT_SPD_PING
        L"POBIERANIE (HTTPS)", // MT_SPD_DOWNLOAD
        L"POMIAR PINGU...", // MT_SPD_MEAS_PING
        L"POMIAR POBIERANIA...", // MT_SPD_MEAS_DL
        L"ZAKOŃCZONO", // MT_SPD_COMPLETED
        L"ANULOWANO", // MT_SPD_CANCELLED
        L"BŁĄD", // MT_ERROR_WORD
        L"Próbki", // MT_SPD_SAMPLES
        L"Ostatni", // MT_SPD_LAST
        L"Pobrano", // MT_SPD_DOWNLOADED
        L"Postęp", // MT_PROGRESS
        L"Średnia", // MT_SPD_AVERAGE
        L"Naciśnij A, aby rozpocząć test.", // MT_SPD_PRESS_A
        L"RESTART", // MT_RESTART_WORD
        L"RESTARTOWANIE", // MT_RESTARTING
        L"EMULACJA DLA GIER", // MT_EXC_TITLE
        L"AKTUALIZACJA", // MT_UPDATE_TITLE
        L"WYKLUCZ / WŁĄCZ", // MT_EXC_TOGGLE
        L"USUŃ", // MT_REMOVE
        L"ODŚWIEŻ", // MT_REFRESH
        L"SPRAWDŹ", // MT_CHECK
        L"WIBRACJE", // MT_VIBRATION
        L"SPUSTY IMPULSOWE", // MT_IMPULSE
        L"AKTUALIZUJ (GITHUB)", // MT_CFG_UPDATE
        L"FIRMWARE (GITHUB)", // MT_CFG_FIRMWARE
        L"POTWIERDŹ [A]", // MT_CONFIRM_A
        L"[WSZYSTKO + BT]", // MT_ALL_BT
        L"TRYB GITARY: WŁ.", // MT_GUITAR_ON
        L"TRYB GITARY: WYŁ.", // MT_GUITAR_OFF
        L"PROFIL ZAPISANY", // MT_PROFILE_SAVED
        L"PROFIL WCZYTANY", // MT_PROFILE_LOADED
        L"PROFIL USUNIĘTY", // MT_PROFILE_DELETED
        L"BRAK PROFILU", // MT_NO_PROFILE
        L"ODSŁUCH MIKROFONU WŁ.", // MT_MIC_MONITOR_ON
        L"ODSŁUCH MIKROFONU WYŁ.", // MT_MIC_MONITOR_OFF
        L"PANEL GUIDE WŁ.", // MT_GUIDE_ON
        L"PANEL GUIDE WYŁ.", // MT_GUIDE_OFF
        L"PLUGIN ZAŁADOWANY, IPC NIE DZIAŁA", // MT_PS_NO_IPC
        L"Zaktualizuj Manager i plugin, potem restart.", // MT_PS_NO_IPC_HINT
        L"BRAK W PLIKU INI", // MT_PS_NOT_LISTED
        L"Naciśnij X, aby naprawić.", // MT_PS_NOT_LISTED_HINT
        L"WSZYSTKIE 5 SLOTÓW ZAJĘTE", // MT_PS_SLOTS_BUSY
        L"Zwolnij slot w ini i napraw.", // MT_PS_SLOTS_BUSY_HINT
        L"NA LIŚCIE, BRAK .XEX", // MT_PS_XEX_MISSING
        L"NA LIŚCIE, NIE ZAŁADOWANY", // MT_PS_NOT_LOADED
        L"Restart. Dalej nic: sprawdź DashLaunch i wariant.", // MT_PS_NOT_LOADED_DL
        L"Uruchom XeUnShackle ponownie i otwórz Manager.", // MT_PS_NOT_LOADED_XE
        L"Uruchom ponownie Peer Pressure + pploader.", // MT_PS_NOT_LOADED_PP
        L"NAPRAW", // MT_REPAIR
        L"NAPRAW PLUGIN", // MT_CFG_REPAIR
        L"Przygotowanie instalacji...", // MT_IMSG_START
        L"Pobieranie i sprawdzanie pluginu...", // MT_IMSG_PLUGIN
        L"Zapisywanie Managera i ustawień...", // MT_IMSG_FINAL
        L"Dysk niedostępny lub tylko do odczytu. Bez zmian.", // MT_IERR_STORAGE
        L"Nie można odczytać ini. Bez zmian.", // MT_IERR_INI_READ
        L"Ten slot zajmuje inny plugin. Wybierz inny.", // MT_IERR_SLOT_FOREIGN
        L"Wszystkie 5 slotów zajęte. Zwolnij jeden.", // MT_IERR_SLOTS_FULL
        L"Brak pliku pluginu. Bez zmian.", // MT_IERR_SOURCE
        L"Plik pluginu uszkodzony. Bez zmian.", // MT_IERR_DAMAGED
        L"Plik innego wariantu. Bez zmian.", // MT_IERR_VARIANT
        L"Nie skopiowano (pełny dysk?). Został poprzedni.", // MT_IERR_XEX_WRITE
        L"Plugin skopiowany, ini bez zmian. Ponów.", // MT_IERR_INI_WRITE
        L"Nie przywrócono: użyj pliku .bak.", // MT_IERR_RESTORE
        L"Błąd instalatora. Sprawdź log Managera.", // MT_IERR_OTHER
        L"Gotowe. Naciśnij A, aby zrestartować.", // MT_IDONE
        L"Gotowe, ale w tej paczce brakuje plików. Użyj aktualizacji, aby je uzupełnić.", // MT_IDONE_MISSING
        L"RAPORT PROBLEMU (QR)", // MT_REPORT_TITLE
        L"Nic nie jest wysyłane. Zeskanuj lub skopiuj report.txt.", // MT_REPORT_HINT
        L"Zapisano: Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"Nie można zapisać report.txt", // MT_REPORT_SAVE_FAIL
        L"Tekst za długi na QR. Użyj report.txt.", // MT_REPORT_NO_QR
        L"SPRAWDZAJ AKTUALIZACJE PRZY STARCIE", // MT_CFG_UPDATE_CHECK
        L"USTAWIENIA TECHNICZNE", // MT_CFG_ADV_HDR
        L"Zmieniaj tylko na prośbę. Domyślne jest bezpieczne.", // MT_ADV_WARN
        L"PODTRZYMANIE BLE", // MT_ADV_BLE_KEEPALIVE
        L"WORKER BT ZDARZENIOWY", // MT_ADV_BT_WORKER
        L"MINIMALNY START SWITCH PRO", // MT_ADV_SWITCH_INIT
        L"SZCZEGÓŁOWA DIAGNOSTYKA", // MT_ADV_DIAG
        L"BEZPIECZNE WYJŚCIE Z CLOUD (PAUZA HOOKÓW)", // MT_ADV_CLOUD_EXIT
        L"Nie można zmienić ustawienia.", // MT_FLAG_FAIL
        L"BT/HID/audio działają; wyłączony tylko USB Ethernet (%s).", // MT_ENET_D_CONFLICT
        L"Wymaga kernela 17559 i poprawnych sygnatur; nic nie zmieniono.", // MT_ENET_D_UNSUPPORTED
        L"Podłącz zgodny adapter USB ASIX/RTL8153.", // MT_ENET_D_WAITING
        L"Inicjalizacja adaptera Ethernet USB...", // MT_ENET_D_INIT
        L"Adapter gotowy; podłącz kabel Ethernet.", // MT_ENET_D_LINKDOWN
        L"Uruchom konsolę ponownie, aby zastosować.", // MT_ENET_D_RESTART
        L"Włącz USB ETHERNET (17559) w ustawieniach i uruchom ponownie.", // MT_ENET_D_ENABLE
        L"Nie można rozpocząć pobierania firmware.", // MT_FW_START_FAIL
        L"NIEZNANY", // MT_UPD_UNKNOWN
        L"Gotowy do sprawdzenia aktualizacji.", // MT_UPD_READY
        L"FIRMWARE: GitHub Releases", // MT_FWS_SOURCE
        L"PLIKI", // MT_FWS_FILES
        L"BRAK", // MT_FWS_MISSING
        L"DOKŁADNA ŚCIEŻKA", // MT_FWS_PATH
        L"PLUGIN: NIEAKTYWNY (uruchom ponownie)", // MT_FWS_NOT_ACTIVE
        L"PLUGIN: WYKRYTO", // MT_FWS_DETECTED
        L"PLUGIN: BRAK ADAPTERA BT (zainstaluj pakiet i podłącz)", // MT_FWS_NO_ADAPTER
        L"PLUGIN: NIE WYKRYTO (sprawdź ścieżkę)", // MT_FWS_NOT_DETECTED
        L"PLUGIN: naciśnij [X], aby sprawdzić.", // MT_FWS_PRESS_X
        L"[A] instaluj pakiet, [X] sprawdź.", // MT_FWS_PRESS_A
        L"Tylko firmware do redystrybucji. Xbox Wireless Adapter instaluje się z PC.", // MT_FWS_REDIST
        L"MYSZ %s", // MT_KBM_MOUSE_AXIS
        L"WYGŁADZANIE", // MT_KBM_SMOOTHING
        L"PROFIL TITLEID", // MT_KBM_PROFILE_ID
        L"NOWY", // MT_KBM_NEW
        L"ZAPISZ / DUPLIKUJ", // MT_KBM_SAVE_PROFILE
        L"WCZYTAJ PROFIL", // MT_KBM_LOAD_PROFILE
        L"USUŃ PROFIL", // MT_KBM_DELETE_PROFILE
        L"TRYB GITARY", // MT_GUITAR_LABEL
        L"EMULACJA WYŁ.", // MT_EMU_OFF
        L"GITARA RB4: EFEKTY", // MT_RB4_PICKUP
        L"GITARA RB4: TYP", // MT_RB4_SUBTYPE
        L"GITARA RB4: PRZECHYŁ WŁ.", // MT_RB4_TILT_ON
        L"GITARA RB4: PRZECHYŁ WYŁ.", // MT_RB4_TILT_OFF
        L"Anulowano", // MT_M_CANCELLED
        L"Nieznany błąd", // MT_M_UNKNOWN_ERROR
        L"błąd sieci/TLS", // MT_M_NET_ERROR
        L"Plik %s jest pusty", // MT_M_FILE_EMPTY
        L"Plik %s jest pusty lub za duży", // MT_M_FILE_EMPTY_BIG
        L"%s: nieprawidłowe pole: %s", // MT_M_FIELD_INVALID
        L"%s: brak pola: %s", // MT_M_FIELD_MISSING
        L"%s: %s", // MT_M_PREFIXED
        L"Nieprawidłowy pakiet firmware", // MT_M_PACK_INVALID
        L"Pakiet firmware jest za mały lub za duży", // MT_M_PACK_SIZE_RANGE
        L"Nie udało się odczytać pakietu firmware", // MT_M_PACK_READ
        L"Pakiet firmware jest niepełny (%s)", // MT_M_PACK_TRUNCATED
        L"nagłówek", // MT_M_PART_HEADER
        L"nazwa pliku", // MT_M_PART_NAME
        L"rozmiar pliku", // MT_M_PART_LENGTH
        L"Pakiet firmware jest niepełny lub zawiera zbyt duży plik", // MT_M_PACK_TRUNC_BIG
        L"Plik nie jest pakietem firmware AnyLink", // MT_M_PACK_MAGIC
        L"Nieobsługiwana wersja pakietu: %lu", // MT_M_PACK_VERSION
        L"Nieprawidłowa liczba plików w pakiecie", // MT_M_PACK_COUNT
        L"Pakiet ma plików: %lu; według firmware.txt powinno być: %lu", // MT_M_PACK_COUNT_DIFF
        L"Pakiet zawiera niedozwoloną nazwę pliku", // MT_M_PACK_NAME_BAD
        L"Pakiet zawiera powtórzony plik", // MT_M_PACK_DUP
        L"Pakiet ma na końcu zbędne dane", // MT_M_PACK_EXTRA
        L"Nie udało się otworzyć pobranego pakietu", // MT_M_PACK_OPEN
        L"Nie udało się odczytać rozmiaru pakietu", // MT_M_PACK_SIZE_READ
        L"Nieprawidłowy rozmiar pakietu", // MT_M_PACK_SIZE_BAD
        L"Ścieżka jest za długa", // MT_M_PATH_LONG
        L"Nie udało się odczytać %s z pakietu", // MT_M_PACK_READ_FILE
        L"Nie udało się zapisać %s", // MT_M_WRITE_FILE
        L"Nie udało się utworzyć pliku tymczasowego", // MT_M_TEMP_CREATE
        L"Nie udało się zapisać pobranego pliku", // MT_M_TEMP_CLOSE
        L"Pobieranie %s: %s", // MT_M_DOWNLOAD_OF
        L"Błędne SHA256: %s", // MT_M_SHA_BAD
        L"Nie udało się przygotować folderu %s", // MT_M_PREPARE_DIR
        L"Sprawdzanie firmware.txt w GitHub Releases...", // MT_M_FW_CHECKING
        L"Pobieranie %s...", // MT_M_DOWNLOADING
        L"Sprawdzanie SHA256 i rozpakowywanie pakietu...", // MT_M_FW_VERIFYING
        L"Rozmiar pakietu nie zgadza się z firmware.txt", // MT_M_FW_SIZE_DIFF
        L"Instalowanie plików firmware: %lu...", // MT_M_FW_INSTALLING
        L"Firmware zaktualizowany (plików: %lu). Uruchom konsolę ponownie, aby go wczytać.", // MT_M_FW_DONE
        L"Można pobrać pakiet firmware z GitHub Releases.", // MT_M_FW_READY
        L"Rozpoczynanie pobierania pakietu firmware...", // MT_M_FW_STARTING
        L"Nie udało się uruchomić zadania w tle", // MT_M_THREAD_FAIL
        L"Adres nie używa HTTPS", // MT_M_URL_NOT_HTTPS
        L"Nieprawidłowa nazwa serwera", // MT_M_HOST_BAD
        L"Nieprawidłowy port", // MT_M_PORT_BAD
        L"Adres jest za długi", // MT_M_URL_LONG
        L"Adres jest pusty", // MT_M_URL_EMPTY
        L"DNS nie znalazł %s", // MT_M_DNS_FAIL
        L"Brak odpowiedzi DNS dla %s", // MT_M_DNS_NO_REPLY
        L"Nie udało się wczytać certyfikatu %s", // MT_M_CERT_FAIL
        L"Pobierany plik jest za duży", // MT_M_DL_TOO_BIG
        L"Plik wersji jest za duży", // MT_M_LIST_TOO_BIG
        L"Nie udało się zapisać pliku", // MT_M_WRITE_FAIL
        L"Nie udało się przygotować połączenia TLS", // MT_M_TLS_INIT
        L"%s: nie udało się połączyć z %s", // MT_M_CONNECT_FAIL
        L"%s: nie udało się połączyć z %s: %s", // MT_M_CONNECT_FAIL_WHY
        L"Negocjacja TLS z %s nie powiodła się: %s", // MT_M_TLS_HANDSHAKE
        L"Żądanie HTTP jest za długie", // MT_M_REQ_LONG
        L"TLS nie mógł wysłać żądania%s%s", // MT_M_TLS_SEND
        L"TLS nie mógł odczytać odpowiedzi%s%s", // MT_M_TLS_READ
        L"TLS przerwał pobieranie%s%s", // MT_M_TLS_CUT
        L"Odpowiedź HTTP jest niepełna", // MT_M_HTTP_INCOMPLETE
        L"Nieprawidłowa odpowiedź HTTP", // MT_M_HTTP_BAD
        L"Serwer podał nieprawidłowy rozmiar pliku", // MT_M_HTTP_LENGTH
        L"Serwer odpowiedział w nieobsługiwanym formacie (chunked)", // MT_M_HTTP_CHUNKED
        L"Serwer przekierował bez podania adresu", // MT_M_REDIR_NO_LOC
        L"Adres przekierowania jest za długi", // MT_M_REDIR_LONG
        L"Zbyt wiele przekierowań", // MT_M_REDIR_MANY
        L"Nie udało się wykonać przekierowania", // MT_M_REDIR_BAD
        L"Przekierowanie nie używa HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Niepełne pobieranie (%lu/%lu bajtów)", // MT_M_DL_INCOMPLETE
        L"Nieprawidłowe miejsce docelowe pobierania", // MT_M_DEST_BAD
        L"Pobrany plik ma błędne SHA256; niczego nie zmieniono", // MT_M_SHA_UNTOUCHED
        L"Nie udało się zastąpić %s (%s)", // MT_M_REPLACE_FAIL
        L"Sprawdzanie GitHub Releases...", // MT_M_UPD_CHECKING
        L"Nie znaleziono pluginu. Włącz AnyLink lub sprawdź launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"Typ konsoli jest niejasny. Wybierz go w TYP KONSOLI: RGH/JTAG, XeUnshackle lub Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"Masz już najnowszą wersję (v%s)", // MT_M_UPD_LATEST
        L"Nie udało się przygotować ponownego uruchomienia Managera", // MT_M_UPD_RELAUNCH_FAIL
        L"Wewnętrzny błąd aktualizatora", // MT_M_UPD_INTERNAL
        L"Rozpoczynanie aktualizacji...", // MT_M_UPD_STARTING
        L"Nie udało się uruchomić zaktualizowanego Managera", // MT_M_UPD_LAUNCH_FAIL
        L"Aktualizacja Managera nie została ukończona", // MT_M_UPD_STATE_BAD
        L"Można zmierzyć ping i pobieranie HTTPS.", // MT_M_SPD_READY
        L"Pomiar opóźnienia (ping TCP, 3 próbki)...", // MT_M_SPD_PING
        L"Pomiar szybkości pobierania (HTTPS)...", // MT_M_SPD_DOWN
        L"Ping do %s nie powiódł się: %s", // MT_M_SPD_PING_FAIL
        L"Błąd %s (%d)", // MT_M_CALL_FAIL
        L"Nieprawidłowy adres IP %s", // MT_M_IP_BAD
        L"Pobrano za mało danych (%llu bajtów)", // MT_M_SPD_SHORT
        L"Nie udało się uruchomić sieci", // MT_M_NET_INIT
        L"Błąd podczas testu (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Test anulowany.", // MT_M_SPD_CANCELLED
        L"Test nie powiódł się", // MT_M_SPD_FAILED
        L"Ping: %lu ms / Pobieranie: %lu.%02lu Mb/s", // MT_M_SPD_RESULT
        L"Rozpoczynanie testu szybkości...", // MT_M_SPD_STARTING
        L"STEREO", // MT_STEREO
        L"MIK", // MT_MIC_TAG
        L"TEST MIK", // MT_MIC_TAG_TEST
        L"WYJ. L", // MT_VU_OUT_L
        L"WYJ. P", // MT_VU_OUT_R
        L"ODSŁUCH MIKROFONU", // MT_MIC_MONITOR
        L"GÓRA", // MT_DIR_UP
        L"DÓŁ", // MT_DIR_DOWN
        L"LEWO", // MT_DIR_LEFT
        L"PRAWO", // MT_DIR_RIGHT
        L"KRZYŻAK GÓRA", // MT_DPAD_UP
        L"KRZYŻAK DÓŁ", // MT_DPAD_DOWN
        L"KRZYŻAK LEWO", // MT_DPAD_LEFT
        L"KRZYŻAK PRAWO", // MT_DPAD_RIGHT
        L"KRZYŻAK", // MT_DPAD
        L"SPACJA", // MT_KEY_SPACE
        L"GUIDE", // MT_GUIDE_BTN
        L"DRĄŻEK", // MT_STICK
        L"DRĄŻEK L", // MT_STICK_L
        L"DRĄŻEK P", // MT_STICK_R
        L"PRZYCISKI", // MT_FACE_BUTTONS
        L"HOME / ZRZUT", // MT_HOME_CAPTURE
        L"PRZYCISKI C", // MT_C_BUTTONS
        L"SUWAK", // MT_AXIS_SLIDER
        L"POKRĘTŁO", // MT_AXIS_DIAL
        L"USTAWIENIE", // MT_KBM_PRESET
        L"Strzelanka", // MT_PRESET_SHOOTER
        L"Klasyczny", // MT_PRESET_CLASSIC
        L"Własny", // MT_PRESET_CUSTOM
        L"Xenia Default (bez profilu)", // MT_KBM_NO_PROFILE
        L"Y odwrócone", // MT_KBM_Y_INVERTED
        L"Y normalne", // MT_KBM_Y_NORMAL
        L"Domyślnie WSZYSTKIE pady są emulowane jako Xbox 360. A = wyklucz/włącz, X = usuń, Y = odśwież.", // MT_EXC_HINT
        L"WYJĄTKI (emulacja WYŁ.) / WIDZIANE TYTUŁY", // MT_EXC_HEADER
        L"Nie ma jeszcze tytułów. Uruchom raz aplikację z włączonym pluginem i naciśnij Y.", // MT_EXC_EMPTY
        L"WIDZIANY", // MT_EXC_SEEN
        L"tytuły: %u", // MT_EXC_COUNT
        L"SZYBKI PANEL GUIDE", // MT_GUIDE_PANEL
        L"BRAK ADAPTERA", // MT_BTS_NO_ADAPTER
        L"URUCHAMIANIE: adapter podłączony", // MT_BTS_ATTACHED
        L"BŁĄD: nie udało się przywrócić adaptera", // MT_BTS_RECOVERY_FAIL
        L"URUCHAMIANIE: ponowne ładowanie adaptera", // MT_BTS_RECOVERY
        L"URUCHAMIANIE: adapter nie odpowiada", // MT_BTS_INIT_FAIL
        L"BŁĄD FIRMWARE: %s", // MT_BTS_FW_FAILED
        L"BRAK FIRMWARE: %s", // MT_BTS_FW_MISSING
        L"FIRMWARE USZKODZONY: %s", // MT_BTS_FW_CORRUPT
        L"URUCHAMIANIE: wczytywanie firmware", // MT_BTS_FW_SENDING
        L"Adapter AICSemi w trybie pamięci masowej (odłącz i podłącz ponownie)", // MT_BTS_AIC_STORAGE
        L"nie udało się otworzyć %s", // MT_BTR_OPEN
        L"nie udało się wczytać %s", // MT_BTR_LOAD
        L"uszkodzony plik: %s", // MT_BTR_BAD_FILE
        L"nie ma go w %s (%s)", // MT_BTR_NOT_FOUND
        L"firmware już działa", // MT_BTR_ACTIVE
        L"brak odpowiedzi na %s", // MT_BTR_NO_REPLY
        L"brak znanego firmware dla tego układu (%s)", // MT_BTR_NO_MAP
        L"przywracanie nie powiodło się; przerwa 30 s", // MT_BTR_WAIT
        L"firmware jest wczytywany ponownie", // MT_BTR_RELOAD
        L"wykorzystano 3 z 3 prób; bez kolejnych resetów USB", // MT_BTR_EXHAUSTED
        L"tryb CD/pamięci; zmiana trybu jest wyłączona lub wyczerpana", // MT_BTR_STORAGE
        L"przekroczono czas wysyłania USB (%s)", // MT_BTE_TIMEOUT
        L"błąd wysyłania USB (%s)", // MT_BTE_SEND
        L"błąd USB adaptera (%s)", // MT_BTE_ADAPTER
        L"dźwięk zatrzymany po 20 błędach USB (%s)", // MT_BTE_STOPPED
        L"Konflikt sterownika HID: %s. Usuń go z %s i uruchom ponownie.", // MT_HID_CONFLICT
        L"XeUnshackle: UsbdSecPatch aktywny (zgodny).", // MT_HID_XEUNSHACKLE
        L"Brak konfliktów sterowników HID.", // MT_HID_NO_CONFLICT
        L"URUCHAMIANIE: firmware wczytany", // MT_BTS_FW_LOADED
        L"URUCHAMIANIE: firmware niepotrzebny", // MT_BTS_FW_NONE
        L"BŁĄD: adapter nie odpowiada (3/3)", // MT_BTS_NO_ANSWER
        L"BŁĄD: nie udało się uruchomić adaptera", // MT_BTS_HCI_FAIL
        L"nie udało się otworzyć adaptera", // MT_BTR_NO_OPEN
        L"brak szybkiego USB; spróbuj innego portu lub bez huba", // MT_BTR_SLOW_PORT
        L"firmware działa, ale Bluetooth się nie pojawił", // MT_BTR_NO_BT
        L"firmware nie wystartował", // MT_BTR_NO_START
        L"wykorzystano wszystkie próby; uruchom konsolę ponownie", // MT_BTR_USED_UP
        L"za mało pamięci", // MT_BTR_MEMORY
        L"ta wersja układu nie jest obsługiwana", // MT_BTR_CHIP
        L"zainstaluj firmware AnyLink i podłącz ponownie", // MT_BTR_COPY
        L"MOŻE KOLIDOWAĆ", // MT_INST_SLOT_WARN
        L"ANYLINK SIĘ DOSTOSUJE", // MT_INST_SLOT_YIELD
        L"ZGODNY", // MT_INST_SLOT_OK
        L"Używany jest pploader.ini z USB; ten na dysku twardym jest pomijany.", // MT_INST_USB_INI
        L"Bezpieczny start po błędach", // MT_SB_LABEL
        L"AUTOMATYCZNY", // MT_SB_AUTO
        L"ZAWSZE MINIMALNY", // MT_SB_ALWAYS
        L"Następny start normalny", // MT_SB_CLEAR
        L"Następny start będzie normalny. Uruchom konsolę ponownie.", // MT_SB_CLEARED
        L"Niedokończone starty z rzędu: %u", // MT_SB_NORMAL
        L"Start minimalny: poprzednie zatrzymały się na: %s", // MT_SB_FAILED
        L"Start minimalny, bo tak ustawiono.", // MT_SB_FORCED
        L"nie zapisano", // MT_SBP_UNKNOWN
        L"pliki ustawień", // MT_SBP_SETTINGS
        L"łatki jądra", // MT_SBP_KERNEL
        L"sieć", // MT_SBP_NETWORK
        L"słuchawki bezprzewodowe (AmpJack)", // MT_SBP_AMPJACK
        L"USB i Bluetooth", // MT_SBP_USB
        L"wirtualny pad", // MT_SBP_PADS
        L"panel Guide", // MT_SBP_GUIDE
        L"przechwytywanie dźwięku", // MT_SBP_AUDIO
        L"głos", // MT_SBP_VOICE
        L"pierwsze sekundy", // MT_SBP_FIRST_SECONDS
        L"Łatka USB XeUnshackle nie jest aktywna. Uruchom XeUnshackle ponownie.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE I MAPOWANIE", // MT_PADS_TITLE
        L"UŻYWANE MAPOWANIE", // MT_PADS_SOURCE
        L"WBUDOWANE", // MT_PADS_SRC_PARSER
        L"LISTA ZNANYCH PADÓW", // MT_PADS_SRC_BASE
        L"TWOJE", // MT_PADS_SRC_USER
        L"TWOJE, TA GRA", // MT_PADS_SRC_GAME
        L"PRZYWRÓĆ MAPOWANIE TEGO PADA", // MT_PADS_RESET
        L"MAPOWANIE PRZYWRÓCONE", // MT_PADS_RESET_DONE
        L"TRYB WII / GAMECUBE", // MT_PADS_MODE
        L"EMULATOR", // MT_PADS_EMULATOR
        L"POZYCJA WII REMOTE", // MT_PADS_ORIENT
        L"PIONOWO", // MT_PADS_VERTICAL
        L"POZIOMO", // MT_PADS_HORIZONTAL
        L"POTRZĄSANIE NACISKA", // MT_PADS_SHAKE
        L"SIŁA POTRZĄSANIA", // MT_PADS_SHAKE_LEVEL
        L"PRZECHYŁ RUSZA GAŁKĄ", // MT_PADS_TILT
        L"ODWRÓCONE", // MT_PADS_INVERTED
        L"POTRZĄSANIE W EMULATORACH", // MT_PADS_EMU_SHAKE
        L"UŻYJ LISTY ZNANYCH PADÓW", // MT_PADS_BASE
        L"POWIADOMIENIE O NOWYM PADZIE", // MT_PADS_NOTICE
        L"AUTO: tryb emulatora tylko w emulatorach znanych AnyLink. Inne pady bez zmian.", // MT_PADS_HINT_MODE
        L"Xbox 360 nie odczytuje ruchu: AnyLink zamienia go na przycisk lub gałkę.", // MT_PADS_HINT_MOTION
        L"AKTUALIZUJ WSZYSTKO", // MT_SET_ROW_ALL
        L"TYP KONSOLI", // MT_SET_ROW_HACK
        L"KANAŁ", // MT_SET_ROW_CHANNEL
        L"DASHBOARD", // MT_SET_ROW_DASH
        L"ZAINSTALUJ STARSZĄ WERSJĘ", // MT_SET_ROW_OLDER
        L"WRÓĆ DO POPRZEDNIEJ WERSJI", // MT_SET_ROW_BACK
        L"AUTOMATYCZNIE", // MT_SET_AUTO
        L"INNY", // MT_SET_OTHER
        L"STABILNY", // MT_SET_STABLE
        L"TESTOWY", // MT_SET_TEST
        L"POTWIERDŹ", // MT_SET_ACCEPT
        L"Naciśnij A ponownie, aby mimo to użyć.", // MT_SET_AGAIN
        L"Ta konsola wygląda na %s (%s), a wybrano %s. Przy złym typie AnyLink się nie załaduje. Potwierdź tylko, jeśli masz pewność.", // MT_SET_HACK_WARN
        L"Wykryto: %s (%s)", // MT_SET_FOUND
        L"Obrazy są kopiowane, gdy Aurora doda AnyLink 360 Manager do swojej listy.", // MT_SET_DASH_AURORA
        L"Ten dashboard nie ma opisanego folderu obrazów: nic do niego nie jest zapisywane.", // MT_SET_DASH_NONE
        L"ANYLINK 360 JEST NIEKOMPLETNY", // MT_SET_FIX_TITLE
        L"Brakuje plików lub są z innej wersji. Pobrać je teraz?", // MT_SET_FIX_BODY
        L"Z v%s do v%s (%s), około %s MB. Plugin, Manager, firmware i reszta zmieniają się razem, a obecna wersja zostaje w kopii.", // MT_M_SET_NEW
        L"To STARSZA wersja: z v%s do v%s (%s), około %s MB. Nowsze ustawienia mogą zostać pominięte. Obecna wersja zostaje w kopii. Zainstalować?", // MT_M_SET_DOWN_ASK
        L"Masz v%s, ale brakuje plików lub są z innej wersji. Uzupełnić teraz (około %s MB)?", // MT_M_SET_FIX
        L"Opublikowana wersja (v%s) jest starsza od Twojej. Nic się nie zmienia.", // MT_M_SET_OLDER
        L"v%s to wersja testowa. Aby ją zainstalować, wybierz kanał testowy.", // MT_M_SET_IS_TEST
        L"v%s nie można zainstalować bezpośrednio na Twojej wersji. Użyj instalatora na PC.", // MT_M_SET_TOO_OLD
        L"To wydanie nie ma listy plików (update_manifest.json), więc nie można go bezpiecznie zainstalować. Nic nie zmieniono.", // MT_M_SET_NO_LIST
        L"Brakuje plików v%s, ale ta wersja nie jest opublikowana. Użyj jej paczki lub instalatora na PC.", // MT_M_SET_NOT_PUBLISHED
        L"Dane wydania się nie zgadzają (%s). Nic nie zmieniono.", // MT_M_SET_BAD_LIST
        L"Podpis wydania jest nieprawidłowy. Nic nie zmieniono.", // MT_M_SET_BAD_SIG
        L"Plik jest uszkodzony lub niekompletny: %s. Nic nie zmieniono.", // MT_M_SET_SOURCE
        L"Nie można zapisać %s (dysk pełny lub odłączony?). Zainstalowana wersja jest nietknięta.", // MT_M_SET_WRITE
        L"Za mało wolnego miejsca na %s. Nic nie zmieniono.", // MT_M_SET_SPACE
        L"Instalacja się nie zakończyła, przywrócono poprzednią wersję (%s).", // MT_M_SET_UNDONE
        L"Nie udało się przywrócić wszystkiego (%s). Nie wyłączaj konsoli: otwórz Manager ponownie lub użyj instalatora na PC.", // MT_M_SET_BROKEN
        L"Wszystko jest w wersji v%s. Uruchom konsolę ponownie, aby ją wczytać.", // MT_M_SET_DONE
        L"Przywrócono v%s. Uruchom konsolę ponownie, aby ją wczytać.", // MT_M_SET_WENT_BACK
        L"Przywrócono v%s. Późniejsze zmiany w launch.ini lub pploader.ini zostały zachowane; co najwyżej zmienił się wiersz AnyLink. Uruchom konsolę ponownie.", // MT_M_SET_BACK_KEPT
        L"Przywrócono v%s. Zmienionego launch.ini lub pploader.ini nie dało się dostosować: leży obok jako .bak, a wrócił poprzedni. Uruchom konsolę ponownie.", // MT_M_SET_BACK_SAVED
        L"Brakuje dysku używanego przez tę instalację (na przykład USB). Podłącz go i spróbuj ponownie. Nic nie zmieniono.", // MT_M_SET_NO_DRIVE
        L"Nie ma pełnej kopii poprzedniej wersji.", // MT_M_SET_NO_BACK
        L"Wrócić do v%s? Ustawienia, mapowania i sparowane urządzenia zostają. Manager otworzy się ponownie i trzeba zrestartować konsolę.", // MT_M_SET_BACK_ASK
        L"Pobieranie i sprawdzanie: %s", // MT_M_SET_DOWNLOADING
        L"Instalowanie v%s. Nie wyłączaj konsoli.", // MT_M_SET_APPLYING
        L"Manager otworzy się ponownie, aby dokończyć.", // MT_M_SET_RELAUNCH
        L"Nie udało się dokończyć oczekującej instalacji, anulowano ją. Zainstalowana wersja jest nietknięta.", // MT_M_SET_JOB_FAIL
        L"Wybierz wersję w lewo/w prawo i naciśnij A.", // MT_M_SET_PICK
        L"Nie ma starszych opublikowanych wersji.", // MT_M_SET_NO_OLDER
        L"Plugin w tej paczce jest z innej wersji. Nic nie zmieniono. Skopiuj całą paczkę ponownie.", // MT_IERR_MIXED
        L"KREATOR MAPOWANIA", // MT_PADWIZ_TITLE
        L"TYP", // MT_PADWIZ_KIND
        L"PAD", // MT_PADWIZ_K_PAD
        L"GITARA", // MT_PADWIZ_K_GUITAR
        L"PERKUSJA", // MT_PADWIZ_K_DRUMS
        L"KIEROWNICA", // MT_PADWIZ_K_WHEEL
        L"ARCADE STICK", // MT_PADWIZ_K_STICK
        L"TEN MODEL", // MT_PADWIZ_S_MODEL
        L"TEN MODEL, TYLKO %s", // MT_PADWIZ_S_BUS
        L"TYLKO TEN PAD", // MT_PADWIZ_S_ONE
        L"GRA", // MT_PADWIZ_GAME
        L"NACIŚNIJ KAŻDY PRZYCISK", // MT_PADWIZ_START
        L"EKSPORT DLA RETROBAT", // MT_PADWIZ_EXPORT
        L"USUŃ TO MAPOWANIE", // MT_PADWIZ_DELETE
        L"[JESZCZE RAZ A]", // MT_PADWIZ_SURE
        L"Naciskaj przyciski pokazane na rysunku. Nic nie zostanie zapisane aż do końca.", // MT_PADWIZ_HINT
        L"Ten pad ma już dokładniejsze mapowanie. Usuń je, aby zapisać dla większej liczby padów.", // MT_PADWIZ_SCOPE_HINT
        L"Puść wszystko i nie ruszaj pada. Jeśli nic się nie dzieje, naciśnij i puść dowolny przycisk.", // MT_PADWIZ_REST
        L"NACIŚNIJ I PUŚĆ", // MT_PADWIZ_PRESS
        L"Przytrzymaj 1 s: pomiń", // MT_PADWIZ_HELP_SKIP
        L"Przytrzymaj dwa przyciski 1 s: wstecz", // MT_PADWIZ_HELP_BACK
        L"Przytrzymaj dwa przyciski 3 s: anuluj", // MT_PADWIZ_HELP_CANCEL
        L"Innym padem: X pomiń, Y wstecz, B anuluj", // MT_PADWIZ_HELP_OTHER
        L"Możesz nacisnąć dwa przyciski naraz.", // MT_PADWIZ_PAIR
        L"Już używa: %s", // MT_PADWIZ_USED
        L"SPRAWDŹ PADA", // MT_PADWIZ_REVIEW
        L"Przytrzymaj 1 s:  A zapisz   X wstecz   B anuluj", // MT_PADWIZ_REVIEW_KEYS
        L"Przytrzymaj dowolny przycisk 1 s: zapisz", // MT_PADWIZ_REVIEW_NO_A
        L"MAPOWANIE ZAPISANE", // MT_PADWIZ_SAVED
        L"NIE UDAŁO SIĘ ZAPISAĆ. Poprzednie mapowanie bez zmian.", // MT_PADWIZ_SAVE_FAIL
        L"ANULOWANO. Nic nie zapisano.", // MT_PADWIZ_CANCELLED
        L"PAD ODŁĄCZONY. Nic nie zapisano.", // MT_PADWIZ_LOST
        L"MAPOWANIE USUNIĘTE", // MT_PADWIZ_DELETED
        L"ZAPISANO: %s", // MT_PADWIZ_EXPORTED
        L"RetroBat zna już tego pada: plik nie jest potrzebny.", // MT_PADWIZ_EXP_KNOWN
        L"Najpierw zmapuj pada.", // MT_PADWIZ_EXP_NO_MAP
        L"ZAPISANE", // MT_PADWIZ_SAVED_BADGE
        L"SUROWE", // MT_PADTEST_RAW
        L"WYNIK", // MT_PADTEST_MAPPED
        L"Ten pad przesyła już dane w formacie Xbox: brak surowych danych.", // MT_PADTEST_NO_RAW
        L"LEWY DRĄŻEK", // MT_PAD_LS
        L"PRAWY DRĄŻEK", // MT_PAD_RS
        L"GÓRA", // MT_PAD_UP
        L"DÓŁ", // MT_PAD_DOWN
        L"LEWO", // MT_PAD_LEFT
        L"PRAWO", // MT_PAD_RIGHT
        L"WCIŚNIJ", // MT_PAD_CLICK
        L"ZIELONY PRÓG", // MT_PAD_FRET_G
        L"CZERWONY PRÓG", // MT_PAD_FRET_R
        L"ŻÓŁTY PRÓG", // MT_PAD_FRET_Y
        L"NIEBIESKI PRÓG", // MT_PAD_FRET_B
        L"POMARAŃCZOWY PRÓG", // MT_PAD_FRET_O
        L"KOSTKA W GÓRĘ", // MT_PAD_STRUM_UP
        L"KOSTKA W DÓŁ", // MT_PAD_STRUM_DOWN
        L"WAJCHA TREMOLO", // MT_PAD_WHAMMY
        L"PRZECHYL W GÓRĘ", // MT_PAD_TILT
        L"CZERWONY BĘBEN", // MT_PAD_DRUM_R
        L"ŻÓŁTY BĘBEN", // MT_PAD_DRUM_Y
        L"NIEBIESKI BĘBEN", // MT_PAD_DRUM_B
        L"ZIELONY BĘBEN", // MT_PAD_DRUM_G
        L"ŻÓŁTY TALERZ", // MT_PAD_CYM_Y
        L"NIEBIESKI TALERZ", // MT_PAD_CYM_B
        L"ZIELONY TALERZ", // MT_PAD_CYM_G
        L"PEDAŁ STOPY", // MT_PAD_KICK
        L"SKRĘĆ W LEWO", // MT_PAD_STEER_L
        L"SKRĘĆ W PRAWO", // MT_PAD_STEER_R
        L"GAZ", // MT_PAD_GAS
        L"HAMULEC", // MT_PAD_BRAKE
        L"SPRZĘGŁO", // MT_PAD_CLUTCH
        L"KLAWIATURA EKRANOWA", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"KONSOLA", // MT_OSK_SYSTEM
        L"SHIFT", // MT_OSK_SHIFT
        L"SPACJA", // MT_OSK_SPACE
        L"USUŃ", // MT_OSK_DELETE
        L"POKAŻ", // MT_OSK_SHOW
        L"UKRYJ", // MT_OSK_HIDE
        L"OK", // MT_OSK_OK
        L"ANULUJ", // MT_OSK_CANCEL
        L"KLAWIATURA KONSOLI", // MT_OSK_USE_CONSOLE
        L"A: PISZ   X: USUŃ   Y: SPACJA   LB/RB: STRONA", // MT_OSK_HELP1
        L"LT/RT: KURSOR   L3: SHIFT   R3: JĘZYK   START: OK   B: ANULUJ", // MT_OSK_HELP2
        L"PRZYTRZYMAJ A NA LITERZE: ZNAKI", // MT_OSK_HOLD
        L"NIC WIĘCEJ SIĘ NIE ZMIEŚCI", // MT_OSK_FULL
        L"TUTAJ TYLKO LITERY BEZ OGONKÓW, CYFRY I SYMBOLE", // MT_OSK_BASIC
        L"MINIMALNA LICZBA ZNAKÓW: %d", // MT_OSK_SHORT
        L"KONTROLER ODŁĄCZONY: KLAWIATURA ZAMKNIĘTA", // MT_OSK_LOST
        L"OTWARTO GUIDE: KLAWIATURA ZAMKNIĘTA", // MT_OSK_GUIDE
        L"BŁĄD KLAWIATURY: UŻYWAM KONSOLOWEJ", // MT_OSK_FAIL
        L"PROFILE GIER", // MT_PROF_TITLE
        L"UŻYWAJ PROFILI", // MT_PROF_ENABLE
        L"POWIADOMIENIE O ZMIANIE", // MT_PROF_NOTICE
        L"NOWY PROFIL", // MT_PROF_NEW
        L"WPISZ TITLE ID", // MT_PROF_TYPE_ID
        L"8 znaków title ID: 0-9 i A-F.", // MT_PROF_ID_HINT
        L"NAZWA", // MT_PROF_NAME
        L"Nazwa gry, aby rozpoznać ją na liście.", // MT_PROF_NAME_HINT
        L"KOPIUJ", // MT_PROF_COPY
        L"[Y PONOWNIE]", // MT_PROF_SURE_Y
        L"JUŻ MA", // MT_PROF_HAS
        L"USZKODZONY", // MT_PROF_BAD
        L"Plik uszkodzony: gra używa ustawień globalnych. Usuń go i utwórz ponownie.", // MT_PROF_DAMAGED
        L"PROFIL JEST PEŁNY. Nic nie zmieniono.", // MT_PROF_FULL
        L"Na razie nic nie zmienia.", // MT_PROF_NOTHING
        L"Pominięte wiersze: %u", // MT_PROF_IGNORED
        L"Profil zapisuje tylko to, co zmienia się w jednej grze. Reszta pozostaje jak w ustawieniach globalnych.", // MT_PROF_LIST_HINT
        L"Włącza się po uruchomieniu gry i wyłącza po wyjściu z niej.", // MT_PROF_PRIORITY
        L"Wybierz grę dla nowego profilu. Jeśli już go ma, zostanie otwarty.", // MT_PROF_PICK
        L"Wybierz grę, która dostanie kopię. Jeśli ma już profil, zostanie zastąpiony.", // MT_PROF_PICK_COPY
        L"Ostatnia gra jest na górze. Jeśli brakuje twojej, uruchom ją raz lub wpisz jej ID.", // MT_PROF_PICK_HINT
        L"DOTYCZY", // MT_PROF_SECTION
        L"WSZYSTKIE PADY", // MT_PROF_ALL_PADS
        L"GLOBALNE", // MT_PROF_GLOBAL
        L"PRZYCISK %s", // MT_PROF_BUTTON
        L"KRZYWA", // MT_PROF_CURVE
        L"LINIOWA", // MT_PROF_LINEAR
        L"ŁAGODNA", // MT_PROF_SOFT
        L"SZYBKA", // MT_PROF_FAST
        L"ODWRÓĆ %s", // MT_PROF_INVERT
        L"POCZĄTEK", // MT_PROF_TRIG_START
        L"PEŁNY PRZY", // MT_PROF_FULL_PRESS
        L"KRZYWA MYSZY", // MT_PROF_MOUSE_CURVE
        L"KLAWISZ: %s", // MT_PROF_KEY
        L"KLAWISZ 2: %s", // MT_PROF_KEY2
        L"PRZYCISK MYSZY: %s", // MT_PROF_MOUSE
        L"TEST", // MT_PROF_TEST
        L"TEST: naciskaj i patrz, co dostaje gra. Przytrzymaj B przez sekundę, aby zakończyć.", // MT_PROF_TEST_HINT
        L"Lewo i prawo zmieniają wartość. X przywraca globalną. Zapisuje się samo.", // MT_PROF_EDIT_HINT
        L"Klawiatura i mysz nie mają podglądu: sprawdź je w grze. Mapowanie musi być włączone w KLAWIATURA I MYSZ.", // MT_PROF_KBM_NOTE
        L"SPARUJ PAD BLUETOOTH", // MT_HUB_WIZ_BT
        L"POŁĄCZ Z WI-FI", // MT_HUB_WIZ_WIFI
        L"KROK %d Z %d: %s", // MT_WZ_STEP
        L"ADAPTER", // MT_WZ_S_ADAPTER
        L"RODZAJ PADA", // MT_WZ_S_TYPE
        L"TRYB PAROWANIA", // MT_WZ_S_HOWTO
        L"WYSZUKIWANIE", // MT_WZ_S_SEARCH
        L"WYBÓR I POŁĄCZENIE", // MT_WZ_S_PICK
        L"TEST", // MT_WZ_S_TEST
        L"GOTOWE", // MT_WZ_S_DONE
        L"GDY SIĘ NIE UDA", // MT_WZ_S_HELP
        L"SIEĆ", // MT_WZ_S_NETWORK
        L"POŁĄCZENIE", // MT_WZ_S_CONNECT
        L"DALEJ", // MT_WZ_CONTINUE
        L"PONÓW", // MT_WZ_RETRY
        L"ZAKOŃCZ", // MT_WZ_FINISH
        L"Wtyczka AnyLink nie działa. Otwórz Ustawienia i wybierz instalację lub naprawę.", // MT_WZ_NO_PLUGIN
        L"Nie znaleziono adaptera Bluetooth. Podłącz adapter USB do konsoli i poczekaj kilka sekund.", // MT_WZ_BT_NONE
        L"Brakuje pliku firmware adaptera: %s. Zainstaluj go w Ustawienia > Firmware lub skopiuj do Apps\\AnyLink 360\\firmware. Potem odłącz i podłącz adapter.", // MT_WZ_BT_FW
        L"Brak firmware AIC8800 lub jest uszkodzony (%s). Skopiuj folder firmware\\aic8800 z pakietu AnyLink do Apps\\AnyLink 360\\firmware i podłącz adapter ponownie.", // MT_WZ_BT_FW_AIC
        L"Firmware się nie załadował (%s). Podłącz adapter ponownie i sprawdź dziennik w Diagnostyce.", // MT_WZ_BT_FW_FAIL
        L"Adapter się uruchamia. Poczekaj kilka sekund. Jeśli nic się nie zmienia, podłącz go ponownie.", // MT_WZ_BT_LOADING
        L"Adapter jest zajęty dźwiękiem Bluetooth i nie może szukać. Naciśnij X, aby rozłączyć dźwięk. Pady zostaną połączone.", // MT_WZ_BT_AUDIO
        L"Adapter jest zajęty wyszukiwaniem. Poczekaj, aż skończy.", // MT_WZ_BT_BUSY
        L"Adapter jest gotowy.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"INNY PAD BLUETOOTH", // MT_WZ_T_OTHER
        L"TYLKO KABEL LUB ODBIORNIK", // MT_WZ_T_CABLE
        L"Odłącz kabel. Jeśli pad jest włączony, przytrzymaj PS, aż zgaśnie. Potem przytrzymaj SHARE i PS, aż pasek zacznie szybko migać.", // MT_WZ_HOW_DS4
        L"Odłącz kabel i wyłącz pada. Przytrzymaj CREATE (na lewo od panelu dotykowego) i PS, aż pasek zacznie migać.", // MT_WZ_HOW_DS5
        L"Odłącz kabel. Przytrzymaj mały przycisk SYNC na górnej krawędzi obok portu USB, aż diody na dole zaczną się przesuwać. Nie widać go na rysunku.", // MT_WZ_HOW_SWITCH
        L"Zdejmij Joy-Con z konsoli. Przytrzymaj mały przycisk SYNC na szynie, aż diody zaczną się przesuwać. Paruj po jednym. Nie widać go na rysunku.", // MT_WZ_HOW_JOYCON
        L"Naciśnij czerwony przycisk SYNC: w Wii Remote jest pod klapką baterii, w Wii U Pro z tyłu. Użyj SYNC, nie 1 + 2: AnyLink paruje przez SYNC. Diody migają, gdy pad jest widoczny.", // MT_WZ_HOW_WII
        L"Działają tylko modele z Bluetooth. Włącz przyciskiem Xbox i przytrzymaj przycisk parowania na górze, aż przycisk Xbox zacznie szybko migać. Połączy się sam.", // MT_WZ_HOW_XBOX
        L"Najpierw podłącz go kablem USB do konsoli i poczekaj: AnyLink zapisze w nim adres adaptera. Potem odłącz kabel i naciśnij PS. Połączy się sam.", // MT_WZ_HOW_DS3
        L"Tryb zależy od modelu: sprawdź instrukcję. Często: włącz, trzymając START + B (Android) lub START + Y (Switch), potem 3 sekundy trzymaj przycisk parowania.", // MT_WZ_HOW_8BITDO
        L"Zgodnie z instrukcją pada włącz tryb parowania (widoczności) i przejdź dalej.", // MT_WZ_HOW_OTHER
        L"Tych się tu nie paruje: pady Xbox 360 (łączność konsoli lub kabel); Xbox One bez Bluetooth (kabel USB lub Xbox Wireless Adapter); pady 2,4 GHz (własny odbiornik USB); GameCube (adapter USB).", // MT_WZ_HOW_CABLE
        L"Trwa wyszukiwanie. Zostaw pada w trybie parowania.", // MT_WZ_BT_SEARCHING
        L"Czekam, aż pad się połączy. Potem naciśnij na nim dowolny przycisk.", // MT_WZ_BT_WAITING
        L"Łączenie z %s. Trzymaj pada blisko.", // MT_WZ_BT_CONNECTING
        L"Naciśnij wszystkie przyciski i porusz gałkami. Przytrzymaj B 1 sekundę, aby zakończyć.", // MT_WZ_BT_TEST
        L"Wybierz swojego pada i naciśnij A.", // MT_WZ_BT_PICK
        L"SPAROWANY", // MT_WZ_BT_PAIRED
        L"Wybierz parowanie do usunięcia. Nic nie zniknie bez potwierdzenia.", // MT_WZ_BT_PICK_OLD
        L"Brak zapisanych parowań.", // MT_WZ_BT_NO_SAVED
        L"Usunąć parowanie %s? Trzeba będzie sparować ponownie.", // MT_WZ_BT_CONFIRM
        L"TAK, USUŃ", // MT_WZ_BT_DELETE
        L"Pad sparowany i zapisany. Następnym razem po prostu go włącz.", // MT_WZ_BT_SAVED
        L"Pad jest połączony. Jeśli po włączeniu nie połączy się ponownie, powtórz kreatora.", // MT_WZ_BT_LINKED
        L"KOLEJNY PAD", // MT_WZ_BT_AGAIN
        L"Nie znaleziono pada.", // MT_WZ_BT_FAIL_NONE
        L"Pad się nie połączył.", // MT_WZ_BT_FAIL_CONNECT
        L"Pad rozłączył się podczas testu.", // MT_WZ_BT_FAIL_LOST
        L"- Zbliż go do adaptera, a inne pady odsuń lub wyłącz.", // MT_WZ_BT_TIP_NEAR
        L"- Zresetuj pada (patrz instrukcja) i włącz parowanie jeszcze raz.", // MT_WZ_BT_TIP_RESET
        L"- Jeśli był już sparowany, usuń stare parowanie przyciskiem Y.", // MT_WZ_BT_TIP_OLD
        L"STARE PAROWANIA", // MT_WZ_BT_OLD
        L"Wi-Fi jest wyłączone. Po włączeniu AnyLink używa zgodnego adaptera Wi-Fi USB jako sieci konsoli. Działa po restarcie; można je wyłączyć na ekranie Wi-Fi.", // MT_WZ_W_OFF
        L"WŁĄCZ WI-FI", // MT_WZ_W_ENABLE
        L"Wi-Fi jest włączone. Uruchom konsolę ponownie i otwórz kreatora.", // MT_WZ_W_RESTART
        L"Brak zgodnego adaptera Wi-Fi USB. AnyLink nie obsługuje wbudowanego Wi-Fi konsoli: ustawia się je w ustawieniach Xbox 360.", // MT_WZ_W_NO_ADAPTER
        L"Żaden sterownik nie zadziałał. Podłącz adapter ponownie lub zrestartuj konsolę. Sterownik można też wybrać na ekranie Wi-Fi (Y).", // MT_WZ_W_NO_DRIVER
        L"Brak firmware adaptera lub jest uszkodzony. Zainstaluj go w Ustawienia > Firmware i podłącz adapter ponownie.", // MT_WZ_W_FW
        L"Adapter nie odpowiada. Podłącz go ponownie.", // MT_WZ_W_ERROR
        L"Konsoli brakuje pamięci. AnyLink spróbuje sam; zamknięcie gry pomaga.", // MT_WZ_W_MEMORY
        L"Adapter się uruchamia. Poczekaj kilka sekund.", // MT_WZ_W_STARTING
        L"Adapter %04X:%04X gotowy, sterownik %s, firmware załadowany.", // MT_WZ_W_READY
        L"Gdy podłączony jest kabel sieciowy, konsola używa kabla. Wi-Fi działa, gdy kabla nie ma.", // MT_WZ_W_PREFER_CABLE
        L"Wi-Fi ma pierwszeństwo przed kablem (net_prefer=wifi w config.ini).", // MT_WZ_W_PREFER_WIFI
        L"EKRAN WI-FI", // MT_WZ_W_SCREEN
        L"Wybierz swoją sieć i naciśnij A.", // MT_WZ_W_PICK
        L"Sieć: %s", // MT_WZ_W_JOINING
        L"Połączono z siecią. Sprawdzam adres (DHCP), nazwy (DNS) i Internet.", // MT_WZ_W_TESTING
        L"Połączono, Internet działa. Sieć zapisana.", // MT_WZ_W_OK
        L"Połączono z siecią, ale konsola używa kabla, więc Internetu przez Wi-Fi nie sprawdzono. Odłącz kabel i naciśnij X.", // MT_WZ_W_CABLE
        L"Jest adres, ale serwer nazw (DNS) nie odpowiada. Sprawdź Internet na routerze i ustawienie DNS konsoli.", // MT_WZ_W_DNS
        L"DNS odpowiada, ale serwer testowy nie. Internet może działać: serwer może być wyłączony lub zablokowany w Twojej sieci.", // MT_WZ_W_NOREPLY
        L"Sieć odpowiedziała inną stroną. Być może wymaga logowania w przeglądarce, czego konsola nie potrafi.", // MT_WZ_W_PORTAL
        L"Hasło wygląda na błędne. Naciśnij A, aby wpisać je ponownie.", // MT_WZ_W_KEY
        L"Sygnał jest za słaby albo sieć przestała odpowiadać. Przysuń adapter lub router.", // MT_WZ_W_SIGNAL
        L"Router odrzucił połączenie (kod %u). Sprawdź filtry i limit urządzeń.", // MT_WZ_W_REJECTED
        L"Połączono z siecią, ale router nie przydzielił adresu (DHCP). Zrestartuj router lub sprawdź limit urządzeń.", // MT_WZ_W_DHCP
        L"Adapter przestał działać lub został odłączony.", // MT_WZ_W_LOST
        L"Połączenie nie zakończyło się na czas. Spróbuj bliżej routera.", // MT_WZ_W_TIMEOUT
        L"ZACHOWAJ SIEĆ", // MT_WZ_W_KEEP
        L"ODRZUĆ", // MT_WZ_W_DISCARD
        L"KOPIA I PRZYWRACANIE", // MT_BK_TITLE
        L"Zapisz ustawienia AnyLink do pliku i przywróć je później na tej lub innej konsoli.", // MT_BK_INTRO
        L"UTWÓRZ KOPIĘ", // MT_BK_NEW
        L"PRZYWRÓĆ Z KOPII", // MT_BK_RESTORE
        L"Przywracanie czeka na ponowne uruchomienie konsoli. Zmiany zrobione wcześniej mogą przepaść.", // MT_BK_PENDING
        L"USUŃ OCZEKUJĄCE PRZYWRACANIE", // MT_BK_DROP
        L"Zapisz na", // MT_BK_WHERE
        L"Hasła i parowania", // MT_BK_SECRETS
        L"Hasła Wi-Fi i parowania kontrolerów NIE są zapisywane. Nazwy sieci i kontrolerów są.", // MT_BK_NO_SECRETS
        L"Hasła i parowania są szyfrowane wybraną przez ciebie frazą. Jeśli ją zapomnisz, nikt ich nie odzyska.", // MT_BK_WITH_SECRETS
        L"UTWÓRZ", // MT_BK_CREATE
        L"FRAZA KOPII", // MT_BK_PHRASE
        L"WPISZ FRAZĘ PONOWNIE", // MT_BK_PHRASE_AGAIN
        L"Co najmniej 8 znaków. Kilka niepowiązanych słów jest lepsze niż krótkie hasło.", // MT_BK_PHRASE_HINT
        L"Fraza musi mieć co najmniej 8 znaków.", // MT_BK_PHRASE_SHORT
        L"Frazy są różne. Nic nie zapisano.", // MT_BK_PHRASE_DIFF
        L"Trwa praca. Nie odłączaj nośnika.", // MT_BK_WORKING
        L"Kopię zapisano w:", // MT_BK_DONE
        L"Nie zawiera haseł ani parowań.", // MT_BK_DONE_PLAIN
        L"Hasła i parowania są zaszyfrowane. Zachowaj frazę: AnyLink jej nie przechowuje.", // MT_BK_DONE_SEALED
        L"Wiersze nierozpoznane przez AnyLink i pominięte, bo mogą być prywatne: %u", // MT_BK_OMITTED
        L"Nierozpoznane wiersze, zapisane w miarę możliwości tylko w zaszyfrowanej części: %u", // MT_BK_OMITTED_SEALED
        L"Brak kopii. AnyLink szuka ich w %s na każdym nośniku.", // MT_BK_EMPTY
        L"Wybierz kopię. Oznaczone (auto) powstały przed przywracaniem.", // MT_BK_PICK
        L"auto", // MT_BK_AUTO
        L"Nie zawiera haseł ani parowań. Obecne zostaną.", // MT_BK_HAS_PLAIN
        L"Zawiera zaszyfrowane hasła i parowania. Bez frazy można przywrócić resztę.", // MT_BK_HAS_SEALED
        L"Sparowane urządzenia: %s", // MT_BK_PADS
        L"Ustawienia", // MT_BK_I_SETTINGS
        L"Sieci Wi-Fi", // MT_BK_I_WIFI
        L"Profile gier", // MT_BK_I_PROFILES
        L"Mapowania kontrolerów", // MT_BK_I_MAPPINGS
        L"Parowania Bluetooth", // MT_BK_I_PAIRING
        L"WPISZ FRAZĘ", // MT_BK_ENTER_PHRASE
        L"PRZYWRÓĆ WŁĄCZONE", // MT_BK_APPLY
        L"Włącz co najmniej jedną część.", // MT_BK_NONE_MARKED
        L"Utworzona przez nowszą wersję AnyLink. Część ustawień może tu nie działać.", // MT_BK_W_NEWER
        L"Zawiera rzeczy nieznane tej wersji. Nieznane ustawienia zostają bez zmian, nieznane pliki są pomijane.", // MT_BK_W_UNKNOWN
        L"Typ konsoli lub dashboard jest inny. Zostają dane tej konsoli.", // MT_BK_W_CONSOLE
        L"Parowania pochodzą z innego adaptera Bluetooth. Trzeba ponownie sparować te kontrolery.", // MT_BK_W_ADAPTER
        L"Sieci, które ponownie poproszą o hasło: %u", // MT_BK_W_NO_KEY
        L"Nie wszystko się mieści. Obecne dane zostają, część kopii zostanie pominięta.", // MT_BK_W_FULL
        L"Najpierw obecne ustawienia są kopiowane do innego pliku na nośniku AnyLink. Przywracanie działa po ponownym uruchomieniu: do tego czasu nic się nie zmienia, a nowe zmiany mogą przepaść.", // MT_BK_CONFIRM
        L"Ta kopia nie zawiera haseł ani parowań. Przywracanie ich nie usuwa.", // MT_BK_CONFIRM_PLAIN
        L"W tej kopii hasła i parowania są zaszyfrowane tą samą frazą.", // MT_BK_CONFIRM_SEALED
        L"PRZYWRÓĆ", // MT_BK_PREPARE
        L"Gotowe. Uruchom konsolę ponownie, aby zastosować. Jeśli coś będzie nie tak, przywróć kopię oznaczoną (auto).", // MT_BK_READY
        L"PÓŹNIEJ", // MT_BK_LATER
        L"USUŃ", // MT_BK_REMOVE
        L"Anulowano. Nic nie zmieniono.", // MT_BK_E_CANCEL
        L"Wszystko jest już takie samo. Nie ma czego przywracać.", // MT_BK_E_NOTHING
        L"Nie udało się odczytać obecnych ustawień AnyLink. Nic nie zmieniono.", // MT_BK_E_READ
        L"Nośnika nie ma albo nie pozwala na zapis. Sprawdź go i spróbuj ponownie.", // MT_BK_E_DRIVE
        L"Za mało wolnego miejsca na nośniku. Nic nie zmieniono.", // MT_BK_E_SPACE
        L"Nie udało się zapisać. Nośnik może być pełny, zabezpieczony lub odłączony. Ustawienia się nie zmieniły.", // MT_BK_E_WRITE
        L"Konsola nie podała liczb losowych, więc nic nie zaszyfrowano ani nie zapisano.", // MT_BK_E_RANDOM
        L"To za dużo jak na kopię.", // MT_BK_E_BIG
        L"Fraza jest błędna albo zaszyfrowana część została zmieniona. Nic z niej nie przywrócono.", // MT_BK_E_PHRASE
        L"Ta kopia jest uszkodzona. Nic nie zmieniono.", // MT_BK_E_DAMAGED
        L"Ta kopia wymaga nowszej wersji AnyLink. Zaktualizuj i spróbuj ponownie.", // MT_BK_E_NEWER
        L"Ten plik nie jest kopią AnyLink.", // MT_BK_E_OTHER
        L"AnyLink jest instalowany lub aktualizowany. Najpierw to dokończ i spróbuj ponownie.", // MT_BK_E_BUSY
        L"Internet z telefonu przez USB", // MT_TETHER
        L"Używa danych lub Wi-Fi telefonu z Androidem. Włącz tethering USB w telefonie po uruchomieniu konsoli. Eksperymentalne.", // MT_TETHER_HINT
        L"Uruchom konsolę ponownie. Nie działa w trybie bezpiecznym ani w trybie Cloud.", // MT_TETHER_RESTART
        L"Brak telefonu. Podłącz go i włącz tethering USB.", // MT_TETHER_NONE
        L"Znaleziono telefon, uruchamianie...", // MT_TETHER_STARTING
        L"Połączono przez telefon.", // MT_TETHER_CONNECTED
        L"Telefon odpowiada, ale zgłasza brak połączenia.", // MT_TETHER_NO_DATA
        L"Wi-Fi jest w użyciu i ma pierwszeństwo.", // MT_TETHER_WAIT_WIFI
        L"Telefon nie ruszył. Wyłącz i włącz tethering USB.", // MT_TETHER_ERROR
        L"Za mało pamięci. Ponowna próba nastąpi sama.", // MT_TETHER_LOW_MEMORY
        L"Niedostępne na tej konsoli lub w tym uruchomieniu.", // MT_TETHER_UNAVAILABLE
        L"NOWE URZĄDZENIE, SPOZA TABEL", // MT_NEWDEV
        L"To uruchomienie: zwykłe.", // MT_CG_NOW_NORMAL
        L"To uruchomienie: tryb Cloud", // MT_CG_NOW_CLOUD
        L"Tryb Cloud", // MT_CG_MODE
        L"JEDEN RAZ", // MT_CG_ONCE
        L"ZAWSZE", // MT_CG_ALWAYS
        L"Działa cały AnyLink, ale gry GodStix i NexusPlay mogą się nie uruchomić lub zawiesić konsolę.", // MT_CG_H_OFF
        L"Następne uruchomienie służy do gry w chmurze. Kolejne znów będzie zwykłe.", // MT_CG_H_ONCE
        L"Każde uruchomienie służy do gry w chmurze, dopóki tego tu nie zmienisz.", // MT_CG_H_ALWAYS
        L"W trybie Cloud nie ma dźwięku gry w słuchawkach Bluetooth ani USB, AmpJack, Wi-Fi USB ani panelu Guide, a pady inne niż Xbox nie działają w grze.", // MT_CG_LOSES
        L"Zmiany działają od następnego uruchomienia. Po grze w chmurze nie wracaj do dashboardu, tylko całkowicie wyłącz konsolę. Wyjście z gry może skończyć się czerwonym pierścieniem.", // MT_CG_AFTER
        L"Test: uruchom też", // MT_CG_TEST
        L"NIC", // MT_CG_T_NONE
        L"ŁATKI USB", // MT_CG_T_KERNEL
        L"PADY", // MT_CG_T_PADS
        L"PANEL GUIDE", // MT_CG_T_GUIDE
        L"Do gry zostaw NIC. Służy do sprawdzenia, która część AnyLink przeszkadza: tryb Cloud startuje z tą jedną częścią. Jeśli gra się nie uruchomi lub konsola się zawiesi, wyłącz ją i zapisz, która to była.", // MT_CG_TEST_HELP
        L"ŁĄCZENIE", // MT_BT_ST_CONNECTING
        L"ROZŁĄCZANIE", // MT_BT_ST_CLOSING
        L"BŁĄD", // MT_BT_ST_FAILED
        L"Naciśnij przycisk na padzie", // MT_BT_PRESS_PAD
        L"FORMAT EKRANU", // MT_CFG_SCREEN_SHAPE
        L"WIELKOŚĆ TEKSTU", // MT_CFG_TEXT_SIZE
        L"NORMALNA", // MT_TEXT_NORMAL
        L"DUŻA", // MT_TEXT_LARGE
        L"Obraz jest poprawny? Bez potwierdzenia poprzednie ustawienie wróci za %u s.", // MT_SCREEN_ASK
        L"ZACHOWAJ", // MT_SCREEN_KEEP
        L"PRZYWRÓCONO POPRZEDNIE USTAWIENIE EKRANU", // MT_SCREEN_REVERTED
        L"RESTART URZĄDZEŃ", // MT_DV_TITLE
        L"WSZYSTKIE", // MT_DV_ALL
        L"AUDIO USB", // MT_DV_AUDIO
        L"PADY USB", // MT_DV_PADS
        L"CZEKAJ", // MT_DV_WAIT
        L"BRAK", // MT_DV_ABSENT
        L"GOTOWE", // MT_DV_READY
        L"WSPÓLNE", // MT_DV_SHARED
        L"BRAK ODPOWIEDZI", // MT_DV_NO_ANSWER
        L"Uruchamia ponownie urządzenia USB obsługiwane przez AnyLink 360, bez odłączania. Pamięci USB, huby oraz pady Xbox 360 i Xbox One nigdy nie są ruszane.", // MT_DV_HELP
        L"Urządzenie nie wróciło. Konsola nie może odciąć zasilania portu USB: wyłącz ją, odłącz urządzenie na 10 sekund, podłącz je i włącz konsolę.", // MT_DV_POWER
        L"Uruchomić ponownie teraz? Dźwięk, sieć lub pady mogą zniknąć nawet na pół minuty. Wrócą same.", // MT_DV_ASK
        L"Pad, którego używasz, zależy od tego urządzenia i się rozłączy. Jeśli nie wróci, naciśnij jego przycisk.", // MT_DV_ASK_PAD
        L"NIE", // MT_DV_NO
        L"TAK", // MT_DV_YES
        L"Trwa restart. Możesz wyjść z tego ekranu, zakończy się sam.", // MT_DV_RUNNING
        L"Niedostępne w trybie Cloud i podczas gry w chmurze.", // MT_DV_CLOUD
        L"Aktualizacja jest pobierana lub kopiowana. Spróbuj, gdy się skończy.", // MT_DV_UPDATE
        L"Konsola jeszcze się uruchamia. Spróbuj za kilka sekund.", // MT_DV_BOOT
        L"WSPÓLNE: część tego urządzenia nie należy do AnyLink 360, na przykład pamięć USB. Nie zostało ruszone.", // MT_DV_SHARED_HELP
        L"Zamykanie urządzeń. Konsola uruchamia się ponownie.", // MT_DV_CLOSING
        L"DŹWIĘKI MANAGERA", // MT_CFG_SOUNDS
        L"GŁOŚNOŚĆ DŹWIĘKÓW", // MT_CFG_SOUND_VOLUME
        L"PLUGINY KONSOLI", // MT_PL_TITLE
        L"WCZYTANY", // MT_PL_LOADED
        L"WYŁĄCZONY", // MT_PL_OFF
        L"BRAK PLIKU", // MT_PL_MISSING
        L"%s czyta ten plik przy starcie.", // MT_PL_READS
        L"Nieużywany: najpierw czytany jest %s.", // MT_PL_SHADOW
        L"Na dysku, USB i kartach pamięci nie ma launch.ini ani pploader.ini. Jeśli masz go na USB, podłącz nośnik i otwórz ten ekran ponownie.", // MT_PL_NONE
        L"A wyłącza wybrany plugin albo włącza go ponownie. Plik nie jest usuwany.", // MT_PL_HELP
        L"Wyłączyć ten plugin? Zostanie na liście i można go włączyć ponownie, a kopia ini trafi do .anylink.bak. Zadziała po restarcie.", // MT_PL_ASK_OFF
        L"Włączyć ten plugin ponownie? Wróci do swojego slotu albo do pierwszego wolnego. Zadziała po restarcie.", // MT_PL_ASK_ON
        L"To jest AnyLink. Po restarcie jego pady, Bluetooth i sieć przestaną działać: miej pod ręką pad Xbox 360. Aby go włączyć, otwórz ten Manager i wróć na ten ekran.", // MT_PL_ASK_SELF
        L"TAK, WYŁĄCZ", // MT_PL_YES_OFF
        L"TAK, WŁĄCZ", // MT_PL_YES_ON
        L"Zapisano. Zadziała po restarcie konsoli.", // MT_PL_DONE
        L"Z ABadAvatar lub XeUnshackle uruchom exploit ponownie po restarcie.", // MT_PL_RERUN
        L"Ten launch.ini jest w pamięci flash konsoli i AnyLink tam nie zapisuje. Zmień go w DashLaunch.", // MT_PL_FLASH
        L"Plik zmienił się od odczytu. Nic nie zmieniono; sprawdź listę i ponów.", // MT_PL_E_CHANGED
        L"Wszystkie 5 slotów jest zajętych. Najpierw wyłącz inny plugin.", // MT_PL_E_FULL
        L"Tego ini nie da się bezpiecznie odczytać ani zmienić: uszkodzony, w UTF-16 lub większy niż 16 KB. Nic nie zmieniono.", // MT_PL_E_READ
        L"Nie udało się zapisać zmiany. Sprawdź wolne miejsce i ochronę przed zapisem.", // MT_PL_E_WRITE
        L"Data konsoli jest błędna (np. 2005). Naciśnij Y w teście prędkości, aby zsynchronizować zegar.", // MT_M_TLS_CLOCK_BAD
        L"SYNCHR. ZEGAR", // MT_CLOCK_SYNC_BTN
        L"SYNCHR. ZEGARA...", // MT_CLOCK_SYNCING
        L"ZEGAR ZSYNCHRONIZOWANY", // MT_CLOCK_SYNC_OK
        L"BŁĄD SYNCHR. ZEGARA", // MT_CLOCK_SYNC_FAIL
        L"DASHBOARD PRZY WYJŚCIU", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- DE
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"BLUETOOTH-AUDIO", // MT_HUB_AUDIO_BT
        L"USB-AUDIO", // MT_HUB_AUDIO_USB
        L"STEUERUNG & GERÄTE", // MT_HUB_CONTROLS
        L"DIAGNOSE", // MT_HUB_DIAG
        L"EINSTELLUNGEN", // MT_HUB_CONFIG
        L"SPRACHE", // MT_LANGUAGE
        L"USB-HID-ERFASSUNG", // MT_CTRL_CAPTURE
        L"AKKU", // MT_CTRL_BATTERY
        L"VIRTUELLES XINPUT-PAD", // MT_CTRL_VIRTUAL
        L"GENERISCHES HID (EXP.)", // MT_CTRL_GENERIC
        L"TASTATUR / MAUS", // MT_CTRL_KBM
        L"CONTROLLER-TEST / VIBRATION", // MT_CTRL_TEST
        L"TASTEN NEU BELEGEN", // MT_CTRL_REMAP
        L"AN", // MT_ON
        L"AUS", // MT_OFF
        L"AUTO", // MT_DEFAULT
        L"KEINS", // MT_NONE
        L"AKTIVIERT", // MT_ENABLED
        L"DEAKTIVIERT", // MT_DISABLED
        L"NICHT GEMELDET", // MT_NO_REPORT
        L"KABEL", // MT_WIRED
        L"STEUERUNG NEU BELEGEN", // MT_REMAP_TITLE
        L"Taste zum Zuweisen drücken...", // MT_REMAP_WAIT
        L"Zugewiesen", // MT_REMAP_DONE
        L"Keine Taste erkannt (Zeitüberschreitung)", // MT_REMAP_TIMEOUT
        L"AUF AUTO ZURÜCKSETZEN", // MT_REMAP_RESET
        L"AUSWÄHLEN", // MT_PROMPT_SELECT
        L"ZURÜCK", // MT_PROMPT_BACK
        L"ÄNDERN", // MT_PROMPT_CHANGE
        L"BT VERGESSEN", // MT_PROMPT_FORGET
        L"ERFASSEN", // MT_PROMPT_CAPTURE
        L"ZURÜCKSETZEN", // MT_PROMPT_RESET
        L"EINSTELLUNGEN GESPEICHERT", // MT_TOAST_SAVED
        L"GERÄT ERNEUT VERBINDEN", // MT_TOAST_REPLUG
        L"NEUBELEGUNG ZURÜCKGESETZT", // MT_TOAST_RESET
        L"HID-ERFASSUNG AUS. In Zeile 1 aktivieren und neu verbinden.", // MT_CAPTURE_OFF
        L"KEIN HID-CONTROLLER VERBUNDEN (USB / BT)", // MT_NO_HID
        L"BLUETOOTH A2DP / HFP & AUDIOSTEUERUNG", // MT_HUB_SUBTITLE
        L"BEENDEN", // MT_EXIT
        L"[A DRÜCKEN]", // MT_PRESS_A
        L"BEREIT", // MT_READY
        L"INIT", // MT_INIT
        L"WARTET", // MT_WAITING
        L"AKTIV", // MT_ACTIVE
        L"FREI", // MT_FREE
        L"VERBUNDEN", // MT_CONNECTED
        L"NICHT VERFÜGBAR", // MT_UNAVAILABLE
        L"PLUGIN AKTIV: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"WARNUNG: PLUGIN AnyLink360.xex NICHT GEFUNDEN", // MT_PLUGIN_NOT_FOUND
        L"PLUGIN AUF DISK - KONSOLE NEU STARTEN", // MT_PLUGIN_ON_DISK
        L"AnyLink360.xex IN DASHLAUNCH LADEN (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"(A) DRÜCKEN ZUM WIEDERHOLEN ODER (B) ZURÜCK", // MT_PLUGIN_RETRY_HINT
        L"BT-GERÄTE SCANNEN", // MT_BT_SCAN
        L"BT-SCAN STOPPEN", // MT_BT_STOP_SCAN
        L"[SCANNE...]", // MT_BT_SCANNING
        L"GERÄT TRENNEN", // MT_BT_DISCONNECT
        L"GESPEICHERTE VERGESSEN", // MT_BT_FORGET
        L"VERBINDEN", // MT_PROMPT_CONNECT
        L"TRENNEN", // MT_PROMPT_DISCONNECT
        L"L/R-AUDIOAUSGANG & HFP-MIKROFONEINGANG", // MT_AUDIO_HDR
        L"BLUETOOTH-LAUTSTÄRKE", // MT_AUDIO_VOL
        L"AUDIO STUMM", // MT_AUDIO_MUTE
        L"A2DP- / HFP-MODUS", // MT_AUDIO_PROFILE
        L"440-HZ-TON", // MT_AUDIO_TONE
        L"CONFIG.INI SPEICHERN", // MT_AUDIO_SAVE
        L"USB-GERÄT", // MT_USB_DEVICE
        L"USB-KANÄLE", // MT_USB_CHANNELS
        L"USB-LAUTSTÄRKE", // MT_USB_VOL
        L"USB STUMM", // MT_USB_MUTE
        L"AUSGABEROUTE", // MT_USB_OUTPUT
        L"KANÄLE TESTEN", // MT_USB_TEST
        L"PROTOKOLL AKTUALISIEREN", // MT_DIAG_REFRESH
        L"LETZTE ZEILEN VON AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"KONFIGURATION SPEICHERN", // MT_CFG_SAVE
        L"LETZTES BT ERNEUT VERBINDEN", // MT_CFG_RECONNECT
        L"GESPEICHERTE BT VERGESSEN", // MT_CFG_FORGET
        L"IPC PRÜFEN", // MT_CFG_IPC
        L"DESIGN / FARBE", // MT_THEME
        L"ZUM DASHBOARD", // MT_CFG_EXIT
        L"GRÜN", // MT_THEME_GREEN
        L"BLAU", // MT_THEME_BLUE
        L"ROT", // MT_THEME_RED
        L"ORANGE", // MT_THEME_ORANGE
        L"LILA", // MT_THEME_PURPLE
        L"GAMEPAD-TEST & VIBRATION", // MT_TESTER_TITLE
        L"X HALTEN: VIBRIEREN | Y: MIN/MAX LÖSCHEN | B: ZURÜCK", // MT_TESTER_HOLD_HINT
        L"VIBRATION FÜR SPIELER (0,7 S)", // MT_TESTER_VIB_TOAST
        L"KEIN CONTROLLER AN DIESEM PORT", // MT_TESTER_NO_PAD
        L"A = ERFASSEN | LINKS/RECHTS = ÄNDERN | X = RESET", // MT_REMAP_HINT
        L"BT-CONTROLLER TRENNEN", // MT_CTRL_DISCONNECT_PADS
        L"TASTENBELEGUNG ZURÜCKSETZEN", // MT_CTRL_RESET_REMAP
        L"WERKSRESET (ALLES + BT)", // MT_CFG_FACTORY_RESET
        L"TRENNE BT-CONTROLLER...", // MT_TOAST_PADS_DISCONNECTED
        L"A ERNEUT DRÜCKEN ZUM BESTÄTIGEN", // MT_TOAST_FACTORY_CONFIRM
        L"WERKSRESET FERTIG - ALLE BT VERGESSEN", // MT_TOAST_FACTORY_DONE
        L"PADS TRENNEN", // MT_PROMPT_DISC_PADS
        L"Gerät vergessen und gelöscht", // MT_TOAST_FORGOTTEN
        L"Gerät konnte nicht vergessen werden", // MT_TOAST_FORGET_FAIL
        L"Gespeichertes Gerät vergessen (saubere Konfig)", // MT_TOAST_FORGOTTEN_CONFIG
        L"Fehler beim Vergessen des Geräts", // MT_TOAST_FORGET_CONFIG_FAIL
        L"Trenne BT-Gerät...", // MT_TOAST_DISCONNECTING
        L"Stoppe BT-Scan...", // MT_TOAST_STOP_SCAN
        L"Suche nach Geräten...", // MT_TOAST_SCANNING
        L"BT-Adapter nicht bereit", // MT_TOAST_ADAPTER_NOT_READY
        L"Trenne aktive Verbindung...", // MT_TOAST_DISCONNECTING_LINK
        L"Starte ACL/AVDTP-Verbindung...", // MT_TOAST_CONNECTING_LINK
        L"Verbindung konnte nicht gestartet werden", // MT_TOAST_CONNECT_FAIL
        L"Audio stummgeschaltet", // MT_TOAST_AUDIO_MUTED
        L"Audio wieder aktiviert", // MT_TOAST_AUDIO_UNMUTED
        L"CHAT-MODUS: HFP + MIKRO (8 KHZ SCO)", // MT_TOAST_PROFILE_CHAT
        L"SPIEL-MODUS: A2DP STEREO (48 KHZ)", // MT_TOAST_PROFILE_GAME
        L"440-HZ-TON AN", // MT_TOAST_TONE_ON
        L"440-HZ-TON AUS", // MT_TOAST_TONE_OFF
        L"Audio und Profil in config.ini gespeichert", // MT_TOAST_AUDIO_SAVED
        L"USB-AUDIO: UAC1-DAC/Headset anschließen", // MT_TOAST_USB_DAC_HINT
        L"USB-Audio stummgeschaltet", // MT_TOAST_USB_MUTED
        L"USB-Audio wieder aktiviert", // MT_TOAST_USB_UNMUTED
        L"Teste USB-Kanäle (je 600 ms)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI GESPEICHERT (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"HID-ERFASSUNG AN: CONTROLLER NEU VERBINDEN", // MT_TOAST_HID_ON
        L"HID-ERFASSUNG AUS", // MT_TOAST_HID_OFF
        L"VIRTUELLES XINPUT-PAD AN", // MT_TOAST_PAD_ON
        L"VIRTUELLES XINPUT-PAD AUS", // MT_TOAST_PAD_OFF
        L"GENERISCHES HID AN: CONTROLLER NEU VERBINDEN", // MT_TOAST_GENERIC_ON
        L"GENERISCHES HID AUS", // MT_TOAST_GENERIC_OFF
        L"TASTATUR/MAUS-HID AN: NEU VERBINDEN (EXP.)", // MT_TOAST_KBM_ON
        L"TASTATUR/MAUS-HID AUS", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG AKTUALISIERT", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI GESPEICHERT", // MT_TOAST_CONFIG_SAVED
        L"VERBINDE LETZTES GERÄT ERNEUT...", // MT_TOAST_RECONNECTING
        L"KEIN VORHERIGES GERÄT IN CONFIG.INI", // MT_TOAST_NO_PREV
        L"IPC v3.1 AKTIV (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"PLUGIN NICHT ERKANNT", // MT_TOAST_PLUGIN_MISSING
        L"VERBUNDEN (INITIALISIERE...) %04X:%04X", // MT_DEV_INIT_FORMAT
        L"NICHT ERKANNT - UAC1-DAC/HEADSET ANSCHLIESSEN", // MT_DEV_NOT_DETECTED
        L"KEINE FEHLER", // MT_NO_ERRORS
        L"[KEIN CONTROLLER]", // MT_PAD_NONE
        L"CONTROLLER", // MT_TAG_PAD
        L"TASTATUR", // MT_TAG_KEYBOARD
        L"MAUS", // MT_TAG_MOUSE
        L"[Audio] ", // MT_TAG_AUDIO
        L"VERBINDE ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL VERBUNDEN", // MT_STATE_ACL_CONNECTED
        L"A2DP-AUDIO AKTIV", // MT_STATUS_A2DP_ACTIVE
        L"VERBINDUNGSFEHLER", // MT_STATUS_LINK_ERROR
        L"AUTO USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"NUR BT", // MT_ROUTE_BT_ONLY
        L"NUR USB", // MT_ROUTE_USB_ONLY
        L"USB-AUDIO AUS (usb_audio_enabled=0 in config.ini)", // MT_USB_AUDIO_DISABLED
        L"AnyLink360.log NICHT GEFUNDEN in Apps\\AnyLink 360", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u GERÄTE", // MT_DEVICES_FORMAT
        L"GEFÜHRTE NEUBELEGUNG (ASSISTENT)", // MT_REMAP_WIZARD
        L"A / B TAUSCHEN", // MT_REMAP_SWAP_AB
        L"ASSISTENT GESTARTET", // MT_WIZ_START
        L"SCHRITT ÜBERSPRUNGEN", // MT_WIZ_SKIP
        L"NEUBELEGUNG ABGESCHLOSSEN", // MT_WIZ_DONE
        L"X = JETZT ÜBERSPRINGEN", // MT_WIZ_SKIP_NOW
        L"NOCH %u S", // MT_WIZ_SECONDS
        L"LINKER STICK: NACH RECHTS", // MT_AXIS_LX
        L"LINKER STICK: NACH OBEN", // MT_AXIS_LY
        L"RECHTER STICK: NACH RECHTS", // MT_AXIS_RX
        L"RECHTER STICK: NACH OBEN", // MT_AXIS_RY
        L"A / B GETAUSCHT", // MT_TOAST_SWAP_AB_ON
        L"A / B WIEDERHERGESTELLT", // MT_TOAST_SWAP_AB_OFF
        L"NEUBELEGUNG ABGEBROCHEN", // MT_WIZ_CANCELLED
        L"WARTET", // MT_STATE_IDLE
        L"ÖFFNE L2CAP...", // MT_STATE_OPENING_L2CAP
        L"VERHANDLE AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"HFP/SCO-SPRACHE AKTIV", // MT_STATE_HFP_ACTIVE
        L"UNBEKANNT", // MT_STATE_UNKNOWN
        L"ADAPTER: %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"LAUTSTÄRKE/STUMM/MODUS", // MT_CFG_SAVE_HINT
        L"[STARTE]", // MT_STATE_STARTING
        L"NEUTRAL", // MT_STATE_NEUTRAL
        L"KOMPOSIT", // MT_TAG_COMPOSITE
        L"ERWEITERTER MODUS", // MT_ADVANCED_MODE
        L"ERWEITERTER MODUS AN", // MT_ADVANCED_ON
        L"ERWEITERTER MODUS AUS", // MT_ADVANCED_OFF
        L"CONTROLLER ANSCHLIESSEN (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"TASTATUR & MAUS", // MT_KBM_TITLE
        L"TASTATUR / MAUS AKTIVIEREN", // MT_KBM_ENABLE
        L"MAUS-EMPFINDLICHKEIT", // MT_KBM_SENS
        L"MAUS-TOTZONE", // MT_KBM_DEAD
        L"MAUS-Y INVERTIEREN", // MT_KBM_INVERT
        L"TASTATUR NEU BELEGEN", // MT_KBM_REMAP_KEYS
        L"MAUS NEU BELEGEN", // MT_KBM_REMAP_MOUSE
        L"TASTATUR / MAUS ZURÜCKSETZEN", // MT_KBM_RESET
        L"TASTE DRÜCKEN...", // MT_KBM_PRESS_KEY
        L"MAUSTASTE DRÜCKEN...", // MT_KBM_PRESS_MOUSE
        L"TASTATUR/MAUS-MAPPER AN (GGF. NEU VERBINDEN)", // MT_KBM_MAP_ON
        L"TASTATUR/MAUS-MAPPER AUS", // MT_KBM_MAP_OFF
        L"ANALOG-STICK-TEST", // MT_ANALOG_TITLE
        L"LINKER STICK", // MT_ANALOG_LEFT
        L"RECHTER STICK", // MT_ANALOG_RIGHT
        L"STICKS UND TRIGGER BEWEGEN", // MT_ANALOG_HINT
        L"TOTZONE", // MT_ANALOG_DZ
        L"INNEN", // MT_ANALOG_INSIDE
        L"AUSSEN", // MT_ANALOG_OUTSIDE
        L"DEM PUNKT FOLGEN (KREISTEST)", // MT_ANALOG_FOLLOW
        L"CONTROLLER-LAYOUT-GALERIE", // MT_LAYOUTS_TITLE
        L"LINKS/RECHTS ODER A: DESIGN ÄNDERN", // MT_LAYOUTS_HINT
        L"ZIEL ÜBERSPRUNGEN (AUS)", // MT_REMAP_TARGET_OFF
        L"ZIEL ZURÜCKGESETZT (AUTO)", // MT_REMAP_TARGET_AUTO
        L"AUSNAHME ENTFERNT", // MT_EXC_REMOVED
        L"TITEL AUSGESCHLOSSEN (EMULATION AUS)", // MT_EXC_ADDED
        L"LISTE AKTUALISIERT", // MT_LIST_UPDATED
        L"START+BACK 2S HALTEN: ABBRECHEN | 8S: ÜBERSPRINGEN", // MT_WIZ_HOLD_CANCEL
        L"DS4/PS5 USB-AUDIO", // MT_DS4_AUDIO
        L"LINKER STICK -> STEUERKREUZ (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"LINKER STICK -> STEUERKREUZ AN", // MT_TOAST_LS_DPAD_ON
        L"LINKER STICK -> STEUERKREUZ AUS", // MT_TOAST_LS_DPAD_OFF
        L"EINRICHTUNG / VOLL-INSTALLER", // MT_INST_MENU_ITEM
        L"ANYLINK 360 INSTALLER v6.1", // MT_INST_TITLE
        L"1/5  SPRACHE WÄHLEN", // MT_INST_STEP_LANG
        L"2/5  KONSOLENTYP / HACK", // MT_INST_STEP_HACK
        L"3/5  QUELLE UND OPTIONEN", // MT_INST_STEP_OPTS
        L"4/5  DASHLAUNCH-SLOTS", // MT_INST_STEP_SLOTS
        L"5/5  INSTALLIERE ANYLINK 360", // MT_INST_STEP_RUN
        L"Wähle deine Sprache für die Einrichtung.", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini auf Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini auf Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Experimentell)", // MT_INST_HACK_PP
        L"INSTALLATIONSQUELLE", // MT_INST_SRC
        L"GITHUB (ONLINE)", // MT_INST_SRC_ONLINE
        L"LOKALE DATEIEN (OFFLINE)", // MT_INST_SRC_LOCAL
        L"ZIELLAUFWERK", // MT_INST_DRIVE
        L"USB ETHERNET AKTIVIEREN (1G/100M)", // MT_INST_USB_ETH
        L"PLUGIN-SLOT", // MT_INST_SLOT_LABEL
        L"AUTO (ERSTER FREIER)", // MT_INST_SLOT_AUTO
        L"MARKIERTE PLUGINS ENTFERNEN", // MT_INST_RM_CONFLICTS
        L"INSTALLATION JETZT STARTEN", // MT_INST_START_BTN
        L"WEITER", // MT_INST_NEXT
        L"ZUM MANAGER", // MT_INST_SKIP
        L"KONSOLE NEUSTARTEN", // MT_INST_REBOOT
        L"WIEDERHOLEN", // MT_INST_RETRY
        L"MANAGER ÖFFNEN", // MT_INST_OPEN_MGR
        L"ERKANNT", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3: AnyLink360.xex und launch.ini werden auf Hdd1: installiert.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle: AnyLink360.xex auf Hdd1:, launch.ini auf Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader: AnyLink360.xex und pploader.ini in Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Alte AnyLink-Version erkannt -> wird durch die neueste Version ersetzt.", // MT_INST_OLD_FOUND
        L"Plugins mit Konflikt gefunden: nach oben gehen und die zu entfernenden markieren.", // MT_INST_CONFLICTS_FOUND
        L"UPDATE AUF GITHUB VERFÜGBAR", // MT_INST_UPD_TITLE
        L"Eine neuere Version von AnyLink 360 ist verfügbar. Jetzt installieren?", // MT_INST_UPD_BODY
        L"UPDATE JETZT INSTALLIEREN", // MT_INST_UPD_NOW
        L"VORERST ÜBERSPRINGEN", // MT_INST_UPD_SKIP
        L"FREI", // MT_INST_SLOT_FREE
        L"KONFLIKT", // MT_INST_SLOT_CONFLICT
        L"CLOUD-GAMING-MODUS (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"NEUSTART ERFORDERLICH", // MT_CLOUD_MODE_RESTART
        L"Cloud-Gaming-Modus AN: AmpJack und Bluetooth-Audio können in diesem Modus nicht verwendet werden. Konsole neu starten, um anzuwenden.", // MT_CLOUD_MODE_ON
        L"Cloud-Gaming-Modus AUS: AmpJack und Bluetooth-Audio können wieder verwendet werden. Konsole neu starten, um anzuwenden.", // MT_CLOUD_MODE_OFF
        L"MAUS-X INVERTIEREN", // MT_KBM_INVERT_X
        L"MAUS AUF RECHTEN STICK", // MT_KBM_MOUSE_TO_STICK
        L"CLOUD-EXIT-KORREKTUREN (EXPERIMENTELL)", // MT_CLOUD_EXIT_FIX_LABEL
        L"DIREKTZIELEN (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"AnyLink360.xex IN Hdd:\\pploader.ini EINTRAGEN (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER HAT AnyLink360.xex NICHT GELADEN - SIEHE manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"TITEL-ID", // MT_MH_TITLE_ID
        L"KAMERA", // MT_MH_CAMERA
        L"KAMERA GEFUNDEN", // MT_MH_CAMERA_MATCHED
        L"KEINE KAMERA", // MT_MH_NO_CAMERA
        L"TASTATUR/MAUS-EINGABE", // MT_MH_KBM_INPUT
        L"KAMERAZEILEN", // MT_MH_CAMERA_LINES
        L"LETZTE NUTZUNG", // MT_MH_LAST_USE
        L"AKTUALISIEREN", // MT_MH_REFRESH
        L"STATUS AKTUALISIERT", // MT_MH_REFRESHED
        L"GERÄTEBERICHT", // MT_DEVREP_TITLE
        L"ERSTELLEN", // MT_DEVREP_GENERATE
        L"KEINE GERÄTE GESEHEN", // MT_DEVREP_EMPTY
        L"WÄHREND DER AUFNAHME TASTEN AM GERÄT DRÜCKEN", // MT_DEVREP_HINT
        L"AUFNAHME", // MT_DEVREP_CAPTURING
        L"BERICHT WIRD GESCHRIEBEN", // MT_DEVREP_WRITING
        L"GESPEICHERT", // MT_DEVREP_SAVED
        L"BERICHT FEHLGESCHLAGEN", // MT_DEVREP_ERROR
        L"NICHT BENUTZT", // MT_DEVREP_UNUSED
        L"FIRMWARE FEHLT", // MT_BT_FW_MISSING
        L"AIC8800-FIRMWARE FEHLT. AUS DEM ANYLINK-PAKET INSTALLIEREN", // MT_BT_FW_AIC_MISSING
        L"AIC8800-FIRMWARE BESCHÄDIGT. AnyLink\\firmware\\aic8800 LÖSCHEN UND NEU INSTALLIEREN", // MT_BT_FW_AIC_CORRUPT
        L"AIC8800-FIRMWARE KONNTE NICHT GELADEN WERDEN. ADAPTER ABZIEHEN UND WIEDER EINSTECKEN", // MT_BT_FW_AIC_FAILED
        L"WLAN: ADAPTER WIRD GESTARTET", // MT_WIFI_STARTING
        L"WLAN: AIC8800-FIRMWARE FEHLT. AUS DEM ANYLINK-PAKET INSTALLIEREN", // MT_WIFI_FW_MISSING
        L"WLAN: AIC8800-FIRMWARE BESCHÄDIGT. AnyLink\\firmware\\aic8800 LÖSCHEN UND NEU INSTALLIEREN", // MT_WIFI_FW_CORRUPT
        L"WLAN: ADAPTERFEHLER. ABZIEHEN UND WIEDER EINSTECKEN", // MT_WIFI_ERROR
        L"WLAN: NETZWERKE WERDEN GESUCHT", // MT_WIFI_SEARCHING
        L"WLAN: KEIN NETZWERK GESPEICHERT. EINES IM WLAN-MENÜ WÄHLEN", // MT_WIFI_NO_NETWORK
        L"WLAN: VERBINDUNG WIRD HERGESTELLT", // MT_WIFI_CONNECTING
        L"WLAN: FALSCHES PASSWORT. NETZWERK IM WLAN-MENÜ ÖFFNEN UND ÄNDERN", // MT_WIFI_WRONG_KEY
        L"WLAN: GESPEICHERTES NETZWERK NICHT IN REICHWEITE", // MT_WIFI_NOT_FOUND
        L"WLAN: SICHERHEIT DES NETZWERKS PASST NICHT ZU DEN GESPEICHERTEN DATEN ODER WIRD NICHT UNTERSTÜTZT", // MT_WIFI_SECURITY
        L"WLAN: VERBINDUNG VERLOREN, NEUER VERSUCH", // MT_WIFI_RETRYING
        L"WLAN: VERBUNDEN", // MT_WIFI_CONNECTED
        L"WLAN: ADAPTERDATEIEN FEHLEN ODER SIND BESCHÄDIGT. ANYLINK NEU INSTALLIEREN ODER ORDNER firmware ERNEUT KOPIEREN", // MT_WIFI_FW_REPAIR
        L"WLAN: AUS", // MT_WIFI_OFF
        L"WLAN: NETZWERK WÄHLEN. KEINES DER GESPEICHERTEN VERBINDET SICH VON SELBST", // MT_WIFI_PICK_NETWORK
        L"WLAN: KEIN TREIBER FUNKTIONIERT MIT DIESEM ADAPTER. ANDEREN USB-ANSCHLUSS VERSUCHEN UND KONSOLE NEU STARTEN", // MT_WIFI_NO_DRIVER
        L"WLAN: ZU WENIG SPEICHER, NEUER VERSUCH AUTOMATISCH", // MT_WIFI_LOW_MEMORY
        L"WLAN", // MT_WIFI_TITLE
        L"ADAPTER", // MT_WIFI_ADAPTER
        L"LAND", // MT_WIFI_COUNTRY
        L"GESPEICHERTE NETZWERKE", // MT_WIFI_SAVED_NETS
        L"NETZWERKE SUCHEN", // MT_WIFI_SCAN
        L"SUCHE LÄUFT...", // MT_WIFI_SCANNING
        L"VERSTECKTES NETZWERK", // MT_WIFI_HIDDEN
        L"OFFEN", // MT_WIFI_OPEN
        L"FIRMENNETZ", // MT_WIFI_BUSINESS
        L"AUTOMATISCH VERBINDEN", // MT_WIFI_AUTOJOIN
        L"SICHERHEIT", // MT_WIFI_SECURITY_ROW
        L"PASSWORT ÄNDERN", // MT_WIFI_CHANGE_PASS
        L"NETZWERK ENTFERNEN", // MT_WIFI_FORGET
        L"MANUELL", // MT_WIFI_MANUAL
        L"SIGNAL", // MT_WIFI_SIGNAL
        L"WLAN: KEIN ADAPTER. KOMPATIBLEN USB-WLAN-ADAPTER EINSTECKEN", // MT_WIFI_NO_ADAPTER
        L"KONSOLE NEU STARTEN, UM DAS WLAN EINZUSCHALTEN", // MT_WIFI_RESTART_ON
        L"KEINE NETZWERKE GEFUNDEN. ADAPTER NÄHER AN DEN ROUTER BRINGEN UND ERNEUT SUCHEN", // MT_WIFI_EMPTY
        L"NOCH KEINE NETZWERKE GESPEICHERT. ZURÜCKGEHEN UND EINES AUS DER LISTE WÄHLEN", // MT_WIFI_EMPTY_SAVED
        L"DAS AKTIVE PLUGIN IST ÄLTER ALS DIESER MANAGER UND HAT KEIN WLAN-MENÜ. IN DEN EINSTELLUNGEN AKTUALISIEREN UND KONSOLE NEU STARTEN", // MT_WIFI_OLD_PLUGIN
        L"DAS LAND BESTIMMT DIE ERLAUBTEN KANÄLE UND DIE SENDELEISTUNG. AUTO IST DIE SICHERE WAHL", // MT_WIFI_COUNTRY_HINT
        L"LAND GESPEICHERT. KONSOLE NEU STARTEN, UM ES ZU ÜBERNEHMEN", // MT_WIFI_COUNTRY_SAVED
        L"DIE SUCHE UNTERBRICHT DIE VERBINDUNG FÜR EINIGE SEKUNDEN", // MT_WIFI_SCAN_HINT
        L"NETZWERK GESPEICHERT. VERBINDUNG WIRD HERGESTELLT...", // MT_WIFI_JOINING
        L"NETZWERK ENTFERNT", // MT_WIFI_FORGOTTEN
        L"DAS GESPEICHERTE PASSWORT WIRD GELÖSCHT. ZUM BESTÄTIGEN NOCH EINMAL A DRÜCKEN", // MT_WIFI_FORGET_ASK
        L"PASSWORT UNGÜLTIG: 8 BIS 63 BUCHSTABEN, ZIFFERN ODER ZEICHEN, OHNE UMLAUTE", // MT_WIFI_BAD_PASS
        L"DIESER NAME IST UNGÜLTIG: HÖCHSTENS 32 ZEICHEN", // MT_WIFI_BAD_SSID
        L"DIE KONSOLENTASTATUR LIESS SICH NICHT ÖFFNEN. ERNEUT VERSUCHEN", // MT_WIFI_KB_FAIL
        L"KEIN PLATZ FÜR WEITERE NETZWERKE. ZUERST EINES ENTFERNEN", // MT_WIFI_FULL
        L"NICHT MÖGLICH. IN EINIGEN SEKUNDEN ERNEUT VERSUCHEN", // MT_WIFI_FAILED
        L"wifi.ini KONNTE NICHT GESPEICHERT WERDEN. FREIEN SPEICHERPLATZ PRÜFEN", // MT_WIFI_FILE_ERROR
        L"DIESER ADAPTER HAT NUR EINEN TREIBER, ES GIBT KEINE AUSWAHL", // MT_WIFI_ONE_DRIVER
        L"DIESER TREIBER IST SCHON GESCHEITERT. KONSOLE NEU STARTEN, UM ES ERNEUT ZU VERSUCHEN", // MT_WIFI_DRIVER_TRIED
        L"DIESES NETZWERK NUTZT ALTE SICHERHEIT (WEP, WPA ODER TKIP). ROUTER AUF WPA2 ODER WPA3 STELLEN", // MT_WIFI_B_OLD
        L"DIESES NETZWERK VERLANGT WPA3, DAS DIESER ADAPTER NICHT KANN. WPA2 IM ROUTER ERLAUBEN", // MT_WIFI_B_WPA3
        L"DIESER ROUTER NUTZT EIN FRÜHES WPA3 (OHNE H2E). AKTUALISIEREN ODER WPA2 ERLAUBEN", // MT_WIFI_B_H2E
        L"DIESE ART NETZWERK WIRD NICHT UNTERSTÜTZT. ES GEHEN OFFENE, WPA2- UND WPA3-HEIMNETZE", // MT_WIFI_B_OTHER
        L"WLAN-Passwort", // MT_WIFI_KB_PASS
        L"8 bis 63 Zeichen", // MT_WIFI_KB_PASS_HINT
        L"8 bis 63 Zeichen, oder leer, wenn es kein Passwort gibt", // MT_WIFI_KB_PASS_OPEN
        L"Netzwerkname", // MT_WIFI_KB_SSID
        L"Genau wie im Router, mit gleicher Groß- und Kleinschreibung", // MT_WIFI_KB_SSID_HINT
        L"DIREKTZIEL-EMPFINDLICHKEIT", // MT_MH_SENS
        L"DIREKTZIEL: X INVERTIEREN", // MT_MH_INVERT_X
        L"DIREKTZIEL: Y INVERTIEREN", // MT_MH_INVERT_Y
        L"STATUS", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"ABGELEHNTE SCHREIBZUGRIFFE", // MT_MH_REJECTED
        L"LETZTES SPIEL", // MT_MH_LAST_GAME
        L"LETZTES SPIEL: YAW / PITCH", // MT_MH_LAST_ANGLES
        L"ZEILEN DER DATEI", // MT_MH_FILE
        L"IMPORT VON Usb0:\\", // MT_MH_IMPORT_USB
        L"IMPORT VON Hdd1:\\", // MT_MH_IMPORT_HDD
        L"NEU %u  UNGÜLTIG %u  DOPPELT %u  KEIN PLATZ %u", // MT_MH_IMPORTED
        L"DATEI NICHT GEFUNDEN", // MT_MH_NO_FILE
        L"KEINE KAMERAZEILEN", // MT_MH_NO_LINES
        L"SPEICHERN FEHLGESCHLAGEN", // MT_MH_SAVE_FAIL
        L"KAMERA AKTIV", // MT_MHR_OK
        L"KEIN TITEL", // MT_MHR_NO_TITLE
        L"KEINE ZEILE FÜR DIESEN TITEL", // MT_MHR_NO_LINE
        L"ANDERE VERSION ODER STAMP", // MT_MHR_OTHER_BUILD
        L"PROGRAMM NICHT LESBAR", // MT_MHR_IDENTITY
        L"UNGÜLTIGE ZEILE", // MT_MHR_BAD_LINE
        L"ADRESSE ABGELEHNT", // MT_MHR_ADDRESS
        L"INSTABILER ZEIGER", // MT_MHR_POINTER
        L"WERT UNPLAUSIBEL", // MT_MHR_VALUE
        L"SCHREIBEN GESPERRT", // MT_MHR_WRITE
        L"KBM INAKTIV", // MT_MHR_KBM_OFF
        L"CLOUD-MODUS", // MT_MHR_CLOUD
        L"ABGESICHERTER MODUS", // MT_MHR_SAFE
        L"LENKRÄDER / GITARREN / PEDALE", // MT_PERIPH_TITLE
        L"GERÄT", // MT_PERIPH_DEVICE
        L"GERÄTETYP", // MT_PERIPH_TYPE
        L"GAMEPAD", // MT_PERIPH_GAMEPAD
        L"GITARRE", // MT_PERIPH_GUITAR
        L"SCHLAGZEUG", // MT_PERIPH_DRUMS
        L"LENKRAD", // MT_PERIPH_WHEEL
        L"PEDALE", // MT_PERIPH_PEDALS
        L"SPEICHERN FÜR", // MT_PERIPH_SCOPE
        L"ALLE SPIELE", // MT_PERIPH_ALL_GAMES
        L"LENKUNG", // MT_PERIPH_STEER
        L"GASPEDAL", // MT_PERIPH_ACCEL
        L"BREMSE", // MT_PERIPH_BRAKE
        L"KUPPLUNG", // MT_PERIPH_CLUTCH
        L"KUPPLUNGSAUSGANG", // MT_PERIPH_CLUTCH_OUT
        L"TOTZONE", // MT_PERIPH_DEADZONE
        L"LENKEMPFINDLICHKEIT", // MT_PERIPH_SENS
        L"TASTE HOCHSCHALTEN (RB)", // MT_PERIPH_GEAR_UP
        L"TASTE RUNTERSCHALTEN (LB)", // MT_PERIPH_GEAR_DOWN
        L"SPEICHERN", // MT_PERIPH_SAVE
        L"PROFIL LÖSCHEN", // MT_PERIPH_DELETE
        L"KEIN USB / BT CONTROLLER VERBUNDEN", // MT_PERIPH_NO_DEVICE
        L"LENKRAD ZENTRIEREN ODER PEDAL LOSLASSEN, DANN A DRÜCKEN", // MT_PERIPH_REST
        L"NACH BEIDEN SEITEN BIS ZUM ANSCHLAG, DANN A DRÜCKEN", // MT_PERIPH_MOVE_STEER
        L"PEDAL GANZ DURCHTRETEN, DANN A DRÜCKEN", // MT_PERIPH_MOVE_PEDAL
        L"ZU WENIG BEWEGUNG", // MT_PERIPH_NO_MOVE
        L"PROFIL GELÖSCHT", // MT_PERIPH_DELETED
        L"NICHT GESPEICHERT", // MT_PERIPH_UNSAVED
        L"Erkannt", // MT_WLS_DETECTED
        L"Firmware fehlt", // MT_WLS_FW_MISSING
        L"FW-Fehler", // MT_WLS_FW_ERROR
        L"Bereit", // MT_READY_WORD
        L"Nicht verbunden", // MT_NOT_CONNECTED
        L"Nicht verfügbar (Kernel != 17559)", // MT_ENET_UNSUPPORTED
        L"Hook-Konflikt", // MT_ENET_HOOK
        L"Warte auf Adapter", // MT_ENET_WAITING
        L"Initialisierung", // MT_ENET_INIT
        L"Keine Verbindung (kein Kabel)", // MT_ENET_LINKDOWN
        L"Verbunden", // MT_ENET_CONNECTED
        L"Deaktiviert", // MT_ENET_DISABLED
        L"GESCHWINDIGKEITSTEST", // MT_SPEEDTEST
        L"Plugin inaktiv; lokale Dateien geprüft.", // MT_FW_LOCAL_ONLY
        L"Plugin hat die Firmware erkannt.", // MT_FW_PLUGIN_OK
        L"Plugin findet dort keine Firmware.", // MT_FW_PLUGIN_NO
        L"Bitte auf das Ende des Vorgangs warten.", // MT_WAIT_OPERATION
        L"DS4/DualSense-USB-Audio AN (Controller neu einstecken).", // MT_DS4_ON
        L"DS4/DualSense-USB-Audio AUS (Standard).", // MT_DS4_OFF
        L"Konsole neu starten, um USB-Ethernet zu aktivieren", // MT_RESTART_USBETH
        L"ABBRECHEN", // MT_CANCEL
        L"PLUGIN PRÜFEN", // MT_VERIFY_PLUGIN
        L"PAKET INSTALLIEREN", // MT_INSTALL_PACK
        L"WIEDERHOLEN", // MT_RETRY
        L"STARTEN", // MT_START
        L"INTERNET-TEST", // MT_SPD_HEADER
        L"Server", // MT_SPD_SERVER
        L"PING (TCP)", // MT_SPD_PING
        L"DOWNLOAD (HTTPS)", // MT_SPD_DOWNLOAD
        L"PING WIRD GEMESSEN...", // MT_SPD_MEAS_PING
        L"DOWNLOAD WIRD GEMESSEN...", // MT_SPD_MEAS_DL
        L"FERTIG", // MT_SPD_COMPLETED
        L"ABGEBROCHEN", // MT_SPD_CANCELLED
        L"FEHLER", // MT_ERROR_WORD
        L"Messungen", // MT_SPD_SAMPLES
        L"Letzter", // MT_SPD_LAST
        L"Geladen", // MT_SPD_DOWNLOADED
        L"Fortschritt", // MT_PROGRESS
        L"Mittel", // MT_SPD_AVERAGE
        L"A drücken, um den Test zu starten.", // MT_SPD_PRESS_A
        L"NEUSTART", // MT_RESTART_WORD
        L"NEUSTART LÄUFT", // MT_RESTARTING
        L"EMULATION PRO SPIEL", // MT_EXC_TITLE
        L"AKTUALISIEREN", // MT_UPDATE_TITLE
        L"AUSNAHME EIN/AUS", // MT_EXC_TOGGLE
        L"ENTFERNEN", // MT_REMOVE
        L"NEU LADEN", // MT_REFRESH
        L"PRÜFEN", // MT_CHECK
        L"VIBRATION", // MT_VIBRATION
        L"IMPULS-TRIGGER", // MT_IMPULSE
        L"UPDATE (GITHUB)", // MT_CFG_UPDATE
        L"FIRMWARE (GITHUB)", // MT_CFG_FIRMWARE
        L"BESTÄTIGEN [A]", // MT_CONFIRM_A
        L"[ALLES + BT]", // MT_ALL_BT
        L"GITARRENMODUS: AN", // MT_GUITAR_ON
        L"GITARRENMODUS: AUS", // MT_GUITAR_OFF
        L"PROFIL GESPEICHERT", // MT_PROFILE_SAVED
        L"PROFIL GELADEN", // MT_PROFILE_LOADED
        L"PROFIL GELÖSCHT", // MT_PROFILE_DELETED
        L"KEIN PROFIL", // MT_NO_PROFILE
        L"MIKROFON-MONITOR AN", // MT_MIC_MONITOR_ON
        L"MIKROFON-MONITOR AUS", // MT_MIC_MONITOR_OFF
        L"GUIDE-PANEL AN", // MT_GUIDE_ON
        L"GUIDE-PANEL AUS", // MT_GUIDE_OFF
        L"PLUGIN GELADEN, IPC ANTWORTET NICHT", // MT_PS_NO_IPC
        L"Manager und Plugin aktualisieren, neu starten.", // MT_PS_NO_IPC_HINT
        L"NICHT IN DER INI-DATEI", // MT_PS_NOT_LISTED
        L"X drücken zum Reparieren.", // MT_PS_NOT_LISTED_HINT
        L"ALLE 5 SLOTS BELEGT", // MT_PS_SLOTS_BUSY
        L"Einen Slot in der ini freimachen.", // MT_PS_SLOTS_BUSY_HINT
        L"GELISTET, ABER .XEX FEHLT", // MT_PS_XEX_MISSING
        L"GELISTET, NICHT GELADEN", // MT_PS_NOT_LOADED
        L"Neu starten. Sonst DashLaunch/Variante prüfen.", // MT_PS_NOT_LOADED_DL
        L"XeUnShackle erneut starten, dann Manager öffnen.", // MT_PS_NOT_LOADED_XE
        L"Peer Pressure + pploader erneut starten.", // MT_PS_NOT_LOADED_PP
        L"REPARIEREN", // MT_REPAIR
        L"PLUGIN REPARIEREN", // MT_CFG_REPAIR
        L"Installation wird vorbereitet...", // MT_IMSG_START
        L"Plugin wird geholt und geprüft...", // MT_IMSG_PLUGIN
        L"Manager und Einstellungen werden gespeichert...", // MT_IMSG_FINAL
        L"Speicher nicht beschreibbar. Nichts geändert.", // MT_IERR_STORAGE
        L"ini nicht lesbar. Nichts geändert.", // MT_IERR_INI_READ
        L"Slot von anderem Plugin belegt. Anderen wählen.", // MT_IERR_SLOT_FOREIGN
        L"Alle 5 Slots belegt. Einen freimachen.", // MT_IERR_SLOTS_FULL
        L"Plugin-Datei fehlt. Nichts geändert.", // MT_IERR_SOURCE
        L"Plugin-Datei beschädigt. Nichts geändert.", // MT_IERR_DAMAGED
        L"Datei für andere Variante. Nichts geändert.", // MT_IERR_VARIANT
        L"Kopieren fehlgeschlagen. Altes Plugin bleibt.", // MT_IERR_XEX_WRITE
        L"Plugin kopiert, ini unverändert. Wiederholen.", // MT_IERR_INI_WRITE
        L"Wiederherstellung fehlgeschlagen: .bak nutzen.", // MT_IERR_RESTORE
        L"Installationsfehler. Manager-Log prüfen.", // MT_IERR_OTHER
        L"Fertig. A drücken zum Neustart.", // MT_IDONE
        L"Fertig, aber diesem Paket fehlen Dateien. Mit Aktualisieren ergänzen.", // MT_IDONE_MISSING
        L"PROBLEMBERICHT (QR)", // MT_REPORT_TITLE
        L"Nichts wird gesendet. Scannen oder report.txt kopieren.", // MT_REPORT_HINT
        L"Gespeichert: Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"report.txt nicht gespeichert", // MT_REPORT_SAVE_FAIL
        L"Text zu lang für QR. report.txt nutzen.", // MT_REPORT_NO_QR
        L"BEIM START NACH UPDATES SUCHEN", // MT_CFG_UPDATE_CHECK
        L"TECHNISCHE OPTIONEN", // MT_CFG_ADV_HDR
        L"Nur auf Anfrage ändern. Standard ist sicher.", // MT_ADV_WARN
        L"BLE-KEEPALIVE", // MT_ADV_BLE_KEEPALIVE
        L"BT-WORKER PER EREIGNIS", // MT_ADV_BT_WORKER
        L"SWITCH PRO MINIMAL-INIT", // MT_ADV_SWITCH_INIT
        L"AUSFÜHRLICHE DIAGNOSE", // MT_ADV_DIAG
        L"SICHERER CLOUD-AUSSTIEG (HOOKS PAUSE)", // MT_ADV_CLOUD_EXIT
        L"Einstellung nicht geändert.", // MT_FLAG_FAIL
        L"BT/HID/Audio laufen weiter; nur USB-Ethernet ist aus (%s).", // MT_ENET_D_CONFLICT
        L"Kernel 17559 und gültige Signaturen nötig; nichts gepatcht.", // MT_ENET_D_UNSUPPORTED
        L"Kompatiblen ASIX/RTL8153-USB-Adapter anschließen.", // MT_ENET_D_WAITING
        L"USB-Ethernet-Adapter wird gestartet...", // MT_ENET_D_INIT
        L"Adapter bereit; Ethernet-Kabel einstecken.", // MT_ENET_D_LINKDOWN
        L"Konsole neu starten, um zu übernehmen.", // MT_ENET_D_RESTART
        L"USB ETHERNET (17559) in den Einstellungen aktivieren und neu starten.", // MT_ENET_D_ENABLE
        L"Firmware-Download konnte nicht gestartet werden.", // MT_FW_START_FAIL
        L"UNBEKANNT", // MT_UPD_UNKNOWN
        L"Bereit, nach Updates zu suchen.", // MT_UPD_READY
        L"FIRMWARE: GitHub Releases", // MT_FWS_SOURCE
        L"DATEIEN", // MT_FWS_FILES
        L"FEHLT", // MT_FWS_MISSING
        L"GENAUER PFAD", // MT_FWS_PATH
        L"PLUGIN: INAKTIV (neu starten, um Firmware zu laden)", // MT_FWS_NOT_ACTIVE
        L"PLUGIN: ERKANNT", // MT_FWS_DETECTED
        L"PLUGIN: KEIN BT-ADAPTER (Paket installieren, Dongle anschließen)", // MT_FWS_NO_ADAPTER
        L"PLUGIN: NICHT ERKANNT (Pfad/Laufwerk prüfen)", // MT_FWS_NOT_DETECTED
        L"PLUGIN: [X] drücken, um zu prüfen.", // MT_FWS_PRESS_X
        L"[A] Paket installieren, [X] prüfen.", // MT_FWS_PRESS_A
        L"Nur weitergebbare Firmware. Der Xbox Wireless Adapter wird per PC-Installer eingerichtet.", // MT_FWS_REDIST
        L"MAUS %s", // MT_KBM_MOUSE_AXIS
        L"GLÄTTUNG", // MT_KBM_SMOOTHING
        L"PROFIL TITLEID", // MT_KBM_PROFILE_ID
        L"NEU", // MT_KBM_NEW
        L"SPEICHERN / KOPIEREN", // MT_KBM_SAVE_PROFILE
        L"PROFIL LADEN", // MT_KBM_LOAD_PROFILE
        L"PROFIL LÖSCHEN", // MT_KBM_DELETE_PROFILE
        L"GITARRENMODUS", // MT_GUITAR_LABEL
        L"EMULATION AUS", // MT_EMU_OFF
        L"RB4-GITARRE: EFFEKTE", // MT_RB4_PICKUP
        L"RB4-GITARRE: TYP", // MT_RB4_SUBTYPE
        L"RB4-GITARRE: NEIGUNG AN", // MT_RB4_TILT_ON
        L"RB4-GITARRE: NEIGUNG AUS", // MT_RB4_TILT_OFF
        L"Abgebrochen", // MT_M_CANCELLED
        L"Unbekannter Fehler", // MT_M_UNKNOWN_ERROR
        L"Netzwerk-/TLS-Fehler", // MT_M_NET_ERROR
        L"%s ist leer", // MT_M_FILE_EMPTY
        L"%s ist leer oder zu groß", // MT_M_FILE_EMPTY_BIG
        L"%s: ungültiges Feld: %s", // MT_M_FIELD_INVALID
        L"%s: Feld fehlt: %s", // MT_M_FIELD_MISSING
        L"%s: %s", // MT_M_PREFIXED
        L"Ungültiges Firmware-Paket", // MT_M_PACK_INVALID
        L"Das Firmware-Paket ist zu klein oder zu groß", // MT_M_PACK_SIZE_RANGE
        L"Firmware-Paket konnte nicht gelesen werden", // MT_M_PACK_READ
        L"Das Firmware-Paket ist unvollständig (%s)", // MT_M_PACK_TRUNCATED
        L"Kopfdaten", // MT_M_PART_HEADER
        L"Dateiname", // MT_M_PART_NAME
        L"Dateigröße", // MT_M_PART_LENGTH
        L"Das Firmware-Paket ist unvollständig oder enthält eine zu große Datei", // MT_M_PACK_TRUNC_BIG
        L"Die Datei ist kein AnyLink-Firmware-Paket", // MT_M_PACK_MAGIC
        L"Nicht unterstützte Paketversion: %lu", // MT_M_PACK_VERSION
        L"Das Paket hat eine ungültige Anzahl von Dateien", // MT_M_PACK_COUNT
        L"Das Paket hat %lu Dateien; laut firmware.txt sollten es %lu sein", // MT_M_PACK_COUNT_DIFF
        L"Das Paket enthält einen nicht erlaubten Dateinamen", // MT_M_PACK_NAME_BAD
        L"Das Paket enthält eine doppelte Datei", // MT_M_PACK_DUP
        L"Das Paket enthält am Ende überzählige Daten", // MT_M_PACK_EXTRA
        L"Heruntergeladenes Paket konnte nicht geöffnet werden", // MT_M_PACK_OPEN
        L"Paketgröße konnte nicht gelesen werden", // MT_M_PACK_SIZE_READ
        L"Ungültige Paketgröße", // MT_M_PACK_SIZE_BAD
        L"Der Pfad ist zu lang", // MT_M_PATH_LONG
        L"%s konnte nicht aus dem Paket gelesen werden", // MT_M_PACK_READ_FILE
        L"%s konnte nicht geschrieben werden", // MT_M_WRITE_FILE
        L"Temporäre Datei konnte nicht erstellt werden", // MT_M_TEMP_CREATE
        L"Heruntergeladene Datei konnte nicht gespeichert werden", // MT_M_TEMP_CLOSE
        L"Download von %s: %s", // MT_M_DOWNLOAD_OF
        L"Falscher SHA256 bei %s", // MT_M_SHA_BAD
        L"Ordner %s konnte nicht vorbereitet werden", // MT_M_PREPARE_DIR
        L"firmware.txt wird auf GitHub Releases geprüft...", // MT_M_FW_CHECKING
        L"%s wird heruntergeladen...", // MT_M_DOWNLOADING
        L"SHA256 wird geprüft und das Paket entpackt...", // MT_M_FW_VERIFYING
        L"Die Paketgröße stimmt nicht mit firmware.txt überein", // MT_M_FW_SIZE_DIFF
        L"%lu Firmware-Dateien werden installiert...", // MT_M_FW_INSTALLING
        L"Firmware aktualisiert (%lu Dateien). Starte die Konsole neu, um sie zu laden.", // MT_M_FW_DONE
        L"Bereit, das Firmware-Paket von GitHub Releases herunterzuladen.", // MT_M_FW_READY
        L"Download des Firmware-Pakets wird gestartet...", // MT_M_FW_STARTING
        L"Hintergrundaufgabe konnte nicht gestartet werden", // MT_M_THREAD_FAIL
        L"Die Adresse verwendet kein HTTPS", // MT_M_URL_NOT_HTTPS
        L"Ungültiger Servername", // MT_M_HOST_BAD
        L"Ungültiger Port", // MT_M_PORT_BAD
        L"Die Adresse ist zu lang", // MT_M_URL_LONG
        L"Die Adresse ist leer", // MT_M_URL_EMPTY
        L"DNS konnte %s nicht finden", // MT_M_DNS_FAIL
        L"Keine DNS-Antwort für %s", // MT_M_DNS_NO_REPLY
        L"Zertifikat %s konnte nicht geladen werden", // MT_M_CERT_FAIL
        L"Der Download ist zu groß", // MT_M_DL_TOO_BIG
        L"Die Versionsdatei ist zu groß", // MT_M_LIST_TOO_BIG
        L"Datei konnte nicht geschrieben werden", // MT_M_WRITE_FAIL
        L"TLS-Verbindung konnte nicht vorbereitet werden", // MT_M_TLS_INIT
        L"%s konnte keine Verbindung zu %s herstellen", // MT_M_CONNECT_FAIL
        L"%s konnte keine Verbindung zu %s herstellen: %s", // MT_M_CONNECT_FAIL_WHY
        L"TLS-Aushandlung mit %s fehlgeschlagen: %s", // MT_M_TLS_HANDSHAKE
        L"Die HTTP-Anfrage ist zu lang", // MT_M_REQ_LONG
        L"TLS konnte die Anfrage nicht senden%s%s", // MT_M_TLS_SEND
        L"TLS konnte die Antwort nicht lesen%s%s", // MT_M_TLS_READ
        L"TLS hat den Download abgebrochen%s%s", // MT_M_TLS_CUT
        L"Die HTTP-Antwort ist unvollständig", // MT_M_HTTP_INCOMPLETE
        L"Ungültige HTTP-Antwort", // MT_M_HTTP_BAD
        L"Der Server hat eine ungültige Dateigröße gesendet", // MT_M_HTTP_LENGTH
        L"Der Server hat in einem nicht unterstützten Format geantwortet (chunked)", // MT_M_HTTP_CHUNKED
        L"Der Server hat ohne Adresse weitergeleitet", // MT_M_REDIR_NO_LOC
        L"Die weitergeleitete Adresse ist zu lang", // MT_M_REDIR_LONG
        L"Zu viele Weiterleitungen", // MT_M_REDIR_MANY
        L"Weiterleitung konnte nicht verfolgt werden", // MT_M_REDIR_BAD
        L"Die Weiterleitung verwendet kein HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Unvollständiger Download (%lu/%lu Bytes)", // MT_M_DL_INCOMPLETE
        L"Ungültiges Download-Ziel", // MT_M_DEST_BAD
        L"Der SHA256 der heruntergeladenen Datei ist falsch; nichts wurde geändert", // MT_M_SHA_UNTOUCHED
        L"%s konnte nicht ersetzt werden (%s)", // MT_M_REPLACE_FAIL
        L"GitHub Releases wird geprüft...", // MT_M_UPD_CHECKING
        L"Plugin nicht gefunden. Aktiviere AnyLink oder prüfe launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"Der Konsolentyp ist unklar. Wählen Sie ihn unter KONSOLENTYP: RGH/JTAG, XeUnshackle oder Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"Du hast bereits die neueste Version (v%s)", // MT_M_UPD_LATEST
        L"Neustart des Managers konnte nicht vorbereitet werden", // MT_M_UPD_RELAUNCH_FAIL
        L"Interner Fehler beim Update", // MT_M_UPD_INTERNAL
        L"Update wird gestartet...", // MT_M_UPD_STARTING
        L"Aktualisierter Manager konnte nicht gestartet werden", // MT_M_UPD_LAUNCH_FAIL
        L"Das Manager-Update wurde nicht abgeschlossen", // MT_M_UPD_STATE_BAD
        L"Bereit zum Messen von Ping und HTTPS-Download.", // MT_M_SPD_READY
        L"Latenz wird gemessen (TCP-Ping, 3 Messungen)...", // MT_M_SPD_PING
        L"Download-Geschwindigkeit wird gemessen (HTTPS)...", // MT_M_SPD_DOWN
        L"Ping an %s fehlgeschlagen: %s", // MT_M_SPD_PING_FAIL
        L"%s fehlgeschlagen (%d)", // MT_M_CALL_FAIL
        L"Ungültige IP-Adresse %s", // MT_M_IP_BAD
        L"Der Download war zu kurz (%llu Bytes)", // MT_M_SPD_SHORT
        L"Netzwerk konnte nicht gestartet werden", // MT_M_NET_INIT
        L"Fehler während des Tests (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Test abgebrochen.", // MT_M_SPD_CANCELLED
        L"Der Test ist fehlgeschlagen", // MT_M_SPD_FAILED
        L"Ping: %lu ms / Download: %lu.%02lu Mbit/s", // MT_M_SPD_RESULT
        L"Geschwindigkeitstest wird gestartet...", // MT_M_SPD_STARTING
        L"STEREO", // MT_STEREO
        L"MIK", // MT_MIC_TAG
        L"MIK-TEST", // MT_MIC_TAG_TEST
        L"AUSG. L", // MT_VU_OUT_L
        L"AUSG. R", // MT_VU_OUT_R
        L"EIGENES MIKROFON HÖREN", // MT_MIC_MONITOR
        L"OBEN", // MT_DIR_UP
        L"UNTEN", // MT_DIR_DOWN
        L"LINKS", // MT_DIR_LEFT
        L"RECHTS", // MT_DIR_RIGHT
        L"STEUERKREUZ OBEN", // MT_DPAD_UP
        L"STEUERKREUZ UNTEN", // MT_DPAD_DOWN
        L"STEUERKREUZ LINKS", // MT_DPAD_LEFT
        L"STEUERKREUZ RECHTS", // MT_DPAD_RIGHT
        L"D-PAD", // MT_DPAD
        L"LEERTASTE", // MT_KEY_SPACE
        L"GUIDE", // MT_GUIDE_BTN
        L"STICK", // MT_STICK
        L"STICK L", // MT_STICK_L
        L"STICK R", // MT_STICK_R
        L"TASTEN", // MT_FACE_BUTTONS
        L"HOME / AUFNAHME", // MT_HOME_CAPTURE
        L"C-TASTEN", // MT_C_BUTTONS
        L"REGLER", // MT_AXIS_SLIDER
        L"DREHREGLER", // MT_AXIS_DIAL
        L"VORLAGE", // MT_KBM_PRESET
        L"Shooter", // MT_PRESET_SHOOTER
        L"Klassisch", // MT_PRESET_CLASSIC
        L"Eigene", // MT_PRESET_CUSTOM
        L"Xenia Default (kein Profil)", // MT_KBM_NO_PROFILE
        L"Y invertiert", // MT_KBM_Y_INVERTED
        L"Y normal", // MT_KBM_Y_NORMAL
        L"Standardmäßig werden ALLE Controller als Xbox 360 emuliert. A = aus-/einschließen, X = entfernen, Y = aktualisieren.", // MT_EXC_HINT
        L"AUSNAHMEN (Emulation AUS) / GESEHENE TITEL", // MT_EXC_HEADER
        L"Noch keine Titel. Starte einmal eine App mit aktivem Plugin und drücke Y.", // MT_EXC_EMPTY
        L"GESEHEN", // MT_EXC_SEEN
        L"Titel: %u", // MT_EXC_COUNT
        L"SCHNELLZUGRIFF IM GUIDE", // MT_GUIDE_PANEL
        L"KEIN ADAPTER", // MT_BTS_NO_ADAPTER
        L"START: Adapter angeschlossen", // MT_BTS_ATTACHED
        L"FEHLER: Adapter konnte nicht wiederhergestellt werden", // MT_BTS_RECOVERY_FAIL
        L"START: Adapter wird neu geladen", // MT_BTS_RECOVERY
        L"START: Adapter antwortet nicht", // MT_BTS_INIT_FAIL
        L"FIRMWARE-FEHLER: %s", // MT_BTS_FW_FAILED
        L"FIRMWARE FEHLT: %s", // MT_BTS_FW_MISSING
        L"FIRMWARE BESCHÄDIGT: %s", // MT_BTS_FW_CORRUPT
        L"START: Firmware wird geladen", // MT_BTS_FW_SENDING
        L"AICSemi-Adapter im Speichermodus (bitte ab- und wieder anstecken)", // MT_BTS_AIC_STORAGE
        L"%s konnte nicht geöffnet werden", // MT_BTR_OPEN
        L"%s konnte nicht geladen werden", // MT_BTR_LOAD
        L"beschädigte Datei: %s", // MT_BTR_BAD_FILE
        L"nicht gefunden in %s (%s)", // MT_BTR_NOT_FOUND
        L"Firmware läuft bereits", // MT_BTR_ACTIVE
        L"keine Antwort auf %s", // MT_BTR_NO_REPLY
        L"keine Firmware für diesen Chip bekannt (%s)", // MT_BTR_NO_MAP
        L"Wiederherstellung fehlgeschlagen; 30 s Pause", // MT_BTR_WAIT
        L"Firmware wird erneut geladen", // MT_BTR_RELOAD
        L"3 von 3 Versuchen verbraucht; keine weiteren USB-Resets", // MT_BTR_EXHAUSTED
        L"CD-/Speichermodus; Moduswechsel ist aus oder verbraucht", // MT_BTR_STORAGE
        L"Zeitüberschreitung beim USB-Senden (%s)", // MT_BTE_TIMEOUT
        L"USB-Senden fehlgeschlagen (%s)", // MT_BTE_SEND
        L"USB-Fehler des Adapters (%s)", // MT_BTE_ADAPTER
        L"Audio nach 20 USB-Fehlern gestoppt (%s)", // MT_BTE_STOPPED
        L"HID-Treiberkonflikt: %s. Entferne ihn aus %s und starte neu.", // MT_HID_CONFLICT
        L"XeUnshackle: UsbdSecPatch aktiv (kompatibel).", // MT_HID_XEUNSHACKLE
        L"Keine HID-Treiberkonflikte.", // MT_HID_NO_CONFLICT
        L"START: Firmware geladen", // MT_BTS_FW_LOADED
        L"START: keine Firmware nötig", // MT_BTS_FW_NONE
        L"FEHLER: Adapter antwortet nicht (3/3)", // MT_BTS_NO_ANSWER
        L"FEHLER: Adapter konnte nicht gestartet werden", // MT_BTS_HCI_FAIL
        L"Adapter konnte nicht geöffnet werden", // MT_BTR_NO_OPEN
        L"kein High-Speed-USB; anderen Anschluss oder ohne Hub versuchen", // MT_BTR_SLOW_PORT
        L"Firmware gestartet, aber kein Bluetooth erschienen", // MT_BTR_NO_BT
        L"Firmware ist nicht gestartet", // MT_BTR_NO_START
        L"keine Versuche mehr; Konsole neu starten", // MT_BTR_USED_UP
        L"zu wenig Speicher", // MT_BTR_MEMORY
        L"diese Chip-Version wird nicht unterstützt", // MT_BTR_CHIP
        L"AnyLink-Firmware installieren und neu verbinden", // MT_BTR_COPY
        L"KONFLIKT MÖGLICH", // MT_INST_SLOT_WARN
        L"ANYLINK PASST SICH AN", // MT_INST_SLOT_YIELD
        L"KOMPATIBEL", // MT_INST_SLOT_OK
        L"Die pploader.ini auf dem USB-Laufwerk gilt und verdeckt die auf der Festplatte.", // MT_INST_USB_INI
        L"Sicherer Start nach Fehlern", // MT_SB_LABEL
        L"AUTOMATISCH", // MT_SB_AUTO
        L"IMMER MINIMAL", // MT_SB_ALWAYS
        L"Nächsten Start normal ausführen", // MT_SB_CLEAR
        L"Der nächste Start ist normal. Konsole neu starten.", // MT_SB_CLEARED
        L"Unvollendete Starts in Folge: %u", // MT_SB_NORMAL
        L"Minimalstart: die vorigen blieben stehen bei: %s", // MT_SB_FAILED
        L"Minimalstart, weil diese Einstellung es verlangt.", // MT_SB_FORCED
        L"nicht erfasst", // MT_SBP_UNKNOWN
        L"Einstellungsdateien", // MT_SBP_SETTINGS
        L"Kernel-Patches", // MT_SBP_KERNEL
        L"Netzwerk", // MT_SBP_NETWORK
        L"Funk-Headset (AmpJack)", // MT_SBP_AMPJACK
        L"USB und Bluetooth", // MT_SBP_USB
        L"virtueller Controller", // MT_SBP_PADS
        L"Guide-Leiste", // MT_SBP_GUIDE
        L"Audioaufnahme", // MT_SBP_AUDIO
        L"Sprache", // MT_SBP_VOICE
        L"erste Sekunden", // MT_SBP_FIRST_SECONDS
        L"Der USB-Patch von XeUnshackle ist nicht aktiv. XeUnshackle erneut starten.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE UND BELEGUNG", // MT_PADS_TITLE
        L"AKTIVE BELEGUNG", // MT_PADS_SOURCE
        L"EINGEBAUT", // MT_PADS_SRC_PARSER
        L"LISTE BEKANNTER CONTROLLER", // MT_PADS_SRC_BASE
        L"DEINE", // MT_PADS_SRC_USER
        L"DEINE, DIESES SPIEL", // MT_PADS_SRC_GAME
        L"BELEGUNG DIESES CONTROLLERS ZURÜCKSETZEN", // MT_PADS_RESET
        L"BELEGUNG ZURÜCKGESETZT", // MT_PADS_RESET_DONE
        L"WII- / GAMECUBE-MODUS", // MT_PADS_MODE
        L"EMULATOR", // MT_PADS_EMULATOR
        L"HALTUNG DER WII-FERNBEDIENUNG", // MT_PADS_ORIENT
        L"SENKRECHT", // MT_PADS_VERTICAL
        L"WAAGERECHT", // MT_PADS_HORIZONTAL
        L"SCHÜTTELN DRÜCKT", // MT_PADS_SHAKE
        L"NÖTIGE SCHÜTTELKRAFT", // MT_PADS_SHAKE_LEVEL
        L"NEIGEN BEWEGT DEN STICK", // MT_PADS_TILT
        L"UMGEKEHRT", // MT_PADS_INVERTED
        L"SCHÜTTELN IN EMULATOREN", // MT_PADS_EMU_SHAKE
        L"LISTE BEKANNTER CONTROLLER NUTZEN", // MT_PADS_BASE
        L"HINWEIS BEI NEUEM CONTROLLER", // MT_PADS_NOTICE
        L"AUTO: Emulatormodus nur in bekannten Emulatoren. Andere Controller ändern sich nicht.", // MT_PADS_HINT_MODE
        L"Die Xbox 360 liest keine Bewegung: AnyLink macht daraus eine Taste oder einen Stick.", // MT_PADS_HINT_MOTION
        L"ALLES AKTUALISIEREN", // MT_SET_ROW_ALL
        L"KONSOLENTYP", // MT_SET_ROW_HACK
        L"KANAL", // MT_SET_ROW_CHANNEL
        L"DASHBOARD", // MT_SET_ROW_DASH
        L"ÄLTERE VERSION INSTALLIEREN", // MT_SET_ROW_OLDER
        L"ZUR VORHERIGEN VERSION ZURÜCK", // MT_SET_ROW_BACK
        L"AUTOMATISCH", // MT_SET_AUTO
        L"ANDERES", // MT_SET_OTHER
        L"STABIL", // MT_SET_STABLE
        L"TEST", // MT_SET_TEST
        L"BESTÄTIGEN", // MT_SET_ACCEPT
        L"Nochmals A drücken, um es trotzdem zu nutzen.", // MT_SET_AGAIN
        L"Diese Konsole sieht nach %s (%s) aus, gewählt ist %s. Mit dem falschen Typ lädt AnyLink nicht. Nur bestätigen, wenn Sie sicher sind.", // MT_SET_HACK_WARN
        L"Erkannt: %s (%s)", // MT_SET_FOUND
        L"Die Bilder werden kopiert, sobald Aurora AnyLink 360 Manager in ihre Liste aufgenommen hat.", // MT_SET_DASH_AURORA
        L"Für dieses Dashboard ist kein Bildordner dokumentiert: Es wird nichts hineingeschrieben.", // MT_SET_DASH_NONE
        L"ANYLINK 360 IST UNVOLLSTÄNDIG", // MT_SET_FIX_TITLE
        L"Es fehlen Dateien oder sie stammen aus einer anderen Version. Jetzt laden?", // MT_SET_FIX_BODY
        L"Von v%s auf v%s (%s), etwa %s MB. Plugin, Manager, Firmware und der Rest wechseln gemeinsam, die aktuelle Version bleibt gesichert.", // MT_M_SET_NEW
        L"Diese ist ÄLTER: von v%s auf v%s (%s), etwa %s MB. Neuere Einstellungen werden evtl. ignoriert. Die aktuelle Version bleibt gesichert. Installieren?", // MT_M_SET_DOWN_ASK
        L"Installiert ist v%s, aber Dateien fehlen oder stammen aus einer anderen Version. Jetzt ergänzen (etwa %s MB)?", // MT_M_SET_FIX
        L"Die veröffentlichte Version (v%s) ist älter als Ihre. Nichts wird geändert.", // MT_M_SET_OLDER
        L"v%s ist eine Testversion. Wählen Sie den Testkanal, um sie zu installieren.", // MT_M_SET_IS_TEST
        L"v%s lässt sich nicht direkt über Ihre Version installieren. Nutzen Sie das PC-Installationsprogramm.", // MT_M_SET_TOO_OLD
        L"Dieser Version fehlt die Dateiliste (update_manifest.json), sie lässt sich nicht sicher installieren. Nichts wurde geändert.", // MT_M_SET_NO_LIST
        L"Es fehlen Dateien von v%s, aber diese Version ist nicht veröffentlicht. Nutzen Sie ihr Paket oder das PC-Installationsprogramm.", // MT_M_SET_NOT_PUBLISHED
        L"Die Daten der Version stimmen nicht überein (%s). Nichts wurde geändert.", // MT_M_SET_BAD_LIST
        L"Die Signatur der Version ist ungültig. Nichts wurde geändert.", // MT_M_SET_BAD_SIG
        L"Eine Datei ist beschädigt oder unvollständig: %s. Nichts wurde geändert.", // MT_M_SET_SOURCE
        L"%s konnte nicht geschrieben werden (Speicher voll oder entfernt?). Die installierte Version ist unverändert.", // MT_M_SET_WRITE
        L"Nicht genug freier Speicher auf %s. Nichts wurde geändert.", // MT_M_SET_SPACE
        L"Die Installation wurde nicht beendet, die vorherige Version ist wiederhergestellt (%s).", // MT_M_SET_UNDONE
        L"Nicht alles wurde wiederhergestellt (%s). Konsole nicht ausschalten: Manager erneut öffnen oder das PC-Installationsprogramm nutzen.", // MT_M_SET_BROKEN
        L"Alles ist auf v%s. Starten Sie die Konsole neu, um sie zu laden.", // MT_M_SET_DONE
        L"Zurück auf v%s. Starten Sie die Konsole neu, um sie zu laden.", // MT_M_SET_WENT_BACK
        L"Zurück auf v%s. Ihre späteren Änderungen an launch.ini oder pploader.ini bleiben; höchstens die AnyLink-Zeile wurde geändert. Starten Sie die Konsole neu.", // MT_M_SET_BACK_KEPT
        L"Zurück auf v%s. Ihre geänderte launch.ini oder pploader.ini ließ sich nicht anpassen: Sie liegt daneben als .bak, die frühere ist zurück. Starten Sie die Konsole neu.", // MT_M_SET_BACK_SAVED
        L"Ein Laufwerk dieser Installation fehlt (zum Beispiel der USB-Stick). Schließen Sie es an und versuchen Sie es erneut. Nichts wurde geändert.", // MT_M_SET_NO_DRIVE
        L"Es gibt keine vollständige Kopie einer vorherigen Version.", // MT_M_SET_NO_BACK
        L"Zurück zu v%s? Einstellungen, Belegungen und gekoppelte Geräte bleiben. Der Manager öffnet neu und die Konsole muss neu starten.", // MT_M_SET_BACK_ASK
        L"Laden und Prüfen: %s", // MT_M_SET_DOWNLOADING
        L"v%s wird installiert. Konsole nicht ausschalten.", // MT_M_SET_APPLYING
        L"Der Manager öffnet neu, um fertig zu werden.", // MT_M_SET_RELAUNCH
        L"Die ausstehende Installation konnte nicht beendet werden und wurde abgebrochen. Die installierte Version ist unverändert.", // MT_M_SET_JOB_FAIL
        L"Version mit links und rechts wählen, dann A drücken.", // MT_M_SET_PICK
        L"Es gibt keine älteren veröffentlichten Versionen.", // MT_M_SET_NO_OLDER
        L"Das Plugin in diesem Paket stammt aus einer anderen Version. Nichts wurde geändert. Kopieren Sie das ganze Paket neu.", // MT_IERR_MIXED
        L"BELEGUNGS-ASSISTENT", // MT_PADWIZ_TITLE
        L"TYP", // MT_PADWIZ_KIND
        L"GAMEPAD", // MT_PADWIZ_K_PAD
        L"GITARRE", // MT_PADWIZ_K_GUITAR
        L"SCHLAGZEUG", // MT_PADWIZ_K_DRUMS
        L"LENKRAD", // MT_PADWIZ_K_WHEEL
        L"ARCADE-STICK", // MT_PADWIZ_K_STICK
        L"DIESES MODELL", // MT_PADWIZ_S_MODEL
        L"DIESES MODELL, NUR %s", // MT_PADWIZ_S_BUS
        L"NUR DIESER", // MT_PADWIZ_S_ONE
        L"SPIEL", // MT_PADWIZ_GAME
        L"JEDE TASTE DRÜCKEN", // MT_PADWIZ_START
        L"FÜR RETROBAT EXPORTIEREN", // MT_PADWIZ_EXPORT
        L"BELEGUNG LÖSCHEN", // MT_PADWIZ_DELETE
        L"[NOCHMAL A]", // MT_PADWIZ_SURE
        L"Drücke jede Taste, die das Bild zeigt. Gespeichert wird erst am Ende.", // MT_PADWIZ_HINT
        L"Dieser Controller hat schon eine genauere Belegung. Lösche sie, um für mehr Controller zu speichern.", // MT_PADWIZ_SCOPE_HINT
        L"Alles loslassen und den Controller ruhig halten. Passiert nichts, eine beliebige Taste kurz drücken.", // MT_PADWIZ_REST
        L"DRÜCKEN UND LOSLASSEN", // MT_PADWIZ_PRESS
        L"1 s halten: überspringen", // MT_PADWIZ_HELP_SKIP
        L"Zwei Tasten 1 s halten: zurück", // MT_PADWIZ_HELP_BACK
        L"Zwei Tasten 3 s halten: abbrechen", // MT_PADWIZ_HELP_CANCEL
        L"Mit anderem Controller: X weiter, Y zurück, B Abbruch", // MT_PADWIZ_HELP_OTHER
        L"Du kannst zwei Tasten zusammen drücken.", // MT_PADWIZ_PAIR
        L"Schon belegt: %s", // MT_PADWIZ_USED
        L"CONTROLLER TESTEN", // MT_PADWIZ_REVIEW
        L"1 s halten:  A speichern   X zurück   B abbrechen", // MT_PADWIZ_REVIEW_KEYS
        L"Beliebige Taste 1 s halten: speichern", // MT_PADWIZ_REVIEW_NO_A
        L"BELEGUNG GESPEICHERT", // MT_PADWIZ_SAVED
        L"SPEICHERN FEHLGESCHLAGEN. Die alte Belegung bleibt.", // MT_PADWIZ_SAVE_FAIL
        L"ABGEBROCHEN. Nichts gespeichert.", // MT_PADWIZ_CANCELLED
        L"CONTROLLER GETRENNT. Nichts gespeichert.", // MT_PADWIZ_LOST
        L"BELEGUNG GELÖSCHT", // MT_PADWIZ_DELETED
        L"GESPEICHERT: %s", // MT_PADWIZ_EXPORTED
        L"RetroBat kennt diesen Controller schon: keine Datei nötig.", // MT_PADWIZ_EXP_KNOWN
        L"Zuerst den Controller belegen.", // MT_PADWIZ_EXP_NO_MAP
        L"GESPEICHERT", // MT_PADWIZ_SAVED_BADGE
        L"ROH", // MT_PADTEST_RAW
        L"BELEGT", // MT_PADTEST_MAPPED
        L"Dieser Controller sendet schon im Xbox-Format: keine Rohdaten.", // MT_PADTEST_NO_RAW
        L"LINKER STICK", // MT_PAD_LS
        L"RECHTER STICK", // MT_PAD_RS
        L"OBEN", // MT_PAD_UP
        L"UNTEN", // MT_PAD_DOWN
        L"LINKS", // MT_PAD_LEFT
        L"RECHTS", // MT_PAD_RIGHT
        L"DRÜCKEN", // MT_PAD_CLICK
        L"GRÜNER BUND", // MT_PAD_FRET_G
        L"ROTER BUND", // MT_PAD_FRET_R
        L"GELBER BUND", // MT_PAD_FRET_Y
        L"BLAUER BUND", // MT_PAD_FRET_B
        L"ORANGER BUND", // MT_PAD_FRET_O
        L"ANSCHLAG OBEN", // MT_PAD_STRUM_UP
        L"ANSCHLAG UNTEN", // MT_PAD_STRUM_DOWN
        L"TREMOLOHEBEL", // MT_PAD_WHAMMY
        L"HALS HOCHKIPPEN", // MT_PAD_TILT
        L"ROTE TROMMEL", // MT_PAD_DRUM_R
        L"GELBE TROMMEL", // MT_PAD_DRUM_Y
        L"BLAUE TROMMEL", // MT_PAD_DRUM_B
        L"GRÜNE TROMMEL", // MT_PAD_DRUM_G
        L"GELBES BECKEN", // MT_PAD_CYM_Y
        L"BLAUES BECKEN", // MT_PAD_CYM_B
        L"GRÜNES BECKEN", // MT_PAD_CYM_G
        L"BASSDRUM-PEDAL", // MT_PAD_KICK
        L"NACH LINKS LENKEN", // MT_PAD_STEER_L
        L"NACH RECHTS LENKEN", // MT_PAD_STEER_R
        L"GASPEDAL", // MT_PAD_GAS
        L"BREMSE", // MT_PAD_BRAKE
        L"KUPPLUNG", // MT_PAD_CLUTCH
        L"BILDSCHIRMTASTATUR", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"KONSOLE", // MT_OSK_SYSTEM
        L"SHIFT", // MT_OSK_SHIFT
        L"LEERTASTE", // MT_OSK_SPACE
        L"LÖSCHEN", // MT_OSK_DELETE
        L"ZEIGEN", // MT_OSK_SHOW
        L"VERBERGEN", // MT_OSK_HIDE
        L"OK", // MT_OSK_OK
        L"ABBRECHEN", // MT_OSK_CANCEL
        L"KONSOLENTASTATUR", // MT_OSK_USE_CONSOLE
        L"A: TIPPEN   X: LÖSCHEN   Y: LEERZEICHEN   LB/RB: SEITE", // MT_OSK_HELP1
        L"LT/RT: CURSOR   L3: SHIFT   R3: SPRACHE   START: OK   B: ABBRECHEN", // MT_OSK_HELP2
        L"A AUF EINEM BUCHSTABEN HALTEN: AKZENTE", // MT_OSK_HOLD
        L"MEHR PASST NICHT", // MT_OSK_FULL
        L"HIER NUR BUCHSTABEN OHNE AKZENT, ZIFFERN UND ZEICHEN", // MT_OSK_BASIC
        L"MINDESTANZAHL ZEICHEN: %d", // MT_OSK_SHORT
        L"CONTROLLER GETRENNT: TASTATUR GESCHLOSSEN", // MT_OSK_LOST
        L"GUIDE GEÖFFNET: TASTATUR GESCHLOSSEN", // MT_OSK_GUIDE
        L"TASTATURFEHLER: KONSOLENTASTATUR WIRD BENUTZT", // MT_OSK_FAIL
        L"SPIELPROFILE", // MT_PROF_TITLE
        L"PROFILE BENUTZEN", // MT_PROF_ENABLE
        L"HINWEIS BEIM WECHSEL", // MT_PROF_NOTICE
        L"NEUES PROFIL", // MT_PROF_NEW
        L"TITLE ID EINGEBEN", // MT_PROF_TYPE_ID
        L"Die 8 Zeichen der Title ID: 0-9 und A-F.", // MT_PROF_ID_HINT
        L"NAME", // MT_PROF_NAME
        L"Der Name des Spiels, um es in der Liste zu erkennen.", // MT_PROF_NAME_HINT
        L"KOPIEREN", // MT_PROF_COPY
        L"[NOCHMAL Y]", // MT_PROF_SURE_Y
        L"HAT SCHON EINS", // MT_PROF_HAS
        L"BESCHÄDIGT", // MT_PROF_BAD
        L"Datei beschädigt: Das Spiel nutzt die globalen Einstellungen. Lösche sie und lege sie neu an.", // MT_PROF_DAMAGED
        L"DAS PROFIL IST VOLL. Nichts wurde geändert.", // MT_PROF_FULL
        L"Ändert noch nichts.", // MT_PROF_NOTHING
        L"Ignorierte Zeilen: %u", // MT_PROF_IGNORED
        L"Ein Profil speichert nur, was sich in einem Spiel ändert. Alles andere bleibt wie global eingestellt.", // MT_PROF_LIST_HINT
        L"Es gilt, sobald das Spiel startet, und endet beim Verlassen.", // MT_PROF_PRIORITY
        L"Wähle das Spiel für das neue Profil. Hat es schon eins, wird es geöffnet.", // MT_PROF_PICK
        L"Wähle das Spiel für die Kopie. Hat es schon ein Profil, wird es ersetzt.", // MT_PROF_PICK_COPY
        L"Das letzte Spiel steht oben. Fehlt deins, starte es einmal oder gib die ID ein.", // MT_PROF_PICK_HINT
        L"GILT FÜR", // MT_PROF_SECTION
        L"ALLE CONTROLLER", // MT_PROF_ALL_PADS
        L"GLOBAL", // MT_PROF_GLOBAL
        L"TASTE %s", // MT_PROF_BUTTON
        L"KURVE", // MT_PROF_CURVE
        L"LINEAR", // MT_PROF_LINEAR
        L"WEICH", // MT_PROF_SOFT
        L"SCHNELL", // MT_PROF_FAST
        L"%s UMKEHREN", // MT_PROF_INVERT
        L"BEGINNT BEI", // MT_PROF_TRIG_START
        L"VOLL BEI", // MT_PROF_FULL_PRESS
        L"MAUSKURVE", // MT_PROF_MOUSE_CURVE
        L"TASTATUR: %s", // MT_PROF_KEY
        L"TASTATUR 2: %s", // MT_PROF_KEY2
        L"MAUSTASTE: %s", // MT_PROF_MOUSE
        L"TESTEN", // MT_PROF_TEST
        L"TEST: Drücke etwas und sieh, was das Spiel erhält. Zum Beenden B eine Sekunde halten.", // MT_PROF_TEST_HINT
        L"Links und rechts ändern den Wert. X stellt den globalen her. Speichert von selbst.", // MT_PROF_EDIT_HINT
        L"Für Tastatur und Maus gibt es keine Vorschau: Teste sie im Spiel. Die Belegung muss unter TASTATUR & MAUS aktiv sein.", // MT_PROF_KBM_NOTE
        L"BLUETOOTH-CONTROLLER KOPPELN", // MT_HUB_WIZ_BT
        L"MIT WLAN VERBINDEN", // MT_HUB_WIZ_WIFI
        L"SCHRITT %d VON %d: %s", // MT_WZ_STEP
        L"ADAPTER", // MT_WZ_S_ADAPTER
        L"CONTROLLERTYP", // MT_WZ_S_TYPE
        L"KOPPELMODUS", // MT_WZ_S_HOWTO
        L"SUCHE", // MT_WZ_S_SEARCH
        L"WÄHLEN UND VERBINDEN", // MT_WZ_S_PICK
        L"TEST", // MT_WZ_S_TEST
        L"FERTIG", // MT_WZ_S_DONE
        L"WENN ES NICHT KLAPPT", // MT_WZ_S_HELP
        L"NETZWERK", // MT_WZ_S_NETWORK
        L"VERBINDUNG", // MT_WZ_S_CONNECT
        L"WEITER", // MT_WZ_CONTINUE
        L"NOCHMAL", // MT_WZ_RETRY
        L"BEENDEN", // MT_WZ_FINISH
        L"Das AnyLink-Plugin läuft nicht. Öffne die Einstellungen und wähle Installieren oder Reparieren.", // MT_WZ_NO_PLUGIN
        L"Kein Bluetooth-Adapter gefunden. Stecke einen USB-Adapter in die Konsole und warte kurz.", // MT_WZ_BT_NONE
        L"Dem Adapter fehlt eine Firmware-Datei: %s. Installiere sie unter Einstellungen > Firmware oder kopiere sie nach Apps\\AnyLink 360\\firmware. Dann den Adapter neu einstecken.", // MT_WZ_BT_FW
        L"Die AIC8800-Firmware fehlt oder ist beschädigt (%s). Kopiere den Ordner firmware\\aic8800 aus dem AnyLink-Paket nach Apps\\AnyLink 360\\firmware und stecke den Adapter neu ein.", // MT_WZ_BT_FW_AIC
        L"Die Firmware wurde nicht geladen (%s). Stecke den Adapter neu ein und sieh im Protokoll unter Diagnose nach.", // MT_WZ_BT_FW_FAIL
        L"Der Adapter startet. Warte ein paar Sekunden. Ändert sich nichts, stecke ihn neu ein.", // MT_WZ_BT_LOADING
        L"Der Adapter ist mit Bluetooth-Audio belegt und kann nicht suchen. Drücke X, um das Audio zu trennen. Die Controller bleiben verbunden.", // MT_WZ_BT_AUDIO
        L"Der Adapter sucht gerade. Warte, bis er fertig ist.", // MT_WZ_BT_BUSY
        L"Der Adapter ist bereit.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"ANDERES BLUETOOTH-GERÄT", // MT_WZ_T_OTHER
        L"NUR KABEL ODER EMPFÄNGER", // MT_WZ_T_CABLE
        L"Kabel abziehen. Ist er an, PS halten, bis er ausgeht. Dann SHARE und PS halten, bis die Lichtleiste schnell blinkt.", // MT_WZ_HOW_DS4
        L"Kabel abziehen und ausschalten. CREATE (links neben dem Touchpad) und PS halten, bis die Lichtleiste blinkt.", // MT_WZ_HOW_DS5
        L"Kabel abziehen. Die kleine SYNC-Taste an der Oberkante neben dem USB-Anschluss halten, bis die Lichter unten laufen. Sie ist nicht im Bild.", // MT_WZ_HOW_SWITCH
        L"Joy-Con abziehen. Die kleine SYNC-Taste an der Schiene halten, bis die Lichter laufen. Immer nur einen Joy-Con koppeln. Sie ist nicht im Bild.", // MT_WZ_HOW_JOYCON
        L"Drücke die rote SYNC-Taste: beim Wii Remote unter dem Batteriedeckel, beim Wii U Pro hinten. SYNC benutzen, nicht 1 + 2: AnyLink koppelt mit SYNC. Solange die Lichter blinken, ist er auffindbar.", // MT_WZ_HOW_WII
        L"Nur Modelle mit Bluetooth funktionieren. Mit der Xbox-Taste einschalten, dann die Koppeltaste an der Oberkante halten, bis die Xbox-Taste schnell blinkt. Er verbindet sich selbst.", // MT_WZ_HOW_XBOX
        L"Erst per USB-Kabel an die Konsole anschließen und kurz warten: AnyLink speichert die Adapteradresse im Controller. Dann Kabel abziehen und PS drücken. Er verbindet sich selbst.", // MT_WZ_HOW_DS3
        L"Der Modus hängt vom Modell ab: siehe Anleitung. Oft: mit START + B (Android) oder START + Y (Switch) einschalten, dann die Koppeltaste 3 Sekunden halten.", // MT_WZ_HOW_8BITDO
        L"Versetze den Controller laut Anleitung in den Koppelmodus (sichtbar) und fahre dann fort.", // MT_WZ_HOW_OTHER
        L"Diese werden hier nicht gekoppelt: Xbox-360-Controller (Konsolenfunk oder Kabel); Xbox One ohne Bluetooth (USB-Kabel oder Xbox Wireless Adapter); 2,4-GHz-Pads (eigener USB-Empfänger); GameCube (USB-Adapter).", // MT_WZ_HOW_CABLE
        L"Suche läuft. Lass den Controller im Koppelmodus.", // MT_WZ_BT_SEARCHING
        L"Warte, bis sich der Controller verbindet. Dann drücke darauf eine Taste.", // MT_WZ_BT_WAITING
        L"Verbinde mit %s. Halte den Controller nah.", // MT_WZ_BT_CONNECTING
        L"Alle Tasten drücken und Sticks bewegen. Zum Beenden B 1 Sekunde halten.", // MT_WZ_BT_TEST
        L"Wähle deinen Controller und drücke A.", // MT_WZ_BT_PICK
        L"GEKOPPELT", // MT_WZ_BT_PAIRED
        L"Wähle die zu löschende Kopplung. Ohne Bestätigung wird nichts gelöscht.", // MT_WZ_BT_PICK_OLD
        L"Keine gespeicherten Kopplungen.", // MT_WZ_BT_NO_SAVED
        L"Kopplung von %s löschen? Danach muss neu gekoppelt werden.", // MT_WZ_BT_CONFIRM
        L"JA, LÖSCHEN", // MT_WZ_BT_DELETE
        L"Controller gekoppelt und gespeichert. Beim nächsten Mal einfach einschalten.", // MT_WZ_BT_SAVED
        L"Der Controller ist verbunden. Verbindet er sich beim Einschalten nicht wieder, wiederhole den Assistenten.", // MT_WZ_BT_LINKED
        L"NOCH EINEN", // MT_WZ_BT_AGAIN
        L"Kein Controller gefunden.", // MT_WZ_BT_FAIL_NONE
        L"Der Controller hat sich nicht verbunden.", // MT_WZ_BT_FAIL_CONNECT
        L"Der Controller wurde beim Test getrennt.", // MT_WZ_BT_FAIL_LOST
        L"- Näher an den Adapter halten und andere Controller entfernen oder ausschalten.", // MT_WZ_BT_TIP_NEAR
        L"- Controller zurücksetzen (siehe Anleitung) und erneut koppeln.", // MT_WZ_BT_TIP_RESET
        L"- War er schon gekoppelt, lösche die alte Kopplung mit Y.", // MT_WZ_BT_TIP_OLD
        L"ALTE LÖSCHEN", // MT_WZ_BT_OLD
        L"WLAN ist aus. Eingeschaltet nutzt AnyLink einen passenden USB-WLAN-Adapter als Netzwerk der Konsole. Wirkt nach einem Neustart und ist im WLAN-Bildschirm wieder abschaltbar.", // MT_WZ_W_OFF
        L"WLAN EINSCHALTEN", // MT_WZ_W_ENABLE
        L"WLAN ist eingeschaltet. Starte die Konsole neu und öffne den Assistenten erneut.", // MT_WZ_W_RESTART
        L"Kein passender USB-WLAN-Adapter gefunden. Das interne WLAN der Konsole steuert AnyLink nicht: es wird in den Xbox-360-Einstellungen eingerichtet.", // MT_WZ_W_NO_ADAPTER
        L"Kein Treiber funktionierte. Adapter neu einstecken oder Konsole neu starten. Der Treiber lässt sich auch im WLAN-Bildschirm wählen (Y).", // MT_WZ_W_NO_DRIVER
        L"Die Firmware des Adapters fehlt oder ist beschädigt. Installiere sie unter Einstellungen > Firmware und stecke den Adapter neu ein.", // MT_WZ_W_FW
        L"Der Adapter antwortet nicht. Stecke ihn neu ein.", // MT_WZ_W_ERROR
        L"Der Konsole fehlt Speicher. AnyLink versucht es selbst erneut; das Spiel zu beenden hilft.", // MT_WZ_W_MEMORY
        L"Der Adapter startet. Warte ein paar Sekunden.", // MT_WZ_W_STARTING
        L"Adapter %04X:%04X bereit, Treiber %s, Firmware geladen.", // MT_WZ_W_READY
        L"Mit angeschlossenem Netzwerkkabel nutzt die Konsole das Kabel. WLAN wird ohne Kabel verwendet.", // MT_WZ_W_PREFER_CABLE
        L"WLAN hat Vorrang vor dem Netzwerkkabel (net_prefer=wifi in config.ini).", // MT_WZ_W_PREFER_WIFI
        L"WLAN-MENÜ", // MT_WZ_W_SCREEN
        L"Wähle dein Netzwerk und drücke A.", // MT_WZ_W_PICK
        L"Netzwerk: %s", // MT_WZ_W_JOINING
        L"Im Netzwerk. Prüfe Adresse (DHCP), Namen (DNS) und Internet.", // MT_WZ_W_TESTING
        L"Verbunden, Internet funktioniert. Das Netzwerk ist gespeichert.", // MT_WZ_W_OK
        L"Im Netzwerk, aber die Konsole nutzt das Kabel; Internet über WLAN wurde nicht geprüft. Kabel abziehen und X drücken.", // MT_WZ_W_CABLE
        L"Adresse vorhanden, aber der Namensserver (DNS) antwortet nicht. Prüfe das Internet am Router und die DNS-Einstellung der Konsole.", // MT_WZ_W_DNS
        L"DNS antwortet, der Testserver aber nicht. Das Internet kann trotzdem gehen: der Server kann ausgefallen oder in deinem Netz gesperrt sein.", // MT_WZ_W_NOREPLY
        L"Das Netzwerk hat eine andere Seite geliefert. Vielleicht ist eine Anmeldung im Browser nötig, was die Konsole nicht kann.", // MT_WZ_W_PORTAL
        L"Das Passwort scheint falsch zu sein. Drücke A, um es neu einzugeben.", // MT_WZ_W_KEY
        L"Das Signal ist zu schwach oder das Netz antwortet nicht mehr. Adapter oder Router näher stellen.", // MT_WZ_W_SIGNAL
        L"Der Router hat die Verbindung abgelehnt (Code %u). Prüfe Filter und Gerätelimit.", // MT_WZ_W_REJECTED
        L"Im Netzwerk, aber der Router gab keine Adresse (DHCP). Router neu starten oder Gerätelimit prüfen.", // MT_WZ_W_DHCP
        L"Der Adapter funktioniert nicht mehr oder wurde abgezogen.", // MT_WZ_W_LOST
        L"Die Verbindung wurde nicht rechtzeitig aufgebaut. Versuche es näher am Router.", // MT_WZ_W_TIMEOUT
        L"NETZ BEHALTEN", // MT_WZ_W_KEEP
        L"VERWERFEN", // MT_WZ_W_DISCARD
        L"SICHERN UND WIEDERHERSTELLEN", // MT_BK_TITLE
        L"Speichere deine AnyLink-Einstellungen in einer Datei und stelle sie später wieder her, hier oder auf einer anderen Konsole.", // MT_BK_INTRO
        L"SICHERUNG ERSTELLEN", // MT_BK_NEW
        L"SICHERUNG EINSPIELEN", // MT_BK_RESTORE
        L"Eine Wiederherstellung wartet auf den Neustart der Konsole. Änderungen davor können verloren gehen.", // MT_BK_PENDING
        L"WARTENDE WIEDERHERSTELLUNG LÖSCHEN", // MT_BK_DROP
        L"Speichern auf", // MT_BK_WHERE
        L"Passwörter und Kopplungen", // MT_BK_SECRETS
        L"WLAN-Passwörter und Controller-Kopplungen werden NICHT gespeichert. Die Namen deiner Netze und Controller schon.", // MT_BK_NO_SECRETS
        L"Passwörter und Kopplungen werden mit einem Satz verschlüsselt, den du wählst. Vergisst du ihn, kann sie niemand retten.", // MT_BK_WITH_SECRETS
        L"ERSTELLEN", // MT_BK_CREATE
        L"SATZ DER SICHERUNG", // MT_BK_PHRASE
        L"SATZ NOCH EINMAL EINGEBEN", // MT_BK_PHRASE_AGAIN
        L"Mindestens 8 Zeichen. Mehrere beliebige Wörter sind besser als ein kurzes Passwort.", // MT_BK_PHRASE_HINT
        L"Der Satz braucht mindestens 8 Zeichen.", // MT_BK_PHRASE_SHORT
        L"Die beiden Sätze sind verschieden. Es wurde nichts gespeichert.", // MT_BK_PHRASE_DIFF
        L"Läuft. Laufwerk nicht entfernen.", // MT_BK_WORKING
        L"Sicherung gespeichert in:", // MT_BK_DONE
        L"Sie enthält weder Passwörter noch Kopplungen.", // MT_BK_DONE_PLAIN
        L"Passwörter und Kopplungen sind verschlüsselt. Bewahre den Satz auf: AnyLink speichert ihn nicht.", // MT_BK_DONE_SEALED
        L"Zeilen, die AnyLink nicht kennt und weglässt, falls sie privat sind: %u", // MT_BK_OMITTED
        L"Unbekannte Zeilen, wenn möglich nur im verschlüsselten Teil gespeichert: %u", // MT_BK_OMITTED_SEALED
        L"Keine Sicherungen. AnyLink sucht sie in %s auf jedem Laufwerk.", // MT_BK_EMPTY
        L"Wähle eine Sicherung. Die mit (auto) entstanden vor einer Wiederherstellung.", // MT_BK_PICK
        L"auto", // MT_BK_AUTO
        L"Sie enthält weder Passwörter noch Kopplungen. Deine jetzigen bleiben.", // MT_BK_HAS_PLAIN
        L"Sie enthält verschlüsselte Passwörter und Kopplungen. Ohne den Satz geht nur der Rest.", // MT_BK_HAS_SEALED
        L"Gekoppelte Geräte: %s", // MT_BK_PADS
        L"Einstellungen", // MT_BK_I_SETTINGS
        L"WLAN-Netze", // MT_BK_I_WIFI
        L"Spielprofile", // MT_BK_I_PROFILES
        L"Controller-Belegungen", // MT_BK_I_MAPPINGS
        L"Bluetooth-Kopplungen", // MT_BK_I_PAIRING
        L"SATZ EINGEBEN", // MT_BK_ENTER_PHRASE
        L"AKTIVIERTES WIEDERHERSTELLEN", // MT_BK_APPLY
        L"Aktiviere mindestens einen Teil.", // MT_BK_NONE_MARKED
        L"Von einem neueren AnyLink erstellt. Manches wirkt hier vielleicht nicht.", // MT_BK_W_NEWER
        L"Enthält Unbekanntes. Unbekannte Einstellungen bleiben, wie sie sind; unbekannte Dateien werden übersprungen.", // MT_BK_W_UNKNOWN
        L"Konsolentyp oder Dashboard sind anders. Die Werte dieser Konsole bleiben.", // MT_BK_W_CONSOLE
        L"Die Kopplungen stammen von einem anderen Bluetooth-Adapter. Diese Controller musst du neu koppeln.", // MT_BK_W_ADAPTER
        L"Netze, die ihr Passwort erneut brauchen: %u", // MT_BK_W_NO_KEY
        L"Nicht alles passt. Vorhandenes bleibt, einiges wird ausgelassen.", // MT_BK_W_FULL
        L"Zuerst werden deine jetzigen Einstellungen auf dem AnyLink-Laufwerk gesichert. Übernommen wird beim Neustart: Bis dahin ändert sich nichts, und was du jetzt änderst, kann verloren gehen.", // MT_BK_CONFIRM
        L"Diese Kopie enthält keine Passwörter oder Kopplungen. Sie werden nicht gelöscht.", // MT_BK_CONFIRM_PLAIN
        L"In dieser Kopie sind Passwörter und Kopplungen mit demselben Satz verschlüsselt.", // MT_BK_CONFIRM_SEALED
        L"EINSPIELEN", // MT_BK_PREPARE
        L"Fertig. Starte die Konsole neu, um es zu übernehmen. Stimmt danach etwas nicht, spiele die Sicherung mit (auto) ein.", // MT_BK_READY
        L"SPÄTER", // MT_BK_LATER
        L"LÖSCHEN", // MT_BK_REMOVE
        L"Abgebrochen. Es wurde nichts geändert.", // MT_BK_E_CANCEL
        L"Alles ist schon gleich. Es gibt nichts wiederherzustellen.", // MT_BK_E_NOTHING
        L"Die jetzigen AnyLink-Einstellungen waren nicht lesbar. Es wurde nichts geändert.", // MT_BK_E_READ
        L"Das Laufwerk fehlt oder lässt kein Schreiben zu. Prüfe es und versuche es erneut.", // MT_BK_E_DRIVE
        L"Auf dem Laufwerk ist zu wenig Platz. Es wurde nichts geändert.", // MT_BK_E_SPACE
        L"Schreiben fehlgeschlagen. Das Laufwerk ist evtl. voll, geschützt oder entfernt. Deine Einstellungen sind unverändert.", // MT_BK_E_WRITE
        L"Die Konsole lieferte keine Zufallszahlen. Es wurde nichts verschlüsselt oder gespeichert.", // MT_BK_E_RANDOM
        L"Das ist zu groß für eine Sicherung.", // MT_BK_E_BIG
        L"Der Satz ist falsch oder der verschlüsselte Teil wurde verändert. Daraus wurde nichts übernommen.", // MT_BK_E_PHRASE
        L"Diese Sicherung ist beschädigt. Es wurde nichts geändert.", // MT_BK_E_DAMAGED
        L"Diese Sicherung braucht ein neueres AnyLink. Aktualisiere und versuche es erneut.", // MT_BK_E_NEWER
        L"Diese Datei ist keine AnyLink-Sicherung.", // MT_BK_E_OTHER
        L"AnyLink wird gerade installiert oder aktualisiert. Beende das zuerst und versuche es erneut.", // MT_BK_E_BUSY
        L"Internet vom Handy über USB", // MT_TETHER
        L"Nutzt die Daten oder das WLAN eines Android-Handys. USB-Tethering am Handy einschalten, wenn die Konsole schon läuft. Experimentell.", // MT_TETHER_HINT
        L"Konsole neu starten, damit es gilt. Nicht im abgesicherten Modus oder Cloud-Modus.", // MT_TETHER_RESTART
        L"Kein Handy. Anschließen und USB-Tethering einschalten.", // MT_TETHER_NONE
        L"Handy gefunden, startet...", // MT_TETHER_STARTING
        L"Über das Handy verbunden.", // MT_TETHER_CONNECTED
        L"Das Handy antwortet, meldet aber keine Verbindung.", // MT_TETHER_NO_DATA
        L"WLAN ist in Betrieb und hat Vorrang.", // MT_TETHER_WAIT_WIFI
        L"Das Handy ist nicht gestartet. USB-Tethering aus- und wieder einschalten.", // MT_TETHER_ERROR
        L"Zu wenig Speicher. Neuer Versuch automatisch.", // MT_TETHER_LOW_MEMORY
        L"Auf dieser Konsole oder bei diesem Start nicht verfügbar.", // MT_TETHER_UNAVAILABLE
        L"NEUES GERÄT, NICHT IN DEN TABELLEN", // MT_NEWDEV
        L"Dieser Start: normal.", // MT_CG_NOW_NORMAL
        L"Dieser Start: Cloud-Modus", // MT_CG_NOW_CLOUD
        L"Cloud-Modus", // MT_CG_MODE
        L"EINMAL", // MT_CG_ONCE
        L"IMMER", // MT_CG_ALWAYS
        L"AnyLink läuft vollständig, aber Spiele von GodStix und NexusPlay starten vielleicht nicht oder frieren die Konsole ein.", // MT_CG_H_OFF
        L"Der nächste Start ist zum Spielen in der Cloud. Der Start danach ist von selbst wieder normal.", // MT_CG_H_ONCE
        L"Jeder Start ist zum Spielen in der Cloud, bis du es hier änderst.", // MT_CG_H_ALWAYS
        L"Im Cloud-Modus gibt es keinen Spielton über Bluetooth- oder USB-Kopfhörer, kein AmpJack, kein USB-WLAN und kein Guide-Panel. Andere Controller als Xbox erreichen das Spiel nicht.", // MT_CG_LOSES
        L"Änderungen gelten ab dem nächsten Start. Kehre nach einem Cloud-Spiel nicht zum Dashboard zurück, sondern schalte die Konsole ganz aus. Das Beenden kann im roten Ring enden.", // MT_CG_AFTER
        L"Test: zusätzlich starten", // MT_CG_TEST
        L"NICHTS", // MT_CG_T_NONE
        L"USB-PATCHES", // MT_CG_T_KERNEL
        L"CONTROLLER", // MT_CG_T_PADS
        L"GUIDE-PANEL", // MT_CG_T_GUIDE
        L"Zum Spielen auf NICHTS lassen. So findest du heraus, welcher Teil von AnyLink stört: Der Cloud-Modus startet zusätzlich mit diesem Teil. Startet das Spiel nicht oder friert die Konsole ein, schalte sie aus und notiere den Teil.", // MT_CG_TEST_HELP
        L"VERBINDE", // MT_BT_ST_CONNECTING
        L"TRENNE", // MT_BT_ST_CLOSING
        L"FEHLER", // MT_BT_ST_FAILED
        L"Taste am Controller drücken", // MT_BT_PRESS_PAD
        L"BILDFORMAT", // MT_CFG_SCREEN_SHAPE
        L"TEXTGRÖSSE", // MT_CFG_TEXT_SIZE
        L"NORMAL", // MT_TEXT_NORMAL
        L"GROSS", // MT_TEXT_LARGE
        L"Ist das Bild in Ordnung? Ohne Bestätigung gilt in %u s wieder die alte Einstellung.", // MT_SCREEN_ASK
        L"BEHALTEN", // MT_SCREEN_KEEP
        L"VORHERIGE BILDEINSTELLUNG WIEDERHERGESTELLT", // MT_SCREEN_REVERTED
        L"GERÄTE NEU STARTEN", // MT_DV_TITLE
        L"ALLE", // MT_DV_ALL
        L"USB-AUDIO", // MT_DV_AUDIO
        L"USB-CONTROLLER", // MT_DV_PADS
        L"WARTEN", // MT_DV_WAIT
        L"KEINS", // MT_DV_ABSENT
        L"BEREIT", // MT_DV_READY
        L"GETEILT", // MT_DV_SHARED
        L"KEINE ANTWORT", // MT_DV_NO_ANSWER
        L"Startet die USB-Geräte neu, die AnyLink 360 steuert, ohne sie abzuziehen. USB-Sticks, Hubs sowie Xbox-360- und Xbox-One-Controller bleiben unberührt.", // MT_DV_HELP
        L"Ein Gerät kam nicht zurück. Die Konsole kann den Strom eines USB-Ports nicht abschalten: Konsole ausschalten, Gerät 10 Sekunden abziehen, wieder einstecken und einschalten.", // MT_DV_POWER
        L"Jetzt neu starten? Ton, Netzwerk oder Controller können bis zu einer halben Minute ausfallen. Sie kommen von selbst zurück.", // MT_DV_ASK
        L"Der Controller, den du benutzt, hängt davon ab und wird getrennt. Kommt er nicht zurück, drücke seine Taste.", // MT_DV_ASK_PAD
        L"NEIN", // MT_DV_NO
        L"JA", // MT_DV_YES
        L"Neustart läuft. Du kannst diesen Bildschirm verlassen, er endet von selbst.", // MT_DV_RUNNING
        L"Im Cloud-Modus und während eines Cloud-Spiels nicht möglich.", // MT_DV_CLOUD
        L"Ein Update wird geladen oder kopiert. Versuche es danach erneut.", // MT_DV_UPDATE
        L"Die Konsole startet noch. Versuche es in ein paar Sekunden erneut.", // MT_DV_BOOT
        L"GETEILT: Ein Teil dieses Geräts gehört nicht zu AnyLink 360, zum Beispiel ein USB-Stick. Es wurde nicht berührt.", // MT_DV_SHARED_HELP
        L"Geräte werden geschlossen. Die Konsole startet jetzt neu.", // MT_DV_CLOSING
        L"MANAGER-TÖNE", // MT_CFG_SOUNDS
        L"LAUTSTÄRKE DER TÖNE", // MT_CFG_SOUND_VOLUME
        L"KONSOLEN-PLUGINS", // MT_PL_TITLE
        L"GELADEN", // MT_PL_LOADED
        L"DEAKTIVIERT", // MT_PL_OFF
        L"DATEI FEHLT", // MT_PL_MISSING
        L"%s liest diese Datei beim Start.", // MT_PL_READS
        L"Nicht benutzt: %s wird zuerst gelesen.", // MT_PL_SHADOW
        L"Auf Festplatte, USB und Speichereinheiten gibt es keine launch.ini oder pploader.ini. Liegt sie auf einem USB-Stick, schließe ihn an und öffne diese Seite erneut.", // MT_PL_NONE
        L"A deaktiviert das gewählte Plugin oder aktiviert es wieder. Die Datei wird nicht gelöscht.", // MT_PL_HELP
        L"Dieses Plugin deaktivieren? Es bleibt in der Liste und lässt sich wieder aktivieren. Eine Kopie der ini wird als .anylink.bak gesichert. Gilt nach dem Neustart.", // MT_PL_ASK_OFF
        L"Dieses Plugin wieder aktivieren? Es kommt in seinen Slot oder in den ersten freien. Gilt nach dem Neustart.", // MT_PL_ASK_ON
        L"Das ist AnyLink. Nach dem Neustart gehen seine Controller, Bluetooth und Netzwerk nicht mehr: Halte einen Xbox-360-Controller bereit. Zum Aktivieren öffne diesen Manager und diese Seite.", // MT_PL_ASK_SELF
        L"JA, DEAKTIVIEREN", // MT_PL_YES_OFF
        L"JA, AKTIVIEREN", // MT_PL_YES_ON
        L"Gespeichert. Gilt nach dem Neustart der Konsole.", // MT_PL_DONE
        L"Bei ABadAvatar oder XeUnshackle den Exploit nach dem Neustart erneut ausführen.", // MT_PL_RERUN
        L"Diese launch.ini liegt im Flash-Speicher der Konsole, dort schreibt AnyLink nicht. Ändere sie mit DashLaunch.", // MT_PL_FLASH
        L"Die Datei wurde seit dem Lesen geändert. Nichts wurde angefasst; prüfe die Liste und wiederhole.", // MT_PL_E_CHANGED
        L"Alle 5 Slots sind belegt. Deaktiviere zuerst ein anderes Plugin.", // MT_PL_E_FULL
        L"Diese ini lässt sich nicht sicher lesen oder ändern: beschädigt, UTF-16 oder größer als 16 KB. Nichts wurde angefasst.", // MT_PL_E_READ
        L"Die Änderung konnte nicht gespeichert werden. Prüfe freien Platz und Schreibschutz des Laufwerks.", // MT_PL_E_WRITE
        L"Das Konsolendatum stimmt nicht (z. B. 2005). Drücke Y im Geschwindigkeitstest zum Synchronisieren.", // MT_M_TLS_CLOCK_BAD
        L"UHR SYNCHR.", // MT_CLOCK_SYNC_BTN
        L"UHR SYNCHR...", // MT_CLOCK_SYNCING
        L"UHR SYNCHRONISIERT", // MT_CLOCK_SYNC_OK
        L"UHR-SYNCHR. FEHLER", // MT_CLOCK_SYNC_FAIL
        L"DASHBOARD BEIM BEENDEN", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- ZH (chino simplificado)
    {
        L"蓝牙", // MT_HUB_BT
        L"蓝牙音频", // MT_HUB_AUDIO_BT
        L"USB 音频", // MT_HUB_AUDIO_USB
        L"手柄与外设", // MT_HUB_CONTROLS
        L"诊断", // MT_HUB_DIAG
        L"设置", // MT_HUB_CONFIG
        L"语言", // MT_LANGUAGE
        L"USB HID 捕获", // MT_CTRL_CAPTURE
        L"电量", // MT_CTRL_BATTERY
        L"虚拟 XINPUT 手柄", // MT_CTRL_VIRTUAL
        L"通用 HID（实验）", // MT_CTRL_GENERIC
        L"键盘 / 鼠标", // MT_CTRL_KBM
        L"手柄测试 / 振动", // MT_CTRL_TEST
        L"按键映射", // MT_CTRL_REMAP
        L"开", // MT_ON
        L"关", // MT_OFF
        L"自动", // MT_DEFAULT
        L"无", // MT_NONE
        L"已启用", // MT_ENABLED
        L"已禁用", // MT_DISABLED
        L"未报告", // MT_NO_REPORT
        L"有线", // MT_WIRED
        L"按键映射", // MT_REMAP_TITLE
        L"请按下要分配的按键...", // MT_REMAP_WAIT
        L"已分配", // MT_REMAP_DONE
        L"未检测到按键（超时）", // MT_REMAP_TIMEOUT
        L"恢复为自动", // MT_REMAP_RESET
        L"选择", // MT_PROMPT_SELECT
        L"返回", // MT_PROMPT_BACK
        L"更改", // MT_PROMPT_CHANGE
        L"忘记蓝牙设备", // MT_PROMPT_FORGET
        L"捕获", // MT_PROMPT_CAPTURE
        L"重置", // MT_PROMPT_RESET
        L"设置已保存", // MT_TOAST_SAVED
        L"请重新连接设备", // MT_TOAST_REPLUG
        L"映射已重置", // MT_TOAST_RESET
        L"HID 捕获已关闭。请在第 1 行启用并重新连接。", // MT_CAPTURE_OFF
        L"未连接 HID 手柄（USB / 蓝牙）", // MT_NO_HID
        L"蓝牙 A2DP / HFP 与音频控制", // MT_HUB_SUBTITLE
        L"退出", // MT_EXIT
        L"[按 A]", // MT_PRESS_A
        L"就绪", // MT_READY
        L"启动中", // MT_INIT
        L"等待中", // MT_WAITING
        L"使用中", // MT_ACTIVE
        L"空闲", // MT_FREE
        L"已连接", // MT_CONNECTED
        L"不可用", // MT_UNAVAILABLE
        L"插件运行中：AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"警告：未找到插件 AnyLink360.xex", // MT_PLUGIN_NOT_FOUND
        L"插件已在磁盘上 - 请重启主机", // MT_PLUGIN_ON_DISK
        L"请在 DASHLAUNCH (launch.ini) 中加载 AnyLink360.xex", // MT_PLUGIN_MISSING_HINT
        L"按 (A) 重试，按 (B) 返回", // MT_PLUGIN_RETRY_HINT
        L"搜索蓝牙设备", // MT_BT_SCAN
        L"停止蓝牙搜索", // MT_BT_STOP_SCAN
        L"[搜索中...]", // MT_BT_SCANNING
        L"断开设备", // MT_BT_DISCONNECT
        L"忘记已保存的设备", // MT_BT_FORGET
        L"连接", // MT_PROMPT_CONNECT
        L"断开", // MT_PROMPT_DISCONNECT
        L"左右声道输出与 HFP 麦克风输入", // MT_AUDIO_HDR
        L"蓝牙音量", // MT_AUDIO_VOL
        L"静音", // MT_AUDIO_MUTE
        L"A2DP / HFP 模式", // MT_AUDIO_PROFILE
        L"440 HZ 测试音", // MT_AUDIO_TONE
        L"保存 CONFIG.INI", // MT_AUDIO_SAVE
        L"USB 设备", // MT_USB_DEVICE
        L"USB 声道", // MT_USB_CHANNELS
        L"USB 音量", // MT_USB_VOL
        L"USB 静音", // MT_USB_MUTE
        L"输出线路", // MT_USB_OUTPUT
        L"测试声道", // MT_USB_TEST
        L"刷新日志", // MT_DIAG_REFRESH
        L"AnyLink360.log 的最新内容：", // MT_DIAG_LOG_HDR
        L"保存设置", // MT_CFG_SAVE
        L"重新连接上一个蓝牙设备", // MT_CFG_RECONNECT
        L"忘记已保存的蓝牙设备", // MT_CFG_FORGET
        L"检查 IPC", // MT_CFG_IPC
        L"主题 / 颜色", // MT_THEME
        L"退出到主界面", // MT_CFG_EXIT
        L"绿色", // MT_THEME_GREEN
        L"蓝色", // MT_THEME_BLUE
        L"红色", // MT_THEME_RED
        L"橙色", // MT_THEME_ORANGE
        L"紫色", // MT_THEME_PURPLE
        L"手柄测试与振动", // MT_TESTER_TITLE
        L"按住 X：振动  |  按住 Y：清除最小/最大值  |  按住 B：返回", // MT_TESTER_HOLD_HINT
        L"正在振动所选玩家的手柄（0.7 秒）", // MT_TESTER_VIB_TOAST
        L"此端口没有手柄", // MT_TESTER_NO_PAD
        L"A = 捕获 | 左/右 = 更改 | X = 重置", // MT_REMAP_HINT
        L"断开蓝牙手柄", // MT_CTRL_DISCONNECT_PADS
        L"重置按键映射", // MT_CTRL_RESET_REMAP
        L"恢复出厂设置（全部 + 蓝牙）", // MT_CFG_FACTORY_RESET
        L"正在断开蓝牙手柄...", // MT_TOAST_PADS_DISCONNECTED
        L"再按一次 A 确认恢复出厂设置", // MT_TOAST_FACTORY_CONFIRM
        L"已恢复出厂设置 - 所有蓝牙设备已忘记", // MT_TOAST_FACTORY_DONE
        L"断开手柄", // MT_PROMPT_DISC_PADS
        L"设备已忘记并删除", // MT_TOAST_FORGOTTEN
        L"无法忘记设备", // MT_TOAST_FORGET_FAIL
        L"已忘记保存的设备（配置已清理）", // MT_TOAST_FORGOTTEN_CONFIG
        L"忘记设备时出错", // MT_TOAST_FORGET_CONFIG_FAIL
        L"正在断开蓝牙设备...", // MT_TOAST_DISCONNECTING
        L"正在停止蓝牙搜索...", // MT_TOAST_STOP_SCAN
        L"正在搜索设备...", // MT_TOAST_SCANNING
        L"蓝牙适配器未就绪", // MT_TOAST_ADAPTER_NOT_READY
        L"正在断开当前连接...", // MT_TOAST_DISCONNECTING_LINK
        L"正在建立 ACL/AVDTP 连接...", // MT_TOAST_CONNECTING_LINK
        L"无法开始连接", // MT_TOAST_CONNECT_FAIL
        L"音频已静音", // MT_TOAST_AUDIO_MUTED
        L"音频已取消静音", // MT_TOAST_AUDIO_UNMUTED
        L"聊天模式：HFP + 麦克风（8KHZ SCO）", // MT_TOAST_PROFILE_CHAT
        L"游戏模式：A2DP 立体声（48KHZ）", // MT_TOAST_PROFILE_GAME
        L"440HZ 测试音已开启", // MT_TOAST_TONE_ON
        L"440HZ 测试音已关闭", // MT_TOAST_TONE_OFF
        L"音频和模式已保存到 config.ini", // MT_TOAST_AUDIO_SAVED
        L"USB 音频：请使用 UAC1 DAC/耳机并重新连接", // MT_TOAST_USB_DAC_HINT
        L"USB 音频已静音", // MT_TOAST_USB_MUTED
        L"USB 音频已取消静音", // MT_TOAST_USB_UNMUTED
        L"正在测试 USB 声道（每个 600 毫秒）...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI 已保存（蓝牙 + USB）", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"HID 捕获已启用：请重新连接手柄", // MT_TOAST_HID_ON
        L"HID 捕获已禁用", // MT_TOAST_HID_OFF
        L"虚拟 XINPUT 手柄已启用", // MT_TOAST_PAD_ON
        L"虚拟 XINPUT 手柄已禁用", // MT_TOAST_PAD_OFF
        L"通用 HID 已开启：请重新连接手柄", // MT_TOAST_GENERIC_ON
        L"通用 HID 已关闭", // MT_TOAST_GENERIC_OFF
        L"键盘/鼠标 HID 已开启：请重新连接（实验）", // MT_TOAST_KBM_ON
        L"键盘/鼠标 HID 已关闭", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG 已更新", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI 已保存", // MT_TOAST_CONFIG_SAVED
        L"正在重新连接上一个设备...", // MT_TOAST_RECONNECTING
        L"CONFIG.INI 中没有以前的设备", // MT_TOAST_NO_PREV
        L"IPC v3.1 运行中（AnyLink360.xex）", // MT_TOAST_IPC_ACTIVE
        L"未检测到插件", // MT_TOAST_PLUGIN_MISSING
        L"已连接（正在启动...）  %04X:%04X", // MT_DEV_INIT_FORMAT
        L"未检测到 - 请连接 UAC1 DAC/耳机", // MT_DEV_NOT_DETECTED
        L"没有错误", // MT_NO_ERRORS
        L"[没有手柄]", // MT_PAD_NONE
        L"手柄", // MT_TAG_PAD
        L"键盘", // MT_TAG_KEYBOARD
        L"鼠标", // MT_TAG_MOUSE
        L"[音频] ", // MT_TAG_AUDIO
        L"正在连接 ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL 已连接", // MT_STATE_ACL_CONNECTED
        L"A2DP 音频使用中", // MT_STATUS_A2DP_ACTIVE
        L"连接错误", // MT_STATUS_LINK_ERROR
        L"自动 USB>蓝牙", // MT_ROUTE_AUTO_USB_BT
        L"仅蓝牙", // MT_ROUTE_BT_ONLY
        L"仅 USB", // MT_ROUTE_USB_ONLY
        L"USB 音频已禁用（config.ini 中 usb_audio_enabled=0）", // MT_USB_AUDIO_DISABLED
        L"在 Apps\\AnyLink 360 中未找到 AnyLink360.log", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u 个设备", // MT_DEVICES_FORMAT
        L"引导映射（向导）", // MT_REMAP_WIZARD
        L"交换 A / B", // MT_REMAP_SWAP_AB
        L"引导映射已开始", // MT_WIZ_START
        L"已跳过此步", // MT_WIZ_SKIP
        L"引导映射完成", // MT_WIZ_DONE
        L"X = 立即跳过", // MT_WIZ_SKIP_NOW
        L"剩余 %u 秒", // MT_WIZ_SECONDS
        L"左摇杆：向右推", // MT_AXIS_LX
        L"左摇杆：向上推", // MT_AXIS_LY
        L"右摇杆：向右推", // MT_AXIS_RX
        L"右摇杆：向上推", // MT_AXIS_RY
        L"A / B 已交换", // MT_TOAST_SWAP_AB_ON
        L"A / B 已恢复", // MT_TOAST_SWAP_AB_OFF
        L"引导映射已取消", // MT_WIZ_CANCELLED
        L"等待中", // MT_STATE_IDLE
        L"正在打开 L2CAP...", // MT_STATE_OPENING_L2CAP
        L"正在协商 AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"HFP/SCO 语音使用中", // MT_STATE_HFP_ACTIVE
        L"未知", // MT_STATE_UNKNOWN
        L"适配器：%s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"音量/静音/模式", // MT_CFG_SAVE_HINT
        L"[启动中]", // MT_STATE_STARTING
        L"居中", // MT_STATE_NEUTRAL
        L"复合设备", // MT_TAG_COMPOSITE
        L"高级模式", // MT_ADVANCED_MODE
        L"高级模式已开启", // MT_ADVANCED_ON
        L"高级模式已关闭", // MT_ADVANCED_OFF
        L"请连接手柄（USB / 蓝牙）", // MT_CONNECT_PAD_HINT
        L"键盘与鼠标", // MT_KBM_TITLE
        L"启用键盘 / 鼠标", // MT_KBM_ENABLE
        L"鼠标灵敏度", // MT_KBM_SENS
        L"鼠标死区", // MT_KBM_DEAD
        L"反转鼠标 Y 轴", // MT_KBM_INVERT
        L"键盘映射", // MT_KBM_REMAP_KEYS
        L"鼠标映射", // MT_KBM_REMAP_MOUSE
        L"重置键盘 / 鼠标", // MT_KBM_RESET
        L"请按一个键...", // MT_KBM_PRESS_KEY
        L"请按一个鼠标键...", // MT_KBM_PRESS_MOUSE
        L"键盘/鼠标映射已开启（如有需要请重新连接）", // MT_KBM_MAP_ON
        L"键盘/鼠标映射已关闭", // MT_KBM_MAP_OFF
        L"摇杆测试", // MT_ANALOG_TITLE
        L"左摇杆", // MT_ANALOG_LEFT
        L"右摇杆", // MT_ANALOG_RIGHT
        L"请移动摇杆和扳机", // MT_ANALOG_HINT
        L"死区", // MT_ANALOG_DZ
        L"内", // MT_ANALOG_INSIDE
        L"外", // MT_ANALOG_OUTSIDE
        L"跟随圆点（转圈测试）", // MT_ANALOG_FOLLOW
        L"手柄外观", // MT_LAYOUTS_TITLE
        L"左/右或 A：更换外观", // MT_LAYOUTS_HINT
        L"已跳过此按键（关）", // MT_REMAP_TARGET_OFF
        L"已重置此按键（自动）", // MT_REMAP_TARGET_AUTO
        L"已删除例外", // MT_EXC_REMOVED
        L"已排除此游戏（模拟关闭）", // MT_EXC_ADDED
        L"列表已更新", // MT_LIST_UPDATED
        L"按住 START+BACK 2 秒：取消  |  等待 8 秒：跳过", // MT_WIZ_HOLD_CANCEL
        L"DS4/PS5 USB 音频", // MT_DS4_AUDIO
        L"左摇杆 -> 十字键（HITBOX）", // MT_REMAP_LS_TO_DPAD
        L"左摇杆 -> 十字键已开启", // MT_TOAST_LS_DPAD_ON
        L"左摇杆 -> 十字键已关闭", // MT_TOAST_LS_DPAD_OFF
        L"安装向导 / 完整安装", // MT_INST_MENU_ITEM
        L"安装向导 v6.1", // MT_INST_TITLE
        L"1/5  选择语言", // MT_INST_STEP_LANG
        L"2/5  主机类型", // MT_INST_STEP_HACK
        L"3/5  来源与选项", // MT_INST_STEP_OPTS
        L"4/5  DASHLAUNCH 插槽", // MT_INST_STEP_SLOTS
        L"5/5  正在安装 ANYLINK 360", // MT_INST_STEP_RUN
        L"请选择语言以开始安装（立即生效）。", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini 在 Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini 在 Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  （实验）", // MT_INST_HACK_PP
        L"安装来源", // MT_INST_SRC
        L"GITHUB（在线）", // MT_INST_SRC_ONLINE
        L"本地文件（离线）", // MT_INST_SRC_LOCAL
        L"目标驱动器", // MT_INST_DRIVE
        L"启用 USB 以太网（1G / 100M）", // MT_INST_USB_ETH
        L"插件插槽", // MT_INST_SLOT_LABEL
        L"自动（第一个空闲插槽）", // MT_INST_SLOT_AUTO
        L"移除已标记的插件", // MT_INST_RM_CONFLICTS
        L"立即开始安装", // MT_INST_START_BTN
        L"下一步", // MT_INST_NEXT
        L"跳过并进入 MANAGER", // MT_INST_SKIP
        L"重启主机", // MT_INST_REBOOT
        L"重试", // MT_INST_RETRY
        L"打开 MANAGER", // MT_INST_OPEN_MGR
        L"自动检测", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3：AnyLink360.xex 和 launch.ini 安装在 Hdd1:。", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle：AnyLink360.xex 放在 Hdd1:，launch.ini 保存在 Usb0:\\launch.ini。", // MT_INST_TIP_XE
        L"Peer Pressure + pploader：AnyLink360.xex 和 pploader.ini 放在 Hdd1:\\PeerPressure\\ 中。", // MT_INST_TIP_PP
        L"检测到旧版 AnyLink -> 将替换为最新版本。", // MT_INST_OLD_FOUND
        L"发现冲突的插件：请向上移动并标记要移除的插件。", // MT_INST_CONFLICTS_FOUND
        L"GITHUB 上有可用更新", // MT_INST_UPD_TITLE
        L"AnyLink 360 有新版本。现在安装还是以后再说？", // MT_INST_UPD_BODY
        L"立即安装更新", // MT_INST_UPD_NOW
        L"暂时跳过", // MT_INST_UPD_SKIP
        L"空闲", // MT_INST_SLOT_FREE
        L"冲突", // MT_INST_SLOT_CONFLICT
        L"云游戏模式（GODSTIX/NEXUSPLAY）", // MT_CLOUD_MODE_LABEL
        L"需要重启", // MT_CLOUD_MODE_RESTART
        L"云游戏模式已开启。此模式下不能使用 AmpJack 和蓝牙音频。重启主机后生效。", // MT_CLOUD_MODE_ON
        L"云游戏模式已关闭。可以重新使用 AmpJack 和蓝牙音频。重启主机后生效。", // MT_CLOUD_MODE_OFF
        L"反转鼠标 X 轴", // MT_KBM_INVERT_X
        L"鼠标控制右摇杆", // MT_KBM_MOUSE_TO_STICK
        L"云游戏退出修复（实验）", // MT_CLOUD_EXIT_FIX_LABEL
        L"直接瞄准（MOUSEHOOK）", // MT_KBM_MOUSEHOOK
        L"请将 AnyLink360.xex 添加到 Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER 未加载 AnyLink360.xex - 请查看 manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"TITLE ID", // MT_MH_TITLE_ID
        L"视角", // MT_MH_CAMERA
        L"已找到视角", // MT_MH_CAMERA_MATCHED
        L"没有视角", // MT_MH_NO_CAMERA
        L"键鼠输入", // MT_MH_KBM_INPUT
        L"视角行数", // MT_MH_CAMERA_LINES
        L"上次使用", // MT_MH_LAST_USE
        L"刷新", // MT_MH_REFRESH
        L"状态已刷新", // MT_MH_REFRESHED
        L"设备报告", // MT_DEVREP_TITLE
        L"生成", // MT_DEVREP_GENERATE
        L"未发现设备", // MT_DEVREP_EMPTY
        L"捕获期间请按设备上的按键", // MT_DEVREP_HINT
        L"捕获中", // MT_DEVREP_CAPTURING
        L"正在写入报告", // MT_DEVREP_WRITING
        L"已保存", // MT_DEVREP_SAVED
        L"报告失败", // MT_DEVREP_ERROR
        L"未使用", // MT_DEVREP_UNUSED
        L"缺少固件", // MT_BT_FW_MISSING
        L"缺少 AIC8800 固件。请从 ANYLINK 安装包中安装", // MT_BT_FW_AIC_MISSING
        L"AIC8800 固件已损坏。如有 AnyLink\\firmware\\aic8800 请删除并重新安装", // MT_BT_FW_AIC_CORRUPT
        L"AIC8800 固件加载失败。请拔下适配器后重新插入", // MT_BT_FW_AIC_FAILED
        L"WI-FI：正在启动适配器", // MT_WIFI_STARTING
        L"WI-FI：缺少 AIC8800 固件。请从 ANYLINK 安装包中安装", // MT_WIFI_FW_MISSING
        L"WI-FI：AIC8800 固件已损坏。如有 AnyLink\\firmware\\aic8800 请删除并重新安装", // MT_WIFI_FW_CORRUPT
        L"WI-FI：适配器错误。请拔下后重新插入", // MT_WIFI_ERROR
        L"WI-FI：正在搜索网络", // MT_WIFI_SEARCHING
        L"WI-FI：没有已保存的网络。请在 WI-FI 菜单中选择", // MT_WIFI_NO_NETWORK
        L"WI-FI：正在连接", // MT_WIFI_CONNECTING
        L"WI-FI：密码错误。请在 WI-FI 菜单中打开该网络并更改密码", // MT_WIFI_WRONG_KEY
        L"WI-FI：已保存的网络不在范围内", // MT_WIFI_NOT_FOUND
        L"WI-FI：网络安全类型与保存的不一致或不受支持", // MT_WIFI_SECURITY
        L"WI-FI：连接中断，正在重试", // MT_WIFI_RETRYING
        L"WI-FI：已连接", // MT_WIFI_CONNECTED
        L"WI-FI：适配器文件缺失或损坏。请重新安装 ANYLINK 或重新复制 firmware 文件夹", // MT_WIFI_FW_REPAIR
        L"WI-FI：关", // MT_WIFI_OFF
        L"WI-FI：请选择网络。已保存的网络都不会自动连接", // MT_WIFI_PICK_NETWORK
        L"WI-FI：没有适用于此适配器的驱动。请换一个 USB 端口并重启主机", // MT_WIFI_NO_DRIVER
        L"WI-FI：内存不足，稍后会自动重试", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"适配器", // MT_WIFI_ADAPTER
        L"国家/地区", // MT_WIFI_COUNTRY
        L"已保存的网络", // MT_WIFI_SAVED_NETS
        L"搜索网络", // MT_WIFI_SCAN
        L"搜索中...", // MT_WIFI_SCANNING
        L"隐藏网络", // MT_WIFI_HIDDEN
        L"开放", // MT_WIFI_OPEN
        L"企业", // MT_WIFI_BUSINESS
        L"自动连接", // MT_WIFI_AUTOJOIN
        L"安全类型", // MT_WIFI_SECURITY_ROW
        L"更改密码", // MT_WIFI_CHANGE_PASS
        L"忘记此网络", // MT_WIFI_FORGET
        L"手动", // MT_WIFI_MANUAL
        L"信号", // MT_WIFI_SIGNAL
        L"WI-FI：没有适配器。请插入兼容的 USB WI-FI 适配器", // MT_WIFI_NO_ADAPTER
        L"重启主机以完成 WI-FI 的开启", // MT_WIFI_RESTART_ON
        L"未找到网络。请将适配器靠近路由器后重新搜索", // MT_WIFI_EMPTY
        L"还没有已保存的网络。请返回并从列表中选择", // MT_WIFI_EMPTY_SAVED
        L"当前运行的插件比此 MANAGER 旧，没有 WI-FI 菜单。请在设置中更新并重启主机", // MT_WIFI_OLD_PLUGIN
        L"所在国家/地区决定允许的信道和功率。选择自动最安全", // MT_WIFI_COUNTRY_HINT
        L"国家/地区已保存。重启主机后生效", // MT_WIFI_COUNTRY_SAVED
        L"搜索时连接会中断几秒", // MT_WIFI_SCAN_HINT
        L"网络已保存。正在连接...", // MT_WIFI_JOINING
        L"已忘记网络", // MT_WIFI_FORGOTTEN
        L"保存的密码将被删除。再按一次 A 确认", // MT_WIFI_FORGET_ASK
        L"密码无效：需要 8 到 63 个字母、数字或符号", // MT_WIFI_BAD_PASS
        L"名称无效：最多 32 个字符", // MT_WIFI_BAD_SSID
        L"无法打开主机键盘。请重试", // MT_WIFI_KB_FAIL
        L"网络数量已满。请先忘记一个", // MT_WIFI_FULL
        L"操作失败。请几秒后重试", // MT_WIFI_FAILED
        L"无法保存 wifi.ini。请检查驱动器的可用空间", // MT_WIFI_FILE_ERROR
        L"此适配器只有一个驱动：无需选择", // MT_WIFI_ONE_DRIVER
        L"该驱动已失败过。重启主机后可再次尝试", // MT_WIFI_DRIVER_TRIED
        L"此网络使用旧的安全类型（WEP、WPA 或 TKIP）。请将路由器设为 WPA2 或 WPA3", // MT_WIFI_B_OLD
        L"此网络要求 WPA3，而此适配器不支持。请在路由器上允许 WPA2", // MT_WIFI_B_WPA3
        L"此路由器使用早期的 WPA3（无 H2E）。请更新路由器或允许 WPA2", // MT_WIFI_B_H2E
        L"不支持此类网络。支持开放、WPA2 和 WPA3 家庭网络", // MT_WIFI_B_OTHER
        L"Wi-Fi 密码", // MT_WIFI_KB_PASS
        L"8 到 63 个字符", // MT_WIFI_KB_PASS_HINT
        L"8 到 63 个字符，没有密码则留空", // MT_WIFI_KB_PASS_OPEN
        L"网络名称", // MT_WIFI_KB_SSID
        L"与路由器上的名称完全一致，区分大小写", // MT_WIFI_KB_SSID_HINT
        L"直接瞄准灵敏度", // MT_MH_SENS
        L"直接瞄准反转 X 轴", // MT_MH_INVERT_X
        L"直接瞄准反转 Y 轴", // MT_MH_INVERT_Y
        L"状态", // MT_MH_STATUS
        L"水平 / 垂直角度", // MT_MH_ANGLES
        L"被拒绝的写入", // MT_MH_REJECTED
        L"上一个游戏", // MT_MH_LAST_GAME
        L"上一个游戏的水平 / 垂直角度", // MT_MH_LAST_ANGLES
        L"视角文件行数", // MT_MH_FILE
        L"从 Usb0:\\ 导入", // MT_MH_IMPORT_USB
        L"从 Hdd1:\\ 导入", // MT_MH_IMPORT_HDD
        L"新增 %u  无效 %u  重复 %u  空间不足 %u", // MT_MH_IMPORTED
        L"未找到文件", // MT_MH_NO_FILE
        L"没有视角行", // MT_MH_NO_LINES
        L"无法保存", // MT_MH_SAVE_FAIL
        L"视角使用中", // MT_MHR_OK
        L"没有游戏", // MT_MHR_NO_TITLE
        L"没有此游戏的数据", // MT_MHR_NO_LINE
        L"版本或时间戳不同", // MT_MHR_OTHER_BUILD
        L"无法读取可执行文件", // MT_MHR_IDENTITY
        L"无效的行", // MT_MHR_BAD_LINE
        L"地址被拒绝", // MT_MHR_ADDRESS
        L"指针不稳定", // MT_MHR_POINTER
        L"数值不合理", // MT_MHR_VALUE
        L"写入被阻止", // MT_MHR_WRITE
        L"键鼠未启用", // MT_MHR_KBM_OFF
        L"云游戏模式", // MT_MHR_CLOUD
        L"安全模式", // MT_MHR_SAFE
        L"方向盘 / 吉他 / 踏板", // MT_PERIPH_TITLE
        L"设备", // MT_PERIPH_DEVICE
        L"设备类型", // MT_PERIPH_TYPE
        L"手柄", // MT_PERIPH_GAMEPAD
        L"吉他", // MT_PERIPH_GUITAR
        L"鼓", // MT_PERIPH_DRUMS
        L"方向盘", // MT_PERIPH_WHEEL
        L"踏板", // MT_PERIPH_PEDALS
        L"保存范围", // MT_PERIPH_SCOPE
        L"所有游戏", // MT_PERIPH_ALL_GAMES
        L"转向", // MT_PERIPH_STEER
        L"油门", // MT_PERIPH_ACCEL
        L"刹车", // MT_PERIPH_BRAKE
        L"离合", // MT_PERIPH_CLUTCH
        L"离合输出", // MT_PERIPH_CLUTCH_OUT
        L"死区", // MT_PERIPH_DEADZONE
        L"转向灵敏度", // MT_PERIPH_SENS
        L"升档按键（RB）", // MT_PERIPH_GEAR_UP
        L"降档按键（LB）", // MT_PERIPH_GEAR_DOWN
        L"保存", // MT_PERIPH_SAVE
        L"删除配置", // MT_PERIPH_DELETE
        L"未连接 USB / 蓝牙手柄", // MT_PERIPH_NO_DEVICE
        L"请将方向盘回正或松开踏板，然后按 A", // MT_PERIPH_REST
        L"请向两侧打满方向，然后按 A", // MT_PERIPH_MOVE_STEER
        L"请将踏板踩到底，然后按 A", // MT_PERIPH_MOVE_PEDAL
        L"移动幅度不足", // MT_PERIPH_NO_MOVE
        L"配置已删除", // MT_PERIPH_DELETED
        L"未保存", // MT_PERIPH_UNSAVED
        L"已检测到", // MT_WLS_DETECTED
        L"缺少固件", // MT_WLS_FW_MISSING
        L"固件错误", // MT_WLS_FW_ERROR
        L"就绪", // MT_READY_WORD
        L"未连接", // MT_NOT_CONNECTED
        L"不可用（内核不是 17559）", // MT_ENET_UNSUPPORTED
        L"钩子冲突", // MT_ENET_HOOK
        L"等待适配器", // MT_ENET_WAITING
        L"正在启动", // MT_ENET_INIT
        L"无连接（没有网线）", // MT_ENET_LINKDOWN
        L"已连接", // MT_ENET_CONNECTED
        L"已禁用", // MT_ENET_DISABLED
        L"网速测试", // MT_SPEEDTEST
        L"插件未运行；已检查本地文件。", // MT_FW_LOCAL_ONLY
        L"插件已检测到标准路径的固件。", // MT_FW_PLUGIN_OK
        L"插件在该路径未检测到固件。", // MT_FW_PLUGIN_NO
        L"请等待当前操作完成。", // MT_WAIT_OPERATION
        L"DS4/DualSense USB 音频已开启（请重新插入手柄）。", // MT_DS4_ON
        L"DS4/DualSense USB 音频已关闭（默认）。", // MT_DS4_OFF
        L"重启主机以应用 USB 以太网", // MT_RESTART_USBETH
        L"取消", // MT_CANCEL
        L"检查插件", // MT_VERIFY_PLUGIN
        L"安装固件包", // MT_INSTALL_PACK
        L"重试", // MT_RETRY
        L"开始", // MT_START
        L"互联网速度测试", // MT_SPD_HEADER
        L"服务器", // MT_SPD_SERVER
        L"延迟（TCP）", // MT_SPD_PING
        L"下载（HTTPS）", // MT_SPD_DOWNLOAD
        L"正在测量延迟...", // MT_SPD_MEAS_PING
        L"正在测量下载...", // MT_SPD_MEAS_DL
        L"已完成", // MT_SPD_COMPLETED
        L"已取消", // MT_SPD_CANCELLED
        L"错误", // MT_ERROR_WORD
        L"样本", // MT_SPD_SAMPLES
        L"最近", // MT_SPD_LAST
        L"已下载", // MT_SPD_DOWNLOADED
        L"进度", // MT_PROGRESS
        L"平均", // MT_SPD_AVERAGE
        L"按 A 开始测试。", // MT_SPD_PRESS_A
        L"重启", // MT_RESTART_WORD
        L"正在重启", // MT_RESTARTING
        L"按游戏设置模拟", // MT_EXC_TITLE
        L"更新", // MT_UPDATE_TITLE
        L"排除 / 包含", // MT_EXC_TOGGLE
        L"移除", // MT_REMOVE
        L"刷新", // MT_REFRESH
        L"检查", // MT_CHECK
        L"振动", // MT_VIBRATION
        L"扳机振动", // MT_IMPULSE
        L"更新（GITHUB）", // MT_CFG_UPDATE
        L"固件（GITHUB）", // MT_CFG_FIRMWARE
        L"确认 [A]", // MT_CONFIRM_A
        L"[全部 + 蓝牙]", // MT_ALL_BT
        L"吉他模式：开", // MT_GUITAR_ON
        L"吉他模式：关", // MT_GUITAR_OFF
        L"配置已保存", // MT_PROFILE_SAVED
        L"配置已加载", // MT_PROFILE_LOADED
        L"配置已删除", // MT_PROFILE_DELETED
        L"没有配置", // MT_NO_PROFILE
        L"麦克风监听已开启", // MT_MIC_MONITOR_ON
        L"麦克风监听已关闭", // MT_MIC_MONITOR_OFF
        L"GUIDE 面板已开启", // MT_GUIDE_ON
        L"GUIDE 面板已关闭", // MT_GUIDE_OFF
        L"插件已加载，但 IPC 无响应", // MT_PS_NO_IPC
        L"请更新 Manager 和插件，然后重启。", // MT_PS_NO_IPC_HINT
        L"INI 中没有该插件", // MT_PS_NOT_LISTED
        L"按 X 修复。", // MT_PS_NOT_LISTED_HINT
        L"5 个插槽都已占用", // MT_PS_SLOTS_BUSY
        L"请在 ini 中空出一个插件插槽，然后修复。", // MT_PS_SLOTS_BUSY_HINT
        L"已列出，但缺少 .XEX", // MT_PS_XEX_MISSING
        L"已列出，但未加载", // MT_PS_NOT_LOADED
        L"请重启。若仍未加载，请检查 DashLaunch 或版本类型。", // MT_PS_NOT_LOADED_DL
        L"请重新运行 XeUnShackle，然后打开 Manager。", // MT_PS_NOT_LOADED_XE
        L"请重新运行 Peer Pressure + pploader。", // MT_PS_NOT_LOADED_PP
        L"修复", // MT_REPAIR
        L"修复插件", // MT_CFG_REPAIR
        L"正在准备安装...", // MT_IMSG_START
        L"正在获取并检查插件...", // MT_IMSG_PLUGIN
        L"正在保存 Manager 和设置...", // MT_IMSG_FINAL
        L"存储设备不可用或无法写入。未做任何更改。", // MT_IERR_STORAGE
        L"无法安全读取 ini。未做任何更改。", // MT_IERR_INI_READ
        L"该插槽已有其他插件。请选择另一个。", // MT_IERR_SLOT_FOREIGN
        L"5 个插槽都被其他插件占用。请空出一个后重试。", // MT_IERR_SLOTS_FULL
        L"未找到插件文件。未做任何更改。", // MT_IERR_SOURCE
        L"插件文件已损坏。未做任何更改。", // MT_IERR_DAMAGED
        L"文件适用于其他版本类型。未做任何更改。", // MT_IERR_VARIANT
        L"无法复制插件（磁盘已满？）。已保留原来的插件。", // MT_IERR_XEX_WRITE
        L"插件已复制，但 ini 未更改。请重试。", // MT_IERR_INI_WRITE
        L"恢复失败：请使用旁边的 .bak 文件。", // MT_IERR_RESTORE
        L"安装程序错误。请查看 Manager 日志。", // MT_IERR_OTHER
        L"完成。按 A 重启主机。", // MT_IDONE
        L"完成，但此安装包缺少一些文件。请使用更新功能补全。", // MT_IDONE_MISSING
        L"问题报告（二维码）", // MT_REPORT_TITLE
        L"不会发送任何内容。请扫描二维码或复制 report.txt。", // MT_REPORT_HINT
        L"已保存：Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"无法保存 report.txt", // MT_REPORT_SAVE_FAIL
        L"文字太长，无法生成二维码。请使用 report.txt。", // MT_REPORT_NO_QR
        L"启动时检查更新", // MT_CFG_UPDATE_CHECK
        L"技术设置", // MT_CFG_ADV_HDR
        L"仅在有人要求时更改。默认值是安全的。", // MT_ADV_WARN
        L"BLE 保持连接", // MT_ADV_BLE_KEEPALIVE
        L"蓝牙线程按事件运行", // MT_ADV_BT_WORKER
        L"SWITCH PRO 最简启动", // MT_ADV_SWITCH_INIT
        L"详细诊断", // MT_ADV_DIAG
        L"安全退出云游戏（暂停钩子）", // MT_ADV_CLOUD_EXIT
        L"无法更改设置。", // MT_FLAG_FAIL
        L"蓝牙/HID/音频仍可使用；只有 USB 以太网关闭（%s）。", // MT_ENET_D_CONFLICT
        L"需要内核 17559 和有效签名；未修改任何内容。", // MT_ENET_D_UNSUPPORTED
        L"请插入受支持的 ASIX/RTL8153 USB 网卡。", // MT_ENET_D_WAITING
        L"正在启动 USB 以太网适配器...", // MT_ENET_D_INIT
        L"适配器已就绪；请插入网线。", // MT_ENET_D_LINKDOWN
        L"重启主机以应用更改。", // MT_ENET_D_RESTART
        L"请在设置中开启 USB 以太网（17559）并重启。", // MT_ENET_D_ENABLE
        L"无法开始下载固件。", // MT_FW_START_FAIL
        L"未知", // MT_UPD_UNKNOWN
        L"可以检查更新。", // MT_UPD_READY
        L"固件：GitHub Releases", // MT_FWS_SOURCE
        L"文件", // MT_FWS_FILES
        L"缺失", // MT_FWS_MISSING
        L"准确路径", // MT_FWS_PATH
        L"插件：未运行（重启以加载固件）", // MT_FWS_NOT_ACTIVE
        L"插件：已检测到", // MT_FWS_DETECTED
        L"插件：没有蓝牙适配器（请安装固件包并插入适配器）", // MT_FWS_NO_ADAPTER
        L"插件：未检测到（请检查路径/驱动器）", // MT_FWS_NOT_DETECTED
        L"插件：按 [X] 立即检查。", // MT_FWS_PRESS_X
        L"按 [A] 安装固件包，或按 [X] 检查。", // MT_FWS_PRESS_A
        L"仅包含可再分发的固件（Realtek/Broadcom/Intel/MTK）。Xbox 无线适配器需用电脑安装程序设置。", // MT_FWS_REDIST
        L"鼠标 %s", // MT_KBM_MOUSE_AXIS
        L"平滑", // MT_KBM_SMOOTHING
        L"配置的 TITLEID", // MT_KBM_PROFILE_ID
        L"新建", // MT_KBM_NEW
        L"保存 / 复制", // MT_KBM_SAVE_PROFILE
        L"加载配置", // MT_KBM_LOAD_PROFILE
        L"删除配置", // MT_KBM_DELETE_PROFILE
        L"吉他模式", // MT_GUITAR_LABEL
        L"模拟关闭", // MT_EMU_OFF
        L"RB4 吉他：效果开关", // MT_RB4_PICKUP
        L"RB4 吉他：类型", // MT_RB4_SUBTYPE
        L"RB4 吉他：倾斜开启", // MT_RB4_TILT_ON
        L"RB4 吉他：倾斜关闭", // MT_RB4_TILT_OFF
        L"已取消", // MT_M_CANCELLED
        L"未知错误", // MT_M_UNKNOWN_ERROR
        L"网络/TLS 错误", // MT_M_NET_ERROR
        L"%s 是空文件", // MT_M_FILE_EMPTY
        L"%s 为空或太大", // MT_M_FILE_EMPTY_BIG
        L"%s：无效的字段：%s", // MT_M_FIELD_INVALID
        L"%s：缺少字段：%s", // MT_M_FIELD_MISSING
        L"%s：%s", // MT_M_PREFIXED
        L"无效的固件包", // MT_M_PACK_INVALID
        L"固件包太小或太大", // MT_M_PACK_SIZE_RANGE
        L"无法读取固件包", // MT_M_PACK_READ
        L"固件包不完整（%s）", // MT_M_PACK_TRUNCATED
        L"文件头", // MT_M_PART_HEADER
        L"文件名", // MT_M_PART_NAME
        L"文件大小", // MT_M_PART_LENGTH
        L"固件包不完整，或其中有太大的文件", // MT_M_PACK_TRUNC_BIG
        L"该文件不是 AnyLink 固件包", // MT_M_PACK_MAGIC
        L"不支持的固件包版本：%lu", // MT_M_PACK_VERSION
        L"固件包中的文件数量无效", // MT_M_PACK_COUNT
        L"固件包有 %lu 个文件；firmware.txt 应为 %lu 个", // MT_M_PACK_COUNT_DIFF
        L"固件包中有不允许的文件名", // MT_M_PACK_NAME_BAD
        L"固件包中有重复的文件", // MT_M_PACK_DUP
        L"固件包末尾有多余的数据", // MT_M_PACK_EXTRA
        L"无法打开下载的固件包", // MT_M_PACK_OPEN
        L"无法读取固件包的大小", // MT_M_PACK_SIZE_READ
        L"固件包大小无效", // MT_M_PACK_SIZE_BAD
        L"路径太长", // MT_M_PATH_LONG
        L"无法从固件包中读取 %s", // MT_M_PACK_READ_FILE
        L"无法写入 %s", // MT_M_WRITE_FILE
        L"无法创建临时文件", // MT_M_TEMP_CREATE
        L"无法完成下载文件的写入", // MT_M_TEMP_CLOSE
        L"下载 %s：%s", // MT_M_DOWNLOAD_OF
        L"%s 的 SHA256 错误", // MT_M_SHA_BAD
        L"无法准备文件夹 %s", // MT_M_PREPARE_DIR
        L"正在检查 GitHub Releases 上的 firmware.txt...", // MT_M_FW_CHECKING
        L"正在下载 %s...", // MT_M_DOWNLOADING
        L"正在检查 SHA256 并解包...", // MT_M_FW_VERIFYING
        L"固件包大小与 firmware.txt 不符", // MT_M_FW_SIZE_DIFF
        L"正在安装 %lu 个固件文件...", // MT_M_FW_INSTALLING
        L"固件已更新（%lu 个文件）。重启主机以加载。", // MT_M_FW_DONE
        L"可以从 GitHub Releases 下载固件包。", // MT_M_FW_READY
        L"正在开始下载固件包...", // MT_M_FW_STARTING
        L"无法启动后台任务", // MT_M_THREAD_FAIL
        L"该地址未使用 HTTPS", // MT_M_URL_NOT_HTTPS
        L"无效的服务器名称", // MT_M_HOST_BAD
        L"无效的端口", // MT_M_PORT_BAD
        L"地址太长", // MT_M_URL_LONG
        L"地址为空", // MT_M_URL_EMPTY
        L"DNS 找不到 %s", // MT_M_DNS_FAIL
        L"%s 的 DNS 查询无响应", // MT_M_DNS_NO_REPLY
        L"无法加载证书 %s", // MT_M_CERT_FAIL
        L"下载内容太大", // MT_M_DL_TOO_BIG
        L"版本文件太大", // MT_M_LIST_TOO_BIG
        L"无法写入文件", // MT_M_WRITE_FAIL
        L"无法准备 TLS 连接", // MT_M_TLS_INIT
        L"%s 无法连接到 %s", // MT_M_CONNECT_FAIL
        L"%s 无法连接到 %s：%s", // MT_M_CONNECT_FAIL_WHY
        L"与 %s 的 TLS 协商失败：%s", // MT_M_TLS_HANDSHAKE
        L"HTTP 请求太长", // MT_M_REQ_LONG
        L"TLS 无法发送请求%s%s", // MT_M_TLS_SEND
        L"TLS 无法读取响应%s%s", // MT_M_TLS_READ
        L"TLS 中断了下载%s%s", // MT_M_TLS_CUT
        L"HTTP 响应不完整", // MT_M_HTTP_INCOMPLETE
        L"无效的 HTTP 响应", // MT_M_HTTP_BAD
        L"服务器发送的文件大小无效", // MT_M_HTTP_LENGTH
        L"服务器的响应格式不受支持（chunked）", // MT_M_HTTP_CHUNKED
        L"服务器重定向时未提供地址", // MT_M_REDIR_NO_LOC
        L"重定向的地址太长", // MT_M_REDIR_LONG
        L"重定向次数太多", // MT_M_REDIR_MANY
        L"无法跟随重定向", // MT_M_REDIR_BAD
        L"重定向未使用 HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"下载不完整（%lu/%lu 字节）", // MT_M_DL_INCOMPLETE
        L"无效的下载位置", // MT_M_DEST_BAD
        L"下载文件的 SHA256 错误；未做任何更改", // MT_M_SHA_UNTOUCHED
        L"无法替换 %s（%s）", // MT_M_REPLACE_FAIL
        L"正在检查 GitHub Releases...", // MT_M_UPD_CHECKING
        L"未找到插件。请启用 AnyLink 或检查 launch.ini。", // MT_M_UPD_NO_PLUGIN
        L"无法确定主机类型。请在\"主机类型\"中选择：RGH/JTAG、XeUnshackle 或 Peer Pressure。", // MT_M_UPD_NO_VARIANT
        L"您已是最新版本（v%s）", // MT_M_UPD_LATEST
        L"无法准备重启 Manager", // MT_M_UPD_RELAUNCH_FAIL
        L"更新程序内部错误", // MT_M_UPD_INTERNAL
        L"正在开始更新...", // MT_M_UPD_STARTING
        L"无法启动更新后的 Manager", // MT_M_UPD_LAUNCH_FAIL
        L"Manager 的更新未完成", // MT_M_UPD_STATE_BAD
        L"可以测量延迟和 HTTPS 下载。", // MT_M_SPD_READY
        L"正在测量延迟（TCP，3 个样本）...", // MT_M_SPD_PING
        L"正在测量下载速度（HTTPS）...", // MT_M_SPD_DOWN
        L"测量 %s 的延迟失败：%s", // MT_M_SPD_PING_FAIL
        L"%s 失败（%d）", // MT_M_CALL_FAIL
        L"无效的 IP 地址 %s", // MT_M_IP_BAD
        L"下载内容太短（%llu 字节）", // MT_M_SPD_SHORT
        L"无法启动网络", // MT_M_NET_INIT
        L"测试时出错（0x%08X）", // MT_M_SPD_EXCEPTION
        L"测试已取消。", // MT_M_SPD_CANCELLED
        L"测试失败", // MT_M_SPD_FAILED
        L"延迟：%lu ms / 下载：%lu.%02lu Mbps", // MT_M_SPD_RESULT
        L"正在开始网速测试...", // MT_M_SPD_STARTING
        L"立体声", // MT_STEREO
        L"麦克风", // MT_MIC_TAG
        L"麦克风测试", // MT_MIC_TAG_TEST
        L"左输出", // MT_VU_OUT_L
        L"右输出", // MT_VU_OUT_R
        L"麦克风监听", // MT_MIC_MONITOR
        L"上", // MT_DIR_UP
        L"下", // MT_DIR_DOWN
        L"左", // MT_DIR_LEFT
        L"右", // MT_DIR_RIGHT
        L"十字键上", // MT_DPAD_UP
        L"十字键下", // MT_DPAD_DOWN
        L"十字键左", // MT_DPAD_LEFT
        L"十字键右", // MT_DPAD_RIGHT
        L"十字键", // MT_DPAD
        L"空格", // MT_KEY_SPACE
        L"GUIDE", // MT_GUIDE_BTN
        L"摇杆", // MT_STICK
        L"左摇杆", // MT_STICK_L
        L"右摇杆", // MT_STICK_R
        L"按键", // MT_FACE_BUTTONS
        L"HOME / 截图", // MT_HOME_CAPTURE
        L"C 按键", // MT_C_BUTTONS
        L"滑杆", // MT_AXIS_SLIDER
        L"旋钮", // MT_AXIS_DIAL
        L"预设", // MT_KBM_PRESET
        L"射击", // MT_PRESET_SHOOTER
        L"经典", // MT_PRESET_CLASSIC
        L"自定义", // MT_PRESET_CUSTOM
        L"Xenia 默认（无配置）", // MT_KBM_NO_PROFILE
        L"Y 轴反转", // MT_KBM_Y_INVERTED
        L"Y 轴正常", // MT_KBM_Y_NORMAL
        L"默认所有手柄都模拟为 Xbox 360 手柄。A = 排除/包含，X = 移除，Y = 刷新。", // MT_EXC_HINT
        L"例外（模拟关闭）/ 已见过的游戏", // MT_EXC_HEADER
        L"还没有游戏。请在插件开启时启动一次应用，然后按 Y。", // MT_EXC_EMPTY
        L"已见过", // MT_EXC_SEEN
        L"游戏：%u", // MT_EXC_COUNT
        L"GUIDE 快捷面板", // MT_GUIDE_PANEL
        L"没有适配器", // MT_BTS_NO_ADAPTER
        L"启动中：适配器已连接", // MT_BTS_ATTACHED
        L"错误：无法恢复适配器", // MT_BTS_RECOVERY_FAIL
        L"启动中：正在重新加载适配器", // MT_BTS_RECOVERY
        L"启动中：适配器无响应", // MT_BTS_INIT_FAIL
        L"固件失败：%s", // MT_BTS_FW_FAILED
        L"缺少固件：%s", // MT_BTS_FW_MISSING
        L"固件损坏：%s", // MT_BTS_FW_CORRUPT
        L"启动中：正在加载固件", // MT_BTS_FW_SENDING
        L"AICSemi 适配器处于存储模式（请拔下后重新插入）", // MT_BTS_AIC_STORAGE
        L"无法打开 %s", // MT_BTR_OPEN
        L"无法加载 %s", // MT_BTR_LOAD
        L"文件已损坏：%s", // MT_BTR_BAD_FILE
        L"在 %s 中未找到（%s）", // MT_BTR_NOT_FOUND
        L"固件已在运行", // MT_BTR_ACTIVE
        L"%s 无响应", // MT_BTR_NO_REPLY
        L"没有适用于此芯片的固件（%s）", // MT_BTR_NO_MAP
        L"恢复失败；等待 30 秒", // MT_BTR_WAIT
        L"正在重新加载固件", // MT_BTR_RELOAD
        L"3 次尝试已用完；不再重置 USB", // MT_BTR_EXHAUSTED
        L"CD/存储模式；模式切换已关闭或已用完", // MT_BTR_STORAGE
        L"USB 发送超时（%s）", // MT_BTE_TIMEOUT
        L"USB 发送失败（%s）", // MT_BTE_SEND
        L"适配器 USB 错误（%s）", // MT_BTE_ADAPTER
        L"20 次 USB 错误后音频已停止（%s）", // MT_BTE_STOPPED
        L"HID 驱动冲突：%s。请从 %s 中移除并重启。", // MT_HID_CONFLICT
        L"XeUnshackle：UsbdSecPatch 运行中（兼容）。", // MT_HID_XEUNSHACKLE
        L"没有冲突的 HID 驱动。", // MT_HID_NO_CONFLICT
        L"启动中：固件已加载", // MT_BTS_FW_LOADED
        L"启动中：无需固件", // MT_BTS_FW_NONE
        L"错误：适配器无响应（3/3）", // MT_BTS_NO_ANSWER
        L"错误：适配器无法启动", // MT_BTS_HCI_FAIL
        L"无法打开适配器", // MT_BTR_NO_OPEN
        L"没有高速 USB；请换一个端口或不使用集线器", // MT_BTR_SLOW_PORT
        L"固件已启动，但未出现蓝牙", // MT_BTR_NO_BT
        L"固件未启动", // MT_BTR_NO_START
        L"尝试次数已用完；请重启主机", // MT_BTR_USED_UP
        L"内存不足", // MT_BTR_MEMORY
        L"不支持此芯片版本", // MT_BTR_CHIP
        L"请安装 AnyLink 固件并重新连接", // MT_BTR_COPY
        L"可能冲突", // MT_INST_SLOT_WARN
        L"ANYLINK 自动适应", // MT_INST_SLOT_YIELD
        L"兼容", // MT_INST_SLOT_OK
        L"正在使用 USB 驱动器上的 pploader.ini，硬盘上的不会生效。", // MT_INST_USB_INI
        L"启动失败后安全启动", // MT_SB_LABEL
        L"自动", // MT_SB_AUTO
        L"始终最简", // MT_SB_ALWAYS
        L"下次正常启动", // MT_SB_CLEAR
        L"下次将正常启动。请重启主机。", // MT_SB_CLEARED
        L"连续未完成的启动：%u", // MT_SB_NORMAL
        L"最简启动：之前的启动停在：%s", // MT_SB_FAILED
        L"按此设置使用最简启动。", // MT_SB_FORCED
        L"未记录", // MT_SBP_UNKNOWN
        L"设置文件", // MT_SBP_SETTINGS
        L"内核补丁", // MT_SBP_KERNEL
        L"网络", // MT_SBP_NETWORK
        L"无线耳机（AmpJack）", // MT_SBP_AMPJACK
        L"USB 和蓝牙", // MT_SBP_USB
        L"虚拟手柄", // MT_SBP_PADS
        L"Guide 面板", // MT_SBP_GUIDE
        L"音频捕获", // MT_SBP_AUDIO
        L"语音", // MT_SBP_VOICE
        L"启动后的最初几秒", // MT_SBP_FIRST_SECONDS
        L"XeUnshackle 的 USB 补丁未生效。请重新运行 XeUnshackle。", // MT_HID_SEC_MISSING
        L"WII、GAMECUBE 与映射", // MT_PADS_TITLE
        L"使用的映射", // MT_PADS_SOURCE
        L"内置", // MT_PADS_SRC_PARSER
        L"已知手柄列表", // MT_PADS_SRC_BASE
        L"您的映射", // MT_PADS_SRC_USER
        L"您的映射，仅此游戏", // MT_PADS_SRC_GAME
        L"重置此手柄的映射", // MT_PADS_RESET
        L"映射已重置", // MT_PADS_RESET_DONE
        L"WII / GAMECUBE 模式", // MT_PADS_MODE
        L"模拟器", // MT_PADS_EMULATOR
        L"WII 遥控器方向", // MT_PADS_ORIENT
        L"竖握", // MT_PADS_VERTICAL
        L"横握", // MT_PADS_HORIZONTAL
        L"摇动时按下", // MT_PADS_SHAKE
        L"摇动所需力度", // MT_PADS_SHAKE_LEVEL
        L"倾斜控制摇杆", // MT_PADS_TILT
        L"反转", // MT_PADS_INVERTED
        L"模拟器中的摇动", // MT_PADS_EMU_SHAKE
        L"使用已知手柄列表", // MT_PADS_BASE
        L"新手柄提示", // MT_PADS_NOTICE
        L"自动：仅在 AnyLink 认识的模拟器中使用模拟器模式。其他手柄不变。", // MT_PADS_HINT_MODE
        L"Xbox 360 不能读取体感：AnyLink 会将其转换为按键或摇杆。", // MT_PADS_HINT_MOTION
        L"全部更新", // MT_SET_ROW_ALL
        L"主机类型", // MT_SET_ROW_HACK
        L"频道", // MT_SET_ROW_CHANNEL
        L"主界面", // MT_SET_ROW_DASH
        L"安装旧版本", // MT_SET_ROW_OLDER
        L"返回上一个版本", // MT_SET_ROW_BACK
        L"自动", // MT_SET_AUTO
        L"其他", // MT_SET_OTHER
        L"稳定版", // MT_SET_STABLE
        L"测试版", // MT_SET_TEST
        L"确认", // MT_SET_ACCEPT
        L"再按一次 A 仍然使用。", // MT_SET_AGAIN
        L"此主机看起来是 %s（%s），而您选择了 %s。类型错误时 AnyLink 不会加载。请确定后再确认。", // MT_SET_HACK_WARN
        L"检测到：%s（%s）", // MT_SET_FOUND
        L"当 Aurora 将 AnyLink 360 Manager 加入列表后，会复制封面图片。", // MT_SET_DASH_AURORA
        L"此主界面没有公开的图片文件夹：不会写入任何内容。", // MT_SET_DASH_NONE
        L"ANYLINK 360 不完整", // MT_SET_FIX_TITLE
        L"有些文件缺失或来自其他版本。现在下载吗？", // MT_SET_FIX_BODY
        L"从 v%s 更新到 v%s（%s），约 %s MB。插件、Manager、固件等会一起更换，当前版本将保留为备份。", // MT_M_SET_NEW
        L"这是旧版本：从 v%s 到 v%s（%s），约 %s MB。较新的设置可能被忽略。当前版本将保留为备份。要安装吗？", // MT_M_SET_DOWN_ASK
        L"您的版本是 v%s，但有些文件缺失或来自其他版本。现在补全（约 %s MB）吗？", // MT_M_SET_FIX
        L"已发布的版本（v%s）比您的旧。不做任何更改。", // MT_M_SET_OLDER
        L"v%s 是测试版。请选择测试频道来安装。", // MT_M_SET_IS_TEST
        L"v%s 不能直接覆盖您的版本。请使用电脑安装程序。", // MT_M_SET_TOO_OLD
        L"该版本没有文件列表（update_manifest.json），无法安全安装。未做任何更改。", // MT_M_SET_NO_LIST
        L"v%s 的一些文件缺失，但该版本未发布。请使用其安装包或电脑安装程序。", // MT_M_SET_NOT_PUBLISHED
        L"版本数据不一致（%s）。未做任何更改。", // MT_M_SET_BAD_LIST
        L"版本签名无效。未做任何更改。", // MT_M_SET_BAD_SIG
        L"文件损坏或不完整：%s。未做任何更改。", // MT_M_SET_SOURCE
        L"无法写入 %s（磁盘已满或已移除？）。已安装的版本未受影响。", // MT_M_SET_WRITE
        L"%s 上的可用空间不足。未做任何更改。", // MT_M_SET_SPACE
        L"安装未完成，已恢复之前的版本（%s）。", // MT_M_SET_UNDONE
        L"无法恢复全部内容（%s）。请不要关闭主机：重新打开 Manager，或使用电脑安装程序。", // MT_M_SET_BROKEN
        L"全部内容已是 v%s。重启主机以加载。", // MT_M_SET_DONE
        L"已返回 v%s。重启主机以加载。", // MT_M_SET_WENT_BACK
        L"已返回 v%s。您之后对 launch.ini 或 pploader.ini 的更改已保留；最多只改了 AnyLink 那一行。请重启主机。", // MT_M_SET_BACK_KEPT
        L"已返回 v%s。您更改过的 launch.ini 或 pploader.ini 无法调整：已在旁边保存为 .bak，并恢复了之前的文件。请重启主机。", // MT_M_SET_BACK_SAVED
        L"缺少该次安装使用的驱动器（例如 USB）。请连接后重试。未做任何更改。", // MT_M_SET_NO_DRIVE
        L"没有之前版本的完整副本。", // MT_M_SET_NO_BACK
        L"返回 v%s 吗？您的设置、映射和已配对的设备会保留。Manager 将重新打开，主机需要重启。", // MT_M_SET_BACK_ASK
        L"正在下载并检查：%s", // MT_M_SET_DOWNLOADING
        L"正在安装 v%s。请不要关闭主机。", // MT_M_SET_APPLYING
        L"Manager 将重新打开以完成安装。", // MT_M_SET_RELAUNCH
        L"待处理的安装无法完成，已取消。已安装的版本未受影响。", // MT_M_SET_JOB_FAIL
        L"用左右选择版本，然后按 A。", // MT_M_SET_PICK
        L"没有已发布的旧版本。", // MT_M_SET_NO_OLDER
        L"此安装包中的插件来自其他版本。未做任何更改。请重新复制整个安装包。", // MT_IERR_MIXED
        L"映射向导", // MT_PADWIZ_TITLE
        L"类型", // MT_PADWIZ_KIND
        L"手柄", // MT_PADWIZ_K_PAD
        L"吉他", // MT_PADWIZ_K_GUITAR
        L"鼓", // MT_PADWIZ_K_DRUMS
        L"方向盘", // MT_PADWIZ_K_WHEEL
        L"街机摇杆", // MT_PADWIZ_K_STICK
        L"此型号", // MT_PADWIZ_S_MODEL
        L"此型号，仅 %s", // MT_PADWIZ_S_BUS
        L"仅此手柄", // MT_PADWIZ_S_ONE
        L"游戏", // MT_PADWIZ_GAME
        L"逐个按下按键", // MT_PADWIZ_START
        L"导出到 RETROBAT", // MT_PADWIZ_EXPORT
        L"删除此映射", // MT_PADWIZ_DELETE
        L"[再按 A]", // MT_PADWIZ_SURE
        L"请按图示逐个按下按键。完成之前不会保存任何内容。", // MT_PADWIZ_HINT
        L"此手柄已有更具体的映射。删除它才能为更多手柄保存。", // MT_PADWIZ_SCOPE_HINT
        L"请松开所有按键并放好手柄。如果没有反应，请按一下任意按键。", // MT_PADWIZ_REST
        L"按下并松开", // MT_PADWIZ_PRESS
        L"按住 1 秒：跳过", // MT_PADWIZ_HELP_SKIP
        L"同时按住两个键 1 秒：返回", // MT_PADWIZ_HELP_BACK
        L"同时按住两个键 3 秒：取消", // MT_PADWIZ_HELP_CANCEL
        L"使用另一个手柄：X 跳过，Y 返回，B 取消", // MT_PADWIZ_HELP_OTHER
        L"可以同时按下两个按键。", // MT_PADWIZ_PAIR
        L"已用于：%s", // MT_PADWIZ_USED
        L"测试手柄", // MT_PADWIZ_REVIEW
        L"按住 1 秒：  A 保存   X 返回   B 取消", // MT_PADWIZ_REVIEW_KEYS
        L"按住任意按键 1 秒：保存", // MT_PADWIZ_REVIEW_NO_A
        L"映射已保存", // MT_PADWIZ_SAVED
        L"无法保存。之前的映射未受影响。", // MT_PADWIZ_SAVE_FAIL
        L"已取消。未保存任何内容。", // MT_PADWIZ_CANCELLED
        L"手柄已断开。未保存任何内容。", // MT_PADWIZ_LOST
        L"映射已删除", // MT_PADWIZ_DELETED
        L"已保存：%s", // MT_PADWIZ_EXPORTED
        L"RetroBat 已认识此手柄：不需要文件。", // MT_PADWIZ_EXP_KNOWN
        L"请先映射手柄。", // MT_PADWIZ_EXP_NO_MAP
        L"已保存", // MT_PADWIZ_SAVED_BADGE
        L"原始", // MT_PADTEST_RAW
        L"映射后", // MT_PADTEST_MAPPED
        L"此手柄已是 Xbox 格式：没有原始数据可显示。", // MT_PADTEST_NO_RAW
        L"左摇杆", // MT_PAD_LS
        L"右摇杆", // MT_PAD_RS
        L"上", // MT_PAD_UP
        L"下", // MT_PAD_DOWN
        L"左", // MT_PAD_LEFT
        L"右", // MT_PAD_RIGHT
        L"按下", // MT_PAD_CLICK
        L"绿色品键", // MT_PAD_FRET_G
        L"红色品键", // MT_PAD_FRET_R
        L"黄色品键", // MT_PAD_FRET_Y
        L"蓝色品键", // MT_PAD_FRET_B
        L"橙色品键", // MT_PAD_FRET_O
        L"向上拨弦", // MT_PAD_STRUM_UP
        L"向下拨弦", // MT_PAD_STRUM_DOWN
        L"摇把", // MT_PAD_WHAMMY
        L"抬起琴颈", // MT_PAD_TILT
        L"红色鼓", // MT_PAD_DRUM_R
        L"黄色鼓", // MT_PAD_DRUM_Y
        L"蓝色鼓", // MT_PAD_DRUM_B
        L"绿色鼓", // MT_PAD_DRUM_G
        L"黄色镲片", // MT_PAD_CYM_Y
        L"蓝色镲片", // MT_PAD_CYM_B
        L"绿色镲片", // MT_PAD_CYM_G
        L"底鼓踏板", // MT_PAD_KICK
        L"向左转", // MT_PAD_STEER_L
        L"向右转", // MT_PAD_STEER_R
        L"油门", // MT_PAD_GAS
        L"刹车", // MT_PAD_BRAKE
        L"离合", // MT_PAD_CLUTCH
        L"屏幕键盘", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"主机", // MT_OSK_SYSTEM
        L"大写", // MT_OSK_SHIFT
        L"空格", // MT_OSK_SPACE
        L"删除", // MT_OSK_DELETE
        L"显示", // MT_OSK_SHOW
        L"隐藏", // MT_OSK_HIDE
        L"确定", // MT_OSK_OK
        L"取消", // MT_OSK_CANCEL
        L"主机键盘", // MT_OSK_USE_CONSOLE
        L"A：输入   X：删除   Y：空格   LB/RB：翻页", // MT_OSK_HELP1
        L"LT/RT：光标   L3：大写   R3：布局   START：确定   B：取消", // MT_OSK_HELP2
        L"在字母上按住 A 可输入重音字母", // MT_OSK_HOLD
        L"已达到最大长度", // MT_OSK_FULL
        L"这里只能输入无重音的字母、数字和符号", // MT_OSK_BASIC
        L"最少字符数：%d", // MT_OSK_SHORT
        L"手柄已断开：键盘已关闭", // MT_OSK_LOST
        L"GUIDE 已打开：键盘已关闭", // MT_OSK_GUIDE
        L"键盘出错：改用主机键盘", // MT_OSK_FAIL
        L"游戏配置", // MT_PROF_TITLE
        L"使用配置", // MT_PROF_ENABLE
        L"切换时提示", // MT_PROF_NOTICE
        L"新建配置", // MT_PROF_NEW
        L"输入 TITLE ID", // MT_PROF_TYPE_ID
        L"TITLE ID 的 8 个字符：0-9 和 A-F。", // MT_PROF_ID_HINT
        L"名称", // MT_PROF_NAME
        L"游戏的名称，便于在列表中识别。", // MT_PROF_NAME_HINT
        L"复制", // MT_PROF_COPY
        L"[再按 Y]", // MT_PROF_SURE_Y
        L"已有配置", // MT_PROF_HAS
        L"已损坏", // MT_PROF_BAD
        L"文件已损坏：游戏将使用全局设置。请删除后重新创建。", // MT_PROF_DAMAGED
        L"配置已满。未做任何更改。", // MT_PROF_FULL
        L"尚未更改任何设置。", // MT_PROF_NOTHING
        L"忽略的行：%u", // MT_PROF_IGNORED
        L"配置只保存某个游戏中不同的设置。其他设置与全局设置相同。", // MT_PROF_LIST_HINT
        L"打开游戏时应用，退出时取消。", // MT_PROF_PRIORITY
        L"请为新配置选择游戏。如果已有配置，将直接打开。", // MT_PROF_PICK
        L"请选择接收副本的游戏。如果已有配置，将被替换。", // MT_PROF_PICK_COPY
        L"最近打开的游戏在最上面。如果没有您的游戏，请先打开一次或输入其 ID。", // MT_PROF_PICK_HINT
        L"适用于", // MT_PROF_SECTION
        L"所有手柄", // MT_PROF_ALL_PADS
        L"全局", // MT_PROF_GLOBAL
        L"按键 %s", // MT_PROF_BUTTON
        L"曲线", // MT_PROF_CURVE
        L"线性", // MT_PROF_LINEAR
        L"柔和", // MT_PROF_SOFT
        L"快速", // MT_PROF_FAST
        L"反转 %s", // MT_PROF_INVERT
        L"起始点", // MT_PROF_TRIG_START
        L"满程点", // MT_PROF_FULL_PRESS
        L"鼠标曲线", // MT_PROF_MOUSE_CURVE
        L"%s 的按键", // MT_PROF_KEY
        L"%s 的第 2 个按键", // MT_PROF_KEY2
        L"%s 的鼠标键", // MT_PROF_MOUSE
        L"测试", // MT_PROF_TEST
        L"测试：按任意按键，查看游戏收到的内容。按住 B 一秒结束。", // MT_PROF_TEST_HINT
        L"左右更改数值。X 恢复为全局值。自动保存。", // MT_PROF_EDIT_HINT
        L"键盘和鼠标没有预览：请在游戏中测试。需要在\"键盘与鼠标\"中开启映射。", // MT_PROF_KBM_NOTE
        L"配对蓝牙手柄", // MT_HUB_WIZ_BT
        L"连接 WI-FI", // MT_HUB_WIZ_WIFI
        L"第 %d 步，共 %d 步：%s", // MT_WZ_STEP
        L"适配器", // MT_WZ_S_ADAPTER
        L"手柄类型", // MT_WZ_S_TYPE
        L"配对模式", // MT_WZ_S_HOWTO
        L"搜索", // MT_WZ_S_SEARCH
        L"选择并连接", // MT_WZ_S_PICK
        L"测试", // MT_WZ_S_TEST
        L"完成", // MT_WZ_S_DONE
        L"如果失败", // MT_WZ_S_HELP
        L"网络", // MT_WZ_S_NETWORK
        L"连接", // MT_WZ_S_CONNECT
        L"继续", // MT_WZ_CONTINUE
        L"重试", // MT_WZ_RETRY
        L"完成", // MT_WZ_FINISH
        L"AnyLink 插件未运行。请打开设置并选择安装或修复。", // MT_WZ_NO_PLUGIN
        L"未找到蓝牙适配器。请将 USB 蓝牙适配器插入主机并等待几秒。", // MT_WZ_BT_NONE
        L"适配器缺少固件文件：%s。请从\"设置 > 固件\"安装，或复制到 Apps\\AnyLink 360\\firmware。然后拔下适配器并重新插入。", // MT_WZ_BT_FW
        L"AIC8800 固件缺失或损坏（%s）。请将 AnyLink 安装包中的 firmware\\aic8800 文件夹复制到 Apps\\AnyLink 360\\firmware，然后重新插入适配器。", // MT_WZ_BT_FW_AIC
        L"固件未加载（%s）。请拔下适配器，重新插入，并在诊断中查看日志。", // MT_WZ_BT_FW_FAIL
        L"适配器正在启动。请等待几秒。如果没有变化，请拔下后重新插入。", // MT_WZ_BT_LOADING
        L"适配器正在用于蓝牙音频，无法搜索。按 X 断开音频。您的手柄会保持连接。", // MT_WZ_BT_AUDIO
        L"适配器正在搜索。请等待完成。", // MT_WZ_BT_BUSY
        L"适配器已就绪。", // MT_WZ_BT_READY
        L"WII 遥控器 / WII U PRO", // MT_WZ_T_WII
        L"其他蓝牙设备", // MT_WZ_T_OTHER
        L"仅限有线或接收器", // MT_WZ_T_CABLE
        L"请拔下数据线。如果手柄已开启，按住 PS 直到关闭。然后同时按住 SHARE 和 PS，直到灯条快速闪烁。", // MT_WZ_HOW_DS4
        L"请拔下数据线并关闭手柄。同时按住 CREATE（触摸板左上方）和 PS，直到灯条闪烁。", // MT_WZ_HOW_DS5
        L"请拔下数据线。按住顶部 USB 接口旁的 SYNC 小按键，直到底部的灯开始移动。图中未显示该按键。", // MT_WZ_HOW_SWITCH
        L"请将 Joy-Con 从主机上取下。按住滑轨上的 SYNC 小按键，直到灯开始移动。每次只配对一个 Joy-Con。图中未显示该按键。", // MT_WZ_HOW_JOYCON
        L"请按红色 SYNC 按键：Wii 遥控器在电池盖下；Wii U Pro 在背面。请使用 SYNC，不要用 1 + 2：AnyLink 通过 SYNC 配对。可被发现时灯会闪烁。", // MT_WZ_HOW_WII
        L"仅支持带蓝牙的型号。用 Xbox 键开启手柄，然后按住顶部的配对小按键，直到 Xbox 键快速闪烁。它会自动连接。", // MT_WZ_HOW_XBOX
        L"请先用 USB 线连接到主机并等待几秒：AnyLink 会将适配器的地址存入手柄。然后拔下数据线并按 PS。它会自动连接。", // MT_WZ_HOW_DS3
        L"模式取决于型号：请查看说明书。多数型号：按住 START + B（Android）或 START + Y（Switch）开启，然后按住配对键 3 秒，直到灯开始移动。", // MT_WZ_HOW_8BITDO
        L"请查看手柄说明书，进入配对（可被发现）模式，然后继续。", // MT_WZ_HOW_OTHER
        L"以下设备不在这里配对：Xbox 360 手柄（主机无线或有线）；不带蓝牙的 Xbox One 手柄（USB 线或 Xbox 无线适配器）；2.4 GHz 手柄，包括 8BitDo 2.4G（自带 USB 接收器）；GameCube（USB 适配器）。", // MT_WZ_HOW_CABLE
        L"正在搜索。请让手柄保持配对模式。", // MT_WZ_BT_SEARCHING
        L"正在等待手柄连接。连接后请按任意按键。", // MT_WZ_BT_WAITING
        L"正在连接 %s。请将手柄放在附近。", // MT_WZ_BT_CONNECTING
        L"请按下每个按键并移动摇杆。按住 B 1 秒结束。", // MT_WZ_BT_TEST
        L"请选择您的手柄并按 A。", // MT_WZ_BT_PICK
        L"已配对", // MT_WZ_BT_PAIRED
        L"请选择要删除的配对。确认之前不会删除任何内容。", // MT_WZ_BT_PICK_OLD
        L"没有已保存的配对。", // MT_WZ_BT_NO_SAVED
        L"删除 %s 的配对吗？之后需要重新配对。", // MT_WZ_BT_CONFIRM
        L"是，删除", // MT_WZ_BT_DELETE
        L"手柄已配对并保存。下次只需开启手柄。", // MT_WZ_BT_SAVED
        L"手柄已连接。如果开启手柄后没有自动连接，请重新运行向导。", // MT_WZ_BT_LINKED
        L"配对另一个", // MT_WZ_BT_AGAIN
        L"未找到手柄。", // MT_WZ_BT_FAIL_NONE
        L"手柄未连接。", // MT_WZ_BT_FAIL_CONNECT
        L"手柄在测试时断开了。", // MT_WZ_BT_FAIL_LOST
        L"- 请靠近适配器，并移开或关闭其他手柄。", // MT_WZ_BT_TIP_NEAR
        L"- 请重置手柄（见说明书），并重新进入配对模式。", // MT_WZ_BT_TIP_RESET
        L"- 如果以前配对过，请按 Y 删除旧的配对。", // MT_WZ_BT_TIP_OLD
        L"旧的配对", // MT_WZ_BT_OLD
        L"Wi-Fi 已关闭。开启后，AnyLink 可以将兼容的 USB Wi-Fi 适配器用作主机的网络。重启主机后生效，您可以在 Wi-Fi 页面再次关闭。", // MT_WZ_W_OFF
        L"开启 WI-FI", // MT_WZ_W_ENABLE
        L"Wi-Fi 已开启。请重启主机并重新打开此向导。", // MT_WZ_W_RESTART
        L"未找到兼容的 USB Wi-Fi 适配器。AnyLink 不控制主机内置的 Wi-Fi：请在 Xbox 360 设置中配置。", // MT_WZ_W_NO_ADAPTER
        L"没有适用于此适配器的驱动。请重新插入或重启主机。您也可以在 Wi-Fi 页面（Y）选择驱动。", // MT_WZ_W_NO_DRIVER
        L"适配器的固件缺失或损坏。请从\"设置 > 固件\"安装，然后重新插入适配器。", // MT_WZ_W_FW
        L"适配器无响应。请拔下后重新插入。", // MT_WZ_W_ERROR
        L"主机内存不足。AnyLink 会自动重试；关闭游戏会有帮助。", // MT_WZ_W_MEMORY
        L"适配器正在启动。请等待几秒。", // MT_WZ_W_STARTING
        L"适配器 %04X:%04X 已就绪，驱动 %s，固件已加载。", // MT_WZ_W_READY
        L"连接网线时，主机会继续使用网线。没有网线时使用 Wi-Fi。", // MT_WZ_W_PREFER_CABLE
        L"Wi-Fi 优先于网线（config.ini 中 net_prefer=wifi）。", // MT_WZ_W_PREFER_WIFI
        L"WI-FI 页面", // MT_WZ_W_SCREEN
        L"请选择您的网络并按 A。", // MT_WZ_W_PICK
        L"网络：%s", // MT_WZ_W_JOINING
        L"已加入。正在测试地址（DHCP）、域名（DNS）和互联网。", // MT_WZ_W_TESTING
        L"已连接，互联网正常。网络已保存。", // MT_WZ_W_OK
        L"已加入网络，但主机正在使用网线，因此未测试 Wi-Fi 上网。请拔下网线并按 X 测试。", // MT_WZ_W_CABLE
        L"已有地址，但域名服务器（DNS）无响应。请检查路由器能否上网以及主机的 DNS 设置。", // MT_WZ_W_DNS
        L"DNS 有响应，但测试服务器没有。互联网可能正常：该服务器可能已停机或被您的网络屏蔽。", // MT_WZ_W_NOREPLY
        L"网络返回了其他页面。可能需要用浏览器登录，而主机无法做到。", // MT_WZ_W_PORTAL
        L"密码似乎错误。按 A 重新输入。", // MT_WZ_W_KEY
        L"信号太弱或网络停止响应。请将适配器或路由器移近一些。", // MT_WZ_W_SIGNAL
        L"路由器拒绝了连接（代码 %u）。请检查其过滤规则和设备数量限制。", // MT_WZ_W_REJECTED
        L"已加入网络，但路由器未分配地址（DHCP）。请重启路由器或检查设备数量限制。", // MT_WZ_W_DHCP
        L"适配器已停止或被拔下。", // MT_WZ_W_LOST
        L"网络未能及时完成连接。请靠近路由器后重试。", // MT_WZ_W_TIMEOUT
        L"保留网络", // MT_WZ_W_KEEP
        L"放弃", // MT_WZ_W_DISCARD
        L"备份与恢复", // MT_BK_TITLE
        L"将 AnyLink 设置保存到文件，以后可在本机或其他主机上恢复。", // MT_BK_INTRO
        L"创建备份", // MT_BK_NEW
        L"恢复备份", // MT_BK_RESTORE
        L"有一个恢复正在等待。主机重启时应用。在此之前更改的设置可能会丢失。", // MT_BK_PENDING
        L"移除待处理的恢复", // MT_BK_DROP
        L"保存到", // MT_BK_WHERE
        L"密码和配对", // MT_BK_SECRETS
        L"不会保存 Wi-Fi 密码和手柄配对。会保存网络和手柄的名称。", // MT_BK_NO_SECRETS
        L"密码和配对将用您选择的口令加密保存。如果忘记口令，没有人能恢复它们。", // MT_BK_WITH_SECRETS
        L"创建", // MT_BK_CREATE
        L"备份口令", // MT_BK_PHRASE
        L"再次输入口令", // MT_BK_PHRASE_AGAIN
        L"至少 8 个字符。几个不相关的单词比一个短密码更好。", // MT_BK_PHRASE_HINT
        L"口令至少需要 8 个字符。", // MT_BK_PHRASE_SHORT
        L"两次输入的口令不同。未保存任何内容。", // MT_BK_PHRASE_DIFF
        L"正在处理。请不要移除驱动器。", // MT_BK_WORKING
        L"备份已保存到：", // MT_BK_DONE
        L"其中没有密码或配对。", // MT_BK_DONE_PLAIN
        L"密码和配对已加密。请记住口令：AnyLink 不会保存它。", // MT_BK_DONE_SEALED
        L"AnyLink 不认识并因可能涉及隐私而省略的行：%u", // MT_BK_OMITTED
        L"AnyLink 不认识的行，尽可能只保存在加密部分：%u", // MT_BK_OMITTED_SEALED
        L"没有备份。AnyLink 会在每个驱动器的 %s 中查找。", // MT_BK_EMPTY
        L"请选择备份。标有（自动）的是在恢复之前创建的。", // MT_BK_PICK
        L"自动", // MT_BK_AUTO
        L"其中没有密码或配对。您现有的会保留。", // MT_BK_HAS_PLAIN
        L"其中有加密的密码和配对。没有口令也可以恢复其他内容。", // MT_BK_HAS_SEALED
        L"已配对的设备：%s", // MT_BK_PADS
        L"设置", // MT_BK_I_SETTINGS
        L"Wi-Fi 网络", // MT_BK_I_WIFI
        L"游戏配置", // MT_BK_I_PROFILES
        L"手柄映射", // MT_BK_I_MAPPINGS
        L"蓝牙配对", // MT_BK_I_PAIRING
        L"输入口令", // MT_BK_ENTER_PHRASE
        L"恢复已开启的项目", // MT_BK_APPLY
        L"请至少开启一项。", // MT_BK_NONE_MARKED
        L"由更新版本的 AnyLink 创建。有些设置在这里可能无效。", // MT_BK_W_NEWER
        L"其中有此版本不认识的内容。未知设置会原样保留；未知文件会跳过。", // MT_BK_W_UNKNOWN
        L"主机类型或主界面不同。将保留本机的设置。", // MT_BK_W_CONSOLE
        L"配对是用另一个蓝牙适配器创建的。这些手柄需要重新配对。", // MT_BK_W_ADAPTER
        L"需要重新输入密码的网络：%u", // MT_BK_W_NO_KEY
        L"空间不足以容纳全部内容。您现有的会保留，有些项目会省略。", // MT_BK_W_FULL
        L"首先，您的设置会复制到 AnyLink 驱动器上的另一个文件。主机重启时才会恢复：在此之前不会有变化，而您现在更改的内容可能会丢失。", // MT_BK_CONFIRM
        L"该副本没有密码或配对。此次恢复不会删除它们。", // MT_BK_CONFIRM_PLAIN
        L"该副本中的密码和配对用同一口令加密。", // MT_BK_CONFIRM_SEALED
        L"恢复", // MT_BK_PREPARE
        L"已就绪。重启主机以应用。如果之后有问题，请恢复标有（自动）的备份。", // MT_BK_READY
        L"以后", // MT_BK_LATER
        L"移除", // MT_BK_REMOVE
        L"已取消。未做任何更改。", // MT_BK_E_CANCEL
        L"所有内容都已相同。没有需要恢复的内容。", // MT_BK_E_NOTHING
        L"无法读取当前的 AnyLink 设置。未做任何更改。", // MT_BK_E_READ
        L"驱动器不存在或不允许写入。请检查后重试。", // MT_BK_E_DRIVE
        L"驱动器上的可用空间不足。未做任何更改。", // MT_BK_E_SPACE
        L"无法写入文件。驱动器可能已满、受保护或已移除。您的设置未更改。", // MT_BK_E_WRITE
        L"主机未提供随机数，因此未加密也未保存任何内容。", // MT_BK_E_RANDOM
        L"内容太大，无法备份。", // MT_BK_E_BIG
        L"口令错误，或加密部分被修改过。未恢复任何加密内容。", // MT_BK_E_PHRASE
        L"此备份已损坏。未做任何更改。", // MT_BK_E_DAMAGED
        L"此备份需要更新版本的 AnyLink。请更新后重试。", // MT_BK_E_NEWER
        L"此文件不是 AnyLink 备份。", // MT_BK_E_OTHER
        L"AnyLink 正在安装或更新。请先完成后重试。", // MT_BK_E_BUSY
        L"手机 USB 共享网络", // MT_TETHER
        L"使用 Android 手机的移动数据或 Wi-Fi。请在主机启动后开启手机的 USB 网络共享。实验功能。", // MT_TETHER_HINT
        L"重启主机后生效。安全模式或云游戏模式下不可用。", // MT_TETHER_RESTART
        L"没有手机。请插入手机并开启 USB 网络共享。", // MT_TETHER_NONE
        L"已发现手机，正在启动...", // MT_TETHER_STARTING
        L"已通过手机连接。", // MT_TETHER_CONNECTED
        L"手机有响应，但表示没有网络连接。", // MT_TETHER_NO_DATA
        L"Wi-Fi 正在使用，优先级更高。", // MT_TETHER_WAIT_WIFI
        L"手机未启动共享。请关闭 USB 网络共享后重新开启。", // MT_TETHER_ERROR
        L"内存不足。稍后会自动重试。", // MT_TETHER_LOW_MEMORY
        L"在此主机或此次启动中不可用。", // MT_TETHER_UNAVAILABLE
        L"新设备，不在列表中", // MT_NEWDEV
        L"本次启动：正常。", // MT_CG_NOW_NORMAL
        L"本次启动：云游戏模式", // MT_CG_NOW_CLOUD
        L"云游戏模式", // MT_CG_MODE
        L"仅一次", // MT_CG_ONCE
        L"始终", // MT_CG_ALWAYS
        L"AnyLink 的所有功能可用，但 GodStix 和 NexusPlay 的游戏可能无法启动或使主机死机。", // MT_CG_H_OFF
        L"下次启动用于云游戏。再下一次自动恢复正常，无需任何操作。", // MT_CG_H_ONCE
        L"在您更改之前，每次启动都用于云游戏。", // MT_CG_H_ALWAYS
        L"云游戏模式下，蓝牙或 USB 耳机没有游戏声音，没有 AmpJack、USB Wi-Fi 和 Guide 面板，非 Xbox 手柄不能在游戏中使用。", // MT_CG_LOSES
        L"更改从下次启动开始生效。结束云游戏后，请不要返回主界面：请完全关闭主机。退出游戏可能导致红环。", // MT_CG_AFTER
        L"测试：同时启动", // MT_CG_TEST
        L"无", // MT_CG_T_NONE
        L"USB 补丁", // MT_CG_T_KERNEL
        L"手柄", // MT_CG_T_PADS
        L"GUIDE 面板", // MT_CG_T_GUIDE
        L"玩游戏时请选择\"无\"。此项用于找出 AnyLink 的哪个部分有影响：云游戏模式启动时会加上这一部分。如果游戏无法启动或主机死机，请关闭主机并记下是哪个部分。", // MT_CG_TEST_HELP
        L"正在连接", // MT_BT_ST_CONNECTING
        L"正在断开", // MT_BT_ST_CLOSING
        L"失败", // MT_BT_ST_FAILED
        L"请按手柄上的按键", // MT_BT_PRESS_PAD
        L"屏幕比例", // MT_CFG_SCREEN_SHAPE
        L"文字大小", // MT_CFG_TEXT_SIZE
        L"正常", // MT_TEXT_NORMAL
        L"大", // MT_TEXT_LARGE
        L"显示正常吗？如果不确认，%u 秒后恢复之前的设置。", // MT_SCREEN_ASK
        L"保留", // MT_SCREEN_KEEP
        L"已恢复之前的屏幕设置", // MT_SCREEN_REVERTED
        L"重启设备", // MT_DV_TITLE
        L"全部", // MT_DV_ALL
        L"USB 音频", // MT_DV_AUDIO
        L"USB 手柄", // MT_DV_PADS
        L"等待", // MT_DV_WAIT
        L"无", // MT_DV_ABSENT
        L"就绪", // MT_DV_READY
        L"共用", // MT_DV_SHARED
        L"无响应", // MT_DV_NO_ANSWER
        L"重启由 AnyLink 360 管理的 USB 设备，无需拔下。不会影响 USB 驱动器、集线器以及 Xbox 360 和 Xbox One 手柄。", // MT_DV_HELP
        L"有一个设备没有恢复。主机无法切断 USB 端口的电源：请关闭主机，拔下设备 10 秒，重新插入后再开机。", // MT_DV_POWER
        L"现在重启吗？声音、网络或手柄可能中断最多半分钟。它们会自动恢复。", // MT_DV_ASK
        L"您正在使用的手柄依赖此设备，将会断开。如果没有恢复，请按手柄上的按键。", // MT_DV_ASK_PAD
        L"否", // MT_DV_NO
        L"是", // MT_DV_YES
        L"正在重启。您可以离开此页面：它会自动完成。", // MT_DV_RUNNING
        L"云游戏模式或云游戏期间无法操作。", // MT_DV_CLOUD
        L"正在下载或复制更新。请完成后重试。", // MT_DV_UPDATE
        L"主机仍在启动。请几秒后重试。", // MT_DV_BOOT
        L"共用：该设备的一部分不属于 AnyLink 360，例如 USB 驱动器。未对其进行操作。", // MT_DV_SHARED_HELP
        L"正在关闭设备。主机即将重启。", // MT_DV_CLOSING
        L"MANAGER 声音", // MT_CFG_SOUNDS
        L"声音音量", // MT_CFG_SOUND_VOLUME
        L"主机插件", // MT_PL_TITLE
        L"已加载", // MT_PL_LOADED
        L"已禁用", // MT_PL_OFF
        L"文件缺失", // MT_PL_MISSING
        L"%s 在主机启动时读取此文件。", // MT_PL_READS
        L"未使用：优先读取 %s。", // MT_PL_SHADOW
        L"在硬盘、USB 或存储卡上未找到 launch.ini 或 pploader.ini。如果在 USB 驱动器上，请插入后重新打开此页面。", // MT_PL_NONE
        L"A 禁用所选插件，或重新启用。不会删除其文件。", // MT_PL_HELP
        L"禁用此插件吗？它会留在列表中，您可以重新启用；ini 的副本将保存为 .anylink.bak。重启后生效。", // MT_PL_ASK_OFF
        L"重新启用此插件吗？它会回到原来的插槽或第一个空闲插槽。重启后生效。", // MT_PL_ASK_ON
        L"这是 AnyLink。重启后，它的手柄、蓝牙和网络将不可用：请准备一个 Xbox 360 手柄。要重新启用，请打开此 Manager 并回到此页面。", // MT_PL_ASK_SELF
        L"是，禁用", // MT_PL_YES_OFF
        L"是，启用", // MT_PL_YES_ON
        L"已保存。主机重启后生效。", // MT_PL_DONE
        L"使用 ABadAvatar 或 XeUnshackle 时，重启后请再次运行漏洞程序。", // MT_PL_RERUN
        L"此 launch.ini 位于主机的内置闪存中，AnyLink 不会写入。请用 DashLaunch 更改。", // MT_PL_FLASH
        L"文件在读取后已改变。未做任何更改；请查看列表后重试。", // MT_PL_E_CHANGED
        L"5 个插槽都已占用。请先禁用另一个插件。", // MT_PL_E_FULL
        L"无法安全读取或编辑此 ini：已损坏、是 UTF-16 格式或大于 16 KB。未做任何更改。", // MT_PL_E_READ
        L"无法保存更改。请检查驱动器是否有可用空间且未受写保护。", // MT_PL_E_WRITE
        L"主机日期不正确（如2005年）。请在测速页面按Y同步时钟。", // MT_M_TLS_CLOCK_BAD
        L"同步时钟", // MT_CLOCK_SYNC_BTN
        L"正在同步时钟...", // MT_CLOCK_SYNCING
        L"时钟已同步", // MT_CLOCK_SYNC_OK
        L"时钟同步失败", // MT_CLOCK_SYNC_FAIL
        L"退出时的主界面", // MT_CFG_EXIT_DASH
    },
    // ---------------------------------------------------------------- DA
    {
        L"BLUETOOTH", // MT_HUB_BT
        L"BLUETOOTH-LYD", // MT_HUB_AUDIO_BT
        L"USB-LYD", // MT_HUB_AUDIO_USB
        L"STYRING & UDSTYR", // MT_HUB_CONTROLS
        L"DIAGNOSTIK", // MT_HUB_DIAG
        L"INDSTILLINGER", // MT_HUB_CONFIG
        L"SPROG", // MT_LANGUAGE
        L"USB HID-OPTAGELSE", // MT_CTRL_CAPTURE
        L"BATTERI", // MT_CTRL_BATTERY
        L"VIRTUEL XINPUT-PAD", // MT_CTRL_VIRTUAL
        L"GENERISK HID (EKSP.)", // MT_CTRL_GENERIC
        L"TASTATUR / MUS", // MT_CTRL_KBM
        L"CONTROLLER-TEST / VIBRATION", // MT_CTRL_TEST
        L"TILDEL KNAPPER", // MT_CTRL_REMAP
        L"TIL", // MT_ON
        L"FRA", // MT_OFF
        L"AUTO", // MT_DEFAULT
        L"INGEN", // MT_NONE
        L"AKTIVERET", // MT_ENABLED
        L"DEAKTIVERET", // MT_DISABLED
        L"IKKE OPLYST", // MT_NO_REPORT
        L"KABLET", // MT_WIRED
        L"TILDEL STYRING", // MT_REMAP_TITLE
        L"Tryk på knappen for at tildele...", // MT_REMAP_WAIT
        L"Tildelt", // MT_REMAP_DONE
        L"Ingen knap registreret (timeout)", // MT_REMAP_TIMEOUT
        L"NULSTIL TIL AUTO", // MT_REMAP_RESET
        L"VÆLG", // MT_PROMPT_SELECT
        L"TILBAGE", // MT_PROMPT_BACK
        L"SKIFT", // MT_PROMPT_CHANGE
        L"GLEM BT", // MT_PROMPT_FORGET
        L"OPTAG", // MT_PROMPT_CAPTURE
        L"NULSTIL", // MT_PROMPT_RESET
        L"INDSTILLINGER GEMT", // MT_TOAST_SAVED
        L"TILSLUT ENHEDEN IGEN", // MT_TOAST_REPLUG
        L"TILDELING NULSTILLET", // MT_TOAST_RESET
        L"HID-OPTAGELSE FRA. Slå til i række 1 og tilslut igen.", // MT_CAPTURE_OFF
        L"INGEN HID-CONTROLLER TILSLUTTET (USB / BT)", // MT_NO_HID
        L"BLUETOOTH A2DP / HFP & LYDSTYRING", // MT_HUB_SUBTITLE
        L"AFSLUT", // MT_EXIT
        L"[TRYK A]", // MT_PRESS_A
        L"KLAR", // MT_READY
        L"INIT", // MT_INIT
        L"VENTER", // MT_WAITING
        L"AKTIV", // MT_ACTIVE
        L"FRI", // MT_FREE
        L"TILSLUTTET", // MT_CONNECTED
        L"IKKE TILGÆNGELIG", // MT_UNAVAILABLE
        L"PLUGIN AKTIVT: AnyLink360.xex", // MT_PLUGIN_ACTIVE
        L"ADVARSEL: PLUGIN AnyLink360.xex IKKE FUNDET", // MT_PLUGIN_NOT_FOUND
        L"PLUGIN PÅ DISK - GENSTART KONSOL", // MT_PLUGIN_ON_DISK
        L"INDLÆS AnyLink360.xex I DASHLAUNCH (launch.ini)", // MT_PLUGIN_MISSING_HINT
        L"TRYK (A) FOR AT PRØVE IGEN ELLER (B) TILBAGE", // MT_PLUGIN_RETRY_HINT
        L"SØG EFTER BT-ENHEDER", // MT_BT_SCAN
        L"STOP BT-SØGNING", // MT_BT_STOP_SCAN
        L"[SØGER...]", // MT_BT_SCANNING
        L"AFBRYD ENHED", // MT_BT_DISCONNECT
        L"GLEM GEMTE", // MT_BT_FORGET
        L"FORBIND", // MT_PROMPT_CONNECT
        L"AFBRYD", // MT_PROMPT_DISCONNECT
        L"V/H-LYDUDGANG & HFP-MIKROFONINDGANG", // MT_AUDIO_HDR
        L"BLUETOOTH-LYDSTYRKE", // MT_AUDIO_VOL
        L"LYDLØS", // MT_AUDIO_MUTE
        L"A2DP / HFP-TILSTAND", // MT_AUDIO_PROFILE
        L"440 HZ-TONE", // MT_AUDIO_TONE
        L"GEM CONFIG.INI", // MT_AUDIO_SAVE
        L"USB-ENHED", // MT_USB_DEVICE
        L"USB-KANALER", // MT_USB_CHANNELS
        L"USB-LYDSTYRKE", // MT_USB_VOL
        L"USB LYDLØS", // MT_USB_MUTE
        L"UDGANGSRUTE", // MT_USB_OUTPUT
        L"TEST KANALER", // MT_USB_TEST
        L"OPDATER LOG", // MT_DIAG_REFRESH
        L"SENESTE LINJER I AnyLink360.log:", // MT_DIAG_LOG_HDR
        L"GEM KONFIGURATION", // MT_CFG_SAVE
        L"GENOPRET SIDSTE BT", // MT_CFG_RECONNECT
        L"GLEM GEMTE BT", // MT_CFG_FORGET
        L"KONTROLLER IPC", // MT_CFG_IPC
        L"TEMA / FARVE", // MT_THEME
        L"TIL DASHBOARD", // MT_CFG_EXIT
        L"GRØN", // MT_THEME_GREEN
        L"BLÅ", // MT_THEME_BLUE
        L"RØD", // MT_THEME_RED
        L"ORANGE", // MT_THEME_ORANGE
        L"LILLA", // MT_THEME_PURPLE
        L"GAMEPAD-TEST & VIBRATION", // MT_TESTER_TITLE
        L"HOLD X: VIBRER  |  HOLD Y: RYD MIN/MAKS  |  HOLD B: TILBAGE", // MT_TESTER_HOLD_HINT
        L"VIBRERER VALGT SPILLER (0,7 S)", // MT_TESTER_VIB_TOAST
        L"INGEN CONTROLLER PÅ DENNE PORT", // MT_TESTER_NO_PAD
        L"A = OPTAG | VENSTRE/HØJRE = SKIFT | X = NULSTIL", // MT_REMAP_HINT
        L"AFBRYD BT-CONTROLLERE", // MT_CTRL_DISCONNECT_PADS
        L"NULSTIL KNAPTILDELING", // MT_CTRL_RESET_REMAP
        L"FABRIKSNULSTIL (ALT + BT)", // MT_CFG_FACTORY_RESET
        L"AFBRYDER BT-CONTROLLERE...", // MT_TOAST_PADS_DISCONNECTED
        L"TRYK A IGEN FOR AT BEKRÆFTE FABRIKSNULSTILLING", // MT_TOAST_FACTORY_CONFIRM
        L"FABRIKSNULSTILLET - ALLE BT GLEMT", // MT_TOAST_FACTORY_DONE
        L"AFBR. PADS", // MT_PROMPT_DISC_PADS
        L"Enhed glemt og slettet", // MT_TOAST_FORGOTTEN
        L"Kunne ikke glemme enhed", // MT_TOAST_FORGET_FAIL
        L"Gemt enhed glemt (ren konfig)", // MT_TOAST_FORGOTTEN_CONFIG
        L"Fejl ved sletning af enhed", // MT_TOAST_FORGET_CONFIG_FAIL
        L"Afbryder BT-enhed...", // MT_TOAST_DISCONNECTING
        L"Stopper BT-søgning...", // MT_TOAST_STOP_SCAN
        L"Søger efter enheder...", // MT_TOAST_SCANNING
        L"BT-adapter ikke klar", // MT_TOAST_ADAPTER_NOT_READY
        L"Afbryder aktiv forbindelse...", // MT_TOAST_DISCONNECTING_LINK
        L"Starter ACL/AVDTP-forbindelse...", // MT_TOAST_CONNECTING_LINK
        L"Kunne ikke starte forbindelse", // MT_TOAST_CONNECT_FAIL
        L"Lyd slået fra", // MT_TOAST_AUDIO_MUTED
        L"Lyd slået til", // MT_TOAST_AUDIO_UNMUTED
        L"CHAT-TILSTAND: HFP + MIK (8KHZ SCO)", // MT_TOAST_PROFILE_CHAT
        L"SPIL-TILSTAND: A2DP STEREO (48KHZ)", // MT_TOAST_PROFILE_GAME
        L"440HZ-TONE TIL", // MT_TOAST_TONE_ON
        L"440HZ-TONE FRA", // MT_TOAST_TONE_OFF
        L"Lyd og profil gemt i config.ini", // MT_TOAST_AUDIO_SAVED
        L"USB-LYD: brug en UAC1-DAC/headset og tilslut igen", // MT_TOAST_USB_DAC_HINT
        L"USB-lyd slået fra", // MT_TOAST_USB_MUTED
        L"USB-lyd slået til", // MT_TOAST_USB_UNMUTED
        L"Tester USB-kanaler (600 ms hver)...", // MT_TOAST_TESTING_CHANNELS
        L"CONFIG.INI GEMT (BT + USB)", // MT_TOAST_CONFIG_SAVED_BT_USB
        L"HID-OPTAGELSE TIL: TILSLUT CONTROLLEREN IGEN", // MT_TOAST_HID_ON
        L"HID-OPTAGELSE FRA", // MT_TOAST_HID_OFF
        L"VIRTUEL XINPUT-PAD AKTIVERET", // MT_TOAST_PAD_ON
        L"VIRTUEL XINPUT-PAD DEAKTIVERET", // MT_TOAST_PAD_OFF
        L"GENERISK HID TIL: TILSLUT CONTROLLEREN IGEN", // MT_TOAST_GENERIC_ON
        L"GENERISK HID FRA", // MT_TOAST_GENERIC_OFF
        L"TASTATUR/MUS-HID TIL: TILSLUT IGEN (EKSP.)", // MT_TOAST_KBM_ON
        L"TASTATUR/MUS-HID FRA", // MT_TOAST_KBM_OFF
        L"ANYLINK360.LOG OPDATERET", // MT_TOAST_LOG_UPDATED
        L"CONFIG.INI GEMT", // MT_TOAST_CONFIG_SAVED
        L"GENOPRETTER SIDSTE ENHED...", // MT_TOAST_RECONNECTING
        L"INGEN TIDLIGERE ENHED I CONFIG.INI", // MT_TOAST_NO_PREV
        L"IPC v3.1 AKTIV (AnyLink360.xex)", // MT_TOAST_IPC_ACTIVE
        L"PLUGIN IKKE REGISTRERET", // MT_TOAST_PLUGIN_MISSING
        L"TILSLUTTET (STARTER...)  %04X:%04X", // MT_DEV_INIT_FORMAT
        L"IKKE FUNDET - TILSLUT EN UAC1-DAC/HEADSET", // MT_DEV_NOT_DETECTED
        L"INGEN FEJL", // MT_NO_ERRORS
        L"[INGEN CONTROLLER]", // MT_PAD_NONE
        L"CONTROLLER", // MT_TAG_PAD
        L"TASTATUR", // MT_TAG_KEYBOARD
        L"MUS", // MT_TAG_MOUSE
        L"[Lyd] ", // MT_TAG_AUDIO
        L"FORBINDER ACL...", // MT_STATE_CONNECTING_ACL
        L"ACL TILSLUTTET", // MT_STATE_ACL_CONNECTED
        L"A2DP-LYD AKTIV", // MT_STATUS_A2DP_ACTIVE
        L"FORBINDELSESFEJL", // MT_STATUS_LINK_ERROR
        L"AUTO USB>BT", // MT_ROUTE_AUTO_USB_BT
        L"KUN BT", // MT_ROUTE_BT_ONLY
        L"KUN USB", // MT_ROUTE_USB_ONLY
        L"USB-LYD DEAKTIVERET (usb_audio_enabled=0 i config.ini)", // MT_USB_AUDIO_DISABLED
        L"AnyLink360.log IKKE FUNDET i Apps\\AnyLink 360", // MT_LOG_NOT_FOUND
        L"%s [%s] | %s | %04X:%04X | %u ENHEDER", // MT_DEVICES_FORMAT
        L"GUIDET TILDELING (GUIDE)", // MT_REMAP_WIZARD
        L"BYT A / B", // MT_REMAP_SWAP_AB
        L"GUIDET TILDELING STARTET", // MT_WIZ_START
        L"TRIN SPRUNGET OVER", // MT_WIZ_SKIP
        L"GUIDET TILDELING FÆRDIG", // MT_WIZ_DONE
        L"X = SPRING OVER NU", // MT_WIZ_SKIP_NOW
        L"%u S TILBAGE", // MT_WIZ_SECONDS
        L"VENSTRE STICK: SKUB MOD HØJRE", // MT_AXIS_LX
        L"VENSTRE STICK: SKUB OP", // MT_AXIS_LY
        L"HØJRE STICK: SKUB MOD HØJRE", // MT_AXIS_RX
        L"HØJRE STICK: SKUB OP", // MT_AXIS_RY
        L"A / B BYTTET", // MT_TOAST_SWAP_AB_ON
        L"A / B GENDANNET", // MT_TOAST_SWAP_AB_OFF
        L"GUIDET TILDELING ANNULLERET", // MT_WIZ_CANCELLED
        L"VENTER", // MT_STATE_IDLE
        L"ÅBNER L2CAP...", // MT_STATE_OPENING_L2CAP
        L"FORHANDLER AVDTP...", // MT_STATE_NEGOTIATING_AVDTP
        L"HFP/SCO-TALE AKTIV", // MT_STATE_HFP_ACTIVE
        L"UKENDT", // MT_STATE_UNKNOWN
        L"ADAPTER: %s | HCI %s | %04X:%04X", // MT_ADAPTER_FORMAT
        L"LYDST./LYDLØS/TILST.", // MT_CFG_SAVE_HINT
        L"[STARTER]", // MT_STATE_STARTING
        L"NEUTRAL", // MT_STATE_NEUTRAL
        L"SAMMENSAT", // MT_TAG_COMPOSITE
        L"AVANCERET TILSTAND", // MT_ADVANCED_MODE
        L"AVANCERET TILSTAND TIL", // MT_ADVANCED_ON
        L"AVANCERET TILSTAND FRA", // MT_ADVANCED_OFF
        L"TILSLUT EN CONTROLLER (USB / BLUETOOTH)", // MT_CONNECT_PAD_HINT
        L"TASTATUR & MUS", // MT_KBM_TITLE
        L"AKTIVER TASTATUR / MUS", // MT_KBM_ENABLE
        L"MUSEFØLSOMHED", // MT_KBM_SENS
        L"MUSENS DØDZONE", // MT_KBM_DEAD
        L"INVERTER MUS Y", // MT_KBM_INVERT
        L"TILDEL TASTATUR", // MT_KBM_REMAP_KEYS
        L"TILDEL MUS", // MT_KBM_REMAP_MOUSE
        L"NULSTIL TASTATUR / MUS", // MT_KBM_RESET
        L"TRYK PÅ EN TAST...", // MT_KBM_PRESS_KEY
        L"TRYK PÅ EN MUSEKNAP...", // MT_KBM_PRESS_MOUSE
        L"TASTATUR/MUS-TILDELING TIL (TILSLUT IGEN OM NØDV.)", // MT_KBM_MAP_ON
        L"TASTATUR/MUS-TILDELING FRA", // MT_KBM_MAP_OFF
        L"TEST AF ANALOG STICK", // MT_ANALOG_TITLE
        L"VENSTRE STICK", // MT_ANALOG_LEFT
        L"HØJRE STICK", // MT_ANALOG_RIGHT
        L"BEVÆG STICKS OG TRIGGERE", // MT_ANALOG_HINT
        L"DØDZONE", // MT_ANALOG_DZ
        L"INDE", // MT_ANALOG_INSIDE
        L"UDE", // MT_ANALOG_OUTSIDE
        L"FØLG PRIKKEN (CIRKELTEST)", // MT_ANALOG_FOLLOW
        L"CONTROLLER-UDSEENDE", // MT_LAYOUTS_TITLE
        L"VENSTRE/HØJRE ELLER A: SKIFT DESIGN", // MT_LAYOUTS_HINT
        L"MÅL SPRUNGET OVER (FRA)", // MT_REMAP_TARGET_OFF
        L"MÅL NULSTILLET (AUTO)", // MT_REMAP_TARGET_AUTO
        L"UNDTAGELSE FJERNET", // MT_EXC_REMOVED
        L"SPIL UDELUKKET (EMULERING FRA)", // MT_EXC_ADDED
        L"LISTE OPDATERET", // MT_LIST_UPDATED
        L"HOLD START+BACK 2S: ANNULLER  |  VENT 8S: SPRING OVER", // MT_WIZ_HOLD_CANCEL
        L"DS4/PS5 USB-LYD", // MT_DS4_AUDIO
        L"VENSTRE STICK -> D-PAD (HITBOX)", // MT_REMAP_LS_TO_DPAD
        L"VENSTRE STICK -> D-PAD TIL", // MT_TOAST_LS_DPAD_ON
        L"VENSTRE STICK -> D-PAD FRA", // MT_TOAST_LS_DPAD_OFF
        L"OPSÆTNINGSGUIDE / FULD INSTALLATION", // MT_INST_MENU_ITEM
        L"OPSÆTNINGSGUIDE v6.1", // MT_INST_TITLE
        L"1/5  VÆLG SPROG", // MT_INST_STEP_LANG
        L"2/5  KONSOLTYPE", // MT_INST_STEP_HACK
        L"3/5  KILDE & VALG", // MT_INST_STEP_OPTS
        L"4/5  DASHLAUNCH-SLOTS", // MT_INST_STEP_SLOTS
        L"5/5  INSTALLERER ANYLINK 360", // MT_INST_STEP_RUN
        L"Vælg dit sprog for at starte opsætningen (skifter straks).", // MT_INST_LANG_HINT
        L"RGH / JTAG / RGH3  (launch.ini på Hdd1:)", // MT_INST_HACK_RGH
        L"ABadAvatar + XeUnshackle  (launch.ini på Usb0:)", // MT_INST_HACK_XE
        L"Peer Pressure + pploader  (Eksperimentel)", // MT_INST_HACK_PP
        L"INSTALLATIONSKILDE", // MT_INST_SRC
        L"GITHUB (ONLINE)", // MT_INST_SRC_ONLINE
        L"LOKALE FILER (OFFLINE)", // MT_INST_SRC_LOCAL
        L"MÅLDREV", // MT_INST_DRIVE
        L"AKTIVER USB-ETHERNET (1G / 100M)", // MT_INST_USB_ETH
        L"PLUGIN-SLOT", // MT_INST_SLOT_LABEL
        L"AUTO (FØRSTE FRIE)", // MT_INST_SLOT_AUTO
        L"FJERN MARKEREDE PLUGINS", // MT_INST_RM_CONFLICTS
        L"START INSTALLATION NU", // MT_INST_START_BTN
        L"NÆSTE", // MT_INST_NEXT
        L"VIDERE TIL MANAGER", // MT_INST_SKIP
        L"GENSTART KONSOL", // MT_INST_REBOOT
        L"PRØV IGEN", // MT_INST_RETRY
        L"ÅBN MANAGER", // MT_INST_OPEN_MGR
        L"FUNDET", // MT_INST_DETECTED_TAG
        L"RGH / JTAG / RGH3: AnyLink360.xex og launch.ini installeres på Hdd1:.", // MT_INST_TIP_RGH
        L"ABadAvatar + XeUnshackle: AnyLink360.xex på Hdd1:, launch.ini gemmes på Usb0:\\launch.ini.", // MT_INST_TIP_XE
        L"Peer Pressure + pploader: AnyLink360.xex og pploader.ini lægges i Hdd1:\\PeerPressure\\.", // MT_INST_TIP_PP
        L"Tidligere AnyLink-version fundet -> erstattes med den nyeste version.", // MT_INST_OLD_FOUND
        L"Modstridende plugins fundet: gå op for at markere dem, der skal fjernes.", // MT_INST_CONFLICTS_FOUND
        L"OPDATERING TILGÆNGELIG PÅ GITHUB", // MT_INST_UPD_TITLE
        L"En nyere version af AnyLink 360 er tilgængelig. Installer nu eller vent til senere?", // MT_INST_UPD_BODY
        L"INSTALLER OPDATERING NU", // MT_INST_UPD_NOW
        L"SPRING OVER NU", // MT_INST_UPD_SKIP
        L"FRI", // MT_INST_SLOT_FREE
        L"KONFLIKT", // MT_INST_SLOT_CONFLICT
        L"CLOUD GAMING-TILSTAND (GODSTIX/NEXUSPLAY)", // MT_CLOUD_MODE_LABEL
        L"GENSTART PÅKRÆVET", // MT_CLOUD_MODE_RESTART
        L"Cloud gaming-tilstand TIL. AmpJack og Bluetooth-lyd kan ikke bruges i denne tilstand. Genstart konsollen for at anvende.", // MT_CLOUD_MODE_ON
        L"Cloud gaming-tilstand FRA. AmpJack og Bluetooth-lyd kan bruges igen. Genstart konsollen for at anvende.", // MT_CLOUD_MODE_OFF
        L"INVERTER MUS X", // MT_KBM_INVERT_X
        L"MUS TIL HØJRE STICK", // MT_KBM_MOUSE_TO_STICK
        L"CLOUD-AFSLUTNINGSRETTELSER (EKSP.)", // MT_CLOUD_EXIT_FIX_LABEL
        L"DIREKTE SIGTE (MOUSEHOOK)", // MT_KBM_MOUSEHOOK
        L"TILFØJ AnyLink360.xex TIL Hdd:\\pploader.ini (Plugin1-5)", // MT_PLUGIN_MISSING_HINT_PP
        L"PPLOADER INDLÆSTE IKKE AnyLink360.xex - SE manager.log", // MT_PLUGIN_PP_NOT_LOADED
        L"TITLE ID", // MT_MH_TITLE_ID
        L"KAMERA", // MT_MH_CAMERA
        L"KAMERA FUNDET", // MT_MH_CAMERA_MATCHED
        L"INTET KAMERA", // MT_MH_NO_CAMERA
        L"TASTATUR/MUS-INPUT", // MT_MH_KBM_INPUT
        L"KAMERALINJER", // MT_MH_CAMERA_LINES
        L"SIDST BRUGT", // MT_MH_LAST_USE
        L"OPDATER", // MT_MH_REFRESH
        L"STATUS OPDATERET", // MT_MH_REFRESHED
        L"ENHEDSRAPPORT", // MT_DEVREP_TITLE
        L"OPRET", // MT_DEVREP_GENERATE
        L"INGEN ENHEDER SET", // MT_DEVREP_EMPTY
        L"TRYK PÅ KNAPPER PÅ ENHEDEN UNDER OPTAGELSEN", // MT_DEVREP_HINT
        L"OPTAGER", // MT_DEVREP_CAPTURING
        L"SKRIVER RAPPORT", // MT_DEVREP_WRITING
        L"GEMT", // MT_DEVREP_SAVED
        L"RAPPORT MISLYKKEDES", // MT_DEVREP_ERROR
        L"IKKE I BRUG", // MT_DEVREP_UNUSED
        L"FIRMWARE MANGLER", // MT_BT_FW_MISSING
        L"AIC8800-FIRMWARE MANGLER. INSTALLER DEN FRA ANYLINK-PAKKEN", // MT_BT_FW_AIC_MISSING
        L"AIC8800-FIRMWARE BESKADIGET. SLET AnyLink\\firmware\\aic8800 HVIS DU HAR DEN OG GENINSTALLER", // MT_BT_FW_AIC_CORRUPT
        L"INDLÆSNING AF AIC8800-FIRMWARE FEJLEDE. TAG ADAPTEREN UD OG SÆT DEN I IGEN", // MT_BT_FW_AIC_FAILED
        L"WI-FI: STARTER ADAPTEREN", // MT_WIFI_STARTING
        L"WI-FI: AIC8800-FIRMWARE MANGLER. INSTALLER DEN FRA ANYLINK-PAKKEN", // MT_WIFI_FW_MISSING
        L"WI-FI: AIC8800-FIRMWARE BESKADIGET. SLET AnyLink\\firmware\\aic8800 HVIS DU HAR DEN OG GENINSTALLER", // MT_WIFI_FW_CORRUPT
        L"WI-FI: ADAPTERFEJL. TAG DEN UD OG SÆT DEN I IGEN", // MT_WIFI_ERROR
        L"WI-FI: SØGER EFTER NETVÆRK", // MT_WIFI_SEARCHING
        L"WI-FI: INTET GEMT NETVÆRK. VÆLG ET I WI-FI-MENUEN", // MT_WIFI_NO_NETWORK
        L"WI-FI: FORBINDER", // MT_WIFI_CONNECTING
        L"WI-FI: FORKERT ADGANGSKODE. ÅBN NETVÆRKET I WI-FI-MENUEN OG SKIFT DEN", // MT_WIFI_WRONG_KEY
        L"WI-FI: GEMT NETVÆRK IKKE INDEN FOR RÆKKEVIDDE", // MT_WIFI_NOT_FOUND
        L"WI-FI: NETVÆRKETS SIKKERHED SVARER IKKE TIL DET GEMTE ELLER UNDERSTØTTES IKKE", // MT_WIFI_SECURITY
        L"WI-FI: FORBINDELSE TABT, PRØVER IGEN", // MT_WIFI_RETRYING
        L"WI-FI: TILSLUTTET", // MT_WIFI_CONNECTED
        L"WI-FI: ADAPTERFILER MANGLER ELLER ER BESKADIGET. GENINSTALLER ANYLINK ELLER KOPIER MAPPEN firmware IGEN", // MT_WIFI_FW_REPAIR
        L"WI-FI: FRA", // MT_WIFI_OFF
        L"WI-FI: VÆLG ET NETVÆRK. INGEN AF DE GEMTE FORBINDER AF SIG SELV", // MT_WIFI_PICK_NETWORK
        L"WI-FI: INGEN DRIVER VIRKEDE MED DENNE ADAPTER. PRØV EN ANDEN USB-PORT OG GENSTART KONSOLLEN", // MT_WIFI_NO_DRIVER
        L"WI-FI: IKKE NOK HUKOMMELSE, PRØVER SELV IGEN", // MT_WIFI_LOW_MEMORY
        L"WI-FI", // MT_WIFI_TITLE
        L"ADAPTER", // MT_WIFI_ADAPTER
        L"LAND", // MT_WIFI_COUNTRY
        L"GEMTE NETVÆRK", // MT_WIFI_SAVED_NETS
        L"SØG EFTER NETVÆRK", // MT_WIFI_SCAN
        L"SØGER...", // MT_WIFI_SCANNING
        L"SKJULT NETVÆRK", // MT_WIFI_HIDDEN
        L"ÅBENT", // MT_WIFI_OPEN
        L"ERHVERV", // MT_WIFI_BUSINESS
        L"FORBIND AUTOMATISK", // MT_WIFI_AUTOJOIN
        L"SIKKERHED", // MT_WIFI_SECURITY_ROW
        L"SKIFT ADGANGSKODE", // MT_WIFI_CHANGE_PASS
        L"GLEM DETTE NETVÆRK", // MT_WIFI_FORGET
        L"MANUEL", // MT_WIFI_MANUAL
        L"SIGNAL", // MT_WIFI_SIGNAL
        L"WI-FI: INGEN ADAPTER. TILSLUT EN KOMPATIBEL USB WI-FI-ADAPTER", // MT_WIFI_NO_ADAPTER
        L"GENSTART KONSOLLEN FOR AT SLÅ WI-FI HELT TIL", // MT_WIFI_RESTART_ON
        L"INGEN NETVÆRK FUNDET. FLYT ADAPTEREN TÆTTERE PÅ ROUTEREN OG SØG IGEN", // MT_WIFI_EMPTY
        L"INGEN GEMTE NETVÆRK ENDNU. GÅ TILBAGE OG VÆLG ET FRA LISTEN", // MT_WIFI_EMPTY_SAVED
        L"DET AKTIVE PLUGIN ER ÆLDRE END DENNE MANAGER OG HAR INGEN WI-FI-MENU. OPDATER DET I INDSTILLINGER OG GENSTART KONSOLLEN", // MT_WIFI_OLD_PLUGIN
        L"LANDET BESTEMMER TILLADTE KANALER OG SENDESTYRKE. AUTO ER DET SIKRE VALG", // MT_WIFI_COUNTRY_HINT
        L"LAND GEMT. GENSTART KONSOLLEN FOR AT ANVENDE DET", // MT_WIFI_COUNTRY_SAVED
        L"SØGNING AFBRYDER FORBINDELSEN I NOGLE SEKUNDER", // MT_WIFI_SCAN_HINT
        L"NETVÆRK GEMT. FORBINDER...", // MT_WIFI_JOINING
        L"NETVÆRK GLEMT", // MT_WIFI_FORGOTTEN
        L"DEN GEMTE ADGANGSKODE SLETTES. TRYK A IGEN FOR AT BEKRÆFTE", // MT_WIFI_FORGET_ASK
        L"UGYLDIG ADGANGSKODE: 8 TIL 63 BOGSTAVER, TAL ELLER TEGN, UDEN ACCENTER", // MT_WIFI_BAD_PASS
        L"UGYLDIGT NAVN: HØJST 32 TEGN", // MT_WIFI_BAD_SSID
        L"KONSOLTASTATURET KUNNE IKKE ÅBNES. PRØV IGEN", // MT_WIFI_KB_FAIL
        L"IKKE PLADS TIL FLERE NETVÆRK. GLEM ET FØRST", // MT_WIFI_FULL
        L"DET LYKKEDES IKKE. PRØV IGEN OM NOGLE SEKUNDER", // MT_WIFI_FAILED
        L"wifi.ini KUNNE IKKE GEMMES. TJEK FRI PLADS PÅ DREVET", // MT_WIFI_FILE_ERROR
        L"DENNE ADAPTER HAR KUN ÉN DRIVER: DER ER INTET AT VÆLGE", // MT_WIFI_ONE_DRIVER
        L"DEN DRIVER FEJLEDE ALLEREDE. GENSTART KONSOLLEN FOR AT PRØVE IGEN", // MT_WIFI_DRIVER_TRIED
        L"DETTE NETVÆRK BRUGER GAMMEL SIKKERHED (WEP, WPA ELLER TKIP). SÆT ROUTEREN TIL WPA2 ELLER WPA3", // MT_WIFI_B_OLD
        L"DETTE NETVÆRK KRÆVER WPA3, SOM DENNE ADAPTER IKKE UNDERSTØTTER. TILLAD WPA2 PÅ ROUTEREN", // MT_WIFI_B_WPA3
        L"DENNE ROUTER BRUGER TIDLIG WPA3 (UDEN H2E). OPDATER DEN ELLER TILLAD WPA2", // MT_WIFI_B_H2E
        L"DENNE TYPE NETVÆRK UNDERSTØTTES IKKE. KUN ÅBNE, WPA2- OG WPA3-HJEMMENETVÆRK VIRKER", // MT_WIFI_B_OTHER
        L"Wi-Fi-adgangskode", // MT_WIFI_KB_PASS
        L"8 til 63 tegn", // MT_WIFI_KB_PASS_HINT
        L"8 til 63 tegn, eller tomt hvis der ingen kode er", // MT_WIFI_KB_PASS_OPEN
        L"Netværksnavn", // MT_WIFI_KB_SSID
        L"Præcis som på routeren, med store og små bogstaver", // MT_WIFI_KB_SSID_HINT
        L"DIREKTE SIGTE-FØLSOMHED", // MT_MH_SENS
        L"DIREKTE SIGTE: INVERTER X", // MT_MH_INVERT_X
        L"DIREKTE SIGTE: INVERTER Y", // MT_MH_INVERT_Y
        L"STATUS", // MT_MH_STATUS
        L"YAW / PITCH", // MT_MH_ANGLES
        L"AFVISTE SKRIVNINGER", // MT_MH_REJECTED
        L"SIDSTE SPIL", // MT_MH_LAST_GAME
        L"SIDSTE SPIL YAW / PITCH", // MT_MH_LAST_ANGLES
        L"LINJER I KAMERAFIL", // MT_MH_FILE
        L"IMPORTER FRA Usb0:\\", // MT_MH_IMPORT_USB
        L"IMPORTER FRA Hdd1:\\", // MT_MH_IMPORT_HDD
        L"NYE %u  UGYLDIGE %u  DUBLETTER %u  INGEN PLADS %u", // MT_MH_IMPORTED
        L"FIL IKKE FUNDET", // MT_MH_NO_FILE
        L"INGEN KAMERALINJER", // MT_MH_NO_LINES
        L"KUNNE IKKE GEMME", // MT_MH_SAVE_FAIL
        L"KAMERA AKTIVT", // MT_MHR_OK
        L"INTET SPIL", // MT_MHR_NO_TITLE
        L"INGEN LINJE FOR DETTE SPIL", // MT_MHR_NO_LINE
        L"ANDEN VERSION ELLER STEMPEL", // MT_MHR_OTHER_BUILD
        L"PROGRAMFIL KAN IKKE LÆSES", // MT_MHR_IDENTITY
        L"UGYLDIG LINJE", // MT_MHR_BAD_LINE
        L"ADRESSE AFVIST", // MT_MHR_ADDRESS
        L"USTABIL POINTER", // MT_MHR_POINTER
        L"USANDSYNLIG VÆRDI", // MT_MHR_VALUE
        L"SKRIVNING BLOKERET", // MT_MHR_WRITE
        L"TASTATUR/MUS INAKTIV", // MT_MHR_KBM_OFF
        L"CLOUD-TILSTAND", // MT_MHR_CLOUD
        L"FEJLSIKRET TILSTAND", // MT_MHR_SAFE
        L"RAT / GUITARER / PEDALER", // MT_PERIPH_TITLE
        L"ENHED", // MT_PERIPH_DEVICE
        L"ENHEDSTYPE", // MT_PERIPH_TYPE
        L"GAMEPAD", // MT_PERIPH_GAMEPAD
        L"GUITAR", // MT_PERIPH_GUITAR
        L"TROMMER", // MT_PERIPH_DRUMS
        L"RAT", // MT_PERIPH_WHEEL
        L"PEDALER", // MT_PERIPH_PEDALS
        L"GEM FOR", // MT_PERIPH_SCOPE
        L"ALLE SPIL", // MT_PERIPH_ALL_GAMES
        L"STYRING", // MT_PERIPH_STEER
        L"SPEEDER", // MT_PERIPH_ACCEL
        L"BREMSE", // MT_PERIPH_BRAKE
        L"KOBLING", // MT_PERIPH_CLUTCH
        L"KOBLINGSUDGANG", // MT_PERIPH_CLUTCH_OUT
        L"DØDZONE", // MT_PERIPH_DEADZONE
        L"STYREFØLSOMHED", // MT_PERIPH_SENS
        L"GEAR OP-KNAP (RB)", // MT_PERIPH_GEAR_UP
        L"GEAR NED-KNAP (LB)", // MT_PERIPH_GEAR_DOWN
        L"GEM", // MT_PERIPH_SAVE
        L"SLET PROFIL", // MT_PERIPH_DELETE
        L"INGEN USB / BT-CONTROLLER TILSLUTTET", // MT_PERIPH_NO_DEVICE
        L"CENTRER RATTET ELLER SLIP PEDALEN, OG TRYK A", // MT_PERIPH_REST
        L"DREJ HELT TIL BEGGE SIDER, OG TRYK A", // MT_PERIPH_MOVE_STEER
        L"TRÆD PEDALEN HELT I BUND, OG TRYK A", // MT_PERIPH_MOVE_PEDAL
        L"FOR LIDT BEVÆGELSE", // MT_PERIPH_NO_MOVE
        L"PROFIL SLETTET", // MT_PERIPH_DELETED
        L"IKKE GEMT", // MT_PERIPH_UNSAVED
        L"Fundet", // MT_WLS_DETECTED
        L"Firmware mangler", // MT_WLS_FW_MISSING
        L"FW-fejl", // MT_WLS_FW_ERROR
        L"Klar", // MT_READY_WORD
        L"Ikke tilsluttet", // MT_NOT_CONNECTED
        L"Ikke tilgængelig (kerne != 17559)", // MT_ENET_UNSUPPORTED
        L"Hook-konflikt", // MT_ENET_HOOK
        L"Venter på adapter", // MT_ENET_WAITING
        L"Starter", // MT_ENET_INIT
        L"Ingen forbindelse (intet kabel)", // MT_ENET_LINKDOWN
        L"Tilsluttet", // MT_ENET_CONNECTED
        L"Deaktiveret", // MT_ENET_DISABLED
        L"HASTIGHEDSTEST", // MT_SPEEDTEST
        L"Plugin ikke aktivt; lokale filer kontrolleret.", // MT_FW_LOCAL_ONLY
        L"Plugin fandt standardfirmwaren.", // MT_FW_PLUGIN_OK
        L"Plugin fandt ikke firmware på den sti.", // MT_FW_PLUGIN_NO
        L"Vent på, at den igangværende handling afsluttes.", // MT_WAIT_OPERATION
        L"DS4/DualSense USB-lyd TIL (tilslut controller igen).", // MT_DS4_ON
        L"DS4/DualSense USB-lyd FRA (standard).", // MT_DS4_OFF
        L"Genstart konsollen for at anvende USB-Ethernet", // MT_RESTART_USBETH
        L"ANNULLER", // MT_CANCEL
        L"TJEK PLUGIN", // MT_VERIFY_PLUGIN
        L"INSTALLER PAKKE", // MT_INSTALL_PACK
        L"PRØV IGEN", // MT_RETRY
        L"START", // MT_START
        L"HASTIGHEDSTEST FOR INTERNET", // MT_SPD_HEADER
        L"Server", // MT_SPD_SERVER
        L"PING (TCP)", // MT_SPD_PING
        L"DOWNLOAD (HTTPS)", // MT_SPD_DOWNLOAD
        L"MÅLER PING...", // MT_SPD_MEAS_PING
        L"MÅLER DOWNLOAD...", // MT_SPD_MEAS_DL
        L"FULDFØRT", // MT_SPD_COMPLETED
        L"ANNULLERET", // MT_SPD_CANCELLED
        L"FEJL", // MT_ERROR_WORD
        L"Målinger", // MT_SPD_SAMPLES
        L"Seneste", // MT_SPD_LAST
        L"Hentet", // MT_SPD_DOWNLOADED
        L"Status", // MT_PROGRESS
        L"Snit", // MT_SPD_AVERAGE
        L"Tryk A for at starte testen.", // MT_SPD_PRESS_A
        L"GENSTART", // MT_RESTART_WORD
        L"GENSTARTER", // MT_RESTARTING
        L"EMULERING PR. SPIL", // MT_EXC_TITLE
        L"OPDATER", // MT_UPDATE_TITLE
        L"UDELUK / MEDTAG", // MT_EXC_TOGGLE
        L"FJERN", // MT_REMOVE
        L"OPDATER", // MT_REFRESH
        L"TJEK", // MT_CHECK
        L"VIBRATION", // MT_VIBRATION
        L"IMPULS-TRIGGERE", // MT_IMPULSE
        L"OPDATER (GITHUB)", // MT_CFG_UPDATE
        L"FIRMWARE (GITHUB)", // MT_CFG_FIRMWARE
        L"BEKRÆFT [A]", // MT_CONFIRM_A
        L"[ALT + BT]", // MT_ALL_BT
        L"GUITARTILSTAND: TIL", // MT_GUITAR_ON
        L"GUITARTILSTAND: FRA", // MT_GUITAR_OFF
        L"PROFIL GEMT", // MT_PROFILE_SAVED
        L"PROFIL INDLÆST", // MT_PROFILE_LOADED
        L"PROFIL SLETTET", // MT_PROFILE_DELETED
        L"INGEN PROFIL", // MT_NO_PROFILE
        L"MIK-MEDHØR TIL", // MT_MIC_MONITOR_ON
        L"MIK-MEDHØR FRA", // MT_MIC_MONITOR_OFF
        L"GUIDE-PANEL TIL", // MT_GUIDE_ON
        L"GUIDE-PANEL FRA", // MT_GUIDE_OFF
        L"PLUGIN INDLÆST, INTET IPC-SVAR", // MT_PS_NO_IPC
        L"Opdater Manager og plugin, og genstart.", // MT_PS_NO_IPC_HINT
        L"IKKE OPFØRT I INI", // MT_PS_NOT_LISTED
        L"Tryk X for at reparere.", // MT_PS_NOT_LISTED_HINT
        L"ALLE 5 SLOTS ER I BRUG", // MT_PS_SLOTS_BUSY
        L"Frigør ét slot i ini-filen, og reparer.", // MT_PS_SLOTS_BUSY_HINT
        L"OPFØRT, MEN .XEX MANGLER", // MT_PS_XEX_MISSING
        L"OPFØRT, IKKE INDLÆST", // MT_PS_NOT_LOADED
        L"Genstart. Stadig fra: tjek DashLaunch eller variant.", // MT_PS_NOT_LOADED_DL
        L"Kør XeUnShackle igen, og åbn derefter Manager.", // MT_PS_NOT_LOADED_XE
        L"Kør Peer Pressure + pploader igen.", // MT_PS_NOT_LOADED_PP
        L"REPARER", // MT_REPAIR
        L"REPARER PLUGIN", // MT_CFG_REPAIR
        L"Forbereder installation...", // MT_IMSG_START
        L"Henter og kontrollerer plugin...", // MT_IMSG_PLUGIN
        L"Gemmer Manager og indstillinger...", // MT_IMSG_FINAL
        L"Lager ikke tilgængeligt eller skrivebeskyttet. Intet ændret.", // MT_IERR_STORAGE
        L"Kan ikke læse ini sikkert. Intet ændret.", // MT_IERR_INI_READ
        L"Det slot bruges af et andet plugin. Vælg et andet.", // MT_IERR_SLOT_FOREIGN
        L"Alle 5 slots er optaget. Frigør ét og prøv igen.", // MT_IERR_SLOTS_FULL
        L"Plugin-fil ikke fundet. Intet ændret.", // MT_IERR_SOURCE
        L"Plugin-fil beskadiget. Intet ændret.", // MT_IERR_DAMAGED
        L"Filen er til en anden variant. Intet ændret.", // MT_IERR_VARIANT
        L"Kunne ikke kopiere plugin (disk fuld?). Tidligere beholdt.", // MT_IERR_XEX_WRITE
        L"Plugin kopieret, men ini blev ikke ændret. Prøv igen.", // MT_IERR_INI_WRITE
        L"Gendannelse mislykkedes: brug .bak-filen ved siden af.", // MT_IERR_RESTORE
        L"Installationsfejl. Se Manager-loggen.", // MT_IERR_OTHER
        L"Færdig. Tryk A for at genstarte konsollen.", // MT_IDONE
        L"Færdig, men denne pakke mangler nogle filer. Brug Opdater for at fuldføre.", // MT_IDONE_MISSING
        L"FEJLRAPPORT (QR)", // MT_REPORT_TITLE
        L"Intet sendes. Scan koden eller kopier report.txt.", // MT_REPORT_HINT
        L"Gemt: Apps\\AnyLink 360\\report.txt", // MT_REPORT_SAVED
        L"Kunne ikke gemme report.txt", // MT_REPORT_SAVE_FAIL
        L"Teksten er for lang til QR. Brug report.txt.", // MT_REPORT_NO_QR
        L"SØG EFTER OPDATERINGER VED START", // MT_CFG_UPDATE_CHECK
        L"TEKNISKE INDSTILLINGER", // MT_CFG_ADV_HDR
        L"Skift kun hvis du bliver bedt om det. Standard er sikker.", // MT_ADV_WARN
        L"BLE KEEPALIVE", // MT_ADV_BLE_KEEPALIVE
        L"BT-TRÅD PR. HÆNDELSE", // MT_ADV_BT_WORKER
        L"SWITCH PRO MINIMAL START", // MT_ADV_SWITCH_INIT
        L"DETALJERET DIAGNOSTIK", // MT_ADV_DIAG
        L"SIKKER CLOUD-AFSLUTNING (PAUSE HOOKS)", // MT_ADV_CLOUD_EXIT
        L"Kunne ikke ændre indstillingen.", // MT_FLAG_FAIL
        L"BT/HID/lyd virker fortsat; kun USB-Ethernet er fra (%s).", // MT_ENET_D_CONFLICT
        L"Kræver kerne 17559 og gyldige signaturer; intet patchet.", // MT_ENET_D_UNSUPPORTED
        L"Tilslut en kompatibel ASIX/RTL8153 USB-adapter.", // MT_ENET_D_WAITING
        L"Starter USB-Ethernet-adapter...", // MT_ENET_D_INIT
        L"Adapter klar; tilslut Ethernet-kablet.", // MT_ENET_D_LINKDOWN
        L"Genstart konsollen for at anvende ændringen.", // MT_ENET_D_RESTART
        L"Slå USB-ETHERNET (17559) til i Indstillinger og genstart.", // MT_ENET_D_ENABLE
        L"Kunne ikke starte download af firmware.", // MT_FW_START_FAIL
        L"UKENDT", // MT_UPD_UNKNOWN
        L"Klar til at søge efter opdateringer.", // MT_UPD_READY
        L"FIRMWARE: GitHub Releases", // MT_FWS_SOURCE
        L"FILER", // MT_FWS_FILES
        L"MANGLER", // MT_FWS_MISSING
        L"PRÆCIS STI", // MT_FWS_PATH
        L"PLUGIN: INAKTIVT (genstart for at indlæse firmware)", // MT_FWS_NOT_ACTIVE
        L"PLUGIN: FUNDET", // MT_FWS_DETECTED
        L"PLUGIN: INGEN BT-ADAPTER (installer pakken og sæt donglen i)", // MT_FWS_NO_ADAPTER
        L"PLUGIN: IKKE FUNDET (tjek sti/drev)", // MT_FWS_NOT_DETECTED
        L"PLUGIN: tryk [X] for at tjekke nu.", // MT_FWS_PRESS_X
        L"Tryk [A] for at installere pakken eller [X] for at tjekke.", // MT_FWS_PRESS_A
        L"Kun frit distribuerbar firmware (Realtek/Broadcom/Intel/MTK). Xbox Wireless Adapter sættes op med PC-installationsprogrammet.", // MT_FWS_REDIST
        L"MUS %s", // MT_KBM_MOUSE_AXIS
        L"UDGLATNING", // MT_KBM_SMOOTHING
        L"PROFIL TITLEID", // MT_KBM_PROFILE_ID
        L"NY", // MT_KBM_NEW
        L"GEM / KOPIER", // MT_KBM_SAVE_PROFILE
        L"INDLÆS PROFIL", // MT_KBM_LOAD_PROFILE
        L"SLET PROFIL", // MT_KBM_DELETE_PROFILE
        L"GUITARTILSTAND", // MT_GUITAR_LABEL
        L"EMULERING FRA", // MT_EMU_OFF
        L"RB4-GUITAR: EFFEKTER", // MT_RB4_PICKUP
        L"RB4-GUITAR: TYPE", // MT_RB4_SUBTYPE
        L"RB4-GUITAR: VIP TIL", // MT_RB4_TILT_ON
        L"RB4-GUITAR: VIP FRA", // MT_RB4_TILT_OFF
        L"Annulleret", // MT_M_CANCELLED
        L"Ukendt fejl", // MT_M_UNKNOWN_ERROR
        L"netværks-/TLS-fejl", // MT_M_NET_ERROR
        L"%s er tom", // MT_M_FILE_EMPTY
        L"%s er tom eller for stor", // MT_M_FILE_EMPTY_BIG
        L"%s: ugyldigt felt: %s", // MT_M_FIELD_INVALID
        L"%s: manglende felt: %s", // MT_M_FIELD_MISSING
        L"%s: %s", // MT_M_PREFIXED
        L"Ugyldig firmwarepakke", // MT_M_PACK_INVALID
        L"Firmwarepakken er for lille eller for stor", // MT_M_PACK_SIZE_RANGE
        L"Kunne ikke læse firmwarepakken", // MT_M_PACK_READ
        L"Firmwarepakken er ufuldstændig (%s)", // MT_M_PACK_TRUNCATED
        L"filhoved", // MT_M_PART_HEADER
        L"filnavn", // MT_M_PART_NAME
        L"filstørrelse", // MT_M_PART_LENGTH
        L"Firmwarepakken er ufuldstændig eller indeholder en for stor fil", // MT_M_PACK_TRUNC_BIG
        L"Filen er ikke en AnyLink-firmwarepakke", // MT_M_PACK_MAGIC
        L"Ikke-understøttet pakkeversion: %lu", // MT_M_PACK_VERSION
        L"Pakken har et ugyldigt antal filer", // MT_M_PACK_COUNT
        L"Pakken har %lu filer; firmware.txt forventede %lu", // MT_M_PACK_COUNT_DIFF
        L"Pakken indeholder et ikke-tilladt filnavn", // MT_M_PACK_NAME_BAD
        L"Pakken indeholder en dubletfil", // MT_M_PACK_DUP
        L"Pakken har ekstra data til sidst", // MT_M_PACK_EXTRA
        L"Kunne ikke åbne den hentede pakke", // MT_M_PACK_OPEN
        L"Kunne ikke læse pakkens størrelse", // MT_M_PACK_SIZE_READ
        L"Ugyldig pakkestørrelse", // MT_M_PACK_SIZE_BAD
        L"Stien er for lang", // MT_M_PATH_LONG
        L"Kunne ikke læse %s fra pakken", // MT_M_PACK_READ_FILE
        L"Kunne ikke skrive %s", // MT_M_WRITE_FILE
        L"Kunne ikke oprette midlertidig fil", // MT_M_TEMP_CREATE
        L"Kunne ikke færdiggøre skrivning af den hentede fil", // MT_M_TEMP_CLOSE
        L"Download af %s: %s", // MT_M_DOWNLOAD_OF
        L"Forkert SHA256 for %s", // MT_M_SHA_BAD
        L"Kunne ikke klargøre mappen %s", // MT_M_PREPARE_DIR
        L"Tjekker firmware.txt på GitHub Releases...", // MT_M_FW_CHECKING
        L"Henter %s...", // MT_M_DOWNLOADING
        L"Tjekker SHA256 og udpakker...", // MT_M_FW_VERIFYING
        L"Pakkestørrelsen svarer ikke til firmware.txt", // MT_M_FW_SIZE_DIFF
        L"Installerer %lu firmwarefiler...", // MT_M_FW_INSTALLING
        L"Firmware opdateret (%lu filer). Genstart konsollen for at indlæse den.", // MT_M_FW_DONE
        L"Klar til at hente firmwarepakken fra GitHub Releases.", // MT_M_FW_READY
        L"Starter download af firmwarepakke...", // MT_M_FW_STARTING
        L"Kunne ikke starte baggrundsopgaven", // MT_M_THREAD_FAIL
        L"Adressen bruger ikke HTTPS", // MT_M_URL_NOT_HTTPS
        L"Ugyldigt servernavn", // MT_M_HOST_BAD
        L"Ugyldig port", // MT_M_PORT_BAD
        L"Adressen er for lang", // MT_M_URL_LONG
        L"Adressen er tom", // MT_M_URL_EMPTY
        L"DNS kunne ikke finde %s", // MT_M_DNS_FAIL
        L"Intet DNS-svar for %s", // MT_M_DNS_NO_REPLY
        L"Kunne ikke indlæse certifikatet %s", // MT_M_CERT_FAIL
        L"Downloaden er for stor", // MT_M_DL_TOO_BIG
        L"Versionsfilen er for stor", // MT_M_LIST_TOO_BIG
        L"Kunne ikke skrive filen", // MT_M_WRITE_FAIL
        L"Kunne ikke klargøre TLS-forbindelsen", // MT_M_TLS_INIT
        L"%s kunne ikke forbinde til %s", // MT_M_CONNECT_FAIL
        L"%s kunne ikke forbinde til %s: %s", // MT_M_CONNECT_FAIL_WHY
        L"TLS-forhandling med %s mislykkedes: %s", // MT_M_TLS_HANDSHAKE
        L"HTTP-forespørgslen er for lang", // MT_M_REQ_LONG
        L"TLS kunne ikke sende forespørgslen%s%s", // MT_M_TLS_SEND
        L"TLS kunne ikke læse svaret%s%s", // MT_M_TLS_READ
        L"TLS afbrød downloaden%s%s", // MT_M_TLS_CUT
        L"HTTP-svaret er ufuldstændigt", // MT_M_HTTP_INCOMPLETE
        L"Ugyldigt HTTP-svar", // MT_M_HTTP_BAD
        L"Serveren sendte en ugyldig filstørrelse", // MT_M_HTTP_LENGTH
        L"Serveren svarede i et ikke-understøttet format (chunked)", // MT_M_HTTP_CHUNKED
        L"Serveren viderestillede uden at angive en adresse", // MT_M_REDIR_NO_LOC
        L"Den viderestillede adresse er for lang", // MT_M_REDIR_LONG
        L"For mange viderestillinger", // MT_M_REDIR_MANY
        L"Kunne ikke følge viderestillingen", // MT_M_REDIR_BAD
        L"Viderestillingen bruger ikke HTTPS", // MT_M_REDIR_NOT_HTTPS
        L"Ufuldstændig download (%lu/%lu bytes)", // MT_M_DL_INCOMPLETE
        L"Ugyldig downloadplacering", // MT_M_DEST_BAD
        L"Den hentede fil har forkert SHA256; intet blev ændret", // MT_M_SHA_UNTOUCHED
        L"Kunne ikke erstatte %s (%s)", // MT_M_REPLACE_FAIL
        L"Tjekker GitHub Releases...", // MT_M_UPD_CHECKING
        L"Plugin ikke fundet. Slå AnyLink til eller tjek launch.ini.", // MT_M_UPD_NO_PLUGIN
        L"Konsoltypen er uklar. Vælg den i KONSOLTYPE: RGH/JTAG, XeUnshackle eller Peer Pressure.", // MT_M_UPD_NO_VARIANT
        L"Du har allerede den nyeste version (v%s)", // MT_M_UPD_LATEST
        L"Kunne ikke forberede genstart af Manager", // MT_M_UPD_RELAUNCH_FAIL
        L"Intern fejl i opdateringen", // MT_M_UPD_INTERNAL
        L"Starter opdateringen...", // MT_M_UPD_STARTING
        L"Kunne ikke starte den opdaterede Manager", // MT_M_UPD_LAUNCH_FAIL
        L"Opdateringen af Manager blev ikke fuldført", // MT_M_UPD_STATE_BAD
        L"Klar til at måle ping og HTTPS-download.", // MT_M_SPD_READY
        L"Måler forsinkelse (TCP-ping, 3 målinger)...", // MT_M_SPD_PING
        L"Måler downloadhastighed (HTTPS)...", // MT_M_SPD_DOWN
        L"Ping til %s mislykkedes: %s", // MT_M_SPD_PING_FAIL
        L"%s mislykkedes (%d)", // MT_M_CALL_FAIL
        L"Ugyldig IP-adresse %s", // MT_M_IP_BAD
        L"Downloaden var for kort (%llu bytes)", // MT_M_SPD_SHORT
        L"Kunne ikke starte netværket", // MT_M_NET_INIT
        L"Fejl under testen (0x%08X)", // MT_M_SPD_EXCEPTION
        L"Test annulleret.", // MT_M_SPD_CANCELLED
        L"Testen mislykkedes", // MT_M_SPD_FAILED
        L"Ping: %lu ms / Download: %lu.%02lu Mbps", // MT_M_SPD_RESULT
        L"Starter hastighedstest...", // MT_M_SPD_STARTING
        L"STEREO", // MT_STEREO
        L"MIK", // MT_MIC_TAG
        L"MIK-TEST", // MT_MIC_TAG_TEST
        L"UD V", // MT_VU_OUT_L
        L"UD H", // MT_VU_OUT_R
        L"MIK-MEDHØR", // MT_MIC_MONITOR
        L"OP", // MT_DIR_UP
        L"NED", // MT_DIR_DOWN
        L"VENSTRE", // MT_DIR_LEFT
        L"HØJRE", // MT_DIR_RIGHT
        L"D-PAD OP", // MT_DPAD_UP
        L"D-PAD NED", // MT_DPAD_DOWN
        L"D-PAD VENSTRE", // MT_DPAD_LEFT
        L"D-PAD HØJRE", // MT_DPAD_RIGHT
        L"D-PAD", // MT_DPAD
        L"MELLEMRUM", // MT_KEY_SPACE
        L"GUIDE", // MT_GUIDE_BTN
        L"STICK", // MT_STICK
        L"STICK L", // MT_STICK_L
        L"STICK R", // MT_STICK_R
        L"KNAPPER", // MT_FACE_BUTTONS
        L"HOME / OPTAG", // MT_HOME_CAPTURE
        L"C-KNAPPER", // MT_C_BUTTONS
        L"SKYDER", // MT_AXIS_SLIDER
        L"DREJEKNAP", // MT_AXIS_DIAL
        L"FORVALG", // MT_KBM_PRESET
        L"Skydespil", // MT_PRESET_SHOOTER
        L"Klassisk", // MT_PRESET_CLASSIC
        L"Tilpasset", // MT_PRESET_CUSTOM
        L"Xenia Standard (ingen profil)", // MT_KBM_NO_PROFILE
        L"Y inverteret", // MT_KBM_Y_INVERTED
        L"Y normal", // MT_KBM_Y_NORMAL
        L"Som standard emuleres ALLE controllere som Xbox 360. A = udeluk/medtag, X = fjern, Y = opdater.", // MT_EXC_HINT
        L"UNDTAGELSER (emulering FRA) / SETE TITLER", // MT_EXC_HEADER
        L"Ingen titler endnu. Start en app én gang med aktivt plugin og tryk Y.", // MT_EXC_EMPTY
        L"SET", // MT_EXC_SEEN
        L"titler: %u", // MT_EXC_COUNT
        L"HURTIGPANEL I GUIDE", // MT_GUIDE_PANEL
        L"INGEN ADAPTER", // MT_BTS_NO_ADAPTER
        L"STARTER: adapter tilsluttet", // MT_BTS_ATTACHED
        L"FEJL: kunne ikke gendanne adapteren", // MT_BTS_RECOVERY_FAIL
        L"STARTER: genindlæser adapteren", // MT_BTS_RECOVERY
        L"STARTER: adapteren svarer ikke", // MT_BTS_INIT_FAIL
        L"FIRMWARE FEJLEDE: %s", // MT_BTS_FW_FAILED
        L"FIRMWARE MANGLER: %s", // MT_BTS_FW_MISSING
        L"FIRMWARE BESKADIGET: %s", // MT_BTS_FW_CORRUPT
        L"STARTER: indlæser firmware", // MT_BTS_FW_SENDING
        L"AICSemi-adapter i lagertilstand (tag den ud, og sæt den i igen)", // MT_BTS_AIC_STORAGE
        L"kunne ikke åbne %s", // MT_BTR_OPEN
        L"kunne ikke indlæse %s", // MT_BTR_LOAD
        L"beskadiget fil: %s", // MT_BTR_BAD_FILE
        L"ikke fundet i %s (%s)", // MT_BTR_NOT_FOUND
        L"firmware kører allerede", // MT_BTR_ACTIVE
        L"intet svar på %s", // MT_BTR_NO_REPLY
        L"ingen kendt firmware til denne chip (%s)", // MT_BTR_NO_MAP
        L"gendannelse mislykkedes; venter 30 s", // MT_BTR_WAIT
        L"firmware indlæses igen", // MT_BTR_RELOAD
        L"3 af 3 forsøg brugt; ikke flere USB-nulstillinger", // MT_BTR_EXHAUSTED
        L"CD-/lagertilstand; tilstandsskift er slået fra eller opbrugt", // MT_BTR_STORAGE
        L"timeout ved USB-afsendelse (%s)", // MT_BTE_TIMEOUT
        L"USB-afsendelse mislykkedes (%s)", // MT_BTE_SEND
        L"USB-fejl på adapter (%s)", // MT_BTE_ADAPTER
        L"lyd stoppet efter 20 USB-fejl (%s)", // MT_BTE_STOPPED
        L"HID-driver i konflikt: %s. Fjern den fra %s og genstart.", // MT_HID_CONFLICT
        L"XeUnshackle: UsbdSecPatch er aktiv (kompatibel).", // MT_HID_XEUNSHACKLE
        L"Ingen HID-drivere i konflikt.", // MT_HID_NO_CONFLICT
        L"STARTER: firmware indlæst", // MT_BTS_FW_LOADED
        L"STARTER: ingen firmware nødvendig", // MT_BTS_FW_NONE
        L"FEJL: adapteren svarer ikke (3/3)", // MT_BTS_NO_ANSWER
        L"FEJL: adapteren kunne ikke starte", // MT_BTS_HCI_FAIL
        L"adapteren kunne ikke åbnes", // MT_BTR_NO_OPEN
        L"ingen højhastigheds-USB; prøv en anden port eller uden hub", // MT_BTR_SLOW_PORT
        L"firmwaren startede, men Bluetooth dukkede ikke op", // MT_BTR_NO_BT
        L"firmwaren startede ikke", // MT_BTR_NO_START
        L"ikke flere forsøg; genstart konsollen", // MT_BTR_USED_UP
        L"ikke nok hukommelse", // MT_BTR_MEMORY
        L"denne chipversion understøttes ikke", // MT_BTR_CHIP
        L"installer AnyLink-firmwaren og tilslut igen", // MT_BTR_COPY
        L"MULIG KONFLIKT", // MT_INST_SLOT_WARN
        L"ANYLINK TILPASSER SIG", // MT_INST_SLOT_YIELD
        L"KOMPATIBEL", // MT_INST_SLOT_OK
        L"pploader.ini på USB-drevet bruges og skjuler den på harddisken.", // MT_INST_USB_INI
        L"Sikker start efter fejlede opstarter", // MT_SB_LABEL
        L"AUTOMATISK", // MT_SB_AUTO
        L"ALTID MINIMAL", // MT_SB_ALWAYS
        L"Gør næste start normal", // MT_SB_CLEAR
        L"Næste start bliver normal. Genstart konsollen.", // MT_SB_CLEARED
        L"Uafsluttede opstarter i træk: %u", // MT_SB_NORMAL
        L"Minimal start: tidligere opstarter stoppede ved: %s", // MT_SB_FAILED
        L"Minimal start fordi denne indstilling kræver det.", // MT_SB_FORCED
        L"ikke registreret", // MT_SBP_UNKNOWN
        L"indstillingsfiler", // MT_SBP_SETTINGS
        L"kerne-patches", // MT_SBP_KERNEL
        L"netværk", // MT_SBP_NETWORK
        L"trådløst headset (AmpJack)", // MT_SBP_AMPJACK
        L"USB og Bluetooth", // MT_SBP_USB
        L"virtuel controller", // MT_SBP_PADS
        L"Guide-panel", // MT_SBP_GUIDE
        L"lydoptagelse", // MT_SBP_AUDIO
        L"tale", // MT_SBP_VOICE
        L"første sekunder efter start", // MT_SBP_FIRST_SECONDS
        L"XeUnshackle USB-patchen er ikke aktiv. Kør XeUnshackle igen.", // MT_HID_SEC_MISSING
        L"WII, GAMECUBE OG TILDELING", // MT_PADS_TITLE
        L"AKTIV TILDELING", // MT_PADS_SOURCE
        L"INDBYGGET", // MT_PADS_SRC_PARSER
        L"LISTE OVER KENDTE PADS", // MT_PADS_SRC_BASE
        L"DIN", // MT_PADS_SRC_USER
        L"DIN, DETTE SPIL", // MT_PADS_SRC_GAME
        L"NULSTIL DENNE CONTROLLERS TILDELING", // MT_PADS_RESET
        L"TILDELING NULSTILLET", // MT_PADS_RESET_DONE
        L"WII / GAMECUBE-TILSTAND", // MT_PADS_MODE
        L"EMULATOR", // MT_PADS_EMULATOR
        L"WII REMOTE-RETNING", // MT_PADS_ORIENT
        L"LODRET", // MT_PADS_VERTICAL
        L"VANDRET", // MT_PADS_HORIZONTAL
        L"RYST TRÆKKER PÅ", // MT_PADS_SHAKE
        L"KRAFT TIL RYST", // MT_PADS_SHAKE_LEVEL
        L"HÆLDNING STYRER STICK", // MT_PADS_TILT
        L"OMVENDT", // MT_PADS_INVERTED
        L"RYST I EMULATORER", // MT_PADS_EMU_SHAKE
        L"BRUG LISTE OVER KENDTE PADS", // MT_PADS_BASE
        L"BESKED VED NY CONTROLLER", // MT_PADS_NOTICE
        L"AUTO: emulatortilstand kun i emulatorer AnyLink kender. Andre controllere ændres ikke.", // MT_PADS_HINT_MODE
        L"Xbox 360 læser ikke bevægelse: AnyLink laver den om til en knap eller en stick.", // MT_PADS_HINT_MOTION
        L"OPDATER ALT", // MT_SET_ROW_ALL
        L"KONSOLTYPE", // MT_SET_ROW_HACK
        L"KANAL", // MT_SET_ROW_CHANNEL
        L"DASHBOARD", // MT_SET_ROW_DASH
        L"INSTALLER EN ÆLDRE VERSION", // MT_SET_ROW_OLDER
        L"GÅ TILBAGE TIL FORRIGE VERSION", // MT_SET_ROW_BACK
        L"AUTOMATISK", // MT_SET_AUTO
        L"ANDET", // MT_SET_OTHER
        L"STABIL", // MT_SET_STABLE
        L"TEST", // MT_SET_TEST
        L"BEKRÆFT", // MT_SET_ACCEPT
        L"Tryk A igen for at bruge det alligevel.", // MT_SET_AGAIN
        L"Denne konsol ligner %s (%s), og du valgte %s. Med forkert type indlæses AnyLink ikke. Bekræft kun hvis du er sikker.", // MT_SET_HACK_WARN
        L"Fundet: %s (%s)", // MT_SET_FOUND
        L"Coverbillederne kopieres, når Aurora har føjet AnyLink 360 Manager til sin liste.", // MT_SET_DASH_AURORA
        L"Dette dashboard har ingen dokumenteret billedmappe: der skrives intet til det.", // MT_SET_DASH_NONE
        L"ANYLINK 360 ER UFULDSTÆNDIG", // MT_SET_FIX_TITLE
        L"Nogle filer mangler eller er fra en anden version. Hent dem nu?", // MT_SET_FIX_BODY
        L"Fra v%s til v%s (%s), ca. %s MB. Plugin, Manager, firmware og resten skiftes samlet, og den nuværende version gemmes som backup.", // MT_M_SET_NEW
        L"Denne er ÆLDRE: fra v%s til v%s (%s), ca. %s MB. Nyere indstillinger kan blive ignoreret. Den nuværende version gemmes som backup. Installer den?", // MT_M_SET_DOWN_ASK
        L"Du har v%s, men nogle filer mangler eller er fra en anden version. Fuldfør den nu (ca. %s MB)?", // MT_M_SET_FIX
        L"Den udgivne version (v%s) er ældre end din. Intet ændres.", // MT_M_SET_OLDER
        L"v%s er en testversion. Vælg testkanalen for at installere den.", // MT_M_SET_IS_TEST
        L"v%s kan ikke installeres direkte over din version. Brug PC-installationsprogrammet.", // MT_M_SET_TOO_OLD
        L"Den udgivelse mangler filliste (update_manifest.json) og kan ikke installeres sikkert. Intet ændret.", // MT_M_SET_NO_LIST
        L"Nogle filer fra v%s mangler, men den version er ikke udgivet. Brug dens pakke eller PC-installationsprogrammet.", // MT_M_SET_NOT_PUBLISHED
        L"Udgivelsens data stemmer ikke (%s). Intet ændret.", // MT_M_SET_BAD_LIST
        L"Udgivelsens signatur er ugyldig. Intet ændret.", // MT_M_SET_BAD_SIG
        L"En fil er beskadiget eller ufuldstændig: %s. Intet ændret.", // MT_M_SET_SOURCE
        L"Kunne ikke skrive %s (disk fuld eller fjernet?). Den installerede version er urørt.", // MT_M_SET_WRITE
        L"Ikke nok fri plads på %s. Intet ændret.", // MT_M_SET_SPACE
        L"Installationen blev ikke fuldført, og forrige version er tilbage (%s).", // MT_M_SET_UNDONE
        L"Ikke alt kunne gendannes (%s). Sluk ikke konsollen: åbn Manager igen, eller brug PC-installationsprogrammet.", // MT_M_SET_BROKEN
        L"Alt er på v%s. Genstart konsollen for at indlæse den.", // MT_M_SET_DONE
        L"Tilbage på v%s. Genstart konsollen for at indlæse den.", // MT_M_SET_WENT_BACK
        L"Tilbage på v%s. Dine senere ændringer i launch.ini eller pploader.ini er bevaret; højst AnyLink-linjen blev ændret. Genstart konsollen.", // MT_M_SET_BACK_KEPT
        L"Tilbage på v%s. Din ændrede launch.ini eller pploader.ini kunne ikke tilpasses: den er gemt ved siden af som .bak, og den tidligere er tilbage. Genstart konsollen.", // MT_M_SET_BACK_SAVED
        L"Et drev brugt af denne installation mangler (f.eks. USB). Tilslut det og prøv igen. Intet ændret.", // MT_M_SET_NO_DRIVE
        L"Der findes ingen komplet kopi af en tidligere version.", // MT_M_SET_NO_BACK
        L"Gå tilbage til v%s? Dine indstillinger, tildelinger og parrede enheder bevares. Manager åbner igen, og konsollen skal genstartes.", // MT_M_SET_BACK_ASK
        L"Henter og kontrollerer: %s", // MT_M_SET_DOWNLOADING
        L"Installerer v%s. Sluk ikke konsollen.", // MT_M_SET_APPLYING
        L"Manager åbner igen for at afslutte.", // MT_M_SET_RELAUNCH
        L"Den ventende installation kunne ikke fuldføres og blev annulleret. Den installerede version er urørt.", // MT_M_SET_JOB_FAIL
        L"Vælg version med venstre og højre, og tryk A.", // MT_M_SET_PICK
        L"Der er ingen ældre udgivne versioner.", // MT_M_SET_NO_OLDER
        L"Pluginet i denne pakke er fra en anden version. Intet ændret. Kopier hele pakken igen.", // MT_IERR_MIXED
        L"TILDELINGSGUIDE", // MT_PADWIZ_TITLE
        L"TYPE", // MT_PADWIZ_KIND
        L"GAMEPAD", // MT_PADWIZ_K_PAD
        L"GUITAR", // MT_PADWIZ_K_GUITAR
        L"TROMMER", // MT_PADWIZ_K_DRUMS
        L"RAT", // MT_PADWIZ_K_WHEEL
        L"ARCADE-STICK", // MT_PADWIZ_K_STICK
        L"DENNE MODEL", // MT_PADWIZ_S_MODEL
        L"DENNE MODEL, KUN %s", // MT_PADWIZ_S_BUS
        L"KUN DENNE", // MT_PADWIZ_S_ONE
        L"SPIL", // MT_PADWIZ_GAME
        L"TRYK PÅ HVER KNAP", // MT_PADWIZ_START
        L"EKSPORTER TIL RETROBAT", // MT_PADWIZ_EXPORT
        L"SLET DENNE TILDELING", // MT_PADWIZ_DELETE
        L"[A IGEN]", // MT_PADWIZ_SURE
        L"Tryk på hver knap som vist på tegningen. Intet gemmes før til sidst.", // MT_PADWIZ_HINT
        L"Denne controller har allerede en mere specifik tildeling. Slet den for at gemme for flere controllere.", // MT_PADWIZ_SCOPE_HINT
        L"Slip alt og lad controlleren ligge stille. Hvis intet sker, tryk og slip en vilkårlig knap.", // MT_PADWIZ_REST
        L"TRYK OG SLIP", // MT_PADWIZ_PRESS
        L"Hold 1 s: spring over", // MT_PADWIZ_HELP_SKIP
        L"Hold to knapper 1 s: tilbage", // MT_PADWIZ_HELP_BACK
        L"Hold to knapper 3 s: annuller", // MT_PADWIZ_HELP_CANCEL
        L"Med anden controller: X spring over, Y tilbage, B annuller", // MT_PADWIZ_HELP_OTHER
        L"Du kan trykke på to knapper samtidig.", // MT_PADWIZ_PAIR
        L"Allerede brugt af: %s", // MT_PADWIZ_USED
        L"TEST CONTROLLEREN", // MT_PADWIZ_REVIEW
        L"Hold 1 s:  A gem   X tilbage   B annuller", // MT_PADWIZ_REVIEW_KEYS
        L"Hold en knap 1 s: gem", // MT_PADWIZ_REVIEW_NO_A
        L"TILDELING GEMT", // MT_PADWIZ_SAVED
        L"KUNNE IKKE GEMME. Den forrige tildeling er bevaret.", // MT_PADWIZ_SAVE_FAIL
        L"ANNULLERET. Intet blev gemt.", // MT_PADWIZ_CANCELLED
        L"CONTROLLER AFBRUDT. Intet blev gemt.", // MT_PADWIZ_LOST
        L"TILDELING SLETTET", // MT_PADWIZ_DELETED
        L"GEMT: %s", // MT_PADWIZ_EXPORTED
        L"RetroBat kender allerede denne controller: ingen fil nødvendig.", // MT_PADWIZ_EXP_KNOWN
        L"Tildel controlleren først.", // MT_PADWIZ_EXP_NO_MAP
        L"GEMT", // MT_PADWIZ_SAVED_BADGE
        L"RÅ", // MT_PADTEST_RAW
        L"TILDELT", // MT_PADTEST_MAPPED
        L"Denne controller sender allerede i Xbox-format: der er ingen rådata at vise.", // MT_PADTEST_NO_RAW
        L"VENSTRE STICK", // MT_PAD_LS
        L"HØJRE STICK", // MT_PAD_RS
        L"OP", // MT_PAD_UP
        L"NED", // MT_PAD_DOWN
        L"VENSTRE", // MT_PAD_LEFT
        L"HØJRE", // MT_PAD_RIGHT
        L"TRYK", // MT_PAD_CLICK
        L"GRØNT BÅND", // MT_PAD_FRET_G
        L"RØDT BÅND", // MT_PAD_FRET_R
        L"GULT BÅND", // MT_PAD_FRET_Y
        L"BLÅT BÅND", // MT_PAD_FRET_B
        L"ORANGE BÅND", // MT_PAD_FRET_O
        L"ANSLAG OP", // MT_PAD_STRUM_UP
        L"ANSLAG NED", // MT_PAD_STRUM_DOWN
        L"VIBRATOARM", // MT_PAD_WHAMMY
        L"VIP OP", // MT_PAD_TILT
        L"RØD TROMME", // MT_PAD_DRUM_R
        L"GUL TROMME", // MT_PAD_DRUM_Y
        L"BLÅ TROMME", // MT_PAD_DRUM_B
        L"GRØN TROMME", // MT_PAD_DRUM_G
        L"GULT BÆKKEN", // MT_PAD_CYM_Y
        L"BLÅT BÆKKEN", // MT_PAD_CYM_B
        L"GRØNT BÆKKEN", // MT_PAD_CYM_G
        L"STORTROMMEPEDAL", // MT_PAD_KICK
        L"DREJ MOD VENSTRE", // MT_PAD_STEER_L
        L"DREJ MOD HØJRE", // MT_PAD_STEER_R
        L"SPEEDER", // MT_PAD_GAS
        L"BREMSE", // MT_PAD_BRAKE
        L"KOBLING", // MT_PAD_CLUTCH
        L"SKÆRMTASTATUR", // MT_CFG_KEYBOARD
        L"ANYLINK", // MT_OSK_OWN
        L"KONSOL", // MT_OSK_SYSTEM
        L"SHIFT", // MT_OSK_SHIFT
        L"MELLEMRUM", // MT_OSK_SPACE
        L"SLET", // MT_OSK_DELETE
        L"VIS", // MT_OSK_SHOW
        L"SKJUL", // MT_OSK_HIDE
        L"OK", // MT_OSK_OK
        L"ANNULLER", // MT_OSK_CANCEL
        L"KONSOLTASTATUR", // MT_OSK_USE_CONSOLE
        L"A: SKRIV   X: SLET   Y: MELLEMRUM   LB/RB: SIDE", // MT_OSK_HELP1
        L"LT/RT: MARKØR   L3: SHIFT   R3: SPROG   START: OK   B: ANNULLER", // MT_OSK_HELP2
        L"HOLD A PÅ ET BOGSTAV FOR ACCENTER", // MT_OSK_HOLD
        L"IKKE PLADS TIL MERE", // MT_OSK_FULL
        L"KUN BOGSTAVER UDEN ACCENT, TAL OG SYMBOLER HER", // MT_OSK_BASIC
        L"MINDSTE ANTAL TEGN: %d", // MT_OSK_SHORT
        L"CONTROLLER AFBRUDT: TASTATUR LUKKET", // MT_OSK_LOST
        L"GUIDE ÅBNET: TASTATUR LUKKET", // MT_OSK_GUIDE
        L"TASTATURFEJL: BRUGER KONSOLLENS TASTATUR", // MT_OSK_FAIL
        L"SPILPROFILER", // MT_PROF_TITLE
        L"BRUG PROFILER", // MT_PROF_ENABLE
        L"BESKED VED SKIFT", // MT_PROF_NOTICE
        L"NY PROFIL", // MT_PROF_NEW
        L"INDTAST TITLE ID", // MT_PROF_TYPE_ID
        L"De 8 tegn i Title ID: 0-9 og A-F.", // MT_PROF_ID_HINT
        L"NAVN", // MT_PROF_NAME
        L"Spillets navn, så du kan kende det på listen.", // MT_PROF_NAME_HINT
        L"KOPIER", // MT_PROF_COPY
        L"[Y IGEN]", // MT_PROF_SURE_Y
        L"HAR ALLEREDE EN", // MT_PROF_HAS
        L"BESKADIGET", // MT_PROF_BAD
        L"Beskadiget fil: spillet bruger de globale indstillinger. Slet den og opret den igen.", // MT_PROF_DAMAGED
        L"PROFILEN ER FULD. Intet blev ændret.", // MT_PROF_FULL
        L"Ændrer endnu intet.", // MT_PROF_NOTHING
        L"Ignorerede linjer: %u", // MT_PROF_IGNORED
        L"En profil gemmer kun det, der ændres i ét spil. Alt andet følger de globale indstillinger.", // MT_PROF_LIST_HINT
        L"Den aktiveres når spillet åbner, og fjernes når du forlader det.", // MT_PROF_PRIORITY
        L"Vælg spillet til den nye profil. Har det allerede en, åbnes den.", // MT_PROF_PICK
        L"Vælg spillet, der skal have kopien. Har det allerede en profil, erstattes den.", // MT_PROF_PICK_COPY
        L"Det sidst åbnede spil står øverst. Mangler dit, så start det én gang eller indtast dets ID.", // MT_PROF_PICK_HINT
        L"GÆLDER FOR", // MT_PROF_SECTION
        L"ALLE CONTROLLERE", // MT_PROF_ALL_PADS
        L"GLOBAL", // MT_PROF_GLOBAL
        L"KNAP %s", // MT_PROF_BUTTON
        L"KURVE", // MT_PROF_CURVE
        L"LINEÆR", // MT_PROF_LINEAR
        L"BLØD", // MT_PROF_SOFT
        L"HURTIG", // MT_PROF_FAST
        L"INVERTER %s", // MT_PROF_INVERT
        L"STARTER VED", // MT_PROF_TRIG_START
        L"FULD VED", // MT_PROF_FULL_PRESS
        L"MUSEKURVE", // MT_PROF_MOUSE_CURVE
        L"TAST FOR %s", // MT_PROF_KEY
        L"TAST 2 FOR %s", // MT_PROF_KEY2
        L"MUSEKNAP FOR %s", // MT_PROF_MOUSE
        L"TEST", // MT_PROF_TEST
        L"TEST: tryk på noget og se, hvad spillet modtager. Hold B i ét sekund for at afslutte.", // MT_PROF_TEST_HINT
        L"Venstre og højre ændrer værdien. X nulstiller til global. Gemmes automatisk.", // MT_PROF_EDIT_HINT
        L"Tastatur og mus har ingen forhåndsvisning: prøv dem i spillet. Tildelingen skal være slået til under TASTATUR & MUS.", // MT_PROF_KBM_NOTE
        L"PAR EN BLUETOOTH-CONTROLLER", // MT_HUB_WIZ_BT
        L"FORBIND TIL WI-FI", // MT_HUB_WIZ_WIFI
        L"TRIN %d AF %d: %s", // MT_WZ_STEP
        L"ADAPTER", // MT_WZ_S_ADAPTER
        L"CONTROLLERTYPE", // MT_WZ_S_TYPE
        L"PARRINGSTILSTAND", // MT_WZ_S_HOWTO
        L"SØGNING", // MT_WZ_S_SEARCH
        L"VÆLG OG FORBIND", // MT_WZ_S_PICK
        L"TEST", // MT_WZ_S_TEST
        L"FÆRDIG", // MT_WZ_S_DONE
        L"HVIS DET FEJLER", // MT_WZ_S_HELP
        L"NETVÆRK", // MT_WZ_S_NETWORK
        L"FORBINDELSE", // MT_WZ_S_CONNECT
        L"FORTSÆT", // MT_WZ_CONTINUE
        L"PRØV IGEN", // MT_WZ_RETRY
        L"AFSLUT", // MT_WZ_FINISH
        L"AnyLink-pluginet kører ikke. Åbn Indstillinger og vælg Installer eller reparer.", // MT_WZ_NO_PLUGIN
        L"Ingen Bluetooth-adapter fundet. Sæt en USB Bluetooth-adapter i konsollen og vent et par sekunder.", // MT_WZ_BT_NONE
        L"Adapteren mangler en firmwarefil: %s. Installer den fra Indstillinger > Firmware, eller kopier den til Apps\\AnyLink 360\\firmware. Tag derefter adapteren ud og sæt den i igen.", // MT_WZ_BT_FW
        L"AIC8800-firmwaren mangler eller er beskadiget (%s). Kopier mappen firmware\\aic8800 fra AnyLink-pakken til Apps\\AnyLink 360\\firmware og sæt adapteren i igen.", // MT_WZ_BT_FW_AIC
        L"Firmwaren blev ikke indlæst (%s). Tag adapteren ud, sæt den i igen og tjek loggen i Diagnostik.", // MT_WZ_BT_FW_FAIL
        L"Adapteren starter. Vent et par sekunder. Sker der intet, så tag den ud og sæt den i igen.", // MT_WZ_BT_LOADING
        L"Adapteren er optaget af Bluetooth-lyd og kan ikke søge. Tryk X for at afbryde lyden. Dine controllere forbliver tilsluttet.", // MT_WZ_BT_AUDIO
        L"Adapteren søger lige nu. Vent til den er færdig.", // MT_WZ_BT_BUSY
        L"Adapteren er klar.", // MT_WZ_BT_READY
        L"WII REMOTE / WII U PRO", // MT_WZ_T_WII
        L"ANDEN BLUETOOTH-ENHED", // MT_WZ_T_OTHER
        L"KUN KABEL ELLER MODTAGER", // MT_WZ_T_CABLE
        L"Tag kablet ud. Er den tændt, så hold PS nede til den slukker. Hold derefter SHARE og PS nede samtidig, indtil lysstriben blinker hurtigt.", // MT_WZ_HOW_DS4
        L"Tag kablet ud og sluk den. Hold CREATE (øverst til venstre for touchpaden) og PS nede samtidig, indtil lysstriben blinker.", // MT_WZ_HOW_DS5
        L"Tag kablet ud. Hold den lille SYNC-knap på overkanten ved USB-porten nede, indtil lysene i bunden løber frem og tilbage. Den ses ikke på tegningen.", // MT_WZ_HOW_SWITCH
        L"Tag Joy-Con af konsollen. Hold den lille SYNC-knap på skinnen nede, indtil lysene begynder at løbe. Par én Joy-Con ad gangen. Den ses ikke på tegningen.", // MT_WZ_HOW_JOYCON
        L"Tryk på den røde SYNC-knap: på Wii Remote sidder den under batteridækslet; på Wii U Pro på bagsiden. Brug SYNC, ikke 1 + 2: AnyLink parrer med SYNC. Lysene blinker, mens den kan findes.", // MT_WZ_HOW_WII
        L"Kun modeller med Bluetooth virker. Tænd med Xbox-knappen, og hold derefter den lille parringsknap på overkanten nede, indtil Xbox-knappen blinker hurtigt. Den forbinder selv.", // MT_WZ_HOW_XBOX
        L"Tilslut den først til konsollen med USB-kabel og vent et par sekunder: AnyLink gemmer adapterens adresse i den. Tag derefter kablet ud og tryk PS. Den forbinder selv.", // MT_WZ_HOW_DS3
        L"Tilstanden afhænger af modellen: se dens manual. På mange: tænd med START + B (Android) eller START + Y (Switch), og hold derefter parringsknappen nede i 3 sekunder.", // MT_WZ_HOW_8BITDO
        L"Se controllerens manual for at sætte den i parringstilstand (synlig), og fortsæt derefter.", // MT_WZ_HOW_OTHER
        L"Disse parres ikke her: Xbox 360-controllere (konsollens trådløse eller kabel); Xbox One uden Bluetooth (USB-kabel eller Xbox Wireless Adapter); 2,4 GHz-pads (egen USB-modtager); GameCube (USB-adapter).", // MT_WZ_HOW_CABLE
        L"Søger. Lad controlleren blive i parringstilstand.", // MT_WZ_BT_SEARCHING
        L"Venter på, at controlleren forbinder. Tryk derefter på en knap på den.", // MT_WZ_BT_WAITING
        L"Forbinder til %s. Hold controlleren tæt på.", // MT_WZ_BT_CONNECTING
        L"Tryk på alle knapper og bevæg sticks. Hold B i 1 sekund for at afslutte.", // MT_WZ_BT_TEST
        L"Vælg din controller og tryk A.", // MT_WZ_BT_PICK
        L"PARRET", // MT_WZ_BT_PAIRED
        L"Vælg den parring, der skal slettes. Intet slettes før du bekræfter.", // MT_WZ_BT_PICK_OLD
        L"Der er ingen gemte parringer.", // MT_WZ_BT_NO_SAVED
        L"Slet parringen af %s? Du skal parre den igen bagefter.", // MT_WZ_BT_CONFIRM
        L"JA, SLET", // MT_WZ_BT_DELETE
        L"Controller parret og gemt. Næste gang skal du bare tænde den.", // MT_WZ_BT_SAVED
        L"Controlleren er tilsluttet. Hvis den ikke genopretter forbindelse når du tænder den, gentag guiden.", // MT_WZ_BT_LINKED
        L"PAR EN MERE", // MT_WZ_BT_AGAIN
        L"Ingen controller blev fundet.", // MT_WZ_BT_FAIL_NONE
        L"Controlleren forbandt ikke.", // MT_WZ_BT_FAIL_CONNECT
        L"Controlleren afbrød under testen.", // MT_WZ_BT_FAIL_LOST
        L"- Flyt den tættere på adapteren og flyt eller sluk andre controllere.", // MT_WZ_BT_TIP_NEAR
        L"- Nulstil controlleren (se dens manual) og sæt den i parringstilstand igen.", // MT_WZ_BT_TIP_RESET
        L"- Var den parret før, så slet den gamle parring med Y.", // MT_WZ_BT_TIP_OLD
        L"GAMLE PARRINGER", // MT_WZ_BT_OLD
        L"Wi-Fi er slået fra. Når det slås til, bruger AnyLink en kompatibel USB Wi-Fi-adapter som konsollens netværk. Det gælder efter genstart og kan slås fra igen på Wi-Fi-skærmen.", // MT_WZ_W_OFF
        L"SLÅ WI-FI TIL", // MT_WZ_W_ENABLE
        L"Wi-Fi er slået til. Genstart konsollen og åbn denne guide igen.", // MT_WZ_W_RESTART
        L"Ingen kompatibel USB Wi-Fi-adapter fundet. AnyLink styrer ikke konsollens indbyggede Wi-Fi: det sættes op i Xbox 360-indstillingerne.", // MT_WZ_W_NO_ADAPTER
        L"Ingen driver virkede med denne adapter. Sæt den i igen eller genstart konsollen. Du kan også vælge driver på Wi-Fi-skærmen (Y).", // MT_WZ_W_NO_DRIVER
        L"Adapterens firmware mangler eller er beskadiget. Installer den fra Indstillinger > Firmware og sæt adapteren i igen.", // MT_WZ_W_FW
        L"Adapteren svarer ikke. Tag den ud og sæt den i igen.", // MT_WZ_W_ERROR
        L"Konsollen mangler hukommelse. AnyLink prøver selv igen; det hjælper at lukke spillet.", // MT_WZ_W_MEMORY
        L"Adapteren starter. Vent et par sekunder.", // MT_WZ_W_STARTING
        L"Adapter %04X:%04X klar, driver %s, firmware indlæst.", // MT_WZ_W_READY
        L"Med netværkskabel tilsluttet bruger konsollen kablet. Wi-Fi bruges når der intet kabel er.", // MT_WZ_W_PREFER_CABLE
        L"Wi-Fi har forrang frem for netværkskablet (net_prefer=wifi i config.ini).", // MT_WZ_W_PREFER_WIFI
        L"WI-FI-SKÆRM", // MT_WZ_W_SCREEN
        L"Vælg dit netværk og tryk A.", // MT_WZ_W_PICK
        L"Netværk: %s", // MT_WZ_W_JOINING
        L"Forbundet. Tester adresse (DHCP), navne (DNS) og internet.", // MT_WZ_W_TESTING
        L"Tilsluttet og internettet virker. Netværket er gemt.", // MT_WZ_W_OK
        L"Forbundet til netværket, men konsollen bruger kablet, så internet over Wi-Fi blev ikke testet. Tag kablet ud og tryk X for at teste.", // MT_WZ_W_CABLE
        L"Der er en adresse, men navneserveren (DNS) svarer ikke. Tjek at routeren har internet samt konsollens DNS-indstilling.", // MT_WZ_W_DNS
        L"DNS svarer, men ikke testserveren. Internettet virker muligvis fint: serveren kan være nede eller blokeret på dit netværk.", // MT_WZ_W_NOREPLY
        L"Netværket svarede med en anden side. Det kræver måske login i en browser, hvilket konsollen ikke kan.", // MT_WZ_W_PORTAL
        L"Adgangskoden ser ud til at være forkert. Tryk A for at indtaste den igen.", // MT_WZ_W_KEY
        L"Signalet er for svagt eller netværket holdt op med at svare. Flyt adapter eller router tættere på.", // MT_WZ_W_SIGNAL
        L"Routeren afviste forbindelsen (kode %u). Tjek dens filtre og enhedsgrænse.", // MT_WZ_W_REJECTED
        L"Forbundet til netværket, men routeren gav ingen adresse (DHCP). Genstart routeren eller tjek dens enhedsgrænse.", // MT_WZ_W_DHCP
        L"Adapteren stoppede eller blev taget ud.", // MT_WZ_W_LOST
        L"Netværket nåede ikke at forbinde i tide. Prøv igen tættere på routeren.", // MT_WZ_W_TIMEOUT
        L"BEHOLD NETVÆRK", // MT_WZ_W_KEEP
        L"KASSER", // MT_WZ_W_DISCARD
        L"BACKUP OG GENDANNELSE", // MT_BK_TITLE
        L"Gem dine AnyLink-indstillinger i en fil og indlæs dem senere, på denne konsol eller en anden.", // MT_BK_INTRO
        L"OPRET EN BACKUP", // MT_BK_NEW
        L"GENDAN EN BACKUP", // MT_BK_RESTORE
        L"En gendannelse venter. Den anvendes når konsollen genstarter. Ændringer inden da kan gå tabt.", // MT_BK_PENDING
        L"FJERN VENTENDE GENDANNELSE", // MT_BK_DROP
        L"Gem på", // MT_BK_WHERE
        L"Adgangskoder og parringer", // MT_BK_SECRETS
        L"Wi-Fi-adgangskoder og controller-parringer gemmes IKKE. Navnene på dine netværk og controllere gemmes.", // MT_BK_NO_SECRETS
        L"Adgangskoder og parringer gemmes krypteret med en sætning du vælger. Glemmer du den, kan ingen gendanne dem.", // MT_BK_WITH_SECRETS
        L"OPRET", // MT_BK_CREATE
        L"KODESÆTNING", // MT_BK_PHRASE
        L"INDTAST SÆTNINGEN IGEN", // MT_BK_PHRASE_AGAIN
        L"Mindst 8 tegn. Et par uafhængige ord er bedre end én kort kode.", // MT_BK_PHRASE_HINT
        L"Sætningen skal være på mindst 8 tegn.", // MT_BK_PHRASE_SHORT
        L"De to sætninger er ikke ens. Intet blev gemt.", // MT_BK_PHRASE_DIFF
        L"Arbejder. Fjern ikke drevet.", // MT_BK_WORKING
        L"Backup gemt i:", // MT_BK_DONE
        L"Den indeholder ingen adgangskoder eller parringer.", // MT_BK_DONE_PLAIN
        L"Adgangskoder og parringer er krypteret. Gem sætningen: AnyLink gemmer den ikke.", // MT_BK_DONE_SEALED
        L"Linjer som AnyLink ikke kender og udelod, hvis de er private: %u", // MT_BK_OMITTED
        L"Ukendte linjer, kun gemt i den krypterede del når muligt: %u", // MT_BK_OMITTED_SEALED
        L"Der er ingen backups. AnyLink leder efter dem i %s på hvert drev.", // MT_BK_EMPTY
        L"Vælg en backup. Dem med (auto) blev oprettet før en gendannelse.", // MT_BK_PICK
        L"auto", // MT_BK_AUTO
        L"Den har ingen adgangskoder eller parringer. Dine nuværende bevares.", // MT_BK_HAS_PLAIN
        L"Den har krypterede adgangskoder og parringer. Uden sætningen kan du gendanne resten.", // MT_BK_HAS_SEALED
        L"Parrede enheder: %s", // MT_BK_PADS
        L"Indstillinger", // MT_BK_I_SETTINGS
        L"Wi-Fi-netværk", // MT_BK_I_WIFI
        L"Spilprofiler", // MT_BK_I_PROFILES
        L"Controller-tildelinger", // MT_BK_I_MAPPINGS
        L"Bluetooth-parringer", // MT_BK_I_PAIRING
        L"INDTAST SÆTNINGEN", // MT_BK_ENTER_PHRASE
        L"GENDAN DET VALGTE", // MT_BK_APPLY
        L"Slå mindst én del til.", // MT_BK_NONE_MARKED
        L"Oprettet med en nyere AnyLink. Nogle indstillinger virker måske ikke her.", // MT_BK_W_NEWER
        L"Indeholder ukendte data. Ukendte indstillinger bevares som de er; ukendte filer springes over.", // MT_BK_W_UNKNOWN
        L"Konsoltype eller dashboard er anderledes. Værdierne fra denne konsol bevares.", // MT_BK_W_CONSOLE
        L"Parringerne stammer fra en anden Bluetooth-adapter. De controllere skal parres igen.", // MT_BK_W_ADAPTER
        L"Netværk der vil bede om adgangskode igen: %u", // MT_BK_W_NO_KEY
        L"Ikke alt kan være der. Dine nuværende data bevares, og noget udelades.", // MT_BK_W_FULL
        L"Først kopieres dine indstillinger til en anden fil på AnyLink-drevet. Gendannelsen sker ved genstart: indtil da ændres intet, og det du ændrer nu kan gå tabt.", // MT_BK_CONFIRM
        L"Den kopi har ingen adgangskoder eller parringer. Denne gendannelse sletter dem ikke.", // MT_BK_CONFIRM_PLAIN
        L"I den kopi er adgangskoder og parringer krypteret med samme sætning.", // MT_BK_CONFIRM_SEALED
        L"GENDAN", // MT_BK_PREPARE
        L"Klar. Genstart konsollen for at anvende. Hvis noget ikke stemmer bagefter, gendan backuppen mærket (auto).", // MT_BK_READY
        L"SENERE", // MT_BK_LATER
        L"FJERN", // MT_BK_REMOVE
        L"Annulleret. Intet blev ændret.", // MT_BK_E_CANCEL
        L"Alt er allerede ens. Der er intet at gendanne.", // MT_BK_E_NOTHING
        L"De nuværende AnyLink-indstillinger kunne ikke læses. Intet blev ændret.", // MT_BK_E_READ
        L"Drevet mangler eller tillader ikke skrivning. Tjek det og prøv igen.", // MT_BK_E_DRIVE
        L"Der er ikke nok fri plads på drevet. Intet blev ændret.", // MT_BK_E_SPACE
        L"Filen kunne ikke skrives. Drevet kan være fuldt, skrivebeskyttet eller fjernet. Dine indstillinger blev ikke ændret.", // MT_BK_E_WRITE
        L"Konsollen gav ingen tilfældige tal, så intet blev krypteret eller gemt.", // MT_BK_E_RANDOM
        L"Filen er for stor til en backup.", // MT_BK_E_BIG
        L"Sætningen er forkert, eller den krypterede del er ændret. Intet krypteret blev gendannet.", // MT_BK_E_PHRASE
        L"Denne backup er beskadiget. Intet blev ændret.", // MT_BK_E_DAMAGED
        L"Denne backup kræver en nyere AnyLink. Opdater og prøv igen.", // MT_BK_E_NEWER
        L"Denne fil er ikke en AnyLink-backup.", // MT_BK_E_OTHER
        L"AnyLink er ved at installere eller opdatere. Afslut det først og prøv igen.", // MT_BK_E_BUSY
        L"Internet fra telefon via USB", // MT_TETHER
        L"Bruger data eller Wi-Fi fra en Android-telefon. Slå USB-internetdeling til på telefonen efter konsollen er startet. Eksperimentel.", // MT_TETHER_HINT
        L"Genstart konsollen for at anvende. Ikke tilgængelig i fejlsikret tilstand eller Cloud-tilstand.", // MT_TETHER_RESTART
        L"Ingen telefon. Tilslut den og slå USB-internetdeling til.", // MT_TETHER_NONE
        L"Telefon fundet, starter...", // MT_TETHER_STARTING
        L"Forbundet via telefonen.", // MT_TETHER_CONNECTED
        L"Telefonen svarer, men melder ingen forbindelse.", // MT_TETHER_NO_DATA
        L"Wi-Fi er i brug og har forrang.", // MT_TETHER_WAIT_WIFI
        L"Telefonen startede ikke. Slå USB-internetdeling fra og til igen.", // MT_TETHER_ERROR
        L"Ikke nok hukommelse. Prøver selv igen.", // MT_TETHER_LOW_MEMORY
        L"Ikke tilgængelig på denne konsol eller ved denne start.", // MT_TETHER_UNAVAILABLE
        L"NY ENHED, IKKE I TABELLERNE", // MT_NEWDEV
        L"Denne start: normal.", // MT_CG_NOW_NORMAL
        L"Denne start: Cloud-tilstand", // MT_CG_NOW_CLOUD
        L"Cloud-tilstand", // MT_CG_MODE
        L"ÉN GANG", // MT_CG_ONCE
        L"ALTID", // MT_CG_ALWAYS
        L"Hele AnyLink virker, men spil fra GodStix og NexusPlay starter måske ikke eller fryser konsollen.", // MT_CG_H_OFF
        L"Næste start er til cloud-spil. Starten derefter er normal igen helt automatisk.", // MT_CG_H_ONCE
        L"Hver start er til cloud-spil, indtil du ændrer det her.", // MT_CG_H_ALWAYS
        L"I Cloud-tilstand er der ingen spillyd på Bluetooth- eller USB-hovedtelefoner, ingen AmpJack, intet USB Wi-Fi og intet Guide-panel, og andre controllere end Xbox når ikke frem til spillet.", // MT_CG_LOSES
        L"Ændringer gælder fra næste start. Når du afslutter et cloud-spil, gå ikke tilbage til dashboard: sluk konsollen helt. At forlade spillet kan give rød ring.", // MT_CG_AFTER
        L"Test: start også", // MT_CG_TEST
        L"INTET", // MT_CG_T_NONE
        L"USB-PATCHES", // MT_CG_T_KERNEL
        L"CONTROLLERE", // MT_CG_T_PADS
        L"GUIDE-PANEL", // MT_CG_T_GUIDE
        L"Lad den stå på INTET for at spille. Den bruges til at finde hvilken del af AnyLink der driller: Cloud-tilstand starter med denne ene del tilføjet. Starter spillet ikke eller fryser konsollen, sluk den og noter delen.", // MT_CG_TEST_HELP
        L"FORBINDER", // MT_BT_ST_CONNECTING
        L"AFBRYDER", // MT_BT_ST_CLOSING
        L"FEJLEDE", // MT_BT_ST_FAILED
        L"Tryk på knappen på controlleren", // MT_BT_PRESS_PAD
        L"SKÆRMFORMAT", // MT_CFG_SCREEN_SHAPE
        L"TEKSTSTØRRELSE", // MT_CFG_TEXT_SIZE
        L"NORMAL", // MT_TEXT_NORMAL
        L"STOR", // MT_TEXT_LARGE
        L"Ser det rigtigt ud? Uden bekræftelse vender forrige indstilling tilbage om %u s.", // MT_SCREEN_ASK
        L"BEHOLD", // MT_SCREEN_KEEP
        L"FORRIGE SKÆRMINDSTILLING GENDANNET", // MT_SCREEN_REVERTED
        L"GENSTART ENHEDER", // MT_DV_TITLE
        L"ALLE", // MT_DV_ALL
        L"USB-LYD", // MT_DV_AUDIO
        L"USB-CONTROLLERE", // MT_DV_PADS
        L"VENT", // MT_DV_WAIT
        L"INGEN", // MT_DV_ABSENT
        L"KLAR", // MT_DV_READY
        L"DELT", // MT_DV_SHARED
        L"INTET SVAR", // MT_DV_NO_ANSWER
        L"Genstarter de USB-enheder som AnyLink 360 styrer, uden at tage dem ud. USB-drev, hubs samt Xbox 360- og Xbox One-controllere røres aldrig.", // MT_DV_HELP
        L"En enhed kom ikke tilbage. Konsollen kan ikke afbryde strømmen til en USB-port: sluk konsollen, tag enheden ud i 10 sekunder, sæt den i igen og tænd.", // MT_DV_POWER
        L"Genstart nu? Lyd, netværk eller controllere kan stoppe i op til et halvt minut. De kommer selv tilbage.", // MT_DV_ASK
        L"Controlleren du bruger afhænger af den og vil afbryde. Kommer den ikke tilbage, så tryk på dens knap.", // MT_DV_ASK_PAD
        L"NEJ", // MT_DV_NO
        L"JA", // MT_DV_YES
        L"Genstarter. Du kan forlade denne skærm: den gør sig selv færdig.", // MT_DV_RUNNING
        L"Ikke muligt i Cloud-tilstand eller under et cloud-spil.", // MT_DV_CLOUD
        L"En opdatering hentes eller kopieres. Prøv igen når den er færdig.", // MT_DV_UPDATE
        L"Konsollen er stadig ved at starte. Prøv igen om et par sekunder.", // MT_DV_BOOT
        L"DELT: en del af enheden tilhører ikke AnyLink 360, f.eks. et USB-drev. Den blev ikke rørt.", // MT_DV_SHARED_HELP
        L"Lukker enhederne. Konsollen genstarter nu.", // MT_DV_CLOSING
        L"MANAGER-LYDE", // MT_CFG_SOUNDS
        L"LYDSTYRKE FOR LYDE", // MT_CFG_SOUND_VOLUME
        L"KONSOL-PLUGINS", // MT_PL_TITLE
        L"INDLÆST", // MT_PL_LOADED
        L"DEAKTIVERET", // MT_PL_OFF
        L"FIL MANGLER", // MT_PL_MISSING
        L"%s læser denne fil, når konsollen starter.", // MT_PL_READS
        L"Ikke i brug: %s læses først.", // MT_PL_SHADOW
        L"Ingen launch.ini eller pploader.ini fundet på harddisk, USB eller hukommelsesenheder. Ligger din på et USB-drev, sæt det i og åbn skærmen igen.", // MT_PL_NONE
        L"A deaktiverer det valgte plugin eller aktiverer det igen. Dets fil slettes ikke.", // MT_PL_HELP
        L"Deaktiver dette plugin? Det bliver på listen så du kan aktivere det igen, og en kopi af ini gemmes som .anylink.bak. Gælder efter genstart.", // MT_PL_ASK_OFF
        L"Aktiver dette plugin igen? Det vender tilbage til sit slot eller det første frie. Gælder efter genstart.", // MT_PL_ASK_ON
        L"Dette er AnyLink. Efter genstart virker dets controllere, Bluetooth og netværk ikke: hav en Xbox 360-controller klar. For at aktivere igen, åbn denne Manager og vend tilbage hertil.", // MT_PL_ASK_SELF
        L"JA, DEAKTIVER", // MT_PL_YES_OFF
        L"JA, AKTIVER", // MT_PL_YES_ON
        L"Gemt. Det gælder når konsollen genstarter.", // MT_PL_DONE
        L"Med ABadAvatar eller XeUnshackle skal exploitet køres igen efter genstart.", // MT_PL_RERUN
        L"Denne launch.ini ligger i konsollens interne flash, hvor AnyLink ikke skriver. Ændr den med DashLaunch.", // MT_PL_FLASH
        L"Filen blev ændret siden læsning. Intet blev rørt; tjek listen og prøv igen.", // MT_PL_E_CHANGED
        L"Alle 5 slots er i brug. Deaktiver et andet plugin først.", // MT_PL_E_FULL
        L"Denne ini kan ikke læses eller ændres sikkert: beskadiget, UTF-16 eller over 16 KB. Intet blev rørt.", // MT_PL_E_READ
        L"Ændringen kunne ikke gemmes. Tjek at drevet har fri plads og ikke er skrivebeskyttet.", // MT_PL_E_WRITE
        L"Konsoldatoen er forkert (f.eks. 2005). Tryk Y i Hastighedstest for at synkronisere uret.", // MT_M_TLS_CLOCK_BAD
        L"SYNK. UR", // MT_CLOCK_SYNC_BTN
        L"SYNK. UR...", // MT_CLOCK_SYNCING
        L"UR SYNKRONISERET", // MT_CLOCK_SYNC_OK
        L"UR-SYNK. FEJLEDE", // MT_CLOCK_SYNC_FAIL
        L"DASHBOARD VED AFSLUTNING", // MT_CFG_EXIT_DASH
    }
};

const wchar_t* const kLangNames[ML_COUNT] = {
    L"English", L"Español", L"Português", L"Français", L"Русский", L"Polski", L"Deutsch", L"简体中文", L"Dansk"
};

int g_lang = ML_EN;
const char* g_utf8[ML_COUNT][MT_COUNT];
const char* g_names[ML_COUNT];
bool g_ready = false;

// Solo BMP: basta para los 9 idiomas. out = NULL solo mide.
size_t ToUtf8(const wchar_t* s, char* out) {
    size_t n = 0u;
    for (; *s; ++s) {
        const unsigned int c = static_cast<unsigned int>(*s) & 0xFFFFu;
        if (c < 0x80u) {
            if (out) out[n] = static_cast<char>(c);
            n += 1u;
        } else if (c < 0x800u) {
            if (out) {
                out[n] = static_cast<char>(0xC0u | (c >> 6));
                out[n + 1u] = static_cast<char>(0x80u | (c & 0x3Fu));
            }
            n += 2u;
        } else {
            if (out) {
                out[n] = static_cast<char>(0xE0u | (c >> 12));
                out[n + 1u] = static_cast<char>(0x80u | ((c >> 6) & 0x3Fu));
                out[n + 2u] = static_cast<char>(0x80u | (c & 0x3Fu));
            }
            n += 3u;
        }
    }
    if (out) out[n] = '\0';
    return n + 1u;
}

// El primer uso llega desde el hilo principal (MSetLang al arrancar), antes de
// que exista ningun hilo de descarga: no hace falta candado.
void Build() {
    size_t total = 0u;
    int l, i;
    for (l = 0; l < ML_COUNT; ++l) {
        for (i = 0; i < MT_COUNT; ++i) if (kTexts[l][i]) total += ToUtf8(kTexts[l][i], NULL);
        total += ToUtf8(kLangNames[l], NULL);
    }
    char* p = static_cast<char*>(malloc(total));
    for (l = 0; l < ML_COUNT; ++l) {
        for (i = 0; i < MT_COUNT; ++i) {
            g_utf8[l][i] = "";
            if (p && kTexts[l][i]) { g_utf8[l][i] = p; p += ToUtf8(kTexts[l][i], p); }
        }
        g_names[l] = "";
        if (p) { g_names[l] = p; p += ToUtf8(kLangNames[l], p); }
    }
    g_ready = true;
}

int ValidLang(int lang) {
    return (lang >= 0 && lang < ML_COUNT) ? lang : ML_EN;
}

} // namespace

void MSetLang(int lang) {
    if (!g_ready) Build();
    g_lang = ValidLang(lang);
}

int MGetLang() {
    return g_lang;
}

const char* MTextIn(int lang, ManagerText id) {
    if (!g_ready) Build();
    if (id < 0 || id >= MT_COUNT) return "";
    return g_utf8[ValidLang(lang)][id];
}

const char* MText(ManagerText id) {
    return MTextIn(g_lang, id);
}

const char* MLangCode(int lang) {
    static const char* const kCodes[ML_COUNT] = { "EN", "ES", "PT", "FR", "RU", "PL", "DE", "ZH", "DA" };
    return kCodes[ValidLang(lang)];
}

const char* MLangName(int lang) {
    if (!g_ready) Build();
    return g_names[ValidLang(lang)];
}
