# Send your game to people: Export

**File > Export Game** makes a folder and an archive of your game that someone can download and play.

![The Export Game window: the game, the targets to build for, and the files that go in, by type](media/editor/export-window.jpg)

## Export a game

1. **Game**: the game to export (the one you have open comes first). **Version** goes in the file names. **Into**
   is where it is written; **Browse...** picks another folder.
2. **Build for**: tick each place it should run. **This PC** is ticked at first; **Linux binary**, **Windows .exe**,
   **Windows installer (.msi)**, **Linux AppImage** and **Android APK** can be ticked too. The ones marked "not yet"
   are coming.
3. **Files**: everything the game uses, grouped by type (scripts, 3D models, data and settings ...), with the size.
   Untick what should not go in, open a group to pick single files, **Tick all** to take everything, **List again**
   after you change the project.
4. Press **Export**. Each target shows building, done or failed, and the window ends with where the archive is.
   **Show it** opens the folder.

Each target gets its own folder with everything the game needs beside it, so you can zip it and send it anywhere.
A game that is not built yet is built first; no terminal is needed. Windows and Android builds need Docker installed
once; the first one takes a while.

More detail: [EXPORT.md](../EXPORT.md), and [EDITOR.md](../EDITOR.md) "Export (task 66)".
