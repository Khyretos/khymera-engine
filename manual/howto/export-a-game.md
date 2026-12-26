# Export a game for Windows, Linux or Android

**File > Export Game** makes one folder (and a packed file of it) that a player downloads and runs. Nothing of ours has
to be installed on their computer. It works from a downloaded engine and from one built from source; what you can make
differs:

| Your engine | What you can make |
|---|---|
| **Downloaded or installed** (no source) | a folder for **your own kind of computer**: This PC (on Linux also "Linux binary", the same thing). No compiler needed. |
| **Built from source** | every row: Linux, AppImage, Windows `.exe` and `.msi` installer, Android `.apk`, Web |

## 1. Open the Export window

1. Open your game in the editor ([Open the editor](open-the-editor.md)).
2. Pick **File > Export Game**.

```figure
src: ../media/howto/export-download.jpg
caption: The Export Game window in a downloaded engine. Your open game is picked; the rows this engine can't make are greyed and say why; Export stays at the bottom.
alt: The Export Game window: Game, Version and Into at the top, the Build for list with This PC ticked and other rows greyed, and the Export button at the bottom.
1 @ 22,12: **Game**: the game you have open is picked and heads the list.
2 @ 31,31: **Build for**: tick the rows you want. Greyed rows say why.
3 @ 19,96: **Export**, always at the bottom. The line under it says what is happening.
```

## 2. Fill it in and press Export

1. **Game**: your open game is already picked. **Version**: leave it, or type one such as `1.0`.
2. **Into**: where the export goes. A download uses `exports` in your **Kreative Kompas Projects** folder; **Browse...**
   picks another.
3. **Build for**: tick one or more boxes (point at one to read what it makes, or why it can't).

   | Row | You get |
   |---|---|
   | This PC | `this-pc/<game>/` and its `.tar.gz` (`.zip` on Windows) |
   | Linux binary | `linux/<game>/` and a `.tar.gz` |
   | Linux AppImage | `appimage/<game>-<version>-x86_64.AppImage`: one file, double-click |
   | Windows .exe | `windows/<game>/` and a `.zip`; **Show debug console (Windows)** appears under the list |
   | Windows installer (.msi) | `msi/<game>-<version>.msi`: installs with shortcuts, uninstalls from Apps and features |
   | Android APK | `android/<game>-<version>-android-arm64.apk` |
   | Web (browser) | `web/<game>.zip` for itch.io or a web host ([Export a game to the web](export-to-web.md)) |

4. **Options**:
   - **Build it first** builds the program before packing it (greyed in a download: there is nothing to build).
   - **Include assets** puts the packs' art and sounds your game uses inside, scrambled so only your game reads them.
     It is greyed in a download (it has no cooking tool): the game then holds its own files only.
   - **Include engine manual (+30 MB)** is off. Tick it only if your friend wants to read how the engine works: they
     open `runtime/manual/index.html` in a web browser. The game never opens it, and plays the same without it.
5. Press **Export**. The line under it shows the step it is on, and says it is still working during long steps. It ends
   with **Ready**, or says in plain words why nothing was made. **Show it** opens the folder; **Details** has every line.

> [!IMPORTANT]
> Windows, Android and AppImage exports need **Docker**, once ([Baking](../../BAKING.md)). The first export for each
> makes its build container, which takes 10 to 30 minutes and a few GB for Android.

> [!WARNING]
> Paid art (store packs such as Synty) never goes into an export as it is. With **Include assets** it is scrambled for
> your game only: send such a folder to friends, never publish it.

## 3. Send it to a friend

Send the **packed file**. Their computer needs only a normal graphics driver.

| They get | They do |
|---|---|
| `.zip` (Windows) | right-click > **Extract all**, open the folder, double-click `<game>.exe`. If Windows warns, choose **More info**, then **Run anyway**. |
| `.msi` (Windows) | double-click it; the game appears in the Start menu and on the desktop |
| `.tar.gz` (Linux) | unpack it and double-click `play.sh` (or run it in a terminal) |
| `.AppImage` (Linux) | mark it executable (Properties > Permissions) and double-click |
| `.apk` (Android) | copy it to the phone and tap it, or `adb install -r <file>.apk` |

Keep the folder's files together: `runtime/` and the library files next to the program are what make it start.
If it fails on their computer, ask for the newest file in the game's `logs/` folder (Windows) or the terminal's text.

## From the command line

The window runs `tools/packaging/export_game.py`; you can run it yourself, for scripts and CI
(`--project-folder` for a game outside the engine's folders). See [Send a game to a friend](../../EXPORT.md).

## Read more

- [Lesson 6: send your game to a friend](../lesson-6-send-to-a-friend.md): the same, step by step, with pictures.
- [Export a game to the web](export-to-web.md): a browser version, for itch.io or your own site.
- [Android](../../ANDROID.md), [Platforms](../../PLATFORMS.md).
