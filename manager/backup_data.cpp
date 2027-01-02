// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup_data.h"
#include "report_builder.h"
#include "../src/ble_link_policy.h"
#include "../src/common/semver.h"
#include "../src/config_merge.h"
#include "../src/ini_section.h"
#include "../src/mousehook/camera_file.h"
#include "../src/pad_map.h"
#include "../src/periph_profile.h"
#include "../src/title_profile.h"
#include "../src/wifi/wifi_ini.h"
#include "../src/wii_calib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

const size_t kConfigMax = 16384u;           // tope del plugin (config_store.cpp)
const int kPairMax = 16;                    // kMaxSavedBtDevices
const char kPairedPart[] = "paired.ini";
const char kAdapterPart[] = "adapter.txt";

struct FileKind { const char* name; int item; size_t max; };
// Lista cerrada: lo que no esta aqui no se copia (logs, godstix.ini, listas que el plugin
// rehace solo como seen_titles.txt).
const FileKind kFiles[] = {
    { "exceptions.ini", BKI_SETTINGS, 16384u }, { "dongle.ini", BKI_SETTINGS, 16384u },
    { "camera_addresses.txt", BKI_SETTINGS, 65536u }, { "kbm_profiles.ini", BKI_PROFILES, 16384u },
    { "kbm.ini", BKI_MAPPINGS, 16384u }, { "remap.ini", BKI_MAPPINGS, 16384u },
    { "periph.ini", BKI_MAPPINGS, 16384u }, { "pad_modes.ini", BKI_MAPPINGS, 16384u }
};
const int kFileCount = sizeof(kFiles) / sizeof(kFiles[0]);
const size_t kDirFileMax = 8192u;           // PADMAP_TEXT_MAX y TPROF_TEXT_MAX

bool IsHex(const std::string& s, size_t at, size_t n) {
    if (at + n > s.size()) return false;
    for (size_t i = at; i < at + n; ++i) if (!Report_IsHex(s[i])) return false;
    return true;
}
bool Starts(const std::string& s, const char* w) { return s.compare(0u, strlen(w), w) == 0; }
bool Ends(const std::string& s, const char* w) {
    const size_t n = strlen(w);
    return s.size() >= n && s.compare(s.size() - n, n, w) == 0;
}
bool SameNoCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (Report_Lower(a[i]) != Report_Lower(b[i])) return false;
    return true;
}
std::string Trim(const std::string& s) {
    size_t a = 0u, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1u] == ' ' || s[b - 1u] == '\t' || s[b - 1u] == '\r')) --b;
    return s.substr(a, b - a);
}
bool IsInt(const std::string& v, size_t max) {
    const size_t a = !v.empty() && v[0] == '-' ? 1u : 0u;
    if (v.size() == a || v.size() - a > max) return false;
    for (size_t i = a; i < v.size(); ++i) if (!Report_IsDigit(v[i])) return false;
    return true;
}
// Texto corto sin comillas ni nada raro.
bool IsWord(const std::string& v, size_t max, const char* extra) {
    if (v.empty() || v.size() > max) return false;
    for (size_t i = 0; i < v.size(); ++i) if (!Report_IsAlnum(v[i]) && !strchr(extra, v[i])) return false;
    return true;
}
bool Printable(const std::string& v, size_t max) {
    if (v.size() > max) return false;
    for (size_t i = 0; i < v.size(); ++i) if (static_cast<unsigned char>(v[i]) < 32u) return false;
    return true;
}
bool InList(const std::string& s, const char* const* list, int n) {
    for (int i = 0; i < n; ++i) if (s == list[i]) return true;
    return false;
}
bool IsMac(const std::string& v) {
    if (v.size() != 17u) return false;
    for (size_t i = 0; i < 17u; ++i) if (i % 3u == 2u ? v[i] != ':' : !Report_IsHex(v[i])) return false;
    return true;
}
bool KnownMac(const std::string& v) { return IsMac(v) && v != "00:00:00:00:00:00"; }

// Recorre lineas sin el salto.
struct Lines {
    const std::string& s;
    size_t at;
    explicit Lines(const std::string& t) : s(t), at(t.compare(0u, 3u, "\xEF\xBB\xBF") == 0 ? 3u : 0u) {}
    bool Next(std::string& line) {
        if (at >= s.size()) return false;
        size_t e = s.find('\n', at);
        if (e == std::string::npos) e = s.size();
        line = Trim(s.substr(at, e - at));
        at = e + 1u;
        return true;
    }
private:
    void operator=(const Lines&);
};

