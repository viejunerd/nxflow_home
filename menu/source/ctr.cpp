// SPDX-License-Identifier: GPL-2.0-or-later

#include "ctr.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sys/types.h>

#include "banner3d.h"

#ifdef __SWITCH__
#include <switch.h>
#endif

#include "lang.h" // (last: its _() is a macro)

namespace Ctr {
namespace {
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using Bytes = std::vector<u8>;

constexpr u64 kUnit = 0x200;            // (a "media unit": what a 3DS file's offsets and sizes count in)
constexpr std::size_t kMostBanner = 4u << 20;

u32 Le32(const u8* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<u32>(p[3]) << 24;
}
u64 Le64(const u8* p) {
    return Le32(p) | static_cast<u64>(Le32(p + 4)) << 32;
}
u32 Be32(const u8* p) {
    return static_cast<u32>(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
u16 Be16(const u8* p) {
    return static_cast<u16>(p[0] << 8 | p[1]);
}

std::string Lower(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    return s;
}

class File {
public:
    explicit File(const std::string& card_path) : f_{std::fopen(Flow::OnCard(card_path).c_str(), "rb")} {}
    // (a file that isn't the card's: read through what reads it)
    explicit File(std::function<bool(u64, void*, std::size_t)> read) : f_{nullptr}, read_{std::move(read)} {}
    ~File() {
        if (f_) {
            std::fclose(f_);
        }
    }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    bool Open() const {
        return f_ != nullptr || read_ != nullptr;
    }
    bool Read(u64 at, void* to, std::size_t n) {
        if (read_) {
            return read_(at, to, n);
        }
        return f_ && fseeko(f_, static_cast<off_t>(at), SEEK_SET) == 0 && std::fread(to, 1, n, f_) == n;
    }

private:
    std::FILE* f_;
    std::function<bool(u64, void*, std::size_t)> read_;
};

// What is read of the game's file: its icon's file (SMDH), its banner (CBMD), and its header's facts.
struct Read {
    Bytes smdh, banner;
    std::string code;
    u64 title_id{};
};

// An NCCH (the program, at `at` in the file): its ExeFS's "icon" and "banner", when it isn't encrypted.
bool ReadNcch(File& f, u64 at, Read& out, bool want_banner, std::string& why) {
    u8 h[0x200];
    if (!f.Read(at, h, sizeof h) || std::memcmp(h + 0x100, "NCCH", 4) != 0) {
        why = _("not a 3DS program");
        return false;
    }
    out.title_id = Le64(h + 0x118);
    const char* code = reinterpret_cast<const char*>(h + 0x150);
    const std::string product(code, strnlen(code, 16)); // ("CTR-P-XXXX")
    if (const std::size_t dash = product.rfind('-'); dash != std::string::npos && product.size() - dash - 1 == 4) {
        out.code = product.substr(dash + 1);
    }
    if (!(h[0x188 + 7] & 0x4)) {
        why = _("encrypted (only a decrypted dump's icon and banner can be read)");
        return false;
    }
    const u64 exefs = at + static_cast<u64>(Le32(h + 0x1A0)) * kUnit;
    const u64 exefs_size = static_cast<u64>(Le32(h + 0x1A4)) * kUnit;
    if (exefs_size < 0x200) {
        why = _("it has no ExeFS");
        return false;
    }
    u8 e[0x200];
    if (!f.Read(exefs, e, sizeof e)) {
        why = _("its ExeFS can't be read");
        return false;
    }
    for (int k = 0; k < 10; ++k) {
        const u8* entry = e + 16 * k;
        const std::string name(reinterpret_cast<const char*>(entry), strnlen(reinterpret_cast<const char*>(entry), 8));
        const u32 off = Le32(entry + 8), size = Le32(entry + 12);
        if (size == 0 || static_cast<u64>(off) + size > exefs_size) {
            continue;
        }
        Bytes* to = name == "icon" ? &out.smdh : name == "banner" && want_banner ? &out.banner : nullptr;
        if (!to || size > kMostBanner) {
            continue;
        }
        to->resize(size);
        if (!f.Read(exefs + 0x200 + off, to->data(), size)) {
            to->clear();
        }
    }
    if (out.smdh.size() < 0x36C0 || std::memcmp(out.smdh.data(), "SMDH", 4) != 0) {
        out.smdh.clear();
        why = _("it has no icon");
        return false;
    }
    return true;
}

bool ReadGameIn(File& f, Read& out, bool want_banner, std::string& why) {
    u8 h[0x200];
    if (!f.Open() || !f.Read(0, h, sizeof h)) {
        why = _("can't be read");
        return false;
    }
    if (std::memcmp(h + 0x100, "NCSD", 4) == 0) {
        // (a cartridge's dump: its first partition is the game's program)
        return ReadNcch(f, static_cast<u64>(Le32(h + 0x120)) * kUnit, out, want_banner, why);
    }
    if (std::memcmp(h + 0x100, "NCCH", 4) == 0) {
        return ReadNcch(f, 0, out, want_banner, why);
    }
    if (std::memcmp(h, "3DSX", 4) == 0) {
        // (a homebrew: its icon in its header's extension; no banner)
        if ((Le32(h + 4) & 0xFFFF) < 44) { // (its header's size: one with an extension holds where its icon is)
            why = _("a homebrew with no icon");
            return false;
        }
        const u32 at = Le32(h + 0x20), size = Le32(h + 0x24);
        if (size < 0x36C0 || size > (1u << 20)) {
            why = _("a homebrew with no icon");
            return false;
        }
        out.smdh.resize(size);
        if (!f.Read(at, out.smdh.data(), size) || std::memcmp(out.smdh.data(), "SMDH", 4) != 0) {
            out.smdh.clear();
            why = _("a homebrew with no icon");
            return false;
        }
        return true;
    }
    if (Le32(h) == 0x2020) {
        // (an installable: its sections one after the other, each on 64 bytes; its first content is the program)
        const auto align = [](u64 x) { return (x + 63) & ~u64{63}; };
        const u64 cert = align(0x2020), ticket = align(cert + Le32(h + 8)), tmd = align(ticket + Le32(h + 0xC));
        const u64 content = align(tmd + Le32(h + 0x10));
        u8 sig[4];
        if (!f.Read(tmd, sig, 4)) {
            why = _("can't be read");
            return false;
        }
        const u32 type = Be32(sig);
        const u64 sig_size = type == 0x10003 ? 0x200 + 0x3C : type == 0x10004 ? 0x100 + 0x3C : type == 0x10005 ? 0x3C + 0x40 : 0;
        if (sig_size == 0) {
            why = _("an installable of a kind not read");
            return false;
        }
        const u64 head = tmd + 4 + sig_size;
        // (its title id, plain in the TMD even when the content is encrypted: an update's or a DLC's is known so)
        u8 id[8];
        if (f.Read(head + 0x4C, id, sizeof id)) {
            out.title_id = (static_cast<u64>(Be32(id)) << 32) | Be32(id + 4);
        }
        u8 rec[0x30];
        if (!f.Read(head + 0xC4 + 0x900, rec, sizeof rec)) {
            why = _("can't be read");
            return false;
        }
        if (Be16(rec + 6) & 0x1) {
            why = _("encrypted (only a CIA whose content isn't can be read)");
            return false;
        }
        return ReadNcch(f, content, out, want_banner, why);
    }
    why = _("not a 3DS game");
    return false;
}

bool ReadGame(const std::string& card_path, Read& out, bool want_banner, std::string& why) {
    File f{card_path};
    return ReadGameIn(f, out, want_banner, why);
}

std::string Utf16Field(const u8* p, std::size_t chars) {
    std::string out;
    for (std::size_t k = 0; k < chars; ++k) {
        const u32 c = p[2 * k] | p[2 * k + 1] << 8;
        if (c == 0) {
            break;
        }
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | c >> 6));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | c >> 12));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

std::vector<u32> SmdhIcon(const Bytes& smdh) {
    std::vector<u32> px;
    if (smdh.size() < 0x24C0 + 48 * 48 * 2 || std::memcmp(smdh.data(), "SMDH", 4) != 0) {
        return px;
    }
    px.resize(48 * 48);
    const u8* p = smdh.data() + 0x24C0; // (RGB565 in 8 by 8 tiles, each in Z order)
    for (int tile = 0; tile < 36; ++tile) {
        for (int i = 0; i < 64; ++i, p += 2) {
            int x = 0, y = 0;
            for (int b = 0; b < 3; ++b) {
                x |= (i >> (2 * b) & 1) << b, y |= (i >> (2 * b + 1) & 1) << b;
            }
            const u32 v = p[0] | p[1] << 8;
            const u32 r = (v >> 11) * 255 / 31, g = (v >> 5 & 63) * 255 / 63, b = (v & 31) * 255 / 31;
            px[static_cast<std::size_t>(tile / 6 * 8 + y) * 48 + tile % 6 * 8 + x] = 0xFF000000u | b << 16 | g << 8 | r;
        }
    }
    return px;
}

// What is kept in the game's folder once read: "CTRB", the sizes of its SMDH and its banner, and the two; or "NONE" and why.
Read Kept(const std::string& card_path, const std::string& cache, std::string& why) {
    const std::string file = cache.empty() ? std::string{} : Flow::OnCard(cache + "/ctr.cache");
    Read r;
    if (!file.empty()) {
        if (std::FILE* f = std::fopen(file.c_str(), "rb")) {
            u8 head[12] = {};
            const bool ok = std::fread(head, 1, sizeof head, f) >= 4;
            if (ok && std::memcmp(head, "CTRB", 4) == 0) {
                const u32 a = Le32(head + 4), b = Le32(head + 8);
                if (a <= (1u << 20) && b <= kMostBanner) {
                    r.smdh.resize(a), r.banner.resize(b);
                    if (std::fread(r.smdh.data(), 1, a, f) == a && std::fread(r.banner.data(), 1, b, f) == b) {
                        std::fclose(f);
                        return r;
                    }
                }
                r = {};
            } else if (ok && std::memcmp(head, "NONE", 4) == 0) {
                std::fseek(f, 4, SEEK_SET);
                char text[256] = {};
                why.assign(text, std::fread(text, 1, sizeof text - 1, f));
                std::fclose(f);
                return r;
            }
            std::fclose(f);
        }
    }
    const bool read = ReadGame(card_path, r, true, why);
    if (!file.empty()) {
        Flow::MakeFolders(cache);
        if (std::FILE* f = std::fopen(file.c_str(), "wb")) {
            if (read) {
                const u32 a = static_cast<u32>(r.smdh.size()), b = static_cast<u32>(r.banner.size());
                const u8 head[12] = {'C', 'T', 'R', 'B', static_cast<u8>(a), static_cast<u8>(a >> 8), static_cast<u8>(a >> 16),
                                     static_cast<u8>(a >> 24), static_cast<u8>(b), static_cast<u8>(b >> 8), static_cast<u8>(b >> 16),
                                     static_cast<u8>(b >> 24)};
                std::fwrite(head, 1, sizeof head, f);
                std::fwrite(r.smdh.data(), 1, r.smdh.size(), f);
                std::fwrite(r.banner.data(), 1, r.banner.size(), f);
            } else {
                std::fwrite("NONE", 1, 4, f);
                std::fwrite(why.data(), 1, std::min<std::size_t>(why.size(), 250), f);
            }
            std::fclose(f);
        }
    }
    if (!read) {
        r = {};
    }
    return r;
}

class StillIcon : public Flow::AnimatedIcon {
public:
    explicit StillIcon(std::vector<u32> px) : px_{std::move(px)} {}
    int Frames() const override {
        return 0;
    }
    void Draw(int, std::vector<u32>& px, int& side) override {
        px = px_;
        side = 48;
    }

private:
    std::vector<u32> px_;
};

/// This thread on core `core` (0 to 2), `under` levels of priority under the thread that made it (the screen's); where it can't
/// be moved there, one level under it wherever it is, so it never holds the screen's thread up. (A thread made by std::thread
/// starts on the screen's core at the screen's priority, and the console's cores don't share their time out among threads of
/// one priority: a frame of the banner there kept the screen waiting tens of milliseconds, each time.)
void Place(int core, int under) {
#ifdef __SWITCH__
    s32 priority = 0;
    if (R_FAILED(svcGetThreadPriority(&priority, CUR_THREAD_HANDLE))) {
        return;
    }
    const bool moved = R_SUCCEEDED(svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, 1u << core));
    svcSetThreadPriority(CUR_THREAD_HANDLE, static_cast<u32>(priority + (moved ? under : std::max(under, 1))));
#else
    (void)core, (void)under;
#endif
}

// The banner, drawn by banner3d as the 3DS's HOME Menu shows it: its animation looped; one with none sways a little. Drawn on
// threads of its own: DrawFrame asks for a frame and gives the last one drawn, so the screen keeps its pace whatever the banner
// takes. A frame takes one core tens of milliseconds, so its rows are shared out among three threads (on the console one on each
// core the screen's thread isn't on, and one on the screen's own core under it, which draws while the screen waits): each takes
// the next share of the rows until none is left, so a busy core does fewer. The threads rest while no frame is asked for.
class Moving3d : public Banner::Moving {
public:
    Moving3d(std::shared_ptr<banner3d::Model> model, int width) : model_{std::move(model)}, w_{width}, h_{width * 3 / 5} {
        static constexpr int kCore[kHelpers] = {2, 0}, kUnder[kHelpers] = {0, 1};
        for (int i = 0; i < kHelpers; ++i) {
            helpers_[i] = std::thread{[this, i] {
                Place(kCore[i], kUnder[i]);
                Help();
            }};
        }
        thread_ = std::thread{[this] {
            Place(1, 0);
            Run();
        }};
    }
    ~Moving3d() override {
        stop_ = true;
        thread_.join();
        {
            std::lock_guard<std::mutex> hold(step_mutex_);
            helpers_stop_ = true;
        }
        go_.notify_all();
        for (std::thread& helper : helpers_) {
            helper.join();
        }
    }
    int Frames() const override {
        return model_->Animated() ? std::max(1, static_cast<int>(model_->frames)) : 60 * 7;
    }
    float Aspect() const override {
        return static_cast<float>(w_) / static_cast<float>(h_);
    }
    bool Soft() const override {
        return true;
    }
    void DrawFrame(int frame, std::vector<u32>& px, int& w, int& h) override {
        wanted_ = frame;
        asked_ = std::chrono::steady_clock::now().time_since_epoch().count();
        std::lock_guard<std::mutex> hold(mutex_);
        if (ready_.empty()) {
            px.clear(), w = h = 0; // (none drawn yet)
            return;
        }
        px = ready_;
        w = w_, h = h_;
    }
    void Pieces(int, std::vector<Banner::Piece>& out) override {
        out.clear();
    }
    int Textures() const override {
        return 0;
    }
    void Texture(int, std::vector<u32>& px, int& w, int& h) const override {
        px.clear(), w = h = 0;
    }
    /// (not while DrawFrame is used: the computer's test alone)
    void DrawNow(int frame, std::vector<u32>& px, int& w, int& h) override {
        Draw(frame, px);
        w = w_, h = h_;
    }

private:
    static constexpr int kHelpers = 2, kShares = 12;
    static constexpr u32 kBackground = 0xFFE6E4E4u;

