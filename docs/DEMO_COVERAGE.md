# Demo coverage: which engine systems each demo uses

The demo rule (Kees, 2026-11-12): **every demo features everything from
the engine.** A demo still shows off its own feature, but it must also
show that all systems work together: real animations, volumetric clouds
and the living sky, destruction, sound and the rest.

This page is the audit behind that rule: every demo (rows) against every
engine system a player can see or hear (columns). Task 34b wrote it;
task 34c fixes the demos, one at a time, until every row is "yes".

## How to read it

| Cell | Meaning |
|---|---|
| yes | The demo's `game.json` lists the system's module, or its own code or scripts use the system. |
| no | Neither. |
| stand-in | Something simpler is on screen in its place (a box for a character, a flat cloud layer). The reason is under the demo's name at the end. |
| n/a | The system cannot apply to this demo, with a written reason. None yet: the rule says everything. |

"Yes" means **used**, not "looks good" and not "works together". A yes
cell still needs its video and Kees's look.

## What the audit found (base 8b25333f, 2026-11-12)

- **No demo is close.** The best is khy_demo (`showcase`) with 24 of 40
  systems; `sandbox` has 17, `destruction_demo` 16. Just over half the demos
  (18) have 10 or fewer. The small tech demos (`imgui_demo` 1, `character_creator`
  4, `particles_demo` 5, `rmlui_demo` 5) show one thing in an empty room.
- **Volumetric clouds: 1 of 34** (`crowd_demo`). Every demo sets a mood,
  so every demo has a sky picture, but only one turns the 3D clouds on.
- **Weather: 2 of 34** (`biomes`, `crowd_demo`). Day and night: the same 2.
- **Music: 0 of 34.** The music director and `playMusic` are tested but
  no demo plays a track.
- **Fog and ground mist: 0 of 34. Controller rumble: 0 of 34.** (Task 96
  brings weather, 3D clouds and mist to khy_demo; it is not in this base.)
- **Sound: 28 of 34.** Six demos are silent: `character_creator`,
  `cloth_demo`, `crowd_demo`, `imgui_demo`, `jiggle_demo`, `water_demo`.
- **Animated characters: 18 of 34**, and 4 more show a stand-in (boxes or
  capsules). 12 demos have no character at all.
- **Destruction: 8 of 34. Cloth: 1. Hair: 2. Crowds: 1. Vehicles: 3.**
  Each of these lives almost only in its own demo.
- **The demos split in two kinds.** 16 are viewers with the orbit camera
  and a panel (no player, no world); the others are games. The viewers
  are the furthest from the rule.

A suggested order for 34c, most visible first: (1) one shared "world
kit" every demo starts from: mood with 3D clouds, weather, day and night,
ground mist, music, an animated player; (2) sound in the six silent
demos; (3) destruction, cloth, hair and particles placed in each scene;
(4) the rest of the row.

## What this table cannot see

- **What the engine does by itself.** Sun shadows, contact shadows, bloom
  and anti-aliasing are on in every demo by default, so they have no
  column. The Audio module plays physics impacts with no game code.
- **Missing asset packs.** A demo that plays clips still shows stand-in
  poses when the animation library is not installed. That is a failed
  capture, not a table cell: check the log.
- **How much.** One lamp and a lit city both say "yes".
- **Modules listed but idle.** The starter game (`template`) lists the
  FEMFX Physics module for Lua's `breakable` table but spawns nothing
  soft itself; its Soft bodies cell says yes because the module is there.

## Keeping it true

`tools/ci/check_demo_coverage.py` works every cell out again and fails
CI when a demo and its row disagree: a module added to or dropped from
`game.json`, a system newly used in the code, a new demo with no row.

```sh
python3 tools/ci/check_demo_coverage.py                 # the check CI runs
python3 tools/ci/check_demo_coverage.py --write         # rewrite the tables below
python3 tools/ci/check_demo_coverage.py --why tennis cloth   # the evidence for one cell
```

What counts as "using" a system is the `SYSTEMS` table at the top of the
script. Stand-ins, n/a reasons, the demos that run inside another demo
(`first_lua_game` in khy_demo, `two_d_demo` in the starter game) and the
folders that are not demos (`cookbook`, `command_kit`) are in
`tools/ci/demo_coverage_notes.json`. Do not edit the tables by hand.

<!-- DEMO-COVERAGE-START (written by tools/ci/check_demo_coverage.py --write) -->

## How far each demo is

48 demos, 40 systems. "Has" counts yes; stand-ins and n/a are listed apart.

