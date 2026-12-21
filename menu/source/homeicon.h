// SPDX-License-Identifier: GPL-2.0-or-later
//
// A game's icon for the HOME menu: a small program of its own on the card, with the game's name and icon, that opens
// nx2-flow and has it start that game (menu/homeicon is the program; a copy with the game's id in it is written here).
//
// It is a homebrew program as any other: the homebrew menu starts it. The HOME menu title made of it is made and installed
// by another program, nx2-home (menu/homeput: SeedSwap with that added), which is in this one and is started from here. It
// shows what it is about to do, asks, and comes back.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "library.h"

namespace Flow::HomeIcon {

/// Where the programs go: one level under /switch/, as forwarder tools look no deeper, and no space in any name, as they take
/// none. Left out of the shelf (ScanHomebrew): the games are on it already.
inline constexpr const char* kFolder = "/switch/nx2-icons";

/// This build has the program in it (the console's: not the PC preview).
bool Available();
/// Whether a game can have one: a game with an id of its own.
bool Fits(const Game& game);
/// The game's program, as a path of the card.
std::string PathOf(const Game& game);

/// The program for a game, whole: `base` (menu/homeicon's NRO) with `game`'s id in it, and its name, publisher, version and
/// `icon` (a JPEG; empty: none) in place of its own. Empty, with why, when it can't be made.
std::vector<std::uint8_t> Make(const std::vector<std::uint8_t>& base, const Game& game, const std::vector<std::uint8_t>& icon,
                               std::string& why);
/// Makes it and writes it on the card, over an earlier one. `had_icon`: whether the game's icon was there to put in it.
bool Create(const Game& game, bool& had_icon, std::string& why);

/// Where a game was when its icon was made or last opened (0 the SD card, 1 a USB drive, 2 a PC; -1 not known): its icon looks
/// there first, whatever the shelf's own source is. Kept beside its program, as <title id>.from.
int WhereIs(const std::string& id);
void SetWhere(const std::string& id, int where);

/// The place its icon on HOME shows (the same numbers; 3: none drawn; -1: not known, an icon made before places were drawn),
/// as nx2-home wrote it in <title id>.badge when it put the icon there.
int BadgeOf(const std::string& id);
/// A place's name, as said to the player.
const char* PlaceName(int where);

/// An icon on HOME whose game has moved since: its picture shows the old place.
struct Moved {
    std::string id, name;
    int from{}, to{};
};
/// Those not put off by Later.
std::vector<Moved> MovedGames();
/// Not asked again about these, until their games move once more.
void Later(const std::vector<Moved>& moved);

/// The look of the place drawn on the icons now (nx2-home's BADGE_LOOK): 2, smaller and see-through, since 0.9.1-home.5.
inline constexpr int kBadgeLook = 2;
/// The icons on HOME with a place drawn in an older look (their .badge says no "look=", or an older one): their ids. None once
/// LookLater was said for this look.
std::vector<std::string> OldLook();
/// Not asked again about the icons' older look, until there is a newer one.
void LookLater();

/// The program that puts them on the HOME menu, written on the card when it isn't there or is another build's.
inline constexpr const char* kInstaller = "/nx2-flow/nx2-home.nro";
bool WriteInstaller(std::string& why);
/// Its arguments: the games it is to put there (none: it only lists those made), and `menu`, the program to come back to.
/// `badges`: whether the icons show where their games are.
std::string InstallerArgs(const std::vector<std::string>& ids, const std::string& menu, bool badges = true);

/// The game an argument of this menu asks to start ("start=<id>"): its id, lower case; empty when it isn't that.
std::string Asked(const std::string& argument);

} // namespace Flow::HomeIcon
