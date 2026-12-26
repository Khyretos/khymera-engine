# The book's contents

<!--
This list is the manual's table of contents: the parts and chapters down the left side of every page, in this order.
tools/docs_site/book.py reads it to build the offline manual (runtime/manual/, Help > Manual) and the website.

  ## Part title {icon=tabler-name}       a part of the book (icons: tools/docs_site/book/icons.json)
  > One or two lines about the part.     shown on the part's first page
  - [Title](page.md)                     a chapter; indent two spaces for a section inside it
  - [Title](folder/index.md) {all}       the page plus every page in its folder, grouped by sub-folder
  - [Title](../demos/index.md) {demos}   the page plus one page per games/<name>/README.md and demos/<name>/README.md

Paths are relative to this file. A page under docs/ that is not listed here still gets built, under
"More pages" at the end, so nothing is ever lost; the check (manual.py check) lists them so they find a place.
The idea of one Markdown file for the contents comes from mdBook's SUMMARY.md (https://rust-lang.github.io/mdBook/).
-->

## Getting started {icon=rocket}
> What the engine is, how to install it, and the ideas everything else builds on. Start here if this is your first day.

- [About this manual](index.md)
- [The engine at a glance](../index.md)
- [Install Khymera Engine](../INSTALL.md)
- [Branding: the name, the logo, the icon](../BRANDING.md)
- [Credit Khymera](../CREDIT_KHYMERA.md)
- [Install and build](../BUILDING.md)
- [Where is what](../WHERE_IS_WHAT.md)
- [Projects: what a game folder is](projects.md)
  - [Project layout](../PROJECTS.md)
- [Anatomy of a demo](demo-anatomy.md)
- [Make games with an AI assistant](../AI_ASSISTANTS.md)
- [Questions answered here](faq.md)
- [Lesson 0: open the editor](lesson-0-open-the-editor.md)
- [Lesson 0b: a floor, a cube and a ball, no code](lesson-0b-shapes-and-physics.md)
- [Lesson 0c: what is a cube made of?](lesson-0c-what-is-a-cube-made-of.md)
- [Lesson 0d: make the cube a player](lesson-0d-make-the-cube-a-player.md)
- [Lesson 0e: add a goal and a score](lesson-0e-goal-and-score.md)
- [Lesson 0f: an enemy that chases you](lesson-0f-enemy-that-chases-you.md)
- [Lesson 0g: a moving platform and background sound](lesson-0g-moving-platform-and-sound.md)
- [Lesson 1 (coding): the 3D base from nothing](lesson-1-3d-base.md)
- [Lesson 2 (coding): a dungeon from above](lesson-2-top-down.md)
- [Lesson 3 (coding): the dungeon on the diagonal](lesson-3-isometric.md)
- [Lesson 4 (coding): a dungeon from the side](lesson-4-side-scroller.md)
- [Lesson 5 (coding): Scribble Dungeon in three views](lesson-5-scribble-dungeon.md)
- [Lesson 6: send your game to a friend](lesson-6-send-to-a-friend.md)
- [Lesson 7: give the editor an AI helper](lesson-7-ai-helper.md)
- [Series 2: the same games with nodes (draft)](lessons-series2-nodes.md)
- [Series 2, lesson 1: the 3D base with nodes](lesson-n1-3d-base-nodes.md)
- [Series 2, lesson 2: a dungeon room from above, with nodes](lesson-n2-top-down-nodes.md)
- [Series 2, lesson 3: a small 2D side game with nodes](lesson-n3-side-scroller-nodes.md)
- [Series 2, lesson 4: the isometric game with nodes](lesson-n4-isometric-nodes.md)
- [The lessons plan](lessons-plan.md)

## Your first game {icon=device-gamepad-2}
> From a fresh folder to a game you made yourself, one small step at a time. Every step shows what you should see.

- [Make your own game](../tutorials/getting-started.md)
- [Tutorials](../tutorials/index.md)
  - [1. Walk around](../tutorials/01-walk-around.md)
  - [2. Break things](../tutorials/02-break-things.md)
  - [3. Script a pickup](../tutorials/03-pickups.md)
  - [4. Add sound](../tutorials/04-sound.md)
- [Play to make](../PLAY_TO_MAKE.md)

## How-to guides {icon=list-check}
> Short, numbered steps for one job each, with pictures that show where to click.

