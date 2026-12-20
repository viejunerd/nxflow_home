# nx2-flow

> [!WARNING]
> **Experimental. Use it at your own risk.** No warranty: the authors take no responsibility for any damage or loss
> (console, card, saved data, account).

> [!IMPORTANT]
> **Use backups of games you own, made by yourself.** No game, key or console file is part of this project, and none will
> be given.

> [!IMPORTANT]
> **New in 0.9.1 (pre-release): Switch 2 games start with the game loader by default too.** LayeredFS is only needed if a game fails with it
> (**X > Start with**). Your LayeredFS saves aren't lost: the menu offers to copy them. See
> [Compatibility and LayeredFS](Compatibility-and-LayeredFS.md#how-the-menu-picks-the-way).

> [!TIP]
> **New in 0.9.0 (pre-release):** [plugins](../plugins.md) for GameCube, Wii and 3DS games,
> [nxflow for the Switch 1](Installation.md#on-a-switch-1-nxflow), LayeredFS games
> [prepared instead of unpacked](Compatibility-and-LayeredFS.md#preparing-or-unpacking-nup-nsp-and-xci-files), and
> [an overlay for 32-bit games](Overlay.md#32-bit-games). The latest stable version is 0.8.2.

> [!CAUTION]
> **HIGHLY EXPERIMENTAL, at your own risk (since 0.7.0):** games played from a
> [USB drive](Games-from-a-USB-drive.md) or from a [PC over the network](Games-from-a-PC.md), without copying them to
> the SD card. With the game loader (0.8.0) nothing else is needed; LayeredFS needs the nx2 fork's
> kaiHEN files, attached to the release. A PC needs the [companion](Companion-app.md).

nx2-flow is a homebrew game menu for the Switch 2. It shows the games on your SD card as a shelf of covers, in the manner of
WiiFlow, and starts them. On a Switch 1 with Atmosphère it is called **nxflow**.

![The shelf](images/shelf.png)

*The shelf in its first style. The games in the pictures of this wiki are made up.*

## What it does

- Shows your games as covers or icons, in many styles (a shelf of cases, a grid, a list, and more). A stick pressed in changes the style.
- Plays sounds as you use it; a style of your own can bring its own sounds and music.
- Keeps games in folders: in the arranged grid styles, make a folder in an empty place and drop games on it.
- Starts Switch 2 games and [Switch games](Switch-games.md) with its own **game loader** (`nx2-game.nro`), straight from their file or
  folder, with an overlay over the game. This is the default way for both (Switch 2 games since 0.9.1).
- Starts a game through **kaiHEN's LayeredFS** instead, if it fails with the game loader: the game runs in place of a title installed on
  the console. 32-bit Switch games always start this way.
- Prepares or unpacks NUP, NSP and XCI files for LayeredFS, once, when you first start them that way.
- Shows other programs' games with [plugins](../plugins.md) (experimental): GameCube and Wii with dolphin-nx, 3DS with Toronja or
  Toronja Loader.
- Downloads covers and background pictures, and draws each console's case in its size and colour.
- Puts a game's [icon on the HOME menu](HOME-icons.md) of a Switch 2 (experimental).
- Keeps each game's options: mods, slots of saved data, the title it runs in place of, and more.
- Backs up the game card in the slot, to an XCI file or straight to a game folder.
- Receives files from a computer over the local network.
- Experimental, from 0.7.0: plays games kept on a [USB drive](Games-from-a-USB-drive.md), or on a
  [PC that serves them over the network](Games-from-a-PC.md) with the [companion](Companion-app.md).
- Plays [movies](Movies.md) of the SD card, in the styles with a Media section.
- Shows homebrew programs too, in views of their own, and starts them.
- Works with the buttons, the touch screen, and a Joy-Con 2 used as a mouse.

## What you need

| | |
|---|---|
| Console | A Switch 2 that runs **kaiHEN** (follow kaiHEN's own pages to set it up), or a Switch 1 with **Atmosphère**. |
| kaiHEN | (Switch 2) **20261201 or later** for everything here. From 20261128.1 games start through LayeredFS, but with their saves swapped with the donor's; with an older one, with the game loader only. |
| SD card | Room for your games. **exFAT** is best. On FAT32, files of 4 GB or more are kept in parts (kaiHEN 20261201 or later; not tried on a FAT32 card yet). |
| Games | Backups of games you own, made by yourself: NUP, NSP or XCI files, or game folders. |
| Keys (for NSP and XCI only) | Your own console's keys, dumped by yourself (for example with Lockpick_RCM), at `/switch/prod.keys`. |

## Install, in short

1. Download the zip for your console from the [releases](https://github.com/Olmectron/nx2-flow/releases).
2. Unzip it onto the root of the SD card.
3. Put your games in `/nx2-flow/games/`.
4. Hold **R** while you start a game on the console, to open the homebrew menu.
5. Start **nx2-flow** (**nxflow** on a Switch 1).

[Installation](Installation.md) has every step and what goes where on the card.

## Pages

| Page | What it covers |
|---|---|
| [Installation](Installation.md) | Requirements, putting it on the card (Switch 2 and Switch 1), plugins, updating, removing it. |
| [Using the menu](Using-the-menu.md) | The shelf, the buttons, touch, the Joy-Con 2 pointer, starting a game, a game's options, slots of saved data. |
| [Switch games](Switch-games.md) | Games of the first Switch with the game loader: files it reads, the options and their risks. |
| [Switch modules](Switch-modules.md) | The three files of your own console those games need, and how nx2-flow takes them out. |
| [The overlay](Overlay.md) | The menu and the performance panel over a game: opening it, reading it, every option, when it doesn't open. |
| [Mods and patches](Mods-and-patches.md) | Where a mod goes, turning it on, and why one has no effect. |
| [Movies](Movies.md) | Movies of the SD card, played in the menu. |
| [Settings](Settings.md) | Every row of the Settings screen. |
| [Views and folders](Views-and-folders.md) | What the shelf shows (games, homebrew, both) and folders of games. |
| [Game card backup](Game-card-backup.md) | Backing up the card in the slot. |
| [Plugins](../plugins.md) | Other programs' games on the shelf: the plugins included, and how to write one. |
| [USB drives and PCs in your emulator](Emulators-USB-and-PC.md) | For developers: how an emulator reads games from a USB drive or a PC, as nx2-flow does, and tells nx2-flow it can. |
| [Games from a USB drive](Games-from-a-USB-drive.md) | Highly experimental (0.7.0): games read from a USB drive as they run. What it needs, turning it on, speeds. |
| [Games from a PC](Games-from-a-PC.md) | Highly experimental (0.7.0): games read from a computer over the network, served by the companion. Cable and Wi-Fi, speeds. |
| [Companion app](Companion-app.md) | The program on the computer. |
| [Styles](Styles.md) | The styles of the shelf, and every key of a style's `style.json`. |
| [Style files guide](Style-files-guide.md) | Making your own style: file formats, picture and sound sizes, limits, a step-by-step tutorial and common mistakes. |
| [Style layout.js](Style-layout-js.md) | The JavaScript that places the games in a style. |
| [Style models](Style-models.md) | 3D models (boxes or OBJ files) in place of cases. |
| [Compatibility and LayeredFS](Compatibility-and-LayeredFS.md) | How a game runs in place of another title, the service stand-in, saves, and what can go wrong. |
| [FAQ](FAQ.md) | Common questions and problems. |

## Help and reports

- Issues: <https://github.com/Olmectron/nx2-flow/issues>
- New to this? [`docs/help-with-an-ai.md`](https://github.com/Olmectron/nx2-flow/blob/main/docs/help-with-an-ai.md) takes
  you step by step to a good report.
- No game file, key or console file in an issue, and no link to one.
