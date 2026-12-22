// SPDX-License-Identifier: GPL-2.0-or-later
//
// A game's icon for the HOME menu: its program, made and written (homeicon.h).

#include "homeicon.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "home_marks.h"
#include "stb_image.h"
#include "lang.h" // (last: its _() is a macro)

#ifdef __SWITCH__
// The program, built in (menu/homeicon, source/homeicon_nro.S)
extern "C" const unsigned char kHomeIconNro[];
extern "C" const unsigned char kHomeIconNroEnd[];
#ifndef NX2FLOW_SWITCH1
// The one that puts them on the HOME menu (menu/homeput, source/homeput_nro.S)
extern "C" const unsigned char kHomePutNro[];
extern "C" const unsigned char kHomePutNroEnd[];
#endif
#endif

namespace Flow::HomeIcon {
namespace {

constexpr char kMark[] = "NX2FLOW-HOME-ID:"; // (menu/homeicon/source/main.c: 16 characters, then room for the id)
constexpr std::size_t kMarkSize = sizeof kMark - 1;
constexpr std::size_t kIdRoom = 64;
constexpr std::size_t kNacpSize = 0x4000;
constexpr std::size_t kAssetHead = 0x38;
constexpr std::size_t kMostIcon = 4u << 20;

std::vector<std::uint8_t> Built() {
#ifdef __SWITCH__
    return {kHomeIconNro, kHomeIconNroEnd};
#else
    return {};
#endif
}

void Put32(std::uint8_t* at, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) {
        at[k] = static_cast<std::uint8_t>(v >> (8 * k));
    }
}

void Put64(std::uint8_t* at, std::uint64_t v) {
    Put32(at, static_cast<std::uint32_t>(v));
    Put32(at + 4, static_cast<std::uint32_t>(v >> 32));
}

/// A text for a field of `room` bytes, its ending zero among them: cut between characters, not within one (UTF-8).
std::string Cut(const std::string& text, std::size_t room) {
    std::size_t n = std::min(text.size(), room - 1);
    while (n < text.size() && n > 0 && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80) {
        --n;
    }
    return text.substr(0, n);
}

/// The name, publisher and version a program is listed by. None may be empty: a forwarder tool refuses one that is.
std::vector<std::uint8_t> Nacp(const Game& game) {
    std::vector<std::uint8_t> nacp(kNacpSize, 0);
    const std::string title = Cut(game.title.empty() ? game.id : game.title, 0x200);
    const std::string publisher = Cut(game.publisher.empty() ? std::string{kName} : game.publisher, 0x100);
    const std::string version = Cut(game.version.empty() ? std::string{"1.0.0"} : game.version, 0x10);
    for (std::size_t lang = 0; lang < 16; ++lang) {
        std::copy(title.begin(), title.end(), nacp.begin() + static_cast<std::ptrdiff_t>(lang * 0x300));
        std::copy(publisher.begin(), publisher.end(), nacp.begin() + static_cast<std::ptrdiff_t>(lang * 0x300 + 0x200));
    }
    std::copy(version.begin(), version.end(), nacp.begin() + 0x3060);
    // (the game's languages, for the title nx2-home makes of this: the console answers what runs in its place by them)
    const std::uint32_t languages = game.form == Game::Form::Folder ? FolderLanguages(game) : 0;
    for (int k = 0; k < 4; ++k) {
        nacp[0x302C + k] = static_cast<std::uint8_t>(languages >> (8 * k));
    }
    return nacp;
}

bool IsHex16(const std::string& id) {
    return id.size() == 16 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

bool IsJpeg(const std::vector<std::uint8_t>& bytes) {
    return bytes.size() > 4 && bytes.size() <= kMostIcon && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF;
}

std::vector<std::uint8_t> ReadIcon(const Game& game) {
    std::vector<std::uint8_t> bytes;
    if (std::FILE* f = std::fopen(OnCard(std::string{kCache} + "/" + game.id + ".jpg").c_str(), "rb")) {
        std::uint8_t block[1 << 14];
        std::size_t n = 0;
        while (bytes.size() <= kMostIcon && (n = std::fread(block, 1, sizeof block, f)) > 0) {
            bytes.insert(bytes.end(), block, block + n);
        }
        std::fclose(f);
    }
    if (!IsJpeg(bytes)) {
        bytes.clear();
    }
    return bytes;
}

} // namespace

bool Available() {
    return !Built().empty();
}

bool Fits(const Game& game) {
    return game.IsGame() && IsHex16(game.id) && game.title_id != 0;
}

std::string PathOf(const Game& game) {
    return std::string{kFolder} + "/" + game.id + ".nro";
}

std::vector<std::uint8_t> Make(const std::vector<std::uint8_t>& base, const Game& game, const std::vector<std::uint8_t>& icon,
                               std::string& why) {
    if (!IsHex16(game.id)) {
        why = _("the game has no title id");
        return {};
    }
    std::uint32_t size = 0;
    if (base.size() >= 0x80 && std::memcmp(base.data() + 0x10, "NRO0", 4) == 0) {
        for (int k = 0; k < 4; ++k) {
            size |= static_cast<std::uint32_t>(base[0x18 + k]) << (8 * k);
        }
    }
    if (size < 0x80 || size > base.size()) {
        why = _("this build's launcher isn't a program");
        return {};
    }
    std::vector<std::uint8_t> out(base.begin(), base.begin() + static_cast<std::ptrdiff_t>(size)); // (without its own assets)
    const auto at = std::search(out.begin(), out.end(), kMark, kMark + kMarkSize);
    if (at == out.end() || static_cast<std::size_t>(out.end() - at) < kMarkSize + kIdRoom ||
        std::search(at + 1, out.end(), kMark, kMark + kMarkSize) != out.end()) {
        why = _("this build's launcher has no one place for the game's id");
        return {};
    }
    const auto id_at = at + static_cast<std::ptrdiff_t>(kMarkSize);
    std::fill(id_at, id_at + static_cast<std::ptrdiff_t>(kIdRoom), std::uint8_t{0});
    std::copy(game.id.begin(), game.id.end(), id_at);

    // (the assets, after the program: "ASET", then where its icon, its NACP and its RomFS are, from here, and their sizes)
    const std::vector<std::uint8_t> picture = IsJpeg(icon) ? icon : std::vector<std::uint8_t>{};
    const std::vector<std::uint8_t> nacp = Nacp(game);
    std::uint8_t head[kAssetHead] = {'A', 'S', 'E', 'T'};
    Put64(head + 0x08, kAssetHead);
    Put64(head + 0x10, picture.size());
    Put64(head + 0x18, kAssetHead + picture.size());
    Put64(head + 0x20, nacp.size());
    Put64(head + 0x28, kAssetHead + picture.size() + nacp.size());
    out.insert(out.end(), head, head + sizeof head);
    out.insert(out.end(), picture.begin(), picture.end());
    out.insert(out.end(), nacp.begin(), nacp.end());
    return out;
}

bool Create(const Game& game, bool& had_icon, std::string& why) {
    const std::vector<std::uint8_t> base = Built();
    if (base.empty()) {
        why = _("this build of nx2-flow doesn't have the launcher in it");
        return false;
    }
    const std::vector<std::uint8_t> icon = ReadIcon(game);
    had_icon = !icon.empty();
    const std::vector<std::uint8_t> nro = Make(base, game, icon, why);
    if (nro.empty()) {
        return false;
    }
    MakeFolders(kFolder);
    const std::string to = OnCard(PathOf(game)), fresh = to + ".new";
    std::FILE* f = std::fopen(fresh.c_str(), "wb");
    bool ok = f && std::fwrite(nro.data(), 1, nro.size(), f) == nro.size();
    if (f) {
        ok = std::fclose(f) == 0 && ok;
    }
    if (ok && Exists(PathOf(game))) {
        std::remove(to.c_str()); // (renaming over a file isn't taken everywhere)
    }
    if (!ok || std::rename(fresh.c_str(), to.c_str()) != 0) {
        std::remove(fresh.c_str());
        why = _("couldn't write ") + PathOf(game) + _(" (is the card full?)");
        return false;
    }
    return true;
}

namespace {
constexpr const char* kPlaces[] = {"sd", "usb", "pc"};
std::string PlaceFile(const std::string& id) {
    return std::string{kFolder} + "/" + id + ".from";
}
} // namespace

int WhereIs(const std::string& id) {
    char text[16] = {0};
    if (!IsHex16(id)) {
        return -1;
    }
    if (std::FILE* f = std::fopen(OnCard(PlaceFile(id)).c_str(), "rb")) {
        const std::size_t n = std::fread(text, 1, sizeof text - 1, f);
        std::fclose(f);
        text[n] = '\0';
        text[std::strcspn(text, "\r\n")] = '\0';
    }
    for (int k = 0; k < 3; ++k) {
        if (std::strcmp(text, kPlaces[k]) == 0) {
            return k;
        }
    }
    return -1;
}

void SetWhere(const std::string& id, int where) {
    if (!IsHex16(id) || where < 0 || where > 2 || WhereIs(id) == where) {
        return;
    }
    MakeFolders(kFolder);
    if (std::FILE* f = std::fopen(OnCard(PlaceFile(id)).c_str(), "wb")) {
        std::fprintf(f, "%s\n", kPlaces[where]);
        std::fclose(f);
    }
}

int BadgeOf(const std::string& id) {
    if (!IsHex16(id)) {
        return -1;
    }
    char text[16] = {0};
    std::FILE* f = std::fopen(OnCard(std::string{kFolder} + "/" + id + ".badge").c_str(), "rb");
    if (!f) {
        return -1;
    }
    const std::size_t n = std::fread(text, 1, sizeof text - 1, f);
    std::fclose(f);
    text[n] = '\0';
    text[std::strcspn(text, "\r\n")] = '\0';
    for (int k = 0; k < 3; ++k) {
        if (std::strcmp(text, kPlaces[k]) == 0) {
            return k;
        }
    }
    return std::strcmp(text, "none") == 0 ? 3 : -1;
}

const char* PlaceName(int where) {
    return where == 2 ? "a PC" : where == 1 ? _("the USB drive") : _("the microSD card");
}

namespace {
/// The name its program on the card has (the NACP's first one): the game's, as nx2-flow gave it.
std::string NameOf(const std::string& id) {
    std::vector<std::uint8_t> nro;
    if (std::FILE* f = std::fopen(OnCard(std::string{kFolder} + "/" + id + ".nro").c_str(), "rb")) {
        std::uint8_t block[1 << 14];
        for (std::size_t n; nro.size() < (8u << 20) && (n = std::fread(block, 1, sizeof block, f)) > 0;) {
            nro.insert(nro.end(), block, block + n);
        }
        std::fclose(f);
    }
    const auto get = [&](std::size_t at, int bytes) {
        std::uint64_t v = 0;
        for (int k = 0; k < bytes && at + k < nro.size(); ++k) {
            v |= static_cast<std::uint64_t>(nro[at + k]) << (8 * k);
        }
        return v;
    };
    if (nro.size() < 0x80 || std::memcmp(nro.data() + 0x10, "NRO0", 4) != 0) {
        return id;
    }
    const std::size_t aset = get(0x18, 4);
    if (aset + kAssetHead > nro.size() || std::memcmp(nro.data() + aset, "ASET", 4) != 0) {
        return id;
    }
    const std::uint64_t at = aset + get(aset + 0x18, 8), size = get(aset + 0x20, 8);
    if (size < 0x200 || at + 0x200 > nro.size()) {
        return id;
    }
    const char* name = reinterpret_cast<const char*>(nro.data() + at);
    const std::string got(name, strnlen(name, 0x200));
    return got.empty() ? id : got;
}

std::string ReadLine(const std::string& path) {
    char text[64] = {0};
    if (std::FILE* f = std::fopen(OnCard(path).c_str(), "rb")) {
        text[std::fread(text, 1, sizeof text - 1, f)] = '\0';
        std::fclose(f);
    }
    text[std::strcspn(text, "\r\n")] = '\0';
    return text;
}
} // namespace

std::vector<Moved> MovedGames() {
    std::vector<Moved> out;
    std::vector<std::string> files;
    ListFolders(kFolder, &files);
    std::sort(files.begin(), files.end());
    for (const std::string& file : files) {
        const std::string id = file.size() == 22 && file.compare(16, 6, ".badge") == 0 ? file.substr(0, 16) : std::string{};
        const int from = BadgeOf(id), to = WhereIs(id);
        // (on HOME, its place drawn, and that place not the one its game was last found in)
        if (from < 0 || from > 2 || to < 0 || to == from || !Exists(std::string{kFolder} + "/" + id + ".ini") ||
            ReadLine(std::string{kFolder} + "/" + id + ".later") == kPlaces[to]) {
            continue;
        }
        out.push_back({id, NameOf(id), from, to});
    }
    return out;
}

void Later(const std::vector<Moved>& moved) {
    for (const Moved& m : moved) {
        if (std::FILE* f = std::fopen(OnCard(std::string{kFolder} + "/" + m.id + ".later").c_str(), "wb")) {
            std::fprintf(f, "%s\n", kPlaces[m.to]);
            std::fclose(f);
        }
    }
}

int MarkStyles() {
    return MARK_STYLES;
}

const char* MarkKey(int style) {
    return mark_keys[style >= 0 && style < MARK_STYLES ? style : 0];
}

int MarkOf(const std::string& key) {
    for (int k = 0; k < MARK_STYLES; ++k) {
        if (key == mark_keys[k]) {
            return k;
        }
    }
    return 0;
}

std::vector<std::uint32_t> MarkPicture(const std::string& picture) {
    constexpr int N = 256;
    std::vector<std::uint32_t> out(N * N);
    std::vector<unsigned char> bytes;
    if (std::FILE* f = std::fopen(OnCard(picture).c_str(), "rb")) {
        unsigned char block[1 << 14];
        for (std::size_t n; bytes.size() < (8u << 20) && (n = std::fread(block, 1, sizeof block, f)) > 0;) {
            bytes.insert(bytes.end(), block, block + n);
        }
        std::fclose(f);
    }
    int w = 0, h = 0, c = 0;
    unsigned char* src = bytes.empty() ? nullptr : stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &c, 3);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            unsigned rgb[3] = {static_cast<unsigned>(60 + x / 8), static_cast<unsigned>(70 + y / 8), 96}; // (no picture: a plain one)
            if (src && w > 0 && h > 0) { // (as nx2-home makes it: the middle of its longer side, each pixel the average of what it covers)
                const int side = std::min(w, h), ox = (w - side) / 2, oy = (h - side) / 2;
                const int x0 = ox + x * side / N, y0 = oy + y * side / N;
                const int x1 = std::max(x0 + 1, ox + (x + 1) * side / N), y1 = std::max(y0 + 1, oy + (y + 1) * side / N);
                unsigned sum[3] = {0, 0, 0}, k = 0;
                for (int v = y0; v < y1; ++v) {
                    for (int u = x0; u < x1; ++u, ++k) {
                        for (int ch = 0; ch < 3; ++ch) {
                            sum[ch] += src[(static_cast<std::size_t>(v) * w + u) * 3 + ch];
                        }
                    }
                }
                for (int ch = 0; ch < 3; ++ch) {
                    rgb[ch] = sum[ch] / k;
                }
            }
            out[static_cast<std::size_t>(y) * N + x] = 0xFF000000u | rgb[2] << 16 | rgb[1] << 8 | rgb[0];
        }
    }
    stbi_image_free(src);
    return out;
}

