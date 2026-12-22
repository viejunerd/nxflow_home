// Games in folders within folders (source/library.cpp's ScanGames), on a pretend card. make nestedtest
#include "library.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;
static int checked, failed;
static void Check(bool ok, const std::string& what) {
    ++checked;
    if (!ok) {
        ++failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

int main(int argc, char** argv) {
    const fs::path root = fs::path{argc > 1 ? argv[1] : "nested_test"} / "card";
    Flow::SetCardRoot(root.string());
    const auto put = [&](const std::string& p) {
        fs::create_directories((root / p.substr(1)).parent_path());
        std::ofstream{root / p.substr(1)} << "x";
    };
    const std::string g = Flow::kDefaultGames;
    std::string deep = g;
    for (int k = 0; k < 15; ++k) {
        deep += "/level " + std::to_string(k);
    }
    const std::set<std::string> games{g + "/Top [0100000000010000].nsp",
                                      g + "/Switch 2/RPG/A/Series/One/Two [0400000000020000].nsp",
                                      g + "/Switch 1/Action/B/Series/One/Three [0100000000030000].xci",
                                      deep + "/Four [0100000000040000].nsp"};
    for (const std::string& p : games) {
        put(p);
    }
    const std::string folder = g + "/Switch 1/Unpacked/C/D/E/Five";
    put(folder + "/exefs/main"), put(folder + "/romfs.bin");
    put(g + "/Switch 1/mods/x/romfs/a/not a game.nsp");
    put(g + "/.hidden/no [0100000000060000].nsp");
    put("/Nintendo/Contents/registered/00000001/a/no [0100000000070000].nsp");
    const auto paths = [&](const std::string& from) {
        std::multiset<std::string> out;
        for (const Flow::Game& game : Flow::ScanGames(from)) {
            out.insert(game.path);
        }
        return out;
    };
    std::multiset<std::string> all(games.begin(), games.end());
    all.insert(folder);
    Check(paths(g) == all, "every game of the games folder, however deep, once");
    Check(paths("/") == all, "the same from the card's top, the system's folders not searched");
    if (failed) {
        for (const std::string& p : paths(g)) {
            std::printf("  %s\n", p.c_str());
        }
    }
    // A folder of games that has one game's own files loose in it too: that game, and the others all the same
    // (/Games/switch1 was listed as the one, and its other games were not; 2026-12-22)
    const auto list = [&](const char* what, const std::string& extra_a, const std::string& extra_b, const std::multiset<std::string>& more) {
        fs::remove_all(root);
        put("/Games/Two [0400000000020000].nsp");
        put("/Games/switch1/Neon [0100000000030000].nsp");
        put("/Games/switch1/sub/Other [0100000000040000].xci");
        put(extra_a), put(extra_b);
        std::multiset<std::string> want{"/Games/switch1/Neon [0100000000030000].nsp", "/Games/switch1/sub/Other [0100000000040000].xci"};
        want.insert(more.begin(), more.end());
        Check(paths("/Games/switch1") == want, std::string{what} + ": that folder chosen");
        want.insert("/Games/Two [0400000000020000].nsp");
        Check(paths("/Games") == want, std::string{what} + ": the folder above it chosen");
    };
    list("an NSP in parts", "/Games/switch1/Luigi [0100000000050000].nsp.001", "/Games/switch1/Luigi [0100000000050000].nsp.002",
         {"/Games/switch1/Luigi [0100000000050000].nsp.001"});
    list("files that look like parts", "/Games/switch1/00", "/Games/switch1/01", {});
    list("a NUP in parts", "/Games/switch1/Luigi.nup.001", "/Games/switch1/Luigi.nup.002", {"/Games/switch1/Luigi.nup.001"});
    list("a game unpacked in it", "/Games/switch1/exefs/main", "/Games/switch1/romfs.bin", {"/Games/switch1"});
    list("a game unpacked in it, its code packed", "/Games/switch1/exefs.nsp", "/Games/switch1/romfs.bin", {"/Games/switch1"});
    // (what is that game's own stays with it)
    fs::remove_all(root);
    put("/Games/Luigi/exefs/main"), put("/Games/Luigi/romfs.bin"), put("/Games/Luigi/aoc/a/x.nsp");
    std::ofstream{root / "Games/Luigi/info.txt"} << "title_id=0100000000050000\n";
    put("/Games/Luigi/Update [0100000000050800].nsp"), put("/Games/Luigi/DLC [0100000000051001].nsp");
    Check(paths("/Games") == std::multiset<std::string>{"/Games/Luigi"}, "an unpacked game's update and DLC beside it");

    std::printf("%d checked, %d failed\n", checked, failed);
    return failed ? 1 : 0;
}
