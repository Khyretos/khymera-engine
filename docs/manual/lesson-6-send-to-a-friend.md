# Lesson 6: send your game to a friend

**Needs build b43 or newer.** **[proven]** on a step means: on 2026-11-26 a test that points, clicks and types inside the editor (not with a physical mouse) did it in the build 59 editor, as someone who only downloaded it would (no engine source), on a hidden screen, and its pictures were looked at.
**[theory]** means nobody has done it that way.

You will pack your game into one folder, with its pictures inside and every library it needs, and send it. Time: about 10 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Export** | Make one folder (and a packed file of it) that runs on its own, on a computer that has nothing of ours installed. |
| **Target** | The kind of computer the folder is for: this PC, Linux, Windows (`.exe`), an Android phone. |
| **Assets** | The pictures, models and sounds of a game. |

## Steps

Start with your game open in the editor, for example the 2D dungeon of [Lesson 2](lesson-2-top-down.md).

1. **[proven]** **Make sure your game has a level.** For a dungeon game: press **Ctrl+Shift+P**, type `2D` and press **Enter**; the **2D** tab opens at the bottom. If you have not made the dungeon yet (the game says **No dungeon yet...**), pick the tile picture, click **Add tile picture**, then **Make dungeon**, as in [Lesson 2](lesson-2-top-down.md). If your dungeon is already there, do **not** click **Make dungeon** again: it replaces the dungeon, and anything you painted on it **[theory]**.
   **Why:** the export holds what is **saved in your project**. A dungeon that was never made and saved is not in it, so your friend would get a game with nothing to play.
2. **[proven]** **Save.** Press **Ctrl+S**.
3. **[proven]** **Open the Export window.** Click **File** at the top, then **Export Game**. A window called **Export Game** opens.

![Export Game: your project is already picked, and Export is at the bottom](lessons-media/lesson6-b59-window.jpg)
*Export Game: your project is already picked, and Export is at the bottom (build 59, a project called friend_dungeon)*

4. **[proven]** **Section Game.**
   - **Game** already shows the project you have open. Its list also holds the game that came with the editor, **Starter Game**.
   - **Version**: leave it (`v0.1`) or type a name such as `1.0` **[theory]** for typing.
   - **Into**: the folder the export goes into: `exports` inside your **Kreative Kompas Projects** folder. A long path is shortened with `...`; point at it to read all of it **[theory]**. **Browse...** chooses another one **[theory]**.

![The Game list: your project comes first](lessons-media/lesson6-b59-game-list.jpg)
*The Game list: your project comes first*

5. **[proven]** **Section Build for.** **This PC** is ticked. That makes a folder for the same kind of computer as yours. Leave the rest: most rows say **(needs the source)** or **(not yet)** in a download.
6. **[proven]** **Section Options.** You see it without scrolling, and you change nothing:
   - **Build it first** is greyed out in a download: "Nothing to build here: this download or install packs the programs it came with."
   - **Include assets** is greyed out in a download too: "This install can't pack art: the game will include only its own files." A Kenney dungeon needs nothing else: its pictures are in your project's folder.
   - **Include engine manual (+30 MB)** stays off: your friend plays the game, and the game never opens the manual.
   - A line starting **Sound:** may say that the engine's own sounds will be silent and why. Sound files in your game's folder always go with it.
7. **[proven]** **Press Export** and wait (about 15 seconds in the test). The line at the bottom says which step it is on.
8. **[proven]** A green line at the bottom says **Ready**; above it, **This PC** shows the packed file's place and a **Show it** button.

![Ready: the export is made](lessons-media/lesson6-b59-ready.jpg)
*Ready: the export is made*

9. **[theory]** Press **Show it**: the folder opens.
10. **Send it.** Send the packed file `<your game>-this-pc.tar.gz` (or the folder, zipped). On Linux your friend unpacks it and runs `play.sh` **[proven]** for a name without spaces; `README.txt` inside says how to start it.
   If your game's name has a space and your editor is build 59 or older, `play.sh` stops with **No such file or directory**: your friend opens a terminal in the unpacked folder and types `./"My Game"` (your game's name, in quotes) instead.
   **[theory]** for the sending itself and for Windows (`<game>.exe`).

## What your friend sees

**[proven]** for the dungeon exported above, started with `play.sh` on its own on a hidden screen, with no editor and no project folder in reach: it opens on a title menu with your game's name and **Play**, **Settings**, **Controls**, **Quit**.

![The title menu your friend sees: the game's name and Play](lessons-media/lesson6-b59-title.jpg)
*The title menu your friend sees (build 59)*

**Play** (the **Enter** key in the test) starts your dungeon:

![The exported game running on its own](lessons-media/lesson6-b59-played.jpg)
*The exported game running on its own*

- The line under the name (**A new game.**) is the description in your project's `game.json`. **[theory]** for changing it.
- The game never opens the editor: F2 does nothing and the developer panels are off. **[theory]**
- A dungeon game sent **without** a dungeon says **This game has no level yet...** to your friend, if you made the project with an editor newer than build 59. Older ones show the editor's own note, **No dungeon yet...**. Either way, go back to step 1 and send it again.
- A game made only from Kenney's CC0 art may be shared freely; keep the credit (the kits show "Art: Kenney (kenney.nl), CC0" and carry the licence file).
- If your game uses paid art, the export refuses to put it in raw; with **Include assets** it is scrambled so only this game reads it: send such a folder to friends only. **[theory]**

## If something fails

- **Your game is not in the Game list**: you have an editor older than build 43. Get the newer one.
- **A red line says a target stopped, or that nothing was exported**: the line says why in plain words. **Details**, above the Export button, holds every line the export printed.
- **A yellow NO LEVEL YET message** (editors newer than build 61): your game asks for a dungeon the project does not have. Go back to step 1, make the dungeon, **Save**, and export again. **[theory]**

## What was checked, and what is left

On 2026-11-26, build 59's download, on a hidden screen: the steps marked [proven]; the exported folder held the dungeon (`twod_project.json`) and the Kenney tile sheet; `play.sh` started it, and it showed the title menu and then the dungeon.
Also checked without a mouse the same day: a dungeon kit with the newer script showed **This game has no level yet...** without a dungeon and played normally with one, and build 59's own `play.sh` failed for a name with a space (fixed in the newer exporter).
Left: Windows, Android and Web exports, **Browse...**, **Show it**, typing a **Version**, and running the folder on a second real computer.
