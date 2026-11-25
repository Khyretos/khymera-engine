# Export a game for Windows, Linux or Android

**File > Export Game** makes a folder and an archive of one game that a player downloads and runs. It can build for
this PC, for Windows (`.exe`) and for Android (`.apk`), all from the same window.

## 1. Open the Export window

1. Open your game in the editor ([Open the editor](open-the-editor.md)).
2. Pick **File > Export Game**.

```figure
src: ../media/howto/export-windows.jpg
caption: The Export Game window, set to make a Windows build of the showcase.
alt: The Export Game window over the running game: Game, Version, Into, For, Build it first and an Export button.
1 @ 2.6,3.2: **File > Export Game** opens this window.
2 @ 56,35.9: **Game**: every built game and demo; the one the editor runs comes first.
3 @ 48,38.6: **Version**: goes in the names of the folder and the archive.
4 @ 55,41.2: **Into**: where it is made (the repository's `dist/` unless you change it).
5 @ 52,44: **For**: This PC, Windows (.exe) or Android (.apk).
6 @ 36.3,46.7: **Build it first**: build the game before packing it.
7 @ 37.8,52.7: **Export** starts it. Each step shows in the box below.
```

## 2. Fill it in and press Export

1. Pick the **Game** and type a **Version** (`v0.1`, `1.0.0`).
2. Leave **Into** as it is, or pick another folder.
3. Pick **For**:

   | For | You get | How it is built |
   |---|---|---|
   | This PC | `<game>-<version>-linux/` and its `.tar.gz` (`.zip` on Windows) | the build the editor runs from |
   | Windows (.exe) | `<game>-<version>-windows/` with `<game>.bat` to double-click, and its `.zip` | on this PC, in the Windows build container (MinGW-w64) |
   | Android (.apk) | `<game>-<version>-android-arm64.apk` that starts the game | on this PC, in the Android build container (NDK) |

4. Keep **Build it first** ticked unless you just built it.
5. Press **Export**. The window shows each step (build, copy, the paid-art check, packing) and ends with
   **Ready: *archive***. **Show it** opens the folder. It keeps going if you close the window.

> [!IMPORTANT]
> Windows and Android need **Docker**, once ([Baking](../../BAKING.md)). The first export for each makes its build
> container, which takes 10 to 30 minutes and a few GB for Android. Later exports build only your game.

> [!WARNING]
> Paid art (store packs such as Synty) is **never** packed: the export refuses it, so a game you share can't leak a
> licence. Only the game's own files go in. Why, and what goes in: [Downloadable builds](../../RELEASES.md).

## 3. Give it to someone

- **Linux:** unpack the `.tar.gz` and run the game in it.
- **Windows:** unzip and double-click `<game>.bat`.
- **Android:** `adb install -r <file>.apk`, or copy the APK to the phone and tap it.

## From the command line

The window runs `tools/packaging/export_game.py`; you can run it yourself, for scripts and CI. The steps for
pictures and tests (`export.go`, `KKE_EDITOR_EXPORT_SHOT`, `KKE_EDITOR_EXPORT_FOR`) are in
[the editor: Export](../../EDITOR.md#export-task-66).

## Read more

- [Downloadable builds](../../RELEASES.md): what goes in a release, and why.
- [Export a game to the web](export-to-web.md): a browser version, for itch.io or your own site.
- [Android](../../ANDROID.md), [Platforms](../../PLATFORMS.md).
