# FAQ

## Getting started

### The homebrew menu doesn't open over my game.

Hold **R** while you start the game from the HOME menu. The first time with a game, the game starts as usual; from the second
time on, the homebrew menu opens. It opens over a Switch 2 game, a Switch 2 Edition or, with a recent kaiHEN (tried with
20261208.1), a Switch game. kaiHEN must be running: see kaiHEN's own pages.

### The shelf says "No games here yet".

- Your games must be in the games folder: `/nx2-flow/games/` unless you picked another in **Settings > Library > Games folder**.
- Folders inside it are looked into, however deep.
- After copying games with the card in a computer, use **Settings > Library > Rescan library**.
- The view in use may hide them. Press **L** or **R** for another view, or see [Views and folders](Views-and-folders.md).

### How do I open Settings, a game's options, or exit?

**-** opens Settings and **X** the selected game's options; **Y** turns its case round. For the others, move past the games with the D-pad (for example down from the shelf). The focus moves onto the buttons at the bottom. Choose
one and press **A**. You can also tap them, or click them with a Joy-Con 2 used as a mouse. See
[Using the menu](Using-the-menu.md).

### Which kaiHEN do I need?

The game loader, the default way since 0.9.1, works with any. **20261128.1 or later** to start games through LayeredFS. In Settings, the help of **Switch 2 games** says whether this kaiHEN
has LayeredFS. With an older kaiHEN, games start with the game loader only.

## Games

### It says "The console's keys are needed".

NSP and XCI files are opened with your own console's keys. Dump them yourself (for example with Lockpick_RCM) and put them
at `/switch/prod.keys`. The menu reads them on the console only. The [companion program](Companion-app.md)'s Unpack page can
also use your own copy on the PC, and can send it to your own card or console (into `/switch/prod.keys`) when you press
**Send**; it never sends it anywhere else.

### Why is my NUP (or NSP, XCI) file gone?

