# Project isolation: a game reads only its own folder

**The rule (Kees, 2026-11-24).** A game or demo reads only from its own
project folder. It never reaches into a shared `assets/` folder, a path in
`KHY_ASSET_ROOT`, or a folder above it. A new project gets *copies* of the
shared basics (the universal animation library, the menu and settings UI, the
controls); anything else is a primitive (triangle, square, rectangle). The
repository's global `assets/` is a place to copy **from**, never a fallback.

## Was this one-time or systemic?

**Systemic, by design.** One lookup function (`eachAssetFolder` in
`engine/src/AssetCatalog.cpp`) is behind every `findAssetFolder`,
`findAssetFile`, `findPackFile` and `findAnimationFile` call, and it searched,
in this order:

1. the asset-folder settings (`KHY_ASSETS_DIR`, `KHY_ANIMATIONS_DIR`, ...);
2. `KHY_ASSET_ROOT`;
3. the working folder and the program's folder, **and five folders above
   each**, for `assets/...`.

(One exception, and only in the export's art recording run: the scripts'
catalog reads the whole packs folder, `KHY_RECORD_PACKS`, because the run is
what finds the files to cook into the export. An exported game ignores it.)

That was meant to make development easy (run from anywhere and the packs are
found). It is exactly what made a baked game quietly load Kees's own files:
on his PC the walk found `assets/synty` above the program, or the setting was
set, so the game worked there and showed stand-ins on a friend's PC. It also
let the editor catalog every pack in the repository when it opened a project.

## The audit (2026-11-24)

| Where | What it does |
|---|---|
| `engine/src/AssetCatalog.cpp` `eachAssetFolder` | the three-step search above: the one choke point |
| about 60 call sites | call it for packs, animations, sounds, sprites, people, kits: `engine/src/{KnownPacks,PeopleLibrary,SpriteCatalog,SoundLibrary,Application,modules/CharacterCreatorModule,modules/ScriptBindings,modules/ScriptSurfaces,modules/EditorDependenciesUi}.cpp` and the games and demos `chaos_buddies, climb_race, command_kit, cookbook, duel, goblin_horde, kreative_destruction, party, racing, sandbox, showcase, tennis, template, anim_demo, crowd_demo, destruction_demo, farm_demo, flying_demo, jiggle_demo, sea_demo, unity_import_demo`; and `tools/assets`, `tools/khy_server` |
| settings read straight from the environment | `KHY_ASSETS_DIR` (20 places), `KHY_ANIMATIONS_DIR` (20), `KHY_SYNTY_DIR` (18), `KHY_MIXAMO_DIR`, `KHY_UNITY_STORE_DIR`, `KHY_UNITY_DIR`, `KHY_SPRITES_DIR`, `KHY_SOUNDS_DIR`, `KHY_HUMANS_DIR`, `KHY_BODIES_DIR`, `KHY_KITS_DIR`, `KHY_LOCALES_DIR` |
| the build | `engine_copy_runtime_file(... ${CMAKE_SOURCE_DIR}/assets/...)` copies the shared basics (fonts, UAL1, skies, humans, prompts) into every build's `runtime/` |
| the editor | catalogs every pack it can find when a project opens (about 19,500 assets) |

## Where it stands

