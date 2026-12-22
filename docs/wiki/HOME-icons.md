# A game's icon on the HOME menu

> [!CAUTION]
> **Experimental, Switch 2 only.** An icon is a title that isn't Nintendo's, installed in the console's system memory with
> signature patches on. It can get a console banned, and anything that writes to system memory can go wrong. Back up your
> console and keep it offline.

nx2-flow puts a game of its shelf on the HOME menu, with its name and icon. Opened there, it starts nx2-flow, which starts that
game. The game isn't copied or installed: the icon takes less than 1 MB.

![From the shelf to the HOME menu, button by button](../screenshots/how-to.webp)

*The program's own screens, drawn on a computer with made-up games. The HOME menu in it is a drawing.*

## What you need

- Firmware and kaiHEN that SeedSwap's HOME installs work with: kaiHEN 20261201.1 or newer, with its LayeredFS on.
- Your own console's keys file, at `/switch/prod.keys`.
- A **Switch 2 game** on the console, any of yours (a card has to be in the slot). The icon takes its permissions and its memory
  from it, so the one you open the homebrew menu with is a good one: if it runs your games, so does the icon. It isn't changed.

SeedSwap and SW2 NRO Forwarder aren't needed: what does their work is in nx2-flow (`menu/homeput`).

## Put one

1. On the shelf, **X** on the game, **Library > HOME icon**, **A**.
2. The first time, choose the Switch 2 game. It is remembered; **Y** chooses another, whenever you want.
3. Read what it is going to do, and **A**.

The very first time, it may put SeedSwap's signature patch plugin on the card and ask for a restart. Restart, start kaiHEN, open
nx2-flow and do it again: this is only needed once.

Close the game nx2-flow is running over before you open the icon.

For several, **HOME icons of all games**: **X** ticks one, **L** all, **A** puts them there. **-** takes off the one selected.

## Games on an external drive or a PC

Open **Settings** (**-**), category **USB drive and PC**: turn **USB drive** on and choose it in **Games from**. Then put the
icon as any other. It remembers that the game is on the drive: opened, it reads the drive by itself, and the shelf's own source
stays as you had it.

- Plug the drive in before opening the icon, or while it waits: a hard disk that is slow to start is tried again for some 20 seconds
  or more. **B** stops waiting.
- USB drive (or PC) has to stay turned on in Settings.
- Moved the game to the SD card, or from it to the drive? The icon looks in the other places too, and remembers where it found it.
- What is asked as the game starts from the shelf is asked from the icon too: on a slow drive, its warning.

## Where the game is, on its icon

![Icons with the place of their games](../screenshots/home-badges.jpg)

Each icon shows in its corner where its game is: the **microSD card**, a **USB drive** or a **PC**. To leave it out, turn
**Settings > Library > Place on HOME icons** off; icons already on HOME change when they are put there again.

Moved a game since its icon was put there? It still opens: the icon looks for it in the other places. But the picture on HOME is
the one it was installed with, so the next time nx2-flow opens it says so:

![A game was moved](../screenshots/moved.jpg)

**A** reinstalls its HOME shortcut with the place it is in now (one confirmation more in the installer); **B** leaves it as it is,
and it isn't asked again until the game moves once more. In **HOME icons of all games**, such an icon says *Moved*: **A**
reinstalls it there too.

## While the game starts

![The game's picture as it starts](../screenshots/starting.jpg)

The game's picture is shown until it runs. After some seconds, a line under it says what is being done. A question or an error
is still asked or said, as from the shelf.

## Its language

An icon lists the languages of its game: started through LayeredFS, a game runs in the icon's place, and the console tells it its
own language only when the icon has it. Icons put there before `0.9.1-home.7` list English only: put them there again.

## If the permissions can't be read (`0xe3b20002`)

Up to `0.9.1-home.6`, nx2-flow could leave the console refusing to read any game's permissions until it was restarted, and no
Switch 2 game could be chosen. Turn the console off and on, start kaiHEN and try again. It doesn't happen from `0.9.1-home.7` on.

## Good to know

- kaiHEN has to be running: after the console is turned off, start it again before opening an icon. If one doesn't open then, open
  **HOME icons of all games** once, and try again.
- The icon names the game, not its file. Move the file, update it or change its options in nx2-flow, and the icon still works.
- nx2-flow has to stay where it was, and the game in one of its views.
- Games on an external drive too, whatever **Games from** says: see below.
- When the game is closed, nx2-flow opens, as always. Leaving nx2-flow then goes back to the HOME menu.
- For another name or picture, change them in nx2-flow and put the icon again: it replaces the one there.
- What went wrong is in `/config/seedswap/log.txt`.
