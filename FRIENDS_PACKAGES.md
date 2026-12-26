# Friends packages: edit a game, bake it, check it

One download per game or demo, with the art it uses cooked inside: a `.zip` for Windows and Linux (every library in the
same folder, stripped) and an `.apk` for Android. Needs Docker, the packs in `assets/synty/`, and a Linux PC. Each line
works in any shell, fish included; run them from the engine's folder.

1. Open a game in the editor (here Chaos Buddies; `play/khy` is the same program in a play folder or a download):

   ```bash
   bash -c 'build-release/bin/khy editor chaos_buddies'
   ```

2. Change what you want in the editor and save (Ctrl+S). A game inside the engine's Git repository saves in place
   (`games/<name>/`, Git keeps the changes; try things on a branch). A game that came with a download, without the
   repository, asks on the first save "Make your own copy?":
   - **Save into the engine's files** changes `games/<name>/` (or `demos/<name>/`); bake it under the same name.
   - **Make my own copy** puts it in `~/Kreative Kompas Projects/<name>_copy`; bake `<name>_copy` (Linux and Windows
     only: a copy has no Android app yet).

3. Build once, and again after any C++ change (the first time takes an hour or more):

   ```bash
   bash -c 'tools/friends build linux windows android'
   ```

4. The bake ships **everything in the game's own folder** (`games/<name>/` with its `assets/`) and nothing from
   outside it. If you started using art from the shared packs, copy those files (not whole packs) into the game first:

   ```bash
   bash -c 'tools/friends gather chaos_buddies'
   ```

5. Bake it (your saved changes go in; no rebuild needed for them, and the game is not run):

   ```bash
   bash -c 'tools/friends bake chaos_buddies'
   ```

6. Check the downloads: each is unpacked into an empty folder; Linux is started there on software Vulkan (nothing opens
   on your screen), Windows and Android are checked for completeness (and the APK's signature):

   ```bash
   bash -c 'tools/friends verify chaos_buddies'
   ```

`all` instead of a name does every game and demo; `tools/friends list` shows the names (your projects in
`~/Kreative Kompas Projects` too). `PLATFORMS=linux` limits it to one platform, `OUT=/some/folder` picks where the
downloads go (default `dist/friends/friends-<date>/`, the zips in `zips/`, the APKs in `android/`):

```bash
bash -c 'PLATFORMS="linux windows" OUT="$HOME/friends" tools/friends bake dungeon_demo kreative_destruction'
```

A friend on Windows unzips and double-clicks `<name>.exe`; on Linux unzips and runs `./play.sh`; on Android opens the
`.apk` and allows installing from that app. Windows and Linux need a graphics driver with Vulkan 1.3. The downloads hold
paid art: send them to friends only, never upload them publicly.
