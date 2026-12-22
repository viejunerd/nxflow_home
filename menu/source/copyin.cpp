// SPDX-License-Identifier: GPL-2.0-or-later
#include "copyin.h"

#include <dirent.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#include "library.h"
#include "parts.h"

#include "lang.h" // (last: its _() is a macro)

namespace CopyIn {
namespace {

using u64 = std::uint64_t;

constexpr std::size_t kChunk = 1 << 20;
constexpr u64 kSpare = 64ull << 20; // (room left on the card besides the game)
constexpr int kTries = 20;          // (of a broken connection, one after another)
constexpr int kDeepest = 16;
constexpr std::size_t kMostFiles = 20000;

std::mutex g_mutex;
Progress g_progress; // (under g_mutex; its counts are the atomics)
std::atomic<u64> g_copied{0}, g_done{0};
std::atomic<bool> g_cancel{false};
std::thread g_thread;

template <typename F>
void Tell(F&& change) {
    std::lock_guard lock{g_mutex};
    change(g_progress);
}

/// What a chunk of a file adds to its sum: only to tell that what is read back from the card is what was written.
u64 Sum(u64 sum, const unsigned char* bytes, std::size_t size) {
    while (size) {
        u64 word = 0;
        const std::size_t n = std::min<std::size_t>(size, 8);
        std::memcpy(&word, bytes, n);
        sum = (sum ^ word) * 0x9E3779B97F4A7C15ull;
        sum ^= sum >> 32;
        bytes += n, size -= n;
    }
    return sum;
}

std::string Why() {
    return errno ? std::string{" ("} + std::strerror(errno) + ")" : std::string{};
}

bool MakeAll(const std::string& folder) {
    struct stat st;
    if (stat(folder.c_str(), &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    const std::size_t slash = folder.rfind('/');
    if (slash != std::string::npos && slash > 0 && folder[slash - 1] != ':') {
        MakeAll(folder.substr(0, slash));
    }
    return mkdir(folder.c_str(), 0777) == 0;
}

struct Copier {
    Job job;
    Source source;
    std::string error;
    std::vector<unsigned char> buffer = std::vector<unsigned char>(kChunk);
    std::vector<std::string> made; // (files job: names in the stage, to be moved)

    bool Fail(const std::string& why) {
        if (error.empty()) {
            error = g_cancel ? "canceled" : why;
        }
        return false;
    }

    /// The connection made again, after a wait. False: given up, or canceled.
    bool Again(int tried, std::string& why) {
        Tell([&](Progress& p) { p.again = tried; });
        for (unsigned waited = 0; waited < job.wait_ms && !g_cancel; waited += 100) {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::min(100u, job.wait_ms)));
        }
        return !g_cancel && source.connect(why);
    }

    /// A file there opened, over a connection made again as often as it takes.
    Nup::ReadFn Open(const std::string& from, u64& size) {
        std::string why;
        for (int tried = 0; tried <= kTries && !g_cancel; ++tried) {
            if (tried && !Again(tried, why)) {
                continue;
            }
            if (Nup::ReadFn read = source.open(from, size)) {
                Tell([](Progress& p) { p.again = 0; });
                return read;
            }
        }
        Fail(from.substr(from.rfind('/') + 1) + _(" can't be read from the PC") + (why.empty() ? "" : ": " + why));
        return {};
    }

    bool Read(Nup::ReadFn& read, const std::string& from, u64 size, u64 at, std::size_t n) {
        std::string why;
        for (int tried = 0; tried <= kTries && !g_cancel; ++tried) {
            // (broken: opened again, on a new connection, and this piece asked for once more)
            if (tried) {
                u64 now = 0;
                if (!Again(tried, why) || !(read = source.open(from, now))) {
                    continue;
                }
                if (now != size) {
                    return Fail(_("the file changed on the PC while it was copied"));
                }
            }
            if (read && read(at, buffer.data(), n)) {
                if (tried) {
                    Tell([](Progress& p) { p.again = 0; });
                }
                return true;
            }
        }
        return Fail(_("the connection to the PC broke") + (why.empty() ? std::string{} : ": " + why));
    }

    /// One file of the card, of `size` bytes from `start` of the file there: written, then read back.
    bool Part(Nup::ReadFn& read, const std::string& from, u64 whole, u64 start, u64 size, const std::string& to) {
        errno = 0;
        std::FILE* out = std::fopen(to.c_str(), "wb");
        if (!out) {
            return Fail(to.substr(to.rfind('/') + 1) + _(" can't be written") + Why());
        }
        std::setvbuf(out, nullptr, _IONBF, 0);
        u64 wrote = 0;
        bool ok = true;
        for (u64 at = 0; ok && at < size;) {
            const std::size_t n = static_cast<std::size_t>(std::min<u64>(kChunk, size - at));
            ok = Read(read, from, whole, start + at, n);
            if (!ok) {
                break;
            }
            errno = 0;
            if (std::fwrite(buffer.data(), 1, n, out) != n) {
                ok = Fail(_("the card didn't take what was written") + Why());
                break;
            }
            wrote = Sum(wrote, buffer.data(), n);
            at += n, g_copied += n, g_done += n;
        }
        errno = 0;
        if (std::fclose(out) != 0 && ok) {
            ok = Fail(_("the card didn't take what was written") + Why());
        }
        if (!ok) {
            return false;
        }
        Tell([](Progress& p) { p.checking = true; });
        std::FILE* in = std::fopen(to.c_str(), "rb");
        u64 has = 0;
        ok = in != nullptr;
        if (in) {
            std::setvbuf(in, nullptr, _IONBF, 0);
            for (u64 at = 0; ok && at < size && !g_cancel;) {
                const std::size_t n = static_cast<std::size_t>(std::min<u64>(kChunk, size - at));
                ok = std::fread(buffer.data(), 1, n, in) == n;
                has = Sum(has, buffer.data(), ok ? n : 0);
                at += n, g_done += n;
            }
            ok = ok && (g_cancel || std::fgetc(in) == EOF);
            std::fclose(in);
        }
        Tell([](Progress& p) { p.checking = false; });
        if (g_cancel) {
            return Fail("canceled");
        }
        return (ok && has == wrote) || Fail(_("what the card has isn't what was written: the card may be failing"));
    }

    /// A file there to the stage: `name`, a path in it. nameless: its parts are a folder of its name with 00, 01...
    bool One(const std::string& from, const std::string& name, u64 expected, bool nameless) {
        Tell([&](Progress& p) { p.name = name; });
        u64 size = 0;
        Nup::ReadFn read = Open(from, size);
        if (!read) {
            return false;
        }
        if (size != expected) {
            return Fail(_("the file changed on the PC while it was copied"));
        }
        const u64 part = job.part ? job.part : Parts::kPartSize;
        if (!job.cut || size <= part) {
            made.push_back(name);
            return Part(read, from, size, 0, size, job.stage + "/" + name);
        }
        if (nameless && !MakeAll(job.stage + "/" + name)) {
            return Fail(name + _(" can't be written") + Why());
        }
        int number = nameless ? 0 : 1;
        for (u64 at = 0; at < size; at += part, ++number) {
            if (number > 99) {
                return Fail(_("the file is too large to be cut in parts"));
            }
            char end[16];
            std::snprintf(end, sizeof end, nameless ? "/%02d" : ".%03d", number);
            made.push_back(name + end);
            if (!Part(read, from, size, at, std::min(part, size - at), job.stage + "/" + name + end)) {
                return false;
            }
        }
        return true;
    }

    /// The files of the folder there, each by its path in it.
    bool Walk(const std::string& below, int depth) {
        if (depth > kDeepest) {
            return Fail(_("the folder on the PC has too many folders within folders"));
        }
        std::vector<Entry> list;
        std::string why;
        bool whole = source.list(job.tree + below, list);
        for (int tried = 1; !whole && tried <= kTries && !g_cancel; ++tried) {
            whole = Again(tried, why) && source.list(job.tree + below, list);
        }
        if (!whole || g_cancel) { // (never taken for an empty one: the copy would lack files)
            return Fail(_("the folder can't be read from the PC") + (why.empty() ? std::string{} : ": " + why));
        }
        Tell([](Progress& p) { p.again = 0; });
        for (const Entry& e : list) {
            // (names come from another machine: none may lead out of the folder)
            if (e.name.empty() || e.name[0] == '.' || e.name.find_first_of("/\\:") != std::string::npos) {
                continue;
            }
            const std::string at = below + "/" + e.name;
            if (e.folder) {
                if (!Walk(at, depth + 1)) {
                    return false;
                }
            } else if (job.files.size() >= kMostFiles) {
                return Fail(_("the folder on the PC has too many files"));
            } else {
                job.files.push_back({job.tree + at, at.substr(1), e.size});
            }
        }
        return true;
    }

    bool Move() {
        errno = 0;
        if (job.as_folder) {
            return std::rename(job.stage.c_str(), job.into.c_str()) == 0 || Fail(_("it can't be put in its place") + Why());
        }
        if (!MakeAll(job.into)) {
            return Fail(job.into + _(" can't be written") + Why());
        }
        for (std::size_t k = 0; k < made.size(); ++k) {
            const std::string to = job.into + "/" + made[k];
            struct stat st;
            const bool taken = stat(to.c_str(), &st) == 0; // (never one that is there written over)
            errno = taken ? EEXIST : 0;
            if (taken || std::rename((job.stage + "/" + made[k]).c_str(), to.c_str()) != 0) {
                Fail(made[k] + _(" can't be put in its place") + Why());
                for (std::size_t n = 0; n < k; ++n) {
                    std::remove((job.into + "/" + made[n]).c_str());
                }
                return false;
            }
        }
        return true;
    }

    bool Run() {
        Clean(job.stage);
        errno = 0;
        if (!MakeAll(job.stage)) {
            return Fail(job.stage + _(" can't be written") + Why());
        }
        std::string why;
        if (!source.connect(why)) {
            return Fail(why);
        }
        if (!job.tree.empty() && !Walk("", 0)) {
            return false;
        }
        u64 bytes = 0;
        for (const Job::File& f : job.files) {
            bytes += f.size;
        }
        if (job.files.empty() || !bytes) {
            return Fail(_("nothing to copy was found on the PC"));
        }
        Tell([&](Progress& p) { p.bytes = bytes, p.total = 2 * bytes; });
        struct statvfs room;
        if (statvfs(job.stage.c_str(), &room) == 0) {
            const u64 free = static_cast<u64>(room.f_bavail) * room.f_frsize;
            if (free && free < bytes + kSpare) {
                return Fail(std::to_string((bytes + kSpare) >> 20) + _(" MB must be free on the card (") + std::to_string(free >> 20) + _(" MB are)"));
            }
        }
        for (const Job::File& f : job.files) {
            const std::size_t slash = f.name.rfind('/');
            if (slash != std::string::npos && !MakeAll(job.stage + "/" + f.name.substr(0, slash))) {
                return Fail(f.name + _(" can't be written") + Why());
            }
            if (!One(f.from, f.name, f.size, !job.tree.empty())) {
                return false;
            }
        }
        return !g_cancel ? Move() : Fail("canceled");
    }
};

void Work(Job job, Source source) {
    Copier copier{std::move(job), std::move(source), {}};
    const bool ok = copier.Run();
    copier.source.close();
    Clean(copier.job.stage);
    Tell([&](Progress& p) {
        p.running = false;
        p.finished = true;
        p.error = ok ? std::string{} : copier.error;
    });
}

} // namespace

bool Start(Job job, Source source, std::string& error) {
    std::lock_guard lock{g_mutex};
    if (g_progress.running || g_thread.joinable()) {
        error = _("another copy is under way");
        return false;
    }
    g_progress = Progress{};
    g_progress.running = true;
    g_cancel = false;
    g_copied = g_done = 0;
    g_thread = std::thread{Work, std::move(job), std::move(source)};
    return true;
}

Progress Look() {
    std::lock_guard lock{g_mutex};
    Progress p = g_progress;
    p.copied = g_copied;
    p.done = g_done;
    return p;
}

void Cancel() {
    g_cancel = true;
}

void Clear() {
    {
        std::lock_guard lock{g_mutex};
        if (g_progress.running) {
            return;
        }
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    std::lock_guard lock{g_mutex};
    g_progress = Progress{};
}

void Clean(const std::string& stage) {
    std::vector<std::string> inside;
    if (DIR* dir = opendir(stage.c_str())) {
        while (const dirent* e = readdir(dir)) {
            if (std::strcmp(e->d_name, ".") != 0 && std::strcmp(e->d_name, "..") != 0) {
                inside.push_back(stage + "/" + e->d_name);
            }
        }
        closedir(dir);
    } else {
        return;
    }
    for (const std::string& path : inside) {
        struct stat st;
        if (stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            Clean(path);
        } else {
            std::remove(path.c_str());
        }
    }
    rmdir(stage.c_str());
}

std::string CardName(const std::string& name, const std::string& id) {
    const std::size_t dot = name.rfind('.');
    const std::string end = dot == std::string::npos ? std::string{} : name.substr(dot);
    std::string stem = Flow::FolderNameFor(dot == std::string::npos ? name : name.substr(0, dot), "");
    if (stem.empty() || stem.size() >= 80) { // (FolderNameFor's most: what came after, the id often, was left out)
        stem = stem.substr(0, 50);
        while (!stem.empty() && stem.back() == ' ') {
            stem.pop_back();
        }
        stem += (stem.empty() ? "" : " ") + (id.empty() ? std::string{stem.empty() ? "game" : ""} : "[" + id + "]");
        while (!stem.empty() && stem.back() == ' ') {
            stem.pop_back();
        }
    }
    return stem + end;
}

} // namespace CopyIn
