// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup_job.h"
#include "../src/ble_link_policy.h"
#include "../src/common/set_settings.h"
#include "../src/config_merge.h"
#include <algorithm>
#include <stdio.h>
#include <string.h>

namespace {

const size_t kRead = 16384u;

class DiskReader : public BackupReader {
public:
    BackupFs& fs;
    const std::string dir;
    DiskReader(BackupFs& f, const std::string& d) : fs(f), dir(d) {}
    std::string Path(const char* name) const {
        std::string p = dir + "\\" + name;
        std::replace(p.begin(), p.end(), '/', '\\');
        return p;
    }
    virtual BackupGot Read(const char* name, size_t max, std::string& out) {
        const std::string path = Path(name);
        // Un guardado cortado deja solo el .new, ya completo; config.ini lleva marca de final.
        if (strcmp(name, "config.ini") == 0) {
            if (fs.ReadAll((path + ".new").c_str(), max, out) == BKR_OK && ConfigMerge_IsComplete(out.c_str())) return BKR_OK;
            Backup_WipeText(out);
        }
        BackupGot r = fs.ReadAll(path.c_str(), max, out);
        char old[300];
        if (r == BKR_MISSING && FileTxn_Sidecar(path.c_str(), ".old", old, sizeof(old))) r = fs.ReadAll(old, max, out);
        return r;
    }
    virtual void List(const char* sub, const char* ext, std::vector<std::string>& leaves) {
        fs.List(Path(sub).c_str(), ext, leaves);
    }
private:
    void operator=(const DiskReader&);
};

bool Step(const BackupEnv& e, unsigned pct) { return !e.step || e.step(pct, e.user); }

bool Derive(const BackupEnv& e, const std::string& phrase, const unsigned char* salt, unsigned int iterations,
            unsigned from, unsigned to, unsigned char* key) {
    BackupKdf kdf;
    kdf.Start(phrase.data(), phrase.size(), salt, kBackupSalt, iterations);
    for (;;) {
        const bool end = kdf.Run(1000u);
        const unsigned pct = from + static_cast<unsigned>(static_cast<double>(to - from) * kdf.Done() / iterations);
        if (!Step(e, pct)) return false;
        if (end) break;
    }
    kdf.Key(key);
    return true;
}

BackupJobResult FromError(BackupError e) {
    switch (e) {
        case BKE_OK:         return BJ_OK;
        case BKE_NOT_BACKUP: return BJ_NOT_BACKUP;
        case BKE_NEWER:      return BJ_NEWER;
        case BKE_PHRASE:     return BJ_PHRASE;
        case BKE_TOO_BIG:    return BJ_TOO_BIG;
        case BKE_RANDOM:     return BJ_RANDOM;
        default:             return BJ_DAMAGED;
    }
}

bool MakeDirs(BackupFs& fs, const std::string& root, const char* path) {
    for (const char* p = strchr(path + 1, '\\'); p; p = strchr(p + 1, '\\')) {
        if (!fs.MakeDir((root + std::string(path, static_cast<size_t>(p - path))).c_str())) return false;
    }
    return fs.MakeDir((root + path).c_str());
}

bool Room(BackupFs& fs, const std::string& root, unsigned long needKb) {
    unsigned long kb = 0ul;
    return !fs.FreeKb(root.c_str(), kb) || kb >= needKb;
}

// Deja path entero o no lo deja.
bool WriteWhole(BackupFs& fs, const std::string& path, const std::string& data) {
    char fresh[300];
    if (!FileTxn_Sidecar(path.c_str(), ".new", fresh, sizeof(fresh))) return false;
    std::string back;
    fs.Remove(fresh);
    const bool ok = fs.Write(fresh, data.data(), data.size()) && fs.ReadAll(fresh, data.size(), back) == BKR_OK && back == data &&
                    fs.Rename(fresh, path.c_str());
    if (!ok) fs.Remove(fresh);
    return ok;
}

bool Staged(const char* leaf) {
    return strcmp(leaf, "index.txt") == 0 || strcmp(leaf, "index.txt.new") == 0 ||
           strcmp(leaf, "done.txt") == 0 || strcmp(leaf, "undone.txt") == 0 || (strlen(leaf) == 3u && strspn(leaf, "0123456789") == 3u);
}

// Lo que va tras el prefijo: la fecha. Un archivo con otro nombre va al final.
std::string DateOf(const BackupEntry& e) {
    const size_t n = e.automatic ? sizeof(BACKUP_AUTO) - 1u : 11u;
    return e.leaf.compare(0u, 11u, "AnyLink360_") == 0 ? e.leaf.substr(n) : std::string();
}

bool Newer(const BackupEntry& a, const BackupEntry& b) {
    const std::string x = DateOf(a), y = DateOf(b);
    if (x != y) return x > y;
    return a.root != b.root ? a.root < b.root : a.leaf < b.leaf;
}

} // namespace