| Step | State |
|---|---|
| 1. Audit (this page) | done |
| 2. Every game owns its copies (only what it uses) | **next**: the export already records exactly what each game opens (`tools/export --assets`); the same list drives the copy into `games/<name>/assets/` |
| 3. Remove the fallback | **done for exported games**: the export writes `runtime/isolated`; an isolated program ignores the asset settings, `KHY_ASSET_ROOT` and the walk up the folders (`isolatedProject()` in `khy/RuntimeFolder.h`). `KHY_ISOLATE=1` turns it on for any program. The development tree still falls back until step 2 has moved every game |
| 3b. The runtime guard | **done**: `khy/Isolation.h`; every art, sound and animation read (`cooked::readAssetFile`) asks it first. Allowed: the project's own folder and the engine's `runtime/` folder, nothing else. `KHY_ISOLATE_AUDIT=<file>` (audit: the read goes ahead, each outside file is logged once and written to the file) and `KHY_ISOLATE=1` / an export (strict: the read is refused and says why). Unit tests `Isolation.*` |
| 4. A test that fails when a project opens a file outside its folder | **done for exports**: `tools/export NAME --assets --verify` (Linux) starts the finished folder on its own with `KHY_ASSET_TRACE` and fails on any file outside it or any warning; the Windows check does the same on the Windows PC. For projects in the development tree it comes with step 2 |
| 5. The editor catalogs only the open project's folder | **done**: the catalog scans the project's own `assets/synty` (the copies it owns), never the repository's; a project with no copies has no packs and the log says `python3 tools/project/isolate.py NAME` fixes that |
| 5b. The editor writes only into the open project | **done** (b48): the editor arms a write guard with the open project (`isolation::guardWrites`, `khy/Isolation.h`). Every editor panel and every file format the editor saves writes through it (`isolation::ofstream`, `makeFolders`, `rename`, `copyFile`, `checkWrite` before a picture). Allowed: the project, the user's own folders (settings, layouts, cache, temp) and a folder named on the command line. Anything else, the program's `samples/` and `runtime/` above all, is not written and logs a warning. A sample opens as before and Save keeps a copy in `<project>/dependencies/`. Tests `IsolationWrites.*`; `NoRawWritersInTheEditor` fails on a new raw writer in those files. A game never arms the guard |
| 6. The audit over every game and demo | `python3 tools/project/isolation_audit.py` runs each program with the guard in audit mode, lists the offenders in `dist/isolation/audit.md` and exits 1 when there is one; `--fix` runs isolate.py for each offender and audits again |
| 6b. A test that fails on a read the guard cannot see | **done** (G72 thread, 2026-11-26): `Isolation.NoRawReadersOrOpenSettingsInGamesAndDemos` fails on a raw `std::ifstream` / `fopen("r")` in `games/` and `demos/` and on an asset-folder setting read from the environment while isolated, unless the line says `R7 allowed` and why (the player's own save, a replay named on the command line, the owner's Unity packs). It found and fixed: six raw reads of game content (Sandbox, PlayScripting, Wildlife, TownRules, CrowdDemo) now go through `isolation::ifstream`, and `KHY_MIXAMO_DIR` (3 PlayerBody files) and `KHY_KITS_DIR` were read even in an isolated program. |
| 6c. The same rules without a build | **done** (G913, 2026-12-19): `tools/ci/check_isolation_io.py` reads the sources the way 5b's and 6b's tests do (the editor's file list comes from `tests/test_isolation.cpp`) and also refuses a raw write in `games/` and `demos/` (`std::ofstream`, `fopen` "w"/"a", `std::filesystem` rename, copy, create_directories): use `isolation::ofstream`, `makeFolders`, `rename`, `copyFile`, which write as before in a game (the guard is never armed there). Each finding names file:line; a line that does it on purpose says `R7 allowed` and why. In `gate_hand_checks.sh` and both CI files, so a cloud patch fails in seconds, not a gate round later (Known mistake 48). |

## For you

You do not need to do anything. Export a game (`tools/export NAME --assets`)
and the folder you get reads only itself. If it works on your PC, it works on
a friend's.

## The engine's own pages (2026-11-26)

The PC's audit of b61 found 37 of 41 programs reading `engine/ui/game_shell.rml` or `engine/ui/demo_panel.rml` from the source checkout: the menus and the demo panel every program shows were read from `engine/ui/` next to the repository. They are read from the build's `runtime/ui/` now (`khy::uipages::sourcePath`, copied by `engine/CMakeLists.txt`), and the test `Isolation.TheEnginesOwnPagesAreReadFromTheRuntimeFolderNotTheSourceCheckout` fails when a page is read from anywhere else. `isolation_audit.py` records a program that runs past `--timeout` (default 900 s) as "timed out" and goes on with the next one.
