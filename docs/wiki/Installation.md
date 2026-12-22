# Installation

This page is about the Switch 2. For a Switch 1, see [On a Switch 1 (nxflow)](#on-a-switch-1-nxflow).

## Requirements

- **A Switch 2 that runs kaiHEN.** kaiHEN is not part of nx2-flow. Set it up with kaiHEN's own pages:
  <https://ouncebrew.github.io/kaihensite/>.
- **kaiHEN 20261128.1 or later** to start games through LayeredFS (only needed for 32-bit Switch games, and for a game that fails with
  the game loader), 20261201 or later for their
  saves to stay on the card. With an older kaiHEN, or with its
  LayeredFS turned off, games start with the game loader only (not the 32-bit Switch games). The menu says so when it opens.
- **For the nx2 fork's kaiHEN files** (Whole RomFS with smoother videos and faster starts, games from a USB drive or a PC):
  [SeanHeuc/kaihen 20261208.1](https://github.com/SeanHeuc/kaihen/releases/tag/20261208.1) ([direct download](https://github.com/SeanHeuc/kaihen/releases/download/20261208.1/kaiHEN-20261208.1.zip)), installed whole, then `kaihen-nx2-fork-20261208.1.zip`
  from the [latest release](https://github.com/Olmectron/nx2-flow/releases/latest) over it.
- **An SD card** with room for your games. A game can take several GB.
  - **exFAT** is best. On FAT32, a game folder's `romfs.bin` of 4 GB or more is written as a folder of parts (kaiHEN 20261201 or later; not tried on a FAT32 card yet).
  - On **FAT32**, a NUP file of 4 GB or more can be kept in parts (see below). It then starts with the game loader only.
- **Backups of games you own**, made by yourself.
- **For NSP and XCI files only:** your own console's keys, dumped by yourself (for example with Lockpick_RCM), at
  `/switch/prod.keys`. The menu reads them on the console only; the companion program can also use your own copy on the PC.

## Put it on the card

1. Download `nx2-flow.nro` from the [latest release](https://github.com/viejunerd/nxflow_home/releases/latest).
2. Copy it to `/switch/` on the SD card. The first time it opens it moves itself to its folder and writes the rest. You then have:

   ```
   /switch/nx2-flow/nx2-flow.nro      the menu (what the homebrew menu shows)
   /switch/nx2-flow/nx2-game.nro      the game loader (started by the menu, not by hand)
   /nx2-flow/standin.nso              the service stand-in, for games started through LayeredFS
   /nx2-flow/plugins/                 the plugins, for other programs' games (0.9.0)
   ```

3. Copy your games to `/nx2-flow/games/`. Folders inside it are looked into too, however deep.
4. Put the card back in the console.

The folder `/nx2-flow/games/` is made the first time the menu opens, if it isn't there.

## Start it

1. With kaiHEN running, **hold R** while you start a game from the HOME menu. The homebrew menu opens in place of the game.
   (The first time with a game, the game starts as usual. From the second time on, the homebrew menu opens.)
2. Start **nx2-flow**.
3. The top of the screen says which title the menu was opened over (the "host") and what it has: memory, memory for graphics,
   system resource. A host with little memory is shown in yellow.

The host matters for games started with the game loader, the default way: **open the menu over a Switch 2 game to play Switch 2 games**.
For games started through LayeredFS, see
[Compatibility and LayeredFS](Compatibility-and-LayeredFS.md).

## On a Switch 1 (nxflow)

From 0.9.0 the menu runs on a Switch 1 too. There it is called **nxflow**.

1. You need **Atmosphère**.
2. Unzip `nxflow-<version>-switch1.zip` onto the root of the SD card. Its programs go in `/switch/nxflow/`: `nxflow.nro`, the menu, and
   `nx2-game.nro`, the game loader.
3. Copy your games to `/nx2-flow/games/`, and your console's keys to `/switch/prod.keys` for NSP and XCI files.
4. **Hold R** while you start an installed game, to open the homebrew menu. Not from the album: it doesn't have enough memory there.
5. Start **nxflow**.

Settings, games and covers are in `/nx2-flow/`, as on a Switch 2. What is different: [Switch games](Switch-games.md#on-a-switch-1-nxflow).

## Plugins: GameCube, Wii and 3DS games

Experimental (0.9.0). The release has three plugins; the programs aren't included.

| Plugin | Games | Program |
|---|---|---|
| `dolphin.ini` | GameCube and Wii | [dolphin-nx](https://github.com/NaGaa95/dolphin-nx), in `/switch/dolphin/` |
| `toronja.ini` | 3DS | [Toronja](https://github.com/Olmectron/toronja) |
| `3ds-nx.ini` | 3DS | [Toronja Loader](https://github.com/Olmectron/toronja-loader) |

Install a program as its own page says: its games then have a view of their own. A plugin whose program isn't on the card stays hidden,
and **Settings > Views** says which file goes where. All about it, and how to write one: [Plugins](../plugins.md).

## What the menu can read

| On the card | What it is | How it starts |
|---|---|---|
| `Game.nup` | A NUP file (whole, or in parts) | With the game loader, as it is. Or prepared or unpacked once, then through LayeredFS. |
| `Game.nsp` | An NSP file (a Switch game), with its update's NSP beside it if you have one | With the [game loader](Switch-games.md), as it is. Or prepared or unpacked once, then through LayeredFS. Both need `/switch/prod.keys`. |
| `Game.nsz`, `Game.xcz` | An NSP or a game card's dump, compressed by [nsz](https://github.com/nicoboss/nsz), with its update's and DLC's NSZs or NSPs beside it | With the game loader, read straight from the compressed file ([one in a single piece](FAQ.md#can-i-play-from-an-nsz) is written again in blocks first, once). Through LayeredFS only unpacked. |
| `Game.xci` | A game card's dump | The same as an NSP. A card of several games shows each one by itself. |
| `Game/` with `exefs/` and `romfs.bin` | A game folder | As it is: with the game loader (0.8.0), or through LayeredFS. |
| `/nx2/<name>/` | nx2-layered's game folders | Through LayeredFS, read where they are. |
| `/switch/<name>.nro`, `/switch/<folder>/<name>.nro` | Homebrew programs | Started as the homebrew menu starts them (in the views that show homebrew). |

A 32-bit Switch game only starts through LayeredFS.

A NUP, NSP or XCI file is deleted once it is **unpacked** whole (after you agree). One that was only **prepared** is kept, and must stay
where it is ([the difference](Compatibility-and-LayeredFS.md#preparing-or-unpacking-nup-nsp-and-xci-files)). A dump of a card with several games is always kept.

### A NUP file in parts (FAT32)

A FAT32 card takes no file of 4 GB or more. Cut the NUP file in parts on the computer and copy all the parts to
`/nx2-flow/games/`. The menu shows them as one game.

| Tool | How | Makes |
|---|---|---|
| 7-Zip (Windows) | Select the file, **File > Split file...**, size `4000M` | `Game.nup.001`, `Game.nup.002`, ... |
| `split` (Linux, macOS, Git Bash) | `split -b 4000m Game.nup Game.nup.` | `Game.nup.aa`, `Game.nup.ab`, ... |

The README lists every name that works.

## Covers

A cover is a picture named by the game's title id (16 hex digits):

```
/nx2-flow/covers/<title id>.jpg         the front only
/nx2-flow/covers/full/<title id>.jpg    the whole wrap: back, spine and front, left to right
```

- `.jpg`, `.jpeg` or `.png`. With both, the whole wrap is shown.
- A Switch game's front is about 0.615 as wide as it is tall (500 x 813, say), and its whole wrap about 1.3 times as wide as it is
  tall (1300 x 1000). Other consoles' cases have their own shape.
- The title id is the name of the game's folder in `/nx2-flow/`. A game's options show it on the **Folder** line, and the
  back of its case (Flip) shows it too.
- A game with no cover shows a case made of its icon and its name.
- **Settings > Covers > Download missing covers** fetches them from GameTDB, by the game's name. The console needs internet access. See
  [Download covers](Settings.md#download-covers).

## What is where on the card

```
/switch/nx2-flow/nx2-flow.nro      the menu
/switch/nx2-flow/nx2-game.nro      the game loader
/switch/prod.keys                  your console's keys (for NSP and XCI files)
/nx2-flow/menu.cfg                 the menu's settings
/nx2-flow/views.txt                the views and their folders
/nx2-flow/games/                   your games (another folder can be picked in Settings)
/nx2-flow/covers/                  covers (covers/full/ for whole wraps, covers/ids.txt for GameTDB codes)
/nx2-flow/styles/                  your own styles
/nx2-flow/plugins/                 plugins, for other programs' games
/nx2-flow/style-log.txt            why a style (or one of its sound files) failed
/nx2-flow/folders/                 folders' pictures (<folder name>.png or .jpg, square)
/nx2-flow/backgrounds/             games' own background pictures, for the styles that show them
/nx2-flow/arrange/                 where games were placed by hand in the arranged styles
/nx2-flow/cache/                   the menu's own: what it read of each file, and icons
/nx2-flow/transfer.log             figures of large files received from a computer
/nx2-flow/<title id>/              one folder per game: saved data, logs, mods, settings (game.cfg)
/nx2/.donor-saves/                 the saves of titles games ran in place of, kept the first time (shared with nx2-layered)
```

## Update

1. Download the new release.
2. Copy `nx2-flow.nro` over the one in `/switch/nx2-flow/`, and open it: it writes the rest of its files itself.

Your games, saves, covers and settings in `/nx2-flow/` stay as they are.

## Remove it

1. Open nx2-flow once more, so that anything a LayeredFS start moved is put back.
2. If you turned on **Settings > Starting games > Back here after plugins**, turn it off first: it puts the homebrew menu back.
3. Delete `/switch/nx2-flow/`.
4. Delete `/nx2-flow/` only if you no longer want what is in it. **Your saves are in `/nx2-flow/<title id>/`**: copy them
   first.
