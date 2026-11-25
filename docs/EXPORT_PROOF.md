# One folder per game: the proof table

Every game and demo (rows) against every target (columns). Written by `tools/packaging/proof_table.py` from the logs of a real run; nothing here is filled in by hand.

| Game | Linux folder | Windows zip | Android APK | AppImage | Windows installer | Web (browser) |
|---|---|---|---|---|---|---|
| anim_demo | pass | pass | not run | pass | pass | - |
| audio_demo | pass | pass | not run | pass | pass | - |
| b44_2d | - | - | - | - | - | pass |
| b44_3d | - | - | - | - | - | pass |
| b44_dungeon | - | - | - | - | - | pass |
| biomes | pass | not run | not run | pass | not run | - |
| chaos_buddies | pass | pass | not run | pass | pass | - |
| character_creator | pass | not run | not run | pass | not run | - |
| climb_race | pass | pass | not run | pass | pass | - |
| cloth_demo | pass | pass | not run | pass | pass | - |
| cookbook | pass | pass | not run | pass | pass | - |
| crowd_demo | pass | not run | not run | pass | not run | - |
| destruction_demo | pass | pass | not run | pass | pass | - |
| duel | pass | pass | not run | pass | pass | - |
| dungeon_demo | pass | not run | not run | pass | pass | - |
| farm_demo | pass | pass | not run | pass | pass | - |
| flying_demo | pass | pass | not run | pass | pass | - |
| goblin_horde | pass | pass | not run | pass | pass | - |
| imgui_demo | pass | pass | not run | pass | pass | - |
| jiggle_demo | pass | pass | not run | pass | pass | - |
| kke_demo | pass | not run | not run | pass | not run | - |
| kreative_destruction | pass | pass | not run | pass | pass | - |
| melt_demo | pass | pass | not run | pass | pass | - |
| particles_demo | pass | pass | not run | pass | pass | - |
| party | pass | pass | not run | pass | pass | - |
| pet_companion | pass | pass | not run | pass | pass | - |
| physics_demo | pass | pass | not run | pass | pass | - |
| platoon | pass | pass | not run | pass | pass | - |
| procedural_demo | pass | pass | not run | pass | pass | - |
| racing | pass | pass | not run | pass | pass | - |
| rmlui_demo | pass | pass | not run | pass | pass | - |
| rollback_fight | pass | pass | not run | pass | pass | - |
| sandbox | pass | pass | not run | pass | pass | - |
| sea_demo | pass | pass | not run | pass | pass | - |
| starter_game | pass | pass | not run | pass | pass | - |
| tennis | pass | pass | not run | pass | pass | - |
| unity_import_demo | fail | fail | not run | fail | pass | - |
| voxel_demo | pass | pass | not run | pass | not run | - |
| walk_demo | pass | not run | not run | pass | not run | - |
| water_demo | pass | pass | not run | pass | pass | - |
| wfc_demo | pass | pass | not run | pass | pass | - |
| worlds_demo | pass | not run | not run | pass | not run | - |

| Totals (of 42) | Linux folder | Windows zip | Android APK | AppImage | Windows installer | Web (browser) |
|---|---|---|---|---|---|---|
| pass | 38 | 31 | 0 | 38 | 32 | 3 |
| fail | 1 | 1 | 0 | 1 | 0 | 0 |
| not run | 0 | 7 | 39 | 0 | 7 | 0 |
| - | 3 | 3 | 3 | 3 | 3 | 39 |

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

- **b44_2d** - Web: New project (2d_base kit), cold web build with all fixes: runs 109 frames, Kenney platformer draws, title menu says 'B44 2d', no console errors (only: no sound library)
- **b44_3d** - Web: New project (3d_base kit): runs 90 frames, stairs, crates, character and shadows draw, title menu says 'B44 3d', no console errors (only: no sound library)
- **b44_dungeon** - Web: New project (2d_dungeon kit): runs 138 frames, shows its 'No dungeon yet' note, title menu says 'B44 Dungeon', no console errors; the kit's note also shows behind the title menu (lessons G60)
- **biomes** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **biomes** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **character_creator** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **character_creator** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **crowd_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **crowd_demo** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **dungeon_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **kke_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **kke_demo** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **unity_import_demo** - Linux: unity_import_demo is not isolated or not clean (exit 0): outside its folder: []; warnings: ['[2026-11-25 08:37:27.153][engine][UnityImportDemo][Kreative Kompas Engine - Unity Import Demo][warning]: No Unity packs found: unpack them to assets/unity-store (tools/unity_store/unpack_unitypackage.py) or 
- **unity_import_demo** - Windows: rc 0; warnings ['No Unity packs found: unpack them to assets/unity-store (tools/unity_store/unpack_unitypackage.py) or set KKE_UNITY_STORE_DIR.']; missing []; outside []
- **unity_import_demo** - AppImage: the AppImage of unity_import_demo is not clean (exit 0; editor off: True; outside itself: []; warnings: ['[2026-11-25 09:07:48.921][engine][UnityImportDemo][Kreative Kompas Engine - Unity Import Demo][warning]: No Unity packs found: unpack them to assets/unity-store (tools/unity_store/unpack_unitypa
- **voxel_demo** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **walk_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **walk_demo** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **worlds_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **worlds_demo** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
