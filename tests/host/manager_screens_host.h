// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// manager_app.cpp entero en el PC: lo de la consola que no hace falta para dibujar se
// sustituye aqui, y la prueba entra en la clase para poner cada pantalla como quiera.
#include <xtl.h>
#include <string>
#include <vector>
#include <map>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define private public
#define main ManagerMain
#include "manager/manager_app.cpp"
#undef main
#undef private

// Pantalla y reloj.
XVIDEO_MODE g_fakeVideo = { 1280, 720, TRUE };
int g_fakeTextures = 0;
size_t g_fakeTextureBytes = 0;
bool g_fakeFailTextures = false;
bool g_fakeRaster = true;
int g_fakeResetFails = 0;
DWORD g_tick = 100000u;
extern "C" DWORD WINAPI FakeTickCount(void) { return g_tick; }     // /DGetTickCount=FakeTickCount

// Mando.
XINPUT_GAMEPAD g_fakePad;
bool g_fakePadOn = true;
extern "C" DWORD WINAPI XInputGetState(DWORD i, XINPUT_STATE* s) throw() {
    memset(s, 0, sizeof(*s));
    if (i != 0u || !g_fakePadOn) return ERROR_DEVICE_NOT_CONNECTED;
    s->Gamepad = g_fakePad;
    return ERROR_SUCCESS;
}
extern "C" DWORD WINAPI XInputSetState(DWORD, XINPUT_VIBRATION*) throw() { return ERROR_SUCCESS; }
extern "C" DWORD WINAPI XInputGetCapabilities(DWORD i, DWORD, XINPUT_CAPABILITIES* c) throw() {
    memset(c, 0, sizeof(*c));
    return i == 0u ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}
extern "C" DWORD WINAPI XInputGetKeystroke(DWORD, DWORD, PXINPUT_KEYSTROKE) throw() { return ERROR_EMPTY; }

// Nucleo.
extern "C" {
static MGR_KRNL_VERSION s_krnl = { 2, 0, 17559, 0 };
static volatile DWORD s_hardware = 0u;
MGR_KRNL_VERSION* XboxKrnlVersion = &s_krnl;
volatile DWORD* XboxHardwareInfo = &s_hardware;
HRESULT __stdcall ObCreateSymbolicLink(PANSI_STRING_MGR, PANSI_STRING_MGR) { return 0; }
HRESULT __stdcall ObDeleteSymbolicLink(PANSI_STRING_MGR) { return 0; }
}

// Ajustes de config.ini, en memoria.
std::map<std::string, std::string> g_ini;
bool g_iniFails = false;
int g_iniWrites = 0;
int AnyLinkInstaller_ReadNumber(const char* k, int d) { return g_ini.count(k) ? atoi(g_ini[k].c_str()) : d; }
bool AnyLinkInstaller_WriteText(const char* k, const char* v) { if (g_iniFails) return false; ++g_iniWrites; g_ini[k] = v; return true; }
bool AnyLinkInstaller_WriteNumber(const char* k, int v) { char b[16]; sprintf(b, "%d", v); return AnyLinkInstaller_WriteText(k, b); }
bool AnyLinkInstaller_ReadText(const char* k, char* out, size_t cap) {
    if (!g_ini.count(k)) return false;
    strncpy(out, g_ini[k].c_str(), cap - 1); out[cap - 1] = '\0';
    return true;
}
bool AnyLinkInstaller_ReadSetting(const char* k, bool d) { return AnyLinkInstaller_ReadNumber(k, d ? 1 : 0) != 0; }
bool AnyLinkInstaller_WriteSetting(const char* k, bool v) { return AnyLinkInstaller_WriteNumber(k, v ? 1 : 0); }

// Lo que contestan las tareas de fondo.
AnyLinkUpdateSnapshot g_upd;
MsetInfo g_updInfo;
ReleaseTags g_updTags;
AnyLinkFirmwareSnapshot g_fw;
AnyLinkInstallerSnapshot g_inst;
AnyLinkInstallerEnv g_instEnv;
AnyLinkStartupUpdateInfo g_startup;
AnyLinkSpeedTestSnapshot g_speed;
AnyLinkPluginDiag g_diag;
BackupReply g_backup;
bool g_backupBusy = false;
unsigned g_backupPct = 0u;
NetProbeResult g_probe = NETPROBE_IDLE;

