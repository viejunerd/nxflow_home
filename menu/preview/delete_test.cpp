// A game deleted whole (source/library.cpp's WhatToRemove, RemoveFiles, RemoveData), on a pretend card: all that is its own goes
// and every other file stays. make deletetest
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

static fs::path root;
static void Put(const std::string& p) {
    fs::create_directories((root / p.substr(1)).parent_path());
    std::ofstream{root / p.substr(1), std::ios::binary} << "0123456789";
}
static std::set<std::string> Files() {
    std::set<std::string> out;
    for (const auto& e : fs::recursive_directory_iterator{root}) {
        if (e.is_regular_file()) {
            out.insert("/" + fs::relative(e.path(), root).generic_string());
        }
    }
    return out;
}
static bool Dir(const std::string& p) {
    return fs::is_directory(root / p.substr(1));
}

/// Deletes the library's game `id` from a card of `mine` and `others`: only `others` may be left.
static void Case(const std::string& what, const std::string& id, const std::set<std::string>& mine, const std::set<std::string>& others,
                 bool keep_saves = false, const std::vector<std::string>& more_keep = {}, const std::string& games = "/Games") {
    fs::remove_all(root);
    fs::create_directories(root / games.substr(1));
    for (const auto& p : mine) Put(p);
    for (const auto& p : others) Put(p);
    std::vector<std::string> keep{games};
    keep.insert(keep.end(), more_keep.begin(), more_keep.end());
    const std::vector<Flow::Game> library = Flow::ScanGames(games);
    const Flow::Game* game = nullptr;
    for (const Flow::Game& g : library) {
        if (g.id == id) game = &g;
    }
    Check(game != nullptr, what + ": listed");
    if (!game) return;
    const Flow::Removal removal = Flow::WhatToRemove(*game, library, games, keep);
    Check(removal.id == id && !removal.items.empty() && removal.size > 0, what + ": found");
    const bool ok = Flow::RemoveFiles(removal, keep_saves, keep) && Flow::RemoveData(removal.id, keep_saves);
    Check(ok, what + ": no error");
    std::set<std::string> left = Files();
    left.erase("/nx2-flow/cache/library.txt");
    for (const std::string& p : left) {
        Check(others.count(p) != 0, what + ": should have gone: " + p);
    }
    for (const std::string& p : others) {
        Check(left.count(p) != 0, what + ": should have stayed: " + p);
    }
    Check(Dir(games), what + ": the games folder stays");
}

