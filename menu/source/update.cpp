#include "update.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#include "lang.h" // (last: its _() is a macro)

namespace Flow::Updater {

const char* Version() {
#ifdef NX2FLOW_VERSION
    return NX2FLOW_VERSION;
#else
    return "dev";
#endif
}

int Compare(std::string_view a, std::string_view b) {
    const auto strip = [](std::string_view v) {
        if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) {
            v.remove_prefix(1);
        }
        return v;
    };
    a = strip(a);
    b = strip(b);
    std::size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
        if (i >= a.size()) {
            return -1; // (b goes on: 0.9.1-home.1 after 0.9.1)
        }
        if (j >= b.size()) {
            return 1;
        }
        const bool da = std::isdigit(static_cast<unsigned char>(a[i])), db = std::isdigit(static_cast<unsigned char>(b[j]));
        if (da && db) {
            std::uint64_t x = 0, y = 0;
            for (; i < a.size() && std::isdigit(static_cast<unsigned char>(a[i])); ++i) {
                x = x * 10 + static_cast<std::uint64_t>(a[i] - '0');
            }
            for (; j < b.size() && std::isdigit(static_cast<unsigned char>(b[j])); ++j) {
                y = y * 10 + static_cast<std::uint64_t>(b[j] - '0');
            }
            if (x != y) {
                return x < y ? -1 : 1;
            }
            continue;
        }
        if (a[i] != b[j]) {
            return static_cast<unsigned char>(a[i]) < static_cast<unsigned char>(b[j]) ? -1 : 1;
        }
        ++i;
        ++j;
    }
    return 0;
}

std::string JsonText(const std::string& json, const std::string& key) {
    const std::string said = "\"" + key + "\"";
    for (std::size_t at = json.find(said); at != std::string::npos; at = json.find(said, at + 1)) {
        std::size_t k = at + said.size();
        while (k < json.size() && std::isspace(static_cast<unsigned char>(json[k]))) {
            ++k;
        }
        if (k >= json.size() || json[k] != ':') {
            continue;
        }
        ++k;
        while (k < json.size() && std::isspace(static_cast<unsigned char>(json[k]))) {
            ++k;
        }
        if (k >= json.size() || json[k] != '"') {
            continue;
        }
        std::string out;
        for (++k; k < json.size() && json[k] != '"'; ++k) {
            if (json[k] == '\\' && k + 1 < json.size()) {
                ++k; // (a tag has no escapes worth reading: the character as it is)
            }
            out += json[k];
        }
        return k < json.size() ? out : std::string{};
    }
    return {};
}

std::string SumOf(const std::string& sums, const std::string& file) {
    std::size_t at = 0;
    while (at < sums.size()) {
        std::size_t end = sums.find('\n', at);
        if (end == std::string::npos) {
            end = sums.size();
        }
        std::string line = sums.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.pop_back();
        }
        if (line.size() < 66) {
            continue;
        }
        std::string name = line.substr(64);
        const std::size_t start = name.find_first_not_of(" *");
        name = start == std::string::npos ? std::string{} : name.substr(start);
        if (name != file) {
            continue;
        }
        std::string hex = line.substr(0, 64);
        for (char& c : hex) {
            if (!std::isxdigit(static_cast<unsigned char>(c))) {
                return {};
            }
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return hex;
    }
    return {};
}

namespace {

// SHA-256 (FIPS 180-4), on its own: the same on the console and on a computer, where it is tested.
struct Sha256 {
    std::uint32_t h[8]{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    unsigned char block[64]{};
    std::size_t used{};
    std::uint64_t length{};

    static std::uint32_t Rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void Compress() {
        static const std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
            0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
            0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
            0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
            0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        std::uint32_t w[64];
        for (int t = 0; t < 16; ++t) {
            w[t] = static_cast<std::uint32_t>(block[4 * t]) << 24 | static_cast<std::uint32_t>(block[4 * t + 1]) << 16 |
                   static_cast<std::uint32_t>(block[4 * t + 2]) << 8 | block[4 * t + 3];
        }
        for (int t = 16; t < 64; ++t) {
            const std::uint32_t s0 = Rotr(w[t - 15], 7) ^ Rotr(w[t - 15], 18) ^ (w[t - 15] >> 3);
            const std::uint32_t s1 = Rotr(w[t - 2], 17) ^ Rotr(w[t - 2], 19) ^ (w[t - 2] >> 10);
            w[t] = w[t - 16] + s0 + w[t - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int t = 0; t < 64; ++t) {
            const std::uint32_t t1 = hh + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[t] + w[t];
            const std::uint32_t t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += hh;
    }

    void Add(const unsigned char* data, std::size_t n) {
        length += n;
        while (n) {
            const std::size_t take = std::min(n, sizeof block - used);
            std::memcpy(block + used, data, take);
            used += take, data += take, n -= take;
            if (used == sizeof block) {
                Compress();
                used = 0;
            }
        }
    }

    std::string Hex() {
        const std::uint64_t bits = length * 8;
        const unsigned char one = 0x80, zero = 0;
        Add(&one, 1);
        while (used != 56) {
            Add(&zero, 1);
        }
        unsigned char tail[8];
        for (int k = 0; k < 8; ++k) {
            tail[k] = static_cast<unsigned char>(bits >> (56 - 8 * k));
        }
        Add(tail, 8);
        static const char digits[] = "0123456789abcdef";
        std::string out;
        for (const std::uint32_t v : h) {
            for (int k = 28; k >= 0; k -= 4) {
                out += digits[(v >> k) & 15];
            }
        }
        return out;
    }
};

std::string ReadAll(const std::string& path, std::size_t most) {
    std::string out;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        char block[4096];
        for (std::size_t n; out.size() < most && (n = std::fread(block, 1, sizeof block, f)) > 0;) {
            out.append(block, n);
        }
        std::fclose(f);
    }
    return out;
}

bool Exists(const std::string& path) {
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        std::fclose(f);
        return true;
    }
    return false;
}

} // namespace

std::string Sha256File(const std::string& path) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        return {};
    }
    Sha256 sha;
    std::vector<unsigned char> block(1 << 16);
    for (std::size_t n; (n = std::fread(block.data(), 1, block.size(), f)) > 0;) {
        sha.Add(block.data(), n);
    }
    const bool failed = std::ferror(f) != 0;
    std::fclose(f);
    return failed ? std::string{} : sha.Hex();
}

