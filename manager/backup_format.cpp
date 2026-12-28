// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup_format.h"
#include <stdio.h>
#include <string.h>

namespace {

const char kMagic[] = "ALBACKUP";
const size_t kSha = 32u;
const size_t kLineMax = 200u;

void Put32(std::string& s, unsigned int v) {
    for (int i = 0; i < 4; ++i) s += static_cast<char>((v >> (8 * i)) & 255u);
}
unsigned int Get32(const char* p) {
    unsigned int v = 0u;
    for (int i = 0; i < 4; ++i) v |= static_cast<unsigned int>(static_cast<unsigned char>(p[i])) << (8 * i);
    return v;
}

std::string Hex(const std::string& data) {
    static const char kDigit[] = "0123456789abcdef";
    unsigned char h[32];
    Backup_Sha256(data.data(), data.size(), h);
    std::string s;
    for (int i = 0; i < 32; ++i) {
        s += kDigit[h[i] >> 4];
        s += kDigit[h[i] & 15u];
    }
    return s;
}

// Sin saltos ni caracteres de control, sin partir un caracter UTF-8.
std::string Clean(const std::string& in, size_t max) {
    size_t n = in.size();
    if (n > max) {
        n = max;
        while (n > 0u && (static_cast<unsigned char>(in[n]) & 0xC0u) == 0x80u) --n;
    }
    std::string s(in, 0u, n);
    for (size_t i = 0; i < s.size(); ++i) {
        if (static_cast<unsigned char>(s[i]) < 32u || s[i] == 0x7F) s[i] = ' ';
    }
    return s;
}

bool Bundle(const BackupParts& parts, std::string& manifest, std::string& data) {
    if (parts.size() > kBackupMaxParts) return false;
    for (size_t i = 0; i < parts.size(); ++i) {
        const BackupPart& p = parts[i];
        char head[24];
        if (!Backup_NameOk(p.name) || p.data.size() > kBackupMaxPart) return false;
        sprintf(head, "part=%lu|", static_cast<unsigned long>(p.data.size()));
        manifest += head;
        manifest += Hex(p.data) + "|" + p.name + "\n";
        data += p.data;
    }
    manifest += "end=1\n";
    return manifest.size() <= kBackupMaxManifest;
}

bool Number(const std::string& s, size_t max, size_t& out) {
    if (s.empty() || s.size() > 8u) return false;
    out = 0u;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        out = out * 10u + static_cast<size_t>(s[i] - '0');
    }
    return out <= max;
}

// info NULL: el manifiesto de dentro, que solo lleva partes. Todo se comprueba antes de copiar.
bool Unbundle(const char* text, size_t textLen, const char* data, size_t dataLen, BackupInfo* info, BackupParts& parts) {
    size_t pos = 0u, at = 0u;
    bool end = false;
    parts.clear();
    while (pos < textLen) {
        const char* nl = static_cast<const char*>(memchr(text + pos, '\n', textLen - pos));
        if (end || !nl) return false;
        const std::string line(text + pos, static_cast<size_t>(nl - text) - pos);
        pos = static_cast<size_t>(nl - text) + 1u;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line.size() > kLineMax) return false;
        const std::string key(line, 0u, eq), value(line, eq + 1u);
        if (key == "end") {
            end = value == "1";
        } else if (key == "part") {
            const size_t a = value.find('|'), b = a == std::string::npos ? a : value.find('|', a + 1u);
            size_t size = 0u;
            if (b == std::string::npos || !Number(value.substr(0u, a), kBackupMaxPart, size)) return false;
            const std::string name(value, b + 1u);
            if (!Backup_NameOk(name) || Backup_FindPart(parts, name.c_str()) || parts.size() >= kBackupMaxParts ||
                size > dataLen - at) return false;
            parts.push_back(BackupPart());
            BackupPart& p = parts.back();
            p.name = name;
            p.data.assign(data + at, size);
            at += size;
            if (Hex(p.data) != value.substr(a + 1u, b - a - 1u)) return false;
        } else if (info) {
            size_t n = 0u;
            if (key == "version") info->version = Clean(value, 31u);
            else if (key == "build") info->build = Clean(value, 47u);
            else if (key == "date") info->date = Clean(value, 15u);
            else if (key == "auto") info->automatic = value == "1";
            else if (key == "omitted" && Number(value, 99999u, n)) info->omitted = static_cast<unsigned int>(n);
            else if (key == "pad" && info->pads.size() < kBackupMaxInfo) info->pads.push_back(Clean(value, 100u));
            // Otra clave es de una version posterior: no estorba.
        }
    }
    return end && at == dataLen;
}

} // namespace

