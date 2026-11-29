<p align="center">
  <img src="assets/branding/banner.png" alt="Khymera Engine: fuse your ideas. A product of Kreative Kompas." width="100%">
</p>

<p align="center">
  <a href="https://github.com/Khyretos/kk-engine/actions/workflows/ci.yml"><img src="https://github.com/Khyretos/kk-engine/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-blue.svg" alt="MIT licence"></a>
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white" alt="C++20">
  <img src="https://img.shields.io/badge/Vulkan-1.x-AC162C?logo=vulkan&logoColor=white" alt="Vulkan">
  <a href="https://ko-fi.com/khyretos"><img src="https://img.shields.io/badge/Ko--fi-support%20Khymera-FF5E5B?logo=ko-fi&logoColor=white" alt="Support Khymera on Ko-fi"></a>
</p>

# <img src="assets/branding/generated/app-128.png" alt="" height="40" align="top"> Khymera Engine

**Fuse your ideas.** A product of Kreative Kompas.

Khymera Engine is a modular, open-source Vulkan game engine in C++20, built from "lego
pieces": each library does one job, and every gameplay or rendering system
is a **Module** you plug into an `Application`. A game is a list of
`addModule<>()` calls.

Its code names are short: the `kke` C++ namespace, `kke_` programs and the
`./kke` launcher (also `./khymera`; [docs/BRANDING.md](docs/BRANDING.md)).

Khymera aims to be approachable for people scripting games in Lua and for
programmers writing C++ modules, while staying close to the hardware and
running on a single-core minimum spec.

> **Khymera is AI-coded.** The code is written by Claude (Anthropic) working
> directly in this repo, in small slices that are built, run and verified
> (screenshots, logs, tests) before they count as done. Read it and question
> it like any codebase you didn't write yourself.

## Features

| Area | What you get |
|---|---|
| **Core** | Module system with a clear lifecycle, fixed-timestep loop, per-module fault isolation, pause/step debugging, async logging (spdlog), thread pool |
| **Rendering** | Vulkan (volk + VMA), PBR (Cook-Torrance), 16 key lights plus up to 1024 clustered ones, soft shadow maps, contact shadows, GPU particles, instancing, frustum culling, mip maps |
| **Physics** | Jolt rigid bodies, world collision and a character controller; AMD FEMFX deformable bodies with plasticity, material fracture and Voronoi breaking; jiggle physics for bones and soft bodies |
| **Simulation** | Particle liquids (PBF) with temperature, meltable voxel solids, Gerstner ocean with buoyancy |
| **Characters** | FBX/OBJ import (ufbx), glTF 2.0 import (cgltf), skinning, animation blending, locomotion with vaulting, ledge hang and shimmy, ragdolls |
| **UI** | RmlUi (HTML/CSS-style game UI) on a custom Vulkan backend, Dear ImGui debug panels, player settings, Noto fonts with colour emoji |
| **Audio** | miniaudio output, own mixer, 3D sound, occlusion, synthesized impact sounds, a sound visualizer for deaf and hard-of-hearing players |
| **Input** | Rebindable actions for keyboard, mouse, gamepads (paddles, gyro), HOTAS and twin sticks, with hold/tap/double-tap/toggle triggers and chords |
| **Networking** | Host/join over ENet, LAN discovery, server-authoritative physics, lag/jitter/loss simulation |
| **Scripting** | Lua 5.5, Garry's Mod-style hooks and timers, hot reload, sandboxed |
| **Content** | `game.json` manifests, a marketplace index, level save/load, an asset catalog for Synty-style packs |

What is solid, partial or not started yet, system by system:
**[docs/ROADMAP.md](docs/ROADMAP.md)**. Known defects and their fixes:
**[docs/BUGS.md](docs/BUGS.md)**.

## Quick start

