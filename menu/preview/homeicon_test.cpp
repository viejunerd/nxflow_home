// SPDX-License-Identifier: GPL-2.0-or-later

// Host unit tests for the games' programs for the HOME menu (menu/source/homeicon.h): the NRO made for a game is read back as
// the shelf and the homebrew menu read one, the program in it is the same but for the id, and the argument it starts the menu
// with is taken. With a path given (menu/homeicon/out/homeicon.nro), the same is done with the program itself.

#include <cstdio>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "homeicon.h"
#include "home_marks.h"
#include "library.h"
#include "lang.h"

namespace {

using Bytes = std::vector<std::uint8_t>;

int g_checked = 0;
int g_failed = 0;

void Check(bool held, const std::string& what) {
    ++g_checked;
    if (!held) {
        ++g_failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

constexpr char kMark[] = "NX2FLOW-HOME-ID:";

/// A pretend program of `size` bytes with the mark at `at` (0: without), and assets of its own after it.
Bytes Pretend(std::uint32_t size, std::size_t at) {
    Bytes b(size);
    for (std::size_t k = 0; k < b.size(); ++k) {
        b[k] = static_cast<std::uint8_t>(k * 7 + 3);
    }
    std::memcpy(b.data() + 0x10, "NRO0", 4);
    for (int k = 0; k < 4; ++k) {
        b[0x18 + k] = static_cast<std::uint8_t>(size >> (8 * k));
    }
    if (at) {
        std::memcpy(b.data() + at, kMark, 16);
        std::memset(b.data() + at + 16, 0, std::min<std::size_t>(64, size - at - 16)); // (cut short by the program's end)
    }
    const char* own = "ASET of its own";
    b.insert(b.end(), own, own + 15);
    return b;
}

Flow::Game SomeGame() {
    Flow::Game g;
    g.form = Flow::Game::Form::Nup;
    g.id = "0400f00000001000";
    g.title_id = 0x0400f00000001000ull;
    g.title = "Pok\xC3\xA9 Lantern: \"Harbor\"";
    g.publisher = "Somebody";
    g.version = "1.2.3";
    return g;
}

void Write(const std::string& card_path, const Bytes& bytes) {
    if (std::FILE* f = std::fopen(Flow::OnCard(card_path).c_str(), "wb")) {
        std::fwrite(bytes.data(), 1, bytes.size(), f);
        std::fclose(f);
    }
}

void Whole(const Bytes& base, std::uint32_t size, const std::string& name) {
    const Flow::Game game = SomeGame();
    const Bytes icon{0xFF, 0xD8, 0xFF, 0xE0, 1, 2, 3, 4, 5, 0xFF, 0xD9};
    std::string why;
    const Bytes nro = Flow::HomeIcon::Make(base, game, icon, why);
    Check(!nro.empty(), name + ": made (" + why + ")");
    if (nro.empty()) {
        return;
    }
    // the program: the same but for the id's 64 bytes
    std::size_t differ = 0, first = size;
    for (std::size_t k = 0; k < size; ++k) {
        if (nro[k] != base[k]) {
            first = std::min(first, k);
            ++differ;
        }
    }
    Check(differ == 16 && first >= 16 && std::memcmp(nro.data() + first - 16, kMark, 16) == 0, name + ": only the id was put in the program");
    Check(std::string(reinterpret_cast<const char*>(nro.data() + first)) == game.id, name + ": the id, with its ending zero");
    // what the shelf and the homebrew menu read of it
    Write("/one.nro", nro);
    Flow::Game read;
    Check(Flow::NroFacts("/one.nro", read), name + ": read as a program");
    Check(read.title == game.title && read.publisher == game.publisher && read.version == game.version, name + ": its name, publisher, version");
    Check(read.icon_bytes == icon.size() && read.icon_at + icon.size() <= nro.size() &&
              std::memcmp(nro.data() + read.icon_at, icon.data(), icon.size()) == 0, name + ": its icon");
    Check(nro.size() == size + 0x38 + icon.size() + 0x4000, name + ": nothing else in it");
}

} // namespace

int main(int argc, char** argv) {
    const std::string card = (std::filesystem::temp_directory_path() / "nx2-homeicon-test").string();
    std::filesystem::remove_all(card);
    std::filesystem::create_directories(card);
    Flow::SetCardRoot(card);

    Whole(Pretend(0x3000, 0x1230), 0x3000, "pretend program");
    if (argc > 1) {
        Bytes base;
        if (std::FILE* f = std::fopen(argv[1], "rb")) {
            for (int c; (c = std::fgetc(f)) != EOF;) {
                base.push_back(static_cast<std::uint8_t>(c));
            }
            std::fclose(f);
        }
        std::uint32_t size = 0;
        Check(base.size() > 0x80, std::string{"read "} + argv[1]);
        if (base.size() > 0x80) {
            std::memcpy(&size, base.data() + 0x18, 4);
            Whole(base, size, argv[1]);
        }
    }

    std::string why;
    Flow::Game game = SomeGame();
    Check(Flow::HomeIcon::Make(Pretend(0x3000, 0), game, {}, why).empty() && !why.empty(), "no place for the id: not made");
    Bytes twice = Pretend(0x3000, 0x1230);
    std::memcpy(twice.data() + 0x2000, kMark, 16);
    Check(Flow::HomeIcon::Make(twice, game, {}, why).empty(), "two places for the id: not made");
    Check(Flow::HomeIcon::Make(Pretend(0x3000, 0x2FE0), game, {}, why).empty(), "a place cut short by the program's end: not made");
    Bytes cut = Pretend(0x3000, 0x1230);
    cut.resize(0x2000);
    Check(Flow::HomeIcon::Make(cut, game, {}, why).empty(), "a program cut short: not made");
    Check(Flow::HomeIcon::Make({}, game, {}, why).empty(), "no program: not made");
    game.id = "../../hbmenu";
    Check(Flow::HomeIcon::Make(Pretend(0x3000, 0x1230), game, {}, why).empty() && !Flow::HomeIcon::Fits(game), "an id that isn't one: not made");

    // names too long, cut between characters; none, and a picture that isn't a JPEG
    game = SomeGame();
    game.title.clear();
    for (int k = 0; k < 300; ++k) {
        game.title += "\xC3\xA9";
    }
    game.publisher.clear();
    game.version = "1.0.0-a-very-long-one";
    Write("/one.nro", Flow::HomeIcon::Make(Pretend(0x3000, 0x1230), game, {1, 2, 3, 4, 5, 6}, why));
    Flow::Game read;
    Check(Flow::NroFacts("/one.nro", read) && read.title == game.title.substr(0, 510), "a long name: cut between characters");
    Check(read.publisher == "nx2-flow", "no publisher: nx2-flow's name (a forwarder tool takes no empty one)");
    Check(read.version == "1.0.0-a-very-lo", "a long version: 15 characters");
    Check(read.icon_bytes == 0, "a picture that isn't a JPEG: left out");

    // the games' programs aren't listed on the shelf; others are
    Flow::MakeFolders("/switch/nx2-icons");
    Flow::MakeFolders("/switch/other");
    Write(Flow::HomeIcon::PathOf(SomeGame()), Pretend(0x3000, 0x1230));
    Write("/switch/other/other.nro", Pretend(0x3000, 0x1230));
    const std::vector<Flow::Game> listed = Flow::ScanHomebrew();
    Check(listed.size() == 1 && listed[0].path == "/switch/other/other.nro", "the shelf: the other program alone");
    Check(Flow::HomeIcon::PathOf(SomeGame()).find(' ') == std::string::npos, "its path has no space");

    // where its game is
    const std::string where_id = "0400f00000001000";
    Check(Flow::HomeIcon::WhereIs(where_id) == -1, "where a game is: not known yet");
    for (int k : {1, 2, 0}) {
        Flow::HomeIcon::SetWhere(where_id, k);
        Check(Flow::HomeIcon::WhereIs(where_id) == k, "where a game is: kept (" + std::to_string(k) + ")");
    }
    Flow::HomeIcon::SetWhere(where_id, 7);
    Flow::HomeIcon::SetWhere("../../evil", 1);
    Check(Flow::HomeIcon::WhereIs(where_id) == 0 && Flow::HomeIcon::WhereIs("../../evil") == -1, "no other place, and no other file");

    // the place drawn on the icon, and a game moved since
    {
        const std::string id = SomeGame().id, at = std::string{Flow::HomeIcon::kFolder} + "/" + id;
        std::string why;
        Write(at + ".nro", Flow::HomeIcon::Make(Pretend(0x400, 0x200), SomeGame(), {}, why));
        Check(Flow::HomeIcon::BadgeOf(id) == -1, "no place drawn yet: not known");
        Write(at + ".badge", Bytes{'u', 's', 'b', '\n'});
        Flow::HomeIcon::SetWhere(id, 0);
        Check(Flow::HomeIcon::BadgeOf(id) == 1, "the place drawn: read");
        Check(Flow::HomeIcon::MovedGames().empty(), "not on HOME: not moved");
        Write(at + ".ini", Bytes{'h', 'o', 'm', 'e', '\n'});
        const auto moved = Flow::HomeIcon::MovedGames();
        Check(moved.size() == 1 && moved[0].id == id && moved[0].from == 1 && moved[0].to == 0 && moved[0].name == SomeGame().title,
              "on HOME, its game moved from the drive to the card: listed, with its name");
        Flow::HomeIcon::Later(moved);
        Check(Flow::HomeIcon::MovedGames().empty(), "Later: not asked again");
        Flow::HomeIcon::SetWhere(id, 2);
        Check(Flow::HomeIcon::MovedGames().size() == 1, "moved once more: asked again");
        Write(at + ".badge", Bytes{'p', 'c', '\n'});
        Check(Flow::HomeIcon::MovedGames().empty(), "put there again, where it is: not moved");
        // the style of the place drawn: an icon in another style than the one chosen offered to be made again, once for that style
        const auto text = [](const std::string& s) { return Bytes(s.begin(), s.end()); };
        Write(at + ".badge", text("pc\n"));
        Check(Flow::HomeIcon::OldLook("default") == std::vector<std::string>{id}, "before 0.9.1-home.5, without its line: listed");
        Write(at + ".badge", text("pc\nlook=1\n"));
        Check(Flow::HomeIcon::OldLook("default").size() == 1 && Flow::HomeIcon::BadgeOf(id) == 2, "look=1: listed, its place still read");
        Write(at + ".badge", text("pc\nlook=2\n"));
        Check(Flow::HomeIcon::OldLook("default").size() == 1, "0.9.1-home.5's: not the default");
        Check(Flow::HomeIcon::OldLook("classic").size() == 1 && Flow::HomeIcon::BadgeOf(id) == 2, "0.9.1-home.5's, the classic one: its pictures are others now");
        Write(at + ".badge", text("pc\nlook=pixel\n"));
        Check(Flow::HomeIcon::OldLook("pixel").size() == 1, "this style with its earlier pictures: listed");
        Write(at + ".badge", text("pc\nlook=pixel\ndrawn=" MARK_DRAWN "\n"));
        Check(Flow::HomeIcon::OldLook("pixel").empty() && Flow::HomeIcon::BadgeOf(id) == 2, "this style: not listed, its place still read");
        Check(Flow::HomeIcon::OldLook("neon").size() == 1, "another style chosen: listed");
        Write(at + ".badge", text("none\n"));
        Check(Flow::HomeIcon::OldLook("default").empty(), "no place drawn: no style to change");
        Write(at + ".badge", text("usb\nlook=default\ndrawn=" MARK_DRAWN "\n"));
        Flow::HomeIcon::LookLater("crt");
        Check(Flow::HomeIcon::OldLook("crt").empty(), "Later: not asked again for that style");
        Check(Flow::HomeIcon::OldLook("lcd").size() == 1, "asked again for yet another");
        std::remove(Flow::OnCard(std::string{Flow::HomeIcon::kFolder} + "/look.later").c_str());
        Check(Flow::HomeIcon::OldLook("crt").size() == 1, "asked again without its Later");
        // the styles: ten, by key, and each drawn over a picture where nx2-home draws it
        Check(Flow::HomeIcon::MarkStyles() == 10 && std::string{Flow::HomeIcon::MarkKey(0)} == "default" &&
                  std::string{Flow::HomeIcon::MarkKey(99)} == "default",
              "ten styles, the first the default");
        bool keys = true;
        for (int k = 0; k < Flow::HomeIcon::MarkStyles(); ++k) {
            keys = keys && Flow::HomeIcon::MarkOf(Flow::HomeIcon::MarkKey(k)) == k;
        }
        Check(keys && Flow::HomeIcon::MarkOf("nothing") == 0, "each key read back; an unknown one: the default");
        const std::vector<std::uint32_t> plain = Flow::HomeIcon::MarkPicture("/nowhere.jpg");
        bool drawn = plain.size() == 256u * 256u;
        for (int k = 0; drawn && k < Flow::HomeIcon::MarkStyles(); ++k) {
            for (int p = 0; p < 3; ++p) {
                const std::vector<std::uint32_t> over = Flow::HomeIcon::MarkOver(plain, k, p);
                int changed_in = 0, changed_out = 0;
                for (int y = 0; y < 256; ++y) {
                    for (int x = 0; x < 256; ++x) {
                        const bool corner = x >= 256 - 10 - 66 && x < 256 - 10 && y >= 256 - 10 - 66 && y < 256 - 10;
                        if (over[y * 256 + x] != plain[y * 256 + x]) {
                            ++(corner ? changed_in : changed_out);
                        }
                    }
                }
                drawn = drawn && changed_in > 300 && changed_out == 0;
            }
        }
        Check(drawn, "every style and place drawn in its corner, and nowhere else");
        Write(at + ".badge", Bytes{'n', 'o', 'n', 'e', '\n'});
        Flow::HomeIcon::SetWhere(id, 1);
        Check(Flow::HomeIcon::BadgeOf(id) == 3 && Flow::HomeIcon::MovedGames().empty(), "no place drawn: never moved");
        for (const char* ext : {".nro", ".badge", ".ini", ".later", ".from"}) {
            std::remove(Flow::OnCard(at + ext).c_str());
        }
        Check(Flow::HomeIcon::InstallerArgs({id}, "sdmc:/m.nro", false).find("\"badges=off\"") != std::string::npos &&
                  Flow::HomeIcon::InstallerArgs({id}, "sdmc:/m.nro").find("badges") == std::string::npos,
              "the place off: said to nx2-home");
    }

    // the menu in Spanish: nx2-home's screens too, and its text from the catalogue
    Lang::Choose(Lang::Spanish);
    Check(Flow::HomeIcon::InstallerArgs({"0400f00000001000"}, "sdmc:/m.nro").find(" \"lang=es\"") != std::string::npos &&
              std::string{Lang::Tr("Later")} == "M\xC3\xA1s tarde" && std::string{Lang::Tr("not in the catalogue")} == "not in the catalogue",
          "Spanish: said to nx2-home, and its words");
    Lang::Choose(Lang::English);
    Check(Flow::HomeIcon::InstallerArgs({"0400f00000001000"}, "sdmc:/m.nro").find("lang") == std::string::npos &&
              std::string{Lang::Tr("Later")} == "Later",
          "English: nothing said, its words as they are");
    Lang::SetSystem("es-419");
    Lang::Choose(Lang::Auto);
    Check(Lang::IsSpanish() && std::string{Lang::ChoiceKey(Lang::Chosen())} == "auto", "the console's language: Spanish of Latin America too");
    Lang::SetSystem("en-US");
    Lang::Choose(Lang::Auto);
    Check(!Lang::IsSpanish(), "the console's language: English");
    Check(Lang::Fill("{game} from {from} to {to}", {{"game", "G"}, {"from", "A"}, {"to", "B"}}) == "G from A to B", "a sentence filled in");

    // what nx2-home is started with
    Check(Flow::HomeIcon::InstallerArgs({"0400f00000001000", "0100f00000002000"}, "sdmc:/a b/m.nro") ==
              " \"icons=0400f00000001000,0100f00000002000\" \"menu=sdmc:/a b/m.nro\"", "the installer's arguments: two games");
    Check(Flow::HomeIcon::InstallerArgs({}, "sdmc:/m.nro") == " \"icons=\" \"menu=sdmc:/m.nro\"", "none: only the list");
    Check(Flow::HomeIcon::RemoverArgs("0400f00000001000", "sdmc:/a b/m.nro") == " \"remove=0400f00000001000\" \"menu=sdmc:/a b/m.nro\"",
          "its arguments to take a deleted game's icon off");
    {
        const std::string ini = Flow::OnCard(std::string{Flow::HomeIcon::kFolder} + "/0400f00000001000.ini");
        std::filesystem::remove(ini);
        Check(!Flow::HomeIcon::OnHome("0400f00000001000") && !Flow::HomeIcon::OnHome(""), "not on HOME");
        std::filesystem::create_directories(std::filesystem::path{ini}.parent_path());
        std::ofstream{ini} << "home=0400123400000000\n";
        Check(Flow::HomeIcon::OnHome("0400f00000001000") && !Flow::HomeIcon::OnHome("0400f0000000100"), "on HOME, by its record");
    }

    // the argument
    Check(Flow::HomeIcon::Asked("start=0400F00000001000") == "0400f00000001000", "start=<id>, in lower case");
    for (const char* bad : {"", "start=", "start=0400f0000000100", "start=0400f00000001000 ", "start=../nx2-flow.nro1", "menu=0400f00000001000",
                            "xstart=0400f00000001000"}) {
        Check(Flow::HomeIcon::Asked(bad).empty(), std::string{"not taken: "} + bad);
    }

    std::filesystem::remove_all(card);
    std::printf("%d checked, %d failed\n", g_checked, g_failed);
    return g_failed ? 1 : 0;
}
