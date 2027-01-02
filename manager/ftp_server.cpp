// SPDX-License-Identifier: GPL-3.0-or-later
#include "ftp_server.h"
#include "manager_update.h"
#include "renderer.h"
#include "XboxTcp.h"

#include <xtl.h>
#include <winsockx.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

namespace {

char   g_root[16]   = "\\";
const int   kFtpPort = 2121;

SOCKET g_listen     = INVALID_SOCKET;
SOCKET g_ctrl       = INVALID_SOCKET;
SOCKET g_dataListen = INVALID_SOCKET;
bool   g_inited     = false;
bool   g_loggedIn   = false;
char   g_cwd[260]   = "Usb0:\\";
char   g_line[512];
int    g_lineLen    = 0;
unsigned long g_peer = 0;       // quien abrio la sesion, en orden de red

// Sin esta marca la consola descarta en silencio a quien intenta conectar: el FTP
// escuchaba y nadie podia entrar. Antes de bind().
void AllowIncoming(SOCKET s) {
    BOOL insecure = TRUE;
    if (setsockopt(s, SOL_SOCKET, 0x5801, reinterpret_cast<const char*>(&insecure), sizeof(insecure)) != 0)
        ManagerLog("[FTP] no se pudo permitir la entrada: WSA %d", WSAGetLastError());
}

// Solo la red de casa: este FTP no comprueba la contrasena.
bool IsHomeAddress(unsigned long netOrder) {
    const unsigned long ip = ntohl(netOrder);
    return (ip >> 24) == 10u || (ip >> 20) == 0xAC1u || (ip >> 16) == 0xC0A8u || (ip >> 16) == 0xA9FEu;
}

void SendAll(SOCKET s, const char* data, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(s, data + sent, len - sent, 0);
        if (n <= 0) break;
        sent += n;
    }
}

void SendStr(SOCKET s, const char* text) {
    if (s != INVALID_SOCKET && text) SendAll(s, text, (int)strlen(text));
}

void SendLine(SOCKET s, int code, const char* text) {
    char buf[512];
    _snprintf(buf, sizeof(buf) - 1, "%d %s\r\n", code, text ? text : "");
    buf[sizeof(buf) - 1] = '\0';
    SendStr(s, buf);
}

void CloseCtrl() {
    if (g_ctrl != INVALID_SOCKET) {
        closesocket(g_ctrl);
        g_ctrl = INVALID_SOCKET;
    }
    if (g_dataListen != INVALID_SOCKET) {
        closesocket(g_dataListen);
        g_dataListen = INVALID_SOCKET;
    }
    g_loggedIn = false;
    g_lineLen = 0;
}

void EnsureDirSlash(char* p) {
    const int n = (int)strlen(p);
    if (n > 0 && p[n - 1] != '\\' && n < 250) {
        p[n] = '\\';
        p[n + 1] = '\0';
    }
}