// El que decide es el de verdad; aqui solo se apunta lo que sonaria.
std::vector<int> g_sounds;
UiAudio::UiAudio() : m_engine(NULL), m_master(NULL), m_userFiles(0), m_on(true), m_volume(0) {}
UiAudio::~UiAudio() {}
bool UiAudio::Initialize() { return true; }
void UiAudio::Shutdown() {}
void UiAudio::SetSettings(bool on, int volume) { m_on = on; m_volume = volume; }
int UiAudio::Ready() const { return UISND_COUNT; }
void UiAudio::EndFrame(unsigned int now, const UiSoundFrame& f, bool quiet) {
    int s[2];
    const int n = m_picker.End(now, f, quiet, s);
    for (int i = 0; m_on && i < n; ++i) g_sounds.push_back(s[i]);
}

void AnyLinkUpdate_Init() {}
void AnyLinkUpdate_GetSnapshot(AnyLinkUpdateSnapshot& o) { o = g_upd; }
bool AnyLinkUpdate_IsBusy() { return g_upd.state >= ANYLINK_UPDATE_CHECKING && g_upd.state <= ANYLINK_UPDATE_INSTALLING; }
bool AnyLinkUpdate_Start(const AnyLinkUpdateRequest&) { return true; }
bool AnyLinkUpdate_HasPendingLaunch() { return false; }
bool AnyLinkUpdate_LaunchPending() { return false; }
void AnyLinkUpdate_SetLaunch(const char*) {}
void AnyLinkUpdate_GetInfo(MsetInfo& o) { o = g_updInfo; }
void AnyLinkUpdate_GetTags(ReleaseTags& o) { o = g_updTags; }
bool AnyLinkUpdate_GetManagerPath(char* o, size_t cap) { _snprintf(o, cap, "game:\\default.xex"); return true; }
bool AnyLinkUpdate_ProcessStagedSelfUpdate(char*, size_t) { return true; }

void AnyLinkFirmware_Init() {}
void AnyLinkFirmware_GetSnapshot(AnyLinkFirmwareSnapshot& o) { o = g_fw; }
bool AnyLinkFirmware_IsBusy() { return g_fw.state >= ANYLINK_FIRMWARE_CHECKING && g_fw.state <= ANYLINK_FIRMWARE_INSTALLING; }
bool AnyLinkFirmware_Start(const char*) { return true; }
bool AnyLinkFirmware_VerifyLocal(const char*, char* d, size_t dc, char* a, size_t ac, unsigned long* n, bool* r) {
    if (d) _snprintf(d, dc, "Hdd1:\\AnyLink\\firmware");
    if (a) _snprintf(a, ac, "Hdd1:\\AnyLink\\");
    if (n) *n = 41ul;
    if (r) *r = true;
    return true;
}

void AnyLinkInstaller_Init() {}
bool AnyLinkInstaller_IsBusy() { return g_inst.state == ANYLINK_INSTALL_WORKING; }
void AnyLinkInstaller_GetSnapshot(AnyLinkInstallerSnapshot& o) { o = g_inst; }
bool AnyLinkInstaller_CheckFirstRunNeeded(bool, int*) { return false; }
bool AnyLinkInstaller_SaveConfigPrefs(int, bool, int, const char*) { return true; }
bool AnyLinkInstaller_SaveLanguage(int) { return true; }
int AnyLinkInstaller_DetectHack(unsigned long, bool* sure) { if (sure) *sure = true; return ANYLINK_HACK_RGH; }
void AnyLinkInstaller_DiagnosePlugin(bool, unsigned long, AnyLinkPluginDiag& o) { o = g_diag; }
void AnyLinkInstaller_MountDrives() {}
void AnyLinkInstaller_ScanEnvironment(int, int, unsigned long, AnyLinkInstallerEnv& o) { o = g_instEnv; }
void AnyLinkInstaller_StartStartupUpdateCheck(const char*, unsigned long) {}
void AnyLinkInstaller_GetStartupUpdate(AnyLinkStartupUpdateInfo& o) { o = g_startup; }
void AnyLinkInstaller_DismissStartupUpdate() { g_startup.dismissed = true; }
bool AnyLinkInstaller_ClearSlots(int, int, unsigned int, int*, char*, size_t) { return true; }
bool AnyLinkInstaller_Start(const AnyLinkInstallerOptions&) { return true; }
void AnyLinkInstaller_LoadPlugins(unsigned long, PluginView& v, int at) {
    static const char kText[] = "[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\nplugin2 = Hdd:\\Plugins\\GodStixTools.xex\r\n"
                                "plugin3 = Usb:\\xbdm.xex\r\n;AnyLink-off plugin4 = Hdd:\\UsbdSecPatch.xex\r\n";
    memset(&v, 0, sizeof(v));
    v.files = PluginSources_Order(9u, false, v.order);
    v.at = at < v.files ? at : 0;
    v.readable = true;
    v.rerun = true;
    v.count = PluginSlots_List(kText, v.entry);
    v.self[0] = true;
    v.badge[0] = PLB_LOADED;
    v.badge[2] = PLB_MISSING;
}
int AnyLinkInstaller_ChangePlugin(const PluginSource&, const PluginEntry&, int*) { return PSLOT_OK; }
int g_reboots = 0;
void AnyLinkInstaller_RebootConsole() { ++g_reboots; }
bool AnyLinkInstaller_TakeLaunch(char*, size_t) { return false; }

