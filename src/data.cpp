// Settings, emulator detection and the game library.
#include "app.h"
#include "content.h"
#include "lang.h"
#include "nsw.h"
#include "nupnx.h"
#include "padcfg.h"
#include "padwish.h"
#include "ryucfg.h"
#include "yuzucfg.h"
#include <bcrypt.h>
#include <wincrypt.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <list>
#include <mutex>
#include <set>
#include <thread>
#ifndef _WIN32
#include <cerrno>
#include <signal.h>
#include <unistd.h>
#endif

Config cfg;

// The program names differ by system: Windows builds end in .exe, the Linux
// and macOS ones have bare names.
#ifdef _WIN32
#define EXE(name) L##name L".exe"
#else
#define EXE(name) L##name
#endif
#if defined(__ANDROID__)
// [android] On Android the emulators are apps. `exes` lists the package names
// an emulator is published under (its build flavours); it counts as found when
// one of them is installed, and cfg.emulators holds that package name where
// the desktop builds hold a program path. The package manager is asked, and
// the activity each one is started through is kept, in
// port/android/main_android.cpp. NSW-Home keeps one private copy of the
// console keys whatever the emulator, hence the same dataDir and keysSub for
// all. Their family is 'a': an app, whose settings, users, firmware and window
// are its own and out of reach (see NoFiles below).
const std::vector<EmuDef> kEmus = {
    {"eden", L"Eden",
     {L"dev.eden.eden_emulator", L"dev.legacy.eden_emulator", L"dev.eden.eden_emulator.nightly",
      L"dev.legacy.eden_emulator.nightly", L"dev.eden.eden_nightly", L"com.miHoYo.Yuanshen", L"com.miHoYo.Yuanshen.nightly"},
     L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"suyu", L"Suyu", {L"org.suyu.suyu_emu", L"org.suyu.suyu_legacy", L"com.miHoYo.Yuanshen"}, L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"lemon", L"Lemon",
     {L"dev.lemon.lemon_emulator", L"dev.lemon.lemon_emulator.lite", L"dev.legacy.lemon_emulator", L"com.antutu.ABenchMark",
      L"com.miHoYo.Yuanshen"},
     L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"kenjinx", L"Kenji-NX", {L"org.kenjinx.android", L"com.garena.game.codm"}, L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"citron", L"Citron", {L"org.citron.citron_emu", L"org.citron.citron_emu.ea"}, L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"sudachi", L"Sudachi", {L"org.sudachi.sudachi_emu", L"org.sudachi.sudachi_emu.ea"}, L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"yuzu", L"yuzu", {L"org.yuzu.yuzu_emu", L"org.yuzu.yuzu_emu.ea"}, L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"skyline", L"Skyline", {L"skyline.emu"}, L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
    {"strato", L"Strato", {L"org.stratoemu.strato", L"org.stratoemu.strato.dev"}, L"", L"nswhome", L"keys", nullptr, nullptr, 'a'},
};
#else
// Three programs are called Ryujinx: the forks have no file name of their own
// and are told apart by what is inside the file (IdentifyExe), so they list
// none here. Citron Neo runs under Citron's name and folder, Torzu under yuzu's.
// Lichii (github.com/zortos293/Lichii) is built from Eden's tree: program
// "lichii", data in "user" beside it or in a folder called "lichii", the same
// command line, settings file and account file (its src/common/fs/fs_paths.h,
// src/core/launch_params.cpp). It is last so that the order in which a first
// search prefers the others stays as it was.
// Eglantine (github.com/Eglantine-Community/Eglantine), which Lichii builds on,
// is Eden's tree as well: program "eglantine" (src/yuzu/CMakeLists.txt), data in
// "user" beside it or in a folder called "eglantine", -f, -g <file> and -u <user>
// (the same two files), qt-config.ini with external_content_dirs
// (src/qt_common/config/qt_config.cpp). After Lichii, for the same reason.
#define RYU_FORK L"--hide-updates --fullscreen %s", L"Ryujinx", L"system", L"--profile %s ", L"NativeWindow", 'r'
#define YUZU(dir) L"-f -g %s", L##dir, L"keys", nullptr, L">Qt", 'y'
const std::vector<EmuDef> kEmus = {
    {"ryujinx", L"Ryujinx", {EXE("Ryujinx"), EXE("Ryujinx.Ava")}, L"--fullscreen %s", L"Ryujinx", L"system", L"--profile %s ", L"NativeWindow", 'r'},
    {"ryubing", L"Ryubing", {}, RYU_FORK},
    {"kenjinx", L"Kenji-NX", {}, RYU_FORK},
    {"eden", L"Eden", {EXE("eden")}, YUZU("eden")},
    // -gamer: Suyu 0.1.4 otherwise opens a window asking which of its three
    // interface modes to use, at every start until it has been answered once
    // (src/suyu/main.cpp; the answer is kept in the registry, not in its folder).
    {"suyu", L"Suyu", {EXE("suyu")}, L"-gamer -f -g %s", L"suyu", L"keys", nullptr, L">Qt", 'y'},
    {"citron", L"Citron", {EXE("citron")}, YUZU("citron")},
    {"sudachi", L"Sudachi", {EXE("sudachi")}, YUZU("sudachi")},
    {"yuzu", L"yuzu", {EXE("yuzu")}, YUZU("yuzu")},
    {"lichii", L"Lichii", {EXE("lichii")}, YUZU("lichii")},
    {"eglantine", L"Eglantine", {EXE("eglantine")}, YUZU("eglantine")},
};
#undef RYU_FORK
#undef YUZU
#endif
#undef EXE

// ---- installs ------------------------------------------------------------------
//
// The table says what kinds of emulator there are. What the user has are
// installs: programs, each with an id, a name and a path (cfg.emulators, id ->
// path). The first install of a kind has the kind's own id ("eden") and name.
// Any further one is made here at run time:
//   "<kind>.<n>"  (n from 2) another install of a known emulator: a copy of the
//                 kind's row under its own id and name ("eden.2", "Eden (nightly)");
//   "custom.<n>"  a program the table does not know, added by hand as based on
//                 yuzu or on Ryujinx: a copy of that row, which gives it the
//                 command line, the layout of the data folder and the settings
//                 file. Based on yuzu, its folder in the user's profile is
//                 called `dir`; `data` is a data folder chosen by hand.
// FindEmu resolves both, so everything keyed by an emulator id (the default,
// a game's own emulator, who a user is in it) works for them unchanged.
// An id is never 16 characters long (the test states take such a word for a
// title id) and never changes once given.

namespace {

struct EmuInstall {
    std::string id, base;
    bool custom = false;
    bool gone = false; // removed: entries stay, because `def` may still be pointed at
    std::wstring dir, data;
    EmuDef def;
};
std::list<EmuInstall> installs;
// The search for games asks for the emulators' folders from its own thread
// while the menu may be adding an install: the list is walked and grown under this.
std::mutex installsLock;
// The names installs go by: every run-time install has one; an install with a
// kind's own id only when it was renamed.
std::map<std::string, std::wstring> emuNames;
// What `def.label` of a run-time install points at; a rename adds one.
std::list<std::wstring> emuLabels;

const EmuDef* TableEmu(const std::string& id) {
    for (const auto& e : kEmus)
        if (id == e.id) return &e;
    return nullptr;
}

EmuInstall* InstallOf(const std::string& id) {
    std::lock_guard<std::mutex> hold(installsLock);
    for (auto& in : installs)
        if (!in.gone && in.id == id) return &in;
    return nullptr;
}

// The number after the last '.' of an install's id (0 when there is none).
int InstallNumber(const std::string& id) {
    const size_t dot = id.rfind('.');
    return dot == std::string::npos ? 0 : atoi(id.c_str() + dot + 1);
}

void SetInstallName(EmuInstall& in, const std::wstring& name) {
    emuNames[in.id] = name;
    emuLabels.push_back(name);
    in.def.label = emuLabels.back().c_str();
}

EmuInstall& NewInstall(const std::string& id, const EmuDef& base, bool custom, const std::wstring& name,
                       const std::wstring& dir, const std::wstring& data) {
    // Made whole first, then put in the list: nobody sees it half filled in.
    std::list<EmuInstall> one(1);
    EmuInstall& in = one.back();
    in.id = id;
    in.base = base.id;
    in.custom = custom;
    in.dir = dir;
    in.data = data;
    in.def = base;
    in.def.id = in.id.c_str();
    in.def.exes.clear(); // found by being pointed at, never by its file's name
    if (custom && base.family == 'y' && !in.dir.empty()) in.def.dataDir = in.dir.c_str();
    SetInstallName(in, name.empty() ? std::wstring(base.label) : name);
    std::lock_guard<std::mutex> hold(installsLock);
    installs.splice(installs.end(), one);
    return in;
}

#if !defined(__ANDROID__)
// What an install's id may be made of: it is a key of the configuration and,
// in a test run, a folder's name.
bool InstallIdOk(const std::string& id) {
    if (id.empty() || id.size() > 40 || id.size() == 16) return false;
    for (char c : id)
        if (!(isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_')) return false;
    return id.find('.') != std::string::npos;
}
#endif

// The ids version 0.1.0 has in its own table. Its configuration file holds
// only these under "emulators": anything else there (which it would take for
// an emulator it cannot start) is kept under "emuInstalls", which it ignores.
bool OldTableId(const std::string& id) {
#if defined(__ANDROID__)
    return TableEmu(id) != nullptr; // [android] nothing but the table's apps there, as always
#else
    for (const char* old : {"ryujinx", "ryubing", "kenjinx", "eden", "suyu", "citron", "sudachi", "yuzu"})
        if (id == old) return true;
    return false;
#endif
}

} // namespace

const EmuDef* FindEmu(const std::string& id) {
    if (const EmuDef* e = TableEmu(id)) return e;
    const EmuInstall* in = InstallOf(id);
    return in ? &in->def : nullptr;
}

std::vector<const EmuDef*> EmuDefs() {
    std::vector<const EmuDef*> out;
    auto more = [&out](bool custom, const char* base) {
        std::vector<const EmuInstall*> list;
        {
            std::lock_guard<std::mutex> hold(installsLock);
            for (const auto& in : installs)
                if (!in.gone && in.custom == custom && (custom || in.base == base)) list.push_back(&in);
        }
        std::sort(list.begin(), list.end(),
                  [](const EmuInstall* a, const EmuInstall* b) { return InstallNumber(a->id) < InstallNumber(b->id); });
        for (const EmuInstall* in : list) out.push_back(&in->def);
    };
    for (const auto& e : kEmus) {
        out.push_back(&e);
        more(false, e.id);
    }
    more(true, "");
    return out;
}

std::string EmuKind(const std::string& id) {
    const EmuInstall* in = InstallOf(id);
    return in ? in->base : id;
}

bool EmuIsCustom(const std::string& id) {
    const EmuInstall* in = InstallOf(id);
    return in && in->custom;
}

std::wstring EmuName(const std::string& id) {
    auto it = emuNames.find(id);
    if (it != emuNames.end()) {
        lang::Name(it->second); // made for an install or typed by the user: not the menu's wording
        return it->second;
    }
    const EmuDef* e = FindEmu(id);
    return e ? std::wstring(e->label) : std::wstring();
}

std::vector<std::string> ConfiguredEmus() {
    std::vector<std::string> ids;
    for (const auto& kv : cfg.emulators) ids.push_back(kv.first);
    std::stable_sort(ids.begin(), ids.end(), [](const std::string& a, const std::string& b) {
        const bool ca = EmuIsCustom(a), cb = EmuIsCustom(b);
        if (ca != cb) return cb;
        const std::string ka = ca ? std::string() : EmuKind(a), kb = cb ? std::string() : EmuKind(b);
        if (ka != kb) return ka < kb;
        return InstallNumber(a) < InstallNumber(b);
    });
    return ids;
}

std::string FallbackEmu() {
    for (const EmuDef* d : EmuDefs())
        if (cfg.emulators.count(d->id)) return d->id;
    // (An id nothing answers to, from a file edited by hand: a start says so.)
    return cfg.emulators.empty() ? std::string() : cfg.emulators.begin()->first;
}

// Which emulators open compressed dumps (.nsz, .xcz). The one place that says so.
// `blocks`: a file compressed by blocks (what nsz writes for an .xcz, and for an
// .nsz with -B); `solid`: one zstd stream (what it writes for an .nsz otherwise).
// 1 yes, 0 no, -1 not known. Read from each project's sources in November 2026:
//   Lichii   opens both (src/core/loader/loader.cpp, nsp.cpp; solid ones since
//            build-228, 2026-11-15, commit 108b3473a9; block ones before that).
//   Eden     block ones only, and only in builds after 2026-10-26 (commit
//            58968bd127, "Support block-compressed NSZ and XCZ"; its
//            crypto/ncz_decompressor.h: "Solid NCZ is not supported"). The stable
//            0.2.1 opens neither, and a build's age cannot be told here: unknown.
//   Ryujinx, Ryubing, Kenji-NX   no: a start chooses by extension, .xci, .nsp or
//            .pfs0, anything else is taken for homebrew (Ryubing
//            src/Ryujinx/Systems/AppHost.cs, Kenji-NX src/Ryujinx/AppHost.cs).
//   Suyu, yuzu (and Torzu, which runs under yuzu's name)   no: loader.cpp knows
//            nro, nso, nca, xci, nsp and kip, and submission_package.cpp opens
//            "<id>.nca" only.
//   Citron, Sudachi   not listed: their own trees could not be read (copies of
//            them have no such loader, users report that Citron opens block ones).
//   Eglantine   block ones only (its crypto/ncz_decompressor.h, the same words as Eden's).
// An emulator not listed, a program added by hand and every Android app: not
// known. A wrong "no" keeps a game from starting, a wrong "yes" or "not known"
// only lets the emulator fail by itself: when in doubt, leave it out.
//
// The same table says who opens the two containers of decrypted dumps (nupnx.h;
// Game::packed 3 and 4). `nup`: a .nup file; `nx`: an .nx one. Read from the
// sources on 2026-11-29:
//   Lichii      both (src/core/loader/loader.cpp: FileType::NUP and FileType::NX,
//               told by the file's content; nup.cpp, nx.cpp).
//   Eglantine   .nup only (its loader.cpp has FileType::NUP and no NX; there is no
//               nx.cpp in its tree).
//   Eden        neither (loader.cpp on master: nro, nso, nca, xci, xcz, nsp, nsz, kip).
//   Ryujinx, Ryubing, Kenji-NX, Suyu, yuzu   neither, for the reasons above: a
//               start by extension, and a fixed list of loaders in projects older
//               than both formats. (Their sources could not be fetched again that
//               day: this rests on what was read for the compressed dumps.)
//   Citron, Sudachi   not listed: not known.
//
// And who opens an unpacked game (Game::packed 5 to 8, kLooseExefs...), given as
// EmuLaunchArgs gives it: the yuzu family "-g <folder>\main", the Ryujinx family
// the folder that holds main; a folder of NCAs by its program NCA, which both
// families open by itself (they open .nca files). Read on 2026-11-29:
//   Eden        src/core/core.cpp opens <folder>/main for a folder; loader.cpp takes a
//               file called "main" for a "deconstructed ROM directory", whose loader
//               (deconstructed_rom_directory.cpp) needs main.npdm beside it and loads
//               the code only: it never gives a RomFS (its ReadRomFS returns
//               ErrorNoRomFS). A game with one does not start there, file or folder.
//   Ryubing (Ryujinx, Kenji-NX the same code)   AppHost.cs: a folder is "unpacked
//               content", the code from the folder and the RomFS from the first *.istorage
//               or *.romfs file in it; a romfs\ folder is not looked at.
//   Lichii, Eglantine, Suyu, yuzu   code only and NCAs: the same loaders as Eden's (or older
//               ones); whether they find a RomFS file is not known (an older yuzu looked for
//               a .romfs file; not read again): not known.
namespace {
const struct {
    const char* kind;
    int blocks, solid, nup, nx;
    int exefs, romfsFile, romfsDir, ncas;
} kPackedSupport[] = {
    {"lichii", 1, 1, 1, 1, 1, -1, -1, 1},  {"eglantine", 1, 0, 1, 0, 1, -1, -1, 1}, {"eden", -1, 0, 0, 0, 1, 0, 0, 1},
    {"ryujinx", 0, 0, 0, 0, 1, 1, 0, 1},   {"ryubing", 0, 0, 0, 0, 1, 1, 0, 1},     {"kenjinx", 0, 0, 0, 0, 1, 1, 0, 1},
    {"suyu", 0, 0, 0, 0, 1, -1, -1, 1},    {"yuzu", 0, 0, 0, 0, 1, -1, -1, 1},
};
} // namespace

int EmuOpensPacked(const std::string& id, int packed) {
    if (packed == 0) return 1;
    const EmuDef* e = FindEmu(id);
    if (!e || e->family == 'a' || EmuIsCustom(id)) return -1;
    const std::string kind = EmuKind(id);
    for (const auto& p : kPackedSupport) {
        if (kind != p.kind) continue;
        switch (packed) {
        case nupnx::kNx: return p.nx;
        case nupnx::kNup: return p.nup;
        case 2: return p.solid;
        case kLooseExefs: return p.exefs;
        case kLooseRomfsFile: return p.romfsFile;
        case kLooseRomfsDir: return p.romfsDir;
        case kLooseNcas: return p.ncas;
        default: return p.blocks;
        }
    }
    return -1;
}

std::wstring PackedOpeners(int packed) {
    std::wstring names;
    for (const auto& e : kEmus)
        if (e.family != 'a' && EmuOpensPacked(e.id, packed) == 1) names += (names.empty() ? L"" : L", ") + std::wstring(e.label);
    return names;
}

bool EmuKindConfigured(const std::string& kind) {
    for (const auto& kv : cfg.emulators)
        if (!EmuIsCustom(kv.first) && EmuKind(kv.first) == kind) return true;
    return false;
}

std::wstring Widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// ---- minimal JSON ---------------------------------------------------------

namespace {

struct Json {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json* get(const char* key) const {
        for (const auto& kv : obj)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    std::string s(const char* key, const std::string& def = {}) const {
        const Json* j = get(key);
        return j && j->type == Str ? j->str : def;
    }
    bool boolean(const char* key, bool def) const {
        const Json* j = get(key);
        return j && j->type == Bool ? j->b : def;
    }
    double number(const char* key, double def) const {
        const Json* j = get(key);
        return j && j->type == Num ? j->num : def;
    }
};

struct Parser {
    const char* p;
    const char* end;
    bool ok = true;

    void ws() {
        while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++;
    }
    static void utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    unsigned hex4() {
        unsigned v = 0;
        for (int i = 0; i < 4 && p < end; i++, p++) {
            char c = *p;
            v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : 0);
        }
        return v;
    }
    std::string string() {
        std::string out;
        p++; // opening quote
        while (p < end && *p != '"') {
            if (*p != '\\') {
                out += *p++;
                continue;
            }
            if (++p >= end) break;
            char c = *p++;
            switch (c) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                unsigned cp = hex4();
                if (cp >= 0xD800 && cp < 0xDC00 && p + 1 < end && p[0] == '\\' && p[1] == 'u') {
                    p += 2;
                    unsigned lo = hex4();
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8(out, cp);
                break;
            }
            default: out += c;
            }
        }
        if (p < end) p++;
        else ok = false;
        return out;
    }
    Json value(int depth = 0) {
        Json j;
        ws();
        if (p >= end || depth > 64) {
            ok = false;
            return j;
        }
        if (*p == '{') {
            j.type = Json::Obj;
            p++;
            ws();
            while (ok && p < end && *p != '}') {
                ws();
                if (*p != '"') { ok = false; break; }
                std::string k = string();
                ws();
                if (p >= end || *p != ':') { ok = false; break; }
                p++;
                j.obj.emplace_back(std::move(k), value(depth + 1));
                ws();
                if (p < end && *p == ',') p++;
                ws();
            }
            if (p < end) p++;
        } else if (*p == '[') {
            j.type = Json::Arr;
            p++;
            ws();
            while (ok && p < end && *p != ']') {
                j.arr.push_back(value(depth + 1));
                ws();
                if (p < end && *p == ',') p++;
                ws();
            }
            if (p < end) p++;
        } else if (*p == '"') {
            j.type = Json::Str;
            j.str = string();
        } else if (!strncmp(p, "true", (std::min)(static_cast<size_t>(4), static_cast<size_t>(end - p)))) {
            j.type = Json::Bool; j.b = true; p += 4;
        } else if (!strncmp(p, "false", (std::min)(static_cast<size_t>(5), static_cast<size_t>(end - p)))) {
            j.type = Json::Bool; p += 5;
        } else if (!strncmp(p, "null", (std::min)(static_cast<size_t>(4), static_cast<size_t>(end - p)))) {
            p += 4;
        } else {
            char* e = nullptr;
            j.type = Json::Num;
            j.num = strtod(p, &e);
            if (e == p) ok = false;
            p = e;
        }
        return j;
    }
};

bool ReadAll(const std::wstring& path, std::string& out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") || !f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? n : 0);
    size_t got = n > 0 ? fread(out.data(), 1, n, f) : 0;
    fclose(f);
    out.resize(got);
    return true;
}

bool WriteAll(const std::wstring& path, const void* data, size_t n) {
    // Write to a temp file first so a crash never leaves a half-written file.
    std::wstring tmp = path + L".tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmp.c_str(), L"wb") || !f) return false;
    bool ok = fwrite(data, 1, n, f) == n;
    fclose(f);
    return ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

bool LoadJson(const std::wstring& path, Json& out) {
    std::string text;
    if (!ReadAll(path, text)) return false;
    const char* p = text.data();
    const char* end = p + text.size();
    if (text.size() >= 3 && !memcmp(p, "\xEF\xBB\xBF", 3)) p += 3;
    Parser ps{p, end};
    out = ps.value();
    return ps.ok;
}

std::string Quote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c == '\n') o += "\\n";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += static_cast<char>(c);
    }
    return o + "\"";
}
std::string Quote(const std::wstring& s) { return Quote(Narrow(s)); }

bool Exists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring Env(const wchar_t* name) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(name, buf, ARRAYSIZE(buf));
    if (n > 0 && n < ARRAYSIZE(buf)) return std::wstring(buf, n);
    // The program's former name, DOCKSIDE_* (historical name): scripts and
    // shells that still set the old variables must keep pointing it where they
    // mean, or a test run would read and write the real data folder.
    static const wchar_t kNew[] = L"NSWHOME_";
    if (!wcsncmp(name, kNew, ARRAYSIZE(kNew) - 1)) {
        const std::wstring old = std::wstring(L"DOCKSIDE_") + (name + ARRAYSIZE(kNew) - 1); // historical name
        n = GetEnvironmentVariableW(old.c_str(), buf, ARRAYSIZE(buf));
        if (n > 0 && n < ARRAYSIZE(buf)) return std::wstring(buf, n);
    }
    return std::wstring();
}

std::wstring Parent(const std::wstring& p) {
    size_t i = p.find_last_of(L"\\/");
    return i == std::wstring::npos ? std::wstring() : p.substr(0, i);
}

std::wstring Lower(std::wstring s) {
    CharLowerBuffW(s.data(), static_cast<DWORD>(s.size()));
    return s;
}

bool EndsWithI(const std::wstring& s, const wchar_t* suffix) {
    size_t n = wcslen(suffix);
    return s.size() >= n && _wcsicmp(s.c_str() + s.size() - n, suffix) == 0;
}

struct DirEntry {
    std::wstring name;
    bool dir;
    uint64_t size;
    uint64_t mtime;
};