// Accepts normal relative paths and also absolute-ish /Usb0/... and /Hdd1/...
bool JoinPath(const char* arg, char* out, int cap) {
    char tmp[512];
    tmp[0] = '\0';

    if (arg && arg[0]) {
        if ((arg[0] == 'U' || arg[0] == 'u') && arg[1] == 's' && arg[2] == 'b' && arg[3] >= '0' && arg[3] <= '3') {
            _snprintf(tmp, sizeof(tmp) - 1, "Usb%c:\\%s", arg[3], (arg[4] == '/' || arg[4] == '\\') ? arg + 5 : arg + 4);
        } else if ((arg[0] == 'H' || arg[0] == 'h') && arg[1] == 'd' && arg[2] == 'd' && arg[3] == '1') {
            _snprintf(tmp, sizeof(tmp) - 1, "Hdd1:\\%s", (arg[4] == '/' || arg[4] == '\\') ? arg + 5 : arg + 4);
        } else if (_strnicmp(arg, "IntMu:", 6) == 0) {
            _snprintf(tmp, sizeof(tmp) - 1, "IntMu:\\%s", (arg[6] == '/' || arg[6] == '\\') ? arg + 7 : arg + 6);
        } else if (arg[0] == '/' || arg[0] == '\\') {
            _snprintf(tmp, sizeof(tmp) - 1, "%s%s", g_root, arg + 1);
        } else {
            _snprintf(tmp, sizeof(tmp) - 1, "%s%s", g_cwd, arg);
        }
    } else {
        _snprintf(tmp, sizeof(tmp) - 1, "%s", g_cwd);
    }
    tmp[sizeof(tmp) - 1] = '\0';

    for (char* p = tmp; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    if (strstr(tmp, "..")) return false;

    _snprintf(out, cap - 1, "%s", tmp);
    out[cap - 1] = '\0';
    return true;
}

bool CreateDataListener(int& port) {
    if (g_dataListen != INVALID_SOCKET) {
        closesocket(g_dataListen);
        g_dataListen = INVALID_SOCKET;
    }
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;

    BOOL yes = TRUE;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    AllowIncoming(s);
    XboxTcpBigReceive(s);       // lo hereda la conexion de datos

    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = 0;

    if (bind(s, (sockaddr*)&a, sizeof(a)) != 0) { closesocket(s); return false; }
    if (listen(s, 1) != 0) { closesocket(s); return false; }

    int len = sizeof(a);
    getsockname(s, (sockaddr*)&a, &len);
    port = ntohs(a.sin_port);
    g_dataListen = s;
    return true;
}

SOCKET AcceptData() {
    if (g_dataListen == INVALID_SOCKET) return INVALID_SOCKET;

    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(g_dataListen, &rd);
    timeval tv;
    tv.tv_sec = 3;
    tv.tv_usec = 0;

    SOCKET s = INVALID_SOCKET;
    if (select(0, &rd, NULL, NULL, &tv) > 0) {
        sockaddr_in from;
        int fromLen = sizeof(from);
        s = accept(g_dataListen, (sockaddr*)&from, &fromLen);
        if (s != INVALID_SOCKET && from.sin_addr.s_addr != g_peer) {    // otro equipo
            closesocket(s);
            s = INVALID_SOCKET;
        }
    }
    closesocket(g_dataListen);
    g_dataListen = INVALID_SOCKET;

    if (s != INVALID_SOCKET) {
        int to = 5000;
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&to, sizeof(to));
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof(to));
    }
    return s;
}

unsigned long LocalIp() {
    sockaddr_in a;
    int len = sizeof(a);
    if (g_ctrl != INVALID_SOCKET && getsockname(g_ctrl, (sockaddr*)&a, &len) == 0) {
        return a.sin_addr.s_addr;
    }
    return htonl(INADDR_LOOPBACK);
}

void HandleList(bool namesOnly, const char* arg) {
    char path[512];
    if (!JoinPath(arg, path, sizeof(path))) {
        SendLine(g_ctrl, 550, "Invalid path.");
        return;
    }
    EnsureDirSlash(path);

    char search[520];
    _snprintf(search, sizeof(search) - 1, "%s*", path);
    search[sizeof(search) - 1] = '\0';

    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(search, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        SendLine(g_ctrl, 550, "No such directory.");
        return;
    }

    SOCKET d = AcceptData();
    if (d == INVALID_SOCKET) {
        FindClose(h);
        SendLine(g_ctrl, 425, "No data connection.");
        return;
    }
    SendLine(g_ctrl, 150, "Opening data connection.");

    int count = 0;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        const bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const unsigned long size = fd.nFileSizeLow;
        char line[512];
        if (namesOnly) {
            _snprintf(line, sizeof(line) - 1, "%s\r\n", fd.cFileName);
        } else {
            _snprintf(line, sizeof(line) - 1, "%s 1 ftp ftp %10lu Jan 01 00:00 %s\r\n",
                      isDir ? "drwxr-xr-x" : "-rw-r--r--", size, fd.cFileName);
        }
        line[sizeof(line) - 1] = '\0';
        SendStr(d, line);
        if (++count >= 500) break;
    } while (FindNextFileA(h, &fd));

    FindClose(h);
    closesocket(d);
    SendLine(g_ctrl, 226, "Transfer complete.");
}

