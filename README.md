<p align="center"><img src="assets/logo.png" width="220" alt="NXFlow Home logo"></p>

# NXFlow Home

**Your games on the HOME menu of the Nintendo Switch 2, each with its name and
its icon** (homebrew). Choose a game in nx2-flow, press **A** on *HOME icon*,
and from then on it opens from the HOME menu like any other. It is all done on
the console, with a single `.nro`: no PC, no second program.

It is [nx2-flow](https://github.com/Olmectron/nx2-flow) 0.9.1, by
**Olmectron**, with the HOME icons added. Everything nx2-flow does is still
here, and [its own README](docs/nx2-flow.md) explains it.

**Fully working:** making the icon, the HOME menu and starting the game from it,
the place on the icons and its styles, the menu in Spanish, the games in the
console's language and the updates from nx2-flow, on a Switch 2 with firmware
23.0.1 and kaiHEN. It is new and has been tried on few consoles.

> [!CAUTION]
> **Use it at your own risk.** An icon is a title that isn't Nintendo's,
> installed in the console's system memory with signature patches on. **It can
> get your console banned**, and anything that writes to system memory can go
> wrong. Back up your console first, and keep it offline.

> [!IMPORTANT]
> **Only use dumps of games you legally own and dumped yourself.** No games,
> keys or console files are included, and none will be given.

## What it looks like

![From the shelf to the HOME menu, button by button](docs/screenshots/how-to.webp)

The whole of it on video, with each button: [in English](https://github.com/viejunerd/nxflow_home/releases/latest/download/how-to-en.mp4)
· [en español](https://github.com/viejunerd/nxflow_home/releases/latest/download/how-to-es.mp4).

| | |
| --- | --- |
| ![The shelf](docs/screenshots/shelf.jpg) **The shelf**: **X** on a game opens its options | ![HOME icon](docs/screenshots/home-icon.jpg) **Library → HOME icon**, and the same for all your games |
| ![Choose a Switch 2 game](docs/screenshots/choose-game.jpg) **You choose the Switch 2 game** the icon takes its permissions from | ![Confirm](docs/screenshots/confirm.jpg) **It says what it is going to do**, and asks first |
| ![On the HOME menu](docs/screenshots/done.jpg) **On the HOME menu** | ![USB drive](docs/screenshots/usb-drive.jpg) **Games on an external drive** too |
| ![A game was moved](docs/screenshots/moved.jpg) **A game was moved**: its shortcut is reinstalled | ![Moved, in the list](docs/screenshots/moved-list.jpg) **HOME icons of all games** says which moved |

**Where each game is, on its icon** (`0.9.1-home.2`): the microSD card, a USB drive or a PC.

![Icons with the place of their games](docs/screenshots/home-badges.jpg)

<sub>These are drawn on a computer by the app's own code, not captured on a
console. The games are made up, and the HOME menu in the animation is a drawing.</sub>

## What this version adds

What is not in nx2-flow:

- **HOME icon** of a game, in its options: name, picture and all. The game is
  not copied or installed; the icon takes less than 1 MB.
- **HOME icons of all games**: tick the ones you want and put them there at
  once, or take them off.
- **The Switch 2 game to borrow from is yours to choose**: any you have on the
  console. It is remembered, **Y** changes it, and it isn't modified.
- **The game's own picture while it starts**: opened from its icon, the game's
  icon fills the screen until it runs, not nx2-flow's shelf.
- **Your language**: the icon lists the game's languages, so that a game started
  through LayeredFS is told the console's; *Game language* works there too.
- **Games on an external USB drive**, or on a PC. The icon remembers where its
  game is and reads it by itself, whatever the shelf is showing; it waits for a
  drive that is slow to start, and finds a game you moved to the card, or back.
- **Where the game is, on its icon**: a microSD card, a USB drive or a PC in
  its corner, small and see-through, so that the game's picture shows. Moved a game? nx2-flow says so the next time it opens, and
  reinstalls its HOME shortcut so that the icon shows where it is now. It can be
  turned off in *Settings → Library → Place on HOME icons*.
- **Ten styles for that place**, in *Settings → Library → Icon marks*: the
  default (only the symbol, white, with a shade), the classic one, 8-bit, green
  LCD, neon, dual, cartridge, holo, red 3D and CRT. **A** there shows each one on
  three of your own games, as it will look on HOME. Choose another, and as you
  leave Settings nx2-flow offers to reinstall the icons already there in it.

  ![The ten styles, from the default to CRT](docs/screenshots/icon-mark-styles.png)

  ![Choosing a style, on your games](docs/screenshots/icon-marks.jpg)
- **In English or Spanish**: the whole menu and the icons' installer. It
  follows the console's language (Spanish when the console is in Spanish, also
  Latin American), or choose in *Settings → Look → Menu language*. The font has
  the accents, ñ, ¿ and ¡ now.

  | | |
  | --- | --- |
  | ![Settings, in Spanish](docs/screenshots/spanish-settings.jpg) | ![The HOME icons, in Spanish](docs/screenshots/spanish-icons.jpg) |
- **Updates from nx2-flow itself**: when the console is already online, it
  says as it opens that there is a newer NXFlow Home and, if you say so,
  downloads its `nx2-flow.nro` (about 42 MB) from the release, checks it
  against its `SHA256SUMS.txt` and puts it in place. It never connects the console by itself; *Settings → Library →
  Updates* turns it off, and **A** there looks at once.
- **Games in the console's language**, also from their HOME icon (before, a
  game opened from its icon was told English). If a game doesn't have it, the
  nearest one it has, or English. Another language for every game in
  *Settings → Starting games → Game language*, or for one game in its options.
- **Straight into the game**: the icon opens nx2-flow, which starts the game
  with the options, mods and saves it has there. Change them, or the file, and
  the icon still works.
- **One file**: `nx2-flow.nro` has everything in it, and writes to the card what
  it needs.
- **NSZ games, read as they are**: listed with the rest, whole or in parts, and
  never turned into an NSP. One compressed in a single piece is written again
  *in blocks* once, still an NSZ. See the [FAQ](docs/wiki/FAQ.md#can-i-play-from-an-nsz).
- **Games in folders inside folders** are all listed.
- **Delete a game**: hold **X** on it, or its options (*Library → Delete the
  game*). Its files, updates, DLC, folder, what nx2-flow kept of it and its HOME
  icon. It shows what goes and asks twice.
- **Copy a game from a computer to the card** (`0.9.1-home.11.1`): with *Games
  from: PC*, its options, *Library → Copy to the SD card*. It is cut in parts by
  itself on a FAT32 card. Not tried on a console yet.
- **Search**: press the **left stick** in and type part of a name. **B** shows
  all the games again. The **right stick** changes the style.
- **Told before a game closes**: when the title nx2-flow is open over keeps less
  system memory than the game asks for, it says so. The game loader's own memory
  for such games grows as they need it.
- **Nothing else to install**: what
  [SeedSwap](https://github.com/Hinoaaaaaf212/SeedSwap) and
  [SW2 NRO Forwarder](https://github.com/ImDella/sw2-nro-forwarder) do for this is
  inside.

## Requirements

- A **Nintendo Switch 2** with [kaiHEN](https://github.com/ouncebrew/kaihen)
  20261201.1 or newer, with its LayeredFS on. Not for the Switch 1.
- Your own console's keys, at `/switch/prod.keys`.
- A **Switch 2 game** on the console, installed or on a card. The one you open
  the homebrew menu with is a good choice.

## Install

1. From the [latest release](https://github.com/viejunerd/nxflow_home/releases/latest),
   copy `nx2-flow.nro` to the `/switch/` folder of your SD card. That one file
   is all: as it opens it moves itself to `/switch/nx2-flow/` and writes there,
   and in `/nx2-flow/`, what it needs. If you have nx2-flow already, your games,
   saves and settings stay as they are.
2. Start kaiHEN, hold **R** while you open a Switch 2 game, and open
   **nx2-flow** in the homebrew menu.

From `0.9.1-home.5` on, the next versions can be installed from nx2-flow itself
(*Updates*, above).

## Put a game on HOME

| Step | Buttons |
| --- | --- |
| 1. Choose the game on the shelf | d-pad or stick |
| 2. Open its options | **X** |
| 3. Go to *Library* | **R**, until you reach it |
| 4. *HOME icon* | **down**, **A** |
| 5. Choose the Switch 2 game it takes its permissions from (only the first time) | **A** |
| 6. Read what it is going to do, and confirm | **A** |
| 7. Close the game nx2-flow is running over, and open the icon | **HOME**, **X**, **A** |

**The very first time** it may say *One step first*: it has put a plugin on the
card. Restart the console, start kaiHEN, and do it again; it isn't asked any
more.

**For a game on an external drive**, first choose the drive, once: **-** for the
settings, **R** twice to *USB drive and PC*, **A** and **right** to turn *USB
drive* on, and **Y** to change *Games from*. FAT32 or exFAT, and plugged in
whenever you open the icon.

### If something fails

- **An icon doesn't open after the console was turned off**: start kaiHEN first.
  If it still doesn't, open *HOME icons of all games* once and try again.
- **"A game was moved"**: **A** reinstalls its shortcut so that the icon shows
  where the game is now. **B** leaves it; the icon still opens the game.
- **"The icon's game wasn't found"**: plug the drive in, or check that the game
  is still on the card.
- **Anything else**: open an issue with the message and
  `/config/seedswap/log.txt`. Never attach keys or game files.

All the details are in [the guide](docs/wiki/HOME-icons.md).

## Build

With [ounce-devkit](https://github.com/ouncebrew/ounce-devkit) (`libounce`
20261127 or newer), devkitA64 and Python 3.10+:

```sh
make -C menu        # menu/out/nx2-flow.nro
make -C menu hometest   # the icons' tests, on a computer
python3 menu/tools/make_lang.py   # the Spanish: menu/lang/es.txt into menu/source/lang_es.h
```

The menu's text is written in English in the code, each piece in `_()`.
`make_lang.py` gathers it into `menu/lang/es.txt`, where each English line has
its Spanish one under it: a new text gets an empty one, which shows the English
until it is translated. `make_lang.py --check` lists what is missing.

| Path | What | License |
| --- | --- | --- |
| `menu/` | nx2-flow, with the HOME icons | GPL-2.0-or-later |
| `menu/homeput/` | the installer, built, and [how it is made](menu/homeput/README.md) | GPL-2.0-only |
| `nx2-home/` | its source: SeedSwap 1.11.0 with the icons added | GPL-2.0-only |
| `loader/` | nx2-flow's game loader, which now tells games the console's language | MIT |

Parts by others inside them keep their own licenses, next to their code.

## Credits

- **[nx2-flow](https://github.com/Olmectron/nx2-flow)**, by Olmectron and
  contributors: the menu, the game loader and everything around them.
- **[SeedSwap](https://github.com/Hinoaaaaaf212/SeedSwap)**, by Hinoaaaaaf212:
  installing a title on the HOME menu, and its signature patch plugin.
- **[SW2 NRO Forwarder](https://github.com/ImDella/sw2-nro-forwarder)**, by
  ImDella: the package each icon is made as.
- **[ounce-hbloader](https://github.com/ouncebrew/ounce-hbloader)**,
  **[kaiHEN](https://github.com/ouncebrew/kaihen)** and
  **[ounce-devkit](https://github.com/ouncebrew/ounce-devkit)**, by ouncebrew.

Not affiliated with Nintendo, nor with the projects above. Please don't take
problems with the HOME icons to them: open an issue here.