bool SplitKey(const std::string& line, std::string& key, std::string& value) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || eq == 0u || strchr(";#[", line[0])) return false;
    key = Trim(line.substr(0u, eq));
    value = Trim(line.substr(eq + 1u));
    return !key.empty();
}

// --- Que lineas se entienden en cada archivo

bool TitleSection(const std::string& s, const char* open) {
    const size_t n = strlen(open);
    return s.size() == n + 9u && Starts(s, open) && IsHex(s, n, 8u) && s[n + 8u] == ']';
}

bool KbmKey(const std::string& key) {
    if (key == "enabled" || key == "preset") return true;
    for (int i = 0; TitleProfile_KbmKey(i); ++i) if (key == TitleProfile_KbmKey(i)->name) return true;
    static const char* const kPre[3] = { "key_", "key2_", "mouse_" };
    for (int p = 0; p < 3; ++p) {
        if (!Starts(key, kPre[p])) continue;
        const std::string a = key.substr(strlen(kPre[p]));
        for (int i = 0; TitleProfile_ActionName(i)[0]; ++i) if (a == TitleProfile_ActionName(i)) return true;
    }
    return false;
}

bool MapKey(const std::string& key) {
    static const char* const kOpt[9] = { "complete", "deadzone.left", "deadzone.right", "curve.left", "curve.right",
        "invert.leftx", "invert.lefty", "invert.rightx", "invert.righty" };
    for (int i = 0; PadMap_TargetName(i)[0]; ++i) if (key == PadMap_TargetName(i)) return true;
    return InList(key, kOpt, 9);
}

// section: la ultima linea [..] del archivo.
bool Understood(const std::string& name, const std::string& line, std::string& section) {
    std::string key, value;
    const bool sec = line[0] == '[';
    if (Starts(name, "profiles/")) {
        TitleProfile p;
        if (sec) section = line;
        const std::string t = sec || section.empty() ? line : section + "\n" + line;
        return TitleProfile_Parse(t.c_str(), static_cast<u32>(t.size()), p) && p.errors == 0;
    }
    if (Starts(name, "mappings/")) {
        if (sec) return line == "[global]" || TitleSection(line, "[title:");
        if (!SplitKey(line, key, value) || !MapKey(key)) return false;
        PadMap m;
        const std::string t = "[global]\n" + line;
        return PadMap_Parse(t.c_str(), static_cast<u32>(t.size()), 0u, false, m) == 0;
    }
    if (name == "camera_addresses.txt") {
        LearnedCamera cam;
        return CamFileValid(CamFileBody(line, NULL), &cam);
    }
    if (name == "exceptions.ini") {
        if (sec) return line == "[AnyLink360]";
        return SplitKey(line, key, value) && key == "exception" && value.size() == 10u &&
               (Starts(value, "0x") || Starts(value, "0X")) && IsHex(value, 2u, 8u);
    }
    if (name == "dongle.ini") {
        static const char* const kNum[6] = { "vid", "pid", "interface", "alt_setting", "init_delay_ms", "acl_mtu_override" };
        static const char* const kTxt[4] = { "family", "firmware", "config", "quirks" };
        if (sec) return line.size() <= 34u && line[line.size() - 1u] == ']' &&
                        (line.size() == 2u || IsWord(line.substr(1u, line.size() - 2u), 32u, " :-."));
        if (!SplitKey(line, key, value)) return false;
        for (size_t i = 0; i < key.size(); ++i) key[i] = Report_Lower(key[i]);
        return (InList(key, kNum, 6) && IsWord(value, 10u, "")) || (InList(key, kTxt, 4) && IsWord(value, 63u, ".-,| \\/"));
    }
    if (name == "kbm.ini" || name == "kbm_profiles.ini") {
        if (sec) return TitleSection(line, "[0x") || TitleSection(line, "[");
        if (!SplitKey(line, key, value)) return false;
        if (key == "name") return name == "kbm_profiles.ini" && Printable(value, 64u);
        return KbmKey(key) && IsInt(value, 5u);
    }
    if (name == "periph.ini") {
        AnyLinkPeriphProfile p;
        for (size_t i = 0; i < line.size(); ++i) if (!Report_IsHex(line[i]) && !strchr("p=,-", line[i])) return false;
        return line.size() < 200u && Periph_ParseLine(line.c_str(), p);
    }
    if (!SplitKey(line, key, value) || !IsInt(value, 5u)) return false;
    if (name == "pad_modes.ini") {
        static const char* const kOpt[8] = { "mode", "orientation", "shake", "shake_level", "tilt", "emulator_shake",
            "known_base", "new_pad_notice" };
        return InList(key, kOpt, 8) || (key.size() == 14u && Starts(key, "title.") && IsHex(key, 6u, 8u));
    }
    if (name == "remap.ini") {
        static const char* const kKeys[28] = { "up", "down", "left", "right", "start", "back", "lthumb", "rthumb", "lb", "rb",
            "a", "b", "x", "y", "guide", "lt", "rt", "swap_ab", "ls_to_dpad", "guitar_mode", "axis_lx", "axis_ly", "axis_rx",
            "axis_ry", "axis_lx_inv", "axis_ly_inv", "axis_rx_inv", "axis_ry_inv" };
        return InList(key, kKeys, 28);
    }
    return false;
}

