# One folder per game: the proof table

> Draft written while the Windows re-check and the installer tests were still running: cells that say "not run" for the installer are not tried yet, not failed.

Every game and demo (rows) against every target (columns). Written by `tools/packaging/proof_table.py` from the logs of a real run; nothing here is filled in by hand.

| Game | Linux folder | Windows zip | Android APK | AppImage | Windows installer | Web (browser) |
|---|---|---|---|---|---|---|
| anim_demo | pass | pass | not run | pass | pass | - |
| audio_demo | pass | pass | not run | pass | pass | - |
| biomes | pass | not run | not run | pass | not run | - |
| chaos_buddies | pass | pass | not run | pass | pass | - |
| character_creator | pass | not run | not run | pass | not run | - |
| climb_race | pass | pass | not run | pass | pass | - |
| cloth_demo | pass | pass | not run | pass | not run | - |
| cookbook | pass | pass | not run | pass | not run | - |
| crowd_demo | fail | not run | not run | fail | not run | - |
| destruction_demo | pass | pass | not run | pass | not run | - |
| duel | pass | pass | not run | pass | not run | - |
| dungeon_demo | pass | not run | not run | pass | not run | - |
| farm_demo | pass | pass | not run | pass | not run | - |
| flying_demo | pass | pass | not run | pass | not run | - |
| goblin_horde | pass | pass | not run | pass | not run | - |
| imgui_demo | pass | pass | not run | pass | not run | - |
| jiggle_demo | pass | pass | not run | pass | not run | - |
| kke_demo | pass | not run | not run | pass | not run | - |
| kreative_destruction | pass | pass | not run | pass | not run | - |
| melt_demo | pass | pass | not run | pass | not run | - |
| particles_demo | pass | pass | not run | pass | not run | - |
| party | pass | pass | not run | pass | not run | - |
| pet_companion | pass | fail | not run | pass | not run | - |
| physics_demo | pass | pass | not run | pass | not run | - |
| platoon | pass | pass | not run | pass | not run | - |
| procedural_demo | pass | pass | not run | pass | not run | - |
| racing | pass | pass | not run | pass | not run | - |
| rmlui_demo | pass | pass | not run | pass | not run | - |
| rollback_fight | pass | pass | not run | pass | not run | - |
| sandbox | pass | fail | not run | fail | not run | - |
| sea_demo | pass | pass | not run | pass | not run | - |
| starter_game | pass | pass | not run | pass | not run | - |
| tennis | pass | pass | not run | pass | not run | - |
| unity_import_demo | fail | fail | not run | fail | not run | - |
| voxel_demo | pass | not run | not run | pass | not run | - |
| walk_demo | pass | not run | not run | pass | not run | - |
| water_demo | pass | pass | not run | pass | not run | - |
| wfc_demo | pass | pass | not run | pass | not run | - |
| worlds_demo | pass | not run | not run | pass | not run | - |

| Totals (of 39) | Linux folder | Windows zip | Android APK | AppImage | Windows installer | Web (browser) |
|---|---|---|---|---|---|---|
| pass | 37 | 28 | 0 | 36 | 4 | 0 |
| fail | 2 | 3 | 0 | 3 | 0 | 0 |
| not run | 0 | 8 | 39 | 0 | 35 | 0 |
| - | 0 | 0 | 0 | 0 | 0 | 39 |

## What each cell means

- **Linux folder, pass:** the program was started on its own in a hidden display with an empty cache folder, ran 240 frames, opened no file outside its own folder and logged no warning or error.
- **Windows zip, pass:** unpacked from the zip in a clean folder on the Windows test PC (never wine), started as one window with no console, wrote its log into `logs/`, opened nothing outside its folder, exit code 0.
- **Android APK, not run:** the .apk was built and its contents checked for paid art; this PC has no phone or emulator to start it on.
- **AppImage, pass:** run on its own (unpacked, so no FUSE is needed), 150 frames, the editor is off, every file read is inside the AppImage or its data folder, no warnings.
- **Windows installer, pass:** installed into a clean folder on the test PC with `msiexec /qn`, the program and `runtime/` are there, the Start menu and desktop shortcuts exist, the game starts from the installed folder and exits 0, and `msiexec /x` removes the folder and the shortcuts.
- **not run, no GPU:** the test PCs only have software rendering; the biggest games (crowds, biomes, character creator, destruction ...) do not run there in useful time. Their start-up form (one window, log folder, no console) was still checked.
- **Web, -:** no web build was made yet (it needs the Emscripten build, which has not run on this PC); the export itself is in place.
- **-:** that game has no file for this target.

## Notes on the cells that are not a plain pass

