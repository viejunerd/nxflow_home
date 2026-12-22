// SPDX-License-Identifier: GPL-2.0-or-later
//
// NSZs on a pretend card, made by the nsz tool itself from a made-up game (loader/tests/make_nsz.py): what is listed, what is read
// from one as it is, one in a single piece written again in blocks, and a game unpacked from it: the same as from its NSP.
//   ./nsz_test <the folder make_nsz.py filled>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "extract.h"
#include "library.h"
#include "nsz_blocks.h"

// (the 32-bit games' module, built into the menu: none here)
extern "C" {
extern const unsigned char kRom32Nso[1] = {}, kRom32NsoEnd[1] = {};
}

namespace fs = std::filesystem;
using namespace Flow;

namespace {
int checked, failed;
void Check(bool ok, const std::string& what) {
    ++checked;
    if (!ok) {
        ++failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}
std::string Bytes(const fs::path& p) {
    std::ifstream f{p, std::ios::binary};
    return {std::istreambuf_iterator<char>{f}, {}};
}
Extract::Progress Wait(bool cancel = false) {
    for (;;) {
        const Extract::Progress p = Extract::Look();
        if (p.finished) {
            Extract::Clear();
            return p;
        }
        if (cancel && p.done > (1u << 20)) {
            Extract::Cancel();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
std::string Find(const fs::path& folder, const char* id) {
    for (const auto& e : fs::directory_iterator(folder)) {
        if (e.path().filename().string().find(id) != std::string::npos) {
            return e.path().string();
        }
    }
    return {};
}
const char *const kGame = "[0100ABCD00010000]", *const kUpdate = "[0100ABCD00010800]", *const kDlc = "[0100ABCD00011001]";

/// Every file of the two folders the same.
bool SameTree(const fs::path& a, const fs::path& b) {
    std::size_t n = 0, m = 0;
    for (const auto& e : fs::recursive_directory_iterator(a)) {
        if (e.is_regular_file()) {
            ++n;
            const fs::path other = b / fs::relative(e.path(), a);
            if (!fs::exists(other) || (other.filename() != "direct.txt" && Bytes(e.path()) != Bytes(other))) {
                std::printf("differs: %s\n", other.c_str());
                return false;
            }
        }
    }
    for (const auto& e : fs::recursive_directory_iterator(b)) {
        m += e.is_regular_file();
    }
    return n > 2 && n == m;
}
} // namespace

#ifdef __linux__
// As the console has it: a file that is open is neither renamed nor deleted (a PC does both, and a rename of the NSZ still being
// read passed here and failed there).
#include <cerrno>
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
static bool IsOpen(const char* path) {
    char real[4096];
    if (!realpath(path, real)) {
        return false;
    }
    for (int fd = 0; fd < 256; ++fd) {
        char at[4096];
        const ssize_t n = readlink(("/proc/self/fd/" + std::to_string(fd)).c_str(), at, sizeof at - 1);
        if (n > 0 && std::string(at, static_cast<std::size_t>(n)) == real) {
            return true;
        }
    }
    return false;
}
extern "C" int rename(const char* from, const char* to) noexcept {
    if (IsOpen(from) || IsOpen(to)) {
        errno = EBUSY;
        return -1;
    }
    return static_cast<int>(syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, 0));
}
extern "C" int remove(const char* path) noexcept {
    if (IsOpen(path)) {
        errno = EBUSY;
        return -1;
    }
    return unlink(path) == 0 || rmdir(path) == 0 ? 0 : -1;
}
#endif

int main(int argc, char** argv) {
    if (argc < 2) {
        return 1;
    }
    const fs::path in = argv[1], card = in / "card";
    const std::string keys = (in / "prod.keys").string();
    fs::remove_all(card);
    fs::create_directories(card / "Games");
    fs::copy(in / "solid", card / "Games" / "switch1");
    std::string error;

    // listed: one game, its update and its DLC with it
    SetCardRoot(card.string());
    std::vector<Game> games = ScanGames("/Games");
    Check(games.size() == 1 && games[0].form == Game::Form::Nsp && games[0].error.empty() && games[0].id == "0100abcd00010000", "listed as one game");
    Check(games.size() == 1 && games[0].update.find("0800") != std::string::npos && games[0].addons == 1, "with its update and its DLC");
    Check(games.size() == 1 && games[0].title == "Made-up", "its name: " + (games.empty() ? "" : games[0].title));
    std::printf("listed: %s | %s\n", games.empty() ? "" : games[0].title.c_str(), games.empty() ? "" : games[0].note.c_str());
    Check(NszBlocks::Named("/a/B.NSZ") && NszBlocks::Named("B.xcz#0100") && NszBlocks::Named("B.nsz.001") && !NszBlocks::Named("/x.nsz/B.nsp") &&
              !NszBlocks::Named(".nsz"), "its ending");

    // looked into as they are, solid ones too
    Extract::ContainerFacts want;
    Check(Extract::Peek(Find(in / "nsp", kGame), keys, want, error) && want.bits == 64 && want.title == "Made-up Game", "an NSP's facts: " + error);
    for (const char* kind : {"block", "block14", "solid"}) {
        Extract::ContainerFacts got;
        Check(Extract::Peek(Find(in / kind, kGame), keys, got, error) && got.bits == 64 && got.title == want.title && got.icon == want.icon &&
                  got.title_id == want.title_id, std::string{"facts, "} + kind + ": " + error);
        std::uint64_t bytes = 1;
        Check(Extract::SolidNsz(Find(in / kind, kGame), bytes, error) && (bytes != 0) == (std::string{kind} == "solid"), std::string{"solid or not, "} + kind);
        Check(!Extract::CanPrepare("sdmc:" + Find(in / kind, kGame), ""), "never prepared");
    }

    // written again in blocks
    std::vector<std::string> files;
    std::uint64_t all = 0;
    for (const char* id : {kGame, kUpdate, kDlc}) {
        std::uint64_t bytes = 0;
        files.push_back(Find(card / "Games" / "switch1", id));
        Check(Extract::SolidNsz(files.back(), bytes, error) && bytes, "solid");
        all += bytes;
    }
    const std::string before = Bytes(files[0]);
    Check(Extract::StartBlocks(files, all, false, error), "started");
    Check(Wait(true).error == "canceled" && Bytes(files[0]) == before, "canceled: the file as it was");
    Check(std::distance(fs::directory_iterator(card / "Games" / "switch1"), {}) == 3, "and nothing left");
    {   // (a damaged one: refused, and kept)
        const std::string bad = (card / "Games" / "bad.nsz").string();
        std::string data = before;
        data[data.size() / 2] = static_cast<char>(data[data.size() / 2] ^ 0x55);
        data[data.size() / 2 + 1] = static_cast<char>(data[data.size() / 2 + 1] ^ 0x55);
        std::ofstream{bad, std::ios::binary} << data.substr(0, data.size() / 2 + 5000) << std::string(data.size() - data.size() / 2 - 5000, 'x');
        std::uint64_t bytes = 0;
        const bool looked = Extract::SolidNsz(bad, bytes, error);
        const bool refused = !looked || (Extract::StartBlocks({bad}, bytes, false, error) && !Wait().error.empty());
        Check(refused && Bytes(bad).size() == data.size() && std::distance(fs::directory_iterator(card / "Games"), {}) == 2, "a damaged one is refused and kept");
        fs::remove(bad);
    }
    Check(Extract::StartBlocks(files, all, false, error), "started again");
    const Extract::Progress p = Wait(); // (the first 0x4000 of the last one are not counted)
    Check(p.error.empty() && p.done == p.total - 2 * 0x4000ull, "written: " + p.error);
    std::printf("solid %zu bytes, in blocks %zu\n", before.size(), Bytes(files[0]).size());
    Check(std::distance(fs::directory_iterator(card / "Games" / "switch1"), {}) == 3, "nothing else left");
    for (const std::string& f : files) {
        std::uint64_t bytes = 1;
        Check(Extract::SolidNsz(f, bytes, error) && !bytes, "in blocks now");
    }
    games = ScanGames("/Games");
    Check(games.size() == 1 && games[0].addons == 1 && !games[0].update.empty(), "listed as before");

    // unpacked for LayeredFS: as from the NSPs
    const auto unpack = [&](const std::string& game, const std::string& update, const char* into) {
        return Extract::StartNsp(game, update, keys, (in / into).string(), 0, error) && (error = Wait().error).empty();
    };
    for (const char* into : {"out_nsp", "out_nsz"}) {
        fs::remove_all(in / into);
    }
    Check(unpack(Find(in / "nsp", kGame), Find(in / "nsp", kUpdate), "out_nsp"), "unpacked from the NSPs: " + error);
    Check(unpack(files[0], files[1], "out_nsz"), "unpacked from the NSZs: " + error);
    Check(SameTree(in / "out_nsp", in / "out_nsz"), "the same files");
    // in parts: each way they are named, written again by the size it comes to
    const auto cut = [&](const std::string& whole, std::size_t size, const std::string& to, const char* format, int first) {
        const std::string data = Bytes(whole);
        for (std::size_t at = 0; at < data.size(); at += size) {
            char end[16];
            std::snprintf(end, sizeof end, format, first++);
            std::ofstream{to + end, std::ios::binary} << data.substr(at, size);
        }
    };
    const auto names = [](const fs::path& folder) {
        std::string all_of;
        std::vector<std::string> list;
        for (const auto& e : fs::recursive_directory_iterator(folder)) {
            if (e.is_regular_file()) {
                list.push_back(fs::relative(e.path(), folder).string());
            }
        }
        std::sort(list.begin(), list.end());
        for (const std::string& n : list) {
            all_of += n + "\n";
        }
        return all_of;
    };
    const std::string g = std::string{"Made-up "} + kGame + "[v0].nsz", u = std::string{"Made-up "} + kUpdate + "[v65536].nsz",
                      d = std::string{"Made-up DLC "} + kDlc + "[v0].nsz";
    for (const bool small : {true, false}) {
        const std::string what = small ? "in parts, " : "in one part, ";
        const fs::path folder = card / (small ? "parts" : "joined");
        fs::create_directories(folder / u);
        cut(Find(in / "solid", kGame), 2500000, (folder / g).string() + ".", "%03d", 1);
        cut(Find(in / "solid", kUpdate), 300000, (folder / u).string() + "/", "%02d", 0);
        cut(Find(in / "solid", kDlc), 700000, (folder / d).string() + ".", "%02d", 0);
        std::ofstream{folder / ("._" + g)} << "a Mac's";
        games = ScanGames(small ? "/parts" : "/joined");
        Check(games.size() == 1 && games[0].error.empty() && !games[0].update.empty() && games[0].addons == 1 && games[0].title == "Made-up" &&
                  games[0].parts.size() == 3, what + "listed as one game with its update and DLC");
        if (games.size() != 1) {
            for (const Game& x : games) {
                std::printf("  %s | %s | %s\n", x.path.c_str(), x.note.c_str(), x.error.c_str());
            }
            continue;
        }
        const std::string game = OnCard(games[0].path), update = OnCard(games[0].update), dlc = (folder / (d + ".00")).string();
        Extract::ContainerFacts got;
        Check(Extract::Peek(game, keys, got, error) && got.title == want.title, what + "its facts: " + error);
        Check(NspTitleId(games[0].update) == 0x0100ABCD00010800ull, what + "its update's id");
        Check(!Extract::CanPrepare("sdmc:" + update, ""), what + "never prepared");
        const std::vector<std::string> split{game, update, dlc};
        std::uint64_t sum = 0;
        for (const std::string& f : split) {
            std::uint64_t bytes = 0;
            Check(Extract::SolidNsz(f, bytes, error) && bytes, what + "solid: " + error);
            sum += bytes;
        }
        const std::string was = names(folder);
        Check(Extract::StartBlocks(split, sum, false, error, 1300000) && Wait(true).error == "canceled" && names(folder) == was, what + "canceled: as it was");
        Check(Extract::StartBlocks(split, sum, false, error, small ? 1300000 : 0), what + "started");
        Check((error = Wait().error).empty(), what + "written: " + error);
        const std::string now = names(folder);
        std::printf("%s", now.c_str());
        if (small) {
            Check(now.find(g + ".001\n") != std::string::npos && now.find(g + ".006\n") != std::string::npos && now.find(g + "\n" + g) == std::string::npos &&
                      now.find(u + "/00\n") != std::string::npos && now.find(d + "\n") != std::string::npos && now.find(d + ".0") == std::string::npos,
                  "the parts' names (the DLC's comes to one part: one whole file)");
            for (const auto& e : fs::recursive_directory_iterator(folder)) {
                Check(!e.is_regular_file() || e.file_size() <= 1300000, "each part's size");
            }
        } else {
            Check(now == "._" + g + "\n" + d + "\n" + g + "\n" + u + "/00\n", "one file each: under a part's size");
        }
        games = ScanGames(small ? "/parts" : "/joined");
        Check(games.size() == 1 && games[0].addons == 1 && !games[0].update.empty(), what + "listed as before");
        if (games.size() == 1) {
            fs::remove_all(in / "out_parts");
            Check(unpack(OnCard(games[0].path), OnCard(games[0].update), "out_parts") && SameTree(in / "out_nsp", in / "out_parts"),
                  what + "unpacked: the same files: " + error);
        }
    }
    {   // a whole one on a card that takes no large file
        const fs::path folder = card / "whole";
        fs::create_directories(folder);
        fs::copy(Find(in / "solid", kGame), folder / g);
        std::uint64_t bytes = 0;
        Check(Extract::SolidNsz((folder / g).string(), bytes, error) && Extract::StartBlocks({(folder / g).string()}, bytes, true, error, 4000000) &&
                  Wait().error.empty() && names(folder) == g + ".001\n" + g + ".002\n", "a whole one cut by its size");
        // (the name it needs is taken: nothing changes)
        fs::remove_all(folder);
        fs::create_directories(folder);
        cut(Find(in / "solid", kGame), 2500000, (folder / g).string() + ".", "%03d", 1);
        std::ofstream{folder / g} << "another";
        const std::string was = names(folder);
        Check(Extract::StartBlocks({(folder / (g + ".001")).string()}, bytes, false, error) && !Wait().error.empty() && names(folder) == was &&
                  Bytes(folder / g) == "another" && Bytes(folder / (g + ".001")).size() == 2500000, "its name taken: all as it was");
    }
    std::printf("%d checked, %d failed\n", checked, failed);
    return failed ? 1 : 0;
}