std::vector<DirEntry> ListDir(const std::wstring& dir) {
    std::vector<DirEntry> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        out.push_back({fd.cFileName, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
                       (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow,
                       (static_cast<uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32) |
                           fd.ftLastWriteTime.dwLowDateTime});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

// Where an emulator keeps its keys, firmware, profiles and saves. A portable
// install keeps them beside its executable ("portable" for Ryujinx, "user"
// for the yuzu family) and never looks in %APPDATA%, so neither may we.
// The folder of the user's profile in which emulators of that family make
// their own.
std::wstring ProfileFolder(char family) {
    // NSWHOME_EMUDATA stands in for %APPDATA% so that test runs can write
    // profiles and keys without touching the real emulators' folders.
    std::wstring base = Env(L"NSWHOME_EMUDATA");
#if defined(__linux__)
    // On Linux only Ryujinx lives in ~/.config; the yuzu family keeps its keys
    // and screenshots under ~/.local/share/<name>.
    if (base.empty() && family != 'r') return Env(L"LOCALAPPDATA");
#else
    (void)family;
#endif
    return base.empty() ? Env(L"APPDATA") : base;
}

std::wstring EmuDataDir(const EmuDef& e) {
    auto it = cfg.emulators.find(e.id);
    if (it != cfg.emulators.end()) {
        std::wstring beside = Parent(it->second) + (e.family == 'r' ? L"\\portable" : L"\\user");
        if (Exists(beside)) return beside;
    }
    // A program added by hand whose data folder was pointed at.
    if (const EmuInstall* in = InstallOf(e.id))
        if (!in->data.empty() && Exists(in->data)) return in->data;
    return ProfileFolder(e.family) + L"\\" + e.dataDir;
}

// The emulator keeps its data beside its program, shared with nothing else.
bool OwnFolder(const EmuDef& e) {
    auto it = cfg.emulators.find(e.id);
    return it != cfg.emulators.end() && Exists(Parent(it->second) + (e.family == 'r' ? L"\\portable" : L"\\user"));
}

// Where NSW-Home writes into an emulator's data (profiles, keys, firmware) and
// reads its profiles and settings back. A test run (NSWHOME_DATA set) must
// never touch a real emulator's files, so there this is <data>\<emulator id>,
// which only exists when a copy has been put there (NSWHOME_EMUDATA, a
// stand-in for the emulators' shared folders, is already safe and wins).
// NSWHOME_LIVE lifts that for emulators with a folder of their own: the
// launch test needs NSW-Home to prepare those for real.
std::wstring EmuFiles(const EmuDef& e) {
    std::wstring test = Env(L"NSWHOME_DATA");
    if (!test.empty() && Env(L"NSWHOME_EMUDATA").empty() && !(OwnFolder(e) && !Env(L"NSWHOME_LIVE").empty()))
        return test + L"\\" + Widen(e.id);
    return EmuDataDir(e);
}

// The emulator games start with; failing that any configured one.
const EmuDef& MainEmu() {
    const EmuDef* e = FindEmu(cfg.defaultEmu);
    if (e && cfg.emulators.count(e->id)) return *e;
    e = FindEmu(FallbackEmu());
    return e ? *e : kEmus[0];
}

// The same, for what only the Ryujinx family has (its game list's folders and
// play times): the main emulator when it is one of them.
const EmuDef& RyuEmu() {
    const EmuDef& m = MainEmu();
    if (m.family == 'r') return m;
    for (const EmuDef* d : EmuDefs())
        if (d->family == 'r' && cfg.emulators.count(d->id)) return *d;
    return kEmus[0];
}

// [android] An emulator that is an installed app has no files NSW-Home can
// read or write: nothing of its to import users from, mirror users into,
// prepare before a start or place a window for. (Its dataDir is NSW-Home's own
// private folder, which holds the copy of the console keys and nothing else.)
bool NoFiles(const EmuDef& e) {
    return e.family == 'a';
}

std::wstring FirmwareIn(const std::wstring& dataDir, const EmuDef& e) {
    return dataDir + (e.family == 'r' ? L"\\bis\\system\\Contents\\registered" : L"\\nand\\system\\Contents\\registered");
}

// ---- which emulator a program is ---------------------------------------------

std::string Utf16(const char* s) {
    std::string o;
    for (; *s; s++) {
        o += *s;
        o += '\0';
    }
    return o;
}

struct Ident {
    std::string id; // empty: not a known emulator
    std::wstring version;
};

// Ryujinx, Ryubing and Kenji-NX ship the same file name with the same product
// name and description in its version block; what differs is the version
// number (1.1.x, 1.2/1.3.x, 2.x) and the address of the project each build
// carries for its "about" and update pages. The address is the surer of the
// two, so it decides, and the number only when no address is found.
Ident IdentifyExe(const std::wstring& exe) {
    static std::map<std::wstring, Ident> cache;
    const std::wstring name = exe.substr(exe.find_last_of(L"\\/") + 1);
    const EmuDef* def = nullptr;
    for (const auto& e : kEmus)
        for (auto n : e.exes)
            if (!def && !_wcsicmp(name.c_str(), n)) def = &e;
    if (!def) return {};
    Ident out{def->id, {}};
    if (def->family != 'r') return out;

    // The file is 60-70 MB: read it once per build of it.
    std::wstring key = Lower(exe);
    for (const auto& e : ListDir(Parent(exe)))
        if (!e.dir && !_wcsicmp(e.name.c_str(), name.c_str()))
            key += L"|" + std::to_wstring(e.size) + L"|" + std::to_wstring(e.mtime);
    auto hit = cache.find(key);
    if (hit != cache.end()) return hit->second;

    std::string bin;
    if (!ReadAll(exe, bin)) return out;
    int major = 0, minor = 0;
    // The program's own version block is in its resource section; the same
    // words occur again in every library packed into the file, so the section
    // is located from the file's headers first.
    auto u16 = [&](size_t o) {
        return o + 2 <= bin.size() ? static_cast<unsigned char>(bin[o]) | static_cast<unsigned char>(bin[o + 1]) << 8 : 0;
    };
    auto u32 = [&](size_t o) { return static_cast<size_t>(u16(o)) | static_cast<size_t>(u16(o + 2)) << 16; };
    size_t from = bin.size(), to = bin.size();
    const size_t pe = u32(0x3C), opt = pe + 24;
    if (u32(pe) == 0x4550) { // "PE\0\0"
        const size_t dirs = opt + (u16(opt) == 0x20B ? 112 : 96); // 64-bit or 32-bit header
        const size_t rva = u32(dirs + 16), size = u32(dirs + 20);  // third entry: resources
        for (int i = 0; i < u16(pe + 6); i++) {
            const size_t s = opt + u16(pe + 20) + static_cast<size_t>(i) * 40;
            const size_t va = u32(s + 12), raw = u32(s + 16), ptr = u32(s + 20);
            if (size == 0 || rva < va || rva >= va + raw) continue;
            // Resource tree: type 16 (version) -> its first name -> its first
            // language -> where the block is. (The section also holds another
            // program's version text as plain data, so a search of the whole
            // section finds the wrong one.)
            const size_t base = ptr + (rva - va);
            auto child = [&](size_t dir, int wantId) -> size_t {
                const int n = u16(dir + 12) + u16(dir + 14);
                for (int k = 0; k < n && k < 4096; k++)
                    if (wantId < 0 || u32(dir + 16 + 8 * static_cast<size_t>(k)) == static_cast<size_t>(wantId))
                        return base + (u32(dir + 20 + 8 * static_cast<size_t>(k)) & 0x7FFFFFFF);
                return 0;
            };
            size_t entry = child(base, 16);
            if (entry) entry = child(entry, -1);
            if (entry) entry = child(entry, -1);
            if (entry && u32(entry) >= va) {
                from = ptr + (u32(entry) - va);
                to = (std::min)(from + u32(entry + 4), bin.size());
            }
        }
    }
    size_t at = from < to ? bin.find(Utf16("ProductVersion"), from) : std::string::npos;
    if (at != std::string::npos && at < to) {
        at += 28;
        while (at + 1 < bin.size() && !bin[at] && !bin[at + 1]) at += 2; // terminator and padding
        for (; at + 1 < bin.size() && !bin[at + 1] && (isdigit(static_cast<unsigned char>(bin[at])) || bin[at] == '.'); at += 2)
            out.version += static_cast<wchar_t>(bin[at]);
        swscanf_s(out.version.c_str(), L"%d.%d", &major, &minor);
    }
    if (bin.find(Utf16("kenji-nx/ryujinx")) != std::string::npos) out.id = "kenjinx";
    else if (bin.find(Utf16("ryubing/ryujinx")) != std::string::npos) out.id = "ryubing";
    else if (major >= 2) out.id = "kenjinx";
    else if (major == 1 && minor >= 2) out.id = "ryubing";
    cache[key] = out;
    return out;
}

// Every program under `root` that carries an emulator's name. Releases unpack
// into a folder of their own, often with a version folder inside and another
// inside that, so a folder named after an emulator is looked into further
// than the search would otherwise go.
void FindExes(const std::wstring& root, int depth, std::vector<std::wstring>& out) {
    for (const auto& e : ListDir(root)) {
        if (!e.dir) {
            bool known = false;
            for (const auto& d : kEmus)
                for (auto n : d.exes) known = known || !_wcsicmp(e.name.c_str(), n);
            if (known) out.push_back(root + L"\\" + e.name);
            continue;
        }
        if (e.name[0] == L'.' || e.name == L"node_modules") continue;
        int d = depth - 1;
        const std::wstring low = Lower(e.name);
        for (const wchar_t* hint : {L"ryu", L"kenji", L"eden", L"suyu", L"citron", L"sudachi", L"yuzu", L"torzu", L"lichii", L"eglantine", L"emul"})
            if (low.find(hint) != std::wstring::npos) d = (std::max)(d, 2);
        if (d >= 0) FindExes(root + L"\\" + e.name, d, out);
    }
}

// Emulators tend to live near the ROM folder or in the usual app folders, so
// those are searched instead of the whole disk.
void DetectEmulators() {
#if defined(__ANDROID__)
    // [android] Apps are not found by walking folders: the package manager is
    // asked instead (RefreshEmulators in port/android/main_android.cpp).
    return;
#elif defined(__APPLE__)
    // On macOS, FindExes only matches Windows .exe names and walking USERPROFILE
    // (~) triggers TCC permission prompts for Desktop, Documents, Downloads, etc.
    // Native emulators are found by DetectNativeEmulators() in main_sdl.cpp.
    return;
#endif
    std::vector<std::pair<std::wstring, int>> roots;
    for (const auto& dir : cfg.gameDirs) {
        std::wstring cur = dir;
        for (int i = 0; i < 3; i++) {
            cur = Parent(cur);
            if (cur.size() <= 3) break; // drive root: too broad to walk
            roots.push_back({cur, 3});
        }
    }
    roots.push_back({Env(L"LOCALAPPDATA"), 3});
    roots.push_back({Env(L"ProgramFiles"), 2});
    roots.push_back({Env(L"USERPROFILE"), 2});
    for (const auto& r : roots) {
        if (r.first.empty()) continue;
        std::vector<std::wstring> found;
        FindExes(r.first, r.second, found);
        for (const auto& exe : found) {
            // One of each kind, the first found, and never beside one that
            // is configured (under whatever id): copies of old versions left
            // unpacked here and there would fill the list. Further installs
            // of a kind are added by hand.
            const std::string id = IdentifyExe(exe).id;
            if (!id.empty() && !EmuKindConfigured(id)) cfg.emulators[id] = exe;
        }
    }
    // Prefer the first known emulator in table order, not alphabetical order.
    if (cfg.defaultEmu.empty())
        for (const EmuDef* emu : EmuDefs())
            if (cfg.emulators.count(emu->id)) {
                cfg.defaultEmu = emu->id;
                break;
            }
}

// Seeds a fresh install from what Ryujinx already knows: game folders, the
// profile name and its picture.
void SeedGameDirs() {
    Json j;
    if (!LoadJson(EmuDataDir(RyuEmu()) + L"\\Config.json", j)) return;
    if (const Json* dirs = j.get("game_dirs"))
        for (const auto& d : dirs->arr) {
            if (d.type != Json::Str || !Exists(Widen(d.str))) continue;
            bool have = false;
            for (const auto& g : cfg.gameDirs) have = have || !_wcsicmp(g.c_str(), Widen(d.str).c_str());
            if (!have) cfg.gameDirs.push_back(Widen(d.str));
        }
}

void FirstRun() {
    SeedGameDirs();
    DetectEmulators();
    // A portable Ryujinx is only known once it has been found.
    if (cfg.gameDirs.empty()) SeedGameDirs();
}

// ---- users ----------------------------------------------------------------

// The emulator's list of users. The Ryujinx family keeps a JSON file. The yuzu
// family keeps the console's own binary account file (Eden,
// src/core/hle/service/acc/profile_manager.cpp; "avators" is its spelling).
// Under `base`, which is EmuFiles(e) for NSW-Home's own reading and writing
// (a test run never touches the emulator's files) and EmuDataDir(e) for what
// the emulator itself will read.
std::wstring ProfilesIn(const std::wstring& base, const EmuDef& e) {
    return base + (e.family == 'r' ? L"\\system\\Profiles.json"
                                   : L"\\nand\\system\\save\\8000000000000010\\su\\avators\\profiles.dat");
}
std::wstring ProfilesPath(const EmuDef& e) {
    return ProfilesIn(EmuFiles(e), e);
}

// profiles.dat: 0x10 unused bytes, then eight records of 0xC8 bytes:
//   0x00 the user's 16-byte id   0x10 the same again   0x20 a time stamp
//   0x28 the name, 32 bytes of UTF-8 padded with zeros   0x48 0x80 bytes of
//   extra data (zeros are what the emulator itself writes for a new user).
// A record whose id is all zeros is empty; the emulator numbers its users by
// the used records in order, which is the index its -u option takes.
constexpr size_t kYuzuHead = 0x10, kYuzuUser = 0xC8, kYuzuUsers = 8, kYuzuName = 0x28, kYuzuNameLen = 32;
constexpr size_t kYuzuSize = kYuzuHead + kYuzuUsers * kYuzuUser;

// NSW-Home's user id is 32 hex digits; in the yuzu family those are the id's
// 16 bytes in order (what its source calls the raw string).
bool IdBytes(const std::string& id, unsigned char out[16]) {
    if (id.size() != 32) return false;
    for (int i = 0; i < 16; i++) {
        unsigned v = 0;
        if (sscanf_s(id.c_str() + i * 2, "%2x", &v) != 1) return false;
        out[i] = static_cast<unsigned char>(v);
    }
    return true;
}

bool YuzuUsed(const std::string& data, size_t slot) {
    for (size_t i = 0; i < 16; i++)
        if (data[kYuzuHead + slot * kYuzuUser + i]) return true;
    return false;
}

std::string YuzuId(const std::string& data, size_t slot) {
    char hex[33];
    for (int i = 0; i < 16; i++)
        snprintf(hex + i * 2, 3, "%02x", static_cast<unsigned char>(data[kYuzuHead + slot * kYuzuUser + i]));
    return hex;
}

// A user's picture sits beside the list, named by the id written 8-4-4-4-12.
std::wstring YuzuPicture(const std::wstring& profiles, const std::string& id) {
    return Parent(profiles) + L"\\" + Widen(id.substr(0, 8) + "-" + id.substr(8, 4) + "-" + id.substr(12, 4) + "-" +
                                            id.substr(16, 4) + "-" + id.substr(20)) + L".jpg";
}

// Which of the emulator's users (in its own numbering) has this id; -1 if none.
int YuzuUserIndex(const EmuDef& e, const std::string& id) {
    std::string data;
    if (!ReadAll(ProfilesIn(EmuDataDir(e), e), data) || data.size() < kYuzuSize) return -1;
    int index = 0;
    for (size_t slot = 0; slot < kYuzuUsers; slot++) {
        if (!YuzuUsed(data, slot)) continue;
        if (YuzuId(data, slot) == id) return index;
        index++;
    }
    return -1;
}

std::string NewUserId() {
    BYTE raw[16] = {};
    BCryptGenRandom(nullptr, raw, sizeof raw, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    char hex[33];
    for (int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", raw[i]);
    return hex;
}

// A user's friend code: twelve decimal digits from the system's random source,
// made once when the user is made and never changed. No emulator's profile
// carries it; src\friends.cpp derives from it where that user's status is published.
std::string NewFriendCode() {
    BYTE raw[12] = {};
    BCryptGenRandom(nullptr, raw, sizeof raw, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    std::string code;
    // (250 is the largest multiple of ten a byte reaches: bytes past it would favour the low digits.)
    for (BYTE b : raw) code += static_cast<char>('0' + (b < 250 ? b : b - 250) % 10);
    return code;
}

// The ready-made pictures: a disc of one of these colours with the name's
// initial on it. NSW-Home offers only pictures of its own making.
const uint32_t kAvatarPalette[] = {0xE60012, 0x0AB9E6, 0x2DB84B, 0xF5A200, 0x8C46D2, 0xE6468C, 0x1E6EE6, 0x5A5A5A};

bool DefaultAvatar(const User& u, size_t index) {
    // (A user without a nickname gets the disc alone.)
    std::wstring initial = u.name.empty() ? L"" : std::wstring(1, static_cast<wchar_t>(towupper(u.name[0])));
    return gfx::MakeAvatar(L"", gfx::rgb(kAvatarPalette[index % ARRAYSIZE(kAvatarPalette)]), initial,
                           AvatarPath(u.id));
}

// ---- which of an emulator's profiles a user is --------------------------------
//
// The rule. An NSW-Home user has an id of its own; play time and the picture
// are kept under it. In each emulator the user is exactly one profile:
//   - the one named in user.emu[<emulator id>], when there is such an entry: a
//     profile the emulator already had, which the user stands for. NSW-Home
//     never writes to such a profile: its name, its picture and its saves stay
//     the emulator's, whatever the user is called here (and a user may have
//     no name at all);
//   - otherwise the profile whose id is the user's own. That one is NSW-Home's
//     to keep: it is made when missing (named after the user, or plainly
//     "Jugador" for a user without a name, since an emulator's profile needs
//     one) and follows the user's nickname and picture; while the user has no
//     name, the name it already has is kept.
// Entries are made in three ways only: for the first user, when the
// configuration is made from nothing or an emulator is added (LinkFirstUser:
// the profile that emulator was last used with, so the saves made before
// NSW-Home stay where the player finds them), by AdoptProfile, which is
// how an emulator's other profiles become users, and by LinkUserProfile, which
// points a user there already at one of them (or back at the user's own): when
// asked for, never by themselves. No two users are the same profile of an
// emulator. Users of an install older than this rule have no entries and go
// on being the profile with their own id, kept up to date as before.
// A profile no user is, is left exactly as it is; so is an entry's profile
// when its user is removed here.

const std::string& ProfileOf(const User& u, const EmuDef& e) {
    auto it = u.emu.find(e.id);
    return it == u.emu.end() ? u.id : it->second;
}

bool Adopted(const User& u, const EmuDef& e) {
    return u.emu.count(e.id) != 0;
}

// The configured emulators that keep their profiles in the file `e` does
// (Ryujinx and a fork of it on one data folder), `e` among them.
std::vector<const EmuDef*> SameProfiles(const EmuDef& e) {
    std::vector<const EmuDef*> out;
    const std::wstring path = ProfilesPath(e);
    for (const EmuDef* o : EmuDefs())
        if (!strcmp(o->id, e.id) || (cfg.emulators.count(o->id) && !_wcsicmp(ProfilesPath(*o).c_str(), path.c_str())))
            out.push_back(o);
    return out;
}

// The id every Ryujinx's first profile has, and the first user here.
const char kStockUserId[] = "00000000000000010000000000000000";

// Whether that profile of `e` is a user's (other than the one at `except`):
// a user is that profile there, or it has a user's own id. The second is the
// record NSW-Home made for a user who now stands for another profile there:
// it is still that user's, to go back to, with the saves made as it. Only the
// stock id is not kept so: the profile every Ryujinx starts with has it, and
// is the emulator's, free while the first user stands for another one. (The
// same id in another emulator's list is another profile.)
bool ProfileTaken(const std::string& id, const EmuDef& e, int except = -1) {
    for (size_t i = 0; i < cfg.users.size(); i++) {
        if (static_cast<int>(i) == except) continue;
        if (cfg.users[i].id == id && id != kStockUserId) return true;
        for (const EmuDef* o : SameProfiles(e))
            if (ProfileOf(cfg.users[i], *o) == id) return true;
    }
    return false;
}

std::string FromBase64(const std::string& text) {
    DWORD len = 0;
    if (text.empty() || !CryptStringToBinaryA(text.c_str(), static_cast<DWORD>(text.size()), CRYPT_STRING_BASE64, nullptr,
                                              &len, nullptr, nullptr))
        return {};
    std::string bin(len, 0);
    if (!CryptStringToBinaryA(text.c_str(), static_cast<DWORD>(text.size()), CRYPT_STRING_BASE64,
                              reinterpret_cast<BYTE*>(bin.data()), &len, nullptr, nullptr))
        return {};
    bin.resize(len);
    return bin;
}

struct EmuProfile {
    std::string id;
    std::wstring name;
    std::string picture; // the image file's bytes, when asked for and there is one
};

// The emulator's own list, in its order, from the files under `base` (see
// ProfilesIn). `current`: which of them it was last used with (the Ryujinx
// family records the profile, the yuzu family a position in its settings).
std::vector<EmuProfile> ReadProfiles(const EmuDef& e, const std::wstring& base, int* current = nullptr,
                                     bool pictures = false) {
    std::vector<EmuProfile> out;
    if (current) *current = 0;
    if (NoFiles(e)) return out; // [android]
    const std::wstring path = ProfilesIn(base, e);
    if (e.family != 'r') {
        std::string data, ini;
        if (!ReadAll(path, data) || data.size() < kYuzuSize) return out;
        for (size_t slot = 0; slot < kYuzuUsers; slot++) {
            if (!YuzuUsed(data, slot)) continue;
            const char* name = data.data() + kYuzuHead + slot * kYuzuUser + kYuzuName;
            EmuProfile p{YuzuId(data, slot), Widen(std::string(name, strnlen(name, kYuzuNameLen))), {}};
            if (pictures) ReadAll(YuzuPicture(path, p.id), p.picture);
            out.push_back(std::move(p));
        }
        size_t at = ReadAll(base + L"\\config\\qt-config.ini", ini) ? ini.find("\ncurrent_user=") : std::string::npos;
        const int index = at == std::string::npos ? 0 : atoi(ini.c_str() + at + 14);
        if (current && index > 0 && index < static_cast<int>(out.size())) *current = index;
        return out;
    }
    Json prof;
    if (!LoadJson(path, prof)) return out;
    if (const Json* list = prof.get("profiles"))
        for (const Json& p : list->arr) {
            if (p.s("user_id").size() != 32) continue;
            if (current && p.s("user_id") == prof.s("last_opened")) *current = static_cast<int>(out.size());
            out.push_back({p.s("user_id"), Widen(p.s("name")), pictures ? FromBase64(p.s("image")) : std::string()});
        }
    return out;
}

// The first user becomes the profile this emulator was last used with, unless
// the user already is one of its profiles or somebody else is that one.
void LinkFirstUser(const EmuDef& e) {
    if (cfg.users.empty() || cfg.users[0].emu.count(e.id)) return;
    // Two emulators on one data folder share the list: who is who is the same.
    for (const EmuDef* other : EmuDefs()) {
        const EmuDef& o = *other;
        if (!strcmp(o.id, e.id) || !cfg.emulators.count(o.id) || _wcsicmp(ProfilesPath(o).c_str(), ProfilesPath(e).c_str()))
            continue;
        bool any = false;
        for (User& u : cfg.users)
            if (u.emu.count(o.id)) {
                const std::string same = u.emu[o.id];
                u.emu[e.id] = same;
                any = true;
            }
        if (any) return;
    }
    int current = 0;
    const std::vector<EmuProfile> list = ReadProfiles(e, EmuFiles(e), &current);
    if (list.empty()) return;
    for (size_t i = 1; i < cfg.users.size(); i++)
        if (ProfileOf(cfg.users[i], e) == list[current].id) return;
    cfg.users[0].emu[e.id] = list[current].id;
}

// What the profile NSW-Home keeps for `u` is called in an emulator's list:
// `had` is its name there so far, `others` the names of the list's other
// profiles (the Ryujinx family is told who plays by name, so no two may share one).
std::wstring ProfileName(const User& u, const std::wstring& had, const std::vector<std::wstring>& others) {
    if (u.name.empty() && !had.empty()) return had;
    const std::wstring base = u.name.empty() ? L"Jugador" : u.name;
    std::wstring name = base;
    for (int n = 2;; n++) {
        bool taken = false;
        for (const auto& o : others) taken = taken || !_wcsicmp(o.c_str(), name.c_str());
        if (!taken) return name;
        name = base + L" " + std::to_wstring(n);
    }
}

// Makes a Ryujinx-family profile list hold our users (see the rule above).
// Ryujinx keys save data by user_id, so a profile per user is what gives each
// one separate saves. Profiles the emulator has and no user is are kept as
// they are; `removed` is the profile NSW-Home kept for a user just deleted
// here, which goes. `onlyIfNeeded`: leave the file alone when it already has
// every user under the right name (the check before a launch). It is left
// alone in any case when every user stands for a profile that is there.
bool SyncRyu(const EmuDef& e, const std::string& removed, bool onlyIfNeeded) {
    const std::wstring path = ProfilesPath(e);
    if (!Exists(Parent(path))) return true; // the emulator is not set up: nothing to mirror
    Json old;
    bool hadFile = LoadJson(path, old);
    const Json* list = old.get("profiles");
    auto previous = [&](const std::string& id) -> const Json* {
        const Json* hit = nullptr;
        if (list && !id.empty())
            for (const Json& p : list->arr)
                if (p.s("user_id") == id) hit = &p;
        return hit;
    };
    std::vector<std::wstring> made; // names given in this pass to profiles that were not there
    auto wanted = [&](const User& u, const Json* prev) {
        std::vector<std::wstring> others = made;
        if (list)
            for (const Json& p : list->arr)
                if (p.s("user_id") != ProfileOf(u, e)) others.push_back(Widen(p.s("name")));
        return ProfileName(u, prev ? Widen(prev->s("name")) : std::wstring(), others);
    };
    bool same = hadFile, untouched = hadFile && !previous(removed);
    for (const User& u : cfg.users) {
        const Json* prev = previous(ProfileOf(u, e));
        if (prev && Adopted(u, e)) continue;
        untouched = false;
        same = same && prev && Widen(prev->s("name")) == wanted(u, prev);
    }
    if (untouched || (onlyIfNeeded && same)) return true;
    // The first change keeps a copy of the file as the emulator left it.
    if (hadFile && !Exists(path + L".dockside-backup"))
        CopyFileW(path.c_str(), (path + L".dockside-backup").c_str(), TRUE);

    std::string o = "{\n  \"profiles\": [\n";
    auto emit = [&](const std::string& id, const std::string& name, bool current, const std::string& stamp,
                    const std::string& image) {
        if (o.back() == '}') o += ",\n";
        o += "    {\n      \"user_id\": " + Quote(id) + ",\n      \"name\": " + Quote(name) +
             ",\n      \"account_state\": " + (current ? "\"Open\"" : "\"Closed\"") +
             ",\n      \"online_play_state\": \"Closed\",\n      \"last_modified_timestamp\": " + stamp +
             ",\n      \"image\": " + Quote(image) + "\n    }";
    };
    auto stampOf = [](const Json* prev) {
        char stamp[32];
        snprintf(stamp, sizeof stamp, "%.0f",
                 prev ? prev->number("last_modified_timestamp", 0) : static_cast<double>(time(nullptr)));
        return std::string(stamp);
    };
    for (size_t i = 0; i < cfg.users.size(); i++) {
        const User& u = cfg.users[i];
        const Json* prev = previous(ProfileOf(u, e));
        const bool theirs = prev && Adopted(u, e); // the emulator's own: written back as it was
        std::string image = prev ? prev->s("image") : std::string();
        std::string jpeg;
        if (!theirs && ReadAll(AvatarPath(u.id), jpeg) && !jpeg.empty()) {
            DWORD len = 0;
            CryptBinaryToStringA(reinterpret_cast<const BYTE*>(jpeg.data()), static_cast<DWORD>(jpeg.size()),
                                 CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &len);
            std::string b64(len, 0);
            if (CryptBinaryToStringA(reinterpret_cast<const BYTE*>(jpeg.data()), static_cast<DWORD>(jpeg.size()),
                                     CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, b64.data(), &len)) {
                b64.resize(len);
                image = b64;
            }
        }
        if (image.empty()) return false; // Ryujinx needs a picture for every profile
        const std::wstring name = theirs ? Widen(prev->s("name")) : wanted(u, prev);
        if (!prev) made.push_back(name);
        emit(ProfileOf(u, e), Narrow(name), static_cast<int>(i) == cfg.currentUser, stampOf(prev), image);
    }
    if (list)
        for (const Json& p : list->arr) {
            const std::string id = p.s("user_id");
            bool ours = id == removed || id.size() != 32 || p.s("image").empty();
            for (const User& u : cfg.users) ours = ours || ProfileOf(u, e) == id;
            if (!ours) emit(id, p.s("name"), false, stampOf(&p), p.s("image"));
        }
    o += "\n  ],\n  \"last_opened\": " + Quote(ProfileOf(CurUser(), e)) + "\n}";
    return WriteAll(path, o.data(), o.size());
}

// Makes a yuzu-family account file hold our users: each gets the record that
// already carries their profile's id, or the first empty one. Nothing else is
// touched: a record a user stands for (see the rule above) and the emulator's
// other users keep their records and their order (its own "current user"
// setting is a position in that order), and a user deleted here is left in
// place too, because Eden treats save data whose user is missing from this
// file as orphaned and stops at start-up to say so.
bool SyncYuzu(const EmuDef& e) {
    const std::wstring path = ProfilesPath(e);
    std::string data;
    const bool hadFile = ReadAll(path, data);
    if (hadFile && data.size() < kYuzuSize) return false; // not the file described above: leave it alone
    if (!hadFile) {
        if (!Exists(EmuFiles(e))) return true; // the emulator is not set up: nothing to mirror
        data.assign(kYuzuSize, '\0');
    }
    const std::string before = data;
    bool all = true;
    std::vector<const User*> kept; // the users whose record is NSW-Home's to write
    for (const User& u : cfg.users) {
        const std::string pid = ProfileOf(u, e);
        unsigned char id[16];
        if (!IdBytes(pid, id)) continue;
        int slot = -1, empty = -1;
        std::vector<std::wstring> others;
        for (size_t i = 0; i < kYuzuUsers; i++) {
            const char* name = data.data() + kYuzuHead + i * kYuzuUser + kYuzuName;
            if (!YuzuUsed(data, i)) empty = empty < 0 ? static_cast<int>(i) : empty;
            else if (YuzuId(data, i) == pid) slot = static_cast<int>(i);
            else others.push_back(Widen(std::string(name, strnlen(name, kYuzuNameLen))));
        }
        if (slot >= 0 && Adopted(u, e)) continue; // the emulator's own: not a byte of it is ours
        if (slot < 0 && empty < 0) { // the console has room for eight users
            all = false;
            continue;
        }
        kept.push_back(&u);
        char* rec = &data[kYuzuHead + (slot < 0 ? empty : slot) * kYuzuUser];
        if (slot < 0) {
            memset(rec, 0, kYuzuUser);
            memcpy(rec, id, 16);
            memcpy(rec + 16, id, 16);
        }
        const std::wstring had = Widen(std::string(rec + kYuzuName, strnlen(rec + kYuzuName, kYuzuNameLen)));
        std::string name = Narrow(ProfileName(u, had, others));
        if (name.size() > kYuzuNameLen) { // cut between characters, not inside one
            size_t k = kYuzuNameLen;
            while (k > 0 && (static_cast<unsigned char>(name[k]) & 0xC0) == 0x80) k--;
            name.resize(k);
        }
        char field[kYuzuNameLen] = {};
        memcpy(field, name.data(), name.size());
        memcpy(rec + kYuzuName, field, kYuzuNameLen);
    }
    if (data != before) {
        if (hadFile && !Exists(path + L".dockside-backup"))
            CopyFileW(path.c_str(), (path + L".dockside-backup").c_str(), TRUE);
        SHCreateDirectoryExW(nullptr, Parent(path).c_str(), nullptr);
        if (!WriteAll(path, data.data(), data.size())) return false;
    }
    if (Exists(Parent(path)))
        for (const User* u : kept) {
            std::string ours, theirs;
            const std::wstring picture = YuzuPicture(path, ProfileOf(*u, e));
            if (ReadAll(AvatarPath(u->id), ours) && !ours.empty() && (!ReadAll(picture, theirs) || theirs != ours))
                WriteAll(picture, ours.data(), ours.size());
        }
    return all;
}

// `removed`: a user just deleted here. The profile NSW-Home kept for them
// goes from the list; one of the emulator's own that they stood for stays.
bool SyncEmu(const EmuDef& e, const User* removed = nullptr, bool onlyIfNeeded = false) {
    if (NoFiles(e)) return true; // [android]
    const std::string gone = removed && !Adopted(*removed, e) ? removed->id : std::string();
    return e.family == 'r' ? SyncRyu(e, gone, onlyIfNeeded) : SyncYuzu(e);
}

// Every configured emulator gets the users; two that share a data folder
// (Ryujinx and a fork of it, both in the user's profile) share the file.
bool SyncProfiles(const User* removed = nullptr) {
    bool ok = true;
    std::set<std::wstring> done;
    for (const EmuDef* e : EmuDefs())
        if (cfg.emulators.count(e->id) && done.insert(Lower(ProfilesPath(*e))).second) ok = SyncEmu(*e, removed) && ok;
    // With no emulator yet, the usual place still gets them (as it always did).
    if (cfg.emulators.empty()) ok = SyncEmu(kEmus[0], removed);
    return ok;
}

// Moves each configured program to the entry it really is (a Ryubing that was
// set as "Ryujinx", a Suyu set as "yuzu"). True if anything moved.
bool ReIdentify() {
    bool moved = false;
    const std::map<std::string, std::wstring> was = cfg.emulators;
    for (const auto& kv : was) {
        const std::string id = IdentifyExe(kv.second).id;
        if (id.empty() || id == kv.first) continue;
        cfg.emulators.erase(kv.first);
        if (!cfg.emulators.count(id)) cfg.emulators[id] = kv.second;
        if (cfg.defaultEmu == kv.first) cfg.defaultEmu = id;
        for (User& u : cfg.users) // who each user is there goes with it
            if (u.emu.count(kv.first)) {
                const std::string profile = u.emu[kv.first];
                u.emu.erase(kv.first);
                u.emu[id] = profile;
            }
        for (auto& pg : cfg.perGame)
            if (pg.second == kv.first) pg.second = id;
        moved = true;
    }
    return moved;
}

bool NameTaken(const std::wstring& name, int except) {
    if (name.empty()) return false; // having no nickname is not a nickname
    for (int i = 0; i < static_cast<int>(cfg.users.size()); i++)
        if (i != except && !_wcsicmp(cfg.users[i].name.c_str(), name.c_str())) return true;
    return false;
}

// The user's own firmware: `dir`, or the usual place under it, when it holds
// entries named <id>.nca. Both shapes found in the wild count and are read the
// same way (nsw_core's findContent): a file per entry (the yuzu family, a dump
// straight from the console) or a folder per entry holding a file "00" (Ryujinx).
std::wstring FirmwareAt(const std::wstring& dir) {
    if (dir.empty()) return {};
    for (const wchar_t* sub : {L"", L"\\registered", L"\\Contents\\registered", L"\\system\\Contents\\registered",
                               L"\\nand\\system\\Contents\\registered", L"\\bis\\system\\Contents\\registered"})
        for (const auto& f : ListDir(dir + sub))
            if (EndsWithI(f.name, L".nca") && (!f.dir || Exists(dir + sub + L"\\" + f.name + L"\\00"))) return dir + sub;
    return {};
}

uint64_t ParseSpan(const std::string& s) {
    // Ryujinx stores play time as [d.]hh:mm:ss[.fraction]
    unsigned d = 0, h = 0, m = 0, sec = 0;
    size_t dot = s.find('.'), colon = s.find(':');
    if (dot != std::string::npos && colon != std::string::npos && dot < colon) {
        if (sscanf_s(s.c_str(), "%u.%u:%u:%u", &d, &h, &m, &sec) != 4) return 0;
    } else if (sscanf_s(s.c_str(), "%u:%u:%u", &h, &m, &sec) != 3) {
        return 0;
    }
    return static_cast<uint64_t>(d) * 86400 + h * 3600 + m * 60 + sec;
}

// ---- the data folder of the program's former name
// The program was published as Dockside first (historical name), and its data
// folder was <APPDATA>\Dockside (historical name). Users, play history and
// settings carry over: the first start after the rename moves that folder to
// the new name, or copies it when moving is refused (a file in it held open),
// the old one then kept untouched. Only that one folder is ever looked at:
// none of the same name with anything after it (a backup beside it), and
// nothing when the new folder is already there.
const wchar_t* const kFormerDataName = L"Dockside"; // historical name
const wchar_t* const kDataName = L"NSW-Home";

bool CopyFolder(const std::wstring& from, const std::wstring& to) {
    if (!CreateDirectoryW(to.c_str(), nullptr) && !Exists(to)) return false;
    bool ok = true;
    for (const DirEntry& e : ListDir(from)) {
        const std::wstring a = from + L"\\" + e.name, b = to + L"\\" + e.name;
        ok = (e.dir ? CopyFolder(a, b) : CopyFileW(a.c_str(), b.c_str(), FALSE) != 0) && ok;
    }
    return ok;
}

void DataLog(const std::wstring& dir, const std::wstring& line) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, (dir + L"\\debug.log").c_str(), L"ab") || !f) return;
    const std::string u = Narrow(line) + "\n";
    fwrite(u.data(), 1, u.size(), f);
    fclose(f);
}

// `dir`: the data folder about to be used. Returns the folder to use instead
// for this run: the former one, when it could be neither moved nor copied
// whole (then the next start tries again).
std::wstring TakeOverFormerDataDir(const std::wstring& dir) {
    const size_t cut = dir.find_last_of(L"\\/");
    if (cut == std::wstring::npos || dir.compare(cut + 1, std::wstring::npos, kDataName) != 0 || Exists(dir)) return dir;
    const std::wstring former = dir.substr(0, cut + 1) + kFormerDataName;
    const DWORD attr = GetFileAttributesW(former.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return dir;
    if (MoveFileExW(former.c_str(), dir.c_str(), 0)) {
        DataLog(dir, L"data folder: " + former + L" moved to " + dir);
        return dir;
    }
    // A copy is made beside and renamed when whole, so that a copy cut short
    // never passes for the data folder.
    const std::wstring part = dir + L".copying";
    if (CopyFolder(former, part) && MoveFileExW(part.c_str(), dir.c_str(), 0)) {
        DataLog(dir, L"data folder: " + former + L" could not be moved; copied to " + dir + L" (the former folder is kept)");
        return dir;
    }
    DataLog(former, L"data folder: " + former + L" could be neither moved nor copied to " + dir + L"; used where it is");
    return former;
}

} // namespace

// ---- public ---------------------------------------------------------------

std::wstring DataDir() {
    static std::wstring dir;
    if (dir.empty()) {
        // NSWHOME_DATA points test runs at their own copy of the data folder.
        dir = Env(L"NSWHOME_DATA");
        if (dir.empty()) dir = Env(L"APPDATA") + L"\\" + kDataName;
        dir = TakeOverFormerDataDir(dir);
        CreateDirectoryW(dir.c_str(), nullptr);
        CreateDirectoryW((dir + L"\\icons").c_str(), nullptr);
        CreateDirectoryW((dir + L"\\avatars").c_str(), nullptr);
    }
    return dir;
}

std::wstring AvatarPath(const std::string& userId) {
    return DataDir() + L"\\avatars\\" + Widen(userId) + L".jpg";
}

User& CurUser() {
    if (cfg.currentUser < 0 || cfg.currentUser >= static_cast<int>(cfg.users.size())) cfg.currentUser = 0;
    return cfg.users[cfg.currentUser];
}

Played UserPlayed(int user, const Game& g) {
    Played p;
    auto it = cfg.played.find(cfg.users[user].id + "/" + g.id);
    if (it != cfg.played.end()) p = it->second;
    // Time Ryujinx logged before NSW-Home existed belongs to the first user.
    if (user == 0) {
        p.last = (std::max)(p.last, g.ryuLast);
        p.seconds = (std::max)(p.seconds, g.ryuSeconds);
    }
    return p;
}

std::string AddUser(const std::wstring& name) {
    if (NameTaken(name, -1)) return "NAME_TAKEN";
    cfg.users.push_back({NewUserId(), name, {}, NewFriendCode()});
    DefaultAvatar(cfg.users.back(), cfg.users.size() - 1);
    SaveConfig();
    return SyncProfiles() ? "" : "IO";
}

std::string RenameUser(int idx, const std::wstring& name) {
    if (NameTaken(name, idx)) return "NAME_TAKEN";
    cfg.users[idx].name = name;
    SaveConfig();
    return SyncProfiles() ? "" : "IO";
}

std::string SetUserImage(int idx, const std::wstring& imageFile) {
    return SetUserImageFramed(idx, imageFile, gfx::PicFrame());
}

// ---- profile pictures framed by the user (turned, zoomed, moved) -----------
// Beside <id>.jpg, the square every program shows, the avatars folder keeps
// the picture it was cut from as <id>.src.<ext> and how it was cut as
// <id>.frame, so "Ajustar imagen" can frame it again from the whole picture.

namespace {

std::wstring AvatarFramePath(const std::string& userId) {
    return DataDir() + L"\\avatars\\" + Widen(userId) + L".frame";
}

// Every kept original of the user but `keep` goes (there is one at a time;
// one with another extension replaces the old).
void DropAvatarSources(const std::string& userId, const std::wstring& keep) {
    const std::wstring prefix = Widen(userId) + L".src.";
    for (const auto& e : ListDir(DataDir() + L"\\avatars")) {
        if (e.dir || e.name.size() <= prefix.size() || _wcsnicmp(e.name.c_str(), prefix.c_str(), prefix.size())) continue;
        const std::wstring path = DataDir() + L"\\avatars\\" + e.name;
        if (keep.empty() || _wcsicmp(path.c_str(), keep.c_str())) DeleteFileW(path.c_str());
    }
}

void DropAvatarSource(const std::string& userId) {
    DropAvatarSources(userId, L"");
    DeleteFileW(AvatarFramePath(userId).c_str());
}

} // namespace

std::wstring AvatarSource(const std::string& userId) {
    const std::wstring prefix = Widen(userId) + L".src.";
    for (const auto& e : ListDir(DataDir() + L"\\avatars"))
        if (!e.dir && e.name.size() > prefix.size() && !_wcsnicmp(e.name.c_str(), prefix.c_str(), prefix.size()) &&
            !EndsWithI(e.name, L".tmp"))
            return DataDir() + L"\\avatars\\" + e.name;
    return {};
}

bool AvatarFrameOf(const std::string& userId, gfx::PicFrame& f) {
    std::string text;
    int x = 0, y = 0, z = 0, q = 0;
    // Whole numbers (hundred-thousandths): a decimal point would depend on the locale.
    if (!ReadAll(AvatarFramePath(userId), text) || sscanf_s(text.c_str(), "v1 %d %d %d %d", &x, &y, &z, &q) != 4)
        return false;
    f.panX = x / 100000.0f;
    f.panY = y / 100000.0f;
    f.zoom = z / 100000.0f;
    f.quarter = q;
    return true;
}

std::string SetUserImageFramed(int idx, const std::wstring& imageFile, const gfx::PicFrame& frame) {
    const std::string id = cfg.users[idx].id;
    // The original is copied in first: it may be the square itself (a picture
    // made before originals were kept, framed again), which is written over below.
    std::wstring ext;
    const size_t dot = imageFile.find_last_of(L'.'), slash = imageFile.find_last_of(L"\\/");
    if (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash)) ext = Lower(imageFile.substr(dot + 1));
    bool plain = !ext.empty() && ext.size() <= 5;
    for (wchar_t c : ext) plain = plain && ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9'));
    if (!plain) ext = L"img";
    const std::wstring kept = DataDir() + L"\\avatars\\" + Widen(id) + L".src." + ext;
    if (_wcsicmp(kept.c_str(), imageFile.c_str())) {
        std::string bytes;
        if (!ReadAll(imageFile, bytes) || bytes.empty() || !WriteAll(kept, bytes.data(), bytes.size())) return "IO";
    }
    DropAvatarSources(id, kept);
    if (!gfx::MakeAvatarFramed(kept, frame, AvatarPath(id))) return "IO";
    char line[96];
    snprintf(line, sizeof line, "v1 %ld %ld %ld %d\n", lroundf(frame.panX * 100000), lroundf(frame.panY * 100000),
             lroundf(frame.zoom * 100000), frame.quarter);
    WriteAll(AvatarFramePath(id), line, strlen(line));
    return SyncProfiles() ? "" : "IO";
}

int AvatarColours() {
    return static_cast<int>(ARRAYSIZE(kAvatarPalette));
}

uint32_t AvatarColour(int i) {
    return kAvatarPalette[static_cast<size_t>(i) % ARRAYSIZE(kAvatarPalette)];
}

std::string SetUserDisc(int idx, int colour) {
    if (!DefaultAvatar(cfg.users[idx], static_cast<size_t>(colour))) return "IO";
    DropAvatarSource(cfg.users[idx].id); // a disc has no picture behind it to frame again
    return SyncProfiles() ? "" : "IO";
}

std::string RemoveUser(int idx) {
    if (cfg.users.size() <= 1) return "LAST_USER";
    const User removed = cfg.users[idx];
    DeleteFileW(AvatarPath(removed.id).c_str());
    DropAvatarSource(removed.id);
    cfg.users.erase(cfg.users.begin() + idx);
    if (cfg.currentUser >= idx && cfg.currentUser > 0) cfg.currentUser--;
    SaveConfig();
    return SyncProfiles(&removed) ? "" : "IO";
}

std::vector<FreeProfile> FreeProfiles() {
    std::vector<FreeProfile> out;
    std::set<std::wstring> done;
    for (const EmuDef* def : EmuDefs()) {
        const EmuDef& e = *def;
        if (!cfg.emulators.count(e.id) || !done.insert(Lower(ProfilesPath(e))).second) continue;
        for (const EmuProfile& p : ReadProfiles(e, EmuFiles(e))) {
            // A profile is somebody's when a user is that profile in this
            // emulator (a user without an entry is the one with the user's
            // id in every emulator: earlier versions copied every user into
            // every emulator under the one id).
            if (ProfileTaken(p.id, e)) continue;
            bool listed = false;
            for (FreeProfile& f : out)
                if (f.id == p.id) {
                    f.emus += std::wstring(L", ") + EmuName(e.id);
                    listed = true;
                }
            if (!listed) out.push_back({p.id, p.name, EmuName(e.id)});
        }
    }
    return out;
}

std::vector<FreeProfile> EmuProfileList(const std::string& emuId) {
    std::vector<FreeProfile> out;
    const EmuDef* e = FindEmu(emuId);
    if (!e || NoFiles(*e)) return out;
    for (const EmuProfile& p : ReadProfiles(*e, EmuFiles(*e))) out.push_back({p.id, p.name, {}});
    return out;
}

std::string AdoptProfile(const std::string& profileId) {
    // The profile's id becomes the user's: play time recorded under it by an
    // earlier version is theirs again. Unless a user already has that id, as
    // their own or as who they are in some emulator: then the new user gets an
    // id of its own, and is this profile only where nobody else is.
    bool used = false;
    for (const User& o : cfg.users) {
        used = used || o.id == profileId;
        for (const auto& link : o.emu) used = used || link.second == profileId;
    }
    User u{used ? NewUserId() : profileId, {}, {}, NewFriendCode()};
    std::string picture;
    for (const EmuDef* def : EmuDefs()) {
        const EmuDef& e = *def;
        if (!cfg.emulators.count(e.id) || ProfileTaken(profileId, e)) continue;
        for (const EmuProfile& p : ReadProfiles(e, EmuFiles(e), nullptr, true)) {
            if (p.id != profileId) continue;
            u.emu[e.id] = p.id;
            if (u.name.empty()) u.name = p.name;
            if (picture.empty()) picture = p.picture;
        }
    }
    if (u.emu.empty()) return "IO";
    if (NameTaken(u.name, -1)) u.name.clear(); // nicknames are unique here; the profile keeps its own
    cfg.users.push_back(u);
    if (picture.empty() || !WriteAll(AvatarPath(u.id), picture.data(), picture.size()))
        DefaultAvatar(cfg.users.back(), cfg.users.size() - 1);
    SaveConfig();
    // (An emulator that has no such profile gets one NSW-Home keeps for them.)
    return SyncProfiles() ? "" : "IO";
}

std::string UserProfileId(const User& u, const std::string& emuId) {
    const EmuDef* e = FindEmu(emuId);
    return e ? ProfileOf(u, *e) : u.id;
}

std::vector<ProfileStore> ProfileStores(int idx) {
    std::vector<ProfileStore> out;
    if (idx < 0 || idx >= static_cast<int>(cfg.users.size())) return out;
    const User& u = cfg.users[idx];
    std::map<std::wstring, size_t> at;
    for (const EmuDef* def : EmuDefs()) {
        const EmuDef& e = *def;
        if (!cfg.emulators.count(e.id) || NoFiles(e)) continue;
        const auto had = at.find(Lower(ProfilesPath(e)));
        if (had != at.end()) {
            out[had->second].emus += std::wstring(L", ") + EmuName(e.id);
            continue;
        }
        at[Lower(ProfilesPath(e))] = out.size();
        ProfileStore s;
        s.emu = e.id;
        s.emus = EmuName(e.id);
        if (Adopted(u, e)) s.linked = ProfileOf(u, e);
        // (A user who stands for the profile with the user's own id, as the
        // first user of a new Ryujinx does, has no other one to go back to:
        // it is the emulator's, and stays so.)
        s.own = s.linked != u.id && !ProfileTaken(u.id, e, idx);
        for (const EmuProfile& p : ReadProfiles(e, EmuFiles(e))) {
            if (p.id == s.linked) {
                s.found = true;
                s.name = p.name;
            }
            // (The one with the user's id is "the user's own", not one of the list.)
            if (ProfileTaken(p.id, e, idx) || (p.id == u.id && s.linked != u.id)) continue;
            s.free.push_back({p.id, p.name, {}});
        }
        out.push_back(std::move(s));
    }
    return out;
}

std::string LinkUserProfile(int idx, const std::string& emuId, const std::string& profileId) {
    const EmuDef* e = FindEmu(emuId);
    if (!e || !cfg.emulators.count(emuId) || NoFiles(*e) || idx < 0 || idx >= static_cast<int>(cfg.users.size())) return "IO";
    User& u = cfg.users[idx];
    // The profile with the user's own id is the user's own, however asked
    // for. A user who stands for it already stays as is: dropping the entry
    // would make NSW-Home rename a profile of the emulator's and change its picture.
    const bool own = profileId.empty() || profileId == u.id;
    if (own && Adopted(u, *e) && ProfileOf(u, *e) == u.id) return {};
    if (ProfileTaken(own ? u.id : profileId, *e, idx)) return "PROFILE_TAKEN";
    if (!own) {
        bool there = false;
        for (const EmuProfile& p : ReadProfiles(*e, EmuFiles(*e))) there = there || p.id == profileId;
        if (!there) return "NO_PROFILE";
    }
    for (const EmuDef* o : SameProfiles(*e)) {
        if (own) u.emu.erase(o->id);
        else u.emu[o->id] = profileId;
    }
    SaveConfig();
    // One of the emulator's own is never written, so there is nothing to
    // mirror; the user's own is made when missing and follows the user again.
    // (The profile the user was before stays in the emulator's list either way.)
    return own && !SyncProfiles() ? "IO" : "";
}

std::wstring AdoptedProfileName(int idx, const std::string& emuId) {
    const EmuDef* e = FindEmu(emuId);
    if (!e || idx < 0 || idx >= static_cast<int>(cfg.users.size()) || !Adopted(cfg.users[idx], *e)) return {};
    for (const EmuProfile& p : ReadProfiles(*e, EmuFiles(*e)))
        if (p.id == ProfileOf(cfg.users[idx], *e)) return p.name;
    return {};
}

// The main emulator's when it has them, so that what NSW-Home reads is what
// the games will run with; otherwise any emulator's; with none, the user's
// own (the place given for an install that has no emulator).
std::wstring KeysDir() {
    std::vector<const EmuDef*> order = {&MainEmu()};
    for (const EmuDef* e : EmuDefs()) order.push_back(e);
    for (const EmuDef* e : order) {
        std::wstring d = EmuDataDir(*e) + L"\\" + e->keysSub;
        if (Exists(d + L"\\prod.keys")) return d;
    }
    return !cfg.ownKeys.empty() && Exists(cfg.ownKeys + L"\\prod.keys") ? cfg.ownKeys : std::wstring();
}

std::wstring FirmwareDir() {
    std::vector<const EmuDef*> order = {&MainEmu()};
    for (const EmuDef* e : EmuDefs())
        if (cfg.emulators.count(e->id)) order.push_back(e);
    order.push_back(&kEmus[0]);
    for (const EmuDef* e : order) {
        // The emulator creates the folder at its first start; it is firmware once it has contents.
        std::wstring d = FirmwareIn(EmuDataDir(*e), *e);
        if (!ListDir(d).empty()) return d;
    }
    return FirmwareAt(cfg.ownFirmware); // the user's own, when no emulator has any
}

bool UsingOwnKeys() {
    return !cfg.ownKeys.empty() && KeysDir() == cfg.ownKeys;
}

bool UsingOwnFirmware() {
    return !cfg.ownFirmware.empty() && FirmwareDir() == cfg.ownFirmware;
}

std::string SetOwnFirmware(const std::wstring& folder) {
    const std::wstring found = FirmwareAt(folder);
    if (!folder.empty() && found.empty()) return "NO_FIRMWARE";
    cfg.ownFirmware = found;
    SaveConfig();
    return {};
}

std::string SetOwnKeys(const std::wstring& fileOrFolder) {
    std::wstring dir = fileOrFolder;
    if (!dir.empty()) {
        // The readers look for a file of this name in a folder; the contents
        // are only checked for being a key file, never shown, logged or kept.
        if (EndsWithI(dir, L"\\prod.keys") || EndsWithI(dir, L"/prod.keys")) dir = Parent(dir);
        std::string text;
        if (!ReadAll(dir + L"\\prod.keys", text) || text.size() > (1u << 20) || text.find("header_key") == std::string::npos)
            return "KEYS_INVALID";
    }
    cfg.ownKeys = dir;
    SaveConfig();
    return {};
}

// ---- PC games ---------------------------------------------------------------

std::string PcGameId(const std::wstring& exe) {
    // A number made from the path (FNV-1a), so the same program is the same
    // game: added again after being removed, it finds its play time.
    uint64_t h = 1469598103934665603ull;
    for (wchar_t c : Lower(exe)) h = (h ^ static_cast<uint64_t>(c == L'/' ? L'\\' : c)) * 1099511628211ull;
    char id[24];
    snprintf(id, sizeof id, "pc:%016llx", static_cast<unsigned long long>(h));
    return id;
}

std::wstring PcIconFile(const std::string& id) {
    return DataDir() + L"\\icons\\pc_" + Widen(id.substr(id.find(':') + 1)) + L".png";
}

std::string AddPcGame(const std::wstring& exe, const std::wstring& name) {
    const DWORD attrs = GetFileAttributesW(exe.c_str());
    bool missing = attrs == INVALID_FILE_ATTRIBUTES;
    if (!missing && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
#ifdef __APPLE__
        // On macOS, applications are .app bundle directories.
        const bool isApp = EndsWithI(exe, L".app") &&
                           (Exists(exe + L"\\Contents\\Info.plist") || Exists(exe + L"\\Contents\\MacOS"));
        missing = !isApp;
#else
        missing = true;
#endif
    }
    if (missing) return "PC_MISSING";
    PcGame g{PcGameId(exe), exe, name, {}, {}, {}, {}};
    for (const PcGame& o : cfg.pcGames)
        if (o.id == g.id) return "PC_EXISTS";
    if (g.name.empty()) {
        g.name = exe.substr(exe.find_last_of(L"\\/") + 1);
        const size_t dot = g.name.rfind(L'.');
        if (dot != std::wstring::npos && dot > 0) g.name.resize(dot);
    }
    cfg.pcGames.push_back(g);
    SaveConfig();
    return {};
}

std::string AddStoreGame(const std::wstring& aumid, const std::wstring& name) {
    // "<package family>!<app id>": nothing else is started through shell:AppsFolder.
    if (aumid.find(L'!') == std::wstring::npos || aumid.find_first_of(L"\\/\" ") != std::wstring::npos) return "PC_MISSING";
#ifdef _WIN32
    if (!StoreAppInstalled(aumid)) return "PC_MISSING"; // only what is installed here
#else
    return "PC_MISSING"; // (no Store apps elsewhere)
#endif
    PcGame g{PcGameId(L"shell:AppsFolder\\" + aumid), L"shell:AppsFolder\\" + aumid, name.empty() ? aumid : name, {}, aumid, "store", {}};
    for (const PcGame& o : cfg.pcGames)
        if (o.id == g.id) return "PC_EXISTS";
    cfg.pcGames.push_back(g);
    SaveConfig();
    return {};
}

void SetPcGameArgs(const std::string& id, const std::wstring& args) {
    for (PcGame& g : cfg.pcGames)
        if (g.id == id) g.args = TrimArgs(args);
    SaveConfig();
}

void RenamePcGame(const std::string& id, const std::wstring& name) {
    for (PcGame& g : cfg.pcGames)
        if (g.id == id && !name.empty()) g.name = name;
    SaveConfig();
}

static std::string PcSteamGridToken(const PcGame& game);

void SetPcGameArt(const std::string& id, const std::string& how) {
    for (PcGame& g : cfg.pcGames)
        if (g.id == id) g.art = how;
    SaveConfig();
    const std::wstring keep = [&] {
        for (const PcGame& g : cfg.pcGames)
            if (g.id == id) return PcSteamGridFile(id, PcSteamGridToken(g));
        return std::wstring();
    }();
    const size_t colon = id.find(':');
    if (colon == std::string::npos || id.substr(0, colon) != "pc") return;
    const std::wstring prefix = L"pc_" + Widen(id.substr(colon + 1)) + L"_sgdb_";
    const std::wstring icons = DataDir() + L"\\icons\\";
    for (const DirEntry& entry : ListDir(DataDir() + L"\\icons")) {
        if (entry.dir || entry.name.compare(0, prefix.size(), prefix) != 0 || !EndsWithI(entry.name, L".png"))
            continue;
        const std::wstring file = icons + entry.name;
        if (keep.empty() || _wcsicmp(file.c_str(), keep.c_str())) DeleteFileW(file.c_str());
    }
}

void SetPcGameLauncher(const std::string& id, const std::string& launcher) {
    for (PcGame& g : cfg.pcGames)
        if (g.id == id) g.launcher = launcher;
    SaveConfig();
}

std::wstring PcSteamGridFile(const std::string& id, const std::string& token) {
    const size_t colon = id.find(':');
    if (colon == std::string::npos || id.substr(0, colon) != "pc" || token.size() != 16) return {};
    for (char c : token)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return {};
    return DataDir() + L"\\icons\\pc_" + Widen(id.substr(colon + 1)) + L"_sgdb_" + Widen(token) + L".png";
}

static std::string PcSteamGridToken(const PcGame& game) {
    constexpr char prefix[] = "steamgriddb:";
    if (game.art.compare(0, sizeof(prefix) - 1, prefix) != 0) return {};
    const size_t separator = game.art.find(':', sizeof(prefix) - 1);
    return separator == std::string::npos ? std::string() : game.art.substr(separator + 1);
}

void RemovePcGame(const std::string& id) {
    std::wstring steamGridFile;
    for (size_t i = 0; i < cfg.pcGames.size(); i++) {
        if (cfg.pcGames[i].id != id) continue;
        steamGridFile = PcSteamGridFile(id, PcSteamGridToken(cfg.pcGames[i]));
        cfg.pcGames.erase(cfg.pcGames.begin() + i--);
    }
    DeleteFileW(PcIconFile(id).c_str());
    if (!steamGridFile.empty()) DeleteFileW(steamGridFile.c_str());
    DeleteFileW(UserIconFile(id).c_str());
    SaveConfig();
}

// ---- a picture of the user's own for any game ---------------------------------

std::wstring UserIconFile(const std::string& id) {
    // A title ID as it is, a PC game's number after "pc_", anything else (a
    // dump that could not be read: "file:<path>") by a number made from it.
    std::string key;
    if (id.size() == 16 && id.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
        key = id;
    } else if (id.rfind("pc:", 0) == 0) {
        key = "pc_" + id.substr(3);
    } else {
        uint64_t h = 1469598103934665603ull;
        for (unsigned char c : id) h = (h ^ c) * 1099511628211ull;
        char hex[24];
        snprintf(hex, sizeof hex, "f_%016llx", static_cast<unsigned long long>(h));
        key = hex;
    }
    return DataDir() + L"\\icons\\user_" + Widen(key) + L".jpg";
}

bool HasUserImage(const std::string& id) {
    return Exists(UserIconFile(id));
}

std::string SetGameImageFramed(const std::string& id, const std::wstring& imageFile, const gfx::PicFrame& frame) {
    if (id.empty() || imageFile.empty()) return "IO";
    // Made beside it first: the picture on show stays whole if this fails.
    const std::wstring file = UserIconFile(id), made = file + L".new.jpg";
    if (!gfx::MakeAvatarFramed(imageFile, frame, made)) {
        DeleteFileW(made.c_str());
        return "IO";
    }
    if (!MoveFileExW(made.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(made.c_str());
        return "IO";
    }
    return {};
}

void RestoreGameImage(const std::string& id) {
    DeleteFileW(UserIconFile(id).c_str());
}

std::wstring NormGameTitle(const std::wstring& title) {
    std::wstring out;
    for (wchar_t c : title)
        if (iswalnum(c) && c < 0x2100) out += static_cast<wchar_t>(towlower(c)); // (not ™ and its kind)
    return out;
}

std::wstring DumpIconFile(const Game& g) {
    if (g.pc || g.titleId.empty()) return {};
    const std::wstring icon = DataDir() + L"\\icons\\" + Widen(g.titleId) + L".jpg";
    return Exists(icon) ? icon : std::wstring();
}

std::wstring GameIconFile(const Game& g, const std::vector<Game>& all) {
    if (HasUserImage(g.id)) return UserIconFile(g.id);
    if (!g.pc) return DumpIconFile(g);
    for (const PcGame& pc : cfg.pcGames) {
        if (pc.id != g.id) continue;
        const std::wstring steamGrid = PcSteamGridFile(pc.id, PcSteamGridToken(pc));
        if (!steamGrid.empty() && Exists(steamGrid)) return steamGrid;
        break;
    }
    // A program with the title of a console game in the library: that game's
    // picture (the same game, as the console shows it).
    if (const Game* same = ConsoleTwin(g, all)) {
        const std::wstring icon = GameIconFile(*same, all);
        if (!icon.empty()) return icon;
    }
    return Exists(PcIconFile(g.id)) ? PcIconFile(g.id) : std::wstring();
}

const Game* ConsoleTwin(const Game& pc, const std::vector<Game>& all) {
    const std::wstring title = NormGameTitle(pc.name);
    if (!pc.pc || title.empty()) return nullptr;
    for (const Game& o : all)
        if (!o.pc && NormGameTitle(o.name) == title) return &o;
    return nullptr;
}

// ---- several emulators ----------------------------------------------------

std::string IdentifyEmulator(const std::wstring& exe) {
    return IdentifyExe(exe).id;
}

EmuStatus EmuInfo(const std::string& id) {
    EmuStatus st;
    const EmuDef* e = FindEmu(id);
    auto it = cfg.emulators.find(id);
    if (!e || it == cfg.emulators.end()) return st;
    // (A program added by hand is whatever the user said it is: there is
    // nothing to tell it by but its being there.)
    st.found = (EmuIsCustom(id) || IdentifyExe(it->second).id == EmuKind(id)) && Exists(it->second);
    st.version = IdentifyExe(it->second).version;
    st.ownFolder = OwnFolder(*e);
    st.dataDir = EmuDataDir(*e);
    if (const EmuInstall* in = InstallOf(id)) st.chosenFolder = !st.ownFolder && !in->data.empty() && st.dataDir == in->data;
    st.keys = Exists(st.dataDir + L"\\" + e->keysSub + L"\\prod.keys");
    st.firmware = !ListDir(FirmwareIn(st.dataDir, *e)).empty();
    const std::vector<const EmuDef*> all = EmuDefs();
    for (const EmuDef* other : all) {
        const EmuDef& o = *other;
        if (st.sharedWith.empty() && strcmp(o.id, e->id) && cfg.emulators.count(o.id) &&
            !_wcsicmp(EmuDataDir(o).c_str(), st.dataDir.c_str()))
            st.sharedWith = o.id;
    }
    // Somebody else has what this one lacks.
    for (const EmuDef* other : all) {
        const EmuDef& o = *other;
        if (!strcmp(o.id, e->id) || !cfg.emulators.count(o.id)) continue;
        const std::wstring dir = EmuDataDir(o);
        if (!st.keys && st.keysFrom.empty() && Exists(dir + L"\\" + o.keysSub + L"\\prod.keys")) st.keysFrom = o.id;
        if (!st.firmware && st.firmwareFrom.empty() && o.family == e->family && !ListDir(FirmwareIn(dir, o)).empty())
            st.firmwareFrom = o.id;
    }
    return st;
}

namespace {

// The same file, however the two paths are written.
bool SamePath(const std::wstring& a, const std::wstring& b) {
    auto plain = [](std::wstring s) {
        for (wchar_t& c : s)
            if (c == L'/') c = L'\\';
        return Lower(s);
    };
    return plain(a) == plain(b);
}

// Whether anything in the configuration still names that id: a new install
// must not inherit what was said about another.
bool InstallIdUsed(const std::string& id) {
    if (FindEmu(id) || cfg.emulators.count(id) || cfg.defaultEmu == id) return true;
    for (const auto& pg : cfg.perGame)
        if (pg.second == id) return true;
    for (const User& u : cfg.users)
        if (u.emu.count(id)) return true;
    return false;
}

std::string FreeInstallId(const std::string& stem, int from) {
    for (int n = from;; n++) {
        const std::string id = stem + "." + std::to_string(n);
        if (id.size() != 16 && !InstallIdUsed(id)) return id;
    }
}

bool EmuNameTaken(const std::wstring& name) {
    for (const auto& kv : cfg.emulators)
        if (!_wcsicmp(EmuName(kv.first).c_str(), name.c_str())) return true;
    return false;
}

// The id the program at `exe`, an emulator of that kind, is configured under
// from now on: the one it already has; the kind's own when that is free or its
// program is gone (the emulator was moved: this is how it is pointed at
// again); otherwise a new install beside the one there is. `here`: it was
// configured already and keeps its data folder, so who each user is there
// stands as it is (see InstallAdded).
std::string PlaceInstall(const std::string& kind, const std::wstring& exe, bool& here) {
    const std::string same = EmulatorWithExe(exe);
    here = !same.empty();
    if (here) return same;
    const EmuDef* def = TableEmu(kind);
    auto it = cfg.emulators.find(kind);
    if (!def || it == cfg.emulators.end() || !Exists(it->second)) {
        const std::wstring before = def && it != cfg.emulators.end() ? EmuDataDir(*def) : std::wstring();
        cfg.emulators[kind] = exe;
        here = !before.empty() && !_wcsicmp(before.c_str(), EmuDataDir(*def).c_str());
        return kind;
    }
    // Its name until the user gives it one: what its folder says it is, else a number.
    std::wstring name = std::wstring(def->label) + L" (nightly)";
    if (Lower(exe).find(L"nightly") == std::wstring::npos || EmuNameTaken(name))
        for (int n = 2;; n++) {
            name = std::wstring(def->label) + L" (" + std::to_wstring(n) + L")";
            if (!EmuNameTaken(name)) break;
        }
    const std::string id = FreeInstallId(kind, 2);
    NewInstall(id, *def, false, name, {}, {});
    cfg.emulators[id] = exe;
    return id;
}

// What every newly configured emulator gets. `here`: not a new one, only its
// program changed and its profiles are the ones it had. Who the first user is
// there was decided when it came, and may have been changed since on the
// user's page (LinkUserProfile): it is not decided again, which would put the
// user who chose the profile NSW-Home keeps back on the emulator's current one.
void InstallAdded(const std::string& id, bool here = false) {
    if (cfg.defaultEmu.empty() || !cfg.emulators.count(cfg.defaultEmu)) cfg.defaultEmu = id;
    if (!here) LinkFirstUser(*FindEmu(id)); // the profile it was used with stays the player's
    SaveConfig();
    SyncEmu(*FindEmu(id), nullptr, true); // and it gets the other users at once
}

std::wstring FileStem(const std::wstring& path) {
    std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
    const size_t dot = name.rfind(L'.');
    if (dot != std::wstring::npos && dot > 0) name.resize(dot);
    return name;
}

bool IsFile(const std::wstring& path) {
    const DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

} // namespace

std::string EmulatorWithExe(const std::wstring& exe) {
    for (const auto& kv : cfg.emulators)
        if (SamePath(kv.second, exe)) return kv.first;
    return {};
}

std::string AddEmulator(const std::wstring& exe) {
    const std::string kind = IdentifyExe(exe).id;
    if (kind.empty()) return {};
    bool here = false;
    const std::string id = PlaceInstall(kind, exe, here);
    InstallAdded(id, here);
    return id;
}

bool EmuDataFolderOk(const std::wstring& dir, char family) {
    if (dir.empty()) return false;
    for (const wchar_t* sub : {family == 'r' ? L"system" : L"config", family == 'r' ? L"bis" : L"nand",
                               family == 'r' ? L"Config.json" : L"keys"})
        if (Exists(dir + L"\\" + sub)) return true;
    return false;
}

bool CustomDataGuess(const std::wstring& exe, char family, std::wstring& dir) {
    dir = Parent(exe) + (family == 'r' ? L"\\portable" : L"\\user");
    if (Exists(dir)) return true;
    // Ryujinx and every fork of it use the one folder; a member of the yuzu
    // family makes one named after itself, which is there once it has run.
    dir = ProfileFolder(family) + L"\\" + (family == 'r' ? std::wstring(L"Ryujinx") : Lower(FileStem(exe)));
    return family == 'r' || Exists(dir);
}

std::string AddCustomEmulator(const std::wstring& exe, char family, const std::wstring& name, const std::wstring& dataDir,
                              std::string& id) {
    const EmuDef* base = TableEmu(family == 'r' ? "ryujinx" : "yuzu");
    if (!base || !IsFile(exe)) return "PC_MISSING";
    if (!EmulatorWithExe(exe).empty()) return "EMU_EXISTS";
    if (!dataDir.empty() && !EmuDataFolderOk(dataDir, base->family)) return "NOT_DATA";
    id = FreeInstallId("custom", 1);
    const std::wstring stem = FileStem(exe);
    NewInstall(id, *base, true, name.empty() ? stem : name, base->family == 'y' ? Lower(stem) : std::wstring(), dataDir);
    cfg.emulators[id] = exe;
    InstallAdded(id);
    return {};
}

std::string SetEmulatorData(const std::string& id, const std::wstring& dataDir) {
    EmuInstall* in = InstallOf(id);
    if (!in || !in->custom) return "IO";
    if (!dataDir.empty() && !EmuDataFolderOk(dataDir, in->def.family)) return "NOT_DATA";
    in->data = dataDir;
    // Who the first user is there was decided on the folder it had: once more for this one.
    for (User& u : cfg.users) u.emu.erase(id);
    InstallAdded(id);
    return {};
}

std::string SetEmulatorProgram(const std::string& id, const std::wstring& exe) {
    const EmuDef* def = FindEmu(id);
    auto it = cfg.emulators.find(id);
    if (!def || it == cfg.emulators.end()) return "IO";
    if (!IsFile(exe)) return "PC_MISSING";
    const std::string same = EmulatorWithExe(exe);
    if (same == id) return {};
    if (!same.empty()) return "EMU_EXISTS";
    if (IdentifyExe(exe).id != (EmuIsCustom(id) ? std::string() : EmuKind(id))) return "NOT_SAME";
    const std::wstring before = EmuDataDir(*def);
    it->second = exe;
    // With a data folder of its own beside the new program, who the first
    // user is there is decided again, as for a newly added one.
    const bool moved = _wcsicmp(before.c_str(), EmuDataDir(*def).c_str()) != 0;
    if (moved)
        for (User& u : cfg.users) u.emu.erase(id);
    InstallAdded(id, !moved);
    return {};
}

void RenameEmulator(const std::string& id, const std::wstring& name) {
    if (name.empty() || !FindEmu(id)) return;
    if (EmuInstall* in = InstallOf(id)) SetInstallName(*in, name);
    else if (name == TableEmu(id)->label) emuNames.erase(id);
    else emuNames[id] = name;
    SaveConfig();
}

void RemoveEmulator(const std::string& id) {
    cfg.emulators.erase(id);
    if (cfg.defaultEmu == id) {
        // The next one in the order the lists show them.
        cfg.defaultEmu.clear();
        for (const EmuDef* e : EmuDefs())
            if (cfg.defaultEmu.empty() && cfg.emulators.count(e->id)) cfg.defaultEmu = e->id;
    }
    for (auto it = cfg.perGame.begin(); it != cfg.perGame.end();)
        it = it->second == id ? cfg.perGame.erase(it) : std::next(it);
    emuNames.erase(id);
    cfg.emuArgs.erase(id);
    if (EmuInstall* in = InstallOf(id)) {
        // Its id may be given to another program later: nothing said about this one stays.
        in->gone = true;
        for (User& u : cfg.users) u.emu.erase(id);
    }
    SaveConfig();
}

std::string GiveKeys(const std::string& toId) {
    const EmuStatus st = EmuInfo(toId);
    const EmuDef* from = FindEmu(st.keysFrom);
    if (!from) return "NO_KEYS";
    return InstallKeys(EmuDataDir(*from) + L"\\" + from->keysSub + L"\\prod.keys", toId);
}

std::string GiveFirmware(const std::string& toId) {
    const EmuStatus st = EmuInfo(toId);
    const EmuDef* from = FindEmu(st.firmwareFrom);
    const EmuDef* to = FindEmu(toId);
    if (!from || !to) return "NO_FIRMWARE";
    const std::wstring src = FirmwareIn(EmuDataDir(*from), *from), dst = FirmwareIn(EmuFiles(*to), *to);
    SHCreateDirectoryExW(nullptr, dst.c_str(), nullptr);
    // One system file each: a file "<id>.nca" in the yuzu family, a folder of
    // that name holding one file called "00" in the Ryujinx family. Only
    // offered within a family, so the shape is copied as it is.
    for (const auto& f : ListDir(src)) {
        const std::wstring in = src + L"\\" + f.name, out = dst + L"\\" + f.name;
        if (!f.dir) {
            if (!CopyFileW(in.c_str(), out.c_str(), FALSE)) return "IO";
            continue;
        }
        CreateDirectoryW(out.c_str(), nullptr);
        for (const auto& part : ListDir(in))
            if (!part.dir && !CopyFileW((in + L"\\" + part.name).c_str(), (out + L"\\" + part.name).c_str(), FALSE))
                return "IO";
    }
    return {};
}

std::wstring TrimArgs(std::wstring s) {
    for (wchar_t& c : s)
        if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    while (!s.empty() && s.back() == L' ') s.pop_back();
    size_t lead = 0;
    while (lead < s.size() && s[lead] == L' ') lead++;
    return s.substr(lead);
}

// The words of a command line as typed, each kept with its own quotes, split
// where the program's argv would be split (spaces outside quotes).
std::vector<std::wstring> ArgWords(const std::wstring& s) {
    std::vector<std::wstring> out;
    std::wstring cur;
    bool quoted = false, any = false;
    for (wchar_t c : s) {
        if (c == L'"') quoted = !quoted;
        if (c == L' ' && !quoted) {
            if (any) out.push_back(cur);
            cur.clear();
            any = false;
            continue;
        }
        cur += c;
        any = true;
    }
    if (any) out.push_back(cur);
    return out;
}

// One typed word, written again for the emulator's command line so that it
// gets exactly that word: the quotes typed only group (an unclosed one ends
// with the word, so it can never swallow the game after it), and a backslash
// is always itself, also right before the closing quote (Windows would read
// "D:\Ryu data\" as an escaped quote and run on into the game).
std::wstring ArgWordOut(const std::wstring& typed) {
    std::wstring w;
    for (wchar_t c : typed)
        if (c != L'"') w += c;
    if (!w.empty() && w.find(L' ') == std::wstring::npos) return w; // (no quote in it, so nothing to escape)
    std::wstring out = L"\"" + w;
#ifdef _WIN32
    size_t slashes = 0;
    while (slashes < w.size() && w[w.size() - 1 - slashes] == L'\\') slashes++;
    out.append(slashes, L'\\');
#endif
    return out + L"\"";
}

// The words typed for a game started with an emulator: the game's own when it
// has some, else the install's. What NSW-Home puts on the command line itself
// is left out of them, so that nothing is said twice (or two games named): the
// full-screen switch, the game (-g <file>, or a dump's file name not given to
// a switch), the profile when NSW-Home names one, -gamer and --hide-updates
// when the install's command line has them; each also as --switch=value.
std::wstring EmuExtraArgs(const std::string& emuId, const std::string& gameId, const EmuDef& def, bool namesUser) {
    auto own = cfg.gameArgs.find(gameId);
    auto inst = cfg.emuArgs.find(emuId);
    const std::wstring typed = own != cfg.gameArgs.end() ? own->second : inst != cfg.emuArgs.end() ? inst->second : L"";
    const std::wstring fmt = def.argsFmt;
    std::vector<std::wstring> words = ArgWords(typed), kept;
    auto unquoted = [](std::wstring w) {
        w.erase(std::remove(w.begin(), w.end(), L'"'), w.end());
        return w;
    };
    auto dump = [&](const std::wstring& w) {
        static const wchar_t* const ends[] = {L".nsp", L".xci", L".nsz", L".xcz", L".nca", L".nro", L".nso"};
        for (const wchar_t* e : ends)
            if (EndsWithI(w, e)) return true;
        return false;
    };
    bool lastSwitch = false; // the word kept before is a switch, which may take this one as its value
    for (size_t i = 0; i < words.size(); i++) {
        const std::wstring w = unquoted(words[i]);
        const size_t eq = !w.empty() && w[0] == L'-' ? w.find(L'=') : std::wstring::npos;
        const std::wstring name = eq == std::wstring::npos ? w : w.substr(0, eq);
        const bool valued = (def.family == 'y' && (name == L"-g" || (namesUser && name == L"-u"))) ||
                            (def.family == 'r' && namesUser && (name == L"--profile" || name == L"-p"));
        if (valued) {
            if (eq == std::wstring::npos) i++; // and its value
            lastSwitch = false;
            continue;
        }
        if (name == L"-f" || name == L"--fullscreen" || (dump(w) && !lastSwitch)) {
            lastSwitch = false;
            continue;
        }
        if ((name == L"-gamer" || name == L"--hide-updates") && fmt.find(name) != std::wstring::npos) continue;
        kept.push_back(ArgWordOut(words[i]));
        lastSwitch = !w.empty() && w[0] == L'-' && eq == std::wstring::npos;
    }
    std::wstring out;
    for (const std::wstring& w : kept) out += (out.empty() ? L"" : L" ") + w;
    return out;
}

std::wstring EmuLaunchArgs(const std::string& emuId, const std::wstring& gameFile, const std::string& gameId) {
    const EmuDef* def = FindEmu(emuId);
    if (!def) return {};
    wchar_t user[300] = L"";
    // The words typed by the user go right before the game: before "-g <file>"
    // in the yuzu family, before the file itself in the Ryujinx family, after
    // NSW-Home's own switches either way (so that a switch of theirs that
    // takes a value gets the one typed after it, never the game).
    std::wstring fmt = def->argsFmt;
    const size_t at = fmt.find(L"%s");
    // Start the emulator as the profile the selected user is there (see the
    // rule with ProfileOf), so it loads that user's saves: by the name that
    // profile has in the emulator's own list in the Ryujinx family, by its
    // position in the list in the yuzu family (which keeps its own current
    // user when the profile is not in its list).
    const std::string profile = ProfileOf(CurUser(), *def);
    if (def->profileFmt) {
        std::wstring name = CurUser().name;
        for (const EmuProfile& p : ReadProfiles(*def, EmuDataDir(*def)))
            if (p.id == profile) name = p.name;
        // (Inside the quotes a quote of the name's takes a backslash, and so
        // does each backslash right before one or at the end: the emulator
        // must get the name as it is, or it plays as another profile.)
        std::wstring quoted = L"\"";
        size_t slashes = 0;
        for (wchar_t c : name) {
            if (c == L'"') quoted.append(slashes + 1, L'\\');
            slashes = c == L'\\' ? slashes + 1 : 0;
            quoted += c;
        }
        quoted.append(slashes, L'\\');
        quoted += L'"';
        if (!name.empty() && quoted.size() < 250) swprintf_s(user, def->profileFmt, quoted.c_str());
    } else if (def->family == 'y') {
        int index = YuzuUserIndex(*def, profile);
        if (index >= 0) swprintf_s(user, L"-u %d ", index);
    }
    if (at == std::wstring::npos) return std::wstring(user) + fmt;
    // An unpacked game is its "main" (kLooseExefs): the yuzu family opens the
    // folder from it, the Ryujinx family wants the folder itself.
    std::wstring file = gameFile;
    const size_t slash = file.find_last_of(L"\\/");
    if (def->family == 'r' && slash != std::wstring::npos && slash > 0 && _wcsicmp(file.c_str() + slash + 1, L"main") == 0)
        file.erase(slash);
    // (Put in by hand, not through a format: nothing typed is read as one.)
    fmt.replace(at, 2, L"\"" + file + L"\"");
    const std::wstring extra = EmuExtraArgs(emuId, gameId, *def, user[0] != 0);
    if (!extra.empty()) {
        size_t put = at;
        // "-g %s": the switch that names the game stays with it.
        if (put >= 3 && fmt[put - 1] == L' ' && fmt.compare(put - 3, 2, L"-g") == 0) put -= 3;
        fmt.insert(put, extra + L" ");
    }
    return std::wstring(user) + fmt;
}

// ---- first-start assistant ------------------------------------------------

void FindEmulators() {
    const std::map<std::string, std::wstring> had = cfg.emulators;
    DetectEmulators();
    // The first user is who each newly found emulator was being used as.
    for (const EmuDef* e : EmuDefs())
        if (cfg.emulators.count(e->id) && !had.count(e->id)) LinkFirstUser(*e);
}

std::string FindEmulatorIn(const std::wstring& where, std::wstring& exe) {
#if defined(__ANDROID__)
    // [android] `where` is a package name. cfg.emulators only ever holds
    // packages that are installed (it is refreshed whenever the app comes to
    // the front), so knowing the name is knowing the emulator.
    for (const auto& e : kEmus) {
        auto it = cfg.emulators.find(e.id);
        if (it != cfg.emulators.end() && it->second == where) {
            exe = where;
            return e.id;
        }
    }
    return {};
#endif
    std::wstring path = where;
    while (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/')) path.pop_back();
    if (path.empty() || !Exists(path)) return {};
    // (Where program names have no ending, a folder can carry the same name:
    // only a file is the program itself.)
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        exe = path;
        return IdentifyExe(path).id;
    }
    // A folder: the program itself is often one or two levels down (a
    // versioned folder inside the one the archive was unpacked to).
    std::vector<std::wstring> found;
    FindExes(path, 2, found);
    for (const auto& e : kEmus)
        for (const auto& f : found)
            if (IdentifyExe(f).id == e.id) {
                exe = f;
                return e.id;
            }
    return {};
}

std::string AdoptEmulator(const std::string& kind, const std::wstring& exe) {
    bool here = false;
    const std::string id = PlaceInstall(kind, exe, here);
    cfg.defaultEmu = id;
    if (cfg.gameDirs.empty()) SeedGameDirs();
    // The first user is the profile it was being used with, which has the
    // saves; its other profiles come in only when asked for (AdoptProfile).
    // (Not decided again for an emulator that was here: see InstallAdded.)
    if (!here) LinkFirstUser(*FindEmu(id));
    CurUser();
    SaveConfig();
    SyncEmu(*FindEmu(id), nullptr, true); // and it gets the users it did not have
    return id;
}

std::string InstallKeys(const std::wstring& file, const std::string& emuId) {
    // Only ever copied: the contents are not shown, logged or kept.
    std::string text;
    if (!ReadAll(file, text)) return "IO";
    if (text.size() > (1u << 20) || text.find("header_key") == std::string::npos) return "KEYS_INVALID";
    const EmuDef* emu = FindEmu(emuId);
    if (!emu) emu = &MainEmu();
    const std::wstring dir = EmuFiles(*emu) + L"\\" + emu->keysSub;
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    if (!WriteAll(dir + L"\\prod.keys", text.data(), text.size())) return "IO";
    // The per-game keys usually sit next to it; the emulator wants both.
    std::string titles;
    if (!Exists(dir + L"\\title.keys") && ReadAll(Parent(file) + L"\\title.keys", titles) && !titles.empty())
        WriteAll(dir + L"\\title.keys", titles.data(), titles.size());
    return {};
}

// ---- controllers -------------------------------------------------------------

void PadOrderLoad() {
    static bool done = false;
    if (done) return;
    done = true;
    auto it = cfg.console.find("pads.order");
    if (it != cfg.console.end()) pads::SetOrder(pads::SplitOrder(it->second));
}

void PadOrderSave(const std::vector<std::string>& ids) {
    pads::SetOrder(ids);
    cfg.console["pads.order"] = pads::JoinOrder(ids);
    SaveConfig();
}

// Makes the emulator's own controller entries follow NSW-Home's players
// (padcfg.h says what is written). Returns the players whose pad the emulator
// has no entry for.
// `forGame`: a game is about to start, so the pad in hand is player 1 and the
// others follow in their order (pads::ListForGame); "pads.follow" = "off" in
// the configuration keeps the remembered order for games too.
// `titleId`: that game. Ryubing runs a game with games\<title id>\Config.json
// when there is one (MainWindowViewModel.InitializeUserConfig), input
// included unless that file says "use_input_global_config"; it is given the
// same players as the main file.
static padcfg::Result PadOrderApply(const EmuDef& e, bool checkOnly, bool forGame = false, const std::string& titleId = {}) {
    PadOrderLoad();
    if (NoFiles(e)) return {}; // [android]
    const auto follow = cfg.console.find("pads.follow");
    const bool hand = forGame && !(follow != cfg.console.end() && follow->second == "off");
    const std::vector<pads::Pad> list = hand ? pads::ListForGame() : pads::List();
    // No pad to be seen (none is connected, or this front end reads pads its
    // own way and has not said which are there): the emulator's settings
    // stay as the user left them.
    bool any = false;
    for (const auto& p : list) any = any || p.kind != pads::Kind::Keyboard;
    if (!any) {
        padcfg::Result none;
        none.ok = true;
        return none;
    }
    const std::vector<padcfg::Want> wants = padcfg::WantsFrom(list);
    const std::wstring dir = EmuFiles(e);
    if (e.family != 'r') return padcfg::ApplyYuzu(dir + L"\\config\\qt-config.ini", wants, checkOnly);
    padcfg::Result r = padcfg::ApplyRyujinx(dir + L"\\Config.json", wants, checkOnly);
    std::string id = titleId;
    for (auto& c : id) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const std::wstring own = dir + L"\\games\\" + Widen(id) + L"\\Config.json";
    if (id.size() == 16 && Exists(own)) {
        const padcfg::Result g = padcfg::ApplyRyujinx(own, wants, checkOnly);
        r.changed = r.changed || g.changed;
        r.made += g.made;
        for (int p : g.missing)
            if (std::find(r.missing.begin(), r.missing.end(), p) == r.missing.end()) r.missing.push_back(p);
    }
    return r;
}

void PadsForGame(const std::string& emuId, const std::string& titleId) {
    const EmuDef* def = emuId.empty() ? &MainEmu() : FindEmu(emuId);
    if (def) PadOrderApply(*def, false, true, titleId);
}

bool PadsUnknown(std::vector<int>& players, std::wstring& emulator) {
    const EmuDef& e = MainEmu();
    emulator = EmuName(e.id);
    const padcfg::Result r = PadOrderApply(e, true);
    players = r.missing;
    return r.ok;
}

// The controller settings waiting to be written (padwish.h) go into this
// emulator's file. True when the file now holds every one of them.
static bool PadWishesApply(const EmuDef& e) {
    if (NoFiles(e)) return false; // [android]
    const std::wstring file = EmuFiles(e) + (e.family == 'r' ? L"\\Config.json" : L"\\config\\qt-config.ini");
    const padcfg::Family family = e.family == 'r' ? padcfg::Family::Ryujinx : padcfg::Family::Yuzu;
    const auto wish = [](const char* key) {
        auto it = cfg.console.find(std::string("pads.wish.") + key);
        return it == cfg.console.end() ? std::string() : it->second;
    };
    bool all = true;
    std::string w = wish("rumble");
    if (!w.empty()) all = padcfg::RumbleSet(file, family, w == "on") && all;
    w = wish("keyboard");
    if (!w.empty()) all = padcfg::SwitchSet(file, family, padcfg::Switch::Keyboard, w == "on") && all;
    w = wish("mouse");
    if (!w.empty()) all = padcfg::SwitchSet(file, family, padcfg::Switch::Mouse, w == "on") && all;
    w = wish("mouse_speed");
    // (An emulator without that number simply has nothing to take.)
    if (!w.empty() && padcfg::MouseSpeedGet(file, family) >= 0) all = padcfg::MouseSpeedSet(file, family, atoi(w.c_str())) && all;
    return all;
}

std::wstring PadEmuName() {
    return EmuName(MainEmu().id);
}

void PadWishesApplyMain() {
    bool any = false;
    for (const auto& kv : cfg.console) any = any || kv.first.compare(0, 10, "pads.wish.") == 0;
    if (!any || !PadWishesApply(MainEmu())) return;
    for (auto it = cfg.console.begin(); it != cfg.console.end();)
        it = it->first.compare(0, 10, "pads.wish.") == 0 ? cfg.console.erase(it) : std::next(it);
    SaveConfig();
}

std::wstring EmuFilesFor(const std::string& emuId) {
    const EmuDef* e = FindEmu(emuId);
    return e ? EmuFiles(*e) : std::wstring();
}

void PrepareEmulator(const std::string& emuId, int screenX, int screenY, const std::string& titleId, const std::wstring& gameFile) {
    const EmuDef* def = FindEmu(emuId);
    if (!def || NoFiles(*def)) return; // [android]
    // The user the game is about to be started as has to be in its list.
    SyncEmu(*def, nullptr, true);
    // Player 1 is the pad the game was started with; the others follow in
    // the order NSW-Home has them.
    PadsForGame(emuId, titleId);
    // Vibration, keyboard and mouse as chosen in Settings while a game was open.
    if (def == &MainEmu()) PadWishesApplyMain();
    else PadWishesApply(*def);
    if (def->family != 'r') {
        // Its interface asks questions that would stay hidden under the launch
        // screen: which user plays (we pass that), and whether to update. A
        // game paused "in the background" would never draw its first picture
        // either, since the launch screen is what has the foreground.
        // The file is written whole by the emulator and is complete after its
        // first start; before that, these lines alone are a valid file, and
        // its folder existing keeps Eden from offering to import another
        // emulator's data at its first start.
        const std::wstring dir = EmuDataDir(*def) + L"\\config";
        if (!Exists(EmuDataDir(*def))) return;
        std::vector<std::pair<std::string, std::string>> wanted = {
            {"UI.select_user_on_boot", "false"}, {"UI.check_for_updates", "false"}, {"UI.pauseWhenInBackground", "false"}};
        if (!Exists(dir + L"\\qt-config.ini")) {
            CreateDirectoryW(dir.c_str(), nullptr);
            yuzucfg::Seed(dir + L"\\qt-config.ini", wanted);
            return;
        }
        // The game's own folder in external_content_dirs (issue #30), for the
        // emulators whose source reads that list once at start-up and looks
        // through every folder below each entry: Eden, Lichii and Eglantine
        // (src/core/hle/service/filesystem/filesystem.cpp CreateFactories,
        // called from services.cpp when the system starts; registered_cache.cpp
        // ExternalContentProvider::ScanDirectory). A start with -g does not
        // wait for their game-list scan, the only other thing that finds an
        // update or DLC lying next to the game (Lichii's main_window.cpp boots
        // the game right after starting the scan): without this the game ran
        // without its update, and so without the mods made for that update.
        // Only a folder that is not listed yet (nor one above it) is added.
        // (content::yuzu::LaunchExtDir, tested by tools\extdirs_test.sh.)
        // (Not done, the game starts as before: without what lies next to it.)
        content::yuzu::LaunchExtDir(EmuKind(emuId), dir + L"\\qt-config.ini", gameFile);
        if (!yuzucfg::Open(dir + L"\\qt-config.ini")) return;
        // Its window is never on screen (the game's picture is shown inside
        // ours), so nothing may open that only that window could show. A
        // screenshot must not ask where to save; and the pad combinations it
        // reads even without the focus, which would leave full screen, pause,
        // stop, restart or exit emulation or open a file dialog, are emptied
        // (the keyboard's are kept from it while a game runs, see main.cpp).
        wanted.push_back({"UI.Screenshots\\enable_screenshot_save_as", "false"});
        std::vector<std::string> shortcuts = {"Continue\\Pause%20Emulation", "Fullscreen", "Load\\Remove%20Amiibo", "Restart%20Emulation",
                                              "Stop%20Emulation", "Exit%20Eden", "Exit%20eden", "Exit%20suyu", "Exit%20citron",
                                              "Exit%20sudachi", "Exit%20yuzu", "Exit%20Lichii", "Exit%20lichii",
                                              "Exit%20Eglantine", "Exit%20eglantine"};
        // A fork added by hand calls that one after itself: under the name of
        // its folder and under its program's (only what its file holds is changed).
        if (const EmuInstall* in = InstallOf(emuId))
            if (in->custom)
                for (const std::wstring& own : {in->dir, FileStem(cfg.emulators[emuId])})
                    if (!own.empty() && own.find_first_of(L" %\\/") == std::wstring::npos) shortcuts.push_back("Exit%20" + Narrow(own));
        for (const std::string& name : shortcuts)
            wanted.push_back({std::string("UI.Shortcuts\\Main%20Window\\") + name + "\\Controller_KeySeq", ""});
        std::vector<std::pair<std::string, std::string>> changes;
        for (const auto& w : wanted) {
            // (What each is when the file leaves it at its default: the update
            // check and asking where to save are on, the pad combinations set.)
            const bool onByDefault = w.first == "UI.check_for_updates" || w.second.empty() || w.first.find("save_as") != std::string::npos;
            if (yuzucfg::Has(w.first) && yuzucfg::Effective(w.first, onByDefault ? "true" : "false") != w.second) changes.push_back(w);
        }
        if (!changes.empty()) yuzucfg::SetMany(changes);
        return;
    }
    const std::wstring path = EmuDataDir(*def) + L"\\Config.json";
    std::string text;
    if (!ReadAll(path, text)) return;
    bool changed = false;
    for (const char* key : {"\"show_console\": true", "\"check_updates_on_start\": true"}) {
        size_t at = text.find(key);
        if (at == std::string::npos) continue;
        text.replace(at + strlen(key) - 4, 4, "false");
        changed = true;
    }
    // Where its window opens: on the menu's screen, under the launch screen.
    const std::pair<const char*, int> places[] = {{"\"window_position_x\":", screenX + 8},
                                                  {"\"window_position_y\":", screenY + 8}};
    for (const auto& pl : places) {
        size_t at = text.find(pl.first);
        if (at == std::string::npos) continue;
        size_t from = at + strlen(pl.first), to = text.find_first_of(",\r\n}", from);
        if (to == std::string::npos) continue;
        std::string want = " " + std::to_string(pl.second);
        if (text.compare(from, to - from, want) != 0) {
            text.replace(from, to - from, want);
            changed = true;
        }
    }
    if (!changed) return;
    if (!Exists(path + L".dockside-backup")) CopyFileW(path.c_str(), (path + L".dockside-backup").c_str(), TRUE);
    WriteAll(path, text.data(), text.size());
}

void PlaceEmulatorWindow(const std::string& emuId, int x, int y, int screenWidth, int screenNumber) {
    const EmuDef* def = FindEmu(emuId);
    if (!def || def->family != 'y') return;
    const std::wstring dir = EmuDataDir(*def) + L"\\config", path = dir + L"\\window_state.ini";
    if (!Exists(dir)) return;
    // What Qt's QWidget::saveGeometry writes (version 3; the layout was
    // checked against the entry in a file Citron wrote): a magic number, the
    // version, the window's rectangle with and without its frame (left, top,
    // right, bottom), the number of its screen, two flags (maximised, full
    // screen), that screen's width, and the rectangle without frame again;
    // all big-endian. Restoring refuses the entry when the screen's width
    // differs much from the stored one and pulls the window onto the numbered
    // screen when the rectangle is elsewhere, so all three must agree.
    std::string blob;
    auto put = [&](long long v, int bytes) {
        for (int i = bytes - 1; i >= 0; i--) blob += static_cast<char>((v >> (8 * i)) & 0xFF);
    };
    const int w = (std::min)(1280, screenWidth - 120), h = w * 9 / 16, fx = x + 40, fy = y + 40;
    auto rect = [&](int l, int t, int rw, int rh) {
        put(l, 4), put(t, 4), put(l + rw - 1, 4), put(t + rh - 1, 4);
    };
    put(0x1D9D0CB, 4), put(3, 2), put(0, 2);
    rect(fx, fy, w + 16, h + 39);
    rect(fx + 8, fy + 31, w, h);
    put(screenNumber, 4), put(0, 1), put(0, 1), put(screenWidth, 4);
    rect(fx + 8, fy + 31, w, h);
    // In the file every byte is written as \x and its hexadecimal value, which
    // the reader accepts for any byte and which needs none of the format's
    // special cases.
    std::string line = "geometry=@ByteArray(";
    for (unsigned char c : blob) {
        char hex[8];
        snprintf(hex, sizeof hex, "\\x%x", c);
        line += hex;
    }
    line += ")";

    std::string text;
    const bool had = ReadAll(path, text);
    const std::string eol = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    std::string out = text;
    size_t sec = out.find("[General]"), at = std::string::npos;
    if (sec != std::string::npos) {
        // The key at the start of a line, inside this section.
        size_t next = out.find("\n[", sec);
        for (size_t p = out.find("\ngeometry=", sec); p != std::string::npos && (next == std::string::npos || p < next);
             p = std::string::npos)
            at = p + 1;
    }
    if (at != std::string::npos) {
        size_t end = out.find_first_of("\r\n", at);
        out.replace(at, (end == std::string::npos ? out.size() : end) - at, line);
    } else if (sec != std::string::npos) {
        size_t nl = out.find('\n', sec);
        if (nl == std::string::npos) out += eol + line + eol;
        else out.insert(nl + 1, line + eol);
    } else {
        out = "[General]" + eol + line + eol + out;
    }
    if (out == text) return;
    if (had && !Exists(path + L".dockside-backup")) CopyFileW(path.c_str(), (path + L".dockside-backup").c_str(), TRUE);
    WriteAll(path, out.data(), out.size());
}

std::wstring EmuConfigPath() {
    // A run pointed at its own data folder (development, tests) only ever
    // works on the copy there, so the real file cannot be written by accident;
    // without a copy the emulator's settings simply show as unavailable.
    const EmuDef& e = MainEmu();
    return EmuFiles(e) + (e.family == 'r' ? L"\\Config.json" : L"\\config\\qt-config.ini");
}

std::string EmuConfigKind() {
    // (Another install of an emulator has that emulator's settings; a fork
    // added by hand, what the whole family is known to share.)
    const EmuDef& e = MainEmu();
    return e.family == 'r' ? std::string() : EmuKind(e.id);
}

std::wstring SaveDataDir() {
    const EmuDef& e = MainEmu();
    std::wstring d = EmuDataDir(e) + (e.family == 'r' ? L"\\bis\\user\\save" : L"\\nand\\user\\save");
    return Exists(d) ? d : std::wstring();
}

std::wstring ScreenshotDir() {
    std::vector<std::wstring> shots = ListScreenshots();
    return shots.empty() ? std::wstring() : Parent(shots[0]);
}

bool DiskSpace(const std::wstring& path, uint64_t& free, uint64_t& total) {
    ULARGE_INTEGER avail, all;
    if (path.empty() || !GetDiskFreeSpaceExW(path.c_str(), &avail, &all, nullptr)) return false;
    free = avail.QuadPart;
    total = all.QuadPart;
    return true;
}

std::string NowIso() {
    SYSTEMTIME st;
    GetSystemTime(&st);
    char b[40];
    snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02dZ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute,
             st.wSecond);
    return b;
}

void LoadConfig() {
    // Read again in the same run (data brought from a folder, everything
    // erased): the installs and names of the configuration being replaced go
    // with it. Entries stay in the list, since their `def` may be pointed at.
    {
        std::lock_guard<std::mutex> hold(installsLock);
        for (auto& in : installs) in.gone = true;
    }
    emuNames.clear();
    Json j;
    bool fresh = !LoadJson(DataDir() + L"\\config.json", j) || j.type != Json::Obj;
    if (fresh) FirstRun();
    cfg.dark = j.boolean("dark", false);
    cfg.clock24 = j.boolean("clock24", false);
    cfg.sounds = j.boolean("sounds", true);
    cfg.swapAB = j.boolean("swapAB", false);
    cfg.fullscreen = j.boolean("fullscreen", true);
    cfg.monitor = static_cast<int>(j.number("monitor", -1));
    cfg.menuStyle = j.number("menuStyle", 1) == 2 ? 2 : 1;
    cfg.identical = j.boolean("identical", true);
    cfg.setupDone = j.boolean("setupDone", false);
    cfg.friendsAsked = j.boolean("friendsAsked", false);
    if (const Json* k = j.get("captureKey")) cfg.captureKey = k->str;
    cfg.steamGridDbApiKey = j.s("steamGridDbApiKey");
    cfg.steamGridDbResolution = j.number("steamGridDbResolution", 1024) == 512 ? 512 : 1024;
    cfg.homeKeyboardKeys.clear();
    if (const Json* a = j.get("homeKeyboardKeys"))
        for (const Json& key : a->arr)
            if (key.type == Json::Num && key.num >= 8 && key.num <= 255)
                cfg.homeKeyboardKeys.push_back(static_cast<int>(key.num));
    std::sort(cfg.homeKeyboardKeys.begin(), cfg.homeKeyboardKeys.end());
    cfg.homeKeyboardKeys.erase(std::unique(cfg.homeKeyboardKeys.begin(), cfg.homeKeyboardKeys.end()), cfg.homeKeyboardKeys.end());
    const double homePadButtons = j.number("homePadButtons", 0);
    cfg.homePadButtons = homePadButtons >= 0 && homePadButtons <= 0xFFFF ? static_cast<uint32_t>(homePadButtons) : 0;
    cfg.defaultEmu = j.s("defaultEmu");
    cfg.currentUser = static_cast<int>(j.number("currentUser", 0));
    if (const Json* a = j.get("users"))
        for (const auto& u : a->arr)
            if (u.s("id").size() == 32) {
                cfg.users.push_back({u.s("id"), Widen(u.s("name")), {}, u.s("friendCode")});
                if (const Json* links = u.get("emu"))
                    for (const auto& kv : links->obj)
                        if (kv.second.str.size() == 32) cfg.users.back().emu[kv.first] = kv.second.str;
            }
    if (const Json* a = j.get("pcGames"))
        for (const auto& g : a->arr)
            if (!g.s("id").empty() && !g.s("exe").empty())
                cfg.pcGames.push_back({g.s("id"), Widen(g.s("exe")), Widen(g.s("name")), Widen(g.s("args")), Widen(g.s("aumid")),
                                       g.s("art"), g.s("launcher"), g.boolean("nativeWindow", false)});
    cfg.ownFirmware = Widen(j.s("ownFirmware"));
    cfg.ownKeys = Widen(j.s("ownKeys"));
    cfg.title = Widen(j.s("title"));
    {
        const int sort = static_cast<int>(j.number("allSort", 0));
        cfg.allSort = sort >= 0 && sort <= 3 ? sort : 0;
    }
    cfg.groups.clear();
    {
        const double seq = j.number("groupSeq", 1);
        cfg.groupSeq = seq >= 1 && seq < kGroupSeqMax ? static_cast<int>(seq) : 1;
    }
    if (const Json* a = j.get("groups"))
        for (const Json& g : a->arr) {
            if (g.s("id").empty() || static_cast<int>(cfg.groups.size()) >= kMaxGroups) continue;
            // (A second group with the same id, from a config edited by hand, is dropped.)
            const std::string gid = g.s("id");
            if (std::any_of(cfg.groups.begin(), cfg.groups.end(), [&](const Group& o) { return o.id == gid; })) continue;
            Group gr{gid, g.s("created"), Widen(g.s("name")), {}};
            // The name as the keyboard would give it: trimmed, at most kGroupNameMax
            // characters, and never empty.
            while (!gr.name.empty() && gr.name.back() == L' ') gr.name.pop_back();
            while (!gr.name.empty() && gr.name.front() == L' ') gr.name.erase(gr.name.begin());
            if (gr.name.size() > static_cast<size_t>(kGroupNameMax)) gr.name.resize(kGroupNameMax);
            if (gr.name.empty()) gr.name = L"Grupo";
            if (const Json* m = g.get("members"))
                for (const Json& id : m->arr)
                    if (id.type == Json::Str && !id.str.empty() && static_cast<int>(gr.members.size()) < kMaxGroupTitles &&
                        std::find(gr.members.begin(), gr.members.end(), id.str) == gr.members.end())
                        gr.members.push_back(id.str);
            // (An id number at or above the next one is moved past.)
            if (gr.id.size() > 1 && gr.id.size() <= 10 && gr.id[0] == 'g' &&
                std::all_of(gr.id.begin() + 1, gr.id.end(), [](char ch) { return ch >= '0' && ch <= '9'; })) {
                const long long n = atoll(gr.id.c_str() + 1);
                if (n + 1 < kGroupSeqMax) cfg.groupSeq = (std::max)(cfg.groupSeq, static_cast<int>(n + 1));
            }
            cfg.groups.push_back(std::move(gr));
        }
    if (const Json* a = j.get("gameDirs"))
        for (const auto& d : a->arr) cfg.gameDirs.push_back(Widen(d.str));
    if (const Json* o = j.get("emulators"))
        for (const auto& kv : o->obj) cfg.emulators[kv.first] = Widen(kv.second.str);
#if !defined(__ANDROID__)
    // What version 0.1.0 has no place for (see SaveConfig): further installs
    // of an emulator, programs added by hand, the names given to either, and
    // emulators its table lacks. An entry that makes no sense is left out.
    if (const Json* a = j.get("emuInstalls"))
        for (const Json& in : a->arr) {
            const std::string id = in.s("id");
            const std::wstring name = Widen(in.s("name")), exe = Widen(in.s("exe"));
            if (const EmuDef* known = TableEmu(id)) {
                if (!exe.empty() && !cfg.emulators.count(id)) cfg.emulators[id] = exe;
                if (!name.empty() && name != known->label) emuNames[id] = name;
                continue;
            }
            const EmuDef* base = TableEmu(in.s("base"));
            if (!base || exe.empty() || !InstallIdOk(id) || InstallOf(id)) continue;
            NewInstall(id, *base, in.boolean("custom", false), name, Widen(in.s("dir")), Widen(in.s("data")));
            cfg.emulators[id] = exe;
        }
#endif
    if (const Json* o = j.get("perGame"))
        for (const auto& kv : o->obj) cfg.perGame[kv.first] = kv.second.str;
    cfg.emuArgs.clear();
    cfg.gameArgs.clear();
    if (const Json* o = j.get("emuArgs"))
        for (const auto& kv : o->obj)
            if (!kv.second.str.empty()) cfg.emuArgs[kv.first] = Widen(kv.second.str);
    if (const Json* o = j.get("gameArgs"))
        for (const auto& kv : o->obj)
            if (!kv.second.str.empty()) cfg.gameArgs[kv.first] = Widen(kv.second.str);
    if (const Json* o = j.get("console"))
        for (const auto& kv : o->obj) cfg.console[kv.first] = kv.second.str;
    if (const Json* o = j.get("played"))
        for (const auto& kv : o->obj)
            cfg.played[kv.first] = {kv.second.s("last"), static_cast<uint64_t>(kv.second.number("seconds", 0))};
    if (const Json* a = j.get("playFolded"))
        for (const Json& id : a->arr)
            if (!id.str.empty()) cfg.playFolded.push_back(id.str);

    // Earlier versions knew one "ryujinx" and one "yuzu"; each program gets
    // its own identity, once.
    const bool renamed = !fresh && j.number("emuIdent", 0) < 1;
    if (renamed) ReIdentify();
    // A default that is not configured (the file comes back from version
    // 0.1.0, which drops the installs it does not know but keeps the default's
    // id; or it was edited by hand): the one everything would fall back to.
    if (!cfg.emulators.empty() && !cfg.emulators.count(cfg.defaultEmu)) cfg.defaultEmu = FallbackEmu();
    size_t before = cfg.users.size();
    if (cfg.users.empty()) {
        // One user, with no name and a plain picture (the assistant offers
        // both, and neither is needed), who in each emulator is the profile it
        // was being used with: the player's saves are that profile's. The id
        // is the one every Ryujinx starts with.
        cfg.users.push_back({kStockUserId, L"", {}, {}});
        DeleteFileW(AvatarPath(cfg.users[0].id).c_str()); // (drawn again below)
        for (const EmuDef* e : EmuDefs())
            if (cfg.emulators.count(e->id)) LinkFirstUser(*e);
    }
    // Every user has a friend code; those made before there were any get theirs now.
    bool coded = false;
    for (User& u : cfg.users)
        if (u.friendCode.size() != 12) {
            u.friendCode = NewFriendCode();
            coded = true;
        }
    // Every user has a picture file too (a profile made in an emulator needs
    // one): a missing one is drawn again, plain for a user without a nickname.
    for (size_t i = 0; i < cfg.users.size(); i++)
        if (!Exists(AvatarPath(cfg.users[i].id))) {
            if (cfg.users[i].name.empty()) gfx::MakeAvatar(L"", gfx::rgb(0x8C8C8C), L"", AvatarPath(cfg.users[i].id));
            else DefaultAvatar(cfg.users[i], i);
        }
    CurUser();
    // A removed user's picture cannot always be deleted on the spot (it may be
    // on screen at that moment); what was left behind goes at the next start.
    for (const auto& e : ListDir(DataDir() + L"\\avatars")) {
        // <id>.jpg, and the original and framing kept with it (<id>.src.<ext>, <id>.frame).
        if (e.dir || e.name.size() < 36 || e.name[32] != L'.' ||
            (!(e.name.size() == 36 && EndsWithI(e.name, L".jpg")) && e.name.compare(32, 5, L".src.") &&
             e.name.compare(32, std::wstring::npos, L".frame")))
            continue;
        std::string id = Narrow(e.name.substr(0, 32));
        bool owned = false;
        for (const auto& u : cfg.users) owned = owned || u.id == id;
        if (!owned) DeleteFileW((DataDir() + L"\\avatars\\" + e.name).c_str());
    }
    // The same for the picture of a PC game that was removed.
    const std::wstring icons = DataDir() + L"\\icons\\";
    for (const auto& e : ListDir(DataDir() + L"\\icons")) {
        if (e.dir || e.name.rfind(L"pc_", 0) != 0 || !EndsWithI(e.name, L".png")) continue;
        bool owned = false;
        for (const auto& g : cfg.pcGames) {
            const std::wstring file = icons + e.name;
            owned = owned || !_wcsicmp(PcIconFile(g.id).c_str(), file.c_str());
            const std::wstring steamGrid = PcSteamGridFile(g.id, PcSteamGridToken(g));
            owned = owned || (!steamGrid.empty() && !_wcsicmp(steamGrid.c_str(), file.c_str()));
        }
        if (!owned) DeleteFileW((icons + e.name).c_str());
    }
    if (fresh || renamed || coded || cfg.users.size() != before) SaveConfig();
}

void SaveConfig() {
    std::string o = "{\n";
    auto flag = [&](const char* k, bool v) { o += std::string("  \"") + k + "\": " + (v ? "true" : "false") + ",\n"; };
    flag("dark", cfg.dark);
    flag("clock24", cfg.clock24);
    flag("sounds", cfg.sounds);
    flag("swapAB", cfg.swapAB);
    flag("fullscreen", cfg.fullscreen);
    flag("identical", cfg.identical);
    flag("setupDone", cfg.setupDone);
    flag("friendsAsked", cfg.friendsAsked);
    o += "  \"monitor\": " + std::to_string(cfg.monitor) + ",\n";
    o += "  \"captureKey\": " + Quote(cfg.captureKey) + ",\n";
    o += "  \"steamGridDbApiKey\": " + Quote(cfg.steamGridDbApiKey) + ",\n";
    o += "  \"steamGridDbResolution\": " + std::to_string(cfg.steamGridDbResolution) + ",\n";
    o += "  \"homeKeyboardKeys\": [";
    for (size_t i = 0; i < cfg.homeKeyboardKeys.size(); i++)
        o += std::string(i ? ", " : "") + std::to_string(cfg.homeKeyboardKeys[i]);
    o += "],\n  \"homePadButtons\": " + std::to_string(cfg.homePadButtons) + ",\n";
    o += "  \"emuIdent\": 1,\n";
    o += "  \"menuStyle\": " + std::to_string(cfg.menuStyle) + ",\n";
    o += "  \"defaultEmu\": " + Quote(cfg.defaultEmu) + ",\n";
    o += "  \"currentUser\": " + std::to_string(cfg.currentUser) + ",\n  \"users\": [";
    for (size_t i = 0; i < cfg.users.size(); i++) {
        const User& u = cfg.users[i];
        o += std::string(i ? ", " : "") + "{\"id\": " + Quote(u.id) + ", \"name\": " + Quote(u.name) +
             ", \"friendCode\": " + Quote(u.friendCode);
        // Which profile of each emulator's own the user stands for (see ProfileOf).
        for (const auto& kv : u.emu)
            o += (kv.first == u.emu.begin()->first ? ", \"emu\": {" : ", ") + Quote(kv.first) + ": " + Quote(kv.second);
        o += u.emu.empty() ? "}" : "}}";
    }
    o += "],\n";
    o += "  \"title\": " + Quote(cfg.title) + ",\n";
    o += "  \"allSort\": " + std::to_string(cfg.allSort) + ",\n  \"groupSeq\": " + std::to_string(cfg.groupSeq) + ",\n";
    o += "  \"groups\": [";
    for (size_t i = 0; i < cfg.groups.size(); i++) {
        const Group& g = cfg.groups[i];
        o += std::string(i ? ",\n    " : "\n    ") + "{\"id\": " + Quote(g.id) + ", \"name\": " + Quote(g.name) +
             ", \"created\": " + Quote(g.created) + ", \"members\": [";
        for (size_t k = 0; k < g.members.size(); k++) o += (k ? ", " : "") + Quote(g.members[k]);
        o += "]}";
    }
    o += cfg.groups.empty() ? "],\n" : "\n  ],\n";
    o += "  \"ownFirmware\": " + Quote(cfg.ownFirmware) + ",\n  \"ownKeys\": " + Quote(cfg.ownKeys) + ",\n";
    o += "  \"pcGames\": [";
    for (size_t i = 0; i < cfg.pcGames.size(); i++)
        o += std::string(i ? ", " : "") + "{\"id\": " + Quote(cfg.pcGames[i].id) + ", \"exe\": " + Quote(cfg.pcGames[i].exe) +
             ", \"name\": " + Quote(cfg.pcGames[i].name) + ", \"args\": " + Quote(cfg.pcGames[i].args) +
             (cfg.pcGames[i].aumid.empty() ? std::string() : ", \"aumid\": " + Quote(cfg.pcGames[i].aumid)) +
             (cfg.pcGames[i].art.empty() ? std::string() : ", \"art\": " + Quote(cfg.pcGames[i].art)) +
             (cfg.pcGames[i].launcher.empty() ? std::string() : ", \"launcher\": " + Quote(cfg.pcGames[i].launcher)) +
             (cfg.pcGames[i].nativeWindow ? ", \"nativeWindow\": true" : "") + "}";
    o += "],\n";
    o += "  \"gameDirs\": [";
    for (size_t i = 0; i < cfg.gameDirs.size(); i++) o += (i ? ", " : "") + Quote(cfg.gameDirs[i]);
    // "emulators" is what version 0.1.0 reads, and it must find nothing there
    // but emulators of its own table: with any other id in it, it shows an
    // emulator without a name and, when that id is the default or sorts first,
    // cannot start a game. So every other install goes into "emuInstalls"
    // (which that version ignores, and drops when it saves), together with the
    // names given by hand. The default and a game's own emulator may name such
    // an install: 0.1.0 then falls back to one it knows. The key is only
    // written when there is something in it.
    o += "],\n  \"emulators\": {";
    bool first = true;
    std::string more;
    for (const auto& kv : cfg.emulators) {
        const EmuInstall* in = InstallOf(kv.first);
        auto named = emuNames.find(kv.first);
        if (OldTableId(kv.first)) {
            o += (first ? "" : ", ") + Quote(kv.first) + ": " + Quote(kv.second);
            first = false;
            if (named == emuNames.end()) continue;
        }
        more += std::string(more.empty() ? "\n    " : ",\n    ") + "{\"id\": " + Quote(kv.first);
        if (in) more += ", \"base\": " + Quote(in->base) + (in->custom ? ", \"custom\": true" : "");
        if (named != emuNames.end()) more += ", \"name\": " + Quote(named->second);
        if (!OldTableId(kv.first)) more += ", \"exe\": " + Quote(kv.second);
        if (in && in->custom) more += ", \"dir\": " + Quote(in->dir) + ", \"data\": " + Quote(in->data);
        more += "}";
    }
    if (!more.empty()) o += "},\n  \"emuInstalls\": [" + more + "\n  ";
    o += more.empty() ? "},\n  \"perGame\": {" : "],\n  \"perGame\": {";
    first = true;
    for (const auto& kv : cfg.perGame) {
        o += (first ? "" : ", ") + Quote(kv.first) + ": " + Quote(kv.second);
        first = false;
    }
    // Extra words for an install's command line and a game's own (see
    // EmuLaunchArgs): the keys are only written when there is something in them.
    for (const auto* m : {&cfg.emuArgs, &cfg.gameArgs}) {
        if (m->empty()) continue;
        o += std::string("},\n  \"") + (m == &cfg.emuArgs ? "emuArgs" : "gameArgs") + "\": {";
        first = true;
        for (const auto& kv : *m) {
            o += (first ? "" : ", ") + Quote(kv.first) + ": " + Quote(kv.second);
            first = false;
        }
    }
    o += "},\n  \"console\": {";
    first = true;
    for (const auto& kv : cfg.console) {
        o += (first ? "" : ", ") + Quote(kv.first) + ": " + Quote(kv.second);
        first = false;
    }
    o += "},\n  \"played\": {";
    first = true;
    for (const auto& kv : cfg.played) {
        o += (first ? "" : ", ") + Quote(kv.first) + ": {\"last\": " + Quote(kv.second.last) +
             ", \"seconds\": " + std::to_string(kv.second.seconds) + "}";
        first = false;
    }
    o += "},\n  \"playFolded\": [";
    for (size_t k = 0; k < cfg.playFolded.size(); k++) o += (k ? ", " : "") + Quote(cfg.playFolded[k]);
    o += "]\n}\n";
    WriteAll(DataDir() + L"\\config.json", o.data(), o.size());
}

// ---- a running game's time, kept while it runs ------------------------------
// A session's time goes into cfg.played when the game ends. NSW-Home can end
// first without being asked (swiped away in a handheld's task switcher, ended
// from the Task Manager, the power gone): so while a game runs its time so far
// is written once a minute (NSWHOME_PLAYCHECK: seconds, for the tests) to a
// record of its own, play-<pid>.json in the data folder, a whole new file each
// time as config.json is, and the next start adds what a record says once the
// program that wrote it is gone (FoldLeftPlay). A record is taken to be added
// by renaming it, which only one program can do; and a session's id goes into
// config.json ("playFolded") in the same write that adds its time, so that a
// record still there after that write (an end in between) is not counted again.
namespace {

constexpr size_t kFoldedKept = 32;

struct PlayState {
    std::mutex m;
    std::condition_variable wake;
    std::thread clock; // writes the record while the game runs (none with a test's clock)
    bool stop = false;
    bool on = false; // a session is running
    std::string user, game, id, start, born;
    std::wstring path;
    uint64_t base = 0;            // the clock at the session's start, ms
    uint64_t written = 0;         // the clock when the record was last written
    uint64_t (*now)() = nullptr;  // a test's clock (PlayTestClock)
    unsigned seq = 0;
    ~PlayState() { StopClock(); }
    void StopClock() {
        {
            std::lock_guard<std::mutex> hold(m);
            stop = true;
        }
        wake.notify_all();
        if (clock.joinable()) clock.join();
    }
} play;

uint64_t PlayNow() { return play.now ? play.now() : GetTickCount64(); }

uint64_t PlayEvery() {
    const long s = wcstol(Env(L"NSWHOME_PLAYCHECK").c_str(), nullptr, 10);
    return (s > 0 ? static_cast<uint64_t>(s) : 60) * 1000;
}

uint32_t OwnPid() {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<uint32_t>(getpid());
#endif
}

// When the program `pid` was started, as the system counts it: 0 when no such
// program runs, 1 when one runs whose start cannot be read.
uint64_t ProcessBirth(uint32_t pid) {
#ifdef _WIN32
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED ? 1 : 0;
    FILETIME made, ended, kernel, user;
    DWORD code = 0;
    uint64_t born = 1;
    if (GetProcessTimes(h, &made, &ended, &kernel, &user))
        born = (static_cast<uint64_t>(made.dwHighDateTime) << 32) | made.dwLowDateTime;
    if (GetExitCodeProcess(h, &code) && code != STILL_ACTIVE) born = 0; // ended, still held open somewhere
    CloseHandle(h);
    return born;
#else
    char path[40];
    snprintf(path, sizeof path, "/proc/%u/stat", pid);
    if (FILE* f = fopen(path, "rb")) {
        char b[1024];
        const size_t n = fread(b, 1, sizeof b - 1, f);
        fclose(f);
        b[n] = 0;
        // "pid (name) state ppid ...": the 22nd field is its start, in clock ticks after boot.
        const char* p = strrchr(b, ')');
        if (!p) return 1;
        if (p[1] == ' ' && (p[2] == 'Z' || p[2] == 'X')) return 0; // ended, not yet waited for
        for (int field = 2; field < 22 && *p; p++)
            if (*p == ' ') field++;
        const unsigned long long t = strtoull(p, nullptr, 10);
        return t > 1 ? t : 1;
    }
    return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM ? 1 : 0;
#endif
}

// (play.m held)
void WritePlayRecord() {
    const uint64_t at = PlayNow();
    const std::string o = "{\"id\": " + Quote(play.id) + ", \"pid\": " + std::to_string(OwnPid()) +
                          ", \"born\": " + Quote(play.born) + ", \"user\": " + Quote(play.user) +
                          ", \"game\": " + Quote(play.game) + ", \"start\": " + Quote(play.start) +
                          ", \"at\": " + Quote(NowIso()) + ", \"seconds\": " + std::to_string((at - play.base) / 1000) +
                          "}\n";
    WriteAll(play.path, o.data(), o.size());
    play.written = at;
}

void PlayClockRuns() {
    const uint64_t every = PlayEvery();
    std::unique_lock<std::mutex> hold(play.m);
    while (!play.stop) {
        const uint64_t since = PlayNow() - play.written;
        if (play.on && since >= every) {
            WritePlayRecord();
            continue;
        }
        play.wake.wait_for(hold, std::chrono::milliseconds(play.on ? every - since : every));
    }
}

// The id of the session stopped; empty when none ran.
std::string PlayStop() {
    play.StopClock();
    std::lock_guard<std::mutex> hold(play.m);
    if (!play.on) return {};
    play.on = false;
    return play.id;
}

void NoteFolded(const std::string& id) {
    cfg.playFolded.push_back(id);
    if (cfg.playFolded.size() > kFoldedKept) cfg.playFolded.erase(cfg.playFolded.begin());
}

// "play-<pid>.json" and what goes after it ("", ".tmp", ".<taker>.fold").
bool PlayName(const std::wstring& name, uint32_t& owner, std::wstring& rest) {
    if (name.compare(0, 5, L"play-") != 0) return false;
    wchar_t* end = nullptr;
    owner = static_cast<uint32_t>(wcstoul(name.c_str() + 5, &end, 10));
    if (end == name.c_str() + 5 || wcsncmp(end, L".json", 5) != 0) return false;
    rest = end + 5;
    return true;
}

} // namespace

void PlayTestClock(uint64_t (*now)()) { play.now = now; }

void PlayBegin(const std::string& user, const std::string& game) {
    play.StopClock(); // (started again: the earlier start's record is replaced)
    std::lock_guard<std::mutex> hold(play.m);
    const uint32_t pid = OwnPid();
    play.stop = false;
    play.on = true;
    play.user = user;
    play.game = game;
    play.born = std::to_string(ProcessBirth(pid));
    play.start = NowIso();
    play.id = std::to_string(pid) + "-" + play.born + "-" + std::to_string(++play.seq) + "-" + play.start;
    play.path = DataDir() + L"\\play-" + std::to_wstring(pid) + L".json";
    play.base = PlayNow();
    WritePlayRecord();
    if (!play.now) play.clock = std::thread(PlayClockRuns);
}

void PlayCheckpoint() {
    std::lock_guard<std::mutex> hold(play.m);
    if (play.on) WritePlayRecord();
}

void PlayTick() {
    std::lock_guard<std::mutex> hold(play.m);
    if (play.on && PlayNow() - play.written >= PlayEvery()) WritePlayRecord();
}

uint64_t PlayElapsedMs() {
    std::lock_guard<std::mutex> hold(play.m);
    return play.on ? PlayNow() - play.base : 0;
}

void PlayEnd(const std::string& user, const std::string& game, uint64_t seconds) {
    const std::string id = PlayStop();
    Played& p = cfg.played[user + "/" + game];
    p.last = NowIso();
    p.seconds += seconds;
    if (!id.empty()) NoteFolded(id);
    SaveConfig();
    if (!id.empty()) DeleteFileW(play.path.c_str());
}

void PlayDrop() {
    if (!PlayStop().empty()) DeleteFileW(play.path.c_str());
}

int FoldLeftPlay(uint64_t* seconds) {
    const std::wstring dir = DataDir();
    const uint32_t me = OwnPid();
    std::vector<std::wstring> taken;
    for (const DirEntry& e : ListDir(dir)) {
        uint32_t owner = 0;
        std::wstring rest;
        if (e.dir || !PlayName(e.name, owner, rest)) continue;
        const std::wstring path = dir + L"\\" + e.name;
        const std::wstring take = dir + L"\\play-" + std::to_wstring(owner) + L".json." + std::to_wstring(me) + L".fold";
        if (rest == L".tmp") { // a write cut short; the record it was to replace is whole
            if (!ProcessBirth(owner)) DeleteFileW(path.c_str());
            continue;
        }
        if (rest.empty()) {
            // Left alone while the program that writes it runs (the same program:
            // its number can have been given to another one since).
            Json r;
            const std::string born = LoadJson(path, r) ? r.s("born") : std::string();
            const uint64_t b = ProcessBirth(owner);
            if (b && (born.empty() || b == 1 || std::to_string(b) == born)) continue;
        } else {
            // Taken by a start that ended before it was done with it.
            wchar_t* end = nullptr;
            const uint32_t taker = rest[0] == L'.' ? static_cast<uint32_t>(wcstoul(rest.c_str() + 1, &end, 10)) : 0;
            if (!end || wcscmp(end, L".fold") != 0 || taker == me || ProcessBirth(taker)) continue;
        }
        if (MoveFileExW(path.c_str(), take.c_str(), 0)) taken.push_back(take); // else another start took it first
    }
    int n = 0;
    uint64_t sum = 0;
    for (const std::wstring& take : taken) {
        Json r;
        if (!LoadJson(take, r)) continue;
        const std::string id = r.s("id"), user = r.s("user"), game = r.s("game");
        if (id.empty() || user.empty() || game.empty() ||
            std::find(cfg.playFolded.begin(), cfg.playFolded.end(), id) != cfg.playFolded.end())
            continue;
        const uint64_t s = static_cast<uint64_t>(r.number("seconds", 0));
        Played& p = cfg.played[user + "/" + game];
        p.seconds += s;
        const std::string at = r.s("at", r.s("start"));
        if (at > p.last) p.last = at; // (as an end would have left it, unless played since)
        NoteFolded(id);
        n++;
        sum += s;
    }
    if (n) SaveConfig();
    for (const std::wstring& take : taken) DeleteFileW(take.c_str());
    if (seconds) *seconds = sum;
    return n;
}

// The language a config with none has: Spanish when it was written before
// NSW-Home had languages (its first-start assistant has been through: the
// owner's own), English (United States) for a new install.
std::string MenuLanguage() {
    auto it = cfg.console.find("system.language");
    if (it != cfg.console.end() && lang::Find(it->second) >= 0) return it->second;
    return cfg.setupDone ? "EUes" : "USen";
}

namespace {

// The language the latest search picked titles for, as a dump numbers them; -1 before any.
std::atomic<int> scanLanguage{-1};

// The menu's language as a dump numbers them.
int TitleLanguage() {
    const int i = lang::Find(MenuLanguage());
    const int n = i < 0 ? -1 : nsw::LanguageIndex(lang::All()[i].ryujinx);
    return n < 0 ? 0 : n;
}

// A game's title and publisher for a console whose order of languages is `order`.
void PickTitle(Game& g, const std::vector<int>& order) {
    std::vector<int> have;
    for (const Game::Names& n : g.names) have.push_back(n.lang);
    const int pick = nsw::PickLanguage(order, have);
    for (const Game::Names& n : g.names)
        if (n.lang == pick) {
            g.name = n.name;
            g.publisher = n.publisher;
        }
}

// ---- unpacked games (kLooseExefs...)

// What a folder of a game folder is when it is an unpacked game.
struct Loose {
    int kind = 0;                    // kLooseExefs... ; 0: not one
    std::wstring dir;                // the game's folder
    std::wstring exefs;              // the folder that holds main (kLooseExefs to kLooseRomfsDir)
    std::wstring file;               // its main, or the biggest .nca (kLooseNcas)
    std::wstring npdm;               // its main.npdm (kLooseExefs to kLooseRomfsDir)
    std::vector<std::wstring> ncas;  // kLooseNcas: its .nca and .tik files
    uint64_t size = 0;
};

const DirEntry* FindEntry(const std::vector<DirEntry>& list, const wchar_t* name, bool dir) {
    for (const DirEntry& e : list)
        if (e.dir == dir && !_wcsicmp(e.name.c_str(), name)) return &e;
    return nullptr;
}

// A folder that holds a game's code as the emulators load it from a folder: main and main.npdm.
bool HasCode(const std::vector<DirEntry>& list) {
    return FindEntry(list, L"main", false) && FindEntry(list, L"main.npdm", false);
}

// More NCAs than a game, its updates and its DLC have in a folder: system contents (firmware).
constexpr size_t kMaxLooseNcas = 64;

// Whether `dir` (whose entries are `list`) is an unpacked game, and which kind. Looks no deeper
// than its exefs\ folder: one more folder read, only when there is one.
// Whether `dir` is where an emulator or a mod loader keeps code of its own, not a game:
// "...\dump\<title id>" (yuzu / Eden's Dump ExeFS), "...\contents\<title id>" (atmosphere's
// full ExeFS mods), "...\load\<title id>\<mod>" (yuzu / Eden's mods).
bool IsCodeOfMod(const std::wstring& dir) {
    std::vector<std::wstring> parts; // last first
    size_t end = dir.size();
    while (parts.size() < 3 && end > 0) {
        const size_t slash = dir.find_last_of(L"\\/", end - 1);
        const size_t begin = slash == std::wstring::npos ? 0 : slash + 1;
        parts.push_back(dir.substr(begin, end - begin));
        if (begin == 0) break;
        end = begin - 1;
    }
    parts.resize(3);
    auto isId = [](const std::wstring& n) {
        if (n.size() != 16) return false;
        for (wchar_t c : n)
            if (!iswxdigit(c)) return false;
        return true;
    };
    if (isId(parts[0])) return !_wcsicmp(parts[1].c_str(), L"dump") || !_wcsicmp(parts[1].c_str(), L"contents");
    return isId(parts[1]) && !_wcsicmp(parts[2].c_str(), L"load");
}

bool FindLoose(const std::wstring& dir, const std::vector<DirEntry>& list, Loose& out) {
    out = Loose();
    out.dir = dir;
    while (out.dir.size() > 3 && (out.dir.back() == L'\\' || out.dir.back() == L'/')) out.dir.pop_back();
    if (IsCodeOfMod(out.dir)) return false;
    std::vector<DirEntry> code;
    if (HasCode(list)) {
        out.exefs = dir;
        code = list;
    } else if (const DirEntry* x = FindEntry(list, L"exefs", true)) {
        code = ListDir(dir + L"\\" + x->name);
        if (!HasCode(code)) return false;
        out.exefs = dir + L"\\" + x->name;
    }
    if (!out.exefs.empty()) {
        out.file = out.exefs + L"\\" + FindEntry(code, L"main", false)->name;
        out.npdm = out.exefs + L"\\" + FindEntry(code, L"main.npdm", false)->name;
        bool romfsFile = false;
        for (const DirEntry& e : code) {
            if (!e.dir) out.size += e.size;
            romfsFile = romfsFile || (!e.dir && (EndsWithI(e.name, L".romfs") || EndsWithI(e.name, L".istorage")));
        }
        const bool romfsDir = FindEntry(list, L"romfs", true) || FindEntry(code, L"romfs", true);
        out.kind = romfsFile ? kLooseRomfsFile : romfsDir ? kLooseRomfsDir : kLooseExefs;
        return true;
    }
    // A folder of NCAs; one that also holds dumps is a folder of dumps.
    uint64_t biggest = 0;
    size_t count = 0;
    for (const DirEntry& e : list) {
        // A folder with folders in it is a folder of folders (of games, say), not of NCAs.
        if (e.dir) return false;
        if (nsw::IsDumpName(e.name)) return false;
        const bool nca = EndsWithI(e.name, L".nca");
        if (!nca && !EndsWithI(e.name, L".tik")) continue;
        out.ncas.push_back(dir + L"\\" + e.name);
        out.size += e.size;
        if (!nca) continue;
        count++;
        if (e.size >= biggest) {
            biggest = e.size;
            out.file = out.ncas.back();
        }
    }
    if (count == 0 || count > kMaxLooseNcas) return false;
    out.kind = kLooseNcas;
    return true;
}

// The title, publisher, version and icon an unpacked game carries in the clear: a control.nacp
// and icon_<language>.dat files (else a .jpg or .png) in the first of `where` that has the
// NACP. False when none has one.
bool ReadLooseControl(const std::vector<std::wstring>& where, const std::vector<int>& order, nsw::Title& t) {
    for (const std::wstring& dir : where) {
        const std::vector<DirEntry> list = ListDir(dir);
        const DirEntry* nacp = FindEntry(list, L"control.nacp", false);
        std::string data;
        if (!nacp || nacp->size > 0x100000 || !ReadAll(dir + L"\\" + nacp->name, data) ||
            !nsw::ReadNacp(reinterpret_cast<const uint8_t*>(data.data()), data.size(), order, t))
            continue;
        t.iconLangs.clear();
        for (int i = 0; i < 16; i++) {
            const DirEntry* e = FindEntry(list, (L"icon_" + Widen(nsw::LanguageName(i)) + L".dat").c_str(), false);
            if (e && e->size > 0 && e->size <= 0x800000) t.iconLangs.push_back(i);
        }
        std::wstring icon;
        t.iconLang = nsw::PickLanguage(order, t.iconLangs);
        if (t.iconLang >= 0) {
            icon = dir + L"\\" + FindEntry(list, (L"icon_" + Widen(nsw::LanguageName(t.iconLang)) + L".dat").c_str(), false)->name;
        } else {
            for (const DirEntry& e : list)
                if (!e.dir && e.size > 0 && e.size <= 0x800000 && !_wcsnicmp(e.name.c_str(), L"icon", 4) &&
                    (EndsWithI(e.name, L".jpg") || EndsWithI(e.name, L".jpeg") || EndsWithI(e.name, L".png"))) {
                    icon = dir + L"\\" + e.name;
                    break;
                }
        }
        std::string bytes;
        if (!icon.empty() && ReadAll(icon, bytes)) t.icon.assign(bytes.begin(), bytes.end());
        return true;
    }
    return false;
}

// A title id written in a name ("Game [0100abcd12340000]"): the last run of 16 hex digits
// that begins with 01, lowercase; "" when there is none.
std::string TitleIdInName(const std::wstring& name) {
    std::string found;
    for (size_t i = 0; i + 16 <= name.size(); i++) {
        if ((i > 0 && iswxdigit(name[i - 1])) || (i + 16 < name.size() && iswxdigit(name[i + 16]))) continue;
        std::string id;
        for (size_t j = i; j < i + 16 && iswxdigit(name[j]); j++) id += static_cast<char>(towlower(name[j]));
        if (id.size() == 16 && id.compare(0, 2, "01") == 0) found = id;
    }
    return found;
}

// Reads an unpacked game into `g` (title id, titles, version, icon bytes in `t`); `g.file` becomes
// what the emulator is given. Returns false for a folder of NCAs that is no game.
bool ReadLoose(const Loose& l, const std::wstring& keys, const std::vector<int>& order, Game& g, nsw::Title& t) {
    g.file = l.file;
    g.size = l.size;
    g.packed = l.kind;
    g.name = l.dir.substr(l.dir.find_last_of(L"\\/") + 1);
    if (g.name.empty() || g.name.back() == L':') g.name = l.dir;
    // Dumps are often kept as <Game>\base\exefs: a folder with a generic name
    // like "base" takes the name of the folder that holds it.
    static const wchar_t* const kGeneric[] = {L"base", L"game", L"program", L"exefs", L"extracted", L"unpacked", L"files", L"data", L"content", L"contents"};
    const bool split = !l.exefs.empty() && _wcsicmp(l.exefs.c_str(), l.dir.c_str()) != 0;
    for (const wchar_t* w : kGeneric) {
        if (!split || _wcsicmp(g.name.c_str(), w) != 0) continue;
        const size_t cut = l.dir.find_last_of(L"\\/");
        if (cut != std::wstring::npos && cut > 0) {
            const std::wstring up = l.dir.substr(0, cut);
            const std::wstring parent = up.substr(up.find_last_of(L"\\/") + 1);
            if (!parent.empty() && parent.back() != L':') g.name = parent;
        }
        break;
    }
    std::vector<std::wstring> where = {l.dir, l.dir + L"\\control"};
    if (!l.exefs.empty() && _wcsicmp(l.exefs.c_str(), l.dir.c_str()) != 0) where.insert(where.begin(), l.exefs);
    if (l.kind == kLooseNcas) {
        std::wstring program;
        std::string err;
        if (!keys.empty() && nsw::ReadTitleFiles(l.ncas, keys, order, t, program, err)) {
            if (!program.empty()) g.file = program;
        } else {
            g.error = keys.empty() ? "NO_KEYS" : err;
            t = nsw::Title();
            // Without the NCAs' own data: what lies beside them in the clear, else nothing
            // here says it is a game (a folder of a firmware, of a DLC...) unless it is
            // only the keys that are missing.
            const bool control = ReadLooseControl(where, order, t);
            t.titleId = TitleIdInName(g.name);
            // Without keys, a folder of NCAs is a game only when something in the clear says
            // so: a NACP beside it, or a title id in its name (an update's or a DLC's is then
            // dropped by its id). A bare folder of a DLC or of system NCAs is not one.
            if (!control && (!keys.empty() || t.titleId.empty())) return false;
        }
    } else {
        std::string npdm;
        if (ReadAll(l.npdm, npdm) && npdm.size() <= 0x100000)
            t.titleId = nsw::NpdmTitleId(reinterpret_cast<const uint8_t*>(npdm.data()), npdm.size());
        ReadLooseControl(where, order, t);
        if (t.titleId.empty()) t.titleId = TitleIdInName(g.name);
    }
    g.titleId = t.titleId;
    if (!t.name.empty()) g.name = t.name;
    g.publisher = t.publisher;
    g.version = t.version;
    for (const nsw::Title::Names& n : t.all) g.names.push_back({n.lang, n.name, n.publisher});
    return true;
}

// Latest session first; games never played, by name.
void SortGames(std::vector<Game>& list) {
    std::stable_sort(list.begin(), list.end(), [](const Game& a, const Game& b) {
        if (a.last != b.last) return a.last > b.last;
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });
}

} // namespace

bool RetitleGames(std::vector<Game>& list) {
    const std::vector<int> order = nsw::LanguageOrder(TitleLanguage());
    bool any = false;
    for (Game& g : list) {
        if (g.names.empty()) continue;
        PickTitle(g, order);
        any = true;
    }
    if (any) SortGames(list);
    return any;
}

bool LibraryLanguageStale() {
    return scanLanguage.load() != TitleLanguage();
}

std::vector<Game> ScanLibrary() {
    // Snapshot what the scan needs so the UI thread can keep using cfg.
    const int titleLanguage = TitleLanguage();
    const std::vector<int> order = nsw::LanguageOrder(titleLanguage);
    const std::vector<std::wstring> dirs = cfg.gameDirs;
    const std::map<std::string, Played> played = cfg.played;
    const std::vector<PcGame> programs = cfg.pcGames;
    const std::wstring keys = KeysDir();
    const std::wstring ryuGames = EmuDataDir(RyuEmu()) + L"\\games\\";

    struct Found {
        std::wstring file;
        uint64_t size, mtime;
        Loose loose; // an unpacked game: a folder (loose.kind != 0)
        bool late = false; // a container of a standalone update and no base: comes after every base
    };
    std::vector<Found> files;
    std::function<void(const std::wstring&, int)> walk = [&](const std::wstring& dir, int depth) {
        const std::vector<DirEntry> list = ListDir(dir);
        // A folder that is an unpacked game is one game: nothing in it is
        // listed, and nothing below it is looked at.
        Loose loose;
        if (FindLoose(dir, list, loose)) {
            files.push_back({loose.file, loose.size, 0, loose});
            return;
        }
        for (const auto& e : list) {
            std::wstring full = dir + L"\\" + e.name;
            if (e.dir) {
                if (depth > 0) walk(full, depth - 1);
            } else if (nsw::IsDumpName(e.name)) {
                files.push_back({full, e.size, e.mtime, {}});
            }
        }
    };
    for (const auto& d : dirs) walk(d, 2);

    // NSWHOME_LOG (any value): scan.log in the data folder says, for every file found in the
    // game folders, what it was taken for and whether it became a game, and why not (issue
    // #27). Rewritten on every search, at most kScanLogMax bytes. Paths, title ids, versions
    // and names only: never anything of the keys.
    constexpr size_t kScanLogMax = 1u << 20;
    const bool scanLog = !Env(L"NSWHOME_LOG").empty();
    std::string slog;
    size_t added = 0, skipped = 0, unreadable = 0, dropped = 0;
    auto note = [&](const std::wstring& file, const char* kind, const std::string& outcome) {
        if (!scanLog) return;
        std::string line = Narrow(file) + " | " + kind + " | " + outcome + "\n";
        if (slog.size() + line.size() > kScanLogMax - 256) {
            dropped++;
            return;
        }
        slog += line;
    };
    auto kindOf = [](const std::wstring& file, int box) -> const char* {
        if (box == nupnx::kNup) return "nup";
        if (box == nupnx::kNx) return "nx";
        if (EndsWithI(file, L".nup")) return "nup?";
        if (EndsWithI(file, L".nx")) return "nx?";
        if (EndsWithI(file, L".nsz")) return "nsz";
        if (EndsWithI(file, L".xcz")) return "xcz";
        if (EndsWithI(file, L".xci")) return "xci";
        return "nsp";
    };
    std::map<std::string, std::wstring> firstOf; // game id -> the file that gave it
    if (scanLog) {
        slog = "NSW-Home library search: " + std::to_string(dirs.size()) + " game folder(s), " + std::to_string(files.size()) +
               " file(s) found\n";
        for (const auto& d : dirs) slog += "folder | " + Narrow(d) + (Exists(d) ? "" : " | missing") + "\n";
    }
    // A game there in several forms is one game, and the first file of a title
    // is the one that counts. The order goes by how many emulators open each:
    // the plain dump (.nsp, .xci), which all of them do; then the compressed
    // one (.nsz, .xcz); then the two containers of decrypted dumps, .nup before
    // .nx; last the unpacked games, which fewer emulators start.
    // A container of a standalone update and no base starts the game too, but
    // only stands in for it: the real base of the same id, in any form, comes
    // first ("X + Update.nup" sorts before "X.nup" in a folder).
    content::SetCache(DataDir() + L"\\content.json");
    for (Found& f : files) {
        if (f.loose.kind || !nupnx::IsName(f.file)) continue;
        content::Dump d;
        if (!content::Probe(f.file, keys, d) || d.metas.empty()) continue;
        bool base = false, alone = false;
        for (const content::Meta& m : d.metas) {
            base = base || m.type == content::kGame;
            alone = alone || (m.type == content::kUpdate && m.standalone);
        }
        f.late = alone && !base;
    }
    std::stable_sort(files.begin(), files.end(), [](const Found& a, const Found& b) {
        auto rank = [](const Found& f) {
            return f.late ? 5 : f.loose.kind ? 4 : EndsWithI(f.file, L".nx") ? 3 : EndsWithI(f.file, L".nup") ? 2 : nsw::IsPackedName(f.file) ? 1 : 0;
        };
        return rank(a) < rank(b);
    });

    // Cache of what was read from each dump, keyed by path; an entry is reused
    // while the file's size and modification time are unchanged. An entry
    // marked "v": 2 holds the title in every language the dump has ("names":
    // [language, title, publisher]...), the languages it has an icon in
    // ("icons") and the one the icon file was written from ("iconLang"), so
    // the menu can change language without opening a dump, unless the game has
    // another icon for the new language. "name" and "publisher" are the pick
    // at the time of writing: all that a version from before the mark reads.
    // Such a version wrote the Spanish title whatever the menu's language, and
    // writes no mark: its entries are read from the dump once more.
    const std::wstring cachePath = DataDir() + L"\\library.json";
    Json cache;
    LoadJson(cachePath, cache);

    std::vector<Game> out;
    std::set<std::string> seen;
    // The newest update file of each game (base title id, upper case): its meta's version number
    // (0 when only the name of its version is known) and that name (issue #30).
    std::map<std::string, std::pair<uint32_t, std::wstring>> newestUpdate;
    auto noteUpdate = [&](std::string baseId, uint32_t number, const std::wstring& text) {
        if (baseId.empty() || text.empty()) return;
        for (auto& c : baseId) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        auto it = newestUpdate.find(baseId);
        if (it == newestUpdate.end() || number > it->second.first) newestUpdate[baseId] = {number, text};
    };
    std::string newCache = "{\n";
    // What every game gets once it is known to be one: its icon file, its play time.
    auto finish = [&](Game& g) {
        if (!g.titleId.empty()) {
            std::wstring icon = DataDir() + L"\\icons\\" + Widen(g.titleId) + L".jpg";
            if (Exists(icon)) g.icon.path = icon;
            Json meta;
            if (LoadJson(ryuGames + Widen(g.titleId) + L"\\gui\\metadata.json", meta)) {
                g.ryuLast = g.last = meta.s("last_played_utc");
                g.ryuSeconds = g.seconds = ParseSpan(meta.s("timespan_played"));
            }
        }
        // Row order follows the latest session by any user.
        const std::string suffix = "/" + g.id;
        for (const auto& p : played) {
            const std::string& k = p.first;
            if (k.size() > suffix.size() && k.compare(k.size() - suffix.size(), suffix.size(), suffix) == 0)
                g.last = (std::max)(g.last, p.second.last);
        }
        out.push_back(std::move(g));
    };
    for (const auto& f : files) {
        if (f.loose.kind) {
            // An unpacked game: read every time (the files it is read from are
            // small and in the clear, or a few NCA headers), never cached.
            Game g;
            nsw::Title t;
            if (!ReadLoose(f.loose, keys, order, g, t)) {
                note(f.loose.dir, "folder", "skipped: an unpacked folder that is no game (no program or control data read)");
                skipped++;
                continue;
            }
            // Its updates and DLC, unpacked too, are folders of their own: not games.
            if (!g.titleId.empty() && g.titleId.compare(g.titleId.size() - 3, 3, "000") != 0) {
                note(f.loose.dir, "folder", "skipped: title id " + g.titleId + " is an update or DLC, not a game");
                skipped++;
                continue;
            }
            g.id = g.titleId.empty() ? "file:" + Narrow(Lower(f.loose.dir)) : g.titleId;
            if (!seen.insert(g.id).second) {
                note(f.loose.dir, "folder", "skipped: duplicate of " + Narrow(firstOf[g.id]) + " (" + g.id + ")");
                skipped++;
                continue;
            }
            if (scanLog) firstOf[g.id] = f.loose.dir;
            note(f.loose.dir, "folder", "added: " + (g.titleId.empty() ? std::string("no title id") : g.titleId) + ", version " +
                                            (g.version.empty() ? std::string("-") : Narrow(g.version)) + ", \"" + Narrow(g.name) + "\"");
            added++;
            // The icon file is written only when it changes (it may be open: the menu draws it).
            if (!t.icon.empty() && !g.titleId.empty()) {
                const std::wstring icon = DataDir() + L"\\icons\\" + Widen(g.titleId) + L".jpg";
                std::string had;
                if (!ReadAll(icon, had) || had.size() != t.icon.size() || memcmp(had.data(), t.icon.data(), had.size()) != 0)
                    WriteAll(icon, t.icon.data(), t.icon.size());
            }
            finish(g);
            continue;
        }
        std::string key = Narrow(Lower(f.file));
        Game g;
        g.file = f.file;
        g.size = f.size;
        size_t slash = f.file.find_last_of(L'\\');
        const std::wstring fileName = f.file.substr(slash + 1, f.file.find_last_of(L'.') - slash - 1); // (.nx is a letter shorter)
        g.name = fileName;

        // A NUP or NX container (nupnx.h): 0, or which. Told by the file's
        // first bytes, never by its name; such a file needs no keys.
        int box = 0;
        std::vector<int> icons; // the languages the dump has an icon in
        int iconLanguage = -1;  // the one icons\<title id>.jpg was written from
        bool marked = false;    // the entry holds every language ("v": 2)
        // Reads the dump: the title, publisher and icon of the menu's
        // language. Returns the error and leaves the game as it was when it
        // cannot be read.
        auto read = [&]() -> std::string {
            nsw::Title t;
            std::string err;
            nupnx::Info info;
            if (!(box ? nupnx::Read(f.file, order, t, info, err) : nsw::ReadTitle(f.file, keys, order, t, err))) {
                // A dump read only as far as its title id (keys of a newer generation missing):
                // an update's or DLC's id is enough to keep it off the library (issue #30); a
                // game's stays unknown, as before, so it keeps the id it had.
                if (!box && t.titleId.size() == 16 && t.titleId.compare(13, 3, "000") != 0) g.titleId = t.titleId;
                return err.empty() ? "READ_FAILED" : err;
            }
            g.titleId = t.titleId;
            g.name = t.name.empty() ? fileName : t.name;
            g.publisher = t.publisher;
            g.version = t.version;
            g.packed = t.packed;
            g.names.clear();
            for (const nsw::Title::Names& n : t.all) g.names.push_back({n.lang, n.name, n.publisher});
            icons = t.iconLangs;
            marked = true;
            // The icon file may be open (the menu is drawing it) and then cannot
            // be replaced: the language it is in stays the one written down, so
            // that the next search asks for it again.
            // (A dump with no title id has no icon file: icons\.jpg would be every such game's.)
            if (t.icon.empty() || t.titleId.empty() || WriteAll(DataDir() + L"\\icons\\" + Widen(t.titleId) + L".jpg", t.icon.data(), t.icon.size()))
                iconLanguage = t.iconLang;
            return {};
        };

        const Json* hit = cache.get(key.c_str());
        bool cached = hit && static_cast<uint64_t>(hit->number("size", 0)) == f.size && hit->s("mtime") == std::to_string(f.mtime);
        if (cached) {
            // What the entry says; an entry that is an error from before these
            // containers were read is looked at again.
            const int kept = static_cast<int>(hit->number("packed", 0));
            if (kept == nupnx::kNup || kept == nupnx::kNx) box = kept;
            else if (!hit->s("error").empty() && (box = nupnx::Sniff(f.file)) != 0) cached = false;
        } else {
            box = nupnx::Sniff(f.file);
        }
        // A file called .nup or .nx that is neither is something else's file.
        if (!box && nupnx::IsName(f.file)) {
            note(f.file, kindOf(f.file, 0), "skipped: not a NUP or NX container (no \"NUP\" at 0, no \"NXAR\" at 0 or 4096, or unreadable)");
            skipped++;
            continue;
        }
        if (cached) {
            g.titleId = hit->s("titleId");
            if (!hit->s("name").empty()) g.name = Widen(hit->s("name"));
            g.publisher = Widen(hit->s("publisher"));
            g.version = Widen(hit->s("version"));
            g.error = hit->s("error");
            g.packed = static_cast<int>(hit->number("packed", 0));
            if (!g.error.empty()) {
                // A dump that could not be read: the same in every language.
            } else if (hit->number("v", 0) == 2) {
                marked = true;
                if (const Json* names = hit->get("names"))
                    for (const Json& n : names->arr)
                        if (n.arr.size() == 3 && n.arr[0].type == Json::Num)
                            g.names.push_back({static_cast<int>(n.arr[0].num), Widen(n.arr[1].str), Widen(n.arr[2].str)});
                if (const Json* list = hit->get("icons"))
                    for (const Json& n : list->arr)
                        if (n.type == Json::Num) icons.push_back(static_cast<int>(n.num));
                iconLanguage = static_cast<int>(hit->number("iconLang", -1));
                PickTitle(g, order);
                // The icon is in another language than the one this menu
                // would get: only the dump has the right one. If it cannot be
                // read now the old icon stays, and is asked for again next time.
                if ((box || !keys.empty()) && nsw::PickLanguage(order, icons) != iconLanguage) read();
            } else if (!keys.empty()) {
                // Written before titles followed the menu's language. Without
                // keys, or if the dump cannot be read now, the entry is kept
                // as it is (and unmarked) rather than lost.
                read();
            }
        } else if (keys.empty() && !box) {
            g.error = "NO_KEYS";
        } else {
            g.error = read();
        }
        // Cached unreadable with no id (by a version that did not keep the id it could read):
        // read again, as far as it goes, so an update or DLC among them is known (issue #30).
        if (cached && !box && !g.error.empty() && g.error != "NO_KEYS" && g.titleId.empty() && !keys.empty()) {
            const std::string again = read();
            g.error = again;
        }
        // Which kind of compression a dump has takes no keys to find out: also
        // looked at for one that could not be read.
        if (!cached && !g.error.empty() && nsw::IsPackedName(f.file)) g.packed = nsw::PackedKind(f.file);
        if (g.packed < 0 || g.packed > 2) g.packed = 0;
        if (g.packed == 0 && nsw::IsPackedName(f.file)) g.packed = 1;
        if (box) g.packed = box;
        // A missing-keys failure is retried next time; everything else is cached.
        if (g.error != "NO_KEYS") {
            newCache += "  " + Quote(key) + ": {\"size\": " + std::to_string(f.size) + ", \"mtime\": " +
                        Quote(std::to_string(f.mtime)) + ", \"titleId\": " + Quote(g.titleId) + ", \"name\": " +
                        Quote(g.name) + ", \"publisher\": " + Quote(g.publisher) + ", \"version\": " +
                        Quote(g.version) + ", \"error\": " + Quote(g.error);
            if (g.packed) newCache += ", \"packed\": " + std::to_string(g.packed);
            if (marked) {
                newCache += ", \"v\": 2, \"names\": [";
                for (size_t i = 0; i < g.names.size(); i++)
                    newCache += (i ? ", [" : "[") + std::to_string(g.names[i].lang) + ", " + Quote(g.names[i].name) + ", " +
                                Quote(g.names[i].publisher) + "]";
                newCache += "], \"icons\": [";
                for (size_t i = 0; i < icons.size(); i++) newCache += (i ? ", " : "") + std::to_string(icons[i]);
                newCache += "], \"iconLang\": " + std::to_string(iconLanguage);
            }
            newCache += "},\n";
        }

        // A dump of updates or DLC alone is not a game, whatever its name; an
        // update even carries its game's id, and would stand in for the game
        // when its file comes first ("X UPDATE.nsp" sorts before "X.nsp").
        if (box || !keys.empty()) {
            content::Dump d;
            if (content::Probe(f.file, keys, d) && content::AddOnOnly(d)) {
                int upd = 0, dlc = 0;
                for (const content::Meta& m : d.metas) (m.type == content::kDlc ? dlc : upd)++;
                for (const content::Meta& m : d.metas) {
                    if (m.type != content::kUpdate) continue;
                    char base[17];
                    snprintf(base, sizeof base, "%016llX", static_cast<unsigned long long>(m.app ? m.app : m.id & ~0xFFFull));
                    noteUpdate(base, m.version, content::VersionText(m));
                }
                note(f.file, kindOf(f.file, box),
                     "skipped: updates/DLC only, no game that starts on its own (" + std::to_string(upd) + " update(s), " +
                         std::to_string(dlc) + " DLC; id " + g.titleId + ")");
                skipped++;
                continue;
            }
        }
        // Updates and DLC dumped as separate files carry other title IDs and
        // would show up as bogus tiles; base games end in 000. (A container
        // says itself what it holds: asked just above.)
        if (!box && !g.titleId.empty() && g.titleId.compare(g.titleId.size() - 3, 3, "000") != 0) {
            // (An update read without its meta: its id is the game's with 800 at the end.)
            if (g.titleId.size() == 16 && g.titleId.compare(13, 3, "800") == 0) noteUpdate(g.titleId.substr(0, 13) + "000", 0, g.version);
            note(f.file, kindOf(f.file, box), "skipped: title id " + g.titleId + " is an update or DLC, not a game");
            skipped++;
            continue;
        }
        g.id = g.titleId.empty() ? "file:" + key : g.titleId;
        if (!seen.insert(g.id).second) {
            note(f.file, kindOf(f.file, box), "skipped: duplicate of " + Narrow(firstOf[g.id]) + " (" + g.id + ")");
            skipped++;
            continue;
        }
        if (scanLog) firstOf[g.id] = f.file;
        if (scanLog) {
            std::string o = g.error.empty() ? "added: " : "added, unreadable (" + g.error + "): ";
            o += (g.titleId.empty() ? std::string("no title id") : "title id " + g.titleId) + ", version " +
                 (g.version.empty() ? std::string("-") : Narrow(g.version)) + ", \"" + Narrow(g.name) + "\" (name from " +
                 (g.name == fileName ? "the file name" : "the dump") + (cached ? ", cached)" : ")");
            note(f.file, kindOf(f.file, box), o);
        }
        if (g.error.empty()) added++;
        else unreadable++;
        finish(g);
    }
    if (scanLog) {
        if (dropped) slog += "(" + std::to_string(dropped) + " more line(s) not written: the log is full)\n";
        slog += "summary | " + std::to_string(files.size()) + " found, " + std::to_string(added) + " added, " +
                std::to_string(unreadable) + " added but unreadable, " + std::to_string(skipped) + " skipped\n";
        WriteAll(DataDir() + L"\\scan.log", slog.data(), slog.size());
    }
    // Each game's newest update file, unless the game's own dump is that new already.
    for (Game& g : out) {
        std::string id = g.titleId;
        for (auto& c : id) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        auto it = newestUpdate.find(id);
        if (it != newestUpdate.end() && it->second.second != g.version) g.updateVersion = it->second.second;
    }
    // The PC games: nothing to read from them here (name and picture were
    // taken when each was added), and their play time is all NSW-Home's own.
    for (const PcGame& p : programs) {
        Game g;
        g.id = p.id;
        g.pc = true;
        g.nativeWindow = p.nativeWindow;
        g.name = p.name;
        g.file = p.exe;
        g.args = p.args;
        g.aumid = p.aumid;
        const std::string suffix = "/" + g.id;
        for (const auto& pl : played) {
            const std::string& k = pl.first;
            if (k.size() <= suffix.size() || k.compare(k.size() - suffix.size(), suffix.size(), suffix) != 0) continue;
            g.last = (std::max)(g.last, pl.second.last);
            g.seconds += pl.second.seconds;
        }
        out.push_back(std::move(g));
    }
    if (newCache.size() > 2) newCache.erase(newCache.size() - 2, 1); // trailing comma
    newCache += "}\n";
    WriteAll(cachePath, newCache.data(), newCache.size());
    content::SaveCache();

    // The pictures: the user's own where there is one, a program's console twin's...
    for (Game& g : out) {
        const std::wstring icon = GameIconFile(g, out);
        if (!icon.empty()) g.icon.path = icon;
    }
    SortGames(out);
    scanLanguage = titleLanguage;
    return out;
}

std::wstring CaptureDir() {
    std::wstring dir = DataDir() + L"\\captures";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::string CaptureTag(const std::string& gameId) {
    std::string tag;
    for (unsigned char c : gameId) {
        const bool plain = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '.' || c == '-';
        if (plain) {
            tag += static_cast<char>(c);
        } else {
            char hex[4];
            snprintf(hex, sizeof hex, "%%%02X", c);
            tag += hex;
        }
    }
    // A game that could not be read is known by its file's path; with the
    // folder in front of it that would not fit in a file name everywhere.
    if (tag.size() > 80) {
        uint64_t h = 1469598103934665603ULL;
        for (unsigned char c : gameId) h = (h ^ c) * 1099511628211ULL;
        char hex[20];
        snprintf(hex, sizeof hex, "~%016llx", static_cast<unsigned long long>(h));
        tag = hex;
    }
    return tag;
}

std::wstring NewCaptureFile(const std::string& gameId) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    char stamp[40];
    snprintf(stamp, sizeof stamp, "%04d%02d%02d-%02d%02d%02d-%02d_", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute,
             st.wSecond, st.wMilliseconds / 10);
    return CaptureDir() + L"\\" + Widen(stamp + CaptureTag(gameId)) + L".jpg";
}

std::string CaptureTagOf(const std::wstring& file) {
    const std::wstring dir = Lower(CaptureDir()) + L"\\";
    if (file.size() < dir.size() + 23 || Lower(file.substr(0, dir.size())) != dir || !EndsWithI(file, L".jpg")) return {};
    // "YYYYMMDD-HHMMSS-cc_": 19 characters, then the tag.
    const std::wstring name = file.substr(dir.size());
    if (name[8] != L'-' || name[15] != L'-' || name[18] != L'_') return {};
    return Narrow(name.substr(19, name.size() - 23));
}

bool DeleteCapture(const std::wstring& file) {
    const std::wstring dir = Lower(CaptureDir()) + L"\\";
    if (file.size() <= dir.size() || Lower(file.substr(0, dir.size())) != dir) return false;
    if (file.find_first_of(L"\\/", dir.size()) != std::wstring::npos) return false; // the file itself, nothing below
    return DeleteFileW(file.c_str()) || !Exists(file);
}

std::vector<std::wstring> ListScreenshots() {
    std::vector<std::wstring> dirs;
    dirs.push_back(CaptureDir());
    wchar_t* pics = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &pics))) {
        dirs.push_back(std::wstring(pics) + L"\\Ryujinx");
        CoTaskMemFree(pics);
    }
    // Installs that share a data folder share its pictures: each folder once.
    for (const EmuDef* e : EmuDefs()) {
        const std::wstring d = EmuDataDir(*e) + L"\\screenshots";
        bool have = false;
        for (const auto& o : dirs) have = have || !_wcsicmp(o.c_str(), d.c_str());
        if (!have) dirs.push_back(d);
    }

    std::vector<std::pair<uint64_t, std::wstring>> found;
    for (const auto& d : dirs)
        for (const auto& e : ListDir(d))
            if (!e.dir && (EndsWithI(e.name, L".png") || EndsWithI(e.name, L".jpg")))
                found.push_back({e.mtime, d + L"\\" + e.name});
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (found.size() > 200) found.resize(200);
    std::vector<std::wstring> out;
    for (auto& f : found) out.push_back(std::move(f.second));
    return out;
}

// ---- playing together online (netplay; declared in ui.cpp's netplay block) ----

// Which emulator a game starts with: the same choice as GameCommand in
// main.cpp (the game's own, else the default, else any configured one).
std::string GameEmulator(const std::string& gameId) {
    std::string emuId = cfg.defaultEmu;
    auto per = cfg.perGame.find(gameId);
    if (per != cfg.perGame.end() && cfg.emulators.count(per->second)) emuId = per->second;
    if (!cfg.emulators.count(emuId)) emuId = FallbackEmu();
    return emuId;
}

// That emulator's Config.json, where EmuConfigPath would find it if it were
// the main one: a test run only ever sees the copy in <data>\<emulator id>.
std::wstring EmuConfigPathOf(const std::string& emuId) {
    const EmuDef* e = FindEmu(emuId);
    if (!e || e->family != 'r') return {};
    return EmuFiles(*e) + L"\\Config.json";
}