- [All how-to guides](howto/index.md)
- [Open the editor and a project](howto/open-the-editor.md)
- [Make a new game](howto/new-game.md)
- [Declare a function and hook an event](howto/declare-a-function.md)
- [Check your code (validation)](howto/code-validation.md)
- [Let players move the HUD](howto/let-players-move-the-hud.md)
- [Make a charge ring for an action](howto/make-a-charge-ring.md)
- [Find anything: Search Everything](howto/search-everything.md)
- [Export a game for Windows, Linux or Android](howto/export-a-game.md)
- [Export a game to the web](howto/export-to-web.md)
- [Send a game to a friend (export)](../EXPORT.md)
- [Proof table: every game on every target](../EXPORT_PROOF.md)
- [Project isolation: a game reads only its own folder](../ISOLATION.md)
- [Game nodes: build a game with nodes](../NODES.md)
- [UUIDs: a name that never changes (assets and placed things)](../UUIDS.md)
- [The project registry: the hidden .khy folder, the analyzer, history](../PROJECT_REGISTRY.md)
- [Use the manual and the API reference](howto/use-the-manual.md)

## The editor {icon=layout-dashboard}
> The editor runs inside your game: what each panel does, how to edit, save and look at things while the game runs.

- [The editor in short](editor.md)
  - [Animation Studio: look at, fix and pose animations](editor-animation-studio.md)
  - [Material Editor: change what things look like and are made of](editor-materials.md)
  - [Motion Recorder: what code does to a pose](editor-motion-recorder.md)
  - [Source Control: keep your work safe](editor-source-control.md)
  - [Export: send your game to people](editor-export.md)
- [The live editor, in full](../EDITOR.md)
- [The editor UI rule book](../editor-ui-guidelines.md)
- [Wires: connect things without code](../WIRES.md)
- [Trigger areas (zones)](../ZONES.md)
- [Blockout levels](../LEVEL.md)
- [Paths, roads, streams and walls](../PATHS.md)
- [Scenes](../SCENES.md)
- [The settings panel](../DEMO_PANEL.md)
- [Timelines and cutscenes](../TIMELINE.md)
- [Sound graph](../SOUND_GRAPH.md)
- [Material graphs](../MATERIAL_GRAPH.md)
- [The path-traced reference view](../PATH_TRACE.md)

## Scripting in Lua {icon=code}
> Most of a game is Lua: the level, the rules, the controls and the screens. Scripts reload the moment you save.

- [Scripting in Lua](../SCRIPTING.md)
- [Checking Lua scripts](../LUA_CHECK.md)
- [The built-in file checker](../CODE_CHECK.md)
- [Data files (JSON and YAML)](../DATA_FILES.md)
- [State machines](../STATE_MACHINES.md)
- [Game processes](../PROCESS.md)
- [Examples](../EXAMPLES.md)
- [The Lua skill (for people and AI)](../skills/lua-scripting/SKILL.md)

## C++ and modules {icon=brand-cpp}
> When Lua is not enough: game modules, new Lua functions, the engine API games may use, and how to plug in or replace a part.

- [The engine API for games](new-apis.md)
- [The C++ skill: modules, bindings, tests](../skills/cpp-module/SKILL.md)
- [Override, replace and plug in](../OVERRIDE_AND_PLUG_IN.md)
- [C++ hot reload](../HOT_RELOAD.md)
- [DLC and mods](../MODDING.md)
- [Architecture for contributors](../AI_GUIDE.md)

## Engine systems {icon=cpu}
> Each system of the engine: what it does, how to use it from Lua and C++, which demo shows it.

- [Rendering and looks](../RENDERING_PRINCIPLES.md)
  - [Moods: sky, fog, look](../MOODS.md)
  - [Levels of detail](../LOD.md)
  - [Lightmaps for still levels](../LIGHTMAPS.md)
  - [Decals](../DECALS.md)
  - [Particle effects](../PARTICLE_EFFECTS.md)
  - [Impact feedback: shake, hit-stop, speed lines](../IMPACT.md)
  - [Anime characters](../ANIME.md)
  - [Hair](../HAIR.md)
  - [Drop-in vendor upscalers](../UPSCALER_PLUGINS.md)
- [Physics and destruction](../PHYSICS_BRIDGE.md)
- [Shape fitting](../SHAPE_FIT.md)
  - [Materials: what things are made of](../MATERIALS.md)
  - [Breakable props](../BREAKABLES.md)
  - [Ragdolls](../RAGDOLLS.md)
  - [Cloth](../CLOTH.md)
  - [Jiggle physics](../JIGGLE.md)
  - [Vehicles](../VEHICLES.md)
  - [Hitboxes](../HITBOXES.md)
  - [Kontact: exact contact, no hand-made hitboxes](../KONTACT.md)
  - [Things made of parts](../PARTS.md)
  - [Time steps: real time to simulation ticks](../TIMESTEP.md)