BackupFile::BackupFile() : unlocked(false), iterations(0u) {
    memset(salt, 0, sizeof(salt));
    memset(nonce, 0, sizeof(nonce));
}

void BackupFile::Reset() {
    info = BackupInfo();
    clear.clear();
    Backup_WipeParts(secret);
    unlocked = false;
    sealed.clear();
    aad.clear();
    iterations = 0u;
}

void Backup_WipeText(std::string& s) {
    if (!s.empty()) Backup_Wipe(&s[0], s.size());
    s.clear();
}

void Backup_WipeParts(BackupParts& p) {
    for (size_t i = 0; i < p.size(); ++i) Backup_WipeText(p[i].data);
    p.clear();
}

const BackupPart* Backup_FindPart(const BackupParts& parts, const char* name) {
    for (size_t i = 0; i < parts.size(); ++i) if (parts[i].name == name) return &parts[i];
    return NULL;
}

bool Backup_NameOk(const std::string& name) {
    if (name.empty() || name.size() > 60u) return false;
    size_t leaf = 0u, slashes = 0u;
    for (size_t i = 0; i < name.size(); ++i) {
        const char c = name[i];
        if (c == '/') {
            if (i == leaf || ++slashes > 1u) return false;
            leaf = i + 1u;
            continue;
        }
        const bool plain = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-';
        if (!plain && (c != '.' || i == leaf || name[i - 1u] == '.')) return false;
    }
    const size_t n = name.size() - leaf;
    return n != 0u && n <= 38u && name[name.size() - 1u] != '.';     // 42 de FATX menos ".new"
}

BackupError Backup_Encode(const BackupInfo& info, const BackupParts& clear, const BackupParts& secret, const unsigned char* key,
                          const unsigned char* salt, const unsigned char* nonce, unsigned int iterations, std::string& out) {
    out.clear();
    if (!key && !secret.empty()) return BKE_RANDOM;
    if (key && (iterations < kBackupIterMin || iterations > kBackupIterMax)) return BKE_RANDOM;
    std::string manifest, data, inner, private_;
    char line[24];
    manifest = "version=" + Clean(info.version, 31u) + "\nbuild=" + Clean(info.build, 47u) + "\ndate=" + Clean(info.date, 15u) + "\n";
    if (info.automatic) manifest += "auto=1\n";
    if (info.omitted) {
        sprintf(line, "omitted=%u\n", info.omitted > 99999u ? 99999u : info.omitted);
        manifest += line;
    }
    for (size_t i = 0; i < info.pads.size() && i < kBackupMaxInfo; ++i) manifest += "pad=" + Clean(info.pads[i], 100u) + "\n";
    if (!Bundle(clear, manifest, data)) return BKE_TOO_BIG;
    if (key) {
        std::string body;
        size_t need = 4u;
        for (size_t i = 0; i < secret.size(); ++i) need += secret[i].data.size();
        body.reserve(need);             // que no se mueva dejando copias por la memoria
        const bool fits = Bundle(secret, inner, body);
        if (fits) {
            private_.reserve(4u + inner.size() + body.size() + kBackupTag);
            Put32(private_, static_cast<unsigned int>(inner.size()));
            private_ += inner;
            private_ += body;
        }
        Backup_WipeText(body);
        if (!fits) return BKE_TOO_BIG;
    }
    std::string head(kMagic, 8u);
    Put32(head, kBackupFormat);
    Put32(head, 1u);                    // version minima que hace falta para leerlo
    Put32(head, static_cast<unsigned int>(manifest.size()));
    Put32(head, static_cast<unsigned int>(data.size()));
    Put32(head, key ? static_cast<unsigned int>(private_.size() + kBackupTag) : 0u);
    Put32(head, key ? iterations : 0u);
    if (key) {
        head.append(reinterpret_cast<const char*>(salt), kBackupSalt);
        head.append(reinterpret_cast<const char*>(nonce), kBackupNonce);
    }
    head.resize(kBackupHeader, '\0');
    head += manifest;
    if (head.size() + data.size() + private_.size() + kBackupTag + kSha > kBackupMaxFile) {
        Backup_WipeText(private_);
        return BKE_TOO_BIG;
    }
    if (key) {
        unsigned char tag[kBackupTag];
        Backup_Seal(key, nonce, head.data(), head.size(), &private_[0], private_.size(), tag);
        private_.append(reinterpret_cast<const char*>(tag), kBackupTag);
    }
    out = head;
    out += data;
    out += private_;
    unsigned char h[32];
    Backup_Sha256(out.data(), out.size(), h);
    out.append(reinterpret_cast<const char*>(h), kSha);
    return BKE_OK;
}

