// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup_task.h"
#include "manager_installer.h"
#include "manager_set.h"
#include "../src/anylink_ipc.h"
#include "../src/build_id.h"

#include <xtl.h>
#include <new>

void ManagerLog(const char* fmt, ...);
extern "C" void XeCryptRandom(BYTE* pb, DWORD cb);

namespace {

const char* const kDrives[] = { "Hdd1:", "Usb0:", "Usb1:", "Usb2:", "Usb3:" };

HANDLE g_thread = NULL;
volatile LONG g_busy = 0, g_cancel = 0, g_forget = 0, g_pct = 0;
BackupRequest g_req;            // desde aqui, solo el hilo mientras g_busy
BackupReply g_reply;
BackupFile g_file;
bool g_locked = false;          // el turno de ManagerSet es nuestro
std::string g_phrase;           // la que abrio g_file, para la copia previa

bool IsDir(const char* p) {
    const DWORD a = GetFileAttributesA(p);
    return a != 0xFFFFFFFFu && (a & FILE_ATTRIBUTE_DIRECTORY) != 0u;
}

class ConsoleFs : public BackupFs {
public:
    virtual bool Exists(const char* p) {
        const DWORD a = GetFileAttributesA(p);
        return a != 0xFFFFFFFFu && (a & FILE_ATTRIBUTE_DIRECTORY) == 0u;
    }
    virtual bool Remove(const char* p) { return DeleteFileA(p) != 0; }
    virtual bool MakeDir(const char* p) { return IsDir(p) || CreateDirectoryA(p, NULL) != 0 || IsDir(p); }
    virtual bool FreeKb(const char* root, unsigned long& kb) {
        ULARGE_INTEGER avail, total, free;
        if (!GetDiskFreeSpaceExA((std::string(root) + "\\").c_str(), &avail, &total, &free)) return false;
        const ULONGLONG k = avail.QuadPart / 1024u;
        kb = k > 0xFFFFFFFFull ? 0xFFFFFFFFul : static_cast<unsigned long>(k);
        return true;
    }
    virtual void List(const char* dir, const char* ext, std::vector<std::string>& leaves) {
        WIN32_FIND_DATAA fd;
        const HANDLE h = FindFirstFileA((std::string(dir) + "\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        const size_t n = strlen(ext);
        do {
            const size_t len = strlen(fd.cFileName);
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0u && len > n && _stricmp(fd.cFileName + len - n, ext) == 0 &&
                leaves.size() < 600u) leaves.push_back(fd.cFileName);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
};

bool Random(void* out, size_t len) {
    XeCryptRandom(static_cast<BYTE*>(out), static_cast<DWORD>(len));    // no devuelve error: lo mira Backup_FreshRandom
    return true;
}

bool OnStep(unsigned pct, void*) {
    InterlockedExchange(&g_pct, static_cast<LONG>(pct));
    return InterlockedCompareExchange(&g_cancel, 0, 0) == 0;
}

unsigned NowMs() { return GetTickCount(); }

void Scan(BackupEnv& env) {
    AnyLinkInstaller_MountDrives();
    for (int i = 0; i < static_cast<int>(sizeof(kDrives) / sizeof(kDrives[0])); ++i) {
        if (!IsDir((std::string(kDrives[i]) + "\\").c_str())) continue;
        g_reply.drives.push_back(kDrives[i]);
        Backup_List(*env.fs, kDrives[i], g_reply.list);
    }
    if (env.root == "IntMu:") Backup_List(*env.fs, env.root, g_reply.list);
    g_reply.pending = Backup_Pending(*env.fs, env.root);
    // Restos de una que no llego a prepararse: pueden llevar claves.
    if (!g_reply.pending) Backup_DropPending(*env.fs, env.root);
}

BackupJobResult Execute(BackupEnv& env) {
    switch (g_req.op) {
        case BKOP_SCAN:
            Scan(env);
            return BJ_OK;
        case BKOP_CREATE:
            return Backup_Create(env, g_req.where, g_req.phrase.empty() ? NULL : &g_req.phrase, false, g_reply.leaf, g_reply.omitted);
        case BKOP_OPEN: {
            Backup_WipeText(g_phrase);
            const BackupJobResult r = Backup_Load(env, g_req.where, g_file);
            Backup_Describe(g_file, g_reply.view);
            return r;
        }
        case BKOP_UNLOCK: {
            const BackupJobResult r = Backup_UnlockWith(env, g_file, g_req.phrase);
            if (r == BJ_OK) {
                Backup_WipeText(g_phrase);
                g_phrase.reserve(g_req.phrase.size());
                g_phrase = g_req.phrase;
            }
            Backup_Describe(g_file, g_reply.view);
            return r;
        }
        case BKOP_CHECK:
            return Backup_Check(env, g_file, g_req.items, g_reply.outcome);
        case BKOP_PREPARE:
            return Backup_Prepare(env, g_file, g_req.items, g_phrase.empty() ? NULL : &g_phrase, g_reply.outcome);
        default:
            Backup_DropPending(*env.fs, env.root);
            return Backup_Pending(*env.fs, env.root) ? BJ_WRITE : BJ_OK;
    }
}

void Release() {
    if (g_locked) ManagerSet_Unlock();
    g_locked = false;
}

void Run() {
    ConsoleFs fs;
    BackupEnv env;
    SYSTEMTIME t;
    char date[24];
    GetLocalTime(&t);
    _snprintf(date, sizeof(date) - 1u, "%04u%02u%02u_%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    date[sizeof(date) - 1u] = '\0';
    env.fs = &fs;
    env.random = Random;
    env.nowMs = NowMs;
    env.step = OnStep;
    env.user = NULL;
    env.appsDir = g_req.appsDir;
    env.root = env.appsDir.substr(0u, env.appsDir.find(':') + 1u);
    env.adapterMac = g_req.adapterMac;
    env.version = ANYLINK_RELEASE_VERSION_STR;
    env.build = ANYLINK_BUILD_ID;
    env.date = date;
    // El actualizador y el asistente cambian esos mismos archivos.
    const bool writes = g_req.op != BKOP_SCAN && g_req.op != BKOP_OPEN && g_req.op != BKOP_UNLOCK;
    g_locked = writes && ManagerSet_TryLock();
    if (writes && !g_locked) {
        g_reply.result = BJ_BUSY;
        return;
    }
    try {
        g_reply.result = g_req.op == BKOP_PREPARE && ManagerSet_HasPending("") ? BJ_BUSY : Execute(env);
    } catch (const std::bad_alloc&) {
        g_reply.result = BJ_TOO_BIG;
    }
    Release();
}

void Forget() {
    g_file.Reset();
    Backup_WipeText(g_phrase);
}

DWORD WINAPI Worker(LPVOID) {
    const int op = g_req.op;
    __try {
        Run();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_reply.result = BJ_READ;
        Release();
    }
    Backup_WipeText(g_req.phrase);
    ManagerLog("[RESPALDO] op=%d resultado=%d avisos=%u", op, static_cast<int>(g_reply.result), g_reply.outcome.warn);
    InterlockedExchange(&g_busy, 0);
    // Despues de g_busy, para no cruzarse con BackupTask_Close; Start espera a que salga el hilo.
    if (InterlockedExchange(&g_forget, 0) != 0) Forget();
    return 0u;
}

} // namespace

bool BackupTask_Start(const BackupRequest& rq) {
    if (InterlockedCompareExchange(&g_busy, 0, 0) != 0) return false;
    if (g_thread) {
        WaitForSingleObject(g_thread, INFINITE);        // ya acabo: solo falta que salga
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    g_req.op = rq.op;
    g_req.where = rq.where;
    Backup_WipeText(g_req.phrase);
    g_req.phrase.reserve(rq.phrase.size());
    g_req.phrase = rq.phrase;
    g_req.items = rq.items;
    g_req.appsDir = rq.appsDir;
    g_req.adapterMac = rq.adapterMac;
    g_reply = BackupReply();
    g_reply.op = rq.op;
    InterlockedExchange(&g_cancel, 0);
    InterlockedExchange(&g_forget, 0);
    InterlockedExchange(&g_pct, 0);
    InterlockedExchange(&g_busy, 1);
    g_thread = CreateThread(NULL, 128 * 1024, Worker, NULL, CREATE_SUSPENDED, NULL);
    if (!g_thread) {
        Backup_WipeText(g_req.phrase);
        g_reply.result = BJ_TOO_BIG;
        InterlockedExchange(&g_busy, 0);
        return true;
    }
    XSetThreadProcessor(g_thread, 2);                   // el dibujo va en el 0
    SetThreadPriority(g_thread, THREAD_PRIORITY_BELOW_NORMAL);
    ResumeThread(g_thread);
    return true;
}

void BackupTask_Cancel() { InterlockedExchange(&g_cancel, 1); }

bool BackupTask_Busy(unsigned& pct) {
    pct = static_cast<unsigned>(InterlockedCompareExchange(&g_pct, 0, 0));
    return InterlockedCompareExchange(&g_busy, 0, 0) != 0;
}

const BackupReply& BackupTask_Reply() { return g_reply; }

void BackupTask_Close() {
    BackupTask_Cancel();
    InterlockedExchange(&g_forget, 1);
    // Si el hilo sigue, lo olvida el al salir.
    if (InterlockedCompareExchange(&g_busy, 0, 0) == 0 && InterlockedExchange(&g_forget, 0) != 0) Forget();
}

void BackupTask_Shutdown() {
    BackupTask_Close();
    if (!g_thread) return;
    WaitForSingleObject(g_thread, 15000u);
    CloseHandle(g_thread);
    g_thread = NULL;
    if (InterlockedCompareExchange(&g_busy, 0, 0) == 0) Forget();
}