    void Run() {
        std::vector<u32> px;
        int done = -1;
        while (!stop_) {
            const int frame = wanted_;
            const long long idle = std::chrono::steady_clock::now().time_since_epoch().count() - asked_;
            if (frame == done || frame < 0 || idle > std::chrono::steady_clock::duration{std::chrono::milliseconds{500}}.count()) {
                std::this_thread::sleep_for(std::chrono::milliseconds{4});
                continue;
            }
            Draw(frame, px);
            done = frame;
            std::lock_guard<std::mutex> hold(mutex_);
            ready_.swap(px);
        }
    }
    void Draw(int frame, std::vector<u32>& px) {
        px.assign(static_cast<std::size_t>(w_) * h_, 0u);
        seconds_ = frame / 60.0f;
        sway_ = model_->Animated() ? 0.0f : 0.38f * std::sin(seconds_ * 0.9f);
        out_ = px.data();
        // (every vertex once, for every thread's rows; then the rows, shared out)
        banner3d::Render(*model_, seconds_, sway_, 0.0f, out_, w_, h_, kBackground, 1, 0, &verts_);
        {
            std::lock_guard<std::mutex> hold(step_mutex_);
            next_share_ = 0;
            helped_ = 0;
            ++step_;
        }
        go_.notify_all();
        Shares();
        std::unique_lock<std::mutex> hold(step_mutex_);
        finished_.wait(hold, [this] { return helped_ == kHelpers; });
    }
    void Help() {
        int seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> hold(step_mutex_);
                go_.wait(hold, [&] { return step_ != seen || helpers_stop_; });
                if (helpers_stop_) {
                    return;
                }
                seen = step_;
            }
            Shares();
            {
                std::lock_guard<std::mutex> hold(step_mutex_);
                ++helped_;
            }
            finished_.notify_all();
        }
    }
    /// The next share of the frame's rows, and the next, until none is left.
    void Shares() {
        for (int share; (share = next_share_.fetch_add(1)) < kShares;) {
            banner3d::Render(*model_, seconds_, sway_, 0.0f, out_, w_, h_, kBackground, kShares, share, nullptr, &verts_);
            // (banner3d gives a pixel's colour times how much of it is covered, the cover in the top byte: as a picture, its
            // colour; the share's rows are banner3d's own band of them)
            u32* const from = out_ + static_cast<std::size_t>(h_ * share / kShares) * w_;
            u32* const to = out_ + static_cast<std::size_t>(h_ * (share + 1) / kShares) * w_;
            for (u32* p = from; p < to; ++p) {
                const u32 a = *p >> 24;
                if (a == 0 || a == 255) {
                    continue;
                }
                const u32 r = std::min<u32>(255, (*p & 0xFF) * 255 / a), g = std::min<u32>(255, (*p >> 8 & 0xFF) * 255 / a),
                          b = std::min<u32>(255, (*p >> 16 & 0xFF) * 255 / a);
                *p = a << 24 | b << 16 | g << 8 | r;
            }
        }
    }

    std::shared_ptr<banner3d::Model> model_;
    int w_, h_;
    std::mutex mutex_;
    std::vector<u32> ready_;
    std::atomic<int> wanted_{-1};
    std::atomic<long long> asked_{0};
    std::atomic<bool> stop_{false};
    // (the frame being drawn, for every thread drawing a share of it: set before the helpers are told, read after)
    float seconds_{}, sway_{};
    u32* out_{};
    banner3d::Frame verts_;
    std::mutex step_mutex_;
    std::condition_variable go_, finished_;
    int step_{0}, helped_{0};
    bool helpers_stop_{false};
    std::atomic<int> next_share_{0};
    std::thread helpers_[kHelpers];
    std::thread thread_;
};
} // namespace

