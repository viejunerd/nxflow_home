// SPDX-License-Identifier: GPL-2.0-or-later
//
// The files built into nx2-flow, written on the card (bundled.h).

#include "bundled.h"

#include <cstdio>
#include <cstring>
#include <strings.h>

#include "library.h"
#include "plugins.h"
#include "update.h"
#include "lang.h" // (last: its _() is a macro)

#if defined(__SWITCH__) && !defined(NX2FLOW_SWITCH1)
#define NX2FLOW_BUNDLED 1
// (source/bundled_files.S)
#define BUNDLED(name)                         \
    extern "C" const unsigned char name[];    \
    extern "C" const unsigned char name##End[]
BUNDLED(kBundledGame);
BUNDLED(kBundledStandin);
BUNDLED(kBundledLicenses);
BUNDLED(kBundledToronja);
BUNDLED(kBundled3dsNx);
BUNDLED(kBundledDolphin);
#undef BUNDLED
#endif

namespace Flow::Bundled {
namespace {

#ifdef NX2FLOW_BUNDLED
File Of(const char* path, const unsigned char* from, const unsigned char* end) {
    return {path, from, static_cast<std::size_t>(end - from)};
}
#endif

bool Same(const std::string& card_path, const File& file) {
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return false;
    }
    std::vector<unsigned char> block(1 << 18);
    std::size_t at = 0, n = 0;
    bool ok = true;
    while (ok && (n = std::fread(block.data(), 1, block.size(), f)) > 0) {
        ok = at + n <= file.size && std::memcmp(block.data(), file.data + at, n) == 0;
        at += n;
    }
    ok = ok && !std::ferror(f);
    std::fclose(f);
    return ok && at == file.size;
}

/// `fresh` in `to`'s place: the old one is aside until it is, and back if it won't go.
bool Put(const std::string& fresh, const std::string& to) {
    const std::string old = to + ".old";
    const bool had = Exists(to);
    if (had) {
        if (Exists(old)) {
            std::remove(OnCard(old).c_str());
        }
        if (!MoveOnCard(to, old)) {
            return false;
        }
    }
    if (!MoveOnCard(fresh, to)) {
        if (had) {
            MoveOnCard(old, to);
        }
        return false;
    }
    if (had) {
        std::remove(OnCard(old).c_str());
    }
    return true;
}

bool WriteOne(const File& file, const std::string& to) {
    if (Same(to, file)) {
        return true;
    }
    MakeFolders(to.substr(0, to.rfind('/')));
    const std::string fresh = to + ".new";
    std::FILE* f = std::fopen(OnCard(fresh).c_str(), "wb");
    if (!f) {
        return false;
    }
    bool ok = std::fwrite(file.data, 1, file.size, f) == file.size;
    ok = std::fclose(f) == 0 && ok;
    if (!ok || !Same(fresh, file) || !Put(fresh, to)) {
        std::remove(OnCard(fresh).c_str());
        return false;
    }
    return true;
}

bool Copy(const std::string& from, const std::string& to) {
    std::FILE* in = std::fopen(OnCard(from).c_str(), "rb");
    if (!in) {
        return false;
    }
    std::FILE* out = std::fopen(OnCard(to).c_str(), "wb");
    bool ok = out != nullptr;
    std::vector<unsigned char> block(1 << 20);
    for (std::size_t n; ok && (n = std::fread(block.data(), 1, block.size(), in)) > 0;) {
        ok = std::fwrite(block.data(), 1, n, out) == n;
    }
    ok = ok && !std::ferror(in);
    std::fclose(in);
    if (out) {
        ok = std::fclose(out) == 0 && ok;
        if (!ok) {
            std::remove(OnCard(to).c_str());
        }
    }
    return ok;
}

} // namespace

std::vector<File> Files() {
#ifdef NX2FLOW_BUNDLED
    return {Of(kGameNro, kBundledGame, kBundledGameEnd),
            Of("/nx2-flow/standin.nso", kBundledStandin, kBundledStandinEnd),
            Of("/switch/nx2-flow/licenses.txt", kBundledLicenses, kBundledLicensesEnd)};
#else
    return {};
#endif
}

std::vector<File> Plugins() {
#ifdef NX2FLOW_BUNDLED
    return {Of("toronja.ini", kBundledToronja, kBundledToronjaEnd),
            Of("3ds-nx.ini", kBundled3dsNx, kBundled3dsNxEnd),
            Of("dolphin.ini", kBundledDolphin, kBundledDolphinEnd)};
#else
    return {};
#endif
}

bool Write(const std::vector<File>& files, std::string& why) {
    bool all = true;
    for (const File& file : files) {
        if (!WriteOne(file, file.path) && all) {
            why = std::string{_("couldn't write ")} + file.path + _(" (is the card full?)");
            all = false;
        }
    }
    return all;
}

bool WritePlugins(const std::vector<File>& files, std::string& why) {
    const std::string folder = ::Plugins::kFolder, fresh = folder + ".new";
    if (files.empty() || IsFolder(folder)) {
        return true;
    }
    bool ok = true; // (all of them in a folder beside it first: a folder half written would pass for the user's own)
    for (const File& file : files) {
        ok = ok && WriteOne(file, fresh + "/" + file.path);
    }
    if (!ok || !MoveOnCard(fresh, folder)) {
        why = std::string{_("couldn't write ")} + folder + _(" (is the card full?)");
        return false;
    }
    return true;
}

std::string Settle(const std::string& self, const char* version) {
    const std::string to = kMenuNro;
    if (strcasecmp(self.c_str(), to.c_str()) == 0 || !Exists(self)) {
        return self;
    }
    if (Exists(to)) {
        Game there;
        if (NroFacts(to, there) && Updater::Compare(there.version, version) >= 0) {
            return self; // (a copy opened to try it, say: the one in its place isn't older)
        }
    }
    MakeFolders(to.substr(0, to.rfind('/')));
    // (only from /switch is it moved, so that the homebrew menu shows it once. Anywhere else something may count on it there:
    // as /hbmenu.nro, say)
    if (strncasecmp(self.c_str(), "/switch/", 8) == 0 && Put(self, to)) {
        return to;
    }
    const std::string fresh = to + ".new";
    if (Copy(self, fresh)) {
        if (Put(fresh, to)) {
            return to;
        }
        std::remove(OnCard(fresh).c_str());
    }
    return self;
}

} // namespace Flow::Bundled