void HandleRetr(const char* arg) {
    char path[512];
    if (!JoinPath(arg, path, sizeof(path))) {
        SendLine(g_ctrl, 550, "Invalid path.");
        return;
    }
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        SendLine(g_ctrl, 550, "File not found.");
        return;
    }

    SOCKET d = AcceptData();
    if (d == INVALID_SOCKET) {
        CloseHandle(f);
        SendLine(g_ctrl, 425, "No data connection.");
        return;
    }
    SendLine(g_ctrl, 150, "Opening data connection.");

    static char buf[32768];
    DWORD rd = 0;
    while (ReadFile(f, buf, sizeof(buf), &rd, NULL) && rd > 0) {
        SendAll(d, buf, (int)rd);
    }
    CloseHandle(f);
    closesocket(d);
    SendLine(g_ctrl, 226, "Transfer complete.");
}

void HandleStor(const char* arg) {
    char path[512];
    if (!JoinPath(arg, path, sizeof(path))) {
        SendLine(g_ctrl, 550, "Invalid path.");
        return;
    }
    SOCKET d = AcceptData();
    if (d == INVALID_SOCKET) {
        SendLine(g_ctrl, 425, "No data connection.");
        return;
    }
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        closesocket(d);
        SendLine(g_ctrl, 550, "Cannot create file.");
        return;
    }
    SendLine(g_ctrl, 150, "Opening data connection.");

    static char buf[32768];
    int n;
    while ((n = recv(d, buf, sizeof(buf), 0)) > 0) {
        DWORD wr = 0;
        WriteFile(f, buf, (DWORD)n, &wr, NULL);
    }
    CloseHandle(f);
    closesocket(d);
    SendLine(g_ctrl, 226, "Transfer complete.");
}

