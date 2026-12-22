// The updater (source/update.cpp), on a computer: versions told apart, GitHub's answer read, SHA-256 against known values, and
// a release's programs put in place from a pretend release in a folder, whole, damaged, missing and cut short.
// make updatetest
#include "update.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using namespace Flow::Updater;

static int checked, failed;
static void Check(bool ok, const std::string& what) {
    ++checked;
    if (!ok) {
        ++failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

static void Write(const fs::path& p, const std::string& text) {
    std::ofstream{p, std::ios::binary} << text;
}
static std::string Read(const fs::path& p) {
    std::ifstream f{p, std::ios::binary};
    return {std::istreambuf_iterator<char>{f}, {}};
}

// A pretend GitHub: its addresses as files of `site` (the part after the host), an answer cut short where asked.
struct Site {
    fs::path root;
    std::string cut; // (the url whose file comes cut short)
    int asked{};
    Fetch Get() {
        return [this](const std::string& url, const std::string& to, const std::string&, const std::function<void(std::uint64_t, std::uint64_t)>& progress,
                      std::string& error) {
            ++asked;
            const std::string path = url.substr(url.find('/', 8) + 1);
            const fs::path from = root / path;
            if (!fs::exists(from)) {
                error = "HTTP 404";
                return false;
            }
            std::string data = Read(from);
            if (url == cut) {
                error = "connection closed unexpectedly";
                Write(to + ".part", data.substr(0, data.size() / 2));
                return false;
            }
            Write(to, data);
            if (progress) {
                progress(data.size(), data.size());
            }
            return true;
        };
    }
};

int main(int argc, char** argv) {
    const fs::path work = argc > 1 ? argv[1] : "update_test";
    fs::create_directories(work);

    // versions
    Check(Compare("v0.9.1-home.6", "0.9.1-home.5") > 0, "home.6 is newer than home.5");
    Check(Compare("v0.9.1-home.10", "0.9.1-home.9") > 0, "home.10 is newer than home.9");
    Check(Compare("v0.9.1-home.11.1", "0.9.1-home.11") > 0 && Compare("v0.9.1-home.11.1", "0.9.1-home.11-pc2") > 0 &&
              Compare("v0.9.1-home.12", "0.9.1-home.11.1") > 0, "home.11.1 is between home.11 (and its tries) and home.12");
    Check(Compare("v0.9.1-home.5", "0.9.1-home.5") == 0, "the same version, with and without its v");
    Check(Compare("0.9.2-home.1", "0.9.1-home.9") > 0, "a newer nx2-flow is newer");
    Check(Compare("0.9.1-home.4", "0.9.1-home.5") < 0, "home.4 is older");
    Check(Compare("0.9.1-home.1", "0.9.1") > 0, "home.1 after 0.9.1");
    Check(std::string{Version()} == "0.9.1-home.5", "the version built in");

    // GitHub's answer
    const std::string json = R"({"url":"https://api.github.com/x","tag_name" : "v0.9.1-home.6","name":"NXFlow Home","assets":[{"name":"nx2-flow.nro"}]})";
    Check(JsonText(json, "tag_name") == "v0.9.1-home.6", "the tag read");
    Check(JsonText(json, "nothing").empty(), "no such key");
    Check(JsonText(R"({"tag_name": 5, "x": {"tag_name": "v1"}})", "tag_name") == "v1", "a key that isn't text passed over");

    // SHA-256: FIPS 180-4's examples
    Write(work / "abc", "abc");
    Check(Sha256File((work / "abc").string()) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 of abc");
    Write(work / "empty", "");
    Check(Sha256File((work / "empty").string()) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "SHA-256 of nothing");
    Write(work / "two", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
    Check(Sha256File((work / "two").string()) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "SHA-256 of two blocks");
    Write(work / "million", std::string(1000000, 'a'));
    Check(Sha256File((work / "million").string()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "SHA-256 of a million a");
    Check(Sha256File((work / "none").string()).empty(), "no file, no sum");

    // SHA256SUMS.txt
    const std::string sums = "AAAA\n" + std::string(64, 'A') + "  nx2-flow.nro\r\n" + std::string(64, 'b') + " *nx2-game.nro\n";
    Check(SumOf(sums, "nx2-flow.nro") == std::string(64, 'a'), "a sum, in lower case");
    Check(SumOf(sums, "nx2-game.nro") == std::string(64, 'b'), "a sum of a binary line");
    Check(SumOf(sums, "nx2-home.nro").empty(), "a file not named");

    // A pretend release, and nx2-flow's folder on the card
    Site site{work / "site", {}};
    const fs::path release = site.root / "viejunerd/nxflow_home/releases/download/v0.9.1-home.6";
    fs::create_directories(release);
    const std::string menu_new = std::string(300000, 'M') + "new menu", game_new = std::string(200000, 'G') + "new loader";
    Write(release / "nx2-flow.nro", menu_new);
    Write(release / "nx2-game.nro", game_new);
    Write(work / "m", menu_new);
    Write(work / "g", game_new);
    const auto release_sums = [&](const std::string& menu_sum) {
        Write(release / "SHA256SUMS.txt", Sha256File((work / "g").string()) + "  nx2-game.nro\n" + menu_sum + "  nx2-flow.nro\n" +
                                              std::string(64, 'c') + "  nxflow-home-0.9.1-home.6.zip\n");
    };
    const fs::path card = work / "card";
    const auto fresh_card = [&] {
        fs::remove_all(card);
        fs::create_directories(card);
        Write(card / "nx2-flow.nro", "old menu");
        Write(card / "nx2-game.nro", "old loader");
    };
    const auto untouched = [&](const std::string& what) {
        Check(Read(card / "nx2-flow.nro") == "old menu" && Read(card / "nx2-game.nro") == "old loader", what + ": the old programs stay");
        int others = 0;
        for (const auto& e : fs::directory_iterator{card}) {
            const std::string n = e.path().filename().string();
            others += n != "nx2-flow.nro" && n != "nx2-game.nro";
        }
        Check(others == 0, what + ": nothing left beside them");
    };
    std::string error;
    std::uint64_t said = 0;
    const auto progress = [&](const std::string&, std::uint64_t got, std::uint64_t) { said += got; };

    // whole
    release_sums(Sha256File((work / "m").string()));
    fresh_card();
    Check(Install("v0.9.1-home.6", card.string(), site.Get(), progress, error), "installed: " + error);
    Check(Read(card / "nx2-flow.nro") == menu_new && Read(card / "nx2-game.nro") == "old loader", "the menu is the release's, the loader left to it");
    Check(!fs::exists(card / "nx2-flow.nro.old") && !fs::exists(card / "nx2-flow.nro.new") && !fs::exists(card / "update-sums.txt"),
          "nothing left beside them");
    Check(said == menu_new.size(), "its progress told");

    // damaged: the menu's sum isn't its file's
    release_sums(std::string(64, 'd'));
    fresh_card();
    error.clear();
    Check(!Install("v0.9.1-home.6", card.string(), site.Get(), progress, error), "a damaged file isn't installed");
    Check(error.find("nx2-flow.nro") != std::string::npos, "and it says which: " + error);
    untouched("damaged");

    // a release without the programs on their own (as 0.9.1-home.4's)
    Write(release / "SHA256SUMS.txt", std::string(64, 'c') + "  nxflow-home-0.9.1-home.6.zip\n");
    fresh_card();
    error.clear();
    Check(!Install("v0.9.1-home.6", card.string(), site.Get(), progress, error), "a release without the programs");
    untouched("no programs");

    // cut short
    release_sums(Sha256File((work / "m").string()));
    site.cut = "https://github.com/viejunerd/nxflow_home/releases/download/v0.9.1-home.6/nx2-flow.nro";
    fresh_card();
    error.clear();
    Check(!Install("v0.9.1-home.6", card.string(), site.Get(), progress, error), "a download cut short");
    fs::remove(card / "nx2-flow.nro.new.part"); // (the console's download takes its own .part away; the pretend one doesn't)
    untouched("cut short");
    site.cut.clear();

    // no such release
    fresh_card();
    error.clear();
    Check(!Install("v9.9.9", card.string(), site.Get(), progress, error) && error == "HTTP 404", "no such release");
    untouched("no release");

    // the question, in the background
    const fs::path api = site.root / "repos/viejunerd/nxflow_home/releases";
    fs::create_directories(api);
    Write(api / "latest", json);
    std::string tag;
    Check(Newest(site.Get(), (work / "latest.json").string(), tag, error) && tag == "v0.9.1-home.6", "the newest asked");
    Check(!fs::exists(work / "latest.json"), "its answer not left on the card");
    const auto wait = [&] {
        for (int k = 0; k < 500; ++k) {
            const Found f = Poll(tag, error);
            if (f != Found::Nothing) {
                return f;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return Found::Nothing;
    };
    Start(site.Get(), (work / "latest.json").string());
    Check(wait() == Found::Newer && tag == "v0.9.1-home.6", "a newer one found");
    Check(Poll(tag, error) == Found::Nothing, "said once");
    Write(api / "latest", R"({"tag_name":"v0.9.1-home.5"})");
    Start(site.Get(), (work / "latest.json").string());
    Check(wait() == Found::Latest, "this one is the newest");
    fs::remove(api / "latest");
    Start(site.Get(), (work / "latest.json").string());
    Check(wait() == Found::Failed && !error.empty(), "GitHub not answering");
    Write(api / "latest", R"({"message":"API rate limit exceeded"})");
    Start(site.Get(), (work / "latest.json").string());
    Check(wait() == Found::Failed, "an answer without a version");
    Stop();

    std::printf("%d checked, %d failed\n", checked, failed);
    return failed ? 1 : 0;
}
