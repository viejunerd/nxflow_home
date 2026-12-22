// A PC's game copied to the card (source/copyin.cpp), from a pretend PC on a pretend card. make copyintest
#include "copyin.h"
#include "library.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <thread>

namespace fs = std::filesystem;
static int checked, failed;
static void Check(bool ok, const std::string& what) {
    ++checked;
    if (!ok) {
        ++failed;
        std::printf("FAILED: %s\n", what.c_str());
    }
}

// ---- The PC: its files, and how its connection behaves
static std::map<std::string, std::string> pc;
static bool connected;
static int connects, reads;
static int break_every;      // (a read of so many breaks the connection)
static int refuse;           // (so many connections refused, one after another)
static bool lists_fail_once;
static bool changes;         // (its files are another size once the connection has broken)
static bool bad_disk;        // (it connects, but no read of it works)
static int cancel_at;        // (stopped at this read)

static CopyIn::Source Pc() {
    CopyIn::Source s;
    s.connect = [](std::string& why) {
        ++connects;
        if (refuse > 0) {
            --refuse;
            why = "it doesn't answer";
            return connected = false;
        }
        return connected = true;
    };
    s.open = [](const std::string& path, std::uint64_t& size) -> Nup::ReadFn {
        if (!connected || !pc.count(path)) return {};
        size = pc[path].size() + (changes && connects > 1 ? 1 : 0);
        return [path](std::uint64_t at, void* to, std::size_t n) {
            ++reads;
            if (cancel_at && reads == cancel_at) CopyIn::Cancel();
            if (bad_disk) return false;
            if (break_every && reads % break_every == 0) connected = false;
            if (!connected) return false;
            const std::string& all = pc[path];
            if (at + n > all.size()) return false;
            std::copy_n(all.data() + at, n, static_cast<char*>(to));
            return true;
        };
    };
    s.list = [](const std::string& path, std::vector<CopyIn::Entry>& out) {
        out.clear();
        if (lists_fail_once) {
            lists_fail_once = connected = false;
        }
        if (!connected) return false;
        std::map<std::string, CopyIn::Entry> found;
        for (const auto& [name, bytes] : pc) {
            if (name.rfind(path + "/", 0) != 0) continue;
            const std::string rest = name.substr(path.size() + 1);
            const std::size_t slash = rest.find('/');
            const std::string first = rest.substr(0, slash);
            found[first] = {first, slash != std::string::npos, slash == std::string::npos ? bytes.size() : 0};
        }
        for (const auto& [name, e] : found) out.push_back(e);
        out.push_back({"..", true, 0}); // (a name that would lead out of it)
        return true;
    };
    s.close = [] { connected = false; };
    return s;
}

static std::string Bytes(std::size_t size, unsigned seed) {
    std::string s(size, 0);
    for (char& c : s) {
        seed = seed * 1103515245u + 12345u;
        c = static_cast<char>(seed >> 16);
    }
    return s;
}
static std::string All(const fs::path& p) {
    std::ifstream f{p, std::ios::binary};
    return {std::istreambuf_iterator<char>(f), {}};
}
static fs::path games;
static int Count() {
    int n = 0;
    for (const auto& e : fs::recursive_directory_iterator{games}) n += e.is_regular_file();
    return n;
}
static void Fresh() {
    fs::remove_all(games);
    fs::create_directories(games);
    connected = false, connects = reads = break_every = refuse = cancel_at = 0, lists_fail_once = changes = bad_disk = false;
}
static CopyIn::Progress Run(CopyIn::Job job) {
    job.stage = (games / ".nx2-flow-copy").string();
    if (job.into.empty()) job.into = games.string();
    job.wait_ms = 1;
    std::string error;
    if (!CopyIn::Start(job, Pc(), error)) {
        Check(false, "started: " + error);
        return {};
    }
    CopyIn::Progress p;
    for (int k = 0; k < 6000 && !(p = CopyIn::Look()).finished; ++k) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    Check(p.finished, "it ends");
    CopyIn::Clear();
    Check(!fs::exists(job.stage), "nothing hidden left");
    Check(!connected, "the connection let go");
    return p;
}