// Solo lo que se entiende. unknown: lineas que no; comments: se quito algun comentario.
std::string Filter(const std::string& name, const std::string& text, unsigned& unknown, bool& comments) {
    std::string out, line, section;
    Lines in(text);
    unknown = 0u;
    comments = false;
    while (in.Next(line)) {
        if (line.empty()) continue;
        // "[pads]  ; nota": la seccion vale, la nota no se copia.
        if (line[0] == '[' && (Starts(name, "profiles/") || Starts(name, "mappings/"))) {
            const size_t n = static_cast<size_t>(IniSection_End(line.c_str(), line.c_str() + line.size()) - line.c_str());
            if (n < line.size()) {
                line.resize(n);
                comments = true;
            }
        }
        // En camera_addresses.txt "#off# " es una linea desactivada, no un comentario.
        const bool off = name == "camera_addresses.txt" && Starts(line, kCamFileOffPrefix);
        if (!off && strchr(";#", line[0])) {
            comments = true;
        } else if (line.size() < 400u && Understood(name, line, section)) {
            out += line + "\r\n";
        } else {
            ++unknown;
        }
    }
    return out;
}

const FileKind* KindOf(const std::string& name) {
    for (int i = 0; i < kFileCount; ++i) if (name == kFiles[i].name) return &kFiles[i];
    return NULL;
}

BackupPart& Add(BackupParts& parts, const std::string& name) {
    parts.push_back(BackupPart());
    parts.back().name = name;
    return parts.back();
}

bool AddFile(BackupReader& now, const std::string& name, size_t max, bool withSecrets, BackupInfo& info,
             BackupParts& clear, BackupParts& secret) {
    std::string text;
    const BackupGot r = now.Read(name.c_str(), max, text);
    if (r == BKR_MISSING || (r == BKR_OK && text.empty())) return true;
    if (r == BKR_BIG) {
        ++info.omitted;                     // el plugin tampoco lo lee
        return true;
    }
    if (r != BKR_OK) return false;
    unsigned unknown = 0u;
    bool comments = false;
    const std::string kept = Filter(name, text, unknown, comments);
    info.omitted += unknown;
    if (!kept.empty()) Add(clear, name).data = kept;
    if (withSecrets && (unknown != 0u || comments)) Add(secret, name).data = text;
    Backup_WipeText(text);
    return true;
}

// --- Emparejamientos de config.ini

struct Pair {
    std::string mac;
    std::vector<std::pair<std::string, std::string> > field;     // sin mac
    const std::string* Get(const char* k) const {
        for (size_t i = 0; i < field.size(); ++i) if (field[i].first == k) return &field[i].second;
        return NULL;
    }
};
typedef std::vector<Pair> Pairs;

void WipePairs(Pairs& p) {
    for (size_t i = 0; i < p.size(); ++i) {
        for (size_t j = 0; j < p[i].field.size(); ++j) Backup_WipeText(p[i].field[j].second);
    }
    p.clear();
}

void ReadPairs(const std::string& text, Pairs& out) {
    Pair slot[kPairMax];
    std::string line, key, value;
    Lines in(text);
    while (in.Next(line)) {
        if (!SplitKey(line, key, value) || !Starts(key, "saved_")) continue;
        size_t p = 6u;
        int idx = 0;
        while (p < key.size() && p < 8u && Report_IsDigit(key[p])) idx = idx * 10 + (key[p++] - '0');
        if (p == 6u || p + 1u >= key.size() || key[p] != '_' || idx >= kPairMax || !Printable(value, 64u)) continue;
        const std::string f = key.substr(p + 1u);
        if (f == "mac") {
            if (IsMac(value)) slot[idx].mac = value;
        } else if (IsWord(f, 16u, "") && !(f == "key" && (value.size() != 32u || !IsHex(value, 0u, 32u))) &&
                   slot[idx].field.size() < 8u && !slot[idx].Get(f.c_str())) {
            slot[idx].field.push_back(std::make_pair(f, value));
        }
    }
    out.clear();
    for (int i = 0; i < kPairMax; ++i) if (!slot[i].mac.empty()) out.push_back(slot[i]);
    Backup_WipeText(line);
    Backup_WipeText(value);
}

