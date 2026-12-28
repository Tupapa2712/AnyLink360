// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Asistente "Conectar a Wi-Fi" (6.0 X5): guia sobre la pantalla Wi-Fi de W8 (las
// mismas ordenes al plugin) y prueba la conexion. Habla con la consola a traves de
// WifiWizHost, y por eso se prueba en el PC con un plugin simulado. La clave solo
// pasa por aqui para ir a la peticion, y se borra.

#include "i18n.h"
#include "net_probe.h"
#include "pad_screen.h"
#include "../src/anylink_ipc.h"

class WifiWizHost {
public:
    virtual ~WifiWizHost() {}
    virtual bool HasWifi() = 0;                     // false: el plugin es anterior
    virtual bool Attached() = 0;
    virtual bool Info(AnyLinkWifiInfo& out) = 0;
    virtual int  List(unsigned long kind, AnyLinkWifiNet* out, int cap) = 0;
    virtual unsigned Do(unsigned long op, unsigned long value, const AnyLinkWifiRequest* req) = 0;
    virtual bool ConsoleHasAddress() = 0;           // por el cable o por el Wi-Fi
    virtual bool PreferWifi() = 0;                  // net_prefer=wifi
    virtual void AskSsid() = 0;                     // teclado; al aceptar, SsidTyped
    virtual void AskPassword(const AnyLinkWifiRequest& net, unsigned char security) = 0;    // y PassTyped
    virtual bool ProbeStart() = 0;
    virtual void ProbeCancel() = 0;
    virtual NetProbeResult ProbeState() = 0;
    virtual void Reboot() = 0;
    virtual void OpenWifiScreen() = 0;              // la de siempre, para lo demas
    virtual unsigned NowMs() = 0;
};

enum WifiWizStep { WW_CHECK = 0, WW_NETS, WW_CONNECT, WW_TEST, WW_RESULT };
enum WifiWizAdapter {
    WWA_NO_PLUGIN = 0, WWA_OLD_PLUGIN, WWA_OFF, WWA_RESTART, WWA_NO_ADAPTER, WWA_NO_DRIVER, WWA_FW, WWA_ERROR, WWA_MEMORY,
    WWA_STARTING, WWA_READY
};
enum WifiWizResult {
    WWR_OK = 0,
    WWR_CABLE, WWR_DNS, WWR_NOREPLY, WWR_PORTAL,        // conectado a la red, con un aviso
    WWR_KEY, WWR_SIGNAL, WWR_SECURITY, WWR_REJECTED, WWR_DHCP, WWR_ADAPTER, WWR_TIMEOUT     // no se conecto
};

WifiWizAdapter WifiWiz_Adapter(bool attached, bool hasWifi, const AnyLinkWifiInfo* info);
// Por que no se une a la red; WWR_OK: aun no se puede decir.
WifiWizResult WifiWiz_JoinError(const AnyLinkWifiInfo& info, bool atLimit);
inline bool WifiWiz_Joined(WifiWizResult r) { return r <= WWR_PORTAL; }

class WifiWizard {
public:
    static const int kNets = 32;

    WifiWizard();
    void Open(WifiWizHost& host);
    bool Update(WifiWizHost& host, const PadKeys& keys);      // false: salir
    void Leave(WifiWizHost& host);                            // no deja a medias una red sin confirmar
    void SsidTyped(WifiWizHost& host, const wchar_t* text);
    void PassTyped(WifiWizHost& host, const wchar_t* text);
    void Draw(XboxClassicRenderer& r, const PadSkin& skin, WifiWizHost& host, float x, float y, float w, float h);
    ManagerText Prompt(char button) const;

    WifiWizStep Step() const { return m_step; }
    WifiWizAdapter Adapter() const { return m_adapter; }
    WifiWizResult Result() const { return m_result; }
    int Cursor() const { return m_cursor; }
    int Nets() const { return m_count; }
    bool Added() const { return m_added; }
    ManagerText Notice() const { return m_notice; }

private:
    void Poll(WifiWizHost& host, bool force);
    void Go(WifiWizStep step);
    void Scan(WifiWizHost& host);
    void Select(WifiWizHost& host, const AnyLinkWifiNet& net);
    void Join(WifiWizHost& host, unsigned long op);
    void Finish(WifiWizHost& host, WifiWizResult result);
    void Discard(WifiWizHost& host);        // olvida la red que creo este asistente
    void Retry(WifiWizHost& host);
    void StartTest();
    bool Target(const unsigned char* ssid, unsigned len) const;
    bool Known(WifiWizHost& host, const unsigned char* ssid, unsigned len);

    AnyLinkWifiInfo m_info;
    WifiWizAdapter m_adapter;
    WifiWizStep m_step;
    WifiWizResult m_result;
    AnyLinkWifiNet m_nets[kNets];
    int m_count;
    AnyLinkWifiRequest m_req;       // nombre y opciones de la red elegida; nunca la clave
    unsigned char m_security;
    bool m_added;                   // la red no estaba guardada antes
    bool m_probing;
    int m_cursor, m_scroll;
    unsigned m_now, m_pollMs, m_stepMs, m_scanMs, m_scanGen, m_noticeMs, m_probeMs;
    ManagerText m_notice;
};
