# Compatibility and LayeredFS

> [!WARNING]
> **Experimental. Use it at your own risk.** There is no warranty, and the authors take no responsibility for any damage or
> loss (console, card, saved data, account). Use it only with dumps of games you own, made by you on your own console.

This page is about the Switch 2. On a Switch 1 (nxflow), 64-bit games start with the game loader only, and 32-bit ones in place of an
installed title through Atmosphère: [Switch games](Switch-games.md#on-a-switch-1-nxflow).

> [!IMPORTANT]
> **Since 0.9.1 every game starts with the game loader by default, Switch 2 games too.** LayeredFS is only needed for a game that
> fails with the game loader (and for 32-bit Switch games, which always use it). To choose it for one game: **X > Start with >
> LayeredFS**.

nx2-flow can start a game in two ways. This page explains both, how the menu chooses between them, what each one needs, what
can go wrong, and how to recover.

| | The game loader | kaiHEN's LayeredFS |
|---|---|---|
| Program | `nx2-game.nro`, started by the menu | the console itself starts an installed title; kaiHEN serves the game's files in its place |
| Reads | a NUP, NSP or XCI file (whole, or cut in parts), or a game folder | a **game folder**: one whose files stay in the NUP, NSP or XCI file (*prepared*, 0.9.0), or one with them all (*unpacked*: `exefs/` and `romfs.bin` or `romfs/`) |
| Games | Switch 2 games (a NUP file or a game folder), and [64-bit Switch games](Switch-games.md) | Switch 2 games, Switch 2 Editions, Switch games (64-bit and 32-bit) |
| The game runs as | the title the homebrew menu was opened over (the "host") | an installed title (the "donor") |
| Saves | in `/nx2-flow/<title id>/save/` or `saves/<slot>/` | in `lfs-save/` or `lfs-saves/<slot>/`, straight on the card |
| Overlay and performance options | yes ([the overlay](Overlay.md)) | 32-bit games only, [fewer of them](Overlay.md#32-bit-games) (0.9.0) |
| Needs | the game loader on the card | kaiHEN 20261128.1 or later, with LayeredFS working |
| Default for | Switch games (0.8.0) and Switch 2 games (0.9.1) | 32-bit Switch games. For the others, only when a game fails with the game loader |

## 1. The game loader

This part is about Switch 2 games; [Switch games with the game loader](Switch-games.md) has its own page.

The loader (`/switch/nx2-flow/nx2-game.nro`) runs a Switch 2 game straight from its NUP file. Nothing is unpacked to the card:
it reads the NUP file's table of contents, takes the game and its updates (the newer over the older), gives the game its added
content as the console would, unpacks the program's modules into memory and asks the console's loader service to map them.
The game's files stay in the NUP file and are read from there.

The game runs **as the host**: the title you held R on to open the homebrew menu. It gets that title's memory, its memory for
graphics, its system resource and the services it may open.

### Its limits

- **Seven modules.** The console's loader service maps seven images besides the program's own. A game with more modules, or
  one that loads modules of its own as it runs, has the ones that allow it merged into one image. A game that still doesn't
  fit can't run this way. `modules=whole` in `game.cfg` turns merging off (a merged module is less surely right).
- **The host decides memory and services.** A Switch 2 game needs a Switch 2 title as its host: a Switch title's host has too
  little memory. The top of the menu shows the host and what it has (memory, GPU memory, system resource) and warns of an
  applet host, a Switch title host, or a host with little memory (a Switch 2 title gives about 9100 MB).
- **Services.** The loader stands in for services a game can run without (network, online data and the like) and says so in
  the game's `log.txt`. It can't stand in for the rest: if the host may not open a service the game needs, the game ends.
- **Compressed files.** A Zstandard file inside the NUP file is unpacked whole into memory the first time it is read. The menu's
  file check warns of any over 256 MB: such a file can run out of memory. Repack it uncompressed, or raise **Room** in the
  game's Advanced options.
- **Advanced options** (`memory`, 2048 to 8992 MB; `room`, 128 to 2048 MB) can help a game that runs out of memory, and can just
  as easily keep it from starting. Removing the key puts it back to automatic.
- **32-bit Switch games** don't start with the loader.

### The file check

**Check file**, in a game's options (**X**) > **Troubleshooting**, checks a NUP file: that it is a NUP container, that it is all there (every part, nothing cut
short), that it has a program, and what it holds. A file that looks broken is also said before the game starts, with
**Launch anyway** and **Back**. Warnings that are not errors (a large compressed file, parts of unequal size) are shown only on
the check screen.

![The file check warning of a large compressed file](images/47-health-zstd-warning.png)

## 2. kaiHEN's LayeredFS

kaiHEN 20261128.1 and later can serve a game's code and files from the card **in place of a title installed on the console**.
The console starts that title (the **donor**), and kaiHEN gives it the game's program and files instead of its own. The game
then runs with its own code, its own graphics driver and shaders, as on its own console: nothing is relinked or translated.

When the menu opens it asks kaiHEN whether LayeredFS can be used. If kaiHEN is older, or LayeredFS is turned off or failed to
set up (`sdmc:/kaihen/layeredfs/status.txt` says more), the menu says why and the games start with the game loader instead.
32-bit Switch games can't start at all then.

### The game folder

```
<games folder>/<name>/exefs/        the program: main, sdk, subsdk0... (or exefs.nsp), and an empty <name>.stub
                                     for each module the game hasn't
<games folder>/<name>/romfs.bin     the game's files as one RomFS image (or a romfs/ folder of loose files)
<games folder>/<name>/info.txt      title_id, kind, title, publisher, version, save, journal (optional)
<games folder>/<name>/icon.jpg      its icon (optional); control.nacp, its control data (optional)
```

A **prepared** game's folder has no `romfs.bin`. It has `romfs.map` (`rom32.map` for a 32-bit game), which says where each of its files
is in the NUP, NSP or XCI file, and from a NUP also `romfs.extra`, with the files that had to be written again.

`kind` in `info.txt` is 1 for a Switch game (run in the compatibility mode), 2 for a native Switch 2 game, 3 for a Switch 2
Edition. Without `info.txt`, the title id is taken from `main.npdm`. Folders made by nx2-layered (`/nx2/<name>/`) are listed too
and read where they are.

A `romfs.bin` of 4 GB or more can't be one file on a **FAT32** card. There it is written as a folder of parts,
`romfs.bin/00`, `romfs.bin/01`... (two digits from 00, each 4,294,901,760 bytes but the last, at most 64), which kaiHEN
20261201 and later reads as one image. Settings > Library > **Extraction** can write it in parts on any card. Proven on the console
with parts on an exFAT card; **not tried on a FAT32 card yet**.

### What happens when it starts

1. Anything an earlier start moved is put back first.
2. A donor is picked (below).
3. The folder's `exefs/` and `romfs.bin` (a prepared game has none) are **moved** (renamed, not copied) into `sdmc:/kaihen/contents/<donor's folder>/`. Mods
   the donor already had there are set aside. The game's mod set is **copied** in as `romfs/`, and its `exefs_patches/` copied
   to `sdmc:/kaihen/exefs_patches/nx2-flow/`.
4. The stand-in module (`/nx2-flow/standin.nso`) is put beside the game's code: it gives the game its saves and its DLC from the
   card, and a prepared game its files, among other things (below). A 32-bit game gets a 32-bit module for its saves and files, and
   another for the overlay. Without the stand-in, the donor's saves are copied to the card and each user's save is given the game's
   own.
5. The menu asks the system to start the donor, and closes.

The **next time nx2-flow opens**, it puts everything back before anything else: the game's files go home, the copies are deleted
and, if saves were swapped, the game's are copied to its slot and the donor's own restored. What a start did is in
`/nx2-flow/<title id>/layered-log.txt`; what putting it back did, in `/nx2-flow/layered-restore.txt`. If something couldn't be
put back, the menu says so and won't start another game through LayeredFS until it can.

### The donor

The console knows the running game as the donor. So:

- **It must be of the game's kind.**

  | game | donor it can use |
  |---|---|
  | native Switch 2 game | a native Switch 2 title |
  | Switch 2 Edition | a Switch 2 Edition first, else a 64-bit Switch title |
  | Switch game, 64-bit | a Switch title (no Switch 2 Edition), 64-bit |
  | Switch game, 32-bit | a 32-bit Switch title with the same address space first, else a 64-bit Switch title (kaiHEN 20261201 or later) |

- **The game gets the donor's permissions and memory** (from the donor's `main.npdm`): its services, its system resource size.
  The menu reads each title's `main.npdm` through kaiHEN (a copy goes to `/nx2/.npdm/`). A title that keeps less system
  resource than the game asks for is not taken (unless Whole RomFS is on, below). A title that doesn't allow a service the game
  uses is warned of before the start.
- **32-bit games.** With kaiHEN 20261201 or later they can also run in place of a 64-bit Switch title, as long as the menu could
  read that title's `main.npdm`: it makes the title start as a 32-bit one. A title whose `main.npdm` can't be read may be chosen
  by hand, after two warnings: if it is 64-bit, the game closes with an error as it starts. With an older kaiHEN, a 32-bit game
  needs its own installed copy or a title known to be 32-bit.
- **Which one.** A game's options (**X**) > **In place of**:
  - *Automatic*: the title the homebrew menu was opened over when it fits, else another that can start now, the game's own
    installed copy last. A title whose save is large enough is preferred.
  - *The title the menu is opened over*: only that one.
  - *At random*: any that fits and can start now.
  - *One title*: chosen from the list of titles that fit.
- **May replace its own copy** (on by default): the game may run in place of its own installed copy. It then gets that copy's
  installed update, added content and saves, which may not match the version on the card.
- **A donor on a game card that isn't in** is set up all the same, and the menu says what to do: close this title (HOME, then X;
  don't take a card out before it is closed), insert the card, and start the donor from HOME. Opening nx2-flow again undoes it
  instead.

If no installed title fits, the menu says so: insert or install a game of that kind (a game card must have been started once
from HOME for the console to know it).

## How the menu picks the way

- **Settings (−) > Starting games**: *Switch 2 games* and *Switch games*, both with the game loader by default. Stored as
  `start_switch2` and `start_switch` in `/nx2-flow/menu.cfg`. (Until 0.9.0 the first was `start`, with LayeredFS as its default.
  0.9.1 doesn't read it: after the update, Switch 2 games start with the game loader until you say otherwise.)
- **A game's options (X) > Start with**: *Default*, *LayeredFS* or *Game loader*. Stored as `start` in the
  game's `game.cfg`. A 32-bit Switch game doesn't have this choice.
- **A Switch 2 game's NSP or XCI** starts through LayeredFS by default; its own *Start with* can say *Game loader* (hardly tried: go
  back to LayeredFS if it doesn't start).
- **Game language** (Settings, and each game's options) works through LayeredFS too, but for 32-bit games: a small patch of the game's
  `sdk`, put in `sdmc:/kaihen/exefs_patches/nx2-flow/` while it runs. `layered-log.txt` says so in its `language:` line.

| on the card | how it starts |
|---|---|
| a NUP file | as its own option says, else as Settings say: with the game loader as it is (default), or through LayeredFS, prepared or unpacked once |
| a game folder | with the game loader (default), or through LayeredFS, as its own option or Settings say |
| an NSP file, a game card dump (`.xci`) | with the game loader as it is (0.8.0); through LayeredFS once it is prepared (0.9.0) or unpacked |
| a compressed one (`.nsz`, `.xcz`) | with the game loader as it is; through LayeredFS only if its own option says so, and unpacked (it can't be prepared: the modules that read a prepared game don't unpack) |
| a 32-bit Switch game, of any kind | through LayeredFS only |
| a game folder whose NUP file is still beside it | the NUP file with the game loader (default), or the folder through LayeredFS |

The shelf shows each game's way ("Starts through LayeredFS" or "Starts with the game loader").

### A game you already played through LayeredFS

The two ways keep their saves apart. The first time such a game starts with the game loader, and the loader has no save of it yet,
the menu asks **Bring your LayeredFS save?** (0.9.1):

- **A** copies the newest user's save into the game loader's slot and starts. The original is kept.
- **X** starts without it: the game begins anew.
- **B** goes back. To keep playing through LayeredFS: **X > Start with > LayeredFS**.

The game loader keeps one save for all the console's users. Another user's can be brought from **X > Saved data > Import LayeredFS
save**.

### Open the menu over a Switch 2 game

With the game loader, a Switch 2 game has the memory of the title you held **R** on. Over a Switch game it may not be enough: the
menu warns before the start (0.9.1), and offers LayeredFS for that game.

## The Start page of a game's options

A start through LayeredFS shows no screen first. What it will do is on the Start page of the game's options (**X** on the
shelf):

- **In place of**: the donor (Left/Right to change).
- **May replace its own copy**, **Service stand-in** and **Whole RomFS** (below).
- **Start game**.

The slot of saves on the card is in the **Saved data** category. In place of its own copy, it reads *Saves (own copy)*, and the
default is the console's own saves, untouched (recommended).

Warnings come first, at the top of the page: the donor's save is smaller than the game asks, the game's save size isn't known, a
32-bit game over a title whose kind can't be read. **X** enlarges the donor's save from there (asked first, in red). **+** starts
the game. The page changes only nx2-flow's `game.cfg` of the game, never nx2-layered's settings. When a start is tried without
it and the same thing is found, the menu asks then, and its **X** answer opens this page.

![The Start page with a small-save warning](images/start-settings.png)

## Whole RomFS

Settings > Starting games > **Whole RomFS** (on by default), or per game on the Start page of its options.

When on, the menu writes an empty marker file, `romfs.whole`, next to `romfs.bin` before the start, and an empty
`exefs/main.npdm.srs.<8 hex digits>` carrying the game's own system resource size. **These do something only with a modified
kaiHEN (a fork) that supports them**: it serves `romfs.bin` as the game's whole RomFS instead of laying its files over the
donor's one by one, which lets a game with very many files start, and it gives the game its own system resource size. Stock
kaiHEN ignores both files, and the game starts as with Whole RomFS off.

**Recommended: On, with the newest fork.** A fork built on kaiHEN `20261208` or newer keeps `romfs.bin` open between the
game's reads instead of opening and closing it for each one. Measured on a console: videos that stuttered play smoothly, and
a game that took about a minute to start took about 15 seconds. Older forks work, only slower. The kept file is released when
the game closes, and it is opened again by itself if a read from it fails.

- A game whose files are a `romfs/` folder never gets it. A prepared game doesn't need it: the stand-in gives it its files.
- With Whole RomFS on, the menu does not filter out donors that keep less system resource than the game asks for (it expects
  the fork to give the game its own). **With stock kaiHEN, turn it off** if a game closes as soon as it starts: the menu then
  skips such donors.

## Preparing or unpacking NUP, NSP and XCI files

LayeredFS reads game folders only. The first time a game in another form is started this way, the menu makes one. It asks first, with
two ways to do it:

| | Prepare (**A**, 0.9.0) | Unpack (**X**) |
|---|---|---|
| Writes | the game's code and a map of its files | the whole game |
| The file | **stays, and the game reads it as it runs: don't move or delete it** | is deleted once the folder is whole (Settings > Library > **Extraction** can keep it) |
| RomFS mods | no | yes |
| DLC | a NUP's, yes; an NSP's or XCI's, no | the same |
| 32-bit games | yes | only when it can't be prepared |
| Needs | a file on the SD card: a NUP (also in parts), or a whole NSP or XCI. The `standin.nso` of 0.9.0 or later, used even with **Service stand-in** off | room for the whole game, besides the file |

Preparing is **experimental**. A NUP file's Zstandard files can't be read a piece at a time: they are written again beside the code, so
it takes more room than an NSP.

To go from prepared to unpacked: delete the prepared game's folder in the games folder (**not** the NUP, NSP or XCI file), look for
the games again, start it and answer **X**.

What *Unpack* does with each kind:

| on the card | what the menu does |
|---|---|
| NUP file | unpacks the game, its updates and its DLC (into `aoc/`) into a folder; then deletes the NUP file |
| NSP file (a Switch game) | unpacks it with its update's NSP when that is beside it (title id ending in 800); then deletes both. **DLC isn't unpacked**: if the file has it, keep a copy |
| game card dump (`.xci`) | the same (an update on the card is laid over the game); a card with several games asks which one, and is kept |
| game folder | nothing: it is read where it is |

- **NSP and XCI files need your console's own keys**, as `/switch/prod.keys`. The menu reads them on the console, and they never
  leave it. Without them the menu says so and does nothing. (The [companion program](Companion-app.md) can also unpack on the
  PC with your own copy of the keys there; it sends them only to your own card or console, when you press **Send**.)
- The folder is built under a hidden name and renamed only when it is whole. The original file is deleted only after that, so
  the room for both is needed. B stops unpacking: what was made is deleted and the file stays.
- On a FAT32 card, a game whose files make 4 GB or more is unpacked with `romfs.bin` in parts (the question before unpacking
  says so). Not tried on a FAT32 card yet.
- A game on the card twice (its folder and its file) is shown once. Starting it asks whether to delete the file (X keeps it and
  doesn't ask again), but never for the file a prepared game reads. Settings > Library > **Check for duplicates** lists them all. Without its NUP file, a game can't start with the game
  loader any more.
- The menu can also back up a game card in the slot, as an XCI file or straight to a game folder (with the keys).
- An NSP or XCI in parts (`Game.nsp.001`, `Game.nsp.002`...) is read as the one file. Settings > Library > **Extraction** lists every
  file, prepares or unpacks one, cuts one in parts or joins its parts, and can keep the file once it is unpacked (see
  [Settings](Settings.md#extraction)).

![The question before a NUP file is prepared](images/unpack-question.png)

## Saves

The console knows the game as the donor, so on its own it would save into the donor's saves. nx2-flow avoids that where it can.

| Game | Its saves while it runs |
|---|---|
| With **Service stand-in** and **Saves on the card** on (the default); 32-bit games too since 0.9.0 | Read and written straight in its slot on the card. **The donor's saves aren't touched.** |
| With either of the two off | Swapped with the donor's saves, and swapped back the next time nx2-flow opens (below). |

- **Slots.** Each slot holds one save per user of the console: `lfs-save/<user>/` (the default slot) and
  `lfs-saves/<slot>/<user>/`. Some games also keep one save for the whole console: it goes in the slot's `device/` folder.
  These are separate from the game loader's saves (`save/`, `saves/<slot>/`). The slots screen can
  copy the game loader's saves of a game into the slot in use, for each user. An empty slot starts the game anew.
- **On the card there is no journal**, as the console's own saves have: a game closed in the middle of a save can leave it half
  written. Let it finish saving.
- **What it needs:** the `standin.nso` of the release in `/nx2-flow/` (a 32-bit game's module is inside the menu itself), and kaiHEN
  20261201 or later. It was tried with the nx2 fork's
  kaiHEN files on the card.
- **The swap.** Before the start, every user's donor save is copied to the card (`/nx2/.donor-saves/<title>/current/`). Only if
  every copy is whole is each donor save emptied and given the game's. If writing the game's in fails, the donor's own are put
  back at once. After the run (next time nx2-flow opens), the game's saves are copied to its slot and the donor's restored.
- **First-use copy.** The first time a title is used as a donor, its saves are also copied once to `/nx2/.donor-saves/<title>/`
  (shared with nx2-layered), and never written over.
- **Self saves.** In place of its own installed copy, the game uses the console's saves as they are, with nothing swapped,
  unless a slot is chosen for that in the options' **Saved data** (`selfsave`). Then the console's saves are copied aside and put
  back next time.
- **The game's save size.** It comes from the game's control data, or else from the installed copy's. If neither is there, it
  is estimated from the game's saves on the card (the largest user's of any slot: twice that, journal one and a half times). If
  there are none, it isn't known.
- **Small-save warnings** (only when saves are swapped). A game can't make the donor's save larger. If the donor's save is smaller than the game asks, or the
  game's size isn't known, the menu warns before the start: the game may fail to save or close when it saves. You can start it
  anyway, choose another donor, or enlarge the donor's save.
- **Enlarging the donor's save** makes every user's save of that title as large as the game asks (or 32 MB with a 16 MB
  journal when the size isn't known). Each save is copied to `/nx2/.donor-saves/<title>/before-enlarge/` first. **It can't be
  undone**: a save can't be made smaller again. If it is interrupted (power off, card out, error), that title's save can be
  damaged or lost, and in the worst case the console's save storage. It has been tried on few saves.

## The service stand-in

A small module nx2-flow puts beside the code of a game started through LayeredFS (`standin.nso` in the release's zip; on by
default, in the game's options > **Start**). The game runs with the donor's permissions, and the module covers what that lacks:

- **A service the donor may not use** is answered with nothing, instead of closing the game.
- **Saves** are read and written in the game's slot on the card: each user's, and the one some games keep for the whole console.
  Without that one, such a game closes as it starts.
- **DLC** is given from the game folder's `aoc/<its title id>/romfs.bin`.
- **The console's startup logo** is taken off the picture, where the donor is a title that does that by itself and the game isn't.

A **32-bit game** has a module of its own (0.9.0), which only gives it its saves from the card. Its overlay's module takes the startup
logo off.

None of it is used in place of the game's own copy, where nothing is missing. If a game closes with an error as it starts, try
it with **Service stand-in** *Off*: then saves are swapped with the donor's.

> [!IMPORTANT]
> `nx2-flow.nro` has its own `standin.nso` in it, and writes it to `/nx2-flow/` as it opens: there is nothing to copy.

## Services

A game run through LayeredFS has the donor's permissions. If the game's `main.npdm` uses a service the donor's doesn't allow,
the menu lists them before the start: the game will be refused them and may close when it uses one. **Start it all the same**
goes on; **X** opens the Start page of the game's options, to pick another donor. A game folder with nx2-layered's
`ngc-sdk.nso` (a name filter that needs no service) gets it as its `sdk` while it runs, unless `ngc=off` in `game.cfg`.

With the game loader, the host's services are the ones that count (see its limits above).

## Switch 1 and Switch 2 titles, 32 and 64 bits

- **Switch 2 games** (title ids beginning `04`): the loader (from NUP, with a Switch 2 host) or LayeredFS (over a native Switch 2
  donor).
- **Switch 2 Editions**: LayeredFS over another Switch 2 Edition, or over a 64-bit Switch title.
- **Switch games** (`01`): the [game loader](Switch-games.md) for 64-bit ones (0.8.0), or
  LayeredFS over a Switch title. 64-bit games need a 64-bit donor. 32-bit games take a 32-bit donor with the same address space
  or, with kaiHEN 20261201 or later, a 64-bit one.
- The homebrew menu itself opens over a Switch 2 game, a Switch 2 Edition or, with a recent kaiHEN (tried with 20261208.1), a
  Switch game.

## Memory and size limits

- **LayeredFS**: the game has the donor's memory and system resource. A game that needs more system resource than the donor
  keeps closes as it starts (the menu skips such donors when Whole RomFS is off, or a fork serves the game's own size).
- **The game loader**: the host's memory, GPU memory and system resource. Large compressed files are unpacked into memory.
- **Card**: exFAT is best. On FAT32 a NUP of 4 GB or more is kept in parts, and a `romfs.bin` that large is written in parts (kaiHEN 20261201 or later; not tried on a FAT32 card yet). Unpacking needs room for the folder besides the
  original file.

## What can't work

- A game that needs a service its donor (or host) doesn't allow, when it actually uses it.
- A game whose system resource need is larger than every donor's, with stock kaiHEN.
- A 64-bit game in place of a 32-bit title, or, with a kaiHEN older than 20261201, a 32-bit game in place of a 64-bit one.
- Through LayeredFS, a game in place of a title of a kind that isn't in [the donor's table](#the-donor) (a Switch game over a Switch 2
  title, and so on).
- With the game loader: 32-bit Switch games, a game with more modules than can be fitted in seven images, a Switch 2 game over a
  Switch host.
- DLC of an NSP or XCI that the menu prepared or unpacked for LayeredFS (the companion's Unpack page can put it in an unpacked game), and DLC of
  32-bit games.
- RomFS mods on a prepared game: unpack it.
- Starting through LayeredFS with a kaiHEN older than 20261128.1, or with LayeredFS off.
- With a game file unpacked on FAT32 and a kaiHEN older than 20261201: a game whose files make one file of 4 GB or more.

## Compatibility checklist

| symptom | likely cause | what to try |
|---|---|---|
| "This kaiHEN can't start it" / games start with the loader | kaiHEN older than 20261128.1, or LayeredFS off or failed | update kaiHEN; check `sdmc:/kaihen/layeredfs/status.txt`; remove `sdmc:/kaihen/layeredfs/disabled` if you made it |
| "No title on this console fits this game" | no installed title of the game's kind | install or insert a game of that kind; start a game card once from HOME |
| Game closes as soon as it starts (LayeredFS) | donor keeps less system resource than the game, or a 32/64-bit mismatch | turn Whole RomFS off (stock kaiHEN) so such donors are skipped; choose another donor |
| Screen stays black after the start | the donor can't run the game (kind, bits, memory) | close it and recover (below); choose another donor |
| Game closes when it saves | saves are swapped, and the donor's is smaller than the game's | turn **Service stand-in** and **Saves on the card** on; or choose another donor with a large enough save, or enlarge it (read the risks first) |
| Game closes with an error as it starts (2002-6400 or 2002-1002) | it has a save for the whole console, and can't open it | turn **Service stand-in** and **Saves on the card** on, with the `standin.nso` of 0.8.0 or later |
| The Nintendo logo stays over the game | an older `standin.nso` | copy the one of 0.8.0 or later |
| Game closes when entering a name, or at an online feature | donor doesn't allow a service the game uses | choose a donor that allows it (the warning names the services) |
| "Start it from HOME" | the donor's game card isn't in | follow the steps shown, or open nx2-flow again to undo |
| "Not everything could be put back" | a file was in use or the card is full | read `/nx2-flow/layered-restore.txt`; free room; open nx2-flow again |
| "The console's keys are needed" | no `/switch/prod.keys` | put your console's own keys there |
| Game starts with the wrong version or saves | it replaced its own installed copy | turn off **May replace its own copy**, or pick another donor |
| Mods not applied (LayeredFS) | the game is prepared, its files are a `romfs/` folder, or mods are turned off | [unpack it](#preparing-or-unpacking-nup-nsp-and-xci-files) to a `romfs.bin` folder; check the mod set in options; the mod set's `exefs/` and `Code/` are never used |
| A prepared game no longer starts | its NUP, NSP or XCI file was moved, renamed or deleted | put the file back where it was, or delete the game's folder and prepare the file again |
| Loader: "This NUP file looks incomplete" | file cut short or a part missing | copy it again; check every part |
| Loader: game ends on a service | the host may not open it | open the homebrew menu over another host, ideally the game itself |
| Loader: crash, out of memory | low-memory host, or a large compressed file | a Switch 2 host; repack uncompressed; raise Room or Memory |
| Loader: "no module defines..." | too many modules or a missing function | not fixable from the menu: it needs a port |

Logs: `/nx2-flow/<title id>/layered-log.txt` (LayeredFS start), `log.txt` and `crash.txt` (game loader),
`/nx2-flow/layered-restore.txt` (putting back). A game's options (**X**) > **Troubleshooting** show the last log and crash report on the console.

## Precautions and risks

- **Back up your saves first.** Copy the saves of any title you will use as a donor, and of the games you will run, to a
  computer before you start. The menu's copies on the card are a safety net, not a backup.
- **Don't play the donor as itself** before opening nx2-flow again: while a game is in its place, the donor's files are the game's,
  and its saves too when they were swapped.
- **Don't turn the console off, put it to sleep, or take the card out** while the menu is copying saves, putting things back,
  unpacking, or enlarging a save. Enlarging can't be undone.
- **Keys stay yours.** The menu reads `/switch/prod.keys` on the console; the companion program reads your own copy on the
  PC. The companion sends it only to your own card or console (into `/switch/prod.keys`), and only when you press **Send**;
  neither sends it anywhere else. Never share it, and never put it in a report,
  an issue or a pull request.
- **Only for games you own.** Use dumps you made yourself, of games you own. No game, key or console file is part of this
  project.
- **No warranty, no liability.** The software is provided as is. The authors aren't responsible for any damage or loss of
  console, card, saves or account.

### If a game crashes or the screen stays black

Nothing is damaged by a game that closes with an error, but the donor's place stays taken (and its saves swapped, if they were) until
nx2-flow is opened again. To recover:

1. Close the error message (or the stuck title: HOME, then X).
2. **Start the donor title normally once before using it again**: press A on it (don't hold R) and wait until it shows something.
   Don't play or save.
3. Close it: HOME, then X.
4. Start it again **holding R** to open the homebrew menu, and open nx2-flow. It puts everything back (files, mods, saves) before
   anything else, and says if something couldn't be.
5. Read `/nx2-flow/<title id>/layered-log.txt` and `/nx2-flow/layered-restore.txt`, then try another donor or turn options off
   one at a time.