int main(int argc, char** argv) {
    const fs::path root = fs::absolute(fs::path{argc > 1 ? argv[1] : "copyin_test"} / "card");
    Flow::SetCardRoot(root.string());
    games = root / "Games";
    constexpr std::uint64_t kPart = 1500000;
    const std::string name = "Game [0100000000030000].nsp";
    pc["/a/" + name] = Bytes(5000001, 1);
    pc["/a/up.nsp"] = Bytes(1500000, 2);
    pc["/a/dlc.nsz"] = Bytes(1500001, 3);
    pc["/f/exefs/main"] = Bytes(70000, 4);
    pc["/f/exefs/main.npdm"] = Bytes(700, 5);
    pc["/f/romfs.bin"] = Bytes(3200000, 6);
    pc["/f/info.txt"] = Bytes(90, 7);
    pc["/f/.DS_Store"] = Bytes(90, 8);
    pc["/f/aoc/empty"] = "";
    const std::string& game = pc["/a/" + name];

    CopyIn::Job one;
    one.files = {{"/a/" + name, name, game.size()}};
    one.part = kPart;

    Fresh();
    CopyIn::Progress p = Run(one);
    Check(p.error.empty() && All(games / name) == game && Count() == 1, "one file, whole: " + p.error);
    Check(p.copied == game.size() && p.done == p.total && p.total == 2 * p.bytes, "the counts");
    p = Run(one);
    Check(!p.error.empty() && All(games / name) == game && Count() == 1, "one that is there isn't written over");

    const auto joined = [&](const std::string& start, const char* form, int from, int count) {
        std::string all;
        for (int k = 0; k < count; ++k) {
            char end[16];
            std::snprintf(end, sizeof end, form, from + k);
            const std::string part = All(games / (start + end));
            Check(!part.empty() && part.size() <= kPart, start + end + ": a part's size");
            all += part;
        }
        return all;
    };
    Fresh();
    one.cut = true;
    break_every = 4;
    p = Run(one);
    Check(p.error.empty() && joined(name, ".%03d", 1, 4) == game && Count() == 4 && connects > 1, "in parts, the connection breaking: " + p.error);
    const std::vector<Nup::Part> parts = Nup::PartsOf((games / (name + ".001")).string());
    Check(parts.size() == 4, "the menu takes its parts as one file");

    Fresh();
    CopyIn::Job many = one;
    many.files.push_back({"/a/up.nsp", "up.nsp", 1500000});
    many.files.push_back({"/a/dlc.nsz", "dlc.nsz", 1500001});
    many.into = (games / "Game").string();
    many.as_folder = true;
    p = Run(many);
    Check(p.error.empty() && joined("Game/" + name, ".%03d", 1, 4) == game && All(games / "Game/up.nsp") == pc["/a/up.nsp"] &&
              joined("Game/dlc.nsz", ".%03d", 1, 2) == pc["/a/dlc.nsz"] && Count() == 7, "with its update and DLC: " + p.error);

    for (const bool cut : {false, true}) {
        Fresh();
        CopyIn::Job tree;
        tree.tree = "/f", tree.into = (games / "Folder").string(), tree.as_folder = true, tree.cut = cut, tree.part = kPart;
        lists_fail_once = cut;
        p = Run(tree);
        const std::string romfs = cut ? joined("Folder/romfs.bin", "/%02d", 0, 3) : All(games / "Folder/romfs.bin");
        Check(p.error.empty() && romfs == pc["/f/romfs.bin"] && All(games / "Folder/exefs/main") == pc["/f/exefs/main"] &&
                  All(games / "Folder/info.txt") == pc["/f/info.txt"] && fs::exists(games / "Folder/aoc/empty") && Count() == (cut ? 7 : 5),
              "a game folder: " + p.error);
        Check(Flow::RomfsBytes("/Games/Folder/romfs.bin") == 3200000, "its romfs.bin, read as one");
    }

    Fresh();
    cancel_at = 3;
    p = Run(one);
    Check(p.error == "canceled" && Count() == 0, "stopped: nothing left: " + p.error);
    Fresh();
    refuse = 1000;
    p = Run(one);
    Check(p.error == "it doesn't answer" && Count() == 0, "no PC: " + p.error);
    Fresh();
    bad_disk = true;
    p = Run(one);
    Check(!p.error.empty() && Count() == 0 && reads < 100, "a file that can't be read ends: " + p.error);
    Fresh();
    break_every = 3, changes = true;
    p = Run(one);
    Check(!p.error.empty() && Count() == 0, "a file that changed: " + p.error);
    Fresh();
    CopyIn::Job gone = one;
    gone.files[0].from = "/a/gone.nsp";
    p = Run(gone);
    Check(!p.error.empty() && Count() == 0, "a file that isn't there: " + p.error);
    Fresh();
    CopyIn::Job huge = one;
    huge.files[0].size = 1ull << 60;
    p = Run(huge);
    Check(p.error.find("MB must be free") != std::string::npos && reads == 0, "no room: " + p.error);

    fs::create_directories(games / ".nx2-flow-copy/in");
    std::ofstream{games / ".nx2-flow-copy/in/x"} << "x";
    CopyIn::Clean((games / ".nx2-flow-copy").string());
    Check(!fs::exists(games / ".nx2-flow-copy"), "what a copy cut short left, deleted");

    const std::string id = "0100000000030800";
    Check(CopyIn::CardName(name, id) == name, "a name kept");
    Check(CopyIn::CardName("Pok\xC3\xA9mon: X?.nsz", id) == "Pokemon - X.nsz", "letters the card refuses: " + CopyIn::CardName("Pok\xC3\xA9mon: X?.nsz", id));
    const std::string long_name = CopyIn::CardName(std::string(120, 'a') + " [" + id + "][v65536].nsp", id);
    Check(long_name == std::string(50, 'a') + " [" + id + "].nsp", "a long name keeps its id: " + long_name);
    Check(CopyIn::CardName("\xE3\x82\xBC.nsp", id) == "[" + id + "].nsp" && CopyIn::CardName("\xE3\x82\xBC.nsp", "") == "game.nsp", "a name with no letter left");

    std::printf("copyintest: %d checks, %d failed\n", checked, failed);
    return failed != 0;
}
