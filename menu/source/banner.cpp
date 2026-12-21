// SPDX-License-Identifier: GPL-2.0-or-later

#include "banner.h"
#include "ctr.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>

#include "library.h"
#include "zstd.h"
#include "lang.h" // (last: its _() is a macro)

namespace Banner {

namespace {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using Bytes = std::vector<u8>;

u16 Be16(const u8* p) {
    return static_cast<u16>(p[0] << 8 | p[1]);
}
u32 Be32(const u8* p) {
    return static_cast<u32>(p[0]) << 24 | static_cast<u32>(p[1]) << 16 | static_cast<u32>(p[2]) << 8 | p[3];
}
u64 Be64(const u8* p) {
    return static_cast<u64>(Be32(p)) << 32 | Be32(p + 4);
}
float BeFloat(const u8* p) {
    const u32 v = Be32(p);
    float f;
    std::memcpy(&f, &v, sizeof f);
    return f;
}

struct File {
    std::FILE* f{};
    ~File() {
        if (f) {
            std::fclose(f);
        }
    }
    bool Read(u64 at, void* out, std::size_t n) {
        return f && fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0 && std::fread(out, 1, n, f) == n;
    }
};

// ------------------------------------------------------------------------------------------------
// The disc's data, read where it is: a GameCube disc's from its start, a Wii disc's from its game partition's (decrypted)

/// Reads `n` bytes at `at` of the disc's data (a Wii disc's: its game partition's, as decrypted); false past its end.
using Reader = std::function<bool(u64 at, u8* out, std::size_t n)>;

constexpr u32 kBlockTotal = 0x8000, kBlockData = 0x7C00;

/// An RVZ or WIA file: its groups of data, unpacked as they are asked for.
class Rvz {
public:
    bool Open(const std::string& path, std::string& why) {
        file_.f = std::fopen(path.c_str(), "rb");
        u8 head[0x48];
        if (!file_.Read(0, head, sizeof head)) {
            why = _("it can't be read");
            return false;
        }
        rvz_ = std::memcmp(head, "RVZ\x01", 4) == 0;
        if (!rvz_ && std::memcmp(head, "WIA\x01", 4) != 0) {
            why = _("it isn't an RVZ or WIA file");
            return false;
        }
        u8 d[0xDC];
        if (!file_.Read(0x48, d, sizeof d)) {
            why = _("its head can't be read");
            return false;
        }
        disc_type_ = Be32(d);
        compression_ = Be32(d + 4);
        chunk_ = Be32(d + 12);
        std::memcpy(dhead_, d + 16, sizeof dhead_);
        if (compression_ != 0 && !(rvz_ && compression_ == 5)) {
            why = _("its compression isn't read here (RVZ with zstd is)");
            return false;
        }
        if (chunk_ < 0x8000 || chunk_ > (64u << 20)) {
            why = _("its chunk size is unknown");
            return false;
        }
        const u8* o = d + 16 + 0x80;
        const u32 n_part = Be32(o), part_size = Be32(o + 4);
        const u64 part_off = Be64(o + 8);
        o += 16 + 20;
        const u32 n_raw = Be32(o);
        const u64 raw_off = Be64(o + 4);
        const u32 raw_size = Be32(o + 12), n_groups = Be32(o + 16);
        const u64 group_off = Be64(o + 20);
        const u32 group_size = Be32(o + 28);
        if (n_part > 16 || part_size < 48 || part_size > 1024 || n_raw > 4096 || n_groups > (1u << 22)) {
            why = _("its tables are unknown");
            return false;
        }
        for (u32 k = 0; k < n_part; ++k) {
            u8 p[48];
            if (!file_.Read(part_off + static_cast<u64>(k) * part_size, p, sizeof p)) {
                why = _("its partitions can't be read");
                return false;
            }
            Part part;
            for (int s = 0; s < 2; ++s) {
                part.data[s] = {Be32(p + 16 + 16 * s), Be32(p + 20 + 16 * s), Be32(p + 24 + 16 * s), Be32(p + 28 + 16 * s)};
            }
            parts_.push_back(part);
        }
        Bytes raw, groups;
        if (!Table(raw_off, raw_size, static_cast<std::size_t>(n_raw) * 24, raw) ||
            !Table(group_off, group_size, static_cast<std::size_t>(n_groups) * (rvz_ ? 12 : 8), groups)) {
            why = _("its tables can't be read");
            return false;
        }
        for (u32 k = 0; k < n_raw; ++k) {
            const u8* r = raw.data() + 24 * k;
            raws_.push_back({Be64(r), Be64(r + 8), Be32(r + 16), Be32(r + 20)});
        }
        for (u32 k = 0; k < n_groups; ++k) {
            const u8* g = groups.data() + (rvz_ ? 12 : 8) * k;
            groups_.push_back({Be32(g), Be32(g + 4), rvz_ ? Be32(g + 8) : 0});
        }
        return true;
    }

    bool Wii() const {
        return disc_type_ == 2;
    }
    const u8* Head() const {
        return dhead_;
    }
    std::size_t Partitions() const {
        return parts_.size();
    }

    /// A Wii partition's data, as decrypted (0x7C00 bytes of each 0x8000 of the disc's).
    bool ReadPart(std::size_t part, u64 at, u8* out, std::size_t n) {
        const Part& p = parts_[part];
        const u32 first = p.data[0].first_sector;
        const u64 chunk = static_cast<u64>(chunk_) * kBlockData / kBlockTotal;
        const u32 lists = std::max<u32>(1, chunk_ / 0x200000);
        while (n > 0) {
            bool found = false;
            for (const PartData& d : p.data) {
                const u64 start = static_cast<u64>(d.first_sector - first) * kBlockData, end = start + static_cast<u64>(d.sectors) * kBlockData;
                if (d.sectors == 0 || at < start || at >= end) {
                    continue;
                }
                const u64 gi = (at - start) / chunk, gstart = start + gi * chunk;
                const Bytes* g = Group(d.group + static_cast<u32>(gi), lists, static_cast<std::size_t>(std::min(chunk, end - gstart)), gstart - start);
                if (!g) {
                    return false;
                }
                const u64 within = at - gstart;
                if (within >= g->size()) {
                    return false;
                }
                const std::size_t take = static_cast<std::size_t>(std::min<u64>(n, g->size() - within));
                std::memcpy(out, g->data() + within, take);
                out += take, at += take, n -= take;
                found = true;
                break;
            }
            if (!found) {
                return false;
            }
        }
        return true;
    }

    /// The disc's data outside the partitions (a GameCube disc's: all of it).
    bool ReadDisc(u64 at, u8* out, std::size_t n) {
        if (at < 0x80) {
            const std::size_t take = static_cast<std::size_t>(std::min<u64>(n, 0x80 - at));
            std::memcpy(out, dhead_ + at, take);
            out += take, at += take, n -= take;
        }
        while (n > 0) {
            bool found = false;
            for (const Raw& r : raws_) {
                const u64 start = r.offset - r.offset % kBlockTotal, end = r.offset + r.size;
                if (at < start || at >= end) {
                    continue;
                }
                const u64 gi = (at - start) / chunk_, gstart = start + gi * chunk_;
                const Bytes* g = Group(r.group + static_cast<u32>(gi), 0, static_cast<std::size_t>(std::min<u64>(chunk_, end - gstart)), gstart);
                if (!g) {
                    return false;
                }
                const u64 within = at - gstart;
                if (within >= g->size()) {
                    return false;
                }
                const std::size_t take = static_cast<std::size_t>(std::min<u64>(n, g->size() - within));
                std::memcpy(out, g->data() + within, take);
                out += take, at += take, n -= take;
                found = true;
                break;
            }
            if (!found) {
                return false;
            }
        }
        return true;
    }

private:
    struct PartData {
        u32 first_sector, sectors, group, groups;
    };
    struct Part {
        PartData data[2];
    };
    struct Raw {
        u64 offset, size;
        u32 group, groups;
    };
    struct GroupEntry {
        u32 off4, size, packed;
    };

    bool Unzstd(const Bytes& in, std::size_t most, Bytes& out) {
        out.clear();
        ZSTD_DCtx* z = ZSTD_createDCtx();
        if (!z) {
            return false;
        }
        ZSTD_inBuffer src{in.data(), in.size(), 0};
        bool ok = true;
        while (src.pos < src.size) {
            const std::size_t at = out.size();
            out.resize(at + 0x20000);
            ZSTD_outBuffer dst{out.data() + at, 0x20000, 0};
            const std::size_t r = ZSTD_decompressStream(z, &dst, &src);
            out.resize(at + dst.pos);
            if (ZSTD_isError(r) || out.size() > most) {
                ok = false;
                break;
            }
            if (r == 0 && dst.pos == 0) {
                break;
            }
        }
        ZSTD_freeDCtx(z);
        return ok;
    }

    /// A table of the file's: compressed as its groups are (WIA with none: as it is).
    bool Table(u64 at, u32 size, std::size_t want, Bytes& out) {
        if (size == 0 || size > (16u << 20) || want > (64u << 20)) {
            return want == 0;
        }
        Bytes in(size);
        if (!file_.Read(at, in.data(), in.size())) {
            return false;
        }
        if (compression_ == 5) {
            if (!Unzstd(in, want + 0x10000, out)) {
                return false;
            }
        } else {
            out = std::move(in);
        }
        return out.size() >= want;
    }

