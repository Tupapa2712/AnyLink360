// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lo que ensena el Manager (AnyLink360_WifiGet, ANYLINK_WIFI_GET_STATE). Los
// numeros son parte del IPC: anadir al final.
enum WifiUiState {
    WIFI_UI_NONE = 0,           // sin adaptador
    WIFI_UI_STARTING,
    WIFI_UI_FW_MISSING,
    WIFI_UI_FW_CORRUPT,
    WIFI_UI_ADAPTER_ERROR,
    WIFI_UI_SEARCHING,
    WIFI_UI_NO_NETWORK_SET,     // falta wifi.ini o no tiene redes
    WIFI_UI_CONNECTING,
    WIFI_UI_WRONG_KEY,
    WIFI_UI_NOT_FOUND,
    WIFI_UI_SECURITY,           // seguridad no admitida, o clave que sobra o falta
    WIFI_UI_RETRYING,
    WIFI_UI_CONNECTED,
    WIFI_UI_FW_REPAIR,          // falta o esta danado un archivo que trae el paquete de AnyLink
    WIFI_UI_OFF,                // apagado desde el Manager, hasta reiniciar o encenderlo
    WIFI_UI_PICK_NETWORK,       // hay redes guardadas, pero ninguna con conexion automatica
    WIFI_UI_NO_DRIVER,          // ningun driver sirvio en este arranque
    WIFI_UI_LOW_MEMORY,         // no hay memoria para abrirlo; se reintenta solo
    WIFI_UI_COUNT
};
