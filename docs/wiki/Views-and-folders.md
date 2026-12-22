# Views and folders

A **view** decides what the shelf shows: your games, your homebrew programs, both, or only the ones you pick. A **folder**
groups games inside a view, in the grid styles made for it.

![A view's name shown as it changes](images/views.png)

## Changing the view on the shelf

- Press **L** or **R**: the previous or next view. Hidden views are passed over.
- Or focus the **Views** button and press **A**.

A note shows the view's name and how many things it has. The top left of the shelf shows the view in use. The view is
remembered the next time nx2-flow opens.

## The views you start with

| View | Shows |
|---|---|
| All games | Every game: NUP, NSP, XCI files and game folders. |
| Switch 2 | Switch 2 games and Switch 2 Editions. |
| Switch 1 | Switch games. |
| Homebrew | Homebrew programs (`.nro` files). |
| Installed | Titles installed on the console. |
| Everything | Games and homebrew. |

Each can be hidden, or given folders of games and a layout of its own (below). A plugin adds a view for its program's
games (see [plugins](../plugins.md)).

### Homebrew programs

The menu finds `.nro` files in `/switch/` and in its folders, three levels down, as the homebrew menu shows them: a folder
that holds `<its name>.nro` is that program (`/switch/ftpd/ftpd.nro`), any other folder is a folder of programs. nx2-flow's
own two files are left out. Each shows its own icon and name.

**A** on a program starts it, as the homebrew menu would. nx2-flow closes.

### The homebrew view and the card's folders

The **Homebrew** view has a layout of its own, **Homebrew**: the card's `/switch/` in the manner of the homebrew menu, but as
a grid. No other view can use it; the Homebrew view can still be given any other layout (its page in Settings > Views), and
its colours, fonts and background can be changed like any style's (Settings > Look > Colours and fonts).

In the Homebrew view, in a style that shows folders (Homebrew, Grid, Cards, Boxes, Channels, Glass, Pastel), the folders are
the card's own: the folders of `/switch/` as they are, not views.txt's. What is done to them is done on the card, and the
homebrew menu sees it too:

- **A** on a folder opens it; **B** goes up a level. `{folder}` in a style's text shows where you are (`sdmc:/switch/Tools/`).
- **X** on a program: **Start**, **Star** (starred ones are listed first; the star is the homebrew menu's own
  `.<name>.star` file beside the program), **Move to a folder** (the program's own folder moves with it), **New folder here**,
  **Views and folders** (views of picks), **Delete** (its file, after a question; its own folder too when nothing else is left
  in it).
- **X** on a folder: **Open**, **Star**, **Rename**, **Move to a folder**, **New folder here**, **Delete the folder** (what is in
  it goes up a level first; no program is deleted).
- In a style with pages (Channels, Glass, Pastel), **A** on an empty place makes a folder of the card's there, and a program
  carried onto a folder is moved into it.
- Settings > Views: **New folder in Homebrew** makes one in `/switch/`.

A Homebrew view given one folder of the SD card of its own (its page, Folders of games) shows that folder's tree the same way.

## A plugin's view and its layout

A plugin's view (added once when the plugin is first found) opens in the layout its plugin names, when it names one and you
haven't picked one for it: its **Layout** row then says *Its plugin's: &lt;name&gt;*, and the first miniature of the layout
picker is the plugin's. Pick any other to use that instead; the first miniature takes you back to the plugin's.

## The Views section of Settings

**Views** is the first section of Settings, at the top on the left. It has one row for each view, then **New view**,
then one row for each folder of the view in use, then **New folder**.

| On a row | Button | What it does |
|---|---|---|
| A view | **A** | Open its page (below). |
| A view | **Y** | Use this view now. |
| A view | Left / Right | Change what it shows: *All games*, *Switch 2*, *Switch 1*, *Homebrew*, *Installed*, *All + Homebrew*, *Plugins*, one plugin's games, *Custom picks*. |
| A view | **X** | Delete the view. The games and programs stay. The last view can't be deleted. |
| New view | **A** | Asks for a name, and opens the new view's page. |
| A folder | **A** | Open the folder on the shelf. |
| A folder | **X** | Delete the folder. What was in it goes back to the view's top. |
| New folder | **A** | Asks for a name, and makes a folder in the view in use. |
| Any | **B** | Save and go back to Settings. |

The views are kept in `/nx2-flow/views.txt`.

## A view's page

| Row | What it does |
|---|---|
| Name | **A** renames it. |
| Shows | Left / Right: what of its games it shows. |
| In L-Stick's views | *Shown* or *Hidden*. A hidden view is passed over by **L** and **R** on the shelf; it stays here, to show again or open from here. One view at least stays shown. |
| Layout | Its own style, used when the view opens. **A** shows a miniature of each style's layout with its name, to choose from; left / right go through them. *The menu's*: the style in use stays. |
| Folder of games 1, 2... | Where its games are read from (below). Left / Right: the **SD card**, a **USB drive** or a **PC**. **A**: the folder. **X**: takes it off. |
| Add a folder of games | Up to 10. |
| SHOW THIS VIEW | Back to the shelf, with this view. |
| Delete this view | The games stay where they are. |

### Folders of games

A view with no folders of its own shows the menu's games (from **Settings > USB drive and PC > Games from**). With folders of its own, it
shows only theirs:

- They are read when the view is opened, on a thread of their own. Games are listed as they are found, while a line runs
  along the top of the screen and says what is being read. The menu keeps answering meanwhile.
- Only what the view names is read: a view of SD card folders alone never waits for a USB drive or the network.
- Each folder is read with every folder inside it, however deep.
- A folder that can't be reached (the drive taken out, the PC not answering, USB drives or the PC turned off in
  **Settings > USB drive and PC**) is said in a note; the rest are listed. Nothing stops.
- A USB drive put in again is heard at once, and the view reads its folders again. A PC that didn't answer is asked again
  every 15 seconds while its view is open.
- Only the view that is open is read; another view's folders are read when it opens.
- From a USB drive or a PC, only the menu's own games are read for now (NSP, XCI, NUP files and unpacked game folders):
  plugin games and homebrew programs, from the SD card.

## Folders

Folders show only in the grid styles made for them (for example Channels, Glass, Boxes, Pastel, Grid and Cards). In other
styles, the games of a folder show at the view's top like any other.

- A folder stands on the shelf like a game, with how many things it has.
- **A** opens it. The top left shows the view and the folder's name.
- **B** (or a right click) closes it, and selects the folder again.
- A game is in one folder of a view at a time.

### Making a folder on the shelf

In the styles that keep games in places on pages (Channels, Glass, Pastel), you can make and fill folders without
leaving the shelf:

1. Select an **empty place** and press **A**.
2. Type the folder's name. The folder is made in that place, in the view in use.
3. To put a game in it: hold **A** on the game for half a second to pick it up, move onto the folder, and press **A**.
   The game goes into the folder.

![A folder made in an empty place](images/folder-made.png)

![A game put into the folder](images/folder-dropped.png)

This works on the view's top level (not inside an open folder). Two folders of a view can't have the same name.

### A folder's picture

A folder shows its first letter, unless it has a picture of its own:

```
/nx2-flow/folders/<folder name>.png
/nx2-flow/folders/<folder name>.jpg
```

- The picture must be **square**. 256 × 256 is best; a larger one is made smaller, by a whole step, to fit 256.
- The characters `/ \ : * ? " < > |` in the folder's name become `_` in the file's name. A folder named `A/B` uses
  `/nx2-flow/folders/A_B.png`.
- When the folder is made, a note on the shelf shows the path to use.

## Putting things in a view or a folder

For a **game** or a **homebrew program**:

1. Select it on the shelf.
2. Press **X**. A game: its options open; go to **Library** and press **A** on **Views and folders**. A homebrew program: choose
   **Views and folders**.
3. The screen lists the views that show *The ones you pick*, and the folders of the view in use.
4. **A** (or left / right) puts it in that view or folder, or takes it out. Putting it in a folder takes it out of the
   view's other folders.
5. **B** goes back. The shelf is made again.

In an arranged style, carrying a game onto a folder also puts it in (see above).

You can also edit `/nx2-flow/views.txt` by hand (below).

### views.txt

One line per entry, the fields separated by a **tab**:

```
view	<name>	<what it shows>	[<style id>	[hidden]]
from	sd|usb|pc	<folder>
pick	<path of a game or program>
folder	<name>
in	<path of a game or program>
```

- `<what it shows>` is one of `games`, `switch2`, `switch1`, `homebrew`, `installed`, `all`, `picks`, `plugins`,
  `plugin:<id>`.
- `<style id>` may be empty (`view	Name	games		hidden`: no style of its own, hidden).
- `from` lines follow their `view` line: its folders of games, up to 10 (`from	usb	/games`).
- `pick` lines follow their `view` line (for a view that shows `picks`).
- `in` lines follow their `folder` line.
- A path is the path on the card, as the menu lists it. For example `/nx2-flow/games/My Game.nup`,
  `/nx2-flow/games/My Game` (a game folder), or `/switch/app/app.nro`.

An example (the gaps are tabs):

```
view	Favourites	picks
pick	/nx2-flow/games/My Game
pick	/switch/app/app.nro
view	All games	games
folder	Racing
in	/nx2-flow/games/Fast Game
```

Edit it with nx2-flow closed: the menu writes the file again when you change a view in Settings.
