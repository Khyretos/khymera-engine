# Lesson 6: send your game to a friend

**Needs build b43 or newer.** **[proven]** on a step means: on 2026-11-25 a test that points and clicks inside the editor (not with a physical mouse) did it in the build 43 and build 44 editors, exactly as someone who only downloaded it would (no engine source), and its pictures were looked at.
**[theory]** means nobody has done it that way.
**[refactor]** means it was proven that way, and the Export window has changed since: the step is written for the new window (builds after b46) and waits for a new mouse test. Its pictures come from a test that drove the new window with editor commands, not the mouse.

You will pack your game into one folder, with its pictures inside and every library it needs, and send it. Time: about 10 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Export** | Make one folder (and a packed file of it) that runs on its own, on a computer that has nothing of ours installed. |
| **Target** | The kind of computer the folder is for: this PC, Linux, Windows (`.exe`), an Android phone. |
| **Assets** | The pictures, models and sounds of a game. |

## Steps

Start with your game open in the editor, for example the 2D dungeon of [Lesson 2](lesson-2-top-down.md) with its dungeon made.

1. **[theory]** **Make sure your game has a level.** For a dungeon game: open the **2D** tab at the bottom. If you have not made the dungeon yet (the game says **No dungeon yet...**), add the tile picture and click **Make dungeon**, as in [Lesson 2](lesson-2-top-down.md). If your dungeon is already there, do **not** click it again: it replaces the dungeon, and anything you painted on it.
   **Why:** the export holds what is **saved in your project**. A dungeon that was never made and saved is not in it, so your friend would get a game with nothing to play.
2. **[proven]** **Save.** Press **Ctrl+S**.
3. **[proven]** **Open the Export window.** Click **File** at the top, then **Export Game**. A window called **Export Game** opens.

![Export Game: your project is already picked, and Export is at the bottom](lessons-media/lesson6-b46-window.jpg)
*Export Game: your project is already picked, and Export is at the bottom (newer window, a 2D game called My Flat Game)*

4. **[refactor]** **Section Game.**
   - **Game** already shows the project you have open. The list may also hold finished games you downloaded **[theory]**.
   - **Version**: leave it (`v0.1`) or type a name such as `1.0`. <!-- the box itself: [theory] -->
   - **Into**: the folder the export goes into: `exports` inside your **Kreative Kompas Projects** folder. A long path is shortened with `...`; point at it to read all of it **[theory]**. **Browse...** chooses another one **[theory]**.

![The Game list: your project comes first](lessons-media/lesson6-b44-game-list.jpg)
*The Game list: your project comes first (build 44's window)*

5. **[refactor]** **Section Build for.** **This PC** is ticked. That makes a folder for the same kind of computer as yours.
   In a download the other rows are greyed and say **(needs the source)** or **(not yet)**; point at one to read why **[theory]**.
6. **[refactor]** **Section Options.** You see it without scrolling, and you change nothing:
   - **Build it first** is greyed out in a download: "Nothing to build here: this download or install packs the programs it came with."
   - **Include assets** is greyed out in a download too: "This install can't pack art: the game will include only its own files." A Kenney dungeon needs nothing else: its pictures are in your project's folder.
   - **Include engine manual (+30 MB)** stays off: your friend plays the game, and the game never opens the manual. <!-- the box itself: [theory] -->
   - A line starting **Sound:** may say that the game will be silent and why. Sound files in your game's folder always go with it.

7. **[refactor]** **Press Export** and wait (10 to 20 seconds in the tests). The line beside the button says which step it is on.
8. **[refactor]** A green line at the bottom says **Ready**; above it, **This PC** shows the packed file's place and a **Show it** button.

![Ready: the export is made](lessons-media/lesson6-b46-ready.jpg)
*Ready: the export is made*

9. **[theory]** Press **Show it**: the folder opens.
10. **Send it.** Send the packed file `<your game>-this-pc.tar.gz` (or the folder, zipped). On Linux your friend unpacks it and runs `play.sh`; `README.txt` inside says how to start it.
   If your game's name has a space and your editor is build 59 or older, `play.sh` stops with **No such file or directory**: your friend opens a terminal in the unpacked folder and types `./"My Game"` (your game's name, in quotes) instead.
   **[theory]** for the sending itself and for Windows (`<game>.exe`).

## What your friend sees

**[proven]** for the exported dungeon from build 44, run on its own in a test where the engine's folders were hidden (a hidden screen): the window is named after your game, and it opens on a title menu with your game's name and **Play**, **Settings**, **Controls**, **Quit**.

![The title menu your friend sees: the game's name and Play](lessons-media/lesson6-b44-title.jpg)
*The title menu your friend sees (build 44; the faint note behind it is gap G60)*

**Play** (the **Enter** key in the test) starts your dungeon:

![The exported game running on its own](lessons-media/lesson6-b44-played.jpg)
*The exported game running on its own*

- The line under the name (**A new game.**) is the description in your project's `game.json`. **[theory]** for changing it.
- Newer builds put a dark panel behind the title menu so it reads on light levels **[theory]** for the dungeon.
- In build 44 an editor note (**No dungeon yet...**) shows faintly behind the title menu although your dungeon is there; it is gone once you press **Play** (gap G60, fixed in newer kits). In build 43 the window and menu said **Starter Game** instead of your game's name.
- The game never opens the editor: F2 does nothing and the developer panels are off. **[theory]**
- A dungeon game sent **without** a dungeon says **This game has no level yet...** to your friend, if you made the project with an editor newer than build 59. Older ones show the editor's own note, **No dungeon yet...**. Either way, go back to step 1 and send it again.
- A game made only from Kenney's CC0 art may be shared freely; keep the credit (the kits show "Art: Kenney (kenney.nl), CC0" and carry the licence file).
- If your game uses paid art, the export refuses to put it in raw; with **Include assets** it is scrambled so only this game reads it: send such a folder to friends only. **[theory]**

## If something fails

- **Your game is not in the Game list**: you have an editor older than build 43. Get the newer one.
- **A red line says a target stopped, or that nothing was exported**: the line says why in plain words. **Details**, above the Export button, holds every line the export printed.

## What was checked, and what is left

Checked on 2026-11-25 on builds 43 and 44: the steps marked [proven]; the exported folder held the dungeon (`twod_project.json`) and the Kenney tile sheet; the exported game ran in a virtual display.
Since then the Export window changed (steps marked [refactor]).
Step 1 was added on 2026-11-26, after a build 59 run showed that a dungeon game exported without its dungeon had nothing to play. The same day, on build 59's download with a hidden screen and no mouse: a dungeon kit with the newer script showed **This game has no level yet...** without a dungeon and played normally with one, and build 59's own `play.sh` failed for a name with a space (fixed in the newer exporter).
Left: a mouse test of the new window, Windows, Android and Web exports, **Browse...**, **Show it**, and running the folder on a second real computer.