int FindPair(const Pairs& p, const std::string& mac) {
    for (size_t i = 0; i < p.size(); ++i) if (SameNoCase(p[i].mac, mac)) return static_cast<int>(i);
    return -1;
}

std::string WritePairs(const Pairs& p) {
    std::string out;
    char head[32];
    sprintf(head, "saved_count=%d\n", static_cast<int>(p.size()));
    out = head;
    for (size_t i = 0; i < p.size(); ++i) {
        sprintf(head, "saved_%d_", static_cast<int>(i));
        out += std::string(head) + "mac=" + p[i].mac + "\n";
        for (size_t j = 0; j < p[i].field.size(); ++j) out += head + p[i].field[j].first + "=" + p[i].field[j].second + "\n";
    }
    return out;
}

// --- Wi-Fi

bool WriteWifi(const WifiIni& ini, std::string& out) {
    std::vector<char> buf(WIFI_INI_MAX_BYTES);
    const u32 n = WifiIni_Serialize(&ini, &buf[0], WIFI_INI_MAX_BYTES);
    out.assign(&buf[0], n);
    Backup_Wipe(&buf[0], buf.size());
    return n != 0u;
}

// La red queda igual, pero pidiendo la clave: WifiIni la escribe como password_hex=no-valida.
void DropPassword(WifiIniNet& n) {
    Backup_Wipe(n.pass, sizeof(n.pass));
    n.passLen = 0u;
    n.badPass = n.hasPass;
}

} // namespace

BackupPlan::~BackupPlan() {
    for (size_t i = 0; i < files.size(); ++i) Backup_WipeText(files[i].data);
}

BackupKeyClass Backup_KeyClass(const std::string& key, const std::string& value) {
    static const char* const kMarks[7] = { "theme", "manager_advanced", "usb_audio_default_v2", "ble_default_v2",
        "hid_defaults_v2", "lang_defaults_v11", "overlay_enabled" };
    static const char* const kLocal[8] = { "bt_last_ctrl", "bt_last_port", "last_device", "setup_done", "config_end", "saved_count",
        "cloud_gaming_mode", "cloud_off_v62" };   // una copia antigua no vuelve a encender el modo nube
    static const char* const kConsole[4] = { "hack_type", "dashboard", "dashboard_path", "exit_dashboard" };
    if (InList(key, kLocal, 8)) return BKC_LOCAL;
    if (InList(key, kConsole, 4)) return IsWord(value, 120u, " :\\.-()[]") ? BKC_CONSOLE : BKC_UNKNOWN;
    if (Starts(key, "saved_")) return BKC_PAIR;
    for (size_t i = 0; i < sizeof(kReportSettings) / sizeof(kReportSettings[0]); ++i) {
        if (key == kReportSettings[i].key) return IsInt(value, 9u) ? BKC_SETTING : BKC_UNKNOWN;
    }
    for (size_t i = 0; i < sizeof(kReportWords) / sizeof(kReportWords[0]); ++i) {
        if (key != kReportWords[i].key) continue;
        for (int v = 0; v < 8 && kReportWords[i].values[v]; ++v) if (value == kReportWords[i].values[v]) return BKC_SETTING;
        return BKC_UNKNOWN;
    }
    if (InList(key, kMarks, 7)) return IsInt(value, 9u) ? BKC_SETTING : BKC_UNKNOWN;
    if (key == "language") return IsWord(value, 5u, "-") ? BKC_SETTING : BKC_UNKNOWN;
    if (key == "wifi_country") return IsWord(value, 4u, "") ? BKC_SETTING : BKC_UNKNOWN;
    return BKC_UNKNOWN;
}

