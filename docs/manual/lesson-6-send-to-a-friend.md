# Lesson 6: send your game to a friend

**[theory]** Nobody has followed these steps in the editor yet; every step is read from the editor's own source
(`engine/src/modules/EditorExportUi.cpp`, `tools/packaging/export_game.py`) and from [EXPORT.md](../EXPORT.md). A step becomes
**[proven]** only after a mouse-driven run did it and its pictures were looked at.

> [!WARNING]
> **Read this first, so you are not surprised.** On 2026-11-25 three things stand between a game made in these lessons and a friend's
> computer. They are written down as gaps G27, G28 and G29 in [the gaps list](../lessons/EDITOR-GAPS.md); the steps below are the
> plan for when they are fixed.
>
> 1. **The Export Game window does not list games made with New project** (Blank, 3D base, the 2D kits). Those are "Lua-only"
>    projects that run inside the engine's starter program, and the window only lists projects with a program of their own (G27).
> 2. **Even when exported by hand, the art and the dungeon of a 2D kit game are left out:** the export copies a project's folders
>    except `assets/` (where the Kenney tile sheet lives), and not the file `twod_project.json` that holds your dungeon (G28).
> 3. **The exported starter program stopped with a crash in the one headless test I could run** (G29): see the end of this page.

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

## What I checked on 2026-11-25, and what failed

All of this was read from the code or run headless; none of it with the mouse.

- **G27, read from the code.** The window builds its list in `EditorExportUi.cpp` (`listProjects`) with `!p.library && !p.target.empty() && p.scripts.empty()`.
  A Lua-only project has a `scripts` folder (`ProjectList.cpp`: a project that names a host gets `p.scripts = <project>/scripts`), so it is
  left out of the list.
- **G28, read from the code.** `export_game.py` `overlay_project_files` copies a project's *folders* into the exported game except those
  named `assets`, `docs`, `src`, `animation`, `tools`, `build`, `tests`: a 2D kit's `assets/kenney/tilesheet.png` stays behind. It copies
  folders only, so `twod_project.json` (the dungeon you made in the 2D panel, beside `game.json`) stays behind too. The kit's Kenney
  characters and weapons live in `scripts/kenney/`, which is a folder inside `scripts/`, so those do go in.
- **What a 2D kit game needs, run headless.** The top-down kit with its dungeon, run from a folder with the Kenney art, shows the bean,
  the red beans, the HUD and the credit line "Art: Kenney (kenney.nl), CC0" (that is the picture in [Lesson 2](lesson-2-top-down.md)'s
  proof set). That run used the build's own program with the project beside it, which is what is *not* yet what a friend gets.
- **G29, run headless.** I exported the starter program with `tools/packaging/export_game.py --game starter_game --platform host` (it
  produced a 312 MB folder with the program, its libraries and `runtime/`, as the page above says), and started that folder headless in a
  virtual display. It stopped with a crash (signal 11) right after the line "first person: eyes at bone 'Head' of the mannequin", before
  any picture, with or without the kit's scripts and files placed in `runtime/games/starter_game/`. The same program run from the build
  folder runs clean. I did not test it on a real screen, so this may be the virtual display only; it is passed to the export owners.

When G27, G28 and G29 are fixed this lesson gets its pictures, and the exported 2D kit game gets its picture too.