    /// A group of the file's, unpacked: its hashes' exceptions left out, RVZ's packing undone (its junk as zeros).
    const Bytes* Group(u32 index, u32 lists, std::size_t size, u64) {
        if (const auto it = cache_.find(index); it != cache_.end()) {
            return &it->second;
        }
        if (index >= groups_.size()) {
            return nullptr;
        }
        std::size_t held = 0;
        for (const auto& [i, kept] : cache_) {
            held += kept.size();
        }
        if (cache_.size() > 8 || held > (96u << 20)) {
            cache_.clear(); // (a few groups kept, never more than ~96 MiB)
        }
        const GroupEntry& g = groups_[index];
        const bool compressed = rvz_ ? (g.size & 0x80000000u) != 0 : compression_ != 0;
        const u32 stored = rvz_ ? g.size & 0x7FFFFFFFu : g.size;
        Bytes& out = cache_[index];
        if (stored == 0) {
            out.assign(size, 0);
            return &out;
        }
        if (stored > size + (1u << 20)) {
            return nullptr; // (stored bigger than what it unpacks to: a damaged table, not a 2 GiB read)
        }
        Bytes data(stored);
        if (!file_.Read(static_cast<u64>(g.off4) * 4, data.data(), data.size())) {
            cache_.erase(index);
            return nullptr;
        }
        if (compressed) {
            Bytes plain;
            if (!Unzstd(data, size + 0x40000 + static_cast<std::size_t>(lists) * 0x10000, plain)) {
                cache_.erase(index);
                return nullptr;
            }
            data = std::move(plain);
        }
        std::size_t at = 0;
        for (u32 k = 0; k < lists; ++k) {
            if (at + 2 > data.size()) {
                cache_.erase(index);
                return nullptr;
            }
            at += 2 + 22 * static_cast<std::size_t>(Be16(data.data() + at));
            if (!compressed && k + 1 == lists) {
                at = (at + 3) & ~static_cast<std::size_t>(3);
            }
        }
        if (at > data.size()) {
            cache_.erase(index);
            return nullptr;
        }
        if (g.packed) {
            out.reserve(size);
            while (at + 4 <= data.size() && out.size() < size) {
                u32 n = Be32(data.data() + at);
                at += 4;
                if (n & 0x80000000u) {
                    n &= 0x7FFFFFFFu;
                    at += 68;
                    out.insert(out.end(), std::min<std::size_t>(n, size - out.size()), 0);
                } else {
                    n = static_cast<u32>(std::min<std::size_t>(n, data.size() - at));
                    out.insert(out.end(), data.begin() + static_cast<long>(at), data.begin() + static_cast<long>(at + n));
                    at += n;
                }
            }
        } else {
            out.assign(data.begin() + static_cast<long>(at), data.end());
        }
        return &out;
    }