int main(int argc, char** argv) {
    root = fs::path{argc > 1 ? argv[1] : "delete_test"} / "card";
    Flow::SetCardRoot(root.string());
    const std::string id = "0100000000030000";
    const std::set<std::string> others{"/Games/Two [0100000000050000].nsp", "/Games/switch1/Three [0100000000070000].nsz",
                                       "/Games/switch1/Three update [0100000000070800][v65536].nsz", "/nx2-flow/0100000000070000/save/a",
                                       "/nx2-flow/covers/0100000000070000.jpg", "/nx2-flow/menu.cfg", "/nx2-flow/cache/0100000000050000.jpg"};
    const auto with = [](std::set<std::string> a, const std::set<std::string>& b) {
        a.insert(b.begin(), b.end());
        return a;
    };
    const std::set<std::string> data{"/nx2-flow/" + id + "/game.cfg", "/nx2-flow/" + id + "/mods/romfs/x", "/nx2-flow/cache/" + id + ".jpg",
                                     "/nx2-flow/cache/" + id + ".nspfacts", "/nx2-flow/covers/" + id + ".png", "/nx2-flow/covers/full/" + id + ".jpg"};
    const std::set<std::string> saves{"/nx2-flow/" + id + "/save/slot", "/nx2-flow/" + id + "/lfs-save/user/slot", "/nx2-flow/" + id + "/save-backups/1/x"};

    for (const std::string ext : {"nsp", "nsz", "xci", "xcz"}) {
        Case(ext, id, with(with({"/Games/switch1/Neon [" + id + "]." + ext}, data), saves), others);
        Case(ext + ", its saves kept", id, with({"/Games/switch1/Neon [" + id + "]." + ext}, data), with(others, saves), true);
    }
    const std::string m = "/Games/switch1/Metroid Dread/";
    Case("base, two updates and DLC in its folder", id,
         {m + "Metroid Dread [" + id + "][v0].nsz", m + "Metroid Dread [0100000000030800][v65536].nsz", m + "Metroid Dread [0100000000030800][v131072].nsz",
          m + "dlc/Metroid Dread DLC [0100000000031001].nsp", m + ".DS_Store", m + "._Metroid Dread [" + id + "][v0].nsz"}, others);
    Check(!Dir("/Games/switch1/Metroid Dread"), "its own folder, left empty, is gone");
    Check(Dir("/Games/switch1"), "the folder it was in stays");
    Case("its folder with something else in it", id, {m + "Metroid Dread [" + id + "].nsz"}, with(others, {m + "notes.txt"}));
    Case("the only game of a folder of games", id, {"/Games/alone/Neon [" + id + "].nsp"}, others);
    Check(Dir("/Games/alone"), "a folder not named as the game stays, empty");

    Case("in parts, .001", id, {"/Games/Neon [" + id + "].nsz.001", "/Games/Neon [" + id + "].nsz.002", "/Games/Neon [" + id + "].nsz.003"}, others);
    Case("in parts, .00", id, {"/Games/Neon [" + id + "].nsp.00", "/Games/Neon [" + id + "].nsp.01"}, others);
    Case("a folder of parts", id, {"/Games/Neon [" + id + "].nsp/00", "/Games/Neon [" + id + "].nsp/01"}, others);
    Check(!Dir("/Games/Neon [" + id + "].nsp"), "a folder of parts goes with them");
    Case("an update in parts", id,
         {"/Games/Neon [" + id + "].nsp", "/Games/Neon [0100000000030800][v65536].nsp.001", "/Games/Neon [0100000000030800][v65536].nsp.002"}, others);

    // game folders: whole, with its duplicate file, and one whose files are loose in a folder of other games
    const auto info = [&](const std::string& at) {
        std::ofstream{root / (at + "/info.txt").substr(1)} << "title_id=" << id << "\ntitle=Neon\n";
    };
    const auto folder_case = [&](const std::string& what, const std::string& at, const std::set<std::string>& mine, const std::set<std::string>& stay,
                                 bool keep_saves) {
        fs::remove_all(root);
        for (const auto& p : with(mine, {at + "/exefs/main", at + "/romfs.bin/00", at + "/romfs.bin/01", at + "/icon.jpg"})) Put(p);
        for (const auto& p : stay) Put(p);
        info(at);
        const std::vector<Flow::Game> library = Flow::ScanGames("/Games");
        const Flow::Game* game = nullptr;
        for (const Flow::Game& g : library) {
            if (g.id == id && g.form == Flow::Game::Form::Folder) game = &g;
        }
        Check(game != nullptr, what + ": listed");
        if (!game) return;
        const Flow::Removal removal = Flow::WhatToRemove(*game, library, "/Games", {"/Games"});
        Check(Flow::RemoveFiles(removal, keep_saves, {"/Games"}), what + ": no error");
        std::set<std::string> left = Files();
        left.erase("/nx2-flow/cache/library.txt"), left.erase("/nx2-flow/cache/" + id + ".jpg");
        Check(left == stay, what + ": what is left");
        if (left != stay) {
            for (const auto& p : left) std::printf("  left: %s\n", p.c_str());
        }
    };
    folder_case("a game folder", "/Games/Neon", {"/Games/Neon/aoc/1/x", "/Games/Neon/own notes.txt"}, others, false);
    folder_case("and its files", "/Games/Neon", {"/Games/switch1/Neon [" + id + "].nsz", "/Games/Neon [0100000000030800].nsp"}, others, false);
    folder_case("with its own NSP inside", "/Games/Neon", {"/Games/Neon/Neon [" + id + "].nsp"}, others, false);
    folder_case("loose in a folder of games", "/Games/switch1", {}, with(others, {"/Games/switch1/readme.txt"}), false);
    folder_case("loose in the games folder itself", "/Games", {}, others, false);
    folder_case("nx2-layered's, saves too", "/nx2/Neon", {"/nx2/Neon/save-lfs/u/a"}, others, false);
    folder_case("nx2-layered's, saves kept", "/nx2/Neon", {}, with(others, {"/nx2/Neon/save-lfs/u/a"}), true);

    // a dump of several games says which others go with it
    {
        fs::remove_all(root);
        const std::string dump = "/Games/Three in one.xci";
        Put(dump);
        std::vector<Flow::Game> library;
        for (const char* one : {"0100000000030000", "0100000000050000"}) {
            Flow::Game g;
            g.form = Flow::Game::Form::Nsp;
            g.card_dump = true;
            g.id = one, g.title = one;
            g.title_id = g.want = std::strtoull(one, nullptr, 16);
            g.path = dump + "#" + one;
            g.parts.push_back({dump, 10});
            library.push_back(g);
        }
        const Flow::Removal removal = Flow::WhatToRemove(library[0], library, "/Games", {"/Games"});
        Check(removal.items.size() == 1 && removal.also == std::vector<std::string>{"0100000000050000"}, "a dump of several games: the others are named");
        Check(Flow::RemoveFiles(removal, false, {"/Games"}) && Files().empty(), "and it goes");
    }
    // a game whose id isn't known: its own file alone; and no id ever means the menu's own folder
    {
        fs::remove_all(root);
        Put("/Games/No id.nsp"), Put("/Games/No id either.nsp"), Put("/nx2-flow/menu.cfg");
        const std::vector<Flow::Game> library = Flow::ScanGames("/Games");
        for (const Flow::Game& g : library) {
            if (g.path == "/Games/No id.nsp") {
                const Flow::Removal removal = Flow::WhatToRemove(g, library, "/Games", {"/Games"});
                Check(removal.items.size() == 1 && Flow::RemoveFiles(removal, false, {"/Games"}), "no id: deleted");
            }
        }
        for (const char* bad : {"", "..", "0100", "010000000003000/"}) {
            Check(!Flow::RemoveData(bad, false), "not an id: nothing is deleted");
        }
        Check(Files() == std::set<std::string>{"/Games/No id either.nsp", "/nx2-flow/menu.cfg"}, "no id: the rest stays");
    }
    // an update listed by itself (its game is a NUP, or isn't there): it alone goes, not the game nor what is kept of it
    {
        fs::remove_all(root);
        const std::string update = "/Games/Neon [0100000000030800][v65536].nsz", base = "/Games/Neon [" + id + "].nsp", save = "/nx2-flow/" + id + "/save/a";
        Put(update), Put(base), Put(save);
        Flow::Game g;
        g.form = Flow::Game::Form::Nsp;
        g.id = "0100000000030800", g.title_id = 0x0100000000030800ull, g.title = "Neon", g.path = update;
        g.parts.push_back({update, 10});
        const Flow::Removal removal = Flow::WhatToRemove(g, Flow::ScanGames("/Games"), "/Games", {"/Games"});
        Check(removal.items.size() == 1 && removal.also.empty() && Flow::RemoveFiles(removal, false, {"/Games"}) && Flow::RemoveData(removal.id, false) &&
                  Files() == std::set<std::string>{base, save},
              "an update by itself: it alone");
    }
    // on HOME: what takes its icon off stays; not on HOME: its program goes
    for (const bool on_home : {false, true}) {
        fs::remove_all(root);
        Put("/switch/nx2-icons/" + id + ".nro"), Put("/switch/nx2-icons/" + id + ".from"), Put("/switch/nx2-icons/0100000000050000.nro");
        if (on_home) Put("/switch/nx2-icons/" + id + ".ini");
        Check(Flow::RemoveData(id, false) && Files().size() == (on_home ? 4u : 1u), "its program for HOME");
    }
    std::printf("%d checked, %d failed\n", checked, failed);
    return failed ? 1 : 0;
}