- [Animation and characters](animation.md)
  - [Animation player](../ANIMATION_PLAYER.md)
  - [Procedural animation](../PROCEDURAL_ANIMATION.md)
  - [Changing and testing the procedural animation](../PROCEDURAL_ANIMATION_GUIDE.md)
  - [Motion matching](../MOTION_MATCHING.md)
  - [ALS-style locomotion](../LOCOMOTION_ALS.md)
  - [Movement](../MOVEMENT.md)
  - [Camera see-through](../CAMERA_SEE_THROUGH.md)
  - [Facial animation](../FACIAL_ANIMATION.md)
  - [Auto-rigging a body](../AUTO_RIG.md)
  - [Humans](../HUMANS.md)
  - [Outfits](../OUTFITS.md)
  - [Equipment and body awareness](../EQUIPMENT.md)
- [Gameplay and AI](../AI.md)
  - [Melee combat and crowds](../COMBAT.md)
  - [Weapon forms: a fighting style as a file](../WEAPON_FORMS.md)
  - [Using things (interaction)](../INTERACTION.md)
  - [The pickup callout](../CALLOUT.md)
  - [Commands and orders](../COMMANDS.md)
  - [Big crowds](../BIG_CROWDS.md)
  - [A living town](../LIVING_TOWN.md)
  - [Wildlife](../WILDLIFE.md)
- [Worlds and levels](../WORLD_GENERATORS.md)
  - [Terrain](../TERRAIN.md)
  - [Procedural worlds](../PROCEDURAL_WORLDS.md)
  - [Cities as data](../CITY.md)
  - [House kit](../HOUSE_KIT.md)
  - [Wave Function Collapse](../WFC.md)
  - [Dungeon rule book](../DUNGEON_RULES.md)
  - [Rule books](../RULE_BOOKS.md)
  - [Regional styles](../REGIONAL_STYLES.md)
  - [Dependency graphs](../DEPENDENCY_GRAPHS.md)
  - [Kit tags](../KITS.md)
  - [Voxels](../VOXELS.md)
  - [Surf spots, breaking waves and surfers](../SURF.md)
  - [2D games](../TWO_D.md)
- [Input, screens and sound](../INPUT.md)
  - [Touch controls](../TOUCH.md)
  - [Virtual keyboard and controller](../VIRTUAL_INPUT.md)
  - [The in-game code editor](../IN_GAME_CODE.md)
  - [Menus, pause and settings](../GAME_SHELL.md)
  - [Players move the HUD](../HUD_LAYOUT.md)
  - [Every setting, and what it does](../SETTINGS_REFERENCE.md)
  - [Start menu and joining](../LOBBY.md)
  - [Languages and right to left](../LOCALIZATION.md)
  - [Accessibility](../ACCESSIBILITY.md)
  - [Audio](../AUDIO.md)
  - [VR headsets](../XR.md)
- [Networking and saving](../NETWORKING.md)
  - [Hosting a server](../SERVER_HOSTING.md)
  - [Determinism](../DETERMINISM.md)
  - [Saving games](../SAVING.md)
  - [Saving data](../STORAGE.md)
  - [Anti-cheat](../ANTI_CHEAT.md)
  - [Kreative DRM](../DRM.md)
- [Assets and baking](../ASSETS.md)
- [What the editor imports](../IMPORT_SUPPORT.md)
  - [Baking every download](../BAKING.md)
  - [Baked data (.kkb)](../BAKING_DATA.md)
  - [Cooked art](../COOKED_ART.md)
  - [Baking for friends](../BAKING_FOR_FRIENDS.md)
  - [Friends packages: edit, bake, check](../FRIENDS_PACKAGES.md)

## Cookbook {icon=chef-hat}
> Tested recipes you can copy, from a first script to A*, boids and IK; one page per kind of game; every demo explained.

- [The cookbook](../cookbook/index.md)
  - [First steps](../cookbook/first-steps.md)
  - [Input](../cookbook/input.md)
  - [Moving things](../cookbook/moving.md)
  - [Cameras](../cookbook/cameras.md)
  - [Gameplay](../cookbook/gameplay.md)
  - [Algorithms](../cookbook/algorithms.md)
  - [Animation and IK](../cookbook/animation.md)
  - [Physics](../cookbook/physics.md)
  - [Sound](../cookbook/audio.md)
  - [The world](../cookbook/world.md)
  - [People and creatures](../cookbook/ai.md)
  - [Game systems](../cookbook/systems.md)
  - [2D games](../cookbook/twod.md)
  - [Multiplayer](../cookbook/networking.md)
  - [Play to make](../cookbook/play-to-make.md)
  - [C++](../cookbook/cpp.md)
- [Make this kind of game](make/index.md) {all}
- [The demos and games](../demos/index.md) {demos}

## AI assistant, CLI and MCP {icon=robot}
> Make games by talking to your own AI model, and drive the engine from a script, the command line or an AI agent.