BackupGot BackupFs::ReadAll(const char* path, size_t max, std::string& out) {
    out.clear();
    FILE* f = fopen(path, "rb");
    if (!f) return Exists(path) ? BKR_ERROR : BKR_MISSING;
    BackupGot r = BKR_ERROR;
    if (fseek(f, 0L, SEEK_END) == 0) {
        const long size = ftell(f);
        if (size > 0 && static_cast<unsigned long>(size) > max) {
            r = BKR_BIG;
        } else if (size >= 0 && fseek(f, 0L, SEEK_SET) == 0) {
            // De una vez: crecer dejaria trozos de un archivo con claves por la memoria.
            out.resize(static_cast<size_t>(size));
            size_t at = 0u;
            while (at < out.size()) {
                const size_t want = out.size() - at < kRead ? out.size() - at : kRead;
                const size_t n = fread(&out[at], 1u, want, f);
                if (n == 0u) break;
                at += n;
            }
            r = at == out.size() && !ferror(f) ? BKR_OK : BKR_ERROR;
        }
    }
    fclose(f);
    if (r != BKR_OK) Backup_WipeText(out);
    return r;
}

unsigned int Backup_Calibrate(const BackupEnv& env) {
    static const unsigned char kSalt[kBackupSalt] = { 0u };
    BackupKdf kdf;
    kdf.Start("calibrar", 8u, kSalt, sizeof(kSalt), 0xFFFFFFFFu);
    const unsigned t0 = env.nowMs();
    unsigned used = 0u;
    while (used < 100u && kdf.Done() < 1000000u) {
        kdf.Run(1000u);
        used = env.nowMs() - t0;
    }
    if (used == 0u) return kBackupIterMax;
    const double perSecond = static_cast<double>(kdf.Done()) * 1000.0 / used;
    if (perSecond <= kBackupIterMin) return kBackupIterMin;
    return perSecond >= kBackupIterMax ? kBackupIterMax : static_cast<unsigned int>(perSecond) / 1000u * 1000u;
}

BackupJobResult Backup_Create(BackupEnv& env, const std::string& destRoot, const std::string* phrase, bool automatic,
                              std::string& leaf, unsigned& omitted) {
    BackupInfo info;
    BackupParts clear, secret;
    unsigned char key[kBackupKey], salt[kBackupSalt], nonce[kBackupNonce];
    std::string out;
    unsigned int iterations = 0u;
    leaf.clear();
    omitted = 0u;
    if (!Step(env, 0u)) return BJ_CANCEL;
    if (!MakeDirs(*env.fs, destRoot, BACKUP_DIR)) return BJ_NO_DRIVE;
    if (phrase) {
        if (phrase->size() < kBackupPhraseMin) return BJ_PHRASE;
        if (!Backup_FreshRandom(env.random, salt, nonce)) return BJ_RANDOM;
        iterations = Backup_Calibrate(env);
        if (!Derive(env, *phrase, salt, iterations, 5u, 70u, key)) return BJ_CANCEL;
    }
    DiskReader now(*env.fs, env.appsDir);
    BackupJobResult r = Backup_Collect(now, env.adapterMac.c_str(), phrase != NULL, info, clear, secret) ? BJ_OK : BJ_READ;
    if (r == BJ_OK) {
        info.version = env.version;
        info.build = env.build;
        info.date = env.date;
        info.automatic = automatic;
        omitted = info.omitted;
        r = FromError(Backup_Encode(info, clear, secret, phrase ? key : NULL, salt, nonce, iterations, out));
    }
    Backup_WipeParts(secret);
    Backup_Wipe(key, sizeof(key));
    if (r != BJ_OK) return r;
    if (!Step(env, 80u)) return BJ_CANCEL;
    if (!Room(*env.fs, destRoot, static_cast<unsigned long>(out.size() / 1024u + 64u))) return BJ_SPACE;
    for (int i = 1; i < 10; ++i) {
        char tail[8];
        sprintf(tail, i == 1 ? "" : "_%d", i);
        const std::string name = std::string(automatic ? BACKUP_AUTO : "AnyLink360_") + env.date + tail + BACKUP_EXT;
        const std::string path = destRoot + BACKUP_DIR "\\" + name;
        if (env.fs->Exists(path.c_str())) continue;
        if (!WriteWhole(*env.fs, path, out)) return BJ_WRITE;
        leaf = name;
        Step(env, 95u);
        return BJ_OK;
    }
    return BJ_WRITE;
}