    File file_;
    bool rvz_{};
    u32 disc_type_{}, compression_{}, chunk_{};
    u8 dhead_[0x80]{};
    std::vector<Part> parts_;
    std::vector<Raw> raws_;
    std::vector<GroupEntry> groups_;
    std::map<u32, Bytes> cache_;
};

/// A file of the disc's root by name: where it is and its size. `shift` 2 for a Wii disc (its offsets are kept / 4).
bool FindFile(const Reader& read, const char* name, int shift, u64& at, u32& size) {
    u8 head[0x440];
    if (!read(0, head, sizeof head)) {
        return false;
    }
    const u64 fst_at = static_cast<u64>(Be32(head + 0x424)) << shift;
    const u64 fst_size = static_cast<u64>(Be32(head + 0x428)) << shift;
    if (fst_size < 12 || fst_size > (8u << 20)) {
        return false;
    }
    Bytes fst(static_cast<std::size_t>(fst_size));
    if (!read(fst_at, fst.data(), fst.size())) {
        return false;
    }
    const u32 n = Be32(fst.data() + 8);
    if (n == 0 || static_cast<u64>(n) * 12 > fst.size()) {
        return false;
    }
    const std::size_t names = static_cast<std::size_t>(n) * 12;
    for (u32 i = 1; i < n; ++i) {
        const u8* e = fst.data() + i * 12;
        const std::size_t name_at = names + (Be32(e) & 0xFFFFFF);
        if (e[0] != 0 || name_at >= fst.size()) {
            continue; // (a folder: opening.bnr is at the root, before any)
        }
        const char* entry = reinterpret_cast<const char*>(fst.data() + name_at);
        const std::size_t len = strnlen(entry, fst.size() - name_at);
        if (len == std::strlen(name) && strncasecmp(entry, name, len) == 0) {
            at = static_cast<u64>(Be32(e + 4)) << shift;
            size = Be32(e + 8);
            return true;
        }
    }
    return false;
}

// ------------------------------------------------------------------------------------------------
// Nintendo's containers: U8 archives, LZ77, IMD5

using Archive = std::map<std::string, Bytes>;

bool ReadU8(const Bytes& b, Archive& out) {
    if (b.size() < 32 || Be32(b.data()) != 0x55AA382Du) {
        return false;
    }
    const u32 root = Be32(b.data() + 4);
    if (static_cast<u64>(root) + 12 > b.size()) {
        return false;
    }
    const u32 n = Be32(b.data() + root + 8);
    const std::size_t names = root + static_cast<std::size_t>(n) * 12;
    if (n == 0 || names > b.size()) {
        return false;
    }
    std::vector<std::string> path;
    std::vector<u32> ends;
    for (u32 i = 1; i < n; ++i) {
        while (!ends.empty() && ends.back() <= i) {
            ends.pop_back();
            path.pop_back();
        }
        const u8* e = b.data() + root + i * 12;
        const std::size_t name_at = names + (Be32(e) & 0xFFFFFF);
        if (name_at >= b.size()) {
            return false;
        }
        const std::string name(reinterpret_cast<const char*>(b.data() + name_at), strnlen(reinterpret_cast<const char*>(b.data() + name_at), b.size() - name_at));
        const u32 a = Be32(e + 4), c = Be32(e + 8);
        if (e[0]) {
            path.push_back(name);
            ends.push_back(c);
            continue;
        }
        if (static_cast<u64>(a) + c > b.size()) {
            continue;
        }
        std::string full;
        for (const std::string& p : path) {
            full += p + "/";
        }
        out[full + name].assign(b.begin() + a, b.begin() + a + c);
    }
    return true;
}

bool Lz77(const u8* b, std::size_t n, Bytes& out) {
    if (n < 4) {
        return false;
    }
    const u32 head = static_cast<u32>(b[0]) | static_cast<u32>(b[1]) << 8 | static_cast<u32>(b[2]) << 16 | static_cast<u32>(b[3]) << 24;
    const u32 kind = head & 0xFF, size = head >> 8;
    if ((kind != 0x10 && kind != 0x11) || size > (16u << 20)) {
        return false;
    }
    out.clear();
    out.reserve(size);
    std::size_t at = 4;
    while (out.size() < size) {
        if (at >= n) {
            return false;
        }
        const u8 flags = b[at++];
        for (int bit = 0; bit < 8 && out.size() < size; ++bit) {
            if (!(flags & (0x80 >> bit))) {
                if (at >= n) {
                    return false;
                }
                out.push_back(b[at++]);
                continue;
            }
            u32 len, disp;
            if (kind == 0x10) {
                if (at + 2 > n) {
                    return false;
                }
                len = (b[at] >> 4) + 3u;
                disp = ((b[at] & 15u) << 8 | b[at + 1]) + 1u;
                at += 2;
            } else {
                if (at + 2 > n) {
                    return false;
                }
                const u32 top = b[at] >> 4;
                if (top == 0) {
                    if (at + 3 > n) {
                        return false;
                    }
                    len = ((b[at] & 15u) << 4 | b[at + 1] >> 4) + 0x11u;
                    disp = ((b[at + 1] & 15u) << 8 | b[at + 2]) + 1u;
                    at += 3;
                } else if (top == 1) {
                    if (at + 4 > n) {
                        return false;
                    }
                    len = ((b[at] & 15u) << 12 | static_cast<u32>(b[at + 1]) << 4 | b[at + 2] >> 4) + 0x111u;
                    disp = ((b[at + 2] & 15u) << 8 | b[at + 3]) + 1u;
                    at += 4;
                } else {
                    len = top + 1;
                    disp = ((b[at] & 15u) << 8 | b[at + 1]) + 1u;
                    at += 2;
                }
            }
            if (disp > out.size()) {
                return false;
            }
            for (u32 k = 0; k < len && out.size() < size; ++k) {
                out.push_back(out[out.size() - disp]);
            }
        }
    }
    return true;
}

/// A file of a banner taken out of its wrappings (IMD5's head, LZ77).
Bytes Unwrap(const Bytes& b) {
    std::size_t at = 0;
    if (b.size() >= 32 && std::memcmp(b.data(), "IMD5", 4) == 0) {
        at = 32;
    }
    if (b.size() >= at + 8 && std::memcmp(b.data() + at, "LZ77", 4) == 0) {
        Bytes out;
        if (Lz77(b.data() + at + 4, b.size() - at - 4, out)) {
            return out;
        }
        return {};
    }
    return Bytes(b.begin() + static_cast<long>(at), b.end());
}

// ------------------------------------------------------------------------------------------------
// TPL pictures

struct Picture {
    int w{}, h{};
    std::vector<float> px; // (r, g, b, a, 0..1)
};

void Rgb5a3(u16 v, float* c) {
    if (v & 0x8000) {
        c[0] = ((v >> 10) & 31) / 31.0f, c[1] = ((v >> 5) & 31) / 31.0f, c[2] = (v & 31) / 31.0f, c[3] = 1;
    } else {
        c[0] = ((v >> 8) & 15) / 15.0f, c[1] = ((v >> 4) & 15) / 15.0f, c[2] = (v & 15) / 15.0f, c[3] = ((v >> 12) & 7) / 7.0f;
    }
}
void Rgb565(u16 v, float* c) {
    c[0] = (v >> 11) / 31.0f, c[1] = ((v >> 5) & 63) / 63.0f, c[2] = (v & 31) / 31.0f, c[3] = 1;
}
void Ia8(u16 v, float* c) {
    c[0] = c[1] = c[2] = (v & 0xFF) / 255.0f, c[3] = (v >> 8) / 255.0f;
}

/// A TPL's first picture. False for a form not read here.
bool ReadTpl(const Bytes& b, Picture& out) {
    if (b.size() < 12 || Be32(b.data()) != 0x0020AF30u || Be32(b.data() + 4) == 0) {
        return false;
    }
    const u32 table = Be32(b.data() + 8);
    if (static_cast<u64>(table) + 8 > b.size()) {
        return false;
    }
    const u32 ih = Be32(b.data() + table), ph = Be32(b.data() + table + 4);
    if (static_cast<u64>(ih) + 12 > b.size()) {
        return false;
    }
    const int h = Be16(b.data() + ih), w = Be16(b.data() + ih + 2);
    const u32 fmt = Be32(b.data() + ih + 4), data = Be32(b.data() + ih + 8);
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        return false;
    }
    static const int kBlockW[] = {8, 8, 8, 4, 4, 4, 4, 0, 8, 8, 4, 0, 0, 0, 8};
    static const int kBlockH[] = {8, 4, 4, 4, 4, 4, 4, 0, 8, 4, 4, 0, 0, 0, 8};
    static const int kBits[] = {4, 8, 8, 16, 16, 16, 32, 0, 4, 8, 16, 0, 0, 0, 4};
    if (fmt > 14 || kBits[fmt] == 0) {
        return false;
    }
    // (a palette's: its colours, of the form its head says)
    std::vector<std::array<float, 4>> palette;
    if (fmt == 8 || fmt == 9 || fmt == 10) {
        if (ph == 0 || static_cast<u64>(ph) + 12 > b.size()) {
            return false;
        }
        const u32 count = Be16(b.data() + ph), pfmt = Be32(b.data() + ph + 4), pat = Be32(b.data() + ph + 8);
        if (pat + count * 2ull > b.size()) {
            return false;
        }
        palette.resize(count);
        for (u32 k = 0; k < count; ++k) {
            const u16 v = Be16(b.data() + pat + 2 * k);
            if (pfmt == 0) {
                Ia8(v, palette[k].data());
            } else if (pfmt == 1) {
                Rgb565(v, palette[k].data());
            } else {
                Rgb5a3(v, palette[k].data());
            }
        }
    }
    const int bw = kBlockW[fmt], bh = kBlockH[fmt];
    const std::size_t blocks = static_cast<std::size_t>((w + bw - 1) / bw) * ((h + bh - 1) / bh);
    const std::size_t block_bytes = static_cast<std::size_t>(bw * bh * kBits[fmt] / 8);
    if (data + blocks * block_bytes > b.size()) {
        return false;
    }
    out.w = w, out.h = h;
    out.px.assign(static_cast<std::size_t>(w) * h * 4, 0.0f);
    const u8* p = b.data() + data;
    const auto put = [&](int x, int y, const float* c) {
        if (x < w && y < h) {
            std::memcpy(&out.px[(static_cast<std::size_t>(y) * w + x) * 4], c, 4 * sizeof(float));
        }
    };
    for (int by = 0; by < h; by += bh) {
        for (int bx = 0; bx < w; bx += bw) {
            if (fmt == 14) {
                for (int sub = 0; sub < 4; ++sub) {
                    const int sx = bx + (sub % 2) * 4, sy = by + (sub / 2) * 4;
                    const u16 c0 = Be16(p), c1 = Be16(p + 2);
                    const u32 bits = Be32(p + 4);
                    p += 8;
                    float pal[4][4];
                    Rgb565(c0, pal[0]);
                    Rgb565(c1, pal[1]);
                    for (int i = 0; i < 3; ++i) {
                        if (c0 > c1) {
                            pal[2][i] = (2 * pal[0][i] + pal[1][i]) / 3, pal[3][i] = (pal[0][i] + 2 * pal[1][i]) / 3;
                        } else {
                            pal[2][i] = (pal[0][i] + pal[1][i]) / 2, pal[3][i] = 0;
                        }
                    }
                    pal[2][3] = 1, pal[3][3] = c0 > c1 ? 1.0f : 0.0f;
                    for (int k = 0; k < 16; ++k) {
                        put(sx + k % 4, sy + k / 4, pal[(bits >> (30 - 2 * k)) & 3]);
                    }
                }
                continue;
            }
            if (fmt == 6) {
                for (int k = 0; k < 16; ++k) {
                    const float c[4] = {p[2 * k + 1] / 255.0f, p[32 + 2 * k] / 255.0f, p[33 + 2 * k] / 255.0f, p[2 * k] / 255.0f};
                    put(bx + k % 4, by + k / 4, c);
                }
                p += 64;
                continue;
            }
            for (int k = 0; k < bw * bh; ++k) {
                float c[4] = {0, 0, 0, 0};
                switch (fmt) {
                case 0: {
                    const int v = (k % 2 == 0 ? p[k / 2] >> 4 : p[k / 2] & 15);
                    c[0] = c[1] = c[2] = c[3] = v / 15.0f;
                    break;
                }
                case 1:
                    c[0] = c[1] = c[2] = c[3] = p[k] / 255.0f;
                    break;
                case 2:
                    c[0] = c[1] = c[2] = (p[k] & 15) / 15.0f, c[3] = (p[k] >> 4) / 15.0f;
                    break;
                case 3:
                    Ia8(Be16(p + 2 * k), c);
                    break;
                case 4:
                    Rgb565(Be16(p + 2 * k), c);
                    break;
                case 5:
                    Rgb5a3(Be16(p + 2 * k), c);
                    break;
                default: {
                    const u32 index = fmt == 8 ? (k % 2 == 0 ? p[k / 2] >> 4 : p[k / 2] & 15) : fmt == 9 ? p[k] : Be16(p + 2 * k) & 0x3FFF;
                    if (index < palette.size()) {
                        std::memcpy(c, palette[index].data(), sizeof c);
                    }
                    break;
                }
                }
                put(bx + k % bw, by + k / bw, c);
            }
            p += block_bytes;
        }
    }
    return true;
}

// ------------------------------------------------------------------------------------------------
// A layout (BRLYT) and its animation (BRLAN): its picture panes drawn as at a frame of it, each with its material's picture

struct Pane {
    std::string name;
    bool pic{}, bound{}, visible{}, influence{};
    u8 origin{};
    float alpha{};
    float tx{}, ty{}, rz{}, sx{1}, sy{1}, w{}, h{};
    float colors[4][4]{};
    u16 material{};
    float coords[8]{0, 0, 1, 0, 0, 1, 1, 1};
    std::vector<int> children;
};
struct Material {
    std::string name;
    float black[4]{}, white[4]{1, 1, 1, 1};
    int texture{-1};
    u8 wrap_s{}, wrap_t{};
};
/// A picture of the layout's, as bytes (r, g, b, a).
struct Texel {
    int w{}, h{};
    std::vector<u8> px;
};

/// One value of a pane or a material that changes along the animation: its keys.
struct Curve {
    bool material{};  // (a material's, else a pane's)
    int target{};     // (the pane's or the material's place)
    char kind[4]{};   // RLPA, RLVC, RLVI, RLMC, RLTP
    int what{};       // (which of the kind's values)
    bool step{};      // (held from key to key; else Hermite's curve between them)
    struct Key {
        float frame, value, slope;
    };
    std::vector<Key> keys;