int Backup_ItemOf(const std::string& part) {
    if (part == "config.ini") return BKI_SETTINGS;
    if (part == "wifi.ini") return BKI_WIFI;
    if (part == kPairedPart || part == "ble_bonds.bin" || part == "wii_calib.bin" || part == kAdapterPart) return BKI_PAIRING;
    if (const FileKind* k = KindOf(part)) return k->item;
    if (part.size() == 21u && Starts(part, "profiles/") && IsHex(part, 9u, 8u) && Ends(part, ".ini")) return BKI_PROFILES;
    if (Starts(part, "mappings/") && Ends(part, ".cfg")) return BKI_MAPPINGS;
    return -1;
}

unsigned Backup_Items(const BackupFile& f) {
    unsigned bits = !f.sealed.empty() && !f.unlocked ? 1u << BKI_PAIRING : 0u;
    for (int pass = 0; pass < 2; ++pass) {
        const BackupParts& p = pass ? f.secret : f.clear;
        for (size_t i = 0; i < p.size(); ++i) {
            const int item = Backup_ItemOf(p[i].name);
            if (item >= 0 && p[i].name != kAdapterPart) bits |= 1u << item;
        }
    }
    return bits;
}

void Backup_Describe(const BackupFile& f, BackupView& out) {
    out = BackupView();
    out.info = f.info;
    out.items = Backup_Items(f);
    out.sealed = !f.sealed.empty();
    out.unlocked = f.unlocked;
    for (size_t i = 0; i < f.clear.size(); ++i) {
        const int item = Backup_ItemOf(f.clear[i].name);
        if (item == BKI_PROFILES || item == BKI_MAPPINGS) ++out.count[item];
    }
    if (const BackupPart* const p = Backup_FindPart(f.clear, "wifi.ini")) {
        WifiIni ini;
        WifiIni_Parse(p->data.data(), static_cast<u32>(p->data.size()), &ini);
        out.count[BKI_WIFI] = ini.count;
    }
    out.count[BKI_PAIRING] = static_cast<int>(f.info.pads.size());
}

bool Backup_Collect(BackupReader& now, const char* adapterMac, bool withSecrets, BackupInfo& info,
                    BackupParts& clear, BackupParts& secret) {
    std::string text, line, key, value;
    info.omitted = 0u;
    info.pads.clear();
    BackupGot r = now.Read("config.ini", kConfigMax - 1u, text);
    if (r != BKR_OK && r != BKR_MISSING) return false;
    if (r == BKR_OK) {
        std::string known, other;
        Lines in(text);
        while (in.Next(line)) {
            if (!SplitKey(line, key, value)) continue;
            const BackupKeyClass c = Backup_KeyClass(key, value);
            if (c == BKC_SETTING || c == BKC_CONSOLE) {
                known += key + "=" + value + "\r\n";
            } else if (c == BKC_UNKNOWN) {
                other += line + "\r\n";
                ++info.omitted;
            }
        }
        if (!known.empty()) Add(clear, "config.ini").data = known;
        if (withSecrets && !other.empty()) Add(secret, "config.ini").data = other;
        Backup_WipeText(other);
        Pairs pairs;
        ReadPairs(text, pairs);
        for (size_t i = 0; i < pairs.size(); ++i) {
            const std::string* const kind = pairs[i].Get("kind");
            const std::string* const name = pairs[i].Get("name");
            info.pads.push_back((kind && IsInt(*kind, 2u) ? *kind : std::string("0")) + "|" + (name ? *name : std::string()));
        }
        if (withSecrets && !pairs.empty()) Add(secret, kPairedPart).data = WritePairs(pairs);
        WipePairs(pairs);
        Backup_WipeText(text);
        Backup_WipeText(line);
        Backup_WipeText(value);
    }

    r = now.Read("wifi.ini", 8191u, text);
    if (r != BKR_OK && r != BKR_MISSING) return false;
    if (r == BKR_OK && !text.empty()) {
        WifiIni ini;
        bool hidden = false;
        WifiIni_Parse(text.data(), static_cast<u32>(text.size()), &ini);
        if (ini.lossy) ++info.omitted;
        for (int i = 0; i < ini.count; ++i) hidden = hidden || (ini.net[i].hasPass && !ini.net[i].badPass);
        bool ok = true;
        if (withSecrets && hidden) ok = WriteWifi(ini, Add(secret, "wifi.ini").data);
        for (int i = 0; i < ini.count; ++i) DropPassword(ini.net[i]);
        if (ok && ini.count + ini.adapterCount != 0) ok = WriteWifi(ini, Add(clear, "wifi.ini").data);
        Backup_Wipe(&ini, sizeof(ini));
        Backup_WipeText(text);
        if (!ok) return false;
    }

    for (int i = 0; i < kFileCount; ++i) {
        if (!AddFile(now, kFiles[i].name, kFiles[i].max, withSecrets, info, clear, secret)) return false;
    }
    static const char* const kDir[2][2] = { { "profiles", ".ini" }, { "mappings", ".cfg" } };
    for (int d = 0; d < 2; ++d) {
        std::vector<std::string> leaves;
        now.List(kDir[d][0], kDir[d][1], leaves);
        for (size_t i = 0; i < leaves.size(); ++i) {
            const std::string name = std::string(kDir[d][0]) + "/" + leaves[i];
            if (!Backup_NameOk(name) || Backup_ItemOf(name) < 0) {
                ++info.omitted;             // no lo usa el plugin
                continue;
            }
            if (!AddFile(now, name, kDirFileMax, withSecrets, info, clear, secret)) return false;
        }
    }
    if (!withSecrets) return true;
    static const char* const kBin[2] = { "ble_bonds.bin", "wii_calib.bin" };
    for (int i = 0; i < 2; ++i) {
        r = now.Read(kBin[i], 4096u, text);
        if (r != BKR_OK && r != BKR_MISSING) return false;
        if (r == BKR_OK && !text.empty()) Add(secret, kBin[i]).data = text;
        Backup_WipeText(text);
    }
    if (KnownMac(adapterMac)) Add(secret, kAdapterPart).data = adapterMac;
    return true;
}