- **biomes** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **biomes** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **character_creator** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **character_creator** - Installer: installs, makes both shortcuts and uninstalls clean, but the game was not run: no GPU for it on the test PC
- **cloth_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **cookbook** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **crowd_demo** - Linux: crowd_demo is not isolated or not clean (exit 0): outside its folder: []; warnings: ["[2026-11-25 08:00:48.219][engine][Models][Kreative Kompas Engine - Crowds][warning]: '/media/gaming-1/kk-engine-builds/export/linux/crowd_demo/runtime/assets/synty/POLYGON_Shops/Generic/Models/Base/SM_Bld_Base_Floo
- **crowd_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **crowd_demo** - AppImage: the AppImage of crowd_demo is not clean (exit 0; editor off: True; outside itself: []; warnings: ["[2026-11-25 08:50:14.544][engine][Models][Kreative Kompas Engine - Crowds][warning]: '/media/gaming-1/kk-engine-builds/export/_tmp/kke-appimage-fhsl0469/appimage_extracted_1e7f790d3168c5fe3b1c6530dd0ba
- **crowd_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **destruction_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **duel** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **dungeon_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **dungeon_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **farm_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **flying_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **goblin_horde** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **imgui_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **jiggle_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **kke_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **kke_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **kreative_destruction** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **melt_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **particles_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **party** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **pet_companion** - Windows: rc 0; warnings []; missing []; outside ['C:/kke-test/export/run/farm_demo/farm_demo/runtime/assets/synty/POLYGON_Dogs/Textures/PolygonDog_Coyote_01.png', 'C:/kke-test/export/run/farm_demo/farm_demo/runtime/assets/synty/POLYGON_Dogs/Textures/PolygonDog_Coyote_01.png', 'C:/kke-test/export/run/farm_demo/farm_demo/runtime/assets/synty/POLYGON_Dogs/Textures/PolygonDog_Fox_01.png', 'C:/kke-test/export/run/farm_demo/farm_demo/runtime/assets/synty/POLYGON_Dogs/Textures/PolygonDog_Fox_01.png', 'C:/kke-test/export/run/farm_demo/farm_demo/runtime/assets/synty/POLYGON_Dogs/Textures/PolygonDog_GermanShepherd_01.png']
- **pet_companion** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **physics_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **platoon** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **procedural_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **racing** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **rmlui_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **rollback_fight** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **sandbox** - Windows: rc 0; warnings []; missing []; outside ['C:/Users/windows-runner/AppData/Local/kk-engine/thumbnails/POLYGON_Prototype/0a3ba1068ee86373.png', 'C:/Users/windows-runner/AppData/Local/kk-engine/thumbnails/POLYGON_Prototype/3730d4bdec9846bf.png', 'C:/Users/windows-runner/AppData/Local/kk-engine/thumbnails/POLYGON_Prototype/ae9ee0a671949a80.png', 'C:/Users/windows-runner/AppData/Local/kk-engine/thumbnails/POLYGON_Prototype/0174d8f14960470a.png', 'C:/Users/windows-runner/AppData/Local/kk-engine/thumbnails/POLYGON_Prototype/89299fcb9599401b.png']
- **sandbox** - AppImage: the AppImage of sandbox is not clean (exit 0; editor off: True; outside itself: []; warnings: ["[2026-11-25 09:05:17.330][engine][Models][Kreative Kompas Engine - Sandbox][warning]: 'thumbnail:/media/gaming-1/kk-engine-builds/export/_tmp/kke-appimage-8_dl_9e7/appimage_extracted_50d0bd5d31348c75f250c
- **sandbox** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **sea_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **starter_game** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **tennis** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **unity_import_demo** - Linux: unity_import_demo is not isolated or not clean (exit 0): outside its folder: []; warnings: ['[2026-11-25 08:37:27.153][engine][UnityImportDemo][Kreative Kompas Engine - Unity Import Demo][warning]: No Unity packs found: unpack them to assets/unity-store (tools/unity_store/unpack_unitypackage.py) or 
- **unity_import_demo** - Windows: rc 0; warnings ['No Unity packs found: unpack them to assets/unity-store (tools/unity_store/unpack_unitypackage.py) or set KKE_UNITY_STORE_DIR.']; missing []; outside []
- **unity_import_demo** - AppImage: the AppImage of unity_import_demo is not clean (exit 0; editor off: True; outside itself: []; warnings: ['[2026-11-25 09:07:48.921][engine][UnityImportDemo][Kreative Kompas Engine - Unity Import Demo][warning]: No Unity packs found: unpack them to assets/unity-store (tools/unity_store/unpack_unitypa
- **unity_import_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **voxel_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **voxel_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **walk_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **walk_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **water_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **wfc_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
- **worlds_demo** - Windows: starts as one GUI window and writes logs/, but the game itself was not run: no GPU (too heavy for this PC's software rendering)
- **worlds_demo** - Installer: the file exists, install and uninstall were not tried on the test PC in this run