    float At(float f) const {
        if (keys.empty()) {
            return 0;
        }
        if (f <= keys.front().frame) {
            return keys.front().value;
        }
        if (f >= keys.back().frame) {
            return keys.back().value;
        }
        std::size_t k = 1;
        while (k < keys.size() && keys[k].frame < f) {
            ++k;
        }
        const Key& a = keys[k - 1];
        const Key& b = keys[k];
        if (step || b.frame <= a.frame) {
            return a.value;
        }
        const float span = b.frame - a.frame, t = (f - a.frame) / span, t2 = t * t, t3 = t2 * t;
        return (2 * t3 - 3 * t2 + 1) * a.value + (t3 - 2 * t2 + t) * span * a.slope + (-2 * t3 + 3 * t2) * b.value +
               (t3 - t2) * span * b.slope;
    }
};
struct Animation {
    int frames{};
    std::vector<Curve> curves;
    std::vector<int> names; // (its pictures, for RLTP: their places in the layout's)
};

/// A picture, `cw` by `ch`, put in the middle of a square `side` a side.
void ToSquare(const std::vector<float>& canvas, int cw, int ch, std::vector<u32>& px, int& side) {
    side = std::max(cw, ch);
    px.assign(static_cast<std::size_t>(side) * side, 0u);
    const int ox = (side - cw) / 2, oy = (side - ch) / 2;
    for (int y = 0; y < ch; ++y) {
        for (int x = 0; x < cw; ++x) {
            const float* c = &canvas[(static_cast<std::size_t>(y) * cw + x) * 4];
            const auto byte = [](float v) { return static_cast<u32>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
            px[static_cast<std::size_t>(y + oy) * side + x + ox] = byte(c[0]) | byte(c[1]) << 8 | byte(c[2]) << 16 | byte(c[3]) << 24;
        }
    }
}

class Layout final : public Flow::AnimatedIcon, public Moving {
public:
    /// `width`: how wide the area is drawn (an icon's 128; a banner's larger). `whole`: the whole layout is drawn (a banner's),
    /// not the part its pictures cover (an icon's).
    bool Load(const Archive& files, int width, std::string& why, bool whole = false) {
        width_ = width;
        std::string blyt;
        for (const auto& [name, data] : files) {
            if (name.size() > 6 && name.compare(name.size() - 6, 6, ".brlyt") == 0) {
                blyt = name;
                break;
            }
        }
        if (blyt.empty() || !Parse(files.at(blyt))) {
            why = _("its layout isn't readable");
            return false;
        }
        const std::size_t slash = blyt.find("blyt/");
        const std::string folder = slash == std::string::npos ? std::string{} : blyt.substr(0, slash);
        for (const std::string& t : textures_) {
            Texel& tex = pictures_.emplace_back();
            Picture pic;
            if (const auto f = files.find(folder + "timg/" + t); f != files.end() && ReadTpl(f->second, pic)) {
                tex.w = pic.w, tex.h = pic.h;
                tex.px.resize(pic.px.size());
                for (std::size_t i = 0; i < pic.px.size(); ++i) {
                    tex.px[i] = static_cast<u8>(std::lround(std::clamp(pic.px[i], 0.0f, 1.0f) * 255));
                }
            }
        }
        // (its animation: a start played once and a loop after it, or one that loops)
        std::string start, loop, any;
        for (const auto& [name, data] : files) {
            if (name.size() <= 6 || name.compare(name.size() - 6, 6, ".brlan") != 0) {
                continue;
            }
            std::string lower = name;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.find("_start") != std::string::npos) {
                start = name;
            } else if (lower.find("_loop") != std::string::npos) {
                loop = name;
            } else if (any.empty()) {
                any = name;
            }
        }
        if (loop.empty()) {
            loop = any;
        }
        if (!start.empty()) {
            ParseAnimation(files.at(start), start_);
        }
        if (!loop.empty()) {
            ParseAnimation(files.at(loop), loop_);
        }
        // (the area drawn: a bounding pane's, or the pictures' at the start, inside the layout; the same for every frame)
        Frame state = Base();
        Apply(state, 0, start_.frames > 0 ? &start_ : &loop_);
        std::vector<Drawn> drawn;
        float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
        bool area = false;
        Walk(state, drawn, &area, &bx0, &by0, &bx1, &by1);
        if (whole) {
            ax0_ = -lw_ / 2, ax1_ = lw_ / 2, ay0_ = -lh_ / 2, ay1_ = lh_ / 2;
        } else if (!area) {
            ax0_ = std::max(bx0, -lw_ / 2), ax1_ = std::min(bx1, lw_ / 2), ay0_ = std::max(by0, -lh_ / 2), ay1_ = std::min(by1, lh_ / 2);
        }
        if (drawn.empty() || ax1_ - ax0_ < 1 || ay1_ - ay0_ < 1) {
            why = _("its layout draws nothing");
            return false;
        }
        return true;
    }

    int Frames() const override {
        return start_.frames + loop_.frames;
    }

    void Draw(int frame, std::vector<u32>& px, int& side) override {
        std::vector<float> canvas;
        int cw = 0, ch = 0;
        DrawArea(frame, canvas, cw, ch);
        ToSquare(canvas, cw, ch, px, side);
    }

    void DrawFrame(int frame, std::vector<u32>& px, int& w, int& h) override {
        DrawArea(frame, canvas_, w, h);
        px.resize(static_cast<std::size_t>(w) * h);
        for (std::size_t i = 0; i < px.size(); ++i) {
            const float* c = &canvas_[i * 4];
            const auto b = [](float v) { return static_cast<u32>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
            // (the canvas is premultiplied: its colour taken back from it where it isn't opaque)
            const float a = c[3];
            const float k = a > 0.0f ? 1.0f / a : 0.0f;
            px[i] = b(c[0] * k) | b(c[1] * k) << 8 | b(c[2] * k) << 16 | b(a) << 24;
        }
    }

    float Aspect() const override {
        return (ax1_ - ax0_) / std::max(ay1_ - ay0_, 1.0f);
    }

    int Textures() const override {
        return static_cast<int>(pictures_.size());
    }

    void Texture(int k, std::vector<u32>& px, int& w, int& h) const override {
        px.clear();
        w = h = 0;
        if (k < 0 || k >= static_cast<int>(pictures_.size())) {
            return;
        }
        const Texel& t = pictures_[static_cast<std::size_t>(k)];
        w = t.w, h = t.h;
        px.resize(static_cast<std::size_t>(w) * h);
        for (std::size_t i = 0; i < px.size(); ++i) {
            const u8* c = &t.px[i * 4];
            px[i] = c[0] | static_cast<u32>(c[1]) << 8 | static_cast<u32>(c[2]) << 16 | static_cast<u32>(c[3]) << 24;
        }
    }

    void Pieces(int frame, std::vector<Piece>& out) override {
        out.clear();
        Frame state = Pose(frame);
        std::vector<Drawn> drawn;
        Walk(state, drawn, nullptr, nullptr, nullptr, nullptr, nullptr);
        const float aw = ax1_ - ax0_, ah = ay1_ - ay0_;
        for (const Drawn& d : drawn) {
            const Pane& p = state.panes[static_cast<std::size_t>(d.pane)];
            const Material& mat = state.materials[p.material];
            Piece piece;
            piece.texture = mat.texture >= 0 && mat.texture < static_cast<int>(pictures_.size()) &&
                                    pictures_[static_cast<std::size_t>(mat.texture)].w
                                ? mat.texture
                                : -1;
            const float x0 = p.origin % 3 == 0 ? 0 : p.origin % 3 == 1 ? -p.w / 2 : -p.w;
            const float y0 = p.origin / 3 == 0 ? 0 : p.origin / 3 == 1 ? p.h / 2 : p.h;
            for (int k = 0; k < 4; ++k) {
                const float x = x0 + (k & 1 ? p.w : 0), y = y0 - (k & 2 ? p.h : 0);
                piece.xy[2 * k] = (d.m.a * x + d.m.b * y + d.m.c - ax0_) / aw;
                piece.xy[2 * k + 1] = (ay1_ - (d.m.d * x + d.m.e * y + d.m.f)) / ah;
                piece.st[2 * k] = p.coords[2 * k], piece.st[2 * k + 1] = p.coords[2 * k + 1];
                for (int i = 0; i < 4; ++i) {
                    piece.colors[4 * k + i] = p.colors[k][i] * (i == 3 ? d.alpha : 1.0f);
                }
            }
            for (int i = 0; i < 4; ++i) {
                piece.black[i] = mat.black[i], piece.white[i] = mat.white[i];
            }
            piece.wrap_s = mat.wrap_s, piece.wrap_t = mat.wrap_t;
            out.push_back(piece);
        }
    }

    /// A frame as it is, `cw` by `ch` (no square round it): a banner's.
    void DrawArea(int frame, std::vector<float>& canvas, int& cw, int& ch) {
        Frame state = Pose(frame);
        std::vector<Drawn> drawn;
        Walk(state, drawn, nullptr, nullptr, nullptr, nullptr, nullptr);
        const float scale = static_cast<float>(width_) / (ax1_ - ax0_);
        cw = width_, ch = std::clamp(static_cast<int>(std::lround((ay1_ - ay0_) * scale)), 1, width_ * 2);
        canvas.assign(static_cast<std::size_t>(cw) * ch * 4, 0.0f);
        for (const Drawn& d : drawn) {
            Raster(state, d, scale, cw, ch, canvas);
        }
    }

private:
    struct M {
        float a, b, c, d, e, f; // (x' = a x + b y + c; y' = d x + e y + f: the layout's own, its middle 0 and y up)
    };
    struct Frame;
    /// Its panes and materials at a frame: its start's, then its loop's round and round.
    Frame Pose(int frame) const;
    struct Drawn {
        int pane;
        M m;
        float alpha;
    };
    struct Frame {
        std::vector<Pane> panes;
        std::vector<Material> materials;
    };

    Frame Base() const {
        return {panes_, materials_};
    }

    void Apply(Frame& s, int frame, const Animation* a) const {
        if (!a) {
            return;
        }
        for (const Curve& c : a->curves) {
            const float v = c.At(static_cast<float>(frame));
            if (c.material) {
                Material& m = s.materials[static_cast<std::size_t>(c.target)];
                if (std::memcmp(c.kind, "RLMC", 4) == 0) {
                    if (c.what >= 4 && c.what < 8) {
                        m.black[c.what - 4] = std::clamp(v / 255.0f, 0.0f, 1.0f);
                    } else if (c.what >= 8 && c.what < 12) {
                        m.white[c.what - 8] = std::clamp(v / 255.0f, 0.0f, 1.0f);
                    }
                } else if (std::memcmp(c.kind, "RLTP", 4) == 0) {
                    const int t = static_cast<int>(v);
                    if (t >= 0 && t < static_cast<int>(a->names.size()) && a->names[static_cast<std::size_t>(t)] >= 0) {
                        m.texture = a->names[static_cast<std::size_t>(t)];
                    }
                }
                continue;
            }
            Pane& p = s.panes[static_cast<std::size_t>(c.target)];
            if (std::memcmp(c.kind, "RLPA", 4) == 0) {
                switch (c.what) {
                case 0: p.tx = v; break;
                case 1: p.ty = v; break;
                case 5: p.rz = v; break;
                case 6: p.sx = v; break;
                case 7: p.sy = v; break;
                case 8: p.w = v; break;
                case 9: p.h = v; break;
                default: break;
                }
            } else if (std::memcmp(c.kind, "RLVC", 4) == 0) {
                if (c.what < 16) {
                    p.colors[c.what / 4][c.what % 4] = std::clamp(v / 255.0f, 0.0f, 1.0f);
                } else if (c.what == 16) {
                    p.alpha = std::clamp(v, 0.0f, 255.0f);
                }
            } else if (std::memcmp(c.kind, "RLVI", 4) == 0) {
                p.visible = v >= 0.5f;
            }
        }
    }

    void Walk(const Frame& s, std::vector<Drawn>& drawn, bool* area, float* bx0, float* by0, float* bx1, float* by1) {
        const auto corners = [](const Pane& p, const M& m, float& x0, float& y0, float& x1, float& y1) {
            const float left = p.origin % 3 == 0 ? 0 : p.origin % 3 == 1 ? -p.w / 2 : -p.w;
            const float top = p.origin / 3 == 0 ? 0 : p.origin / 3 == 1 ? p.h / 2 : p.h;
            x0 = y0 = 1e9f, x1 = y1 = -1e9f;
            for (int k = 0; k < 4; ++k) {
                const float x = left + (k & 1 ? p.w : 0), y = top - (k & 2 ? p.h : 0);
                const float sx = m.a * x + m.b * y + m.c, sy = m.d * x + m.e * y + m.f;
                x0 = std::min(x0, sx), x1 = std::max(x1, sx), y0 = std::min(y0, sy), y1 = std::max(y1, sy);
            }
        };
        const auto walk = [&](const auto& self, int index, const M& m, float alpha, int depth) -> void {
            const Pane& p = s.panes[static_cast<std::size_t>(index)];
            if (!p.visible || depth > 32) {
                return;
            }
            const float a = alpha * p.alpha / 255.0f;
            const float c = std::cos(p.rz * 3.14159265f / 180), sn = std::sin(p.rz * 3.14159265f / 180);
            const M l{c * p.sx, -sn * p.sy, p.tx, sn * p.sx, c * p.sy, p.ty};
            const M mm{m.a * l.a + m.b * l.d, m.a * l.b + m.b * l.e, m.a * l.c + m.b * l.f + m.c,
                       m.d * l.a + m.e * l.d, m.d * l.b + m.e * l.e, m.d * l.c + m.e * l.f + m.f};
            float x0, y0, x1, y1;
            if (area && p.bound && !*area && p.w > 0 && p.h > 0) {
                corners(p, mm, ax0_, ay0_, ax1_, ay1_);
                *area = true;
            }
            if (p.pic && p.w > 0 && p.h > 0 && p.material < s.materials.size() && a > 0) {
                drawn.push_back({index, mm, a});
                if (bx0) {
                    corners(p, mm, x0, y0, x1, y1);
                    *bx0 = std::min(*bx0, x0), *by0 = std::min(*by0, y0), *bx1 = std::max(*bx1, x1), *by1 = std::max(*by1, y1);
                }
            }
            for (const int child : p.children) {
                self(self, child, mm, p.influence ? a : alpha, depth + 1);
            }
        };
        if (root_ >= 0) {
            walk(walk, root_, M{1, 0, 0, 0, 1, 0}, 1.0f, 0);
        }
    }

    void Raster(const Frame& s, const Drawn& d, float scale, int cw, int ch, std::vector<float>& canvas) const {
        const Pane& p = s.panes[static_cast<std::size_t>(d.pane)];
        const M& mm = d.m;
        const Material& mat = s.materials[p.material];
        const Texel* tex = mat.texture >= 0 && mat.texture < static_cast<int>(pictures_.size()) &&
                                   pictures_[static_cast<std::size_t>(mat.texture)].w
                               ? &pictures_[static_cast<std::size_t>(mat.texture)]
                               : nullptr;
        const float det = mm.a * mm.e - mm.b * mm.d;
        if (std::abs(det) < 1e-6f) {
            return;
        }
        const float ia = mm.e / det, ib = -mm.b / det, id = -mm.d / det, ie = mm.a / det;
        const float x0 = p.origin % 3 == 0 ? 0 : p.origin % 3 == 1 ? -p.w / 2 : -p.w;
        const float y0 = p.origin / 3 == 0 ? 0 : p.origin / 3 == 1 ? p.h / 2 : p.h; // (y up: its top edge)
        // (only the pixels its corners can reach)
        int px0 = cw, py0 = ch, px1 = -1, py1 = -1;
        for (int k = 0; k < 4; ++k) {
            const float x = x0 + (k & 1 ? p.w : 0), y = y0 - (k & 2 ? p.h : 0);
            const float sx = (mm.a * x + mm.b * y + mm.c - ax0_) * scale, sy = (ay1_ - (mm.d * x + mm.e * y + mm.f)) * scale;
            px0 = std::min(px0, static_cast<int>(std::floor(sx))), px1 = std::max(px1, static_cast<int>(std::ceil(sx)));
            py0 = std::min(py0, static_cast<int>(std::floor(sy))), py1 = std::max(py1, static_cast<int>(std::ceil(sy)));
        }
        px0 = std::max(px0, 0), py0 = std::max(py0, 0), px1 = std::min(px1, cw - 1), py1 = std::min(py1, ch - 1);
        const float inv_w = 1.0f / p.w, inv_h = 1.0f / p.h;
        const auto wrap = [](int i, int n, u8 mode) {
            if (static_cast<unsigned>(i) < static_cast<unsigned>(n)) {
                return i;
            }
            if (mode == 1) {
                return ((i % n) + n) % n;
            }
            if (mode == 2) {
                const int r = ((i % (2 * n)) + 2 * n) % (2 * n);
                return r >= n ? 2 * n - 1 - r : r;
            }
            return std::clamp(i, 0, n - 1);
        };
        // (u and v, the place inside the pane, go up by the same steps from pixel to pixel along a row)
        const float sx_step = 1.0f / scale;
        const float du = ia * sx_step * inv_w, dv = -id * sx_step * inv_h;
        // (its texture's place: a plane of u and v when its corners are a parallelogram, as nearly always)
        const float* q = p.coords;
        const bool affine = std::abs(q[6] - (q[2] + q[4] - q[0])) < 1e-4f && std::abs(q[7] - (q[3] + q[5] - q[1])) < 1e-4f;
        // (its colour: one, when its corners have the same)
        bool flat = true;
        for (int k = 1; k < 4 && flat; ++k) {
            for (int i = 0; i < 4; ++i) {
                flat = flat && p.colors[k][i] == p.colors[0][i];
            }
        }
        float lo[4], span[4]; // (the material's colour from black to white, by the texel)
        for (int i = 0; i < 4; ++i) {
            lo[i] = mat.black[i];
            span[i] = mat.white[i] - mat.black[i];
        }
        static const auto unit = [] {
            std::array<float, 256> u{};
            for (int i = 0; i < 256; ++i) {
                u[static_cast<std::size_t>(i)] = i / 255.0f;
            }
            return u;
        }();
        for (int y = py0; y <= py1; ++y) {
            const float ly = ay1_ - (y + 0.5f) / scale - mm.f;
            const float lx0 = ax0_ + (px0 + 0.5f) * sx_step - mm.c;
            float u = (ia * lx0 + ib * ly - x0) * inv_w, v = (y0 - (id * lx0 + ie * ly)) * inv_h;
            // (the pixels of the row inside the pane: 0 <= u < 1 and 0 <= v < 1)
            float first = 0.0f, last = static_cast<float>(px1 - px0);
            const auto keep = [&](float at, float step) {
                if (std::abs(step) < 1e-9f) {
                    if (at < 0 || at >= 1) {
                        last = -1;
                    }
                    return;
                }
                float k0 = (0 - at) / step, k1 = (1 - at) / step;
                if (k0 > k1) {
                    std::swap(k0, k1);
                }
                first = std::max(first, std::floor(k0));
                last = std::min(last, std::ceil(k1));
            };
            keep(u, du);
            keep(v, dv);
            if (last < first) {
                continue;
            }
            const int xa = px0 + static_cast<int>(first), xb = px0 + static_cast<int>(last);
            u += du * first, v += dv * first;
            float* dst = &canvas[(static_cast<std::size_t>(y) * cw + xa) * 4];
            for (int x = xa; x <= xb; ++x, u += du, v += dv, dst += 4) {
                if (u < 0 || u >= 1 || v < 0 || v >= 1) {
                    continue;
                }
                float texel[4] = {1, 1, 1, 1};
                if (tex) {
                    float ts, tt;
                    if (affine) {
                        ts = q[0] + (q[2] - q[0]) * u + (q[4] - q[0]) * v;
                        tt = q[1] + (q[3] - q[1]) * u + (q[5] - q[1]) * v;
                    } else {
                        const float w00 = (1 - u) * (1 - v), w10 = u * (1 - v), w01 = (1 - u) * v, w11 = u * v;
                        ts = w00 * q[0] + w10 * q[2] + w01 * q[4] + w11 * q[6];
                        tt = w00 * q[1] + w10 * q[3] + w01 * q[5] + w11 * q[7];
                    }
                    const float fs = ts * tex->w, ft = tt * tex->h;
                    const int ix = wrap(fs >= 0 ? static_cast<int>(fs) : static_cast<int>(std::floor(fs)), tex->w, mat.wrap_s);
                    const int iy = wrap(ft >= 0 ? static_cast<int>(ft) : static_cast<int>(std::floor(ft)), tex->h, mat.wrap_t);
                    const u8* tp = &tex->px[(static_cast<std::size_t>(iy) * tex->w + ix) * 4];
                    texel[0] = unit[tp[0]], texel[1] = unit[tp[1]], texel[2] = unit[tp[2]], texel[3] = unit[tp[3]];
                }
                float col[4];
                if (flat) {
                    col[0] = p.colors[0][0], col[1] = p.colors[0][1], col[2] = p.colors[0][2], col[3] = p.colors[0][3];
                } else {
                    const float w00 = (1 - u) * (1 - v), w10 = u * (1 - v), w01 = (1 - u) * v, w11 = u * v;
                    for (int i = 0; i < 4; ++i) {
                        col[i] = w00 * p.colors[0][i] + w10 * p.colors[1][i] + w01 * p.colors[2][i] + w11 * p.colors[3][i];
                    }
                }
                const float a = std::clamp((lo[3] + span[3] * texel[3]) * col[3], 0.0f, 1.0f) * d.alpha;
                if (a <= 0.0f) {
                    continue;
                }
                float out[3];
                for (int i = 0; i < 3; ++i) {
                    out[i] = std::clamp((lo[i] + span[i] * texel[i]) * col[i], 0.0f, 1.0f);
                }
                if (a >= 1.0f) {
                    dst[0] = out[0], dst[1] = out[1], dst[2] = out[2], dst[3] = 1.0f;
                    continue;
                }
                for (int i = 0; i < 3; ++i) {
                    dst[i] = out[i] * a + dst[i] * (1 - a);
                }
                dst[3] = a + dst[3] * (1 - a);
            }
        }
    }

    bool Parse(const Bytes& b) {
        if (b.size() < 16 || std::memcmp(b.data(), "RLYT", 4) != 0) {
            return false;
        }
        const u16 head = Be16(b.data() + 12), sections = Be16(b.data() + 14);
        std::size_t at = head;
        std::vector<int> stack;
        int last = -1;
        for (u16 k = 0; k < sections && at + 8 <= b.size(); ++k) {
            const u8* s = b.data() + at;
            const u32 size = Be32(s + 4);
            if (size < 8 || at + size > b.size()) {
                break;
            }
            if (std::memcmp(s, "lyt1", 4) == 0 && size >= 20) {
                lw_ = BeFloat(s + 12), lh_ = BeFloat(s + 16);
            } else if (std::memcmp(s, "txl1", 4) == 0) {
                const u16 n = Be16(s + 8);
                for (u16 i = 0; i < n && 12 + 8u * i + 4 <= size; ++i) {
                    const u32 off = 12 + Be32(s + 12 + 8 * i);
                    textures_.push_back(off < size ? std::string(reinterpret_cast<const char*>(s + off),
                                                                 strnlen(reinterpret_cast<const char*>(s + off), size - off))
                                                   : std::string{});
                }
            } else if (std::memcmp(s, "mat1", 4) == 0) {
                const u16 n = Be16(s + 8);
                for (u16 i = 0; i < n && 12 + 4u * i + 4 <= size; ++i) {
                    const u32 off = Be32(s + 12 + 4 * i);
                    Material m;
                    if (static_cast<u64>(off) + 68 <= size) {
                        const u8* mp = s + off;
                        m.name.assign(reinterpret_cast<const char*>(mp), strnlen(reinterpret_cast<const char*>(mp), 20));
                        for (int c = 0; c < 4; ++c) {
                            m.black[c] = std::clamp(static_cast<int16_t>(Be16(mp + 20 + 2 * c)) / 255.0f, 0.0f, 1.0f);
                            m.white[c] = std::clamp(static_cast<int16_t>(Be16(mp + 28 + 2 * c)) / 255.0f, 0.0f, 1.0f);
                        }
                        if ((Be32(mp + 60) & 15) > 0) {
                            m.texture = Be16(mp + 64);
                            m.wrap_s = mp[66], m.wrap_t = mp[67];
                        }
                    }
                    materials_.push_back(m);
                }
            } else if ((std::memcmp(s, "pan1", 4) == 0 || std::memcmp(s, "pic1", 4) == 0 || std::memcmp(s, "txt1", 4) == 0 ||
                        std::memcmp(s, "bnd1", 4) == 0 || std::memcmp(s, "wnd1", 4) == 0) &&
                       size >= 0x4C) {
                Pane p;
                p.visible = s[8] & 1, p.influence = s[8] & 2, p.origin = s[9], p.alpha = s[10];
                p.name.assign(reinterpret_cast<const char*>(s + 12), strnlen(reinterpret_cast<const char*>(s + 12), 16));
                p.tx = BeFloat(s + 0x24), p.ty = BeFloat(s + 0x28), p.rz = BeFloat(s + 0x38);
                p.sx = BeFloat(s + 0x3C), p.sy = BeFloat(s + 0x40), p.w = BeFloat(s + 0x44), p.h = BeFloat(s + 0x48);
                p.bound = std::memcmp(s, "bnd1", 4) == 0;
                if (std::memcmp(s, "pic1", 4) == 0 && size >= 0x60) {
                    p.pic = true;
                    for (int c = 0; c < 4; ++c) {
                        for (int i = 0; i < 4; ++i) {
                            p.colors[c][i] = s[0x4C + 4 * c + i] / 255.0f;
                        }
                    }
                    p.material = Be16(s + 0x5C);
                    if (s[0x5E] > 0 && size >= 0x80) {
                        for (int i = 0; i < 8; ++i) {
                            p.coords[i] = BeFloat(s + 0x60 + 4 * i);
                        }
                    }
                }
                panes_.push_back(p);
                last = static_cast<int>(panes_.size()) - 1;
                if (!stack.empty()) {
                    panes_[static_cast<std::size_t>(stack.back())].children.push_back(last);
                } else if (root_ < 0) {
                    root_ = last;
                }
            } else if (std::memcmp(s, "pas1", 4) == 0 && last >= 0) {
                stack.push_back(last);
            } else if (std::memcmp(s, "pae1", 4) == 0 && !stack.empty()) {
                stack.pop_back();
            }
            at += size;
        }
        return root_ >= 0 && lw_ > 1 && lh_ > 1 && lw_ <= 2048 && lh_ <= 2048;
    }

    /// A BRLAN's pai1: for each pane or material by name, its tags (RLPA...), each with its values' keys.
    void ParseAnimation(const Bytes& b, Animation& out) const {
        if (b.size() < 0x24 || std::memcmp(b.data(), "RLAN", 4) != 0) {
            return;
        }
        const std::size_t at = Be16(b.data() + 12);
        if (at + 0x14 > b.size() || std::memcmp(b.data() + at, "pai1", 4) != 0) {
            return;
        }
        const u8* s = b.data() + at;
        const std::size_t size = std::min<std::size_t>(Be32(s + 4), b.size() - at);
        if (size < 0x14) {
            return;
        }
        const auto in = [&](std::size_t off, std::size_t n) { return off + n <= size; };
        out.frames = Be16(s + 8);
        const u16 timgs = Be16(s + 12), entries = Be16(s + 14);
        const u32 entry_table = Be32(s + 16);
        for (u16 i = 0; i < timgs && in(0x14 + 4u * i, 4); ++i) {
            const std::size_t off = 0x14 + Be32(s + 0x14 + 4 * i);
            const std::string name = off < size ? std::string(reinterpret_cast<const char*>(s + off),
                                                              strnlen(reinterpret_cast<const char*>(s + off), size - off))
                                                : std::string{};
            int place = -1;
            for (std::size_t t = 0; t < textures_.size(); ++t) {
                if (textures_[t] == name) {
                    place = static_cast<int>(t);
                }
            }
            out.names.push_back(place);
        }
        for (u16 e = 0; e < entries && in(static_cast<std::size_t>(entry_table) + 4u * e, 4); ++e) {
            const std::size_t entry = Be32(s + static_cast<std::size_t>(entry_table) + 4u * e);
            if (!in(entry, 24)) {
                continue;
            }
            const std::string name(reinterpret_cast<const char*>(s + entry), strnlen(reinterpret_cast<const char*>(s + entry), 20));
            const u8 tags = s[entry + 20];
            int pane_target = -1, material_target = -1;
            for (std::size_t k = 0; k < panes_.size(); ++k) {
                if (panes_[k].name == name) {
                    pane_target = static_cast<int>(k);
                }
            }
            for (std::size_t k = 0; k < materials_.size(); ++k) {
                if (materials_[k].name == name) {
                    material_target = static_cast<int>(k);
                }
            }
            for (u8 t = 0; t < tags && in(entry + 24 + 4u * t, 4); ++t) {
                const std::size_t tag = entry + Be32(s + entry + 24 + 4 * t);
                if (!in(tag, 8)) {
                    continue;
                }
                const bool for_material = std::memcmp(s + tag, "RLMC", 4) == 0 || std::memcmp(s + tag, "RLTP", 4) == 0;
                const bool for_pane = std::memcmp(s + tag, "RLPA", 4) == 0 || std::memcmp(s + tag, "RLVC", 4) == 0 ||
                                      std::memcmp(s + tag, "RLVI", 4) == 0;
                const int target = for_material ? material_target : for_pane ? pane_target : -1;
                if (target < 0) {
                    continue; // (RLTS, RLIM and the like: not drawn here)
                }
                const u8 count = s[tag + 4];
                for (u8 c = 0; c < count && in(tag + 8 + 4u * c, 4); ++c) {
                    const std::size_t te = tag + Be32(s + tag + 8 + 4 * c);
                    if (!in(te, 12)) {
                        continue;
                    }
                    Curve curve;
                    curve.material = for_material;
                    curve.target = target;
                    std::memcpy(curve.kind, s + tag, 4);
                    curve.what = s[te + 1];
                    curve.step = s[te + 2] == 1;
                    const u16 keys = Be16(s + te + 4);
                    const std::size_t ko = te + Be32(s + te + 8);
                    const std::size_t stride = curve.step ? 8 : 12;
                    for (u16 k = 0; k < keys && in(ko + stride * k, stride); ++k) {
                        const u8* kp = s + ko + stride * k;
                        curve.keys.push_back(curve.step ? Curve::Key{BeFloat(kp), static_cast<float>(Be16(kp + 4)), 0}
                                                        : Curve::Key{BeFloat(kp), BeFloat(kp + 4), BeFloat(kp + 8)});
                    }
                    if (!curve.keys.empty()) {
                        out.curves.push_back(std::move(curve));
                    }
                }
            }
        }
    }

    int width_{128};
    std::vector<float> canvas_; // (a banner's, kept from frame to frame)
    float lw_{608}, lh_{456};
    std::vector<std::string> textures_;
    std::vector<Texel> pictures_;
    std::vector<Material> materials_;
    std::vector<Pane> panes_;
    int root_{-1};
    Animation start_, loop_;
    float ax0_{}, ay0_{}, ax1_{}, ay1_{}; // (the area drawn, in the layout's own)
};

Layout::Frame Layout::Pose(int frame) const {
    Frame state = Base();
    if (loop_.frames == 0 || frame < start_.frames) {
        Apply(state, frame, start_.frames > 0 ? &start_ : &loop_);
    } else {
        Apply(state, (frame - start_.frames) % loop_.frames, &loop_);
    }
    return state;
}

/// A GameCube disc's banner: one picture.
class Still final : public Flow::AnimatedIcon {
public:
    std::vector<u32> px;
    int side{};
    int Frames() const override {
        return 0;
    }
    void Draw(int, std::vector<u32>& out, int& s) override {
        out = px;
        s = side;
    }
};

std::shared_ptr<Flow::AnimatedIcon> CubeIcon(const Bytes& bnr, std::string& why) {
    // (BNR1 or BNR2: a 96 by 32 picture of RGB5A3 at 0x20, in blocks of 4 by 4)
    if (bnr.size() < 0x20 + 96 * 32 * 2 || (std::memcmp(bnr.data(), "BNR1", 4) != 0 && std::memcmp(bnr.data(), "BNR2", 4) != 0)) {
        why = _("its banner isn't readable");
        return nullptr;
    }
    std::vector<float> canvas(96 * 32 * 4);
    const u8* p = bnr.data() + 0x20;
    for (int by = 0; by < 32; by += 4) {
        for (int bx = 0; bx < 96; bx += 4) {
            for (int k = 0; k < 16; ++k, p += 2) {
                Rgb5a3(Be16(p), &canvas[(static_cast<std::size_t>(by + k / 4) * 96 + bx + k % 4) * 4]);
            }
        }
    }
    auto still = std::make_shared<Still>();
    ToSquare(canvas, 96, 32, still->px, still->side);
    return still;
}

std::shared_ptr<Layout> WiiLayout(const Bytes& u8_archive, int width, std::string& why, bool whole = false) {
    Archive files;
    if (!ReadU8(u8_archive, files)) {
        why = _("its banner's archive isn't readable");
        return nullptr;
    }
    auto layout = std::make_shared<Layout>();
    if (!layout->Load(files, width, why, whole)) {
        return nullptr;
    }
    return layout;
}

/// The disc's banner (opening.bnr) out of its image. `wii` says which console's.
bool ReadBanner(const std::string& path, Bytes& bnr, bool& wii, std::string& why) {
    File file;
    file.f = std::fopen(path.c_str(), "rb");
    u8 head[0x80];
    if (!file.Read(0, head, sizeof head)) {
        why = _("it can't be read");
        return false;
    }
    Reader read;
    wii = false;
    std::unique_ptr<Rvz> rvz;
    if (std::memcmp(head, "RVZ\x01", 4) == 0 || std::memcmp(head, "WIA\x01", 4) == 0) {
        rvz = std::make_unique<Rvz>();
        if (!rvz->Open(path, why)) {
            return false;
        }
        Rvz* r = rvz.get();
        wii = r->Wii();
        if (wii) {
            // (its game partition: the one whose head has the disc's own code; the update partition's has another)
            std::size_t game = r->Partitions();
            for (std::size_t k = 0; k < r->Partitions(); ++k) {
                u8 id[6];
                if (r->ReadPart(k, 0, id, sizeof id) && std::memcmp(id, r->Head(), 4) == 0) {
                    game = k;
                    break;
                }
            }
            if (game == r->Partitions()) {
                why = _("its game partition isn't found");
                return false;
            }
            read = [r, game](u64 at, u8* out, std::size_t n) { return r->ReadPart(game, at, out, n); };
        } else {
            read = [r](u64 at, u8* out, std::size_t n) { return r->ReadDisc(at, out, n); };
        }
    } else if (Be32(head + 0x1C) == 0xC2339F3Du) {
        read = [&file](u64 at, u8* out, std::size_t n) { return file.Read(at, out, n); };
    } else {
        why = Be32(head + 0x18) == 0x5D1C9EA3u || std::memcmp(head, "WBFS", 4) == 0 || std::memcmp(head, "CISO", 4) == 0
                  ? _("a Wii disc's files are kept encrypted in this form (RVZ keeps them readable)")
                  : _("it isn't a disc image read here");
        return false;
    }
    u64 at = 0;
    u32 size = 0;
    if (!FindFile(read, "opening.bnr", wii ? 2 : 0, at, size) || size == 0 || size > (4u << 20)) {
        why = _("it has no banner (opening.bnr)");
        return false;
    }
    bnr.resize(size);
    if (!read(at, bnr.data(), bnr.size())) {
        why = _("its banner can't be read");
        return false;
    }
    return true;
}

/// A Wii banner's archive of one of its parts (meta/icon.bin, meta/banner.bin), unwrapped; or its sound (meta/sound.bin).
bool BannerPart(const Bytes& bnr, const char* part, Bytes& out, bool archive = true) {
    std::size_t at = 0;
    for (; at + 4 <= bnr.size() && at < 0x1000; at += 0x20) {
        if (Be32(bnr.data() + at) == 0x55AA382Du) {
            break;
        }
    }
    Archive outer;
    if (at + 4 > bnr.size() || !ReadU8(Bytes(bnr.begin() + static_cast<long>(at), bnr.end()), outer)) {
        return false;
    }
    const auto it = outer.find(part);
    if (it == outer.end()) {
        return false;
    }
    out = Unwrap(it->second);
    return !archive || (out.size() >= 4 && Be32(out.data()) == 0x55AA382Du);
}

/// The banner's parts the menu keeps, in the game's folder once read (banner.cache): "WIIB", then the sizes of the icon's
/// archive, the banner's and the sound and the three; "GCBN" and a GameCube banner; or "NONE" and why there is none.
struct Kept {
    std::string tag;
    Bytes icon, banner, sound, why;
};

Kept ReadKept(const std::string& card_path, const std::string& cache) {
    const std::string cached = cache.empty() ? std::string{} : Flow::OnCard(cache + "/banner.cache");
    Bytes kept;
    if (!cached.empty()) {
        if (std::FILE* f = std::fopen(cached.c_str(), "rb")) {
            u8 block[65536];
            std::size_t n = 0;
            while ((n = std::fread(block, 1, sizeof block, f)) > 0 && kept.size() < (16u << 20)) {
                kept.insert(kept.end(), block, block + n);
            }
            std::fclose(f);
        }
    }
    if (kept.size() < 4) {
        Bytes bnr;
        bool wii = false;
        std::string why;
        Kept k;
        if (ReadBanner(Flow::OnCard(card_path), bnr, wii, why)) {
            if (!wii) {
                k.tag = "GCBN", k.icon = std::move(bnr);
            } else if (BannerPart(bnr, "meta/icon.bin", k.icon)) {
                k.tag = "WIIB";
                BannerPart(bnr, "meta/banner.bin", k.banner);
                BannerPart(bnr, "meta/sound.bin", k.sound, false);
            } else {
                why = _("its banner has no icon");
            }
        }
        if (k.tag.empty()) {
            k.tag = "NONE";
            k.why.assign(why.begin(), why.end());
        }
        kept.assign(k.tag.begin(), k.tag.end());
        if (k.tag == "WIIB") {
            for (const Bytes* part : {&k.icon, &k.banner, &k.sound}) {
                const u32 n = static_cast<u32>(part->size());
                const u8 size[4] = {static_cast<u8>(n >> 24), static_cast<u8>(n >> 16), static_cast<u8>(n >> 8), static_cast<u8>(n)};
                kept.insert(kept.end(), size, size + 4);
            }
            for (const Bytes* part : {&k.icon, &k.banner, &k.sound}) {
                kept.insert(kept.end(), part->begin(), part->end());
            }
        } else {
            const Bytes& body = k.tag == "GCBN" ? k.icon : k.why;
            kept.insert(kept.end(), body.begin(), body.end());
        }
        if (!cached.empty()) {
            Flow::MakeFolders(cache);
            if (std::FILE* f = std::fopen(cached.c_str(), "wb")) {
                std::fwrite(kept.data(), 1, kept.size(), f);
                std::fclose(f);
            }
        }
    }
    Kept k;
    k.tag.assign(kept.begin(), kept.begin() + 4);
    if (k.tag == "WIIB" && kept.size() >= 16) {
        const u32 a = Be32(kept.data() + 4), b = Be32(kept.data() + 8), c = Be32(kept.data() + 12);
        if (16ull + a + b + c <= kept.size()) {
            const auto from = kept.begin() + 16;
            k.icon.assign(from, from + a);
            k.banner.assign(from + a, from + a + b);
            k.sound.assign(from + a + b, from + a + b + c);
            return k;
        }
        k.tag = "NONE";
        const std::string why = _("its kept banner is damaged");
        k.why.assign(why.begin(), why.end());
        return k;
    }
    (k.tag == "GCBN" ? k.icon : k.why).assign(kept.begin() + 4, kept.end());
    return k;
}

} // namespace

std::shared_ptr<Flow::AnimatedIcon> DiscIcon(const std::string& card_path, const std::string& cache, std::string& why) {
    if (Ctr::IsCtrFile(card_path)) {
        return Ctr::Icon(card_path, cache, why); // (a 3DS game's: its SMDH icon)
    }
    Kept k = ReadKept(card_path, cache);
    if (k.tag == "WIIB") {
        return WiiLayout(k.icon, 128, why);
    }
    if (k.tag == "GCBN") {
        return CubeIcon(k.icon, why);
    }
    why.assign(k.why.begin(), k.why.end());
    return nullptr;
}

namespace {
// A banner's sound, read: BNS (the Wii's own: the DSP's ADPCM, one or two channels), or 16-bit PCM in a WAV or an AIFF.
bool DecodeBns(const Bytes& b, std::vector<std::int16_t>& stereo, int& rate, long long& loop_from, std::string& why) {
    const std::size_t size = b.size();
    if (size < 0x20 || std::memcmp(b.data(), "BNS ", 4) != 0) {
        why = _("its sound isn't BNS");
        return false;
    }
    const u32 info = Be32(b.data() + 0x10), data = Be32(b.data() + 0x18);
    if (static_cast<u64>(info) + 8 + 0x20 > size || static_cast<u64>(data) + 8 > size || std::memcmp(b.data() + info, "INFO", 4) != 0 ||
        std::memcmp(b.data() + data, "DATA", 4) != 0) {
        why = _("its sound is damaged");
        return false;
    }
    const u8* in = b.data() + info + 8;
    const std::size_t in_size = size - info - 8;
    const u8* pcm = b.data() + data + 8;
    const std::size_t pcm_size = std::min<std::size_t>(Be32(b.data() + data + 4) > 8 ? Be32(b.data() + data + 4) - 8 : 0, size - data - 8);
    const int codec = in[0], loops = in[1], channels = in[2];
    rate = (in[4] << 8) | in[5];
    const u32 loop_start = Be32(in + 8), samples = Be32(in + 12), list = Be32(in + 16);
    if (codec != 0 || channels < 1 || channels > 2 || rate < 8000 || rate > 96000 || samples == 0 || samples > 60u * 96000u) {
        why = _("its sound is of a kind not read");
        return false;
    }
    std::vector<std::int16_t> ch[2];
    for (int c = 0; c < channels; ++c) {
        if (static_cast<u64>(list) + 4u * c + 4 > in_size) {
            why = _("its sound is damaged");
            return false;
        }
        const u32 at = Be32(in + list + 4 * c);
        if (static_cast<u64>(at) + 8 > in_size) {
            why = _("its sound is damaged");
            return false;
        }
        const u32 from = Be32(in + at), coefs_at = Be32(in + at + 4);
        if (static_cast<u64>(coefs_at) + 0x2E > in_size) {
            why = _("its sound is damaged");
            return false;
        }
        std::int16_t coef[16];
        for (int k = 0; k < 16; ++k) {
            coef[k] = static_cast<std::int16_t>(Be16(in + coefs_at + 2 * k));
        }
        int h1 = static_cast<std::int16_t>(Be16(in + coefs_at + 0x24)), h2 = static_cast<std::int16_t>(Be16(in + coefs_at + 0x26));
        std::vector<std::int16_t>& out = ch[c];
        out.reserve(samples);
        for (std::size_t frame = from; out.size() < samples && frame + 8 <= pcm_size; frame += 8) {
            const u8 ps = pcm[frame];
            const int c1 = coef[((ps >> 4) & 7) * 2], c2 = coef[((ps >> 4) & 7) * 2 + 1], scale = 1 << (ps & 0xF);
            for (int n = 0; n < 14 && out.size() < samples; ++n) {
                const u8 byte = pcm[frame + 1 + n / 2];
                int nib = n & 1 ? byte & 0xF : byte >> 4;
                nib = nib >= 8 ? nib - 16 : nib;
                const int s = std::clamp(((nib * scale) * 2048 + 1024 + c1 * h1 + c2 * h2) >> 11, -32768, 32767);
                h2 = h1, h1 = s;
                out.push_back(static_cast<std::int16_t>(s));
            }
        }
    }
    const std::size_t n = channels == 2 ? std::min(ch[0].size(), ch[1].size()) : ch[0].size();
    if (n == 0) {
        why = _("its sound is empty");
        return false;
    }
    stereo.resize(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        stereo[i * 2] = ch[0][i];
        stereo[i * 2 + 1] = ch[channels == 2 ? 1 : 0][i];
    }
    loop_from = loops && loop_start < n ? static_cast<long long>(loop_start) : -1;
    return true;
}

bool DecodeWav(const Bytes& b, std::vector<std::int16_t>& stereo, int& rate, long long& loop_from, std::string& why) {
    const bool aiff = b.size() >= 12 && std::memcmp(b.data(), "FORM", 4) == 0 && std::memcmp(b.data() + 8, "AIFF", 4) == 0;
    if (!aiff && (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) != 0 || std::memcmp(b.data() + 8, "WAVE", 4) != 0)) {
        why = _("its sound is of a kind not read");
        return false;
    }
    const auto le32 = [&](std::size_t at) { return static_cast<u32>(b[at] | b[at + 1] << 8 | b[at + 2] << 16 | static_cast<u32>(b[at + 3]) << 24); };
    const auto le16 = [&](std::size_t at) { return static_cast<u32>(b[at] | b[at + 1] << 8); };
    int channels = 0, bits = 0;
    const u8* samples = nullptr;
    std::size_t count = 0;
    for (std::size_t at = 12; at + 8 <= b.size();) {
        const u32 len = aiff ? Be32(b.data() + at + 4) : le32(at + 4);
        const std::size_t body = at + 8;
        if (static_cast<u64>(body) + len > b.size()) {
            break;
        }
        if (!aiff && std::memcmp(b.data() + at, "fmt ", 4) == 0 && len >= 16) {
            if (le16(body) != 1) {
                why = _("its sound is a WAV of a kind not read");
                return false;
            }
            channels = static_cast<int>(le16(body + 2)), rate = static_cast<int>(le32(body + 4)), bits = static_cast<int>(le16(body + 14));
        } else if (!aiff && std::memcmp(b.data() + at, "data", 4) == 0) {
            samples = b.data() + body, count = len;
        } else if (aiff && std::memcmp(b.data() + at, "COMM", 4) == 0 && len >= 18) {
            channels = Be16(b.data() + body), bits = Be16(b.data() + body + 6);
            // (its rate: an 80-bit float, of which the exponent and the top of the mantissa are enough)
            const int exp = (Be16(b.data() + body + 8) & 0x7FFF) - 16383;
            const u32 mant = Be32(b.data() + body + 10);
            rate = exp >= 0 && exp < 32 ? static_cast<int>(mant >> (31 - exp)) : 0;
        } else if (aiff && std::memcmp(b.data() + at, "SSND", 4) == 0 && len >= 8) {
            samples = b.data() + body + 8 + Be32(b.data() + body), count = len - 8;
        }
        at = body + len + (len & 1);
    }
    if (!samples || bits != 16 || channels < 1 || channels > 2 || rate < 8000 || rate > 96000) {
        why = _("its sound is of a kind not read");
        return false;
    }
    const std::size_t n = std::min<std::size_t>(count / (2 * channels), 60u * 96000u);
    stereo.resize(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        for (int c = 0; c < 2; ++c) {
            const std::size_t at = (i * channels + (channels == 2 ? c : 0)) * 2;
            stereo[i * 2 + c] = static_cast<std::int16_t>(aiff ? (samples[at] << 8 | samples[at + 1]) : (samples[at] | samples[at + 1] << 8));
        }
    }
    loop_from = -1;
    return n > 0;
}
} // namespace

