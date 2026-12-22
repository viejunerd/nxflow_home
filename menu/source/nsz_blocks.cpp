// SPDX-License-Identifier: GPL-2.0-or-later
//
// An NSZ's solid NCAs written again in blocks (nsz_blocks.h).

#include "nsz_blocks.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "zstd.h"
#ifndef XXH_NAMESPACE
#define XXH_NAMESPACE ZSTD_ // (zstd's own copy, as it is built)
#endif
#define XXH_STATIC_LINKING_ONLY
#include "common/xxhash.h"

namespace {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
#define NSZ_PLAIN_ONLY
#include "../../loader/runtime/nsz.h"
} // namespace

#include "lang.h" // (last: its _() is a macro)

namespace NszBlocks {
namespace {

// The blocks written: small enough for a game's scattered reads (each unpacks a whole one), large enough to pack well.
constexpr u32 kBits = 18, kBlockSize = 1u << kBits;
constexpr int kLevel = 3;
constexpr u32 kCacheRoom = 2u << 20;

struct Entry {
    std::string name;
    u64 at{}, size{};
    std::size_t row{}; // (its row's place in the header)
};

std::string Lower(std::string s) {
    for (char& c : s) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    }
    return s;
}

bool Compressed(const std::string& name) {
    return name.size() > 4 && Lower(name.substr(name.size() - 4)) == ".ncz";
}

/// A PFS0's files, or an HFS0's; head: its header, whole, as it is.
bool List(const ReadFn& read, u64 base, bool hfs, std::vector<Entry>& out, std::vector<u8>& head) {
    head.resize(16);
    if (!read(base, head.data(), 16) || std::memcmp(head.data(), hfs ? "HFS0" : "PFS0", 4) != 0) {
        return false;
    }
    const u32 n = nsz_u32(head.data() + 4), names = nsz_u32(head.data() + 8);
    const std::size_t row = hfs ? 0x40 : 24;
    if (n > 4096 || names > (1u << 20)) {
        return false;
    }
    head.resize(16 + n * row + names);
    if (!read(base + 16, head.data() + 16, head.size() - 16)) {
        return false;
    }
    for (u32 k = 0; k < n; ++k) {
        const std::size_t at = 16 + k * row, name = 16 + n * row + nsz_u32(head.data() + at + 16);
        if (name >= head.size()) {
            return false;
        }
        const char* text = reinterpret_cast<const char*>(head.data() + name);
        out.push_back({std::string{text, strnlen(text, head.size() - name)}, base + head.size() + nsz_u64(head.data() + at),
                       nsz_u64(head.data() + at + 8), at});
    }
    return true;
}

int ReadFor(void* ctx, u64 at, void* to, u64 size) {
    return (*static_cast<const ReadFn*>(ctx))(at, to, static_cast<std::size_t>(size)) ? 0 : -1;
}

/// An NCZ, closed as it goes.
struct Open {
    Ncz z{};
    ~Open() { nsz_close(&z); }
    bool At(const ReadFn& read, const Entry& e) { return nsz_open(&z, ReadFor, const_cast<ReadFn*>(&read), e.at, e.size) == 0; }
};
struct Cache {
    NszCache c{};
    ~Cache() { nsz_cache_free(&c); }
};
struct FileCloser {
    void operator()(std::FILE* f) const { std::fclose(f); }
};
using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

void Le32(u8* p, u32 v) {
    for (int k = 0; k < 4; ++k) {
        p[k] = static_cast<u8>(v >> (8 * k));
    }
}
void Le64(u8* p, u64 v) {
    Le32(p, static_cast<u32>(v));
    Le32(p + 4, static_cast<u32>(v >> 32));
}

/// What is written: one file, or as many of `part` bytes as it takes, as the one they are.
class Store {
public:
    static constexpr std::size_t kMost = 64; // (nupparts.h's)
    Store(const std::function<std::string(int k)>& naming, u64 size) : name{naming}, part{size} {}
    int Count() const { return static_cast<int>(files.size()); }
    /// At its end, or, `at` given, over what is there already.
    bool Put(const void* data, std::size_t n) { return Do(size, const_cast<void*>(data), n, true) && (size += n, true); }
    bool PutAt(u64 at, const void* data, std::size_t n) { return at + n <= size && Do(at, const_cast<void*>(data), n, true); }
    bool ReadAt(u64 at, void* to, std::size_t n) { return at <= size && n <= size - at && Do(at, to, n, false); }
    /// All of it on the card, and open again to be read.
    bool Reopen() {
        bool ok = true;
        for (std::size_t k = 0; k < files.size(); ++k) {
            ok = std::fclose(files[k].release()) == 0 && ok;
            files[k].reset(std::fopen(name(static_cast<int>(k)).c_str(), "rb"));
            ok = files[k] && ok;
        }
        return ok;
    }
    void Remove() {
        for (std::size_t k = 0; k < files.size(); ++k) {
            files[k].reset();
            std::remove(name(static_cast<int>(k)).c_str());
        }
        files.clear();
    }
    u64 size{};

private:
    bool Do(u64 at, void* data, std::size_t n, bool write) {
        u8* p = static_cast<u8*>(data);
        while (n) {
            const std::size_t k = part ? static_cast<std::size_t>(at / part) : 0;
            const u64 in = part ? at % part : at;
            const std::size_t take = part ? static_cast<std::size_t>(std::min<u64>(n, part - in)) : n;
            if (k == files.size() && write && k < kMost) {
                std::FILE* made = std::fopen(name(static_cast<int>(k)).c_str(), "wb");
                if (!made) {
                    return false;
                }
                std::setvbuf(made, nullptr, _IOFBF, 1 << 18);
                files.emplace_back(made);
                last = k, place = 0;
            }
            if (k >= files.size() || !files[k]) {
                return false;
            }
            std::FILE* f = files[k].get();
            // (a seek only where it is needed: each one empties the file's buffer)
            if ((last != k || place != in || !write) && fseeko(f, static_cast<off_t>(in), SEEK_SET) != 0) {
                return false;
            }
            if ((write ? std::fwrite(p, 1, take, f) : std::fread(p, 1, take, f)) != take) {
                return false;
            }
            last = k, place = in + take;
            at += take, p += take, n -= take;
        }
        return true;
    }
    std::function<std::string(int k)> name;
    u64 part;
    std::vector<FilePtr> files;
    std::size_t last{};
    u64 place{};
};

bool Files(const ReadFn& read, std::vector<Entry>& files, std::vector<u8>& head, bool& card) {
    // (a game card's: its "secure" partition's; some images have the card's 4 KB key area first)
    card = false;
    for (const u64 from : {u64{0}, u64{0x1000}}) {
        u8 magic[4], root[8];
        if (!read(from + 0x100, magic, 4) || std::memcmp(magic, "HEAD", 4) != 0 || !read(from + 0x130, root, 8)) {
            continue;
        }
        card = true;
        std::vector<Entry> parts;
        if (!List(read, from + nsz_u64(root), true, parts, head)) {
            return false;
        }
        for (const Entry& p : parts) {
            if (p.name == "secure") {
                return List(read, p.at, true, files, head);
            }
        }
        return false;
    }
    return List(read, 0, false, files, head);
}

} // namespace