std::vector<std::uint32_t> MarkOver(const std::vector<std::uint32_t>& picture, int style, int place) {
    constexpr int N = 256, B = MARK_SIZE, M = MARK_MARGIN;
    std::vector<std::uint32_t> out = picture;
    style = style >= 0 && style < MARK_STYLES ? style : 0;
    if (out.size() != static_cast<std::size_t>(N) * N || place < 0 || place > 2) {
        return out;
    }
    int w = 0, h = 0, c = 0;
    unsigned char* mark = stbi_load_from_memory(mark_png[style * 3 + place].png, static_cast<int>(mark_png[style * 3 + place].size), &w, &h, &c, 4);
    if (mark && w == B && h == B) { // (over the picture by its own see-through, as nx2-home draws it)
        for (int y = 0; y < B; ++y) {
            for (int x = 0; x < B; ++x) {
                const unsigned char* m = mark + (static_cast<std::size_t>(y) * B + x) * 4;
                std::uint32_t& p = out[static_cast<std::size_t>(N - M - B + y) * N + (N - M - B + x)];
                std::uint32_t mixed = 0xFF000000u;
                for (int ch = 0; ch < 3; ++ch) {
                    const unsigned under = (p >> (8 * ch)) & 0xFF;
                    mixed |= static_cast<std::uint32_t>((m[ch] * m[3] + under * (255 - m[3]) + 127) / 255) << (8 * ch);
                }
                p = mixed;
            }
        }
    }
    stbi_image_free(mark);
    return out;
}

