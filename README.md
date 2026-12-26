# Documentation

Design notes for Khymera Engine, one file per system. The same
pages, searchable, are at <https://khyretos.github.io/khymera-engine/>. Start with the
[project README](../README.md); the live status of every system is in
[docs/ROADMAP.md](ROADMAP.md) and known defects are in [docs/BUGS.md](BUGS.md).

| Document | Contents |
|---|---|
| [BRANDING.md](BRANDING.md) | The Khymera Engine name, logo and colours, how to swap the app icon, and where old names are kept on purpose |
| [BUILDING.md](BUILDING.md) | System packages, build presets, running each demo, troubleshooting |
| [WHERE_IS_WHAT.md](WHERE_IS_WHAT.md) | Where everything is, in the repository and in the build folder, and how to start it |
| [DEPENDENCIES.md](DEPENDENCIES.md) | Every third-party library, tool, font and asset: version, licence, and what the licence asks of games shipped with Khymera |
| [RELEASES.md](RELEASES.md) | Downloadable Windows and Linux builds: how a tag becomes a release |
| [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md) | What must happen before the first public push (history rewrite, art and privacy checks) and before each release |
| [tutorials/](tutorials/index.md) | Make your own game from the starter template, then walk, break, pick up and add sound |
| [cookbook/](cookbook/index.md) | Recipes from your first line of Lua to cameras, A*, flocking, IK and multiplayer, each run and pictured by CI |
| [demos/](demos/index.md) | Every demo explained in depth (how it works, why, how to make a game like it), and which one to start from |
| [AI_ASSISTANTS.md](AI_ASSISTANTS.md) | Making games with any AI assistant: AGENTS.md, the skills, llms.txt, tools/check_game |
| [HISTORY.md](HISTORY.md) | The development log: the original README, kept whole |
| [AUDIO.md](AUDIO.md) | The audio engine: mixer, 3D sound, occlusion, impact synthesis, accessibility |
| [INPUT.md](INPUT.md) | Rebindable actions, devices, triggers and chords |
| [TOUCH.md](TOUCH.md) | On-screen sticks and buttons in every game; players move, resize and rebind them |
| [DEMO_COVERAGE.md](DEMO_COVERAGE.md) | Which engine systems each demo uses, and what each one is still missing (the demo rule) |
| [DEMO_PANEL.md](DEMO_PANEL.md) | A settings panel for a demo or tool that works with a controller, the keyboard and the mouse |
| [LOBBY.md](LOBBY.md) | The start menu: controllers press A to join, players pick a look, player 1 sets the CPU players |
| [OUTFITS.md](OUTFITS.md) | Outfits: a mannequin dressed in the skin tone and clothes colours a player picks |
| [HUMANS.md](HUMANS.md) | Humans: realistic MakeHuman bodies from sliders, the base of character creators |
| [COMMANDS.md](COMMANDS.md) | Orders for companions and squads: selection, formations, radial wheel, Lua and nodes |
| [MOVEMENT.md](MOVEMENT.md) | How characters move, and the animation principles behind it |
| [AI.md](AI.md) | The AI core: senses, needs, utility decisions, steering, navmesh, orders, `ai.*` in Lua |
| [PROCEDURAL_ANIMATION.md](PROCEDURAL_ANIMATION.md) | Animation without clips: gaits for any number of legs, look-at, FABRIK IK, active ragdolls that stagger and get up |
| [PROCEDURAL_ANIMATION_GUIDE.md](PROCEDURAL_ANIMATION_GUIDE.md) | Hands-on: where each procedural move lives, what to change, how to test it (start here) |
| [EQUIPMENT.md](EQUIPMENT.md) | Holding and wearing things: sockets and slots, grips in the palm with the fingers closed round them, and arms that never go through the body |
| [COMBAT.md](COMBAT.md) | Melee combat and crowds: attacks, blocks, parries, poise, hordes that wait their turn |
| [JIGGLE.md](JIGGLE.md) | Jiggle physics for bones, skin and soft bodies |
| [AUTO_RIG.md](AUTO_RIG.md) | Auto-rigging: a skeleton and skin weights for a body that has none (an OBJ), so it plays UAL clips |
| [PHYSICS_BRIDGE.md](PHYSICS_BRIDGE.md) | How FEMFX deformable pieces and Jolt rigid bodies and characters meet |
| [BIG_CROWDS.md](BIG_CROWDS.md) | Big crowds: thousands to millions of animated people on the GPU, a town's walkers, the stress plane, settings and benchmark |
| [LIVING_TOWN.md](LIVING_TOWN.md) | A living town (khy::LifeSim): homes, jobs, shifts and a plan for every day for a crowd's people, the clock and the sky, what's next (needs, shops, friends, wildlife) |
| [WILDLIFE.md](WILDLIFE.md) | Wildlife round the crowd demo's town: species, their hours and feelings, grazing that eats the grass, hunting and kills dragged home, burrows |
| [CLOTH.md](CLOTH.md) | Cloth: capes, flags, blankets, nets; fabric presets, no-clipping protection levels, what it costs |
| [KONTACT.md](KONTACT.md) | Kontact: exact contact with no hand-made hitboxes; how to use it, its settings, what it costs and where it is slower, the benchmark |
| [HAIR.md](HAIR.md) | Hair: guide strands on Jolt soft bodies, styles, drawn on the GPU, no clipping into the head, what it costs |
| [VEHICLES.md](VEHICLES.md) | Cars and other wheeled vehicles on Jolt: suspension, tyres, engine, gearbox, drifting, damage |
| [PARTICLE_EFFECTS.md](PARTICLE_EFFECTS.md) | Smoke and sparks: tyre smoke, engine fires, sparks off metal |
| [RAGDOLLS.md](RAGDOLLS.md) | Humanoid and animal ragdolls, their joint limits and how to override them |
| [NETWORKING.md](NETWORKING.md) | Transport, protocol, authority and replication |
| [SAVING.md](SAVING.md) | Save slots: versions, migrations, the cloud hook |
| [LOCALIZATION.md](LOCALIZATION.md) | Languages: string tables, plurals for 30+ languages, number formats, right-to-left text, fonts per language |
| [TIMELINE.md](TIMELINE.md) | Timelines: tracks, events, markers, spans, animation clips and nested timelines, played, scrubbed and reversed (cutscenes, scripted sequences) |
| [FACIAL_ANIMATION.md](FACIAL_ANIMATION.md) | Blend shapes, expressions, blinking and lip-sync on faces |
| [LOD.md](LOD.md) | Automatic levels of detail for models |
| [STORAGE.md](STORAGE.md) | Saving data: SQLite built in, Valkey and PostgreSQL optional |
| [SERVER_HOSTING.md](SERVER_HOSTING.md) | Running a server: khy_server, Docker, roles, directories, security |
| [ANTI_CHEAT.md](ANTI_CHEAT.md) | Fair games without invasive software: shipping builds, server authority, fog of war, game rules, input checks, sealed data |
| [DRM.md](DRM.md) | Kreative DRM: optional, offline-after-activation licences the developer controls |
| [MODDING.md](MODDING.md) | DLC and mods: pack.json, load order, Nexus Mods / Steam Workshop / mod.io, playing together with one copy |
| [DATA_FILES.md](DATA_FILES.md) | Every data file can be JSON or YAML; which one wins when both exist |
| [SCRIPTING.md](SCRIPTING.md) | Lua gameplay scripts |
| [PLAY_TO_MAKE.md](PLAY_TO_MAKE.md) | Make the game while playing it: Simple, node graph and Lua levels |
| [ASSETS.md](ASSETS.md) | Asset folders: what each one expects, naming conventions, how packs are found whatever their folder is called, what each game needs |
| [TOOLS.md](TOOLS.md) | How to use khy_assets, khy_model_info, khy_seal, khy_license, khy_packs and khy_server |
| [SCENES.md](SCENES.md) | Levels built from asset packs |
| [PATHS.md](PATHS.md) | Roads, tracks and pavements drawn as curves in the editor, baked into solid road models; `spline.*` for scripts |
| [SHOWCASE.md](SHOWCASE.md) | khy_demo: the stations, controls, HUD and demo scripts |
| [OPTIMIZATION.md](OPTIMIZATION.md) | Performance rules, measured log and backlog |
| [CITY.md](CITY.md) | Cities as data: population and direction maps, growing roads, blocks, lots, styles and a walking score; the editor's City streets panel |
| [TERRAIN.md](TERRAIN.md) | Heightmap terrain: from a seed or a picture, sculpted and painted from Lua, distance LOD, collision |
| [WORLD_GENERATORS.md](WORLD_GENERATORS.md) | One command makes a world: `./khy gen dungeon --seed 42`, Lua `gen.*`; the generator brick (schema, stages, layout), the same bytes for the same seed |
| [PROCEDURAL_WORLDS.md](PROCEDURAL_WORLDS.md) | The procedural worlds plan: which technique goes where (voxels, marching cubes, dual contouring, clipmaps, WFC, dungeons, FEMFX patches), how they hand data on, modules, budgets, phases |
| [MOODS.md](MOODS.md) | Moods: sky (gradient or CC0 HDR picture), sun, fog, colour look and ambience from one YAML file; which ones ship |
| [RENDERING_PRINCIPLES.md](RENDERING_PRINCIPLES.md) | Rendering doctrine: no dithering, a clean image every frame, what we took from Threat Interactive |
| [PERFORMANCE_NOTES.md](PERFORMANCE_NOTES.md) | What RayFire and Chaos do for destruction at scale, and what Khymera took from it |
| [PLATFORMS.md](PLATFORMS.md) | What runs where, hardware targets (Steam Deck, phones...), build presets, consoles |
| [DEVICE_PROFILE.md](DEVICE_PROFILE.md) | The device profile: what the engine detects, the mobile profile, the red "at your own risk" lines |
| [SAFE_START.md](SAFE_START.md) | Crash-loop detection and resetting the settings without getting into the game |
| [SCALING.md](SCALING.md) | Worst cases, multiplayer limits and platform support |
| [BENCHMARKS.md](BENCHMARKS.md) | The stress test, khy_bench, hardware profiles, tracked results |
| [HARDWARE_TESTS.md](HARDWARE_TESTS.md) | Checks only real hardware can answer |
| [PLAYTEST_CHECKLIST.md](PLAYTEST_CHECKLIST.md) | Look-and-feel pass through every demo, with a box to tick per check |
| [lessons/index.md](lessons/index.md) | Lessons: every fix Kees asked for and every rule for how games should feel and look, with the settings that worked (`tools/lessons/lessons.py find ...`) |
| [GO_TO_MARKET.md](GO_TO_MARKET.md) | How Khymera reaches people, and how it is funded |
| [DOCS_SITE.md](DOCS_SITE.md) | The docs website: how it is built and published |