To just try the demos, download a Windows or Linux build from
[Releases](https://github.com/Khyretos/kk-engine/releases), unpack it and run
`./kke` (or `games/kke_demo`; on Windows `games\kke_demo.exe`)
([docs/RELEASES.md](docs/RELEASES.md)). The builds need a CPU with AVX2
(any PC from about 2013 to 2015 on): we chose the newer instruction sets for
the speed. On an older CPU a program says so at start; rebuild the engine
with the `low-end-pc` preset to run there
([docs/PLATFORMS.md, "CPUs without AVX2"](docs/PLATFORMS.md#cpus-without-avx2)).
To build from source with only the free CC0 assets (no paid pack is ever used or shipped):
`cmake --workflow --preset cc0`; with your own packs: `build-setup/build-own.sh /path/that/holds/assets`
([docs/BUILDING.md, "Two ways to build"](docs/BUILDING.md#two-ways-to-build-free-cc0-assets-only-or-your-own)).
To build from source on
Linux (Debian/Ubuntu shown; Arch and troubleshooting are in
[docs/BUILDING.md](docs/BUILDING.md)):

```bash
sudo apt-get install -y build-essential cmake ninja-build git \
    libvulkan-dev vulkan-tools mesa-vulkan-drivers glslang-tools \
    libdrm-dev libxkbcommon-dev libx11-dev libxext-dev libxrandr-dev \
    libxcursor-dev libxi-dev libxinerama-dev libwayland-dev \
    libfreetype-dev pkg-config libudev-dev libdbus-1-dev \
    libgl1-mesa-dev libegl1-mesa-dev libasound2-dev libdecor-0-dev \
    libexpat1-dev libxml2-dev

git clone https://github.com/Khyretos/kk-engine.git
cd kk-engine
cmake --workflow --preset default      # configure + build (CMake 3.25+)
cd build/bin
./kke editor          # the editor; ./kke game kke_demo plays the showcase
./kke                 # everything else there is, and how to start it
```

Every dependency is fetched from source by CMake, so the versions match on
every platform. `build/bin/` has one folder per kind (`editor/`, `games/`,
`demos/`, `tools/`, `tests/`) and `runtime/`, the shaders, fonts and assets
every program reads; a program finds it from any folder. Where everything
is, in the repository and in the build: **[docs/WHERE_IS_WHAT.md](docs/WHERE_IS_WHAT.md)**.

| Preset | What it builds |
|---|---|
| `default` | Core engine with Jolt, Lua and networking; the smallest, fastest build |
| `everything` | Adds AMD FEMFX deformable physics and the GPU profiler |
| `everything-release` | `everything`, optimized (`RelWithDebInfo`) in `build-release/`; use this to judge performance |
| `steam-deck`, `handheld-pc` | Release builds tuned for the Steam Deck and for ROG Ally / Legion Go class handhelds |
| `low-end-pc` | Old PCs without AVX2: baseline x86-64, FEMFX off |
| `android-arm64`, `android-arm64-store`, `android-x86_64` | Android (device, Google Play shipping build, emulator) |
| `web` | The web export (WebGL2, through Emscripten) |

Presets are listed in `CMakePresets.json`; the platform pages are
[docs/PLATFORMS.md](docs/PLATFORMS.md), [docs/ANDROID.md](docs/ANDROID.md) and
[docs/WEB.md](docs/WEB.md). Assets that are not CC0 (paid packs) are read from
the folder `KKE_ASSETS_DIR` names and never committed: `KKE_ASSETS_DIR=... ./kke editor`
([docs/ASSETS.md](docs/ASSETS.md)).

Windows (MinGW cross build) and Android builds run in Docker
(`docker compose -f build-setup/docker-compose.yml run --rm windows`); macOS and MSVC builds run on GitHub
Actions. Platforms, hardware targets and consoles: [docs/PLATFORMS.md](docs/PLATFORMS.md).

## What is in the box

| Part | What it is | Start it |
|---|---|---|
| **The editor** | A VS Code-style editor that opens any project folder: scene, assets, Lua and node scripts, Problems, a manual in the Help menu. It runs inside the game, so you edit the thing you are playing | `./kke editor` |
| **Games** | Complete games made with the engine, and the template you copy for your own | `./kke game NAME` |
| **Demos** | One small program per engine feature, each with its own README | `./kke demo NAME` |
| **Tools** | The `kke` launcher, the art cooker, the Lua checker, the dedicated server, benchmarks, CI checks | `./kke tool NAME` or `./kke list` |
| **Tests** | Every unit test | `./kke tests` |

`./kke` with nothing after it lists every program and how to start it. The
folders of the build and of the repository are in
[docs/WHERE_IS_WHAT.md](docs/WHERE_IS_WHAT.md).

## The editor

`./kke editor` opens the **launcher**: recent projects, every game and demo,
*Open folder* and *New game*. Open a project and the editor opens around the
running game; **F2** toggles it in any developer build. What it does today is
described panel by panel in [docs/EDITOR.md](docs/EDITOR.md); the short list:

- Build a scene: **+ Add** (shapes, lights, cameras, models, groups), components (rigid body, collider, trigger, script, breakable, sound), prefabs, and an inspector that shows every value.
- Write code: a Code tab with Lua and data checks, a node-graph view, a timeline, animation and state-machine panels, terrain, cloth, zones, the 2D panel.
- Look after the project: Problems, Output, a project health panel and history, tooltips on every control, and the manual (Help > Manual, Shift+F1).
- Ship it: **Export** bakes a game to its own folder with the libraries and only the assets it uses ([docs/EDITOR.md, "Export"](docs/EDITOR.md#export-task-66)).

## Games

`./kke game NAME` starts a game; the build puts them in `bin/games/`. Each
folder in [games/](games/README.md) has its own README.

| Start | What it is |
|---|---|
| `./kke game kke_demo` | The walkable showcase: a course where every spot shows one part of the engine, with an animated character. WASD/Shift/Space to move, V for first/third person, left click or RT to shoot, E or Y to push, Esc or Start for the menu (it plays fully on a controller), F1 for engine panels. `KKE_NET=host` / `KKE_NET=join:<address>` for multiplayer. `first_lua_game` (break the targets, only Lua) runs inside it |
| `./kke game sandbox` | Browse your asset packs, build a level on a grid, save and load it, make props breakable and throw things at them |
| `./kke game character_creator` | Make a realistic person with about 300 sliders on MakeHuman's CC0 human; save it and share it as a short code |
| `./kke game pet_companion` | You and a pug in a garden: come, sit, stay, fetch and pet it with mouse, controller or touch; it reads what you do and never gets in your way |
| `./kke game platoon` | Command a squad of six against a dug-in enemy: select, formations, take cover, focus fire, an order wheel; both sides run on the AI core |
| `./kke game climb_race` | Race up a generated mountain: pick each hold with the triggers and bumpers, manage stamina, IK hands and feet, loose rock falls; controllers press A to join (up to 4 players, split screen) and 0-5 CPU climbers |
| `./kke game racing` | Oval races of up to 24 cars (a pit lane), drifting for points and drag racing on Jolt's vehicle physics; cars dent, lose power and can be totalled; split screen and online |
| `./kke game party` | A party game of eight minigames (obstacle course, flaming jump rope, glass bridge, tug of war, red light green light, falling hex floors, sumo, hot potato) played as rounds with a podium; up to 4 on one screen, CPU beans, online, voice chat |
| `./kke game tennis` | Singles and doubles with a FEMFX rubber ball: topspin, flat, slice and lob, real scoring; split screen, CPU players, online; a sport center of ten courts (FEMFX, on in a default build) |
| `./kke game duel` | A one-on-one fist fight in a ring, best of three: jab, uppercut, knee, block, parry, dodge; knockdowns are ragdolls. Against a bot, or F2 for two players |
| `./kke game rollback_fight` | One on one online with rollback netcode: host, join by address or code, find a match on the relay, or watch; also against a bot, with a simulated 100 ms connection |
| `./kke game goblin_horde` | Hold a ruined fort against waves of goblins: crowd AI that surrounds you, waits its turn and breaks and runs (needs the goblin packs) |
| `./kke game biomes` | A camera flight through three landscapes on the engine's terrain: meadow forest, alpine valley and arid desert |
| `./kke game cookbook` | The C++ half of the [cookbook](docs/cookbook/index.md): the starter level plus the eight camera types, shake and animated mannequins |
| `./kke game kreative_destruction` | An incremental demolition game in progress: break houses, carry the pieces to the skip, get paid, buy better tools |
| `./kke game chaos_buddies` | A goofy base-destruction party game in progress (spec first, see its README) |
| `./kke editor scribble_dungeon` | A project folder for [Lesson 5](docs/manual/lesson-5-scribble-dungeon.md): one dungeon in three views with Kenney's CC0 art, built through the editor |
| `tools/new_game NAME` | Not a game: copies [games/template](games/template/README.md), a character you can walk, jump and climb with and a level in Lua, as the start of your own |
| `games/command_kit` | Not a game: the order-giving library that `pet_companion` and `platoon` share |

The character in `kke_demo` is the mannequin of Quaternius, Universal Animation Library (CC0),
<https://quaternius.itch.io/universal-animation-library>: `assets/animations/UAL1_Standard.fbx`, which is in the
repository with one 1 m climb from Quaternius, Universal Animation Library 2 (CC0),
<https://quaternius.itch.io/universal-animation-library-2>; put `UAL2.fbx` next to it for the real vault and every climb clip. Games
and demos that use Synty packs need your own copy in `assets/synty/`; paid
packs are never part of this repo ([assets/README.md](assets/README.md)).

Every game opens with the 4.5-second Khymera Engine intro. Any key
skips it, `app.setIntroEnabled(false)` turns it off, and `KKE_SKIP_INTRO=1`
skips it for one run.

## Demos

`./kke demo NAME` starts a demo (`_demo` may be left out); the build puts them
in `bin/demos/`. Each folder in [demos/](demos/README.md) says what you see and
which keys to press. Every demo shows its own feature and all the engine's
systems ([docs/DEMO_COVERAGE.md](docs/DEMO_COVERAGE.md)).

| Start | What it shows |
|---|---|
| `./kke demo anim` | Animation tools side by side |
| `./kke demo audio` | Ten listening stations, one per sound feature: rooms, a great hall, walls of wood, glass and stone, a sound round a door, footsteps, binaural, pings (headphones recommended) |
| `./kke demo cloth` | Cloth and other soft, thin things |
| `./kke demo crowd` | Thousands of people living in a small town |
| `./kke demo destruction` | Breaking things the way they really break |
| `./kke demo dungeon` | A dungeon in the dark, lit by the torch you carry |
| `./kke demo farm` | A dog on a farm; sheep, cows, pigs, horses and a fox react to you (AI core) |
| `./kke demo flying` | Stunt planes over a generated island: rings, loops and rolls, up to 4 players in split screen, gamepad, keyboard or flight stick |
| `./kke demo imgui` | Dear ImGui's full widget demo |
| `./kke demo jiggle` | Secondary motion: jelly on a plate and soft-tissue bones on a jogging character |
| `./kke demo melt` | Pour lava on ice, wax, chocolate and aluminium and watch them melt |
| `./kke demo particles` | Every particle effect |
| `./kke demo physics` | Soft and breakable objects, fracture and plasticity (AMD FEMFX, on in a default build) |
| `./kke demo procedural` | A spider, a beetle, a dog and a person walking over hills with no animation clips: procedural gaits, look-at, FABRIK, and active ragdolls |
| `./kke demo retarget_proof` | One clip each from UAL2, Mixamo and Mesh2Motion on the Vitruvian body and the Synty mannequin: the bone auto-mapper on real clips |
| `./kke demo rmlui` | The game UI toolkit: menus, settings, inventory drag and drop, HUD, and a live input tester |
| `./kke demo sea` | Ships on an open sea: drive a boat over the swell; foam floats, iron sinks |
| `./kke game starter_game` | The 2D toolkit (`two_d_demo`, Lua only): see its README |
| `./kke demo unity_import` | Unity Asset Store packs as the engine reads them |
| `./kke demo voxel` | Voxel worlds you dig and build in: a hill with caves, a sharp stone ruin, a block plot |
| `./kke demo walk` | A walk where the body reacts to the world: dunes, stairs, a tight hallway, a narrow wall, a bell to reach, a lantern to pick up |
| `./kke demo ragdoll` | Seven scenes of a powered ragdoll: stairs, a blast, a wall, hits, a ramp, eight bodies, and getting up from the back and the belly |
| `./kke demo water` | Water breaking out of a tank |
| `./kke demo wfc` | Wave Function Collapse builds a dungeon and a town block from Synty pieces while you watch, then you walk in it |
| `./kke demo worlds` | Every way the engine builds worlds, one scene per algorithm: terrain, voxels, marching cubes, dual contouring, far land, WFC |

## Tools

`./kke list` shows every program. The ones you will use first
([tools/README.md](tools/README.md) has the rest):

| Command | What it does |
|---|---|
| `./kke new NAME` / `tools/new_game NAME` | Make a game from the template |
| `./kke build`, `./kke run NAME`, `./kke bake NAME` | Build, run and bake a game (the same commands an AI agent uses, with `--json`, [docs/AGENT_TOOLS.md](docs/AGENT_TOOLS.md)) |
| `./kke tool kke_cook ...` | The art cooker |
| `./kke tool kke_lua_check FILE` | The Lua checker ([docs/LUA_CHECK.md](docs/LUA_CHECK.md)) |
| `./kke gen dungeon --seed 42` | Make a world: dungeon, wfc, city (`./kke gen list`) |
| `./kke tests` | The unit tests |
| `./kke benchmark` | Play every demo and write a hardware report ([docs/BENCHMARKS.md](docs/BENCHMARKS.md)) |
| `./kke mcp` | The same commands as an MCP server for Claude or a local model |
| `./kke install-icon` | The Khymera icon in your Linux taskbar and menu |

## Writing a game

The quickest start is the starter template: `tools/new_game my_game`
copies it (a character you can walk, jump and climb with, and a level in
Lua), and [the tutorials](https://khyretos.github.io/kk-engine/tutorials/)
grow it into a small game ([Make your own game](docs/tutorials/getting-started.md)).
[The cookbook](https://khyretos.github.io/kk-engine/cookbook/) has recipes for
the rest, from your own controls and cameras to A*, flocking and IK, each
one run by CI. Any AI assistant can help too: [AGENTS.md](AGENTS.md) and
its skills teach it the engine, whatever its size.
Under the hood a game is a list of modules:

```cpp
#include "kke/Application.h"
#include "kke/modules/GridModule.h"
#include "kke/modules/OrbitCameraModule.h"

int main() {
    kke::Application app("My Game", 1280, 720);
    app.addModule<kke::GridModule>();
    app.addModule<kke::OrbitCameraModule>();
    app.addModule<MyGameplayModule>();   // your own kke::Module
    app.run();
}
```

A module overrides the lifecycle hooks it needs (`init`, `update`,
`fixedUpdate`, `render`, `renderUi`, `onEvent`, `shutdown`) and finds other
modules with `app.getModule<T>()`. The `games/` and `demos/` folders have one working
example per system; Lua scripting is covered in
[docs/SCRIPTING.md](docs/SCRIPTING.md).

## Documentation

| Document | Contents |
|---|---|
| [Docs site](https://khyretos.github.io/kk-engine/) | Getting started, tutorials, the cookbook, guides and the Lua API reference, searchable |
| [docs/EDITOR.md](docs/EDITOR.md) | The editor, panel by panel |
| [docs/cookbook/](docs/cookbook/index.md) | Recipes, each one run by CI |
| [docs/DEMO_COVERAGE.md](docs/DEMO_COVERAGE.md) | Which demo shows which engine system |
| [docs/AGENT_TOOLS.md](docs/AGENT_TOOLS.md) | The `./kke` commands an AI agent or a script can call, with `--json` |
| [docs/ROADMAP.md](docs/ROADMAP.md) | Current state of every system and the next gap in each |
| [docs/BUGS.md](docs/BUGS.md) | Every defect found, its cause and fix |
| [docs/ACTION_PLAN.md](docs/ACTION_PLAN.md) | Everything asked for, in priority order |
| [docs/WHERE_IS_WHAT.md](docs/WHERE_IS_WHAT.md) | Where everything is, in the repository and in the build folder, and how to start it |
| [docs/BUILDING.md](docs/BUILDING.md) | Full build guide, system packages, troubleshooting |
| [docs/](docs/README.md) | Design notes per system: audio, input, movement, networking, scripting, optimization, scaling and more |
| [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md) | Every third-party library, tool and asset, its licence and what it asks of your game |
| [docs/HISTORY.md](docs/HISTORY.md) | The development log: how each system was built and verified |
| [AGENTS.md](AGENTS.md) | For AI assistants helping you make a game: skills any model can follow ([how to use them](https://khyretos.github.io/kk-engine/AI_ASSISTANTS/)) |
| [docs/AI_GUIDE.md](docs/AI_GUIDE.md) | Rules for AI agents working on the engine itself |

## Friends packages: edit a game, bake it, check it

One download per game or demo, with the art it uses cooked inside: a `.zip` for Windows and Linux (every library in the
same folder, stripped) and an `.apk` for Android. Needs Docker, the packs in `assets/synty/`, and a Linux PC. Each line
works in any shell, fish included; run them from the engine's folder.

1. Open a game in the editor (here Chaos Buddies; `play/kke` is the same program in a play folder or a download):

   ```bash
   bash -c 'build-release/bin/kke editor chaos_buddies'
   ```

2. Change what you want in the editor and save (Ctrl+S). For a game that came with the engine, the first save asks
   "Make your own copy?":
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

## Tests and CI

```bash
cmake --build build --target kke_tests && ./build/bin/tests/kke_tests
```

CI builds on every push with warnings treated as errors and runs the unit
test suite plus a headless smoke test on lavapipe. Pushing a `v*` tag builds,
tests and publishes Windows and Linux downloads ([docs/RELEASES.md](docs/RELEASES.md)).
A second workflow runs the benchmark suite on every push to `main` and
tracks the numbers over time ([docs/BENCHMARKS.md](docs/BENCHMARKS.md)).

## Contributing

Issues, pull requests and questions are welcome: start with
[docs/CONTRIBUTING.md](docs/CONTRIBUTING.md). Everyone follows the
[Code of Conduct](docs/CODE_OF_CONDUCT.md); security problems go through
[docs/SECURITY.md](docs/SECURITY.md).

## Support

Khymera is built by one person. If you want to help it exist,
[Ko-fi](https://ko-fi.com/khyretos) is the place. The plan for how Khymera
reaches people is in [docs/GO_TO_MARKET.md](docs/GO_TO_MARKET.md), and open
work is tracked as [GitHub issues](https://github.com/Khyretos/kk-engine/issues)
by milestone.

## Licence

MIT, see [LICENSE](LICENSE). Vendored and fetched libraries keep their own
licences: every library, font, tool and asset the engine uses, its licence
and what that licence asks of games made with Khymera is listed in
[docs/DEPENDENCIES.md](docs/DEPENDENCIES.md) (all permissive; nothing
copyleft is built into a game). Downloads carry every licence text in
`THIRD_PARTY_LICENSES.txt`.

**The code is open source, the brand is ours.** The Khymera Engine and Kreative
Kompas names, logos, app icon, mascot art and banner belong to Kreative Kompas
and are not part of the MIT licence: forks and games are welcome to use the code,
but not to present themselves as the official Khymera Engine or use the logos as
their own ([TRADEMARKS.md](TRADEMARKS.md)).

**A credit is appreciated**, never required: "Made with Khymera Engine by Kreative
Kompas", with a link. The line, a badge and snippets:
[Credit Khymera](docs/CREDIT_KHYMERA.md).