bool IsCtrFile(const std::string& card_path) {
    const std::size_t dot = card_path.rfind('.');
    if (dot == std::string::npos) {
        return false;
    }
    const std::string ext = Lower(card_path.substr(dot + 1));
    return ext == "3ds" || ext == "cci" || ext == "cxi" || ext == "cia" || ext == "3dsx" || ext == "app";
}

namespace {
bool FactsOf(File& f, Facts& out) {
    Read r;
    std::string why;
    const bool read = ReadGameIn(f, r, false, why);
    out.code = r.code;
    out.title_id = r.title_id;
    if (!read) {
        return !out.code.empty();
    }
    // (its English names: the long one, else the short one; its publisher)
    const u8* names = r.smdh.data() + 8 + 0x200 * 1;
    std::string title = Utf16Field(names + 0x80, 0x80);
    if (title.empty()) {
        title = Utf16Field(names, 0x40);
    }
    for (char& c : title) {
        if (c == '\n') {
            c = ' ';
        }
    }
    out.title = title;
    out.publisher = Utf16Field(names + 0x180, 0x40);
    return true;
}
} // namespace

bool ReadFacts(const std::string& card_path, Facts& out) {
    File f{card_path};
    return FactsOf(f, out);
}

bool ReadFactsBy(const std::function<bool(std::uint64_t, void*, std::size_t)>& read, Facts& out) {
    if (!read) {
        return false;
    }
    File f{read};
    return FactsOf(f, out);
}