void HandleCommand(char* line) {
    char cmd[16];
    char arg[400];
    int i = 0;
    while (line[i] && line[i] != ' ' && i < 15) {
        cmd[i] = line[i];
        ++i;
    }
    cmd[i] = '\0';
    while (line[i] == ' ') ++i;
    int j = 0;
    while (line[i] && j < 399) arg[j++] = line[i++];
    arg[j] = '\0';

    for (int k = 0; cmd[k]; ++k) cmd[k] = (char)toupper((unsigned char)cmd[k]);

    if (!strcmp(cmd, "USER")) {
        SendLine(g_ctrl, 331, "Password required.");
    } else if (!strcmp(cmd, "PASS")) {
        g_loggedIn = true;
        SendLine(g_ctrl, 230, "Login successful.");
    } else if (!strcmp(cmd, "SYST")) {
        SendLine(g_ctrl, 215, "UNIX Type: L8");
    } else if (!strcmp(cmd, "FEAT")) {
        SendStr(g_ctrl, "211-Features:\r\n SIZE\r\n UTF8\r\n211 End\r\n");
    } else if (!strcmp(cmd, "OPTS")) {
        SendLine(g_ctrl, 200, "OK");
    } else if (!strcmp(cmd, "PWD") || !strcmp(cmd, "XPWD")) {
        SendLine(g_ctrl, 257, "\"/\"");
    } else if (!strcmp(cmd, "CWD") || !strcmp(cmd, "XCWD")) {
        char path[512];
        if (!JoinPath(arg, path, sizeof(path))) {
            SendLine(g_ctrl, 550, "Invalid path.");
            return;
        }
        EnsureDirSlash(path);
        const DWORD attr = GetFileAttributesA(path);
        if (attr != 0xFFFFFFFFu && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            _snprintf(g_cwd, sizeof(g_cwd) - 1, "%s", path);
            g_cwd[sizeof(g_cwd) - 1] = '\0';
            SendLine(g_ctrl, 250, "Directory changed.");
        } else {
            SendLine(g_ctrl, 550, "No such directory.");
        }
    } else if (!strcmp(cmd, "CDUP")) {
        _snprintf(g_cwd, sizeof(g_cwd) - 1, "%s", g_root);
        g_cwd[sizeof(g_cwd) - 1] = '\0';
        SendLine(g_ctrl, 250, "Directory changed.");
    } else if (!strcmp(cmd, "TYPE")) {
        SendLine(g_ctrl, 200, "Type set.");
    } else if (!strcmp(cmd, "PASV")) {
        int port = 0;
        if (CreateDataListener(port)) {
            const unsigned long ip = LocalIp();
            const unsigned char* b = (const unsigned char*)&ip;
            char r[128];
            _snprintf(r, sizeof(r) - 1,
                      "227 Entering Passive Mode (%u,%u,%u,%u,%u,%u)\r\n",
                      (unsigned)b[0], (unsigned)b[1], (unsigned)b[2], (unsigned)b[3],
                      (unsigned)(port >> 8), (unsigned)(port & 0xFF));
            r[sizeof(r) - 1] = '\0';
            SendStr(g_ctrl, r);
        } else {
            SendLine(g_ctrl, 425, "Cannot open passive port.");
        }
    } else if (!strcmp(cmd, "EPSV")) {
        int port = 0;
        if (CreateDataListener(port)) {
            char r[128];
            _snprintf(r, sizeof(r) - 1, "229 Entering Extended Passive Mode (|||%d|)\r\n", port);
            r[sizeof(r) - 1] = '\0';
            SendStr(g_ctrl, r);
        } else {
            SendLine(g_ctrl, 425, "Cannot open passive port.");
        }
    } else if (!strcmp(cmd, "LIST")) {
        HandleList(false, arg);
    } else if (!strcmp(cmd, "NLST")) {
        HandleList(true, arg);
    } else if (!strcmp(cmd, "RETR")) {
        HandleRetr(arg);
    } else if (!strcmp(cmd, "STOR")) {
        HandleStor(arg);
    } else if (!strcmp(cmd, "SIZE")) {
        char path[512];
        if (!JoinPath(arg, path, sizeof(path))) {
            SendLine(g_ctrl, 550, "Invalid path.");
            return;
        }
        HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE) {
            SendLine(g_ctrl, 550, "File not found.");
        } else {
            const DWORD sz = GetFileSize(f, NULL);
            CloseHandle(f);
            char r[64];
            _snprintf(r, sizeof(r) - 1, "213 %lu\r\n", (unsigned long)sz);
            r[sizeof(r) - 1] = '\0';
            SendStr(g_ctrl, r);
        }
    } else if (!strcmp(cmd, "DELE")) {
        char path[512];
        if (!JoinPath(arg, path, sizeof(path))) {
            SendLine(g_ctrl, 550, "Invalid path.");
            return;
        }
        if (DeleteFileA(path)) SendLine(g_ctrl, 250, "Deleted.");
        else SendLine(g_ctrl, 550, "Delete failed.");
    } else if (!strcmp(cmd, "NOOP")) {
        SendLine(g_ctrl, 200, "OK");
    } else if (!strcmp(cmd, "QUIT")) {
        SendLine(g_ctrl, 221, "Bye.");
        CloseCtrl();
    } else {
        SendLine(g_ctrl, 502, "Command not implemented.");
    }
}

} // namespace