bool Newest(const Fetch& fetch, const std::string& work_file, std::string& tag, std::string& error) {
    const std::string url = std::string{"https://api.github.com/repos/"} + kRepo + "/releases/latest";
    std::remove(work_file.c_str());
    if (!fetch(url, work_file, "Accept: application/vnd.github+json\r\n", {}, error)) {
        std::remove(work_file.c_str());
        return false;
    }
    tag = JsonText(ReadAll(work_file, 1 << 20), "tag_name");
    std::remove(work_file.c_str());
    if (tag.empty()) {
        error = _("GitHub's answer has no version");
        return false;
    }
    return true;
}

bool Install(const std::string& tag, const std::string& folder, const Fetch& fetch,
             const std::function<void(const std::string&, std::uint64_t, std::uint64_t)>& progress, std::string& error) {
    // (the game loader first: a new menu may count on it, an older menu goes on with a newer one)
    static const char* const kFiles[] = {"nx2-game.nro", "nx2-flow.nro"};
    const std::string from = std::string{"https://github.com/"} + kRepo + "/releases/download/" + tag + "/";
    const std::string sums_file = folder + "/update-sums.txt";
    std::remove(sums_file.c_str());
    if (!fetch(from + "SHA256SUMS.txt", sums_file, "Accept: application/octet-stream\r\n", {}, error)) {
        std::remove(sums_file.c_str());
        return false;
    }
    const std::string sums = ReadAll(sums_file, 1 << 16);
    std::remove(sums_file.c_str());
    const auto clear = [&] {
        for (const char* name : kFiles) {
            std::remove((folder + "/" + name + ".new").c_str());
        }
    };
    for (const char* name : kFiles) {
        const std::string want = SumOf(sums, name), fresh = folder + "/" + name + ".new";
        if (want.empty()) {
            error = Lang::Fill(_("the release {tag} has no {file} of its own to update with"), {{"tag", tag}, {"file", name}});
            clear();
            return false;
        }
        std::remove(fresh.c_str());
        const auto said = [&](std::uint64_t got, std::uint64_t whole) {
            if (progress) {
                progress(name, got, whole);
            }
        };
        if (!fetch(from + name, fresh, "Accept: application/octet-stream\r\n", said, error)) {
            clear();
            return false;
        }
        if (Sha256File(fresh) != want) {
            error = Lang::Fill(_("{file} came damaged (its SHA-256 isn't the release's)"), {{"file", name}});
            clear();
            return false;
        }
    }
    // Each in its place: the one there now kept as .old until the new one is, and put back if that fails.
    for (const char* name : kFiles) {
        const std::string now = folder + "/" + name, fresh = now + ".new", old = now + ".old";
        std::remove(old.c_str());
        const bool had = Exists(now);
        if (had && std::rename(now.c_str(), old.c_str()) != 0) {
            error = Lang::Fill(_("{file} can't be replaced"), {{"file", name}});
            clear();
            return false;
        }
        if (std::rename(fresh.c_str(), now.c_str()) != 0) {
            if (had) {
                std::rename(old.c_str(), now.c_str());
            }
            error = Lang::Fill(_("{file} can't be replaced"), {{"file", name}});
            clear();
            return false;
        }
        std::remove(old.c_str());
    }
    return true;
}

namespace {
std::mutex g_lock;
std::thread g_thread;
std::atomic<bool> g_running{false};
Found g_found = Found::Nothing;
std::string g_tag, g_error;
} // namespace

void Start(const Fetch& fetch, const std::string& work_file) {
    if (g_running.exchange(true)) {
        return; // (asked already: its answer comes)
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    g_thread = std::thread{[fetch, work_file] {
        std::string tag, error;
        const bool asked = Newest(fetch, work_file, tag, error);
        std::lock_guard<std::mutex> hold{g_lock};
        g_tag = tag;
        g_error = error;
        g_found = !asked ? Found::Failed : Compare(tag, Version()) > 0 ? Found::Newer : Found::Latest;
        g_running = false;
    }};
}

Found Poll(std::string& tag, std::string& error) {
    std::lock_guard<std::mutex> hold{g_lock};
    const Found found = g_found;
    g_found = Found::Nothing;
    tag = g_tag;
    error = g_error;
    return found;
}

void Stop() {
    if (g_thread.joinable()) {
        g_thread.join();
    }
}

} // namespace Flow::Updater