std::vector<std::string> OldLook(const std::string& key) {
    std::vector<std::string> out;
    if (ReadLine(std::string{kFolder} + "/look.later") == "look=" + key + " " MARK_DRAWN) {
        return out;
    }
    std::vector<std::string> files;
    ListFolders(kFolder, &files);
    std::sort(files.begin(), files.end());
    for (const std::string& file : files) {
        const std::string id = file.size() == 22 && file.compare(16, 6, ".badge") == 0 ? file.substr(0, 16) : std::string{};
        const int place = BadgeOf(id);
        if (place < 0 || place > 2 || !Exists(std::string{kFolder} + "/" + id + ".ini")) {
            continue; // (no place drawn on it, or not on HOME)
        }
        char text[64] = {0};
        if (std::FILE* f = std::fopen(OnCard(std::string{kFolder} + "/" + id + ".badge").c_str(), "rb")) {
            text[std::fread(text, 1, sizeof text - 1, f)] = '\0';
            std::fclose(f);
        }
        const char* said = std::strstr(text, "\nlook=");
        std::string look = said ? std::string{said + 6, std::strcspn(said + 6, "\r\n")} : std::string{};
        if (look == "2") {
            look = "classic"; // (0.9.1-home.5 wrote its one look's number)
        }
        if (look != key || !std::strstr(text, "\ndrawn=" MARK_DRAWN "\n")) { // (or its earlier pictures)
            out.push_back(id);
        }
    }
    return out;
}

