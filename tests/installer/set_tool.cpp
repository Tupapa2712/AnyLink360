// SPDX-License-Identifier: GPL-3.0-or-later
// El nucleo de la consola sobre una carpeta de la PC: comprueba que entiende lo que escribe
// installer\src\SetInstaller.cs. set_tool <raiz> guard|recover|goback|record [build]
#include <windows.h>
#include <io.h>
#include "common/set_record.h"

class DiskFsC : public SetFs {
public:
    virtual bool MakeDir(const char* p) { return CreateDirectoryA(p, NULL) || GetLastError() == ERROR_ALREADY_EXISTS; }
    virtual bool RemoveDir(const char* p) { return RemoveDirectoryA(p) != 0; }
    virtual bool Sha256(const char*, char hex[65]) { hex[0] = '\0'; return false; }
    virtual bool FreeKb(const char*, unsigned long&) { return false; }
};

int main(int argc, char** argv) {
    if (argc < 3) return 99;
    DiskFsC fs;
    const char* op = argv[2];
    const char* build = argc > 3 ? argv[3] : "";
    if (strcmp(op, "guard") == 0) {
        RollbackResult r = RB_OK;
        static char mem[kSetKeepMem];
        int inis = 0;
        return Set_GuardBoot(fs, argv[1], build, true, mem, r, inis) ? 10 + r : 0;
    }
    if (strcmp(op, "recover") == 0) return Set_Recover(fs, argv[1]);
    if (strcmp(op, "goback") == 0) {
        int inis = 0;
        const RollbackResult r = Set_GoBack(fs, argv[1], build, inis);
        return r == RB_OK ? inis * 16 : r;          // 0 = bien, sin cambios del usuario
    }
    if (strcmp(op, "record") == 0) {
        static SetRecord r;
        if (!SetRecord_Read(argv[1], r)) return 1;
        size_t len = 0u;
        char* t = SetRecord_Text(r, len);
        _setmode(1, 0x8000);
        fwrite(t, 1u, len, stdout);
        return 0;
    }
    return 98;
}
