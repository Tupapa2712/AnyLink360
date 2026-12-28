// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// Audio USB (USB Audio Class 1.0) como driver USBD SEPARADO del HCI Bluetooth.
// Fase 1: UAC1, PCM 48 kHz, 16-bit, mono/estéreo, endpoint isochronous OUT.
// Sin parches de kernel, sin UsbdPowerDown/DriverEntry, sin tocar OHCI.

struct UsbAudioRuntimeStatus {
    bool enabled;
    bool attached;
    bool ready;
    bool streaming;
    bool hasMic;
    bool micReady;
    u16  micLevel;
    u16  vid;
    u16  pid;
    u16  sampleRate;
    u16  maxPacket;
    u8   channels;
    u8   bitDepth;
    u8   channelMode;
    u8   ifNum;
    u8   altSetting;
    u8   epAddr;
    u32  packetsSent;
    u32  underruns;
    u32  overruns;
    u32  lastStatus;
    char deviceName[64];
    char lastError[96];
};

bool UsbAudio_Initialize();
void UsbAudio_Shutdown();
// Al descargar: retira los anillos y los deja en out (dos huecos) para devolverlos luego.
int  UsbAudio_TakeMemory(void** out);
void UsbAudio_TickPassive();

// Integracion en el MISMO driver USBD del HCI (sin segundo registro).
bool UsbAudio_MatchInterface(const unsigned char* ifDesc, const void* devDesc);
void UsbAudio_AddDevice(void* device);
void UsbAudio_RemoveDevice(void* device);
bool UsbAudio_IsDevice(void* device);

// Llamado desde el callback MEC con PCM estéreo nativo (big-endian) sin volumen.
// Devuelve false si no hay dispositivo/ruta USB activa o si el ring está lleno.
bool UsbAudio_PushStereo16(const short* pcm, u32 frames);

// 5.1: buffer intercalado de 6 canales (FL,FR,FC,LFE,BL,BR) sin volumen.
// Si el dispositivo es 6ch se envia tal cual; si es 2ch/1ch se downmixea.
bool UsbAudio_PushSurround16(const short* interleaved6, u32 frames);
u8   UsbAudio_GetChannels();

// Captura de microfono USB (mono 16-bit 48 kHz interno).
size_t UsbAudio_ReadMic16(short* dst, u32 maxSamples);
u16    UsbAudio_GetMicLevel();
bool   UsbAudio_IsMicReady();
void   UsbAudio_SetMicMonitor(bool enabled);
bool   UsbAudio_IsMicMonitor();

// Prueba de canales: recorre cada salida del dispositivo segun el modo.
void UsbAudio_StartChannelTest(u32 msPerChannel);
bool UsbAudio_IsChannelTestActive();
void UsbAudio_FillChannelTest(short* pcm6, u32 frames);

void UsbAudio_GetStatus(UsbAudioRuntimeStatus& out);

// Ruta: 0 = Auto/Both, 1 = Solo BT, 2 = Solo USB, 3 = Off
void UsbAudio_SetOutputMode(u8 mode);
u8   UsbAudio_GetOutputMode();
bool UsbAudio_IsUsbRouteEnabled();
bool UsbAudio_IsBtRouteEnabled();

// Canales USB: 0 Auto, 1 Stereo(2), 2 3.1(4), 3 4.1(5), 4 5.1(6), 5 7.1(8)
void UsbAudio_SetChannelMode(u8 mode);
u8   UsbAudio_GetChannelMode();

void UsbAudio_SetEnabled(bool enabled);
bool UsbAudio_IsEnabled();
void UsbAudio_SetDualSenseAudioEnabled(bool enabled);

void UsbAudio_SetVolume(u8 volumePercent);
u8   UsbAudio_GetVolume();
void UsbAudio_SetMute(bool muted);
bool UsbAudio_IsMuted();
float UsbAudio_GetGain();