void LookLater(const std::string& key) {
    MakeFolders(kFolder);
    if (std::FILE* f = std::fopen(OnCard(std::string{kFolder} + "/look.later").c_str(), "wb")) {
        std::fprintf(f, "look=%s " MARK_DRAWN "\n", key.c_str());
        std::fclose(f);
    }
}

bool WriteInstaller([[maybe_unused]] std::string& why) {
#if defined(__SWITCH__) && !defined(NX2FLOW_SWITCH1)
    const std::size_t size = static_cast<std::size_t>(kHomePutNroEnd - kHomePutNro);
    const std::string to = OnCard(kInstaller), fresh = to + ".new";
    std::vector<unsigned char> block(1 << 18);
    const auto same = [&](const std::string& path) {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) {
            return false;
        }
        std::size_t at = 0, n = 0;
        bool ok = true;
        while (ok && (n = std::fread(block.data(), 1, block.size(), f)) > 0) {
            ok = at + n <= size && std::memcmp(block.data(), kHomePutNro + at, n) == 0;
            at += n;
        }
        std::fclose(f);
        return ok && at == size;
    };
    if (same(to)) {
        return true;
    }
    MakeFolders("/nx2-flow");
    std::FILE* f = std::fopen(fresh.c_str(), "wb");
    bool ok = f && std::fwrite(kHomePutNro, 1, size, f) == size;
    if (f) {
        ok = std::fclose(f) == 0 && ok;
    }
    ok = ok && same(fresh); // (read back: it is run)
    if (ok && Exists(kInstaller)) {
        std::remove(to.c_str());
    }
    if (!ok || std::rename(fresh.c_str(), to.c_str()) != 0) {
        std::remove(fresh.c_str());
        why = std::string{_("couldn't write ")} + kInstaller + _(" (is the card full?)");
        return false;
    }
    return true;