namespace {

struct Planner {
    const BackupFile& f;
    BackupReader& now;
    BackupPlan& out;
    bool ok;

    Planner(const BackupFile& file, BackupReader& n, BackupPlan& o) : f(file), now(n), out(o), ok(true) {}

    const BackupPart* Secret(const char* name) const { return f.unlocked ? Backup_FindPart(f.secret, name) : NULL; }

    bool Current(const std::string& name, size_t max, std::string& text) {
        const BackupGot r = now.Read(name.c_str(), max, text);
        if (r != BKR_OK && r != BKR_MISSING) ok = false;
        return r == BKR_OK;
    }

    void Put(const std::string& name, const std::string& data) {
        if (data.empty()) return;
        out.files.push_back(BackupChange());
        BackupChange& c = out.files.back();
        c.name = name;
        c.data = data;
    }

    bool Merge(std::string& text, const std::string& gen, const char* owned) {
        std::vector<char> buf(kConfigMax);
        const bool fits = ConfigMerge_Build(text.c_str(), gen.c_str(), owned, &buf[0], buf.size());
        if (fits) {
            Backup_WipeText(text);
            text = &buf[0];
        } else {
            out.warn |= BKW_FULL;
        }
        Backup_Wipe(&buf[0], buf.size());
        return fits;
    }

    void Config(bool settings, bool pairing) {
        const BackupPart* const part[2] = { settings ? Backup_FindPart(f.clear, "config.ini") : NULL,
                                            settings ? Secret("config.ini") : NULL };
        const BackupPart* const paired = pairing ? Secret(kPairedPart) : NULL;
        if (!part[0] && !part[1] && !paired) return;
        std::string old, text, gen, line, key, value;
        Current("config.ini", kConfigMax - 1u, old);
        if (!ok) return;
        text = old;
        for (int i = 0; i < 2; ++i) {
            if (!part[i]) continue;
            Lines in(part[i]->data);
            while (in.Next(line)) {
                if (!SplitKey(line, key, value)) continue;
                const BackupKeyClass c = Backup_KeyClass(key, value);
                if (c == BKC_LOCAL || c == BKC_PAIR || !IsWord(key, 40u, ".-") || !Printable(value, 200u)) continue;
                if (c == BKC_CONSOLE) {
                    size_t n = 0u;
                    const char* const at = ConfigMerge_Find(old.c_str(), key.c_str(), key.size(), &n);
                    if (!at || Trim(std::string(at, n).substr(std::string(at, n).find('=') + 1u)) != value) out.warn |= BKW_CONSOLE;
                    continue;
                }
                if (c == BKC_UNKNOWN) out.warn |= BKW_UNKNOWN;
                gen += key + "=" + value + "\n";
            }
        }
        if (!gen.empty()) Merge(text, gen, NULL);
        if (paired) {
            Pairs mine, theirs;
            ReadPairs(old, mine);
            ReadPairs(paired->data, theirs);
            for (size_t i = 0; i < theirs.size(); ++i) {
                const int at = FindPair(mine, theirs[i].mac);
                if (at >= 0) {
                    if (theirs[i].Get("key") || !mine[at].Get("key")) mine[at] = theirs[i];
                } else if (static_cast<int>(mine.size()) < kPairMax) {
                    mine.push_back(theirs[i]);
                } else {
                    out.warn |= BKW_FULL;
                }
            }
            if (!mine.empty()) {
                std::string list = WritePairs(mine);
                Merge(text, list, "saved_");
                Backup_WipeText(list);
            }
            WipePairs(mine);
            WipePairs(theirs);
        }
        if (text != old) Put("config.ini", text);
        Backup_WipeText(old);
        Backup_WipeText(text);
        Backup_WipeText(gen);
        Backup_WipeText(line);
        Backup_WipeText(value);
    }

