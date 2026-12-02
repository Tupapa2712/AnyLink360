@echo off
setlocal enabledelayedexpansion
set XEDK=C:\Program Files (x86)\Microsoft Xbox 360 SDK
set PATH=%XEDK%\bin\win32;%PATH%
set INCLUDE=%XEDK%\include\xbox
set LIB=%XEDK%\lib\xbox

cd /d "%~dp0"
if not exist build\obj\btstack mkdir build\obj\btstack

set BT_SRC=third_party\btstack\src
set SBC_SRC=third_party\btstack\3rd-party\bluedroid\encoder\srce
set SBC_INC=third_party\btstack\3rd-party\bluedroid\encoder\include
set BT_INC=/Isrc /Isrc\compat /I%BT_SRC% /I%BT_SRC%\classic /I%BT_SRC%\ble /I%BT_SRC%\ble\gatt-service /I%SBC_INC%
set BT_CFLAGS=/nologo /O2 /MT /W3 /TP /wd4800 /wd4244 /wd4267 /wd4018 /wd4100 /wd4996 /wd4127 /wd4389 /wd4245 /wd4505 /wd4309 /wd4305 /D_XBOX /DNDEBUG %BT_INC%
set MY_CFLAGS=/nologo /O2 /MT /W4 /WX /Dinline=__inline /D_XBOX /DNDEBUG %BT_INC%

echo [BT360] Compiling pure-C BTstack static core + Classic HID + BLE HOGP + A2DP/AVDTP/SBC...
set BT_OBJS=
for %%F in (
    %BT_SRC%\btstack_linked_list.c
    %BT_SRC%\btstack_memory.c
    %BT_SRC%\btstack_memory_pool.c
    %BT_SRC%\btstack_ring_buffer.c
    %BT_SRC%\btstack_run_loop.c
    %BT_SRC%\btstack_run_loop_base.c
    %BT_SRC%\btstack_util.c
    %BT_SRC%\btstack_tlv.c
    %BT_SRC%\btstack_crypto.c
    %BT_SRC%\btstack_hid_parser.c
    %BT_SRC%\ad_parser.c
    %BT_SRC%\hci.c
    %BT_SRC%\hci_cmd.c
    %BT_SRC%\hci_event.c
    %BT_SRC%\hci_event_builder.c
    %BT_SRC%\hci_dump.c
    %BT_SRC%\l2cap.c
    %BT_SRC%\l2cap_signaling.c
    %BT_SRC%\classic\btstack_link_key_db_tlv.c
    %BT_SRC%\classic\sdp_util.c
    %BT_SRC%\classic\sdp_client.c
    %BT_SRC%\classic\sdp_server.c
    %BT_SRC%\classic\hid_host.c
    %BT_SRC%\classic\avdtp.c
    %BT_SRC%\classic\avdtp_acceptor.c
    %BT_SRC%\classic\avdtp_initiator.c
    %BT_SRC%\classic\avdtp_source.c
    %BT_SRC%\classic\avdtp_util.c
    %BT_SRC%\classic\a2dp.c
    %BT_SRC%\classic\a2dp_source.c
    %BT_SRC%\classic\btstack_sbc_encoder_bluedroid.c
    %SBC_SRC%\sbc_analysis.c
    %SBC_SRC%\sbc_dct.c
    %SBC_SRC%\sbc_dct_coeffs.c
    %SBC_SRC%\sbc_encoder.c
    %SBC_SRC%\sbc_enc_bit_alloc_mono.c
    %SBC_SRC%\sbc_enc_bit_alloc_ste.c
    %SBC_SRC%\sbc_enc_coeffs.c
    %SBC_SRC%\sbc_packing.c
    %BT_SRC%\ble\att_dispatch.c
    %BT_SRC%\ble\gatt_client.c
    %BT_SRC%\ble\gatt_service_client.c
    %BT_SRC%\ble\le_device_db_tlv.c
    %BT_SRC%\ble\sm.c
    %BT_SRC%\ble\gatt-service\hids_host.c
) do (
    set NAME=%%~nF
    cl.exe %BT_CFLAGS% /c /Fobuild\obj\btstack\!NAME!.obj "%%F"
    if errorlevel 1 exit /b 1
    set BT_OBJS=!BT_OBJS! build\obj\btstack\!NAME!.obj
)

echo [BT360] Compiling BT360 plugin sources (Release ^| Xbox 360, /W4 /WX)...
for %%F in (
    src\bt360_log.c
    src\bt360_detour.c
    src\bt360_remap.c
    src\bt360_xinput.c
    src\bt360_hid_parse.c
    src\bt360_usb_hid.c
    src\bt360_usb_audio.c
    src\bt360_bt_fw.c
    src\bt360_guide_ui.c
    src\bt360_audio.c
    src\hci_transport_xb360.c
    src\btstack_port_xb360.c
    src\bt360_host.c
    src\main.c
) do (
    set NAME=%%~nF
    cl.exe %MY_CFLAGS% /c /Fobuild\obj\!NAME!.obj "%%F"
    if errorlevel 1 exit /b 1
)

echo [BT360] Linking bt360.xex (System DLL with exported IPC ordinals @1..@24)...
link.exe /nologo /DLL /DEF:src\bt360.def /MAP:build\bt360.map /BASE:0x81E60000 /OUT:build\bt360.xex /XEXCONFIG:src\xex.xml /ENTRY:_DllMainCRTStartup /SUBSYSTEM:XBOX /NODEFAULTLIB:xapilibd.lib /NODEFAULTLIB:libcmtd.lib build\obj\bt360_log.obj build\obj\bt360_detour.obj build\obj\bt360_remap.obj build\obj\bt360_xinput.obj build\obj\bt360_hid_parse.obj build\obj\bt360_usb_hid.obj build\obj\bt360_usb_audio.obj build\obj\bt360_bt_fw.obj build\obj\bt360_guide_ui.obj build\obj\bt360_audio.obj build\obj\hci_transport_xb360.obj build\obj\btstack_port_xb360.obj build\obj\bt360_host.obj build\obj\main.obj %BT_OBJS% xapilib.lib libcmt.lib xboxkrnl.lib
if errorlevel 1 exit /b 1

echo [BT360] Verifying XEX header and exports...
imagexex.exe /DUMP build\bt360.xex
