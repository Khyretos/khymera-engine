# Lesson 6: send your game to a friend

**Needs build b43 or newer.** **[proven]** on a step means: on 2026-11-25 a test with the real mouse did it in the build 43 editor, exactly as someone who only downloaded it would (no engine source), and its pictures were looked at.
**[theory]** means nobody has done it that way.

You will pack your game into one folder, with its pictures inside and every library it needs, and send it. Time: about 10 minutes.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Export** | Make one folder (and a packed file of it) that runs on its own, on a computer that has nothing of ours installed. |
| **Target** | The kind of computer the folder is for: this PC, Linux, Windows (`.exe`), an Android phone. |
| **Assets** | The pictures, models and sounds of a game. |

## Steps

Start with your game open in the editor, for example the 2D dungeon of [Lesson 2](lesson-2-top-down.md) with its dungeon made.

1. **[proven]** **Save.** Press **Ctrl+S**.
2. **[proven]** **Open the Export window.** Click **File** at the top, then **Export Game**. A window called **Export Game** opens.

![Export Game: your project is already picked](lessons-media/lesson6-b43-window.jpg)
*Export Game: your project is already picked*

3. **[proven]** **Section Game.**
   - **Game** already shows the project you have open. The list also holds the engine's demos.
   - **Version**: leave it (`v0.1`) or type a name such as `1.0`. <!-- the box itself: [theory] -->
   - **Into**: the folder the export goes into: `exports` inside your **Kreative Kompas Projects** folder. **Browse...** chooses another one **[theory]**.

![The Game list: your project comes first](lessons-media/lesson6-b43-game-list.jpg)
*The Game list: your project comes first*

4. **[proven]** **Section Build for.** **This PC** is ticked. That makes a folder for the same kind of computer as yours.
   **[theory]** The other tiles (**Linux binary**, **Windows .exe**, **Android APK**, **Web**) make folders for other computers; greyed tiles say why they can not be made yet.
5. **[proven]** **Scroll down** inside the window: the **Options** and the **Export** button are below what you first see (gap G61).
   - **Build it first** is greyed out in a download: "Nothing to build here: this download or install packs the programs it came with."
   - **Include assets** is for games that use the engine's bought art packs. A Kenney dungeon does not need it; the test ticked it and the export still worked.

![Options: Build it first greyed, Include assets ticked](lessons-media/lesson6-b43-options.jpg)
*Options: Build it first greyed, Include assets ticked*

6. **[proven]** **Press Export** and wait (about 20 seconds in the test).
7. **[proven]** A green line says **Ready**, and under it **This PC** with the packed file's place and a **Show it** button.

![Ready: the export is made](lessons-media/lesson6-b43-ready.jpg)
*Ready: the export is made*

8. **[theory]** Press **Show it**: the folder opens.
9. **Send it.** Send the packed file `<your game>-this-pc.tar.gz` (or the folder, zipped). On Linux your friend unpacks it and runs `play.sh`; `README.txt` inside says how to start it.
   **[theory]** for the sending itself and for Windows (`<game>.exe`).

## What your friend sees

**[proven]** for the exported dungeon, run on its own in a test with no engine installed (a hidden screen): the game starts and shows your dungeon.

![The exported game running on its own](lessons-media/lesson6-b43-played.jpg)
*The exported game running on its own*

- The window is called **Starter Game**, not your game's name (gap G59).
- The game never opens the editor: F2 does nothing and the developer panels are off. **[theory]**
- A game made only from Kenney's CC0 art may be shared freely; keep the credit (the kits show "Art: Kenney (kenney.nl), CC0" and carry the licence file).
- If your game uses paid art, the export refuses to put it in raw; with **Include assets** it is scrambled so only this game reads it: send such a folder to friends only. **[theory]**

## If something fails

- **Your game is not in the Game list**: you have an editor older than build 43. Get the newer one.
- **A red line says a target stopped**: open **Details** at the bottom: it holds every line the export printed.

## What was checked, and what is left

Checked on 2026-11-25 on build 43: the steps marked [proven]; the exported folder held the dungeon (`twod_project.json`) and the Kenney tile sheet; the exported game ran in a virtual display.
Left: Windows, Android and Web exports, **Browse...**, **Show it**, and running the folder on a second real computer.
