// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "acl_credits.h"

// Copia del estado de un enlace para otros hilos (BT_LINK_* de anylink_ipc.h).
struct BtLinkShown {
    u8 addr[6];
    u8 view;
};

// Desconectar y conectar con acuse. Logica pura: quien la usa manda los comandos y
// cierra su lado. Una sola fila por enlace; cerrar uno nunca toca a los demas.
//
// Cierre: HCI_Disconnect (o cancelar el intento) -> esperar el aviso del adaptador ->
// repetir una vez si tarda -> al agotar el plazo, cerrar solo el lado de la consola.
// Retencion: lo que el usuario desconecta no se reconecta solo. Se levanta con Conectar
// o cuando el dispositivo vuelve por su cuenta pasado el margen (el boton del mando).
struct BtLinkCtl {
    enum { kMaxCloses = 8, kMaxDevs = 16 };
    enum {
        kRetryMs = 1800,        // sin aviso: se repite el comando
        kFailRetryMs = 250,     // el comando no salio (canal de control ocupado)
        kCloseLimitMs = 5000,
        kCancelLimitMs = 2500,
        kPadHoldMs = 3000,      // muchos mandos vuelven a llamar nada mas cortarlos
        kAudioQuietMs = 10000,  // unos auriculares insisten mientras sigan encendidos
        kAudioHoldMs = 60000,
        kBleQuietMs = 4000,     // de escaneo sin oirlo: se apago y volvio con su boton
        kAttemptGraceMs = 700
    };
    enum What { kNone = 0, kSendDisconnect, kSendCancel, kSendLeCancel, kCloseLocal };
    enum Result { kIdle = 0, kConnecting, kFailed };

    struct Action {
        What what;
        u16  handle;
        u8   addr[6];
        int  row;
    };
    struct Close {
        bool used;
        bool le;
        u16  handle;      // 0: intento de conexion que se cancela
        u8   addr[6];
        u32  ms;
        u32  nextSendMs;
    };
    struct Dev {
        bool used;
        bool held;
        bool audio;
        bool le;
        u8   result;
        u8   addr[6];
        u32  closedMs;
        u32  quietMs;
        u32  attemptMs;
        u32  seq;
    };

    Close close[kMaxCloses];
    Dev   dev[kMaxDevs];
    u32   seq;

    static bool Same(const u8* a, const u8* b) { return memcmp(a, b, 6) == 0; }

    void ResetAll() { memset(this, 0, sizeof(*this)); }
    // Adaptador reiniciado o retirado: no queda nada que esperar. La retencion sigue.
    void ClearLinks() { memset(close, 0, sizeof(close)); }

    int FindDev(const u8 addr[6]) const;
    Dev& Touch(const u8 addr[6]);

    // --- Cierres -------------------------------------------------------------------
    int FindHandle(u16 handle) const;
    int FindCancel(const u8 addr[6], bool le) const;
    bool IsClosing(const u8 addr[6]) const;
    bool Any() const { for (int i = 0; i < kMaxCloses; ++i) if (close[i].used) return true; return false; }
    // Mientras se cancela un intento el adaptador rechaza otro igual.
    bool CanConnect(const u8 addr[6]) const;
    // handle 0 = cancelar un intento. false: no cabe (mas cierres que enlaces posibles).
    bool Begin(u16 handle, const u8 addr[6], bool le);
    void Sent(int row, bool ok);
    void Finish(int row);
    // El dispositivo entra por su cuenta mientras se cancelaba la llamada de la consola.
    void DropCancel(const u8 addr[6]) { Finish(FindCancel(addr, false)); }

    // El intento cancelado llego a abrirse (se cruzaron los avisos): ahora hay que cortarlo.
    void CancelBecameLink(int row, u16 handle);
    // Siguiente cosa que hacer, o kNone. Se llama en bucle; cada accion avanza su fila.
    Action Next();

    // --- Retencion y estado por dispositivo ------------------------------------------
    void Hold(const u8 addr[6], bool audio, bool le);
    bool IsHeld(const u8 addr[6]) const;
    // Llama el dispositivo. true: que pase (y deja de estar retenido).
    bool AllowIncoming(const u8 addr[6]);
    // Se oyo su anuncio BLE. true: habia callado y vuelve; se puede conectar solo.
    bool AllowAdvert(const u8 addr[6]);
    void NoteAttempt(const u8 addr[6]);
    u8 ResultOf(const u8 addr[6]) const;
    // El dueno mira cada intento: enlazado, en marcha o perdido.
    void SeeAttempt(int i, bool connected, bool inProgress);

    void Tick(u32 ms, bool bleListening);
};