It was unpacked for LayeredFS: the menu asks first, and deletes the file once the game folder is whole. Since 0.9.0 the question offers
**Prepare** first, which keeps the file. To keep it when you unpack too: **Settings > Library > Extraction**, *Keep the file*. With
the game loader (the game's options > **Start with**) files are read as they are.

### Can I delete the file of a game I prepared?

No. A prepared game reads its files from that NUP, NSP or XCI as it runs: moved, renamed or deleted, the game can't start. To have the
room back, [unpack the game](Compatibility-and-LayeredFS.md#preparing-or-unpacking-nup-nsp-and-xci-files) instead.

### Can I play from an NSZ?

Yes, without turning it into an NSP: the game loader unpacks each piece as the game asks for it. That needs an NSZ compressed *in
blocks* (`nsz -C -B` on a computer). The `nsz` tool compresses NSPs in a single piece (*solid*) unless told otherwise, and such a
file can only be read from its start to its end. The first time you start a game from one, the menu asks to write it again in
blocks: it stays an NSZ, a little larger, and it is done once. The card needs room for the second copy meanwhile; the original is
deleted only after the new one has been read back and compared. An NSZ in one piece on a USB drive or a PC, and an XCZ in one piece,
have to be compressed again on a computer.

An NSZ in parts works the same: `Game.nsz.001`, `.002`..., or a folder `Game.nsz` with `00`, `01`... (NSP and XCI files too). When it
is written in blocks, the parts are made again by the size it comes to: one whole file under 4 GB, else as many parts of 4 GB as it
takes. A whole NSZ that would come to 4 GB on a FAT32 card is cut the same way.

### The same game is on the card twice.

Its game folder and its file are shown as one game. Starting it asks whether to delete the file. **Settings > Library > Check for
duplicates** lists them all, to delete at once. See [Settings](Settings.md#check-for-duplicates).

### My card is FAT32 and the game is larger than 4 GB.

- A NUP file can be kept in parts, and starts with the game loader. See [Installation](Installation.md#a-nup-file-in-parts-fat32).
- On a **FAT32** card, a game folder's `romfs.bin` of 4 GB or more is written as a folder of parts (kaiHEN 20261201 or later; not tried on a FAT32 card yet). exFAT is best.

### Can I play games from a USB drive, or from my computer?

From 0.7.0 (a pre-release), yes: **Settings > USB drive and PC** (turn one on, then **Games from**). It is **highly experimental and at your own risk**. With the
game loader (0.8.0) any kaiHEN does; LayeredFS needs the nx2 fork's files (two files, in a zip with the release). See
[Games from a USB drive](Games-from-a-USB-drive.md) and [Games from a PC](Games-from-a-PC.md). It suits games of the first
Switch above all; some Switch 2 games work, loading slowly.

### "Games from" won't change to USB drive or PC.

First, turn it on: **Settings > USB drive and PC**, **USB drive** or **PC on the network**. Games from passes over the ones
that are off. From 0.8.0 the nx2 fork's two files (`/kaihen/bin/hen/main` and `/kaihen/bin/ro/main`) are needed only to
start those games through LayeredFS; before 0.8.0, to list them at all. Restart the console after you copy them. See [the fork's files](Games-from-a-USB-drive.md#the-nx2-forks-kaihen-files-needed-for-layeredfs).

### How do I delete a game?

In its options (X), **Library > Delete the game**. It shows what goes and how much it is, then asks once more. All of the game's own
is deleted, whatever it is kept as: every NUP, NSP, NSZ or XCI file of it (in parts or not), its game folder, its updates and DLC,
its settings, mods, logs, covers and cached data, and its saves on the card. **X** in the first question keeps the saves. Other
games' files are left alone, in the same folder too.

- A game installed on the console as well, or on the USB drive or PC, keeps its settings and saves; only its files on the card go.
- A game card's dump that holds several games goes with all of them: it names the others first.
- An icon it has on the HOME menu isn't taken off by itself: the list of HOME icons is offered, to take it off there.
- Games on a USB drive or a PC, installed titles and a plugin's games aren't deleted from here.

### "Could not restore previous session", and no game starts through LayeredFS.

The last game is still in the place of the title it ran in, and has to go back to its own folder first. While that title runs, kaiHEN
holds its folder. Close it (HOME, then X), open the homebrew menu over **another** title, and open the menu there: it finishes by
itself. Restarting the console first helps too. The message says which file it was; all of it is in `/nx2-flow/layered-restore.txt`.

### "This game may close as it starts".

The game asks for system memory (*SysRes*) that the title you opened the homebrew menu over doesn't keep. Close that title (HOME, X)
and hold **R** on a Switch 2 game that keeps more: **Settings** shows what the one in use keeps, in small letters at the bottom.
The game loader makes up for it with a pool of its own, which grows as the game needs it, so *Start anyway* may well work; it isn't
asked again for that game. If the game closes, its `crash.txt` says whether the memory ran out (`[vam]`).

### A game doesn't start, or the screen stays black.

1. Open nx2-flow again: what the start moved is put back.
2. Look at the game's logs:
   - Through LayeredFS: `/nx2-flow/<title id>/layered-log.txt`, and `/nx2-flow/layered-restore.txt`.
   - With the game loader: `/nx2-flow/<title id>/log.txt`, and `crash.txt` when a run ended badly. A game's options show them
     on the console (**View crash log** or **View last log**).
3. Try another title in the game's options > **In place of** (LayeredFS), or the other way in **Start with**.
4. Read [Compatibility and LayeredFS](Compatibility-and-LayeredFS.md).

### How do I play GameCube, Wii or 3DS games?

With a [plugin](../plugins.md) (0.9.0, experimental) and the program that runs them, which you install yourself. The release has plugins
for dolphin-nx (GameCube and Wii), Toronja and Toronja Loader (3DS). Once the program is on the card, its games have a view of their own.

### A plugin's games don't show.

**Settings > Views** lists the plugin's view. *(program missing)*: its program isn't where the plugin looks for it, and the help says which
file goes where. If the program is there, check that your games are in the folders the plugin names, then use **Settings > Library >
Rescan library**.

### An emulator ends in the homebrew menu, not in nx2-flow.

Turn on **Settings > Starting games > Back here after plugins**.

### Does it run on a Switch 1?

Yes, as **nxflow** (0.9.0), with Atmosphère. See [Installation](Installation.md#on-a-switch-1-nxflow).

### What is "In place of"?

Through LayeredFS, the console starts a title that is installed on it, and kaiHEN gives it your game's code and files. That
title is the one the game runs "in place of". It must be of the same kind as the game. See
[Compatibility and LayeredFS](Compatibility-and-LayeredFS.md).

### How do I open the overlay?

Hold **+** and **-** for two seconds in a game started with the game loader, or in a 32-bit game. If nothing happens, see
[It doesn't open](Overlay.md#it-doesnt-open).

### Where do mods go, and why does mine do nothing?

See [Mods and patches](Mods-and-patches.md).

### The Nintendo logo stays over the game, or a game closes at its start with 2002-6400.

Through LayeredFS, with a `standin.nso` older than 0.8.0. Open the latest nx2-flow once, which writes its own to `/nx2-flow/`, and leave
**Service stand-in** and **Saves on the card** on.

### Can I choose how a game starts?

Yes. Since 0.9.1 every game starts with the game loader, Switch 2 games too, and that is the recommended way. LayeredFS is only needed
if a game fails with it: choose it in that game's options (**X**) > **Start with**. **Settings > Starting games** changes it for all
of them. A 32-bit Switch game only has
LayeredFS, with its saves on the card and [an overlay](Overlay.md#32-bit-games) since 0.9.0.

### It says *Switch modules needed*

The game loader runs Switch games with three files of your own console, taken out once. nx2-flow does it when it is open over a
Switch game: see [Switch modules](Switch-modules.md).

## Saves

### I updated to 0.9.1 and a Switch 2 game asks about my save, or starts from the beginning

It starts with the game loader now, which keeps its saves apart from LayeredFS's. Nothing was deleted. Answer **A** to *Bring your
LayeredFS save?*, or copy it later from **X > Saved data > Import LayeredFS save**. To go on as before, set **X > Start with** to
*LayeredFS*.

### Where are my saves?

In the game's folder, `/nx2-flow/<title id>/`:

- Through LayeredFS: `lfs-save/<user>/`, and `lfs-saves/<slot>/<user>/` for other slots. In place of `<user>`, `device` is the
  save some games keep for the whole console.
- With the game loader: `save/`, and `saves/<slot>/` for other slots.

The saves of the titles games ran in place of are kept once in `/nx2/.donor-saves/<title>/`.

### Are my saves safe?

**Back up your saves before you use nx2-flow.** By default, a game started through LayeredFS saves straight in its slot on the card,
and the saves of the title it runs in place of aren't touched. One with *Saves on the card* off saves into that
title instead: the next time nx2-flow opens, the game's saves go back to its slot and the title's own are put back. So:

- Open nx2-flow again after playing.
- Don't play the title the game ran in place of, as itself, before that.

### It says "Not everything could be put back".

Putting back an earlier LayeredFS start failed in part. Read what the message says. `/nx2-flow/layered-restore.txt` has the
details. Send it with a report.

### I had saves from an earlier version (the game loader).

Open the game's options > **Saved data** > **Import game loader saves**. They are copied into the slot in use, for each
user.

## The menu

### The menu is slow, or draws in software.

Look at **Settings > Look > Renderer**. *Automatic* uses the GPU, unless it stopped the menu before; then it draws in software. Set
it to *GPU* to try again. The change takes effect the next time nx2-flow opens. **Show frame rate** shows which one draws.

### A cursor appears on the screen.

A Joy-Con 2 slid on a table works as a mouse. The cursor hides after 8 seconds without moving, or when you use the D-pad. See
[Using the menu](Using-the-menu.md#joy-con-2-as-a-mouse).

### The Joy-Con 2 mouse does nothing.

Older builds never showed the cursor on the console: update nx2-flow. If it still does nothing, turn on **Settings > Look > Show
frame rate**: the line under it says what the menu reads. *mouse: no Joy-Con 2*: the Joy-Cons give no mouse. *in hand*:
the Joy-Con hasn't slid on a surface yet. *on table*: the cursor should show. *unavailable*: the system didn't give the
menu the mouse.

### The style doesn't change.

A stick pressed in on the shelf changes the style; L and R go through the views. While a Joy-Con 2 is used as a mouse, its L, R, ZL and ZR are its clicks. Also, a style can be left out of them in
**Settings > Look > Style** (press **A** on the row, then left or right on a style). See [Styles](Styles.md).

### Covers don't download.

- The console needs internet access.
- Use **Settings > Covers > Download missing covers**, with **Find by name** on.
- A game GameTDB has under another name isn't found: type its code in the game's options > **Covers** > **GameTDB code**.
- Backgrounds need a SteamGridDB key of your own (**Settings > Covers**).
- You can also put covers on the card by hand. See [Installation](Installation.md#covers).

### How do I copy games without taking the card out?

Use the receiver: the signal button on the shelf, or **Settings > Transfer > Receive files from a computer**. It listens on port
**28302**. Send from the [Companion app](Companion-app.md) or any program that sends to Toronja Transfer.

### How do I put a game in a folder?

Select the game, open its options (**X**), and press **A** on **Library > Views and folders**. In the arranged styles (Channels, Glass,
Pastel), you can also pick the game up (hold **A**) and put it down on a folder, and press **A** on an empty place to make
a new folder. See [Views and folders](Views-and-folders.md#putting-things-in-a-view-or-a-folder).

### How do I give a folder a picture?

Put a square PNG or JPEG, best 256 × 256, at `/nx2-flow/folders/<folder name>.png` (or `.jpg`). See
[Views and folders](Views-and-folders.md#a-folders-picture).

### The menu makes no sound, or a style's music doesn't play.

- Check **Settings > Sound > Sounds** and **Settings > Sound > Music**: Off is silent. If the console's audio output can't be used, the
  help of these rows says why.
- No built-in style has music: only a style on the card that names a WAV file has.
- A WAV file the menu can't read is skipped, and the reason is in `/nx2-flow/style-log.txt`. See
  [Style files guide](Style-files-guide.md#sounds-and-music) for the formats it reads.

### How do I make my own style?

Start with the [Style files guide](Style-files-guide.md): it lists the formats and sizes of every file a style can have,
and walks through making one from a copy of a built-in.

## Reports

### How do I report a problem?

Open an issue at <https://github.com/Olmectron/nx2-flow/issues>. Say the nx2-flow and kaiHEN versions, the game by its title
id, the host, and attach `crash.txt`, `log.txt` or `layered-log.txt`. No game file, key or console file, and no link to one.
[`docs/help-with-an-ai.md`](https://github.com/Olmectron/nx2-flow/blob/main/docs/help-with-an-ai.md) has the steps.
