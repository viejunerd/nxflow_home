// SPDX-License-Identifier: GPL-2.0-or-later
//
// NSZ files (and XCZ), an NSP's NCAs kept in Zstandard: whether a game can be read straight from one, and one that can't written
// again so that it can. The nsz tool keeps them in blocks, any of which is unpacked by itself, or solid, one stream each NCA
// (what it does with an NSP unless told otherwise), of which no place can be read without unpacking all before it. The solid one is
// written again as an NSZ in blocks, which the same tool reads as well. ../../loader/runtime/nsz.h has the format.
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace NszBlocks {

/// Reads the container: false when not all of it could be.
using ReadFn = std::function<bool(std::uint64_t at, void* to, std::size_t size)>;

/// "Game.nsz", "Game.xcz", or a part of one ("Game.nsz.001").
inline bool Named(const std::string& path) {
    std::string name = path.substr(path.rfind('/') + 1);
    for (char& c : name) {
        c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    }
    for (const char* end : {".nsz", ".xcz"}) {
        const std::size_t at = name.rfind(end);
        if (at != std::string::npos && at && (at + 4 == name.size() || name[at + 4] == '.' || name[at + 4] == '#')) {
            return true;
        }
    }
    return false;
}

/// Whether a game can be read from it as it is: every NCA it keeps compressed is in blocks. False, with `error`, for one that can't
/// be read at all. bytes: what its solid NCAs are unpacked (0: none to write again); card: it is a game card's (XCZ).
bool Look(const ReadFn& read, std::uint64_t& bytes, bool& card, std::string& error);

/// An NSZ written again in blocks, then all of what was written read back and compared. Into files of `part` bytes, the last one
/// shorter (0: one file, however large); name: each one's path, from 0, as fopen takes it; written: how many there are. `step` is
/// told the bytes done, of twice `bytes`, and says whether to go on. False, with `error` ("canceled"), and nothing left of them, when
/// it isn't whole.
bool Write(const ReadFn& read, const std::function<std::string(int k)>& name, std::uint64_t part, int& written, const std::function<bool(std::uint64_t done)>& step, std::string& error);

} // namespace NszBlocks