std::shared_ptr<Flow::AnimatedIcon> Icon(const std::string& card_path, const std::string& cache, std::string& why) {
    Read r = Kept(card_path, cache, why);
    std::vector<u32> px = SmdhIcon(r.smdh);
    if (px.empty()) {
        if (why.empty()) {
            why = _("it has no icon");
        }
        return nullptr;
    }
    return std::make_shared<StillIcon>(std::move(px));
}

std::shared_ptr<Banner::Moving> BannerOf(const std::string& card_path, const std::string& cache, int width, std::string& why) {
    Read r = Kept(card_path, cache, why);
    if (r.banner.empty()) {
        if (why.empty()) {
            why = _("it has no banner");
        }
        return nullptr;
    }
    std::shared_ptr<banner3d::Model> model = banner3d::Parse(r.banner);
    if (!model || model->meshes.empty()) {
        why = _("its banner isn't one read");
        return nullptr;
    }
    return std::make_shared<Moving3d>(std::move(model), std::clamp(width, 64, 400));
}

bool Jingle(const std::string& card_path, const std::string& cache, std::vector<std::int16_t>& stereo, int& rate,
            long long& loop_from, std::string& why) {
    Read r = Kept(card_path, cache, why);
    if (r.banner.empty()) {
        if (why.empty()) {
            why = _("it has no banner");
        }
        return false;
    }
    std::shared_ptr<banner3d::Model> model = banner3d::Parse(r.banner);
    if (!model || model->sound.empty() || model->sound_rate <= 0) {
        why = _("its banner has no sound");
        return false;
    }
    stereo = std::move(model->sound);
    rate = model->sound_rate;
    loop_from = -1;
    return true;
}

} // namespace Ctr
