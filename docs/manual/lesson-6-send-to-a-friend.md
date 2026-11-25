# Lesson 6: send your game to a friend

**[theory]** The steps below can not be followed to the end yet (see "What build 42 does" at the bottom); every step is read from the editor's own source
(`engine/src/modules/EditorExportUi.cpp`, `tools/packaging/export_game.py`) and from [EXPORT.md](../EXPORT.md). A step becomes
**[proven]** only after a mouse-driven run did it and its pictures were looked at.

> [!WARNING]
> **Read this first, so you are not surprised.** On build 42 a game made with **New project** is **not in the Export window's list** (gap G27), and the downloaded editor can not
> export at all (G58). The steps below are the plan for when those are fixed; [What build 42 does](#what-build-42-does-2026-11-25) says what happens today.

You will pack your game into one folder, with its pictures inside and every library it needs, and send it. Time: about 10 minutes,
plus a long wait the first time you build for Windows.

## What the words mean

| Word | Plain meaning |
|---|---|
| **Export** | Make one folder (and a zip of it) that runs on its own, on a computer that has nothing of ours installed. |
| **Target** | The kind of computer the folder is for: this PC, Linux, Windows (`.exe`), an Android phone. |
| **Assets** | The pictures, models and sounds of a game. |
| **Docker** | A free program that builds for other kinds of computers inside a sealed box. Windows and Android need it once. |

## Steps

1. **Save.** Press **Ctrl+S**.
2. **Open the Export window.** Click **File** at the top, then **Export Game**. A window called **Export Game** opens, with the sections
   **Game**, **Build for**, **Options** and **Details**.
3. **Section Game.**
   - **Game**: click the list and pick your game. A game that is not built yet is marked "not built yet": the export builds it first
     and you watch the build lines in the window, so no terminal is needed.
   - **Version**: leave it or type a name such as `1.0` (letters, digits, `.`, `_`, `-`). It goes in the README and the file names.
   - **Into**: the folder the export goes into. A long path is shortened in the middle with `...`; rest the mouse on it to see it all.
     Press **Browse...** to choose another folder.
4. **Section Build for.** Each kind of computer is a big tile you tick:
   - **This PC**: ticked at first. Good for trying it yourself.
   - **Linux binary**: for a friend on Linux.
   - **Windows .exe**: for a friend on Windows. Under it, **Show debug console**: leave it **off** (the game then opens one window and
     nothing else; if something goes wrong your friend sends you the newest file in the `logs` folder).
   - **Android APK**: for a phone.
   - Tiles that are greyed out (Linux AppImage, Windows installer, macOS app, iOS app) say why they are not available yet.
   Tick the ones your friend needs. One **Export** builds every ticked tile, each into its own folder.
5. **Section Options.**
   - **Build it first**: leave it on if you changed anything since the last build.
   - **Include assets**: for games that use the engine's own Synty art, animations and sounds: it cooks the ones the game really opens
     into the folder (only for friends: never publish it). A game that uses only free art you made or took (Kenney's pictures, which are
     CC0) does not need the box; its pictures are the game's own files. **[theory]**: see gap G28 for where those files must sit.
6. **Press Export.** The button turns into "Exporting...". Each tile shows *Building...*, then *Done.* or *Failed:* and the reason. The first
   build for Windows or Android makes its Docker box and takes **10 to 30 minutes** (a few GB for Android); later ones are quick.
   **Details** shows every line the export prints.
7. **Wait for "Ready".** A green line says `Ready: N targets exported.` (a red one says how many stopped, and the Details say why).
8. **Show it.** Under the line, each finished target has **Show it**, which opens its folder. For Windows you see
   `windows/<game>/` with `<game>.exe` and every `.dll` beside it, and `<game>-windows.zip` next to the folder.
9. **Send it.** Send the `.zip` (or zip the folder yourself). Your friend unzips it and double-clicks `<game>.exe`. Nothing else to install
   except a normal graphics driver. `README.txt` inside says how to start it, and where the logs are.

## What your friend will and will not see

- The game never opens the editor: F2 and the other ways in do nothing, and the developer panels are off.
- If the game uses paid art, the export **refuses** to put it in raw (a check named `art_guard` stops it); with **Include assets** the art is
  scrambled so only this one game can read it. That is why such a folder must go to friends directly and never onto a public page.
- A game made only from Kenney's CC0 art may be shared freely. Keep the credit: the kits put "Art: Kenney (kenney.nl), CC0" on the screen and
  carry `CREDITS.md` and the licence file.

## If something fails

- **"No game or demo was found next to this program"**: the window can not see your project's program: ask whoever installed the engine (the
  engine's source folder must be next to the editor).
- **A tile says "Failed:" for Windows**: Docker is probably missing. [BAKING.md](../BAKING.md) "Once: Docker" says how to set it up.
- **Your game is not in the Game list**: it is a New project game (G27). Until that is fixed, [EXPORT.md](../EXPORT.md) shows the command
  that exports a game with a program of its own.

## What build 42 does (2026-11-25)

The steps above are the plan; the export fixes that make them work are expected in build 43, and this page will be redone then. What build 42 did, tried the same day:

**With the mouse** (a 2D top-down dungeon project, then **File** > **Export Game**, on a throwaway copy of the build):

![The Export Game window on build 42](lessons-media/lesson6-b42-export-window.jpg)
*Export Game on build 42: another game is picked, and the lower sections need scrolling.*

- The **Game** list holds the engine's 31 demos and games. **The project made with New project is not in it** (G27), so it can not be exported from the window.
- **Options** (**Build it first**, **Include assets**) and **Export** are below the bottom of the window: scroll down.
- Pressing **Export** for a listed game ends with `1 target stopped: the Details below say why.` The downloaded editor has no build folder: the same export run by command says `not a CMake build directory` with **Build it first** on, and `has no bin/ folder: build the game first` with it off (G58).

**Without the mouse** (the export run by command from a source build, on a copy of the 2D kit with a dungeon, with **Include assets**):

- It finished: a folder of about 250 MB and a `.tar.gz`. The kit's `assets/kenney/tilesheet.png` and the dungeon file `twod_project.json` are inside (G28 no longer happens).
- **Include assets** needs the engine's art folder: without it the export stops with `--assets: the packs folder ... does not exist`. A game with only Kenney art does not need the box.
- The exported game started and played in a virtual display, with no crash (G29 did not happen):

![The exported game's title menu](lessons-media/lesson6-b42-export-menu.jpg)
*The title menu: it says Starter Game, not your game's name (G59), and the kit's "No dungeon yet" note shows through behind it until you press Play (G60).*

![The exported game after pressing Play](lessons-media/lesson6-b42-export-played.jpg)
*After pressing Play: the dungeon, the bean, red beans, the coin counter and Kenney's credit.*
