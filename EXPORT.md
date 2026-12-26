# Send a game to a friend (export)

You made a game, or you want a friend to try one of the demos. You want
**one folder you can zip and send**. That is what export does. You do not
need to know any commands except one.

## The one command

Open a terminal in the engine's folder and type, for example:

```bash
tools/export chaos_buddies --assets --platform linux,windows
```

Change `chaos_buddies` to the name of your game or demo (`tools/export
--list` shows every name). To do every game and demo at once, write `all`
instead of the name.

When it is done it tells you where the folder is. For Windows:

```
dist/export/windows/chaos_buddies/            <- zip THIS folder
dist/export/windows/chaos_buddies-windows.zip <- or send this ready-made zip
```

Your friend unzips it and double-clicks `chaos_buddies.exe`. Nothing else
to install except a normal graphics driver.

## Or: from the editor

1. Open your game in the editor. The Export window starts on the **open game** (it heads the list, before your other projects and the engine's games),
   wherever its folder is (a New project in your own folders too). With no game
   open it starts on the one you exported last; with neither, it asks you to
   choose one and never picks another game for you.
2. **File > Export Game**.
3. Under **Game**, check the game, its version and the folder it goes **Into**
   (a long path is cut in the middle with "..."; hover to see all of it;
   **Browse...** picks another folder).
4. Under **Build for**, tick every target you want. One **Export** builds
   all the ticked ones, each into its own folder, and each row shows how it
   is going (building, done, failed):

   | Row | You get | Notes |
   |---|---|---|
   | This PC | `this-pc/<game>/` and an archive | the build the editor runs from; ticked at first |
   | Linux binary | `linux/<game>/` and a `.tar.gz` | built in the Ubuntu container: runs on any recent Linux |
   | Windows .exe | `windows/<game>/` and a `.zip` | **Show debug console (Windows)** appears under the list |
   | Android APK | `android/<game>-...apk` | built in the Android container; a New project (scripts only) has no Android app yet and says so |
   | Linux AppImage | `appimage/<game>-<version>-x86_64.AppImage` | one file for Linux: mark it executable and double-click; made from the Linux folder; saves go to `~/.local/share/<game>` |
   | Windows installer (.msi) | `msi/<game>-<version>.msi` | a real Windows Installer package: double-click installs for the person who runs it (no administrator), puts shortcuts in the Start menu and on the desktop, and "Apps and features" uninstalls it; made from the Windows folder |
   | Web (browser) | `web/<game>/` and `web/<game>.zip` | built with Emscripten (docs/WEB.md): upload the zip to itch.io as an HTML game, or copy the folder to a web host; greyed out when Emscripten is not installed; a New project (scripts only) is packed into the web build of its host, with only its own files (scripts, levels, data, its own assets) |
   | Nintendo Switch, PlayStation, Xbox | greyed out | each needs the platform maker's SDK, which is under NDA and given only to registered developers: it cannot be shipped or tested here |
   | macOS app, iOS app | greyed out | Apple's licence only lets a Mac build for Apple: not supported yet |

A game's name may hold spaces, quotes and accented letters (`Tom's Café Game`) in every target. The installer tool
(wixl) cannot pack some names with letters outside Latin and Greek (it stops on, for example, Japanese letters after a
space); the export then says so, and the `.zip` still works.

   Ticking **Linux AppImage** also makes the Linux folder it is packed from, and **Windows installer** the Windows
   folder. The installer files are made with wixl (msitools, LGPL), the AppImage with the AppImage project's static
   runtime (MIT) and squashfs; they are build tools, nothing of them is in your game
   (`docs/DEPENDENCIES.md`).

5. Under **Files**: every file of the project the export takes, grouped by kind (Scenes and levels, Scripts,
   3D models, Animations, Images, Sounds and music, Videos, Fonts, Data and settings), the way Godot's export
   window lists them, with where each comes from (`project`, or `cooked` for the files of its `assets/` pack
   folders, which go in only with **Include assets**) and its size. All are ticked at first: untick what should
   stay out; a kind's own box ticks or unticks all of it. From the command line, `export_game.py --game NAME
   --list-assets` prints the list as JSON and `--exclude-list FILE` (one `project:<path>` a line) leaves those out.
6. Under **Options**: **Build it first** (greyed out in a downloaded or installed engine, which has no build folder:
   it packs the programs it came with, and your scripts and files as they are now; its exports go into
   "Kreative Kompas Projects/exports" in your documents folder), and **Include assets** (the models,
   textures, animations and sounds the game uses, baked inside; ticked at first, as every
   build ships its assets like a normal release; untick it for a plain version with stand-in shapes), and **Allow loose, extractable
   assets** (off: see "One sealed file" below).
7. Press **Export**. When it ends, each finished target has a **Show it**
   button that opens its folder. **Details** holds every line the export
   printed.

## What is inside the folder

```
chaos_buddies/
  chaos_buddies.exe     the game
  *.dll                 every library the game needs (the same ones are
                        in every game's folder: that is fine)
  runtime/              the game's files: shaders, fonts, scripts
    assets.kkpack       every picture, model, animation and sound, sealed
  README.txt            how to start it
  THIRD_PARTY_LICENSES.txt   the libraries' licences (keep it with the game)
```

The engine's manual is left out, so the download is about 30 MB smaller.
**Include engine manual (+30 MB)** (on the command line `--manual`) adds it
as web pages in `runtime/manual/`: the player opens `index.html` in a
browser. The game never opens it itself, because Help > Manual belongs to
the editor and an exported game has no editor. It does not apply to a web
export.

Everything the game needs is in this one folder. It never looks at your
computer's folders (not `assets/synty`, not `KHY_ASSETS_DIR`), so it works
on a friend's PC exactly as it works on yours.

## One sealed file

Everything the game shows and plays goes into `runtime/assets.kkpack`, encrypted so only this game reads it. The folders
inside `runtime/` keep each file's **name** as an empty file (that is how the game finds it); there is nothing in them to
copy. Fonts and the optional web manual stay as they are: their licences let you pass them on.

**Allow loose, extractable assets** (`--loose-assets`) leaves them as ordinary files instead, which anyone can open. Tick
it only when the licences of everything in the game allow passing the files on, as CC0 art does (and say so to the person
you send it to). Art or sounds whose licence forbids handing out the files (most store packs; a sound pack that is
approved "packed only") need it off. Pack art that the export cooks stays cooked either way.

This is a deterrent against ordinary tools, **not copy protection** (DRM): the game must be able to read its own art, so a
determined person with a debugger can get it ([COOKED_ART.md](COOKED_ART.md) "How far the protection goes").

Where the file is **not** made yet, and the export says `!! LOOSE ASSETS`:

- **Android** and **Web** exports (their art is inside the app or the page's data file, as ordinary files; cooked pack art
  in an app stays cooked; a web export carries no licensed pack art);
- exports from a **downloaded or installed engine**, which has no cooking tool.

## What goes in: your project's folder, whole

With **Include assets**, the export ships **everything in the game's own
folder**: its levels, scripts and data, and every file in its `assets/`
(`synty/`, `animations/`, `sounds/`, `unity-store/`, `mixamo/`), cooked.
Nothing is picked and the game is not run first. What is not in the folder
does not go in.

So a project holds the **specific files it uses**, copied in one by one,
never whole packs. `python3 tools/project/gather_assets.py games/<name>`
copies what the game names (with the models' textures), and
`--add NAME` pulls in one more. The engine's own shared files (about 200 MB
in each download) go in as well.

If your friend sees a stand-in block or hears no sound, that file is not in
the project folder: add it and export again.

## One window, no black console (Windows)

A Windows game from this export opens **one window and nothing else**. There
is no black console window next to it, so a friend who double-clicks it is
not scared. What the game does is written to the **logs** folder next to the
program (the newest ten logs stay): when something goes wrong, ask your friend
for the newest `.log` file in there.

To watch the log live, either:

- open a command prompt in the game's folder and type `chaos_buddies.exe
  --console` (use your game's name): the log shows in that window; or
- put an empty file called `console` inside the `runtime` folder: a console
  window opens every time the game starts (delete the file to turn it off).

In the editor's Export window, tick **Windows .exe** and then **Show debug console (Windows)** under the list
to make the export do the second one for you; on the command line,
add `--console` to `tools/export`. It is off unless you ask for it.

Every export folder's `README.txt` says this too.

## No editor, no developer tools in a game you send

A game from this export **never** opens the editor: F2, `KHY_EDITOR=1` and the
other ways in do nothing, and the live link and the free drone camera are
off too. The `--verify` check proves it on every Linux export (it presses F2
and sets `KHY_EDITOR=1` and fails if the editor can be reached).

The **developer panels** (Ctrl+` : Rigid body, Performance, Network, Scripts
with the Lua console, and the node viewer) are off as well. A game can keep
them for whoever plays it by saying so in its `game.json`:

```json
{ "id": "my.game", "title": "My Game", "debugTools": true }
```

Default: off. (`tools/export NAME --debug-tools` does the same for one export.)
Even then, the editor stays out. A private Android app with art (`build_apk.py
--cooked`) counts as an export too: it keeps the panels only when every game
in it says `"debugTools": true` (the showcase does: its panel is one of them).

The **developer console** (~) and with it `KHY_SCENARIO` are off in every export
too. A proof app is the one exception: `build_apk.py --cooked --version-name
proof-<commit>` writes the runtime marker `proof-build`, and a run of it started
with `KHY_DEV_CONSOLE=1` (`adb shell am start ... --esa env KHY_DEV_CONSOLE=1,KHY_SCENARIO=<name>`)
gets the console, so phone proof runs can play a scenario. The log says which:
"developer console on in this proof build". A store build (`--store`) never
carries the marker, and a shipping build (`-DKHY_SHIPPING=ON`) has no console at all.

## Private! Do not publish

With the art box ticked the art is scrambled ("cooked") so only that one
game can read it, which is what the Synty licence asks. Send the folder to
friends directly. **Never** put it on a public download page.

## All the choices

| Choice | What it does |
|---|---|
| `--assets` | put the art and sounds the game uses inside |
| `--loose-assets` | leave the pictures, models and sounds as separate files anyone can open (default: one sealed file, `runtime/assets.kkpack`) |
| `--private` | a private export (proof runs on your own PCs, a copy for friends; `--assets` is private too): third-party art the paid-art check would refuse goes in as it is, named in a `!! PRIVATE EXPORT` line. Never publish it. A public export (the default) refuses paid art, checked on the file list before anything is copied; free packs (the Quaternius farm animals, CC0) go in and are named in `THIRD_PARTY_LICENSES.txt`, which is written in Python (`tools/packaging/third_party_licenses.py`), so no bash is needed |
| `--assets-dir DIR` | where your Synty packs are (default `assets/synty`) |
| `--list-assets` | print, as JSON, every file of the project the export takes, by kind (the editor's Files list), and stop |
| `--exclude-list FILE` | leave out the files named in FILE, one `project:<path>` a line (the editor's unticked rows) |
| `KHY_EXPORT_LEAVE_OUT=a,b` (environment) | files whose path holds one of these names stay out, cooked art too (a public download without a pack whose licence keeps it at home, e.g. `mixamo`). Unset: everything goes in |
| `--platform host,linux,windows,android,appimage,msi,web` | which targets (comma list; `all` for every one) |
| `--project-folder DIR` | the game's own folder, wherever it is (the editor passes the open project); without it the game is looked for in the engine's `games/` and `demos/` |
| `--out DIR` | where the folders go (default `dist/export`) |
| `--seconds N` | not used any more (the export no longer runs the game to pick art) |
| `--console` | Windows: the game opens a debug console with its log every time (off by default: one window, log in `logs/`) |
| `--debug-tools` | keep the developer panels (Ctrl+`: Lua console, node viewer); a game can ask itself with `"debugTools": true` in `game.json`; the editor is never in an export |
| `--verify` | Linux: start the finished folder on its own and fail if it opens a file outside itself, logs a warning, ships pack models its scripts do not find (`asset catalog: 0 assets`) |
| `--rebuild` | build the game first |

Only the game goes in: `runtime/` holds the folders on the allow-list (`tools/packaging/runtime_layout.py`), never
a save, a settings file, a log or a picture a run on this PC left, the `--verify` run's own included. The same list
packs the engine's downloads.

A game that uses pack art never loses it quietly. With `--assets`, an export none of whose pack models went in fails.
Without `--assets` (a game to publish: licensed art stays out) the export still finishes, and its output says
`!! WITHOUT ITS ART:` with the game's name, because it would run on stand-in blocks.

Windows and Android are built inside Docker on your PC
([BAKING.md](BAKING.md) "Once: Docker").

## For the whole set at once (every game and demo)

`tools/bake` builds everything and `tools/export all --assets
--platform linux,windows` turns it into one folder per game and demo:
`dist/export/<platform>/<name>/`. Always send files made in the same run
together: the art is cooked for one build.

## A game of scripts (a New project)

It runs in the starter game's program, and its export keeps its own `game.json`: the title menu and the window show
its name, and a game tagged `2d` loads no 3D character, so none of the 3D characters' files go into it.

## Sound in a game you send

The engine's sounds (steps, impacts, menus, `audio.event`) come from a **sound library** (docs/AUDIO.md "Sound library"):
recordings from sound packs, which are not part of the engine. A build from source with a library on the PC packs the
sounds your game uses when **Include assets** is ticked. Without a library, or from a download (it cannot pack one), those
sounds are silent, and the Export window and Details say so. Sound files in your own game's folder (played with
`audio.play("sounds/hit.wav")`) always go with it.

## From a download or an install

You do not need the engine's source or a compiler to export a game of scripts: the editor you downloaded or installed
packs its own programs, for **your kind of computer**: tick **This PC** (on Linux, "Linux binary" is the same thing), get a
folder and a packed file, and send the packed file. The other rows (Linux AppImage, Windows `.exe` and installer, Android,
Web) are greyed with the reason: they build or pack with the engine's source and Docker. **Include assets** is greyed too
(a download has no art cooking tool), so the game holds its own files, loose (**Allow loose, extractable assets** shows
ticked and greyed). Your friend on another kind of computer: export on
that kind of computer, or use an engine built from source ([the how-to](manual/howto/export-a-game.md)).

## Sounds and the check

`--verify` fails on any warning of the game's own. On a PC without a sound library, the engine's "No sound library" notice
is not one for a game of scripts that asks for no sound at all (no sound files in its folder, no "sounds" list in its
game.json, no script that plays one). A game that does play sounds still fails the check there: its sounds are not in the
export. C++ games count as playing sounds.

## If something fails

The window always says what is happening under the **Export** button: the step it is on and how long it has run (and,
after a silence, that it is still working), then **Ready**, or why nothing was made (Python 3 missing, a target's own
reason). **Details** holds every line.

A downloaded engine has no art cooking tool: **Include assets** is greyed and off, with a note that the game will include
only its own files, as separate files. From the command line, a game of scripts that lists no art packs is then exported with its own files; a
game that lists packs says it needs an engine built from source.

The command prints a line saying what went wrong. The usual ones:

- *"needs libXYZ.dll, which the build did not make"*: a library is missing
  from the build, tell whoever builds the engine.
- *"no khy_cook program"*: build once with `tools/bake --only linux` so the
  tools exist, then export again.