    void Wifi() {
        const BackupPart* part = Secret("wifi.ini");
        if (!part) part = Backup_FindPart(f.clear, "wifi.ini");
        if (!part) return;
        std::string old, text;
        const bool had = Current("wifi.ini", 8191u, old);
        if (!ok) return;
        WifiIni mine, theirs;
        WifiIni_Parse(old.data(), static_cast<u32>(old.size()), &mine);
        WifiIni_Parse(part->data.data(), static_cast<u32>(part->data.size()), &theirs);
        if (theirs.lossy) {
            bool marks = false;             // las redes sin clave ya cuentan como "lossy"
            for (int i = 0; i < theirs.count; ++i) marks = marks || theirs.net[i].badPass;
            if (!marks) out.warn |= BKW_UNKNOWN;
        }
        bool changed = false;
        for (int i = 0; i < theirs.count; ++i) {
            WifiIniNet n = theirs.net[i];
            int at = WifiIni_Find(&mine, n.ssid, n.ssidLen);
            if (at >= 0 && n.badPass) {
                memcpy(n.pass, mine.net[at].pass, sizeof(n.pass));
                n.passLen = mine.net[at].passLen;
                n.hasPass = mine.net[at].hasPass;
                n.badPass = mine.net[at].badPass;
            }
            if (at < 0) {
                if (mine.count >= WIFI_INI_MAX_NETS) {
                    out.warn |= BKW_FULL;
                    continue;
                }
                at = mine.count++;
                changed = true;
            } else {
                const WifiIniNet& m = mine.net[at];
                changed = changed || m.hidden != n.hidden || m.manual != n.manual || m.policy != n.policy || m.hasPass != n.hasPass ||
                          m.badPass != n.badPass || m.passLen != n.passLen || memcmp(m.pass, n.pass, n.passLen) != 0;
            }
            mine.net[at] = n;
            if (n.badPass) ++out.noKey;
            Backup_Wipe(&n, sizeof(n));
        }
        if (out.noKey) out.warn |= BKW_NO_KEY;
        for (int i = 0; i < theirs.adapterCount; ++i) {
            const WifiIniAdapter& a = theirs.adapter[i];
            if (WifiIni_Adapter(&mine, a.vid, a.pid, false) || mine.adapterCount >= WIFI_INI_MAX_ADAPTERS) continue;
            mine.adapter[mine.adapterCount++] = a;
            changed = true;
        }
        if (changed) {
            if (WriteWifi(mine, text)) {
                if (had && mine.lossy) Put("wifi.ini.bak", old);
                Put("wifi.ini", text);
            } else {
                ok = false;
            }
        }
        Backup_Wipe(&mine, sizeof(mine));
        Backup_Wipe(&theirs, sizeof(theirs));
        Backup_WipeText(old);
        Backup_WipeText(text);
    }

    void File(const std::string& name, const std::string& data) {
        std::string old;
        if (data.find('\0') != std::string::npos) {
            out.warn |= BKW_UNKNOWN;
            return;
        }
        unsigned unknown = 0u;
        bool comments = false;
        Filter(name, data, unknown, comments);
        if (unknown != 0u) out.warn |= BKW_UNKNOWN;
        const bool had = Current(name, kBackupMaxPart, old);
        if (!ok || (had && old == data)) return;
        // Mismo contenido util: no se tocan los comentarios de quien lo escribio.
        const std::string kept = had ? Filter(name, old, unknown, comments) : std::string();
        if (had && unknown == 0u && kept == data) return;
        if (had && (unknown != 0u || comments)) Put(name + ".bak", old);
        Put(name, data);
    }