#else
    why = _("this build of nx2-flow doesn't have the installer in it");
    return false;
#endif
}

std::string InstallerArgs(const std::vector<std::string>& ids, const std::string& menu, bool badges, const std::string& marks) {
    std::string args = " \"icons=";
    for (std::size_t k = 0; k < ids.size(); ++k) {
        args += (k ? "," : "") + ids[k];
    }
    // (and the menu's language: the installer's screens are in Spanish too when it is)
    return args + "\" \"menu=" + menu + "\"" + (badges ? "" : " \"badges=off\"") + (marks.empty() ? "" : " \"marks=" + marks + "\"") +
           (Lang::IsSpanish() ? " \"lang=es\"" : "");
}

bool OnHome(const std::string& id) {
    return IsHex16(id) && Exists(std::string{kFolder} + "/" + id + ".ini");
}

std::string RemoverArgs(const std::string& id, const std::string& menu) {
    return " \"remove=" + id + "\" \"menu=" + menu + "\"" + (Lang::IsSpanish() ? " \"lang=es\"" : "");
}

std::string Asked(const std::string& argument) {
    constexpr const char* kKey = "start=";
    if (argument.rfind(kKey, 0) != 0) {
        return {};
    }
    std::string id = argument.substr(std::strlen(kKey));
    std::transform(id.begin(), id.end(), id.begin(), [](char c) { return c >= 'A' && c <= 'F' ? static_cast<char>(c + 32) : c; });
    return IsHex16(id) ? id : std::string{};
}

} // namespace Flow::HomeIcon