| Demo | Has | Stand-in | n/a | Missing | Modules in game.json |
|---|---|---|---|---|---|
| anim_demo | 7 of 40 | 0 | 0 | 33 | AnimDemo, Models, OrbitCamera, Audio, DebugControl, DemoPanel, Input, Stats, UI, DemoControls, AssetWarning |
| audio_demo | 7 of 40 | 1 | 0 | 32 | OrbitCamera, RigidBodies, Models, Audio, SoundVisualizer, AudioDemo, Stats, DebugControl, DemoPanel, GameShell, Input, UI, DemoControls |
| battle_test | 9 of 40 | 0 | 0 | 31 | Settings, Input, RigidBodies, Models, UI, Audio, Scripts, Player, Stats, GameShell, InGameCode, VirtualInput, AssetWarning |
| biomes | 15 of 40 | 1 | 0 | 24 | Audio, Input, GameShell, Models, RigidBodies, Scripts, Settings, Stats, UI |
| break_the_city | 8 of 40 | 0 | 0 | 32 | Settings, Input, RigidBodies, Models, UI, Audio, Scripts, Player, Stats, GameShell, InGameCode, VirtualInput, AssetWarning |
| chaos_buddies | 22 of 40 | 0 | 0 | 18 | Settings, Input, RigidBodies, Models, UI, Callout, Audio, Scripts, Player, Stats, GameShell, ChaosData, Lobby, Player2, Versus, Network, Online, AssetWarning, Thumbnails |
| character_creator | 4 of 40 | 0 | 0 | 36 | Input, Models, UI, OrbitCamera, CharacterCreator, Stats |
| climb_race | 15 of 40 | 0 | 0 | 25 | Settings, Input, RigidBodies, Models, UI, Audio, Lobby, Network, ClimbRace, Stats, GameShell |
| cloth_demo | 7 of 40 | 1 | 0 | 32 | OrbitCamera, UI, ClothDemo, DebugControl, DemoPanel, GameShell, Input, Stats, DemoControls |
| command_kit | 3 of 40 | 0 | 0 | 37 |  |
| cookbook | 3 of 40 | 0 | 0 | 37 |  |
| crowd_demo | 16 of 40 | 0 | 0 | 24 | Input, UI, GameShell, OrbitCamera, Models, BigCrowd, Scripts, CrowdDemo, DemoPanel, LoadingBar, DebugControl, Stats, DemoControls |
| destruction_demo | 19 of 40 | 0 | 0 | 21 | Settings, Input, RigidBodies, Models, UI, Audio, Scripts, Player, DestructionDemo, DemoPanel, Stats, GameShell, Physics, PhysicsBridge, DemoControls, AssetWarning, Thumbnails |
| duel | 13 of 40 | 0 | 0 | 27 | Settings, Input, RigidBodies, Models, DebugDraw, UI, Audio, Duel, Stats, GameShell, VirtualInput, AssetWarning |
| dungeon_demo | 21 of 40 | 0 | 0 | 19 | Settings, Input, DemoControls, RigidBodies, Models, UI, GameShell, Audio, Network, Scripts, Player, Lobby, Partner, Coop, Online, DebugControl, Stats |
| farm_demo | 7 of 40 | 0 | 0 | 33 | Models, Input, Farm, Audio, DemoPanel, GameShell, Stats, UI, DemoControls |
| first_lua_game (runs inside showcase) | 30 of 40 | 0 | 0 | 10 | RigidBodies, Models, Physics, Showcase, DebugControl, Stats, Audio, GameShell, Input, Network, PhysicsBridge, Scripts, Settings, SoundVisualizer, UI, Callout, Interaction, Voice |
| flying_demo | 12 of 40 | 0 | 0 | 28 | Settings, Input, Models, UI, Audio, Lobby, Network, Flying, Stats, GameShell, DemoControls |
| goblin_horde | 15 of 40 | 0 | 0 | 25 | Settings, Input, RigidBodies, Models, UI, Audio, Lobby, Network, Horde, Stats, GameShell, AssetWarning |
| imgui_demo | 1 of 40 | 0 | 0 | 39 | Grid, OrbitCamera, ImGuiShowcase, Stats, DebugControl |
| jiggle_demo | 7 of 40 | 0 | 0 | 33 | Models, OrbitCamera, UI, DebugControl, DemoPanel, GameShell, Input, JiggleDemo, Stats, DemoControls |
| kreative_destruction | 17 of 40 | 0 | 0 | 23 | Settings, Input, RigidBodies, Models, UI, Callout, Audio, Scripts, Player, Stats, GameShell, Carry, Cart, AssetWarning, Thumbnails, VirtualInput |
| melt_demo | 7 of 40 | 0 | 0 | 33 | MeltDemo, OrbitCamera, Audio, DebugControl, DemoPanel, GameShell, Input, Stats, UI, DemoControls |
| particles_demo | 5 of 40 | 0 | 0 | 35 | ParticlesDemo, OrbitCamera, Audio, DebugControl, DemoPanel, Input, Stats, UI, DemoControls |
| party | 12 of 40 | 0 | 0 | 28 | Settings, Input, RigidBodies, UI, Audio, Lobby, Network, Voice, Party, Stats, DemoPanel, GameShell, Models, VoiceHud |
| pet_companion | 14 of 40 | 0 | 0 | 26 | Settings, Input, RigidBodies, Models, UI, Audio, Scripts, Pet, Stats, GameShell |
| physics_demo | 9 of 40 | 0 | 0 | 31 | RigidBodies, Models, PhysicsBridge, Player, DemoControls, Physics, UI, Stats, Audio, DebugControl, DemoPanel, GameShell, Input, PhysicsDemo, BodiesLab, DebugDraw, SoundVisualizer |
| physics_theory | 6 of 40 | 0 | 0 | 34 | Models, OrbitCamera, UI, DebugControl, DemoPanel, GameShell, Input, PhysicsTheory, DebugDraw, Stats, DemoControls |
| platoon | 12 of 40 | 0 | 0 | 28 | Settings, Input, RigidBodies, Models, UI, Audio, Scripts, Platoon, Stats, DemoPanel, GameShell |
| procedural_demo | 9 of 40 | 0 | 0 | 31 | Settings, RigidBodies, OrbitCamera, ProceduralDemo, Stats, Audio, DemoPanel, GameShell, Input, UI, DemoControls |
| racing | 14 of 40 | 1 | 0 | 25 | Settings, Input, RigidBodies, Models, UI, Audio, Lobby, Network, Racing, Stats, GameShell, Physics |
| ragdoll_demo | 10 of 40 | 0 | 0 | 30 | Settings, Input, DemoControls, RigidBodies, Models, UI, GameShell, Audio, Scripts, DebugControl, Stats |
| retarget_proof | 4 of 40 | 0 | 0 | 36 | RetargetProof, Models, OrbitCamera, Audio, DebugControl, DemoPanel, Input, Stats, UI, DemoControls |
| rmlui_demo | 5 of 40 | 0 | 0 | 35 | UI, Stats, Audio, Backdrop, DebugControl, Input, InputScreen, OrbitCamera, Settings, UiShowcase |
| rollback_fight | 7 of 40 | 1 | 0 | 32 | Settings, Input, Models, UI, GameShell, Audio, RollbackFight, Stats |
| sandbox | 17 of 40 | 0 | 0 | 23 | Models, DebugDraw, OrbitCamera, Physics, Audio, DebugControl, GameShell, Input, PhysicsBridge, RigidBodies, Sandbox, SoundVisualizer, Stats, Thumbnails, UI |
| scribble_dungeon | 0 of 40 | 0 | 0 | 40 |  |
| sea_demo | 14 of 40 | 0 | 0 | 26 | Settings, Input, Physics, Models, UI, GameShell, Audio, Lobby, Network, SeaDemo, DemoPanel, Stats, DebugControl, DemoControls |
| showcase | 29 of 40 | 0 | 0 | 11 | RigidBodies, Models, Physics, Showcase, DebugControl, Stats, Audio, GameShell, Input, Network, PhysicsBridge, Scripts, Settings, SoundVisualizer, UI, Callout, Interaction, Voice |
| template | 14 of 40 | 0 | 0 | 26 | Settings, Input, RigidBodies, Models, UI, Audio, Scripts, Player, Stats, GameShell, InGameCode, VirtualInput, AssetWarning |
| tennis | 16 of 40 | 0 | 0 | 24 | Settings, Input, RigidBodies, Physics, Models, UI, Audio, Lobby, Network, DemoPanel, Interaction, Tennis, Stats, GameShell, Voice, VoiceHud, AssetWarning |
| two_d_demo (runs inside template) | 7 of 40 | 1 | 0 | 32 | Settings, Input, RigidBodies, Models, UI, Audio, Scripts, Player, Stats, GameShell, InGameCode, VirtualInput, AssetWarning |
| unity_import_demo | 6 of 40 | 0 | 0 | 34 | UnityImportDemo, Models, OrbitCamera, Audio, DebugControl, DemoPanel, Input, Stats, UI, DemoControls |
| voxel_demo | 19 of 40 | 0 | 0 | 21 | Settings, Input, DemoControls, RigidBodies, Models, UI, GameShell, Audio, Scripts, Player, DebugControl, Stats |
| walk_demo | 21 of 40 | 0 | 0 | 19 | Settings, Input, DemoControls, RigidBodies, Models, UI, Interaction, GameShell, Audio, Scripts, Player, DebugControl, DebugDraw, Stats |
| water_demo | 6 of 40 | 0 | 0 | 34 | WaterDemo, RigidBodies, OrbitCamera, DebugControl, DemoPanel, GameShell, Input, Stats, UI, DemoControls |
| wfc_demo | 19 of 40 | 0 | 0 | 21 | Settings, Input, DemoControls, RigidBodies, Models, UI, GameShell, Audio, Scripts, Player, DebugControl, Stats |
| worlds_demo | 24 of 40 | 0 | 0 | 16 | Settings, Input, DemoControls, RigidBodies, Models, UI, GameShell, Audio, Scripts, WorldsCity, Player, DebugControl, Stats |

