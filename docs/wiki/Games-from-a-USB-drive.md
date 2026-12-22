# Games from a USB drive

> [!CAUTION]
> **HIGHLY EXPERIMENTAL. TRY IT AT YOUR OWN RISK.** This is new in nx2-flow 0.7.0 (a pre-release) and has been tried on
> one console, with few games and few drives. LayeredFS needs modified kaiHEN files for it. **The authors take no responsibility for
> any damage or loss** (console, SD card, USB drive, saved data, account). Back up your saves first.

> [!IMPORTANT]
> **Use dumps of games you own, made by you.** No game, key or console file is part of this project, and none will be
> provided.

With **Games from: USB drive**, the shelf lists the game folders of a USB drive plugged into the console, and a game's
files are read from the drive as it runs. The games take no room on the SD card.

Games from a computer over the network work the same way: see [Games from a PC](Games-from-a-PC.md).

## What you need

| | |
|---|---|
| nx2-flow | **0.7.0** or later. |
| kaiHEN | For the [game loader](Switch-games.md) (0.8.0 or later): any. For **LayeredFS**: **the nx2 fork's kaiHEN files, both of them** (below). |
| A USB drive | FAT32 or exFAT (with or without a partition table; its first partition is read). The faster the better: see [speeds](#how-fast-it-has-to-be). |
| Games | For LayeredFS, **game folders**: each with its `exefs/` and its `romfs.bin`. For the game loader, NUP, NSP and XCI files as they are ([below](#files-on-the-drive-080)). |

### The nx2 fork's kaiHEN files (needed for LayeredFS)

kaiHEN itself reads a game's files from the SD card only. The nx2 fork of kaiHEN reads them from a USB drive too, and it
changes **two** files of kaiHEN. Both are in one zip attached to the
[latest release](https://github.com/Olmectron/nx2-flow/releases/latest):

| Your kaiHEN | Zip | Tried on a console |
|---|---|---|
| [SeanHeuc/kaihen **20261208.1**](https://github.com/SeanHeuc/kaihen/releases/tag/20261208.1) (the one Civ-Autoloader advises; [direct download](https://github.com/SeanHeuc/kaihen/releases/download/20261208.1/kaiHEN-20261208.1.zip)) | `kaihen-nx2-fork-20261208.1.zip` | Games from the SD card: yes. From a USB drive or a PC: **not yet with this build** |

The zips for older kaiHEN versions (`20261201.1` official, `20261202.1`) stay attached to
[0.7.0](https://github.com/Olmectron/nx2-flow/releases/tag/v0.7.0) to 0.7.4. They don't have what the newest one adds
(the game's image kept open between reads).

1. Install that kaiHEN first, whole. With another version, update it first: files of different versions don't work
   together.
2. On the SD card, keep the two files that are there (for example as `main.orig`):
   `/kaihen/bin/hen/main` and `/kaihen/bin/ro/main`.
3. Unzip the zip and copy what is in its `sdcard/` folder onto the root of the SD card. It replaces those two files.
4. Restart the console and load kaiHEN again.

To go back, put the two kept files back and restart the console. Nothing is installed to the console's system. The zip's
`README.txt` says the same, and what else these files do. Their source is the branch `nx2-usb-romfs` of
[Olmectron/kaihen](https://github.com/Olmectron/kaihen).

> [!NOTE]
> **Without these files every game of a USB drive or a PC starts with the game loader** (0.8.0 or later). Before 0.8.0, a USB
> drive or a PC couldn't be chosen in Settings, and the menu says why. The same when only one of the two files was replaced, or after an update of kaiHEN put its own
> files back: copy the two files again.

![Settings without the fork's files: Games from stays on SD card](images/games-from-refused.png)

*Before 0.8.0, without the fork's files: Games from stays on SD card, and the menu says why.*

### Files on the drive (0.8.0)

NUP, NSP and XCI files are listed too, and start with the [game loader](Switch-games.md) straight from the drive: nothing is copied
and **no kaiHEN file is replaced** for them. An NSP's update and DLC go in the same folder. On a FAT32 drive, a file of 4 GB or
more goes as a folder of its name (`Game.nsp`) with parts `00`, `01`, ... in it.

### Game folders on the drive

A game folder is what nx2-flow makes when it unpacks a game for LayeredFS: `exefs/`, `romfs.bin`, and beside them
`info.txt`, `control.nacp` and `icon.jpg` (its name and icon). To make them:

- With the [companion](Companion-app.md): **Unpack (LayeredFS)** a NUP, NSP or XCI **to a folder**, and pick the drive.
- Or copy game folders that are already on the SD card (`/nx2-flow/games/<game>/`) to the drive with a computer.

On a FAT32 drive, a `romfs.bin` of 4 GB or more goes as a folder named `romfs.bin` with parts `00`, `01`, ... in it (the
companion writes it so). The folders are looked for at the drive's root and in every folder of it.

## Turning it on

Open **Settings** (the gear on the shelf), choose the **USB drive and PC** category, and turn **USB drive** on (the
menu also asks this the first time a version with it starts). Then go to **Games from**.

![Settings: Games from, on SD card](images/games-from-sd.png)

*The games in the pictures of this wiki are made up.*

Press **Right** until it says **USB drive**. The drive is read ("Reading the USB drive..."), its speed is measured, and
the shelf lists its games.

![Settings: Games from, on USB drive](images/games-from-usb.png)

- **SD card**, **USB drive** and **PC (network)** are never listed together: the shelf shows one of them.
- A drive put in, taken out or swapped while the shelf lists it is noticed in about half a second.
- A style can show a button for it (the `source` action; the Channels style has one).
- To go back to the card's games, set **Games from** to **SD card**.

## Starting a game

Start it as any other. The first time, its code (`exefs/`, some tens of MB) is copied from the drive to a small folder
on the card, `/nx2-flow/usb/<the game's folder>/`, with its name, icon and options. Its `romfs.bin`, nearly all of the
game, stays on the drive.

**Leave the drive in while the game runs.** Taken out, the game stops with an error; the drive and the console are fine,
and the drive is read again after a restart. The drive is only read: nothing is ever written to it, so it needs no safe
removal. Saved data is kept where it is for any other game (on the card, or in the title's own save).

## How fast it has to be

The row **USB drive speed**, under Games from, says what was measured and what it means. **A** on it measures again.

![Settings: the USB drive's speed](images/usb-speed.png)

| The drive reads at | Games of the first Switch | Switch 2 games |
|---|---|---|
| Under 10 MB/s | Too slow: minutes at every loading screen, sound and video stop | Too slow |
| 10 to 25 MB/s | They work, with longer loading and pauses in video or music | Not advised |
| 25 to 100 MB/s | As from their own card | Long loading screens and pauses; may freeze or close |
| 100 to 300 MB/s | As from their own card | Longer loading, a pause now and then |
| Over 300 MB/s | As from their own card | As they should |

- **This is for games of the first Switch above all.** Their own cards read at tens of MB/s, and a USB drive can match
  that. Switch 2 games are made for storage that reads hundreds of MB/s; **some of them work** from a drive, loading
  slowly, and some may not.
- When a drive is too slow for the game you start, the menu says so first and asks.
- What was seen so far: a card reader on a USB 2.0 link read at about 14 MB/s. Games of the first Switch were played
  from a drive, and a Switch 2 game loaded acceptably. That is one console and a few drives: yours may differ.
- A drive on a USB 2.0 link (the row says "USB 2.0") stays under some 35 MB/s, whatever the drive.

## When something goes wrong

| What happens | What to do |
|---|---|
| **USB drive** can't be chosen; a notice about kaiHEN's files (before 0.8.0) | Update nx2-flow, or: the two files of the nx2 fork aren't both on the card, or the console wasn't restarted since. See [above](#the-nx2-forks-kaihen-files-needed-for-layeredfs). |
| "No drive" | The drive isn't seen: plug it in again, try another port or cable, and see that it is FAT32 or exFAT. |
| The drive is listed, with no games | It has no `.nup`, `.nsp`, `.nsz` or `.xci` file, and no game folder (`exefs/` and `romfs.bin` together), in any folder. |
| The game closes or freezes while it loads | A read failed or took too long. `/kaihen/layeredfs/usb-status.txt` on the card says what the last game read, how fast, and what failed. Try a faster drive, or the SD card. |
| A homebrew program that uses USB drives itself | kaiHEN lets the drive go when such a program asks for it. Don't run one while a game from the drive runs. |

Reports are welcome at <https://github.com/Olmectron/nx2-flow/issues>, with `usb-status.txt` and `/nx2-flow/usb-log.txt`.
No game file, key or console file in an issue, and no link to one.