void Backup_List(BackupFs& fs, const std::string& root, std::vector<BackupEntry>& out) {
    std::vector<std::string> leaves;
    fs.List((root + BACKUP_DIR).c_str(), BACKUP_EXT, leaves);
    for (size_t i = 0; i < leaves.size(); ++i) {
        if (!Backup_NameOk(leaves[i])) continue;
        BackupEntry e;
        e.root = root;
        e.leaf = leaves[i];
        e.automatic = leaves[i].compare(0u, sizeof(BACKUP_AUTO) - 1u, BACKUP_AUTO) == 0;
        out.push_back(e);
    }
    std::sort(out.begin(), out.end(), Newer);
}

BackupJobResult Backup_Load(BackupEnv& env, const std::string& path, BackupFile& f) {
    std::string raw;
    f.Reset();
    const BackupGot r = env.fs->ReadAll(path.c_str(), kBackupMaxFile, raw);
    if (r == BKR_BIG) return BJ_TOO_BIG;
    if (r != BKR_OK) return BJ_NO_DRIVE;
    return FromError(Backup_Decode(raw, f));
}

BackupJobResult Backup_UnlockWith(BackupEnv& env, BackupFile& f, const std::string& phrase) {
    unsigned char key[kBackupKey];
    if (f.unlocked) return BJ_OK;
    if (f.sealed.empty()) return BJ_DAMAGED;
    if (!Derive(env, phrase, f.salt, f.iterations, 0u, 95u, key)) return BJ_CANCEL;
    const BackupJobResult r = FromError(Backup_Unlock(f, key));
    Backup_Wipe(key, sizeof(key));
    return r;
}

BackupJobResult Backup_Check(BackupEnv& env, const BackupFile& f, unsigned items, BackupOutcome& out) {
    DiskReader now(*env.fs, env.appsDir);
    BackupPlan plan;
    out = BackupOutcome();
    if (!Backup_Plan(f, now, items, env.adapterMac.c_str(), env.version.c_str(), plan)) return BJ_READ;
    out.warn = plan.warn;
    out.noKey = plan.noKey;
    out.files = static_cast<int>(plan.files.size());
    return plan.files.empty() ? BJ_NOTHING : BJ_OK;
}

