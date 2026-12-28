#pragma once

#include <stddef.h>

bool UsbEnetHooks_Install(char* conflictOut, size_t conflictCap);
bool UsbEnetHooks_ActivateInterface();
void UsbEnetHooks_DeactivateInterface();
void UsbEnetHooks_Remove();
// Con wifi=1: apaga la interfaz si el arbitro le ha dado la red al Wi-Fi.
void UsbEnetHooks_YieldIfAsked();
bool UsbEnetHooks_VerifyAndDegrade(char* conflictOut, size_t conflictCap);
bool UsbEnetHooks_IsInstalled();
bool UsbEnetHooks_IsInterfaceActive();
bool UsbEnetHooks_ConsumeFault();
void UsbEnetHooks_AttachExistingUsers();
void UsbEnetHooks_DrainTrace();
bool UsbEnetHooks_ValidateKernelTargets(char* conflictOut, size_t conflictCap);

// Arreglos candidatos de salida de Cloud (inertes si no se llaman).
void UsbEnetHooks_SetCloudSession(bool active);
void UsbEnetHooks_SetCloudDetach(bool syncDetach, bool safe);
// Usuarios XNet adjuntos ahora mismo. Solo los cuenta; IRQL <= DISPATCH.
unsigned int UsbEnetHooks_UserCount();
// ms que lleva un NicDetach dentro (0 = ninguno): un titulo que no acaba de cerrarse.
unsigned int UsbEnetHooks_DetachBusyMs();
// Suelta los usuarios XNet retail/ilegibles y bloquea su re-enganche holdMs.
// takeOffline ademas desactiva la interfaz NIC durante ese tiempo.
unsigned int UsbEnetHooks_CloudExit(unsigned int holdMs, bool takeOffline);
bool UsbEnetHooks_CloudOfflineActive();
void UsbEnetHooks_SetCloudQuiet(unsigned int ms);
bool UsbEnetHooks_CloudQuietActive();