BackupError Backup_Decode(const std::string& in, BackupFile& f) {
    f.Reset();
    if (in.size() < 8u || memcmp(in.data(), kMagic, 8u) != 0) return BKE_NOT_BACKUP;
    if (in.size() > kBackupMaxFile) return BKE_TOO_BIG;
    if (in.size() < kBackupHeader + kSha) return BKE_DAMAGED;
    const char* const p = in.data();
    const size_t body = in.size() - kSha;
    unsigned char h[32];
    Backup_Sha256(p, body, h);
    if (memcmp(h, p + body, kSha) != 0) return BKE_DAMAGED;
    if (Get32(p + 12) > kBackupFormat) return BKE_NEWER;
    const size_t manifest = Get32(p + 16), clear = Get32(p + 20), sealed = Get32(p + 24), room = body - kBackupHeader;
    // Cada resta va despues de saber que cabe: los tres son de 32 bits y vienen de fuera.
    if (manifest > kBackupMaxManifest || manifest > room || clear > room - manifest || sealed != room - manifest - clear) return BKE_DAMAGED;
    f.iterations = Get32(p + 28);
    if (sealed != 0u && (sealed < kBackupTag + 4u || f.iterations < kBackupIterMin || f.iterations > kBackupIterMax)) return BKE_DAMAGED;
    const char* const text = p + kBackupHeader;
    if (!Unbundle(text, manifest, text + manifest, clear, &f.info, f.clear)) {
        f.Reset();
        return BKE_DAMAGED;
    }
    memcpy(f.salt, p + 32, kBackupSalt);
    memcpy(f.nonce, p + 32 + kBackupSalt, kBackupNonce);
    f.sealed.assign(text + manifest + clear, sealed);
    f.aad.assign(p, kBackupHeader + manifest);
    return BKE_OK;
}

BackupError Backup_Unlock(BackupFile& f, const unsigned char* key) {
    if (f.unlocked) return BKE_OK;
    if (f.sealed.size() < kBackupTag + 4u) return BKE_DAMAGED;
    std::string plain(f.sealed);
    const size_t len = plain.size() - kBackupTag;
    if (!Backup_Open(key, f.nonce, f.aad.data(), f.aad.size(), &plain[0], len,
                     reinterpret_cast<const unsigned char*>(f.sealed.data()) + len)) return BKE_PHRASE;
    const size_t manifest = Get32(plain.data());
    const bool ok = manifest <= len - 4u && manifest <= kBackupMaxManifest &&
                    Unbundle(plain.data() + 4u, manifest, plain.data() + 4u + manifest, len - 4u - manifest, NULL, f.secret);
    Backup_WipeText(plain);
    if (!ok) {
        Backup_WipeParts(f.secret);
        return BKE_DAMAGED;
    }
    f.unlocked = true;
    return BKE_OK;
}