bool Look(const ReadFn& read, std::uint64_t& bytes, bool& card, std::string& error) {
    std::vector<Entry> files;
    std::vector<u8> head;
    bytes = 0;
    if (!Files(read, files, head, card)) {
        error = _("its header can't be read");
        return false;
    }
    for (const Entry& e : files) {
        if (!Compressed(e.name)) {
            continue;
        }
        Open one;
        if (!one.At(read, e)) {
            error = Lang::Fill(_("{file} in it is damaged"), {{"file", e.name}});
            return false;
        }
        if (!nsz_direct(&one.z)) {
            if (one.z.blocks) {
                error = _("its blocks are too large");
                return false;
            }
            bytes += one.z.size;
        }
    }
    return true;
}

bool Write(const ReadFn& read, const std::function<std::string(int k)>& name, std::uint64_t part, int& written_files, const std::function<bool(std::uint64_t done)>& step, std::string& error) {
    std::vector<Entry> files;
    std::vector<u8> head;
    bool card = false;
    if (!Files(read, files, head, card) || card) {
        error = card ? _("a game card's file (XCZ) can't be written again here: compress it in blocks on a computer (nsz -C -B)") : _("its header can't be read");
        return false;
    }
    const char* const full = _("the file couldn't be written (is the card full?)");
    Store store{name, part};
    std::unique_ptr<ZSTD_CCtx, std::size_t (*)(ZSTD_CCtx*)> pack{ZSTD_createCCtx(), ZSTD_freeCCtx};
    std::vector<u8> in(1u << 20), out(ZSTD_compressBound(kBlockSize));
    std::vector<XXH64_hash_t> sums(files.size());
    u64 done = 0;
    const u64& place = store.size;
    const auto fail = [&](const std::string& why) {
        error = why;
        store.Remove();
        return false;
    };
    const auto put = [&](const void* data, std::size_t n) { return store.Put(data, n); };
    if (!pack || !put(head.data(), head.size())) {
        return fail(full);
    }
    // (the files in the header's order, one after the other from its end; their new places and sizes put in it last)
    for (std::size_t k = 0; k < files.size(); ++k) {
        const Entry& e = files[k];
        const u64 began = place;
        Open one;
        const bool ncz = Compressed(e.name);
        if (ncz && !one.At(read, e)) {
            return fail(Lang::Fill(_("{file} in it is damaged"), {{"file", e.name}}));
        }
        if (!ncz || one.z.blocks) {
            for (u64 at = 0; at < e.size;) {
                const std::size_t n = static_cast<std::size_t>(std::min<u64>(in.size(), e.size - at));
                if (!read(e.at + at, in.data(), n)) {
                    return fail(_("the file couldn't be read"));
                }
                if (!put(in.data(), n)) {
                    return fail(full);
                }
                at += n;
                if (!step(done)) {
                    return fail("canceled");
                }
            }
        } else {
            Ncz& z = one.z;
            const u64 total = z.size - NSZ_HEAD;
            const u32 count = static_cast<u32>((total + kBlockSize - 1) >> kBits);
            // its start, and its sections, as they are
            for (u64 at = 0; at < z.body;) {
                const std::size_t n = static_cast<std::size_t>(std::min<u64>(in.size(), z.body - at));
                if (!read(e.at + at, in.data(), n)) {
                    return fail(_("the file couldn't be read"));
                }
                if (!put(in.data(), n)) {
                    return fail(full);
                }
                at += n;
            }
            std::vector<u8> table(24 + 4 * static_cast<std::size_t>(count));
            std::memcpy(table.data(), "NCZBLOCK\x02\x01\x00", 11);
            table[11] = static_cast<u8>(kBits);
            Le32(table.data() + 12, count);
            Le64(table.data() + 16, total);
            const u64 table_at = place;
            if (!put(table.data(), table.size())) {
                return fail(full);
            }
            XXH64_state_t sum;
            XXH64_reset(&sum, 0);
            for (u32 b = 0; b < count; ++b) {
                const std::size_t n = static_cast<std::size_t>(std::min<u64>(kBlockSize, total - (static_cast<u64>(b) << kBits)));
                if (nsz_forward(&z, NSZ_HEAD + (static_cast<u64>(b) << kBits), in.data(), n)) {
                    return fail(Lang::Fill(_("{file} in it is damaged"), {{"file", e.name}}));
                }
                XXH64_update(&sum, in.data(), n);
                const std::size_t kept = ZSTD_compressCCtx(pack.get(), out.data(), out.size(), in.data(), n, kLevel);
                const bool smaller = !ZSTD_isError(kept) && kept < n;
                if (!put(smaller ? out.data() : in.data(), smaller ? kept : n)) {
                    return fail(full);
                }
                Le32(table.data() + 24 + 4 * static_cast<std::size_t>(b), static_cast<u32>(smaller ? kept : n));
                done += n;
                if (!step(done)) {
                    return fail("canceled");
                }
            }
            sums[k] = XXH64_digest(&sum);
            if (!store.PutAt(table_at, table.data(), table.size())) {
                return fail(full);
            }
        }
        Le64(head.data() + e.row, began - head.size());
        Le64(head.data() + e.row + 8, place - began);
    }
    if (!store.PutAt(0, head.data(), head.size()) || !store.Reopen()) {
        return fail(full);
    }
    // Read back, as a game will: the one it came from is deleted after this.
    const ReadFn again = [&](u64 at, void* p, std::size_t n) { return store.ReadAt(at, p, n); };
    std::vector<Entry> written;
    bool same = Files(again, written, head, card) && written.size() == files.size();
    Cache cache;
    for (std::size_t k = 0; same && k < files.size(); ++k) {
        Open was, now;
        if (!Compressed(files[k].name)) {
            same = written[k].size == files[k].size;
            std::vector<u8> other(in.size());
            for (u64 at = 0; same && at < files[k].size;) {
                const std::size_t n = static_cast<std::size_t>(std::min<u64>(in.size(), files[k].size - at));
                same = read(files[k].at + at, in.data(), n) && again(written[k].at + at, other.data(), n) && std::memcmp(in.data(), other.data(), n) == 0;
                at += n;
            }
            continue;
        }
        same = was.At(read, files[k]) && now.At(again, written[k]) && now.z.size == was.z.size && nsz_direct(&now.z) &&
               nsz_cache_fit(&cache.c, &now.z, kCacheRoom) == 0;
        if (!same || was.z.blocks) {
            continue;
        }
        XXH64_state_t sum;
        XXH64_reset(&sum, 0);
        for (u64 at = NSZ_HEAD; same && at < now.z.size;) {
            const std::size_t n = static_cast<std::size_t>(std::min<u64>(kBlockSize, now.z.size - at));
            same = nsz_plain(&now.z, &cache.c, at, in.data(), n) == 0;
            XXH64_update(&sum, in.data(), n);
            at += n, done += n;
            if (!step(done)) {
                return fail("canceled");
            }
        }
        nsz_cache_drop(&cache.c, &now.z);
        same = same && XXH64_digest(&sum) == sums[k];
    }
    if (!same) {
        return fail(_("what was written doesn't read back the same: the original is kept"));
    }
    written_files = store.Count();
    return true;
}

} // namespace NszBlocks