## How many demos have each system

| System | Demos that have it | What counts |
|---|---|---|
| Animated characters (`anim`) | 21 of 48 | characters that play real animation clips (khy::Animator, AnimPlayer, playAnimation, the BigCrowd module's baked clips) |
| Volumetric clouds (`clouds`) | 9 of 48 | the 3D clouds of the living sky (sky.cloudVolume above 0) |
| Destruction (`destruction`) | 16 of 48 | things that break into pieces, dent, melt or get cut (Breakables, RigidBreakables, RigidFracture, FracturePattern, MeltVolume, FEMFX fracture, the Lua breakable table) |
| Sound (`sound`) | 38 of 48 | the Audio module: physics impacts, the mood's background sound, 3D sound |
| Music (`music`) | 6 of 48 | a music track or adaptive music (AudioModule::playMusic, MusicDirector, the Lua music table) |
| Weather (`weather`) | 11 of 48 | rain, snow, storms, wet ground (ScriptWeather, the Lua weather table) |
| Sky and mood (`sky`) | 43 of 48 | a mood: sky picture, sun, haze, colour look (Application::setMood, mood.set) |
| Day and night (`clock`) | 6 of 48 | a clock that moves the sun and the stars (ScriptClock, the Lua clock table) |
| Cloth (`cloth`) | 2 of 48 | cloth on soft bodies: capes, flags, clothes (khy::Cloth, Garment) |
| Hair (`hair`) | 3 of 48 | strand hair (HairRenderer, HairStrands, HumanHair) |
| Water (`water`) | 8 of 48 | an ocean, a lake, a fluid or floating things (Ocean, FluidSurface, MpmWater, ParticleFluid, Buoyancy, the Lua water table) |
| Particle effects (`particles`) | 18 of 48 | fire, smoke, sparks, dust, explosions (ParticleEffects, ParticleLibrary, the Lua fx table) |
| Rigid bodies (`rigid`) | 29 of 48 | Jolt rigid bodies and collision (the RigidBodies module) |
| Soft bodies (`soft`) | 10 of 48 | FEMFX soft bodies and jiggle physics (the Physics module, JigglePhysics) |
| NPCs and AI (`npcs`) | 9 of 48 | characters that think and find their way (AiWorld, NavMesh, behaviour scripts) |
| Crowds (`crowd`) | 2 of 48 | hundreds of people at once (the BigCrowd module, LifeSim) |
| Movement set (`movement`) | 8 of 48 | walk, run, vault, mantle and climb with matched clips (Locomotion, Mantle, Climber) |
| IK and procedural animation (`ik`) | 12 of 48 | feet and hands that reach for the world, creatures that walk without clips (CharacterIk, ProceduralAnim) |
| Ragdolls (`ragdoll`) | 7 of 48 | bodies that fall as physics (khy::Ragdoll) |
| People and faces (`people`) | 4 of 48 | made people: the character creator, outfits, faces and morphs (CharacterCreator, PeopleLibrary, Outfit, FaceRig) |
| Terrain (`terrain`) | 8 of 48 | hills, valleys and ground you can shape (khy::Terrain, the Lua terrain table) |
| Fog and ground mist (`fog`) | 7 of 48 | volumetric fog and the ground mist (setVolumetricFog, enableGroundMist, the Lua mist table) |
| Wind on plants (`wind`) | 11 of 48 | trees, grass and cloth that sway in the wind (ModelModule::setSway, setWind, sway in a Lua scatter) |
| Lamps (`lights`) | 12 of 48 | lamps placed by the game besides the sun (Lighting::lights past the first, manyLights, the Lua light table) |
| Bounce light (`gi`) | 4 of 48 | light probes, screen GI or reflections set up by the game (setLightProbes, setScreenGi, setReflections, the Lua probes table) |
| Decals and dents (`decals`) | 11 of 48 | marks left on the world: skid marks, scorch, bullet holes, dents (Decals, Dents) |
| Vehicles (`vehicles`) | 3 of 48 | cars with tyres, engines and gears (khy::Vehicle) |
| Combat (`combat`) | 5 of 48 | melee hits, hitboxes and projectiles (Combat, Hitboxes, Projectiles) |
| Items in hand (`items`) | 14 of 48 | things a character holds or carries (Equipment, Inventory) |
| Rooms, steps and engines (`acoustics`) | 11 of 48 | sound made by the place and the motion: room reverb, footsteps, synthesized hits and engines (RoomAcoustics, ReverbZones, Footsteps, ImpactSynth, EngineSound) |
| Voice chat (`voice`) | 4 of 48 | players talking to each other (the Voice module) |
| UI (`ui`) | 44 of 48 | RmlUi screens and HUD (the UI module) |
| Menus (`menus`) | 38 of 48 | the start, pause and settings menus every game shares (the GameShell module) |
| Saved settings (`settings`) | 29 of 48 | settings.json: graphics, sound and controls kept between runs (the Settings module) |
| Controller (`input`) | 44 of 48 | keyboard, mouse and controller through the action map (the Input module) |
| Rumble (`haptics`) | 5 of 48 | controller rumble (Haptics, rumble calls) |
| Save game (`saves`) | 10 of 48 | progress, scores or setups kept between runs (SaveSlots, SqliteStore, datafile::saveFile, the Lua store and saves tables) |
| Lua scripts (`lua`) | 19 of 48 | game rules in Lua that reload while it runs (the Scripts module) |
| Split screen and lobby (`local`) | 11 of 48 | several players on one screen and the shared start menu (Viewports, the Lobby module) |
| Online play (`online`) | 12 of 48 | play over the network (the Network module, rollback netcode) |

## Table: Characters

| Demo | Animated characters | Cloth | Hair | Movement set | IK and procedural animation | Ragdolls | People and faces |
|---|---|---|---|---|---|---|---|
| <!-- keys --> | `anim` | `cloth` | `hair` | `movement` | `ik` | `ragdoll` | `people` |
| anim_demo | yes | no | no | no | yes | no | no |
| audio_demo | stand-in | no | no | no | no | no | no |
| battle_test | yes | no | no | no | no | no | no |
| biomes | no | no | no | no | no | no | no |
| break_the_city | no | no | no | no | no | no | no |
| chaos_buddies | no | no | no | no | no | no | no |
| character_creator | no | no | no | no | no | no | yes |
| climb_race | yes | no | no | yes | no | no | yes |
| cloth_demo | stand-in | yes | yes | no | no | no | no |
| command_kit | yes | no | no | no | yes | no | no |
| cookbook | yes | no | no | yes | no | no | no |
| crowd_demo | yes | no | no | no | no | no | no |
| destruction_demo | no | no | no | no | no | no | no |
| duel | yes | no | no | yes | yes | yes | no |
| dungeon_demo | yes | no | no | no | no | no | no |
| farm_demo | yes | no | no | no | no | no | no |
| first_lua_game | yes | no | no | yes | yes | yes | no |
| flying_demo | no | no | no | no | no | no | no |
| goblin_horde | yes | no | no | no | yes | yes | no |
| imgui_demo | no | no | no | no | no | no | no |
| jiggle_demo | yes | no | yes | no | no | no | no |
| kreative_destruction | no | no | no | no | no | no | no |
| melt_demo | no | no | no | no | no | no | no |
| particles_demo | no | no | no | no | no | no | no |
| party | yes | no | no | no | no | no | no |
| pet_companion | yes | no | no | yes | yes | yes | no |
| physics_demo | no | no | no | no | no | no | no |
| physics_theory | no | yes | yes | no | no | no | no |
| platoon | yes | no | no | no | yes | no | no |
| procedural_demo | no | no | no | no | yes | yes | no |
| racing | no | no | no | no | no | no | no |
| ragdoll_demo | yes | no | no | no | no | no | no |
| retarget_proof | no | no | no | no | no | no | no |
| rmlui_demo | no | no | no | no | no | no | no |
| rollback_fight | stand-in | no | no | no | no | no | no |
| sandbox | yes | no | no | yes | yes | yes | yes |
| scribble_dungeon | no | no | no | no | no | no | no |
| sea_demo | no | no | no | no | no | no | no |
| showcase | yes | no | no | yes | yes | yes | no |
| template | yes | no | no | yes | yes | no | no |
| tennis | yes | no | no | no | yes | no | yes |
| two_d_demo | stand-in | no | no | no | no | no | no |
| unity_import_demo | yes | no | no | no | no | no | no |
| voxel_demo | no | no | no | no | no | no | no |
| walk_demo | no | no | no | no | no | no | no |
| water_demo | no | no | no | no | no | no | no |
| wfc_demo | no | no | no | no | no | no | no |
| worlds_demo | no | no | no | no | no | no | no |

## Table: World

| Demo | Volumetric clouds | Weather | Sky and mood | Day and night | Water | Terrain | Fog and ground mist | Wind on plants |
|---|---|---|---|---|---|---|---|---|
| <!-- keys --> | `clouds` | `weather` | `sky` | `clock` | `water` | `terrain` | `fog` | `wind` |
| anim_demo | no | no | yes | no | no | no | no | no |
| audio_demo | no | no | yes | no | no | no | no | no |
| battle_test | no | no | yes | no | no | no | no | no |
| biomes | stand-in | yes | yes | yes | yes | yes | no | yes |
| break_the_city | no | no | no | no | no | no | no | no |
| chaos_buddies | yes | yes | yes | yes | no | yes | no | yes |
| character_creator | no | no | yes | no | no | no | no | no |
| climb_race | no | no | yes | no | no | no | no | no |
| cloth_demo | no | no | yes | no | no | no | no | yes |
| command_kit | no | no | no | no | no | no | no | no |
| cookbook | no | no | yes | no | no | no | no | no |
| crowd_demo | yes | yes | yes | yes | yes | yes | no | yes |
| destruction_demo | yes | yes | yes | no | no | yes | no | yes |
| duel | no | no | yes | no | no | no | no | no |
| dungeon_demo | no | no | yes | no | no | no | yes | no |
| farm_demo | no | no | yes | no | no | no | no | no |
| first_lua_game | yes | yes | yes | no | yes | no | yes | yes |
| flying_demo | no | no | yes | no | no | no | no | no |
| goblin_horde | no | no | yes | no | no | no | no | no |
| imgui_demo | no | no | yes | no | no | no | no | no |
| jiggle_demo | no | no | yes | no | no | no | no | no |
| kreative_destruction | no | yes | yes | yes | no | yes | no | no |
| melt_demo | no | no | yes | no | yes | no | no | no |
| particles_demo | no | no | yes | no | no | no | no | no |
| party | no | no | yes | no | no | no | no | no |
| pet_companion | no | no | yes | no | no | no | no | no |
| physics_demo | no | no | yes | no | no | no | no | no |
| physics_theory | no | no | no | no | no | no | no | no |
| platoon | no | no | yes | no | no | no | no | no |
| procedural_demo | no | no | yes | no | no | no | no | no |
| racing | no | no | yes | no | no | no | no | no |
| ragdoll_demo | no | no | yes | no | no | no | no | no |
| retarget_proof | no | no | yes | no | no | no | no | no |
| rmlui_demo | no | no | yes | no | no | no | no | no |
| rollback_fight | no | no | yes | no | no | no | no | no |
| sandbox | no | no | yes | no | no | no | no | no |
| scribble_dungeon | no | no | no | no | no | no | no | no |
| sea_demo | no | no | yes | no | yes | no | no | yes |
| showcase | yes | yes | yes | no | yes | no | yes | yes |
| template | no | no | yes | no | no | no | no | no |
| tennis | no | no | yes | no | no | no | no | no |
| two_d_demo | no | no | no | no | no | no | no | no |
| unity_import_demo | no | no | yes | no | no | no | no | no |
| voxel_demo | yes | yes | yes | yes | no | yes | yes | yes |
| walk_demo | yes | yes | yes | no | no | yes | yes | yes |
| water_demo | no | no | yes | no | yes | no | no | no |
| wfc_demo | yes | yes | yes | no | no | no | yes | no |
| worlds_demo | yes | yes | yes | yes | yes | yes | yes | yes |

## Table: Physics

| Demo | Destruction | Particle effects | Rigid bodies | Soft bodies | Decals and dents | Vehicles |
|---|---|---|---|---|---|---|
| <!-- keys --> | `destruction` | `particles` | `rigid` | `soft` | `decals` | `vehicles` |
| anim_demo | no | no | no | no | no | no |
| audio_demo | no | no | yes | no | no | no |
| battle_test | no | no | yes | no | no | no |
| biomes | no | no | yes | no | no | no |
| break_the_city | yes | no | yes | no | no | no |
| chaos_buddies | yes | yes | yes | no | yes | no |
| character_creator | no | no | no | no | no | no |
| climb_race | no | no | yes | no | no | no |
| cloth_demo | no | no | no | no | no | no |
| command_kit | no | no | no | no | no | no |
| cookbook | no | no | no | no | no | no |
| crowd_demo | no | no | no | no | no | no |
| destruction_demo | yes | yes | yes | yes | yes | no |
| duel | no | no | yes | no | no | no |
| dungeon_demo | yes | yes | yes | no | yes | no |
| farm_demo | no | no | no | no | no | no |
| first_lua_game | yes | yes | yes | yes | yes | yes |
| flying_demo | yes | yes | no | no | yes | no |
| goblin_horde | no | yes | yes | no | no | no |
| imgui_demo | no | no | no | no | no | no |
| jiggle_demo | no | no | no | yes | no | no |
| kreative_destruction | yes | yes | yes | no | yes | no |
| melt_demo | yes | no | no | no | no | no |
| particles_demo | no | yes | no | no | no | no |
| party | no | no | yes | no | no | no |
| pet_companion | no | no | yes | no | no | no |
| physics_demo | yes | no | yes | yes | no | no |
| physics_theory | no | no | no | yes | no | no |
| platoon | no | no | yes | no | no | no |
| procedural_demo | no | no | yes | no | no | no |
| racing | no | yes | yes | yes | stand-in | yes |
| ragdoll_demo | no | yes | yes | no | no | no |
| retarget_proof | no | no | no | no | no | no |
| rmlui_demo | no | no | no | no | no | no |
| rollback_fight | no | no | no | no | no | no |
| sandbox | yes | yes | yes | yes | no | no |
| scribble_dungeon | no | no | no | no | no | no |
| sea_demo | yes | yes | no | yes | yes | no |
| showcase | yes | yes | yes | yes | yes | yes |
| template | yes | no | yes | no | no | no |
| tennis | no | no | yes | yes | no | no |
| two_d_demo | no | no | yes | no | no | no |
| unity_import_demo | no | yes | no | no | no | no |
| voxel_demo | no | yes | yes | no | no | no |
| walk_demo | yes | yes | yes | no | yes | no |
| water_demo | no | no | yes | no | no | no |
| wfc_demo | yes | yes | yes | no | yes | no |
| worlds_demo | yes | yes | yes | no | yes | no |

## Table: Light

| Demo | Lamps | Bounce light |
|---|---|---|
| <!-- keys --> | `lights` | `gi` |
| anim_demo | yes | no |
| audio_demo | no | no |
| battle_test | no | no |
| biomes | no | yes |
| break_the_city | no | no |
| chaos_buddies | yes | no |
| character_creator | no | no |
| climb_race | no | no |
| cloth_demo | no | no |
| command_kit | no | no |
| cookbook | no | no |
| crowd_demo | yes | no |
| destruction_demo | no | no |
| duel | no | no |
| dungeon_demo | yes | yes |
| farm_demo | no | no |
| first_lua_game | yes | no |
| flying_demo | no | no |
| goblin_horde | no | no |
| imgui_demo | no | no |
| jiggle_demo | no | no |
| kreative_destruction | yes | no |
| melt_demo | no | no |
| particles_demo | no | no |
| party | no | no |
| pet_companion | no | no |
| physics_demo | yes | no |
| physics_theory | no | no |
| platoon | no | no |
| procedural_demo | no | no |
| racing | no | no |
| ragdoll_demo | no | no |
| retarget_proof | no | no |
| rmlui_demo | no | no |
| rollback_fight | no | no |
| sandbox | no | no |
| scribble_dungeon | no | no |
| sea_demo | no | no |
| showcase | yes | no |
| template | no | no |
| tennis | no | no |
| two_d_demo | no | no |
| unity_import_demo | no | no |
| voxel_demo | yes | no |
| walk_demo | yes | no |
| water_demo | no | no |
| wfc_demo | yes | yes |
| worlds_demo | yes | yes |

## Table: Sound

| Demo | Sound | Music | Rooms, steps and engines | Voice chat |
|---|---|---|---|---|
| <!-- keys --> | `sound` | `music` | `acoustics` | `voice` |
| anim_demo | yes | no | no | no |
| audio_demo | yes | no | yes | no |
| battle_test | yes | no | no | no |
| biomes | yes | no | no | no |
| break_the_city | yes | no | no | no |
| chaos_buddies | yes | yes | no | no |
| character_creator | no | no | no | no |
| climb_race | yes | no | yes | no |
| cloth_demo | no | no | no | no |
| command_kit | no | no | no | no |
| cookbook | no | no | no | no |
| crowd_demo | no | no | no | no |
| destruction_demo | yes | no | yes | no |
| duel | yes | no | no | no |
| dungeon_demo | yes | yes | no | no |
| farm_demo | yes | no | no | no |
| first_lua_game | yes | no | yes | yes |
| flying_demo | yes | no | yes | no |
| goblin_horde | yes | no | no | no |
| imgui_demo | no | no | no | no |
| jiggle_demo | no | no | no | no |
| kreative_destruction | yes | no | no | no |
| melt_demo | yes | no | no | no |
| particles_demo | yes | no | no | no |
| party | yes | no | yes | yes |
| pet_companion | yes | no | no | no |
| physics_demo | yes | no | no | no |
| physics_theory | no | no | no | no |
| platoon | yes | no | no | no |
| procedural_demo | yes | no | no | no |
| racing | yes | no | yes | no |
| ragdoll_demo | yes | no | no | no |
| retarget_proof | yes | no | no | no |
| rmlui_demo | yes | no | no | no |
| rollback_fight | yes | no | no | no |
| sandbox | yes | no | yes | no |
| scribble_dungeon | no | no | no | no |
| sea_demo | yes | no | no | no |
| showcase | yes | no | yes | yes |
| template | yes | no | yes | no |
| tennis | yes | no | yes | yes |
| two_d_demo | yes | no | no | no |
| unity_import_demo | yes | no | no | no |
| voxel_demo | yes | yes | no | no |
| walk_demo | yes | yes | no | no |
| water_demo | no | no | no | no |
| wfc_demo | yes | yes | no | no |
| worlds_demo | yes | yes | no | no |

## Table: People

| Demo | NPCs and AI | Crowds | Combat | Items in hand |
|---|---|---|---|---|
| <!-- keys --> | `npcs` | `crowd` | `combat` | `items` |
| anim_demo | no | no | no | no |
| audio_demo | no | no | no | no |
| battle_test | no | no | no | no |
| biomes | yes | no | no | no |
| break_the_city | no | no | no | no |
| chaos_buddies | yes | no | no | yes |
| character_creator | no | no | no | no |
| climb_race | no | no | no | yes |
| cloth_demo | no | no | no | no |
| command_kit | no | no | no | yes |
| cookbook | no | no | no | no |
| crowd_demo | yes | yes | no | no |
| destruction_demo | no | no | yes | yes |
| duel | yes | no | yes | no |
| dungeon_demo | no | no | no | yes |
| farm_demo | yes | no | no | no |
| first_lua_game | no | no | yes | yes |
| flying_demo | no | no | no | no |
| goblin_horde | yes | no | yes | no |
| imgui_demo | no | no | no | no |
| jiggle_demo | no | no | no | no |
| kreative_destruction | no | no | no | yes |
| melt_demo | no | no | no | no |
| particles_demo | no | no | no | no |
| party | no | no | no | no |
| pet_companion | yes | no | no | yes |
| physics_demo | no | no | no | no |
| physics_theory | no | no | no | no |
| platoon | yes | no | no | yes |
| procedural_demo | no | no | no | no |
| racing | no | no | no | no |
| ragdoll_demo | no | no | no | no |
| retarget_proof | no | no | no | no |
| rmlui_demo | no | no | no | no |
| rollback_fight | no | no | no | no |
| sandbox | yes | no | no | yes |
| scribble_dungeon | no | no | no | no |
| sea_demo | no | no | no | no |
| showcase | no | no | yes | yes |
| template | no | no | no | yes |
| tennis | no | no | no | yes |
| two_d_demo | no | no | no | no |
| unity_import_demo | no | no | no | no |
| voxel_demo | no | no | no | no |
| walk_demo | no | no | no | yes |
| water_demo | no | no | no | no |
| wfc_demo | no | no | no | no |
| worlds_demo | no | yes | no | no |

## Table: Game

| Demo | UI | Menus | Saved settings | Controller | Rumble | Save game | Lua scripts | Split screen and lobby | Online play |
|---|---|---|---|---|---|---|---|---|---|
| <!-- keys --> | `ui` | `menus` | `settings` | `input` | `haptics` | `saves` | `lua` | `local` | `online` |
| anim_demo | yes | no | no | yes | no | no | no | no | no |
| audio_demo | yes | yes | no | yes | no | no | no | no | no |
| battle_test | yes | yes | yes | yes | no | no | yes | no | no |
| biomes | yes | yes | yes | yes | no | no | yes | no | no |
| break_the_city | yes | yes | yes | yes | no | no | yes | no | no |
| chaos_buddies | yes | yes | yes | yes | no | no | yes | yes | yes |
| character_creator | yes | no | no | yes | no | no | no | no | no |
| climb_race | yes | yes | yes | yes | no | yes | no | yes | yes |
| cloth_demo | yes | yes | no | yes | no | no | no | no | no |
| command_kit | no | no | no | no | no | no | no | no | no |
| cookbook | no | no | no | no | no | no | no | no | no |
| crowd_demo | yes | yes | no | yes | no | yes | yes | no | no |
| destruction_demo | yes | yes | yes | yes | no | no | yes | no | no |
| duel | yes | yes | yes | yes | no | no | no | no | no |
| dungeon_demo | yes | yes | yes | yes | yes | yes | yes | yes | yes |
| farm_demo | yes | yes | no | yes | no | no | no | no | no |
| first_lua_game | yes | yes | yes | yes | no | yes | yes | yes | yes |
| flying_demo | yes | yes | yes | yes | no | no | no | yes | yes |
| goblin_horde | yes | yes | yes | yes | no | no | no | yes | yes |
| imgui_demo | no | no | no | no | no | no | no | no | no |
| jiggle_demo | yes | yes | no | yes | no | no | no | no | no |
| kreative_destruction | yes | yes | yes | yes | no | yes | yes | no | no |
| melt_demo | yes | yes | no | yes | no | no | no | no | no |
| particles_demo | yes | no | no | yes | no | no | no | no | no |
| party | yes | yes | yes | yes | no | no | no | yes | yes |
| pet_companion | yes | yes | yes | yes | no | no | yes | no | no |
| physics_demo | yes | yes | no | yes | no | no | no | no | no |
| physics_theory | yes | yes | no | yes | no | no | no | no | no |
| platoon | yes | yes | yes | yes | no | no | yes | no | no |
| procedural_demo | yes | yes | yes | yes | no | no | no | no | no |
| racing | yes | yes | yes | yes | no | yes | no | yes | yes |
| ragdoll_demo | yes | yes | yes | yes | no | no | yes | no | no |
| retarget_proof | yes | no | no | yes | no | no | no | no | no |
| rmlui_demo | yes | no | yes | yes | no | no | no | no | no |
| rollback_fight | yes | yes | yes | yes | no | no | no | no | yes |
| sandbox | yes | yes | no | yes | no | no | no | no | no |
| scribble_dungeon | no | no | no | no | no | no | no | no | no |
| sea_demo | yes | yes | yes | yes | no | no | no | yes | yes |
| showcase | yes | yes | yes | yes | no | no | yes | yes | yes |
| template | yes | yes | yes | yes | no | no | yes | no | no |
| tennis | yes | yes | yes | yes | no | no | no | yes | yes |
| two_d_demo | yes | yes | yes | yes | no | no | yes | no | no |
| unity_import_demo | yes | no | no | yes | no | no | no | no | no |
| voxel_demo | yes | yes | yes | yes | yes | yes | yes | no | no |
| walk_demo | yes | yes | yes | yes | yes | yes | yes | no | no |
| water_demo | yes | yes | no | yes | no | no | no | no | no |
| wfc_demo | yes | yes | yes | yes | yes | yes | yes | no | no |
| worlds_demo | yes | yes | yes | yes | yes | yes | yes | no | no |

## What each demo is missing

Most visible gap first (the order of Kees's rule: animation, clouds, destruction, sound, then the rest).

### anim_demo

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Menus, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### audio_demo

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.
- Stand-in, Animated characters: the footsteps walker is a plain box (0.4 x 1.8 x 0.3 m) that slides back and forth

### battle_test

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Split screen and lobby, Online play.

### biomes

- Missing: Animated characters, Destruction, Music, Cloth, Hair, Particle effects, Soft bodies, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Fog and ground mist, Lamps, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Split screen and lobby, Online play.
- Stand-in, Volumetric clouds: it has weather, but the clouds are the flat painted layer (sky.cloudVolume stays 0)

### break_the_city

- Missing: Animated characters, Volumetric clouds, Music, Weather, Sky and mood, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Split screen and lobby, Online play.

### chaos_buddies

- Missing: Animated characters, Cloth, Hair, Water, Soft bodies, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Fog and ground mist, Bounce light, Vehicles, Combat, Rooms, steps and engines, Voice chat, Rumble, Save game.

### character_creator

- Missing: Animated characters, Volumetric clouds, Destruction, Sound, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Menus, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### climb_race

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, IK and procedural animation, Ragdolls, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Voice chat, Rumble, Lua scripts.

### cloth_demo

- Missing: Volumetric clouds, Destruction, Sound, Music, Weather, Day and night, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.
- Stand-in, Animated characters: the Cape scene's runner is a set of capsules moved by code, with no clips

### command_kit

- Missing: Volumetric clouds, Destruction, Sound, Music, Weather, Sky and mood, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Rooms, steps and engines, Voice chat, UI, Menus, Saved settings, Controller, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### cookbook

- Missing: Volumetric clouds, Destruction, Sound, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, UI, Menus, Saved settings, Controller, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### crowd_demo

- Missing: Destruction, Sound, Music, Cloth, Hair, Particle effects, Rigid bodies, Soft bodies, Movement set, IK and procedural animation, Ragdolls, People and faces, Fog and ground mist, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Split screen and lobby, Online play.

### destruction_demo

- Missing: Animated characters, Music, Day and night, Cloth, Hair, Water, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Fog and ground mist, Lamps, Bounce light, Vehicles, Voice chat, Rumble, Save game, Split screen and lobby, Online play.

### duel

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, Crowds, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### dungeon_demo

- Missing: Volumetric clouds, Weather, Day and night, Cloth, Hair, Water, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Wind on plants, Vehicles, Combat, Rooms, steps and engines, Voice chat.

### farm_demo

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### first_lua_game

- Missing: Music, Day and night, Cloth, Hair, NPCs and AI, Crowds, People and faces, Terrain, Bounce light, Rumble.

### flying_demo

- Missing: Animated characters, Volumetric clouds, Music, Weather, Day and night, Cloth, Hair, Water, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Vehicles, Combat, Items in hand, Voice chat, Rumble, Save game, Lua scripts.

### goblin_horde

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Soft bodies, Crowds, Movement set, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Lua scripts.

### imgui_demo

- Missing: Animated characters, Volumetric clouds, Destruction, Sound, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, UI, Menus, Saved settings, Controller, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### jiggle_demo

- Missing: Volumetric clouds, Destruction, Sound, Music, Weather, Day and night, Cloth, Water, Particle effects, Rigid bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### kreative_destruction

- Missing: Animated characters, Volumetric clouds, Music, Cloth, Hair, Water, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Fog and ground mist, Wind on plants, Bounce light, Vehicles, Combat, Rooms, steps and engines, Voice chat, Rumble, Split screen and lobby, Online play.

### melt_demo

- Missing: Animated characters, Volumetric clouds, Music, Weather, Day and night, Cloth, Hair, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### particles_demo

- Missing: Animated characters, Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Menus, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### party

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rumble, Save game, Lua scripts.

### pet_companion

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, Crowds, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Rooms, steps and engines, Voice chat, Rumble, Save game, Split screen and lobby, Online play.

### physics_demo

- Missing: Animated characters, Volumetric clouds, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### physics_theory

- Missing: Animated characters, Volumetric clouds, Destruction, Sound, Music, Weather, Sky and mood, Day and night, Water, Particle effects, Rigid bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### platoon

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, Crowds, Movement set, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Rooms, steps and engines, Voice chat, Rumble, Save game, Split screen and lobby, Online play.

### procedural_demo

- Missing: Animated characters, Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, Movement set, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### racing

- Missing: Animated characters, Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Combat, Items in hand, Voice chat, Rumble, Lua scripts.
- Stand-in, Decals and dents: skid marks and pressed dents are the game's own strips and creases (Damage.cpp), not the engine's Decals and Dents

### ragdoll_demo

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Split screen and lobby, Online play.

### retarget_proof

- Missing: Animated characters, Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Menus, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### rmlui_demo

- Missing: Animated characters, Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Menus, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### rollback_fight

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Lua scripts, Split screen and lobby.
- Stand-in, Animated characters: the fighters are eleven boxes each, posed from whole-number state so rollback stays exact

### sandbox

- Missing: Volumetric clouds, Music, Weather, Day and night, Cloth, Hair, Water, Crowds, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### scribble_dungeon

- Missing: Animated characters, Volumetric clouds, Destruction, Sound, Music, Weather, Sky and mood, Day and night, Cloth, Hair, Water, Particle effects, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, UI, Menus, Saved settings, Controller, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### sea_demo

- Missing: Animated characters, Volumetric clouds, Music, Weather, Day and night, Cloth, Hair, Rigid bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Lamps, Bounce light, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Lua scripts.

### showcase

- Missing: Music, Day and night, Cloth, Hair, NPCs and AI, Crowds, People and faces, Terrain, Bounce light, Rumble, Save game.

### template

- Missing: Volumetric clouds, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Voice chat, Rumble, Save game, Split screen and lobby, Online play.

### tennis

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Particle effects, NPCs and AI, Crowds, Movement set, Ragdolls, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Rumble, Save game, Lua scripts.

### two_d_demo

- Missing: Volumetric clouds, Destruction, Music, Weather, Sky and mood, Day and night, Cloth, Hair, Water, Particle effects, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Rumble, Save game, Split screen and lobby, Online play.
- Stand-in, Animated characters: the hero is a 2D body moved by code (twod.body), with no clips

### unity_import_demo

- Missing: Volumetric clouds, Destruction, Music, Weather, Day and night, Cloth, Hair, Water, Rigid bodies, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Menus, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### voxel_demo

- Missing: Animated characters, Destruction, Cloth, Hair, Water, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Split screen and lobby, Online play.

### walk_demo

- Missing: Animated characters, Day and night, Cloth, Hair, Water, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Bounce light, Vehicles, Combat, Rooms, steps and engines, Voice chat, Split screen and lobby, Online play.

### water_demo

- Missing: Animated characters, Volumetric clouds, Destruction, Sound, Music, Weather, Day and night, Cloth, Hair, Particle effects, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Fog and ground mist, Wind on plants, Lamps, Bounce light, Decals and dents, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Saved settings, Rumble, Save game, Lua scripts, Split screen and lobby, Online play.

### wfc_demo

- Missing: Animated characters, Day and night, Cloth, Hair, Water, Soft bodies, NPCs and AI, Crowds, Movement set, IK and procedural animation, Ragdolls, People and faces, Terrain, Wind on plants, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Split screen and lobby, Online play.

### worlds_demo

- Missing: Animated characters, Cloth, Hair, Soft bodies, NPCs and AI, Movement set, IK and procedural animation, Ragdolls, People and faces, Vehicles, Combat, Items in hand, Rooms, steps and engines, Voice chat, Split screen and lobby, Online play.

<!-- DEMO-COVERAGE-END -->