bool DiscSound(const std::string& card_path, const std::string& cache, std::vector<std::int16_t>& stereo, int& rate,
               long long& loop_from, std::string& why) {
    if (Ctr::IsCtrFile(card_path)) {
        return Ctr::Jingle(card_path, cache, stereo, rate, loop_from, why); // (a 3DS game's jingle)
    }
    Kept k = ReadKept(card_path, cache);
    if (k.tag != "WIIB" || k.sound.size() < 16) {
        why = k.tag == "WIIB" ? _("its banner has no sound") : std::string(k.why.begin(), k.why.end());
        return false;
    }
    const Bytes body = Unwrap(k.sound);
    if (body.size() >= 4 && std::memcmp(body.data(), "BNS ", 4) == 0) {
        return DecodeBns(body, stereo, rate, loop_from, why);
    }
    return DecodeWav(body, stereo, rate, loop_from, why);
}

std::shared_ptr<Moving> DiscBanner(const std::string& card_path, const std::string& cache, int width, std::string& why) {
    if (Ctr::IsCtrFile(card_path)) {
        return Ctr::BannerOf(card_path, cache, width, why); // (a 3DS game's 3D banner)
    }
    Kept k = ReadKept(card_path, cache);
    if (k.tag == "WIIB" && !k.banner.empty()) {
        return WiiLayout(k.banner, width, why, true);
    }
    if (k.tag == "NONE") {
        why.assign(k.why.begin(), k.why.end());
    } else {
        why = k.tag == "GCBN" ? _("a GameCube disc's banner is its icon") : _("its banner has no banner.bin");
    }
    return nullptr;
}

bool DiscIcon(const std::string& card_path, std::vector<std::uint32_t>& px, int& side, std::string& why) {
    const std::shared_ptr<Flow::AnimatedIcon> icon = DiscIcon(card_path, {}, why);
    if (!icon) {
        return false;
    }
    icon->Draw(0, px, side);
    return true;
}

} // namespace Banner