void AnyLinkSpeedTest_Init() {}
bool AnyLinkSpeedTest_Start() { return true; }
void AnyLinkSpeedTest_Cancel() {}
void AnyLinkSpeedTest_Shutdown() {}
bool AnyLinkSpeedTest_IsBusy() { return g_speed.state == ANYLINK_SPEED_PING || g_speed.state == ANYLINK_SPEED_DOWNLOAD; }
void AnyLinkSpeedTest_GetSnapshot(AnyLinkSpeedTestSnapshot& o) { o = g_speed; }

void ManagerClock_Init() {}
void ManagerClock_Shutdown() {}
void ManagerClock_LogInitialState() {}
unsigned long long ManagerClock_GetSystemUnix() { return 1798843939ULL; }
bool ManagerClock_IsSystemClockValid() { return true; }
bool ManagerClock_StartAsyncSync() { return true; }
bool ManagerClock_IsBusy() { return false; }
ManagerClockSyncState ManagerClock_PollResult(char*, size_t) { return MCLK_IDLE; }

void Ftp_Init() {}
void Ftp_Poll() {}
void Ftp_Shutdown() {}
bool NetProbe_Start() { return true; }
void NetProbe_Cancel() {}
NetProbeResult NetProbe_State() { return g_probe; }
void NetProbe_Shutdown() {}
bool BackupTask_Start(const BackupRequest&) { return true; }
void BackupTask_Cancel() {}
bool BackupTask_Busy(unsigned& pct) { pct = g_backupPct; return g_backupBusy; }
const BackupReply& BackupTask_Reply() { return g_backup; }
void BackupTask_Close() {}
void BackupTask_Shutdown() {}
bool ManagerSet_HasPending(const char*) { return false; }
DashPaths g_dashes;
void ManagerSet_FindDashes(DashPaths& o) { o = g_dashes; }
void ManagerSet_SignalText(unsigned int, char* o, size_t cap) { _snprintf(o, cap, "RGH/JTAG (Dashlaunch)"); }

// El plugin: ordinales que la prueba registra.
std::map<DWORD, void*> g_exports;
extern "C" NTSTATUS __stdcall XexGetModuleHandle(LPCSTR, PHANDLE h) { *h = reinterpret_cast<HANDLE>(1); return g_exports.empty() ? -1 : 0; }
extern "C" NTSTATUS __stdcall XexGetProcedureAddress(HANDLE, DWORD o, PVOID out) {
    *static_cast<void**>(out) = g_exports.count(o) ? g_exports[o] : NULL;
    return g_exports.count(o) ? 0 : -1;
}

extern "C" NTSTATUS __stdcall NtCreateFile(PHANDLE, ACCESS_MASK, void*, void*, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG) { return -1; }
extern "C" NTSTATUS __stdcall NtReadFile(HANDLE, HANDLE, PVOID, PVOID, void*, PVOID, ULONG, PLARGE_INTEGER) { return -1; }
extern "C" NTSTATUS __stdcall NtClose(HANDLE) { return 0; }

static bool ShotSave(const char* path) {
    const IDirect3DDevice9* d = IDirect3DDevice9::Last();
    FILE* f = d ? fopen(path, "wb") : NULL;
    if (!f) return false;
    BITMAPFILEHEADER h = { 0x4D42, static_cast<DWORD>(54 + d->w * d->h * 4), 0, 0, 54 };
    BITMAPINFOHEADER i = { sizeof(i), d->w, -d->h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    fwrite(&h, sizeof(h), 1, f); fwrite(&i, sizeof(i), 1, f);
    const bool ok = fwrite(&d->fb[0], 4, d->fb.size(), f) == d->fb.size();
    fclose(f);
    return ok;
}
