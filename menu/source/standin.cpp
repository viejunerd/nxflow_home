// SPDX-License-Identifier: GPL-2.0-or-later
//
// nx2-flow's stand-in for the homebrew menu: putting it in sdmc:/hbmenu.nro's place and taking it away (standin.h).

#include "standin.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "library.h"
#include "lang.h" // (last: its _() is a macro)

#ifdef __SWITCH__
// The stand-in's NRO, built in (menu/standin, source/standin_nro.S)
extern "C" const unsigned char kStandInNro[];
extern "C" const unsigned char kStandInNroEnd[];
#endif

namespace Flow::StandIn {
namespace {

std::vector<unsigned char> Built() {
#ifdef __SWITCH__
    return {kStandInNro, kStandInNroEnd};
#else
    return {};
#endif
}

long long SizeOf(const std::string& card_path) {
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return -1;
    }
    std::fseek(f, 0, SEEK_END);
    const long long size = std::ftell(f);
    std::fclose(f);
    return size;
}

/// An NRO: its header's magic, and the size its header gives is the file's.
bool IsNro(const std::string& card_path) {
    std::FILE* f = std::fopen(OnCard(card_path).c_str(), "rb");
    if (!f) {
        return false;
    }
    unsigned char head[0x20] = {};
    const bool read = std::fread(head, 1, sizeof head, f) == sizeof head;
    std::fclose(f);
    return read && std::memcmp(head + 0x10, "NRO0", 4) == 0;
}

bool IsStandIn(const std::string& card_path) {
    Game facts;
    return NroFacts(card_path, facts) && facts.title == kTitle;
}

/// `bytes` written as `to` + ".new", read back the size, then put in `to`'s place.
bool WriteFile(const std::string& to, const std::vector<unsigned char>& bytes, std::string& why) {
    const std::string fresh = to + ".new";
    std::FILE* f = std::fopen(OnCard(fresh).c_str(), "wb");
    bool ok = f && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f) {
        ok = std::fclose(f) == 0 && ok;
    }
    if (!ok || SizeOf(fresh) != static_cast<long long>(bytes.size())) {
        std::remove(OnCard(fresh).c_str());
        why = _("Couldn't write ") + fresh + _(" (is the card full?)");
        return false;
    }
    // (renaming over a file isn't taken everywhere: the old one is moved aside first, and put back if the new one won't go)
    const std::string old = to + ".old";
    std::remove(OnCard(old).c_str());
    const bool had = std::rename(OnCard(to).c_str(), OnCard(old).c_str()) == 0;
    if (std::rename(OnCard(fresh).c_str(), OnCard(to).c_str()) != 0) {
        if (had) {
            std::rename(OnCard(old).c_str(), OnCard(to).c_str());
        }
        std::remove(OnCard(fresh).c_str());
        why = _("Couldn't put ") + fresh + _(" in place of ") + to;
        return false;
    }
    std::remove(OnCard(old).c_str());
    return true;
}

bool ReadFile(const std::string& from, std::vector<unsigned char>& bytes) {
    std::FILE* f = std::fopen(OnCard(from).c_str(), "rb");
    if (!f) {
        return false;
    }
    bytes.clear();
    unsigned char block[1 << 16];
    std::size_t n = 0;
    while ((n = std::fread(block, 1, sizeof block, f)) > 0) {
        bytes.insert(bytes.end(), block, block + n);
    }
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

/// `from` copied as `to` the same way (whole in memory: the homebrew menu is some 12 MB).
bool CopyFile(const std::string& from, const std::string& to, std::string& why) {
    std::vector<unsigned char> bytes;
    if (!ReadFile(from, bytes) || bytes.empty()) {
        why = _("Couldn't read ") + from;
        return false;
    }
    return WriteFile(to, bytes, why);
}

} // namespace

bool Available() {
    return !Built().empty();
}

bool Installed() {
    return IsStandIn(kMenu) && IsNro(kRealMenu);
}

bool Install(std::string& why) {
    const std::vector<unsigned char> standin = Built();
    if (standin.empty()) {
        why = _("This build of nx2-flow doesn't have the stand-in in it");
        return false;
    }
    if (IsStandIn(kMenu)) {
        // (there already: the homebrew menu must be kept, and this build's stand-in goes over the one there)
        if (!IsNro(kRealMenu)) {
            why = std::string{_("The homebrew menu isn't in ")} + kRealMenu + _(": put it back as sdmc:/hbmenu.nro first");
            return false;
        }
        return WriteFile(kMenu, standin, why);
    }
    if (!IsNro(kMenu)) {
        why = _("No homebrew menu at sdmc:/hbmenu.nro");
        return false;
    }
    MakeFolders(kHome);
    if (!CopyFile(kMenu, kRealMenu, why)) {
        return false;
    }
    if (SizeOf(kRealMenu) != SizeOf(kMenu) || !IsNro(kRealMenu)) {
        why = std::string{_("The copy in ")} + kRealMenu + _(" isn't whole");
        return false;
    }
    if (!WriteFile(kMenu, standin, why)) {
        std::string again;
        CopyFile(kRealMenu, kMenu, again); // (the homebrew menu back where it was)
        return false;
    }
    return true;
}

bool Remove(std::string& why) {
    if (!IsStandIn(kMenu)) {
        why = _("sdmc:/hbmenu.nro isn't the stand-in: nothing to take away");
        return false;
    }
    if (!IsNro(kRealMenu)) {
        why = std::string{_("The homebrew menu isn't in ")} + kRealMenu + _(": copy one to sdmc:/hbmenu.nro from a computer");
        return false;
    }
    if (!CopyFile(kRealMenu, kMenu, why)) {
        return false;
    }
    if (!IsNro(kMenu) || IsStandIn(kMenu)) {
        why = _("The homebrew menu didn't go back as sdmc:/hbmenu.nro");
        return false;
    }
    std::remove(OnCard(kRealMenu).c_str());
    ClearMark();
    return true;
}

void LeaveMark(const std::string& self) {
    if (!Installed()) {
        return;
    }
    if (std::FILE* f = std::fopen(OnCard(kMark).c_str(), "wb")) {
        // (the menu, then the time it was left, on the clock the stand-in reads it by: standin/source/main.c)
        std::fputs((self + "\n" + std::to_string(static_cast<long long>(std::time(nullptr))) + "\n").c_str(), f);
        std::fclose(f);
    }
}

void ClearMark() {
    // (only when it is there: yuzu, where the Switch 1 build is tried, ends the program on a remove whose folder isn't there)
    if (Exists(kMark)) {
        std::remove(OnCard(kMark).c_str());
    }
}

} // namespace Flow::StandIn