BackupJobResult Backup_Prepare(BackupEnv& env, const BackupFile& f, unsigned items, const std::string* phrase, BackupOutcome& out) {
    BackupFs& fs = *env.fs;
    DiskReader now(fs, env.appsDir);
    BackupPlan plan;
    unsigned omitted = 0u;
    out = BackupOutcome();
    Backup_DropPending(fs, env.root);
    if (!Backup_Plan(f, now, items, env.adapterMac.c_str(), env.version.c_str(), plan)) return BJ_READ;
    out.warn = plan.warn;
    out.noKey = plan.noKey;
    if (plan.files.empty()) return BJ_NOTHING;
    if (plan.files.size() > static_cast<size_t>(kSetSettingsMax)) return BJ_TOO_BIG;

    const BackupJobResult r = Backup_Create(env, env.root, f.unlocked ? phrase : NULL, true, out.safety, omitted);
    if (r != BJ_OK) return r;
    std::vector<BackupEntry> all;
    Backup_List(fs, env.root, all);
    int kept = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].automatic && all[i].leaf != out.safety && ++kept >= kBackupAutoKeep) fs.Remove(all[i].Path().c_str());
    }

    if (!MakeDirs(fs, env.root, SET_DIR_SETTINGS)) return BJ_NO_DRIVE;
    unsigned long kb = 256ul;
    for (size_t i = 0; i < plan.files.size(); ++i) kb += static_cast<unsigned long>(plan.files[i].data.size() / 1024u + 32u);
    if (!Room(fs, env.root, kb)) return BJ_SPACE;
    const std::string base = env.appsDir.substr(env.root.size()) + "\\";
    std::string index;
    BackupJobResult done = BJ_OK;
    for (size_t i = 0; done == BJ_OK && i < plan.files.size(); ++i) {
        const BackupChange& c = plan.files[i];
        const std::string dst = now.Path(c.name.c_str());
        char leaf[16], path[kSetPathMax], old[300], line[64];
        FileDigest d;
        const unsigned int crc = ~BleBonds_Crc32(reinterpret_cast<const uint8_t*>(c.data.data()), c.data.size());
        sprintf(leaf, "%03u", static_cast<unsigned>(i));
        const size_t slash = c.name.find('/');
        if (slash != std::string::npos && !fs.MakeDir(now.Path(c.name.substr(0u, slash).c_str()).c_str())) done = BJ_WRITE;
        // Un .old olvidado no es el anterior de esta restauracion.
        const bool had = fs.Exists(dst.c_str());
        if (had && FileTxn_Sidecar(dst.c_str(), ".old", old, sizeof(old)) && fs.Exists(old)) fs.Remove(old);
        if (done != BJ_OK || !Set_SettingsFile(env.root.c_str(), leaf, path, sizeof(path)) ||
            !fs.Write(path, c.data.data(), c.data.size()) || !fs.Digest(path, d) || d.size != c.data.size() || d.crc != crc) {
            done = BJ_WRITE;
            break;
        }
        sprintf(line, "%s=%s|%lu|%08x|", had ? "put" : "add", leaf, d.size, d.crc);
        index += line + base + dst.substr(env.appsDir.size() + 1u) + "\r\n";
        if (!Step(env, 95u)) done = BJ_CANCEL;
    }
    if (done == BJ_OK) {
        char path[kSetPathMax];
        index += "end=1\r\n";
        if (!Set_SettingsFile(env.root.c_str(), "index.txt", path, sizeof(path)) || !FileTxn_WriteConfig(fs, path, index.data(), index.size())) {
            done = BJ_WRITE;
        }
    }
    if (done != BJ_OK) Backup_DropPending(fs, env.root);
    else out.files = static_cast<int>(plan.files.size());
    return done;
}

bool Backup_Pending(BackupFs& fs, const std::string& root) {
    char path[kSetPathMax];
    (void)fs;
    FILE* f = Set_SettingsFile(root.c_str(), "index.txt", path, sizeof(path)) ? Set_Open(path) : NULL;
    if (f) fclose(f);
    return f != NULL;
}

void Backup_DropPending(BackupFs& fs, const std::string& root) {
    std::vector<std::string> leaves;
    char path[kSetPathMax];
    if (!Set_SettingsFile(root.c_str(), "index.txt", path, sizeof(path))) return;
    Set_Forget(fs, path);           // primero el indice: sin el no se aplica nada
    fs.List((root + SET_DIR_SETTINGS).c_str(), "", leaves);
    for (size_t i = 0; i < leaves.size(); ++i) {
        if (Staged(leaves[i].c_str())) fs.Remove((root + SET_DIR_SETTINGS "\\" + leaves[i]).c_str());
    }
}