- [Agents, CLI and MCP](agents.md)
- [Driving the engine: commands, MCP, live link](../AGENT_TOOLS.md)
- [The built-in file checker (khy check FILE)](../CODE_CHECK.md)
- [The AI assistant in the editor](../ASSISTANT.md)
- [Connect a hosted AI to the assistant (easy)](../setup/assistant-frontier.md)
- [Advanced: a model and speech on your own computer](../setup/assistant-local.md)
- [Advanced: the engine MCP server](../setup/assistant-mcp.md)
- [The khy_ tools](../TOOLS.md)
- [Skills for AI assistants](../skills/make-a-game/SKILL.md)
  - [Make a game](../skills/make-a-game/SKILL.md)
  - [Explain Khymera](../skills/explain-khy/SKILL.md)
  - [Check and debug](../skills/check-and-debug/SKILL.md)
- [Lessons for models (MCP plan)](../lessons/MCP_PLAN.md)
- [The local Coder: lessons learned](../lessons-learned.md)

## Backends and platforms {icon=plug}
> Which library sits behind which part, how to swap one, and every platform the engine runs on.

- [Layers and backends](layers.md)
- [Backends: the libraries behind the engine](../BACKENDS.md)
- [Write or migrate a backend](../BACKEND-MODULE-GUIDE.md)
- [Dependencies and licences](../DEPENDENCIES.md)
- [Platforms and hardware targets](../PLATFORMS.md)
  - [Android](../ANDROID.md)
  - [macOS, iPhone and iPad](../MACOS.md)
  - [Web export](../WEB.md)
  - [Windows and Android in VMs](../VM_TESTS.md)
  - [Hardware tests](../HARDWARE_TESTS.md)
  - [Device profile](../DEVICE_PROFILE.md)
  - [Safe start: getting out of a crash loop](../SAFE_START.md)
- [Plans](../plans/backends-and-editor.md)
  - [Backends and the editor](../plans/backends-and-editor.md)
  - [The RHI and a web export](../plans/rhi.md)
  - [Game Process Model Notation](../plans/gpmn.md)

## Performance and testing {icon=gauge}
> 60 frames a second or better: how to measure, what was learned, and how every change is tested.

- [Optimization](../OPTIMIZATION.md)
- [Performance notes](../PERFORMANCE_NOTES.md)
- [Profiling](../PROFILING.md)
- [Benchmarks](../BENCHMARKS.md)
- [Scaling](../SCALING.md)
- [Test harness](../TEST_HARNESS.md)
- [Test coverage](../COVERAGE.md)
- [Code quality checks](../QUALITY.md)
- [Crash reports](../CRASH_REPORTS.md)
- [Playtest checklist](../PLAYTEST_CHECKLIST.md)
- [Demo coverage](../DEMO_COVERAGE.md)
- [The khy_demo showcase](../SHOWCASE.md)

## Reference {icon=book}
> Every Lua function, event and type, every C++ header, and an index of every name.

- [Lua API](../reference/lua-api.md)
  - [Events (hooks)](../reference/lua-events.md)
  - [Value types](../reference/lua-types.md)
- [Function index](../reference/functions.md)
- [C++ reference](../reference/cpp/index.md)
- [C++ headers and how documented](reference/cpp-api.md)
- [The API index](../API_INDEX.md)
- [Baked data (.kkb)](../BAKING_DATA.md)
- [References: papers and people we learned from](references.md)
- [Videos and papers we learned from](sources.md)
- [Credits and sources](../CREDITS.md)

## Lessons {icon=school}
> How games should feel and look: every fix taught a lesson, with the numbers that worked.

- [Lessons](../lessons/index.md) {all}

## Videos and proof {icon=movie}
> Every video and picture that shows a feature working, with what it proves.

- [Videos and proof](../proof/index.md)

## The project {icon=history}
> Where the engine is going, what happened so far, and how to help.

- [Roadmap](../ROADMAP.md)
- [What is still missing](../GAPS.md)
- [Action plan](../ACTION_PLAN.md)
- [Bugs](../BUGS.md)
- [Devlog](../devlog/index.md)
- [Development history](../HISTORY.md)
- [Downloadable builds](../RELEASES.md)
- [Before the first public push](../RELEASE_CHECKLIST.md)
- [Going to market](../GO_TO_MARKET.md)
- [Research](../RESEARCH.md)
- [Contributing](../CONTRIBUTING.md)
  - [Code of conduct](../CODE_OF_CONDUCT.md)
  - [Security policy](../SECURITY.md)
  - [Library updates (Renovate)](../RENOVATE.md)
- [This manual and the website](../DOCS_SITE.md)
  - [The book's contents (SUMMARY.md)](SUMMARY.md)
  - [Pictures and videos per page (FIGURES.md)](FIGURES.md)
  - [The docs folder, for GitHub](../README.md)
- [Deploying the website and web demos](../DEPLOY_WEB.md)
- [Task 228: Box3D and bowling](../tasks/228-bowling-box3d.md)
- [The local model's log](../qwen-log/README.md)
- [Situations for the local model](../qwen-situations/) {all}
