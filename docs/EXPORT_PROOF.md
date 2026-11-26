# One folder per game: the proof table (batch 52 packaging, 2026-11-26)

Every game and demo (rows) against every target (columns). Written by `tools/packaging/proof_table.py` from the logs of a real run; nothing here is filled in by hand.

| Game | Linux folder | Windows zip | Android APK | AppImage | Windows installer | Web (browser) |
|---|---|---|---|---|---|---|
| anim_demo | pass | pass | - | pass | pass | - |
| audio_demo | pass | pass | - | pass | pass | - |
| biomes | fail | fail | - | fail | fail | - |
| chaos_buddies | fail | fail | - | fail | fail | - |
| character_creator | pass | not run | - | pass | not run | - |
| climb_race | pass | pass | - | pass | pass | - |
| cloth_demo | pass | pass | - | pass | pass | - |
| cookbook | pass | pass | - | pass | pass | - |
| crowd_demo | fail | fail | - | fail | fail | - |
| destruction_demo | pass | pass | - | pass | pass | - |
| duel | pass | pass | - | pass | pass | - |
| dungeon_demo | fail | fail | - | fail | fail | - |
| farm_demo | pass | pass | - | pass | pass | - |
| flying_demo | pass | pass | - | pass | pass | - |
| goblin_horde | pass | pass | - | pass | pass | - |
| imgui_demo | pass | pass | - | pass | pass | - |
| jiggle_demo | pass | pass | - | pass | pass | - |
| kke_demo | pass | not run | - | pass | not run | - |
| kreative_destruction | fail | fail | - | fail | fail | - |
| melt_demo | pass | pass | - | pass | pass | - |
| particles_demo | pass | pass | - | pass | pass | - |
| party | pass | pass | - | pass | pass | - |
| pet_companion | pass | pass | - | pass | pass | - |
| physics_demo | pass | pass | - | pass | pass | - |
| platoon | pass | pass | - | pass | pass | - |
| procedural_demo | pass | pass | - | pass | pass | - |
| racing | pass | pass | - | pass | pass | - |
| retarget_proof | pass | pass | - | pass | pass | - |
| rmlui_demo | pass | pass | - | pass | pass | - |
| rollback_fight | pass | pass | - | pass | pass | - |
| sandbox | pass | pass | - | pass | pass | - |
| sea_demo | pass | pass | - | pass | pass | - |
| starter_game | pass | pass | - | pass | pass | - |
| tennis | pass | pass | - | pass | pass | - |
| unity_import_demo | pass | pass | - | pass | pass | - |
| voxel_demo | fail | fail | - | fail | fail | - |
| walk_demo | fail | fail | - | fail | fail | - |
| water_demo | pass | pass | - | pass | pass | - |
| wfc_demo | fail | fail | - | fail | fail | - |
| worlds_demo | fail | fail | - | fail | fail | - |

| Totals (of 40) | Linux folder | Windows zip | Android APK | AppImage | Windows installer | Web (browser) |
|---|---|---|---|---|---|---|
| pass | 31 | 29 | 0 | 31 | 29 | 0 |
| fail | 9 | 9 | 0 | 9 | 9 | 0 |
| not run | 0 | 2 | 0 | 0 | 2 | 0 |
| - | 0 | 0 | 40 | 0 | 0 | 40 |

## The nine failing games again, and one with a spaced, accented name (2026-11-26, batch 60 with the names fixes)

The nine games that failed above (their scripts found no pack art) and a 2D project named "Zoë's Café", exported with
`--assets`; each row is written by `proof_table.py` from that game's logs.

| Game | Linux folder | Windows zip | Android APK | AppImage | Windows installer | Web (browser) |
|---|---|---|---|---|---|---|
| Zoë's Café | pass | pass | - | pass | pass | - |
| dungeon_demo | pass | pass | - | pass | pass | - |
| biomes | pass | not run | - | pass | not run | - |
| chaos_buddies | pass | pass | - | pass | pass | - |
| voxel_demo | pass | pass | - | pass | pass | - |
| walk_demo | pass | pass | - | pass | pass | - |
| wfc_demo | pass | pass | - | pass | pass | - |
| worlds_demo | pass | not run | - | pass | not run | - |
| crowd_demo | fail | not run | - | fail | not run | - |
| kreative_destruction | pass | pass | - | pass | pass | - |

- Pass cells on Windows and AppImage: both pictures looked at; they show the game with its art, the same scene on both.
- **biomes, worlds_demo** Windows: not run, the test PC's software rendering did not reach frame 200 in 10 minutes.
- **crowd_demo** Windows: not run, the same. Linux and AppImage fail: the check run read a hand-edit file this PC had
  saved in the user's data folder, which a friend's PC does not have; the checks now run with an empty data folder.

## What each cell means

- **Linux folder, pass:** the program was started on its own in a hidden display with an empty cache folder, ran 240 frames, opened no file outside its own folder and logged no warning or error.
- **Windows zip, pass:** unpacked from the zip in a clean folder on the Windows test PC (never wine), started as one window with no console, wrote its log into `logs/`, opened nothing outside its folder, exit code 0.
- **Android APK, not run:** the .apk was built and its contents checked for paid art; this PC has no phone or emulator to start it on.
- **AppImage, pass:** run on its own (unpacked, so no FUSE is needed), 150 frames, the editor is off, every file read is inside the AppImage or its data folder, no warnings.
- **Windows installer, pass:** installed into a clean folder on the test PC with `msiexec /qn`, the program and `runtime/` are there, the Start menu and desktop shortcuts exist, the game starts from the installed folder and exits 0, and `msiexec /x` removes the folder and the shortcuts.
- **not run, no GPU:** the test PCs only have software rendering; the biggest games (crowds, biomes, character creator, destruction ...) do not run there in useful time. Their start-up form (one window, log folder, no console) was still checked.
- **Web, pass:** the web zip was served by tools/packaging/web/serve.py and opened in headless Chromium (software WebGL2): the game ran 60 frames or more with no error in the browser's console, and the picture was looked at.
- **Web, -:** not exported for the web in this run.
- **-:** that game has no file for this target.

## Notes on the cells that are not a plain pass

- **biomes** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **biomes** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **biomes** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **biomes** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **chaos_buddies** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **chaos_buddies** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **chaos_buddies** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **chaos_buddies** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **character_creator** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **character_creator** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **crowd_demo** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **crowd_demo** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **crowd_demo** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **crowd_demo** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **dungeon_demo** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **dungeon_demo** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **dungeon_demo** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **dungeon_demo** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **kke_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **kke_demo** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **kreative_destruction** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **kreative_destruction** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **kreative_destruction** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **kreative_destruction** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **retarget_proof** - Not on the PC that made this export, so in none of its targets: Mesh2Motion. The game says so on screen.
- **unity_import_demo** - Needs packs: it shows Unity Asset Store packs, which can't be shipped. A pass means the exported game starts clean and says so on screen.
- **voxel_demo** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **voxel_demo** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **voxel_demo** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **voxel_demo** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **walk_demo** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **walk_demo** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **walk_demo** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **walk_demo** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **wfc_demo** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **wfc_demo** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **wfc_demo** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **wfc_demo** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **worlds_demo** - Windows: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **worlds_demo** - Installer: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks
- **worlds_demo** - Linux: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
- **worlds_demo** - AppImage: it ships pack models but its scripts found none ('asset catalog: 0 assets'): it runs on stand-in blocks (seen in its Windows run; this target's own check did not look)