    void Bonds() {
        const BackupPart* const part = Secret("ble_bonds.bin");
        if (!part) return;
        BleBondTable mine, theirs;
        std::string old;
        const bool had = Current("ble_bonds.bin", 4096u, old);
        if (!ok) return;
        BleBonds_Clear(mine);
        if (had) BleBonds_Parse(reinterpret_cast<const uint8_t*>(old.data()), old.size(), mine);
        if (BleBonds_Parse(reinterpret_cast<const uint8_t*>(part->data.data()), part->data.size(), theirs)) {
            for (int i = 0; i < theirs.count; ++i) {
                BleBond b = theirs.items[i];
                const int at = BleBonds_Find(mine, b.addr);
                if (at >= 0) b.useSeq = mine.items[at].useSeq;
                if (at < 0 && mine.count >= kBleMaxBonds) out.warn |= BKW_FULL;
                else if (at < 0 || memcmp(&b, &mine.items[at], sizeof(b)) != 0) BleBonds_Upsert(mine, b);
                Backup_Wipe(&b, sizeof(b));
            }
            uint8_t raw[kBleBondsMaxSize];
            const size_t n = BleBonds_Serialize(mine, raw, sizeof(raw));
            std::string text(reinterpret_cast<const char*>(raw), n);
            if (theirs.count != 0 && text != old) Put("ble_bonds.bin", text);
            Backup_Wipe(raw, sizeof(raw));
            Backup_WipeText(text);
        } else {
            out.warn |= BKW_UNKNOWN;
        }
        Backup_Wipe(&mine, sizeof(mine));
        Backup_Wipe(&theirs, sizeof(theirs));
        Backup_WipeText(old);
    }

    void Calibration() {
        const BackupPart* const part = Secret("wii_calib.bin");
        if (!part) return;
        WiiCalTable mine, theirs;
        std::string old;
        const bool had = Current("wii_calib.bin", 4096u, old);
        if (!ok) return;
        memset(&mine, 0, sizeof(mine));
        if (had) WiiCalib_Parse(reinterpret_cast<const uint8_t*>(old.data()), old.size(), mine);
        if (!WiiCalib_Parse(reinterpret_cast<const uint8_t*>(part->data.data()), part->data.size(), theirs)) {
            out.warn |= BKW_UNKNOWN;
            return;
        }
        for (int i = 0; i < theirs.count; ++i) {
            if (WiiCalib_Find(mine, theirs.addr[i]) >= 0 || mine.count < kWiiCalMaxEntries) WiiCalib_Upsert(mine, theirs.addr[i], theirs.cal[i]);
        }
        uint8_t raw[kWiiCalFileMax];
        const std::string text(reinterpret_cast<const char*>(raw), WiiCalib_Serialize(mine, raw, sizeof(raw)));
        if (theirs.count != 0 && text != old) Put("wii_calib.bin", text);
    }
};

} // namespace

bool Backup_Plan(const BackupFile& f, BackupReader& now, unsigned items, const char* adapterMac, const char* version, BackupPlan& out) {
    Planner p(f, now, out);
    SemVer mine, theirs;
    if (SemVer_Parse(version, mine) && SemVer_Parse(f.info.version.c_str(), theirs) &&
        SemVer_Compare(theirs, mine) > 0) out.warn |= BKW_NEWER;
    const bool pairing = (items & (1u << BKI_PAIRING)) != 0u && f.unlocked;
    p.Config((items & (1u << BKI_SETTINGS)) != 0u, pairing);
    if (p.ok && (items & (1u << BKI_WIFI)) != 0u) p.Wifi();
    // En claro y, si hay original completo en la parte abierta, ese.
    for (int pass = 0; pass < 2; ++pass) {
        const BackupParts& list = pass ? f.secret : f.clear;
        for (size_t i = 0; p.ok && i < list.size(); ++i) {
            const std::string& name = list[i].name;
            const int item = Backup_ItemOf(name);
            if (item < 0) {
                out.warn |= BKW_UNKNOWN;
                continue;
            }
            if (name == "config.ini" || name == "wifi.ini" || item == BKI_PAIRING || (items & (1u << item)) == 0u) continue;
            const BackupPart* const full = p.Secret(name.c_str());
            if (pass == 1 ? !Backup_FindPart(f.clear, name.c_str()) : true) p.File(name, full ? full->data : list[i].data);
        }
    }
    if (p.ok && pairing) {
        p.Bonds();
        p.Calibration();
        const BackupPart* const a = p.Secret(kAdapterPart);
        if (a && KnownMac(a->data) && KnownMac(adapterMac) && !SameNoCase(a->data, adapterMac)) out.warn |= BKW_ADAPTER;
    }
    return p.ok;
}
