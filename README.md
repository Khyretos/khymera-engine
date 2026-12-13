<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/readme/banner-dark.png">
    <source media="(prefers-color-scheme: light)" srcset="docs/readme/banner-light.png">
    <img src="docs/readme/banner-dark.png" alt="Khymera Engine: fuse your ideas. A product of Kreative Kompas." width="100%">
  </picture>
</p>

<p align="center">
  <a href="https://engine.kreative-kompas.com/">Website</a> ·
  <a href="https://engine.kreative-kompas.com/docs/">Manual</a> ·
  <a href="https://engine.kreative-kompas.com/devlog/">Devlog</a> ·
  <a href="https://engine.kreative-kompas.com/play/">Play the demo in your browser</a> ·
  <a href="docs/ROADMAP.md">Roadmap</a> ·
  <a href="https://ko-fi.com/khyretos">Support</a>
</p>

# Khymera Engine

**Fuse your ideas.** A modular, open-source game engine in C++20 and Vulkan, with Lua scripting that reloads
while you play and its own editor built in. A product of Kreative Kompas.

Make your first game from a character that walks, jumps, vaults and climbs, in a level written in Lua.

## Why it is different

**Things really break.** [Jolt](https://github.com/jrouwe/JoltPhysics) handles rigid bodies, vehicles and
ragdolls; our fork of [AMD FEMFX](https://github.com/GPUOpen-Effects/FEMFX) (MIT) makes things bend, dent and
crack where they are hit: wood splinters, stone crumbles, glass shatters, metal stays bent. Every change to AMD's
code is listed in [KHY_FORK.md](third_party/FEMFX/KHY_FORK.md).

<p align="center">
  <img src="docs/website/static/media/clips/destruction-sledge.webp" alt="A stone wall cracked open where a sledgehammer hit it" width="49%">
  <img src="docs/website/static/media/clips/kd-claw.webp" alt="A character pulling a wooden shed apart with a claw hammer" width="49%">
</p>

**Modular by design.** A game picks the modules it needs; physics, rendering, sound, networking and UI sit behind
the engine's own interfaces, so they can work together, be swapped or be left out
([docs/BACKENDS.md](docs/BACKENDS.md)).

**Runs on modest hardware.** Without a suitable graphics card it draws on the processor (Mesa lavapipe), or with
OpenGL on older graphics chips. Measured with the physics demo drawn on the processor and held to **one CPU core** to
stand in for a weak PC: 11 frames a second on average with 475 broken pieces, 194 MB of memory; 25.5 on four cores
(debug build, early in development, [docs/PERFORMANCE_NOTES.md](docs/PERFORMANCE_NOTES.md)). Ready builds need a CPU
with AVX2 (most PCs since 2013); older ones build it themselves with the `low-end-pc` preset, without FEMFX
([docs/PLATFORMS.md](docs/PLATFORMS.md#cpus-without-avx2)).

## What you get

| Area | Highlights |
|---|---|
| **Rendering** | Vulkan: PBR, clustered lights, soft shadows, GPU particles; an OpenGL / WebGL2 path with fewer features ([docs/WEB.md](docs/WEB.md)) |
| **Physics** | Jolt, FEMFX soft bodies and breaking, jiggle physics, liquids, melting, ocean |
| **Characters** | Movement that reads the level, animation blending and motion matching, procedural gaits, ragdolls, a character creator |
| **Gameplay** | Lua with hot reload and a sandbox, an AI core for animals and soldiers, orders and formations |
| **Sound and UI** | 3D sound with occlusion, a sound visualizer for deaf players, HTML-like game menus |
| **Players** | Keyboard, mouse, gamepads, flight sticks, split screen for four, online play |
| **Platforms** | Linux and Windows; Steam Deck and handhelds; web, Android, macOS and iOS in progress ([docs/PLATFORMS.md](docs/PLATFORMS.md)) |

<p align="center">
  <img src="docs/website/static/media/racing-drift.webp" alt="Racing: a muscle car drifting past stacked containers" width="32%">
  <img src="docs/website/static/media/clips/crowd-town.webp" alt="Crowds: a town seen from above with thousands of people" width="32%">
  <img src="docs/website/static/media/flying-stunts.webp" alt="Flying: a stunt plane leaving smoke over an island" width="32%">
</p>
<p align="center"><sub>From the games and demos in this repository; some use art packs that are bought separately.</sub></p>

## The editor

**Everything built in. One window.** The editor runs on your running game: scene and inspector, a code editor with
Lua checks, node graphs, an animation studio, state machines and timelines, materials, terrain, source control,
export and an AI assistant you point at your own model. It is heading toward feature complete; panel by panel:
[docs/EDITOR.md](docs/EDITOR.md).

<p align="center">
  <img src="docs/manual/media/editor/studio-play-fixes.jpg" alt="The Animation Studio in the editor: two characters with their skeletons, a clip on the timeline and a clipping check" width="70%">
</p>

## Quick start

**Just look:** an early alpha for Windows and Linux (September 2026, still under the engine's former name) is on
[Releases](https://github.com/Khyretos/khymera-engine/releases).

**Build the current engine** on Linux (Debian or Ubuntu shown; Arch, Windows, Android and troubleshooting in
[docs/BUILDING.md](docs/BUILDING.md)):

```bash
sudo apt-get install -y build-essential cmake ninja-build git \
    libvulkan-dev vulkan-tools mesa-vulkan-drivers glslang-tools \
    libdrm-dev libxkbcommon-dev libx11-dev libxext-dev libxrandr-dev \
    libxcursor-dev libxi-dev libxinerama-dev libwayland-dev \
    libfreetype-dev pkg-config libudev-dev libdbus-1-dev \
    libgl1-mesa-dev libegl1-mesa-dev libasound2-dev libdecor-0-dev \
    libexpat1-dev libxml2-dev

git clone https://github.com/Khyretos/khymera-engine.git
cd khymera-engine
cmake --workflow --preset default      # configure and build (CMake 3.25+)
cd build/bin
./khy editor                           # the editor
./khy                                  # everything else, and how to start it
```

Every library is fetched from source by CMake. Free CC0 assets only: `cmake --workflow --preset cc0`. Other presets
(`everything`, `low-end-pc`, `steam-deck`, `web`, `android-arm64`, ...) are in `CMakePresets.json`; where everything
is: [docs/WHERE_IS_WHAT.md](docs/WHERE_IS_WHAT.md). The code names stay short: the `khy` C++ namespace, `khy_`
programs and the `./khy` launcher (also `./khymera`).

## Make a game

`tools/new_game my_game` copies the starter template; follow the
[tutorial](docs/tutorials/getting-started.md) and the [cookbook](docs/cookbook/index.md), whose recipes are run by
the tests. In C++, a game is a list of modules:

```cpp
#include "khy/Application.h"
#include "khy/modules/GridModule.h"
#include "khy/modules/OrbitCameraModule.h"

int main() {
    khy::Application app("My Game", 1280, 720);
    app.addModule<khy::GridModule>();
    app.addModule<khy::OrbitCameraModule>();
    app.addModule<MyGameplayModule>();   // your own khy::Module
    app.run();
}
```

AI assistants can help too: [AGENTS.md](AGENTS.md) teaches them the engine.

## Games and demos

Some use paid Synty art packs, which you buy yourself and keep in `assets/synty/`; without them they run with
stand-in shapes. Packs are never part of this repository ([assets/README.md](assets/README.md)). The mannequin is
from Quaternius's Universal Animation Library (CC0, <https://quaternius.itch.io/universal-animation-library>).

<details>
<summary><b>Games</b> (<code>./khy game NAME</code>)</summary>

| Start | What it is |
|---|---|
| `./khy game khy_demo` | The walkable showcase: every spot shows one part of the engine (`first_lua_game`, break the targets in Lua, runs inside it) |
| `./khy game kreative_destruction` | Break houses, carry the pieces to the skip, get paid (in progress) |
| `./khy game chaos_buddies` | A goofy base-destruction party game (in progress) |
| `./khy game climb_race` | Race up generated mountains, picking every hold |
| `./khy game battle_test` | A trainee with every weapon style: try them, and set their hands in the editor (View > Weapon Styles) |
| `./khy game break_the_city` | A game made only from a process diagram: bring half of a generated city down in three minutes |
| `./khy game racing` | Ovals, drifting and drag racing with damage |
| `./khy game tennis` | Singles and doubles with a soft rubber ball |
| `./khy game party` | Eight minigames and a podium |
| `./khy game duel` | A one-on-one fist fight |
| `./khy game rollback_fight` | Online fighting with rollback netcode |
| `./khy game goblin_horde` | Hold a fort against waves of goblins |
| `./khy game pet_companion` | You and a pug in a garden |
| `./khy game platoon` | Command a squad of six |
| `./khy game sandbox` | Build levels from your asset packs |
| `./khy game character_creator` | Make a person with about 300 sliders |
| `./khy game biomes` | A flight through three landscapes |
| `./khy game cookbook` | The C++ half of the cookbook |
| `./khy editor scribble_dungeon` | A project for lesson 5, built in the editor |
| `tools/new_game NAME` | Not a game: copies [games/template](games/template/README.md) as the start of yours |
| `games/command_kit` | Not a game: the order-giving library of `pet_companion` and `platoon` |

</details>

<details>
<summary><b>Engine demos</b> (<code>./khy demo NAME</code>)</summary>

| Start | What it shows |
|---|---|
| `./khy demo anim` | Animation tools side by side |
| `./khy demo audio` | Ten listening stations, one per sound feature |
| `./khy demo cloth` | Cloth and hair |
| `./khy demo crowd` | Thousands of people in a town |
| `./khy demo destruction` | Breaking things the way they break |
| `./khy demo dungeon` | A dungeon by torchlight |
| `./khy demo farm` | A dog on a farm of thinking animals |
| `./khy demo flying` | Stunt planes over a generated island |
| `./khy demo imgui` | The developer UI toolkit |
| `./khy demo jiggle` | Jelly and soft-tissue bones |
| `./khy demo physics_theory` | Collision shapes side by side: one wrap, convex pieces, real faces |
| `./khy demo melt` | Lava on ice, wax, chocolate and aluminium |
| `./khy demo particles` | Every particle effect |
| `./khy demo physics` | Soft and breakable objects (FEMFX) |
| `./khy demo procedural` | Creatures with no animation clips |
| `./khy demo ragdoll` | A powered ragdoll in seven scenes |
| `./khy demo ropes` | Chains, a wrecking ball on a chain, a rope bridge, a swing and tied crates (links that collide) |
| `./khy demo retarget_proof` | Animation retargeting on real clips |
| `./khy demo rmlui` | Game menus, inventory and HUD |
| `./khy demo sea` | Ships on an open sea |
| `./khy demo surf` | Surfing with friends on waves that come in sets |
| [two_d_demo](demos/two_d_demo/README.md) | The 2D toolkit, in Lua only: its page says how to run it |
| `./khy demo unity_import` | Unity Asset Store packs as the engine reads them |
| `./khy demo voxel` | Voxel worlds you dig and build in |
| `./khy demo walk` | A body that reacts to the world |
| `./khy demo water` | Water breaking out of a tank |
| `./khy demo wfc` | Wave Function Collapse worlds |
| `./khy demo worlds` | Every way the engine builds worlds |

</details>

Each folder in [games/](games/README.md) and [demos/](demos/README.md) explains its controls. Tools:
`./khy list` ([tools/README.md](tools/README.md)). Download packages with your art for friends:
[docs/FRIENDS_PACKAGES.md](docs/FRIENDS_PACKAGES.md).

## Tests and contributing

```bash
cmake --build build --target khy_tests && ./build/bin/tests/khy_tests
```

CI builds with warnings as errors and runs the tests and a software-rendered smoke test. Issues and pull requests are
welcome: [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md), the [Code of Conduct](docs/CODE_OF_CONDUCT.md) and
[docs/SECURITY.md](docs/SECURITY.md). Open work is tracked as
[GitHub issues](https://github.com/Khyretos/khymera-engine/issues); known defects in [docs/BUGS.md](docs/BUGS.md).

> **Khymera is AI-coded.** The code is written by Claude (Anthropic) working in this repository, in small slices that
> are built, run and checked before they count as done, directed by one person. Read it and question it like any code
> you didn't write yourself.

## Credit us, if you like

Made something with it? A credit is appreciated, never required:
**Made with Khymera Engine by Kreative Kompas** (<https://engine.kreative-kompas.com/>). The line, a badge and
snippets: [Credit Khymera](docs/CREDIT_KHYMERA.md).

## Licence and sources

The code is [MIT](LICENSE). **The code is open source, the brand is ours:** the Khymera Engine and Kreative Kompas
names, logos, app icon, mascot art and banners belong to Kreative Kompas and are not part of the MIT licence
([TRADEMARKS.md](TRADEMARKS.md)).

Libraries, fonts, tools and assets keep their own licences, listed with what each asks of your game in
[docs/DEPENDENCIES.md](docs/DEPENDENCIES.md); every idea learned from someone else is cited in
[docs/CREDITS.md](docs/CREDITS.md).