void Ftp_Init() {
    if (g_inited) return;

    // Raiz FTP en la misma unidad donde corre el Manager (auto-detectada);
    // si no se conoce, elegir la primera unidad con Apps\AnyLink 360.
    _snprintf(g_root, sizeof(g_root) - 1, "%s", "\\");
    g_root[sizeof(g_root) - 1] = '\0';
    char managerPath[260];
    if (AnyLinkUpdate_GetManagerPath(managerPath, sizeof(managerPath)) && managerPath[0]) {
        char drive[16];
        const char* colon = strchr(managerPath, ':');
        if (colon) {
            size_t n = static_cast<size_t>(colon - managerPath) + 1u;
            if (n >= 3u && n < sizeof(drive)) {
                memcpy(drive, managerPath, n);
                drive[n] = '\0';
                _snprintf(g_root, sizeof(g_root) - 1, "%s\\", drive);
                g_root[sizeof(g_root) - 1] = '\0';
            }
        }
    }
    if (strcmp(g_root, "\\") == 0) {
        static const char* const kProbe[] = {
            "Hdd1:\\Apps\\AnyLink 360", "Usb0:\\Apps\\AnyLink 360",
            "Usb1:\\Apps\\AnyLink 360", "Usb2:\\Apps\\AnyLink 360",
            "Usb3:\\Apps\\AnyLink 360", "IntMu:\\Apps\\AnyLink 360"
        };
        for (size_t i = 0; i < sizeof(kProbe) / sizeof(kProbe[0]); ++i) {
            if (GetFileAttributesA(kProbe[i]) != 0xFFFFFFFFu) {
                char drive[16];
                const char* colon = strchr(kProbe[i], ':');
                if (colon) {
                    size_t n = static_cast<size_t>(colon - kProbe[i]) + 1u;
                    if (n < sizeof(drive)) {
                        memcpy(drive, kProbe[i], n);
                        drive[n] = '\0';
                        _snprintf(g_root, sizeof(g_root) - 1, "%s\\", drive);
                        g_root[sizeof(g_root) - 1] = '\0';
                        break;
                    }
                }
            }
        }
    }
    if (strcmp(g_root, "\\") == 0) {
        _snprintf(g_root, sizeof(g_root) - 1, "%s", "Usb0:\\");
        g_root[sizeof(g_root) - 1] = '\0';
    }

    XNetStartupParams xnsp;
    memset(&xnsp, 0, sizeof(xnsp));
    xnsp.cfgSizeOfStruct = sizeof(xnsp);
    xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    XNetStartup(&xnsp);

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    g_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_listen == INVALID_SOCKET) return;

    BOOL yes = TRUE;
    setsockopt(g_listen, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    AllowIncoming(g_listen);

    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((unsigned short)kFtpPort);

    if (bind(g_listen, (sockaddr*)&a, sizeof(a)) != 0) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
        return;
    }
    if (listen(g_listen, 4) != 0) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
        return;
    }

    u_long nb = 1;
    ioctlsocket(g_listen, FIONBIO, &nb);

    g_inited = true;
    ManagerLog("[FTP] escuchando en el puerto %d", kFtpPort);
}

void Ftp_Poll() {
    if (!g_inited) return;

    if (g_ctrl == INVALID_SOCKET) {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(g_listen, &rd);
        timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 0;
        if (select(0, &rd, NULL, NULL, &tv) > 0) {
            sockaddr_in from;
            int fromLen = sizeof(from);
            g_ctrl = accept(g_listen, (sockaddr*)&from, &fromLen);
            if (g_ctrl != INVALID_SOCKET && !IsHomeAddress(from.sin_addr.s_addr)) {
                closesocket(g_ctrl);
                g_ctrl = INVALID_SOCKET;
            }
            if (g_ctrl != INVALID_SOCKET) {
                g_peer = from.sin_addr.s_addr;
                u_long nb = 1;
                ioctlsocket(g_ctrl, FIONBIO, &nb);
                g_lineLen = 0;
                g_loggedIn = false;
                _snprintf(g_cwd, sizeof(g_cwd) - 1, "%s", g_root);
                g_cwd[sizeof(g_cwd) - 1] = '\0';
                SendLine(g_ctrl, 220, "AnyLink Manager FTP ready.");
            }
        }
        return;
    }

    char buf[512];
    const int n = recv(g_ctrl, buf, sizeof(buf), 0);
    if (n == 0) {
        CloseCtrl();
        return;
    }
    if (n == SOCKET_ERROR) {
        if (WSAGetLastError() != WSAEWOULDBLOCK) CloseCtrl();
        return;
    }

    for (int i = 0; i < n; ++i) {
        const char c = buf[i];
        if (c == '\n') {
            g_line[g_lineLen] = '\0';
            if (g_lineLen > 0 && g_line[g_lineLen - 1] == '\r') {
                g_line[g_lineLen - 1] = '\0';
            }
            if (g_lineLen > 0) HandleCommand(g_line);
            g_lineLen = 0;
            if (g_ctrl == INVALID_SOCKET) return;
        } else if (g_lineLen < (int)sizeof(g_line) - 1) {
            g_line[g_lineLen++] = c;
        }
    }
}

void Ftp_Shutdown() {
    CloseCtrl();
    if (g_listen != INVALID_SOCKET) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
    }
    g_inited = false;
}
