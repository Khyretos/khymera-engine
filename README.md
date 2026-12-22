<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/readme/banner-dark.png">
    <source media="(prefers-color-scheme: light)" srcset="docs/readme/banner-light.png">
    <img src="docs/readme/banner-dark.png" alt="Khymera Engine: fuse your ideas. A product of Kreative Kompas." width="100%">
  </picture>
</p>

<p align="center">
  <a href="https://engine.kreative-kompas.com/">Website</a> ·
  <a href="https://engine.kreative-kompas.com/download/">Download</a> ·
  <a href="https://engine.kreative-kompas.com/docs/">Manual</a> ·
  <a href="https://engine.kreative-kompas.com/devlog/">Devlog</a> ·
  <a href="https://engine.kreative-kompas.com/play/">Play the demo in your browser</a> ·
  <a href="docs/ROADMAP.md">Roadmap</a> ·
  <a href="https://ko-fi.com/khyretos">Support</a>
</p>

# Khymera Engine

**Fuse your ideas.** An open-source game engine where things really break. C++20 and Vulkan underneath, Lua that
reloads while you play on top, and an editor that runs inside your running game. Free and MIT-licensed: the games you
make with it are yours.

<p align="center">
  <img src="docs/website/static/media/clips/destruction-sledge.webp" alt="A stone wall cracked open where a sledgehammer hit it" width="49%">
  <img src="docs/website/static/media/demos/break-the-city.webp" alt="Break the City: a house falling into pieces next to the player" width="49%">
</p>

## What works today

- **Destruction:** wood splinters, stone crumbles, glass shatters, metal stays bent, and a building that loses its
  supports comes down.
- **Physics:** rigid bodies and vehicles ([Jolt](https://github.com/jrouwe/JoltPhysics)), soft bodies
  ([our FEMFX fork](third_party/FEMFX/KHY_FORK.md)), ropes, cloth, liquids, melting, ocean.
- **Rendering:** Vulkan with physically based light, sky, weather, water and terrain, optional ray-traced reflections
  and shadows; an OpenGL / WebGL2 path for older machines and the web.
- **Characters:** parkour movement, motion matching, retargeting, ragdolls, a character creator with about 300 sliders.
- **Editor:** scene, code with Lua checks, animation studio, node graphs, materials, terrain and export in one window.
- **Online:** host, join, join codes and LAN discovery with server-authoritative physics, rollback for fighting games;
  1,000 players measured on one machine (four servers of 250).
- **Sound, input and UI:** 3D sound with occlusion, HTML-like menus, keyboard, mouse, gamepads, flight sticks, split
  screen for four.

## How complete is it?

**0.1.0 alpha.** Everything above runs today; expect rough edges, and tell us what breaks.

| | |
|---|---|
| **Works** | Linux and Windows, the editor, more than 40 games and demos, over 5,000 automated tests |
| **In progress** | Web, Android, macOS and iOS; Direct3D 12 (not in the alpha); an editor that does everything without scripts; better bodies for the character creator; our own games Kreative Destruction and Chaos Buddies |
| **Set aside for after the alpha** | Stairs, layered clothes, sword fights, faces, servers beyond 1,000 players |

What comes next: the [roadmap](https://engine.kreative-kompas.com/roadmap/). Known defects: [docs/BUGS.md](docs/BUGS.md).

## Quick start

**Download** the alpha for Windows or Linux: <https://engine.kreative-kompas.com/download/>. You need a CPU with AVX2
(most PCs since 2013) and a Vulkan 1.3 driver.

**Or build it** (Debian or Ubuntu shown; Arch, Windows, Android and older CPUs: [docs/BUILDING.md](docs/BUILDING.md)):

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

**Make a game:** `tools/new_game my_game` copies the starter template. Then follow the
[tutorial](docs/tutorials/getting-started.md) and the [cookbook](docs/cookbook/index.md), whose recipes are run by the
tests.

## Games and demos

Everything runs with the free art in this repository. Some look better with asset packs you buy yourself; packs are
never part of it ([assets/README.md](assets/README.md)).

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

## Tools and agent skills

- **`./khy`**: one command for everything: build, test, run, export, search the manual
  ([docs/AGENT_TOOLS.md](docs/AGENT_TOOLS.md)). `./khy list` shows every tool ([tools/README.md](tools/README.md)).
- **MCP server** (`./khy mcp`): lets an AI assistant build, run and change your game while it runs.
- **Agent skills** ([AGENTS.md](AGENTS.md)): [make a game](docs/skills/make-a-game/SKILL.md),
  [Lua scripting](docs/skills/lua-scripting/SKILL.md), [explain the engine](docs/skills/explain-khy/SKILL.md),
  [check and debug](docs/skills/check-and-debug/SKILL.md), [C++ modules](docs/skills/cpp-module/SKILL.md).
- **Lessons** ([docs/lessons](docs/lessons/index.md)): every fix that taught us something, searchable.

## Contributing

Issues and pull requests are welcome: [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md),
[Code of Conduct](docs/CODE_OF_CONDUCT.md), [docs/SECURITY.md](docs/SECURITY.md). Made something with Khymera? A
[credit](docs/CREDIT_KHYMERA.md) is appreciated, never required.

> **Khymera is AI-coded.** The code is written by Claude (Anthropic) working in this repository, in small slices that
> are built, run and checked before they count as done, directed by one person. Read it and question it like any code
> you didn't write yourself.

## Licence and sources

The code is [MIT](LICENSE). **The code is open source, the brand is ours:** the Khymera Engine and Kreative Kompas
names, logos, app icon, mascot art and banners belong to Kreative Kompas and are not part of the MIT licence
([TRADEMARKS.md](TRADEMARKS.md)).

Libraries, fonts, tools and assets keep their own licences, listed with what each asks of your game in
[docs/DEPENDENCIES.md](docs/DEPENDENCIES.md); every idea learned from someone else is cited in
[docs/CREDITS.md](docs/CREDITS.md).
