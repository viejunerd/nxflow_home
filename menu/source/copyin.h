// SPDX-License-Identifier: GPL-2.0-or-later

// A game copied from a PC (or a Mac) that serves its games (pc_switch.cpp, the companion's "Serve games") to the SD card: its file
// with its update and DLC, or its game folder. On a thread of its own; Look() says how far it is.
//
// All is written under a hidden folder first (`stage`, beside where it goes), read back and compared with what came, and only then
// moved to its place: a copy canceled or cut short leaves nothing that looks like a game. A card of the FAT32 kind takes no file of
// 4 GB or more: there (`cut`) a larger one is written in parts as it comes, "Game.nsp.001", "Game.nsp.002"... (a game folder's
// romfs.bin as the folder romfs.bin/00, 01...), which the menu and the game loader read as the one file.
//
// A connection that breaks is made again, and the copy goes on from where it was.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "nup.h"

namespace CopyIn {

/// Where it is read from: one connection, used by this work's thread alone while it runs.
struct Entry {
    std::string name;
    bool folder{};
    std::uint64_t size{};
};
struct Source {
    std::function<bool(std::string& why)> connect; // (called again when the connection broke)
    Nup::OpenFn open;                              // (a path there: its size, and what reads it)
    std::function<bool(const std::string& path, std::vector<Entry>& out)> list; // (false: it couldn't be read)
    std::function<void()> close;
};

struct Job {
    struct File {
        std::string from; // A path there.
        std::string name; // Its name on the card.
        std::uint64_t size{};
    };
    std::vector<File> files;
    std::string tree;  // In place of files: a folder there, copied whole (a game folder).
    std::string stage; // The hidden folder it is written in, on the same card (as the C library takes it). Emptied first.
    std::string into;  // as_folder: the folder made of it (not there yet); else the folder the files are put in.
    bool as_folder{};
    bool cut{};             // No file of 4 GB or more: in parts.
    std::uint64_t part{};   // (a part's size, for the tests; 0: Parts::kPartSize's)
    unsigned wait_ms{2000}; // (between two tries of a broken connection)
};

struct Progress {
    bool running{}, finished{};
    bool checking{};
    std::uint64_t copied{}, bytes{}; // Of the game's own.
    std::uint64_t done{}, total{};   // Of the work: each byte written, then read back.
    int again{};                     // The try of a broken connection now under way; 0 when it is whole.
    std::string name;                // The file being copied.
    std::string error;               // Why it stopped ("canceled" when asked to).
};

bool Start(Job job, Source source, std::string& error);
Progress Look();
void Cancel();
/// Once it has finished: its thread is let go, and Look() is empty again.
void Clear();

/// What a copy cut short (the console turned off) left in its hidden folder, deleted.
void Clean(const std::string& stage);

/// A file's name there, made fit for the card (letters it may refuse left out, its ending kept). `id`: its title id in 16 digits,
/// put in the name when the name is too long to be kept whole (what tells a game from its update and DLC).
std::string CardName(const std::string& name, const std::string& id);

} // namespace CopyIn
