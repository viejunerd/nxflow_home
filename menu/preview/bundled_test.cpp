// The files built into nx2-flow (source/bundled.cpp), on a computer: written on a pretend card, put right when they differ, the
// user's plugins left alone, and the menu put in its own place. make bundledtest
#include "bundled.h"
#include "library.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace Flow;

static int checked, failed;
static void Check(bool ok, const std::string& what) {
    ++checked;
    if (!ok) {
        ++failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}
static fs::path root;
static fs::path At(const std::string& p) { return root / p.substr(1); }
static void Put(const std::string& p, const std::string& text) {
    fs::create_directories(At(p).parent_path());
    std::ofstream{At(p), std::ios::binary} << text;
}
static std::string Read(const std::string& p) {
    std::ifstream f{At(p), std::ios::binary};
    return {std::istreambuf_iterator<char>{f}, {}};
}
static void Fresh() {
    fs::remove_all(root);
    fs::create_directories(root / "switch");
}
static int Count(const std::string& folder) {
    return static_cast<int>(std::distance(fs::directory_iterator{At(folder)}, fs::directory_iterator{}));
}
static Bundled::File Of(const char* path, const std::string& s) {
    return {path, reinterpret_cast<const unsigned char*>(s.data()), s.size()};
}
/// A program with a name and a version, as an NRO keeps them; `more` tells two of one version apart.
static std::string Nro(const std::string& version, const std::string& more = "") {
    std::string out(0x100, '\0');
    std::memcpy(out.data() + 0x10, "NRO0", 4);
    const std::uint32_t size = 0x100;
    std::memcpy(out.data() + 0x18, &size, 4);
    std::string head(0x38, '\0'), nacp(0x4000, '\0');
    std::memcpy(head.data(), "ASET", 4);
    const std::uint64_t at = 0x38, bytes = 0x4000;
    std::memcpy(head.data() + 0x18, &at, 8);
    std::memcpy(head.data() + 0x20, &bytes, 8);
    std::strcpy(nacp.data(), "nx2-flow");
    std::strcpy(nacp.data() + 0x200, "someone");
    std::strcpy(nacp.data() + 0x3060, version.c_str());
    return out + head + nacp + more;
}

int main(int argc, char** argv) {
    root = fs::path{argc > 1 ? argv[1] : "bundled_test"} / "card";
    SetCardRoot(root.string());
    const std::string game = std::string(700000, 'G') + "loader", standin = "stand-in", ini = "[PLUGIN]\n";
    const std::vector<Bundled::File> files{Of(kGameNro, game), Of("/nx2-flow/standin.nso", standin)};
    const std::vector<Bundled::File> plugins{Of("a.ini", ini), Of("b.ini", ini)};
    std::string why;
    const std::string menu = kMenuNro, folder = menu.substr(0, menu.rfind('/'));

    // the files
    Fresh();
    Check(Bundled::Write(files, why) && Read(kGameNro) == game && Read("/nx2-flow/standin.nso") == standin, "written on an empty card");
    const auto when = fs::last_write_time(At(kGameNro));
    Check(Bundled::Write(files, why) && fs::last_write_time(At(kGameNro)) == when, "not written again when it is the same");
    for (const std::string& other : {std::string{"old"}, game + "x", game.substr(0, 5000), std::string(game.size(), 'G')}) {
        Put(kGameNro, other);
        Check(Bundled::Write(files, why) && Read(kGameNro) == game, "another one put right");
    }
    Check(Count(folder) == 1 && Count("/nx2-flow") == 1, "nothing left beside them");
    Put(std::string{kGameNro} + ".old", "left"), Put(std::string{kGameNro} + ".new", "left"), Put(kGameNro, "old");
    Check(Bundled::Write(files, why) && Read(kGameNro) == game && Count(folder) == 1, "after one cut short");
    Fresh();
    Put("/nx2-flow", "a file in the folder's place");
    Check(!Bundled::Write(files, why) && why.find("standin.nso") != std::string::npos && Read(kGameNro) == game, "one can't be: said, the rest written");

    // the plugins
    Fresh();
    Check(Bundled::WritePlugins(plugins, why) && Read("/nx2-flow/plugins/a.ini") == ini && Count("/nx2-flow/plugins") == 2 && Count("/nx2-flow") == 1,
          "plugins on a new card");
    fs::remove(At("/nx2-flow/plugins/a.ini"));
    Put("/nx2-flow/plugins/b.ini", "mine");
    Check(Bundled::WritePlugins(plugins, why) && !Exists("/nx2-flow/plugins/a.ini") && Read("/nx2-flow/plugins/b.ini") == "mine",
          "one deleted, one changed: left so");

    // the menu in its place
    const std::string mine = Nro("0.9.1-home.8");
    Fresh();
    Put("/switch/nx2-flow.nro", mine);
    Check(Bundled::Settle("/switch/nx2-flow.nro", "0.9.1-home.8") == menu && Read(menu) == mine && !Exists("/switch/nx2-flow.nro"), "moved from /switch");
    Check(Bundled::Settle(menu, "0.9.1-home.8") == menu && Read(menu) == mine, "in its place already");
    Put(menu, Nro("0.9.1-home.7"));
    Put("/switch/nx2-flow.nro", mine);
    Check(Bundled::Settle("/switch/nx2-flow.nro", "0.9.1-home.8") == menu && Read(menu) == mine && Count(folder) == 1, "over an older one");
    for (const char* v : {"0.9.1-home.8", "0.9.1-home.9"}) {
        const std::string there = Nro(v, "there");
        Put(menu, there);
        Put("/switch/try.nro", mine);
        Check(Bundled::Settle("/switch/try.nro", "0.9.1-home.8") == "/switch/try.nro" && Read(menu) == there && Read("/switch/try.nro") == mine,
              "the same or a newer one there: both left");
    }
    Put(menu, "damaged");
    Check(Bundled::Settle("/switch/try.nro", "0.9.1-home.8") == menu && Read(menu) == mine, "over a damaged one");
    Fresh();
    Put("/hbmenu.nro", mine);
    Check(Bundled::Settle("/hbmenu.nro", "0.9.1-home.8") == menu && Read(menu) == mine && Read("/hbmenu.nro") == mine, "copied from elsewhere");
    Check(Bundled::Settle("/none.nro", "0.9.1-home.8") == "/none.nro", "a path that isn't there");

    std::printf("%d checked, %d failed\n", checked, failed);
    return failed ? 1 : 0;
}
