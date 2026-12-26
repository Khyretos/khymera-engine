# docs/ROADMAP.md — Khymera Engine, current state by system

**This file answers "what can this engine actually do right now?"** —
distinct from `docs/HISTORY.md`'s "Immediate next slices," which is a
chronological narrative of *how* each thing got built (useful for the
full story and reasoning) and `docs/BUGS.md`, which tracks specific defects
(useful for "has this exact symptom been seen before?"). This file is
for "what systems exist, how solid is each one, and what's the next real
gap in each" — read top-to-bottom for orientation, or jump to a system
you're about to touch.

**Update this file in the same session as any change that adds,
finishes, or meaningfully changes a system's status below.** A stale
Roadmap is worse than none — see `docs/BUGS.md`'s own intro for a concrete
example of this happening (docs/HISTORY.md's old "Known simplifications" section
claiming RmlUi image loading was still a stub hours after it was fixed).

Status legend: 🟢 Solid — real, verified, no known blocking gaps for its
stated scope. 🟡 Partial — real and working, but with real, named
limitations. 🔴 Not started / stub.

---

## Core engine

| System | Status | Notes |
|---|---|---|
| Module system (`khy::Module`/`khy::Application`) | 🟢 | Explicit `init`/`update`/`fixedUpdate`/`render`/`renderShadow`/`renderUi`/`onEvent`/`shutdown` lifecycle. Per-module fault isolation (a throwing module gets disabled, not the whole app) is real and tested. |
| Frame loop, fixed timestep | 🟢 | Real accumulator-based fixed update separate from variable render rate. |
| Cross-module communication | 🟢 | `Application::getModule<T>()`, documented capability-discovery pattern (`findCapability<T>()`) for loose coupling — see docs/HISTORY.md "Cross-module communication." |
| Logging | 🟢 | spdlog-based, async, per-module named loggers. |
| Fixed-step overload behavior | 🟢 | At most `setMaxFixedStepsPerFrame()` (default 4, G694; game.json physics.catchUpSteps; docs/TIMESTEP.md) catch-up ticks per frame, or variable ticks (stepMode); an overloaded simulation runs in slow motion instead of freezing the app — see `docs/BUGS.md` BUG-030. |
| Debug pause/step | 🟢 | Real: freezes `fixedUpdate`/physics while still rendering, `Step one frame` for single-tick advance. |
| Build system, both `KHY_ENABLE_FEMFX` on/off | 🟢 | Both configurations verified to build clean and run clean every session this file's history covers. |
| Test suite | 🟢 | More than 5,400 GoogleTest tests in about 540 files (AI, movement, climbing, networking, physics, animation, scripting, audio, data files, ...) and every cookbook recipe. GPU code is checked by running it: every demo starts headless in CI on Mesa's software Vulkan driver, and on the OpenGL tier. Line coverage is measured (docs/COVERAGE.md) but not enforced yet; the target is 85%. |
| Icon / branding | 🟢 | The Khymera icon is the window icon (SDL3, embedded), the icon of every Windows `.exe`, the Linux desktop entry, and the macOS, Android and iOS icons ([BRANDING.md](BRANDING.md)); every game opens with the Khymera intro (`khy::LogoIntro`, skippable, `KHY_SKIP_INTRO=1`). |
| Shader path resolution | 🟢 | Games switch to the executable's folder when the working directory has no `engine/shaders/` (`enterRuntimeDirectory`, docs/RELEASES.md), so packaged builds start from anywhere. |
| Platform layer + hardware targets (`khy/Platform.h`, `khy/HardwareTarget.h`) | 🟡 | One interface for the OS services SDL3 doesn't cover; targets desktop, desktop-low, steam-deck, handheld-pc, android, ios pick per-device default settings (the player's own settings always win), custom `targets.yml`, a CMake preset per target (docs/PLATFORMS.md). **Not yet:** console basics (#69), Steam Deck Verified (#70). |
| Resource governor (`khy/ResourceGovernor.h`) | 🟢 | Turns the Performance settings and the machine into one budget: worker threads (affinity-aware), fps cap, background fps, render scale; `KHY_USE_EVERYTHING`. |
| Data files: JSON or YAML (`khy/DataFile.h`) | 🟢 | Every file the engine reads accepts JSON or YAML (settings, input, packs, scenes, server, licences, rules, moods...); newest wins on conflict with a warning; a YAML file stays YAML when saved; alias-bomb and depth limits (docs/DATA_FILES.md). Network messages stay JSON. |

## Rendering (3D pipeline)

| System | Status | Notes |
|---|---|---|
| Vulkan core (device, swapchain, render passes) | 🟢 | |
| Vulkan validation layers in dev builds | 🟢 | Every demo swept with validation active every session; this is how several real GPU-resource-lifetime bugs (see `docs/BUGS.md` BUG-002) were actually found, not guessed. |
| OpenGL tier (OpenGL 3.3, OpenGL ES 3, WebGL2) | 🟡 | Works: `KHY_RENDERER=gl` (or `gles`), picked by itself on a PC without a Vulkan driver, and WebGL2 in the browser. It uses the engine's own shaders, translated when a pipeline is made (SPIRV-Cross). Every demo starts on it in CI. **Not yet:** what needs compute shaders (volumetric clouds, screen-space and ray-traced light, TAA, the many-lights pass), decals, and the editor's docked game view. |
| Direct3D 12 backend | 🔴 | Being made, not in this code yet; it will start switched off. The render layer it plugs into is there (`khy/rhi/`, [BACKENDS.md](BACKENDS.md)). See "Coming" at the end. |
| Mesh rendering, cube/box geometry | 🟢 | `khy::Mesh::createCube()`, and the more general `PhysicsModule::buildGridBox()` for arbitrary box shapes (see Physics section). |
| Vertex format | 🟢 | `position/color/normal/uv` — real UV mapping, flat-shading-correct (see `docs/BUGS.md` BUG-006 for the smooth-shading bug this replaced). |
| PBR materials (Cook-Torrance) | 🟢 | Real metallic/roughness, per-object, verified via real pixel-value comparisons (not just visual impression) after finding and fixing a methodology bug in the first verification attempt. |
| Material albedo textures | 🟢 | The demo cubes' six procedural textures (wood, stone, iron, rubber, glass, lava), UV-mapped for `CubeModule` and `PhysicsModule` objects. Models use their packs' own texture files (next row). |
| Real image/texture loading from files | 🟢 | `khy::Texture` loads any stb_image file with CPU-built mips and anisotropic filtering (one engine-wide cache); models get their pack textures, skies load `.hdr`, RmlUi `<img>`/`background-image` (BUG-004). BC7 block compression: `khy_texcook` writes KTX2 twins the loader prefers (docs/ASSETS.md "Compressed textures"). ASTC for phones (`--astc`), and textures stream in by the detail the view needs. |
| Particle system | 🟢 | `khy::ParticleEffects` (CPU, smoke, sparks, glow, flakes, rings, sorted and lit) and `khy::ParticleLibrary` (62 effects as data, emitters that start, move and stop), in Lua as `fx.*` (ENG-G18 part 1), with curves over life, vortex and attract, physics colliders and sub-effects (part 2). Drawn instanced since part 3; `gpu` layers (rain, snow, sparks) are moved by the GPU in closed form since part 4, tens of thousands at once, with the CPU as fallback. `ParticleModule` (the old compute fountain) is only a reference now. Particle system v2 (#22) is done. |
| Orbit camera | 🟢 | Doesn't use locked/relative cursor mode — dragging past the window edge stalls rather than wrapping (documented limitation, not a bug). |
| Reference grid | 🟢 | |
| Moods and skies (`khy::Mood`, `khy::Sky`, `khy::SkyRenderer`) | 🟢 | One data file sets sky, sun, ambient light, height fog, colour grade, exposure and an ambience loop; built-in moods, Poly Haven CC0 skies fetched at build time with checksums (gradient sky offline). `app.setMood`, Lua `mood.set`, `KHY_MOOD`. A clock moves sun, moon and stars through the day (Lua `clock.*`), weather blends from clear to blizzard (Lua `weather.*`), clouds are volumetric, and fog can be lit in a grid over the view (`volumetricFog`) (docs/MOODS.md). |
| Tone mapping and exposure | 🟢 | AgX by default, ACES or Reinhard selectable (`Lighting::toneMapper`, `KHY_TONEMAP`), `Lighting::exposure`; no dithering anywhere. The scene renders to an HDR (RGBA16F) target and one tone-map pass applies the curve, look, colour LUT and colour-blind correction (ENG-G17), writing sRGB or a 10-bit swapchain. |
| Anti-aliasing and texture filtering | 🟢 | MSAA as a setting (4x default, 1x on software rasterisers), SMAA, TAA, specular AA, coverage-preserving alpha mips, 8x anisotropic; upscaling below render scale 1 with FSR 3.1, FSR 2.2 or FSR 1, frame generation, and room for vendor upscalers as plug-ins ([UPSCALER_PLUGINS.md](UPSCALER_PLUGINS.md)) (ENG-F14). |
| Ray-traced reflections and shadows, path tracing | 🟢 | Optional, on graphics cards with ray queries: reflections and sun shadows (`khy`: rays only where the screen or the shadow map can't answer; `classic`: every pixel), refraction, and a path-traced still of the scene for comparison ([PATH_TRACE.md](PATH_TRACE.md)). Screen-space versions run on any card with compute shaders. Lua `rays.*`. |
| Split screen and picture-in-picture (`khy/Viewports.h`) | 🟡 | 1-4 views (side by side, stacked, quarters) plus picture-in-picture, every module renders per view; used by `khy_demo` (`KHY_SPLIT`) and Climb Race (docs/INPUT.md "Split screen"). **Not yet:** more than 4 views; the screen-space liquid surface draws only without split screen. |
| Gameplay cameras (`khy::CameraRig`) | 🟢 | First person, third-person spring arm (shortens on walls, grows back smoothly), orbit, Catmull-Rom cinematic track; the cookbook game has eight cameras and screen shake. |

## Lighting & shadows

| System | Status | Notes |
|---|---|---|
| Many lights | 🟢 | 16 key lights, point lights with a range (`Light::range`), and up to 1,024 more through clustered lighting: each pixel walks only the lamps that reach it (ENG-F08). |
| Shadow mapping | 🟢 | The directional key light (cascaded, below) and point lights that cast shadows (six cube faces each in a second map, `Light::castsShadows`). |
| Soft shadows (PCF) | 🟢 | 9 hardware depth-compared bilinear taps, slope-scaled bias, a texel-snapped region that follows the camera. |
| Shadow casting scope | 🟡 | Every model placed through `ModelModule` (light-frustum culled, instanced), FEMFX objects, script-spawned bodies and most game modules cast. A module drawing its own geometry still has to implement `renderShadow()`. |
| Point-light shadows | 🟢 | `Light::castsShadows` (off by default) and `shadowRange`: six cube faces per light in a second shadow map, 512 texels each, 3x3 PCF; the sandbox and showcase lamps cast (ENG-G04). |
| Cascaded / multiple shadow maps | 🟢 | 4 cascades per view out to 80 m, each in its own tile of the shadow map (ENG-G05). |
| Image-based ambient lighting | 🟢 | Sky ambient as order-2 spherical harmonics from the mood's image or gradient sky, evaluated per pixel in every lit shader (docs/MOODS.md), and sky reflections from a prefiltered environment map (`khy::EnvMap`, the split sum, ENG-G06). Screen-space GI and ambient occlusion (ENG-F01, optional). Light probes in a box, baked or relit live (`probes.*`), window light through portals (`portal.*`), and reflections of the scene itself (ray-traced row above). |
| Normal maps | 🟢 | Tangent-space normal maps plus per-pixel roughness and metallic maps on every `ModelModule` model (FBX and OBJ/MTL; docs/ASSETS.md "Material maps"). The tangent frame comes from screen-space derivatives, so meshes need no stored tangents. |
| Dynamic light add/remove at runtime | 🟢 | The 16 key light slots can be enabled, moved and recoloured any frame from C++ (moods do this) and from Lua: `light.point{pos, color, intensity, range, shadows}` takes a free slot, then `light.move`, `light.set`, `light.remove` (ENG-G07). |

## Physics (AMD FEMFX integration)

| System | Status | Notes |
|---|---|---|
| Tetrahedral deformable-body simulation | 🟢 | Real FEMFX integration, not a stub — see docs/HISTORY.md "Physics: AMD FEMFX integration." |
| Real fracture | 🟢 | Verified with real, measured piece counts across many real drops — see `docs/BUGS.md` BUG-007 for the shape-resolution fix that made this visually convincing. Fractured pieces now all actually render (they mostly didn't — BUG-026). |
| Natural fracture patterns (Voronoi, Khymera-driven breaking) | 🟢 | `khy::VoronoiFracture` (random-angle cracks, same tet count) + `khy::BreakGraph` + `PhysicsModule::Breakable` (plain FEMFX bodies swapped at break time, not FEMFX's own fracture: BUG-046). Seeds: world x object (`khy::fractureSeed`). Damage scales with the hit (break window + grace, BUG-051). Physics demo "Break test" scene. Thresholds measured with `tools/physics_lab`. |
| Rigid bodies + world collision + character controller (Jolt) | 🟢 | `khy::RigidWorld` / `RigidBodyModule` on Jolt 5.6 (MIT): static/kinematic/dynamic bodies (box, sphere, capsule, convex hull, triangle mesh), ray casts, contact events with material ids, `CharacterVirtual` controller (walk, slopes, stairs, jump, push). 1,000 falling boxes: 1.56 ms/step avg on one thread (FEMFX: ~0.2 ms *per body*). FEMFX <-> Jolt collision through `khy/PhysicsBridge.h` (docs/PHYSICS_BRIDGE.md). Breakables also run on Jolt alone (`khy/RigidBreakables.h`): cut into pieces held by bonds, and debris breaks again (docs/BREAKABLES.md). |
| Kontact: exact shapes without hand-made hitboxes | 🟢 | The engine picks each model's cheapest exact shape at import (wrap, distance map, triangles, capsule): a ball falls into a cup, a ring goes over a pole, a strike lands on the skin (docs/KONTACT.md). |
| Vehicles | 🟢 | Cars with suspension, tyres, gearbox and damage, trailers and tracked machines (docs/VEHICLES.md); Lua `vehicle.*`; the racing game and the flying demo. |
| Ropes and chains | 🟢 | Links that collide, a wrecking ball, a rope bridge, a swing (`demos/ropes_demo`). |
| FEMFX on ARM / WebAssembly | 🟡 | Built for 64-bit ARM and for WebAssembly through SIMDe, with the same results as on a PC in `khy_physics_lab`; the physics demo runs in a browser. **Not yet:** checked on a real phone (docs/ANDROID.md "FEMFX on phones"). |
| Real plasticity | 🟢 | Verified via real vertex-distance measurement (not FEMFX's own rest-position API, which doesn't track this — see `docs/BUGS.md` BUG-003). |
| Material toughness tuning | 🟢 | Real, measured stress ranges per material, not a guessed formula — see `docs/BUGS.md` BUG-020 for the full account, including the wrong approach that preceded it. |
| Scene-scale robustness (many objects) | 🟢 | Verified up to ~57 simultaneous objects without falling through the ground — see `docs/BUGS.md` BUG-005. Scene capacities are now sized for fracture pieces too (4096 pieces), and any FEMFX limit that is hit gets logged — see BUG-027. |
| General box-shape generator | 🟢 | `PhysicsModule::buildGridBox(cellsX, cellsY, cellsZ, sizeX, sizeY, sizeZ)` — arbitrary per-axis cell counts and physical dimensions, used by every scene below. |
| Purpose-built physics scenes | 🟢 | Five real scenes, each independently verified: **Glass Sheet** (shatters into ~13-58 real pieces depending on threshold tuning at time of test), **Brick** (real 2:1:1 proportions, breaks into chunks), **Rubber Ball** (honest approximation — a box, not a true tetrahedralized sphere, see its own in-code comment; bounces without fracturing), **Car Crash** (two real objects: a plastic-deforming "car" and a fracturable "wall"), **Lava Melt** (honest approximation — real plasticity under sustained real weight, not true phase-change physics; FEMFX has none). |
| Real sphere / curved-shape tetrahedralization | 🟢 | `buildSphere` (spherified cube) and `khy::voxelizeToTets` + `fitSurfaceToMesh` for any mesh. |
| Performance at scale | 🟡 | Much better, measured, not yet checked on real hardware. Sleeping works (settled piles cost ~0.2 ms/step), FEMFX always optimized, only exterior faces drawn, catch-up capped at 2 ticks/frame. Min-spec emulation (1 core): 0.6 → 11.0 FPS average over the scripted benchmark, with 6x more fracture pieces than before (the old build was silently capping fracture). Remaining gap: while a big break is still flying, cost scales with awake piece count (~55 ms/step for ~475 pieces on 1 core) — no debris budget yet. See `docs/PERFORMANCE_NOTES.md` "Status" and `docs/HARDWARE_TESTS.md` HW-001..HW-004. |
| Jiggle physics (bones, skin, soft bodies) | 🟢 | `khy/JigglePhysics.h`, core (no FEMFX needed): `JiggleRig` (verlet bone chains on any rig), `addJiggleBone` / `inflateSkin` / `addHumanoidSoftTissue` (soft tissue and curves for rigs that have none), `JiggleSkin` (boneless skin zones via `ModelModule::setSkinJiggle`), `JellyBody` (lattice shape matching with two-way ball contact). 14 unit tests; `demos/jiggle_demo`. See docs/JIGGLE.md. GPU skinning (ENG-G08). Jelly rests on any model through Kontact. **Not yet:** jiggle rigs spread over worker threads. |
| Cloth (capes, flags, blankets, nets) | 🟡 | `khy/Cloth.h`, `RigidWorld::addCloth`: Jolt soft bodies (XPBD) plus the engine's clipping protection (Full by default: cloth-vs-cloth and self collision, vertex-triangle and edge-edge, continuous, repeated until nothing is crossed, run again after each step; Basic; Off), air drag and wind, cloth friction, skinned capes with back-stops, character colliders only cloth sees, 11 fabric presets with a fabric shader (weave, sheen, thread gloss, fuzz). 10 unit tests incl. an exact crossing count; `demos/cloth_demo`; `khy_bench` cloth cases. See docs/CLOTH.md. **Not yet:** layers squeezed between a hard edge and each other while sliding (the demo's bed) can cross for a moment after a hard landing (rigid and cloth collision are solved in turns, not together); clothes worn in layers can still show through each other at the waist; no Lua API. |
| Hair | 🟡 | `khy/Hair.h`, `RigidWorld::addHair`, `khy::HairRenderer`: guide strands on Jolt soft bodies (stretch and bend distance constraints; Cosserat rods and Jolt's in-development GPU hair were tried and rejected, see docs/HAIR.md), roots skinned to the head, tethers, `hold` for styles, wind; split into 64-guide bodies so heads step in parallel; 7 style presets; drawn hairs built on the GPU around the guides (Catmull-Rom, camera-facing ribbons at least a pixel wide) with Kajiya-Kay plus two shifted Marschner highlights, and shadows. 5 unit tests; `khy_bench` hair cases; the Hair scene in `demos/cloth_demo`. Hair lies on cloth, and turns into cards and a shell far away. **Not yet:** strands colliding with each other one by one; no Lua API. |
| Humans (MakeHuman) | 🟡 | `khy/HumanPack.h`, `khy/Human.h`: MakeHuman's CC0 base mesh, 1,280 morph targets, 291 modifiers, default rig and weights, cooked into `assets/humans/makehuman.kkhpack` by `tools/makehuman/cook_human.py` (exact, 10 MB); body-type blending of the macro targets, ancestry mix, two-sided sliders, a bake into a skinned `ModelData` with the skeleton fitted to the shape, `reshape` in place. 15 unit tests + the cooker's 7. The creator screen `khy::CharacterCreatorModule` (tabs of ~300 sliders, mirror, undo, believable randomise, camera views, save/load, `khy/HumanLook.h` share codes for multiplayer, a CI self-test), hair from the body's own scalp (`khy/HumanHair.h`: 14 hairstyles on the engine's strand hair, the body as a collider, a painted scalp) and its demo `games/character_creator`. See docs/HUMANS.md. Painted eyes, brows and lashes, about a hundred garments cut from the body itself, a second body (Vitruvian, CC0) and an anime style. **Being made:** better base bodies, one realistic and one anime (see "Coming"). **Not yet:** textured MakeHuman clothes (`.mhclo`), facial expressions. |
| Free climbing + generated rock faces | 🟢 | `khy/ClimbWall.h` (seeded mountain face: lean bands, relief, ledges, jug/crimp/sloper/edge holds on an always-climbable line, render mesh + Jolt collision) and `khy/Climber.h` (`Climber`: pick each hold with bumpers / triggers for precise, lunge and quick moves, hanging body, feet on holds, stamina, loose holds, mantling; `ClimbBot`). 26 unit tests (`test_climb_wall`, `test_climb_mountains`: every shipped mountain is climbable); `games/climb_race` (race a rival, split screen, IK limbs, rockfall). See docs/MOVEMENT.md. **Not yet:** Lua and node blocks for hold-by-hold climbing, and holds on any scene mesh (only generated faces). |
| Melee combat + crowds | 🟢 | `khy/Combat.h` (attack timing, stamina, blocks, parries, poise, knockdowns, sweeps; `CombatWorld` with a grid for hordes), `khy/Sidekick.h` (Synty SIDEKICK modular characters), `khy/MeshLod.h` (meshoptimizer crowd LODs), skinning over worker threads. `khy/Hitboxes.h` (hurt capsules on the bones from BodyShape or a ragdoll, swept strike volumes, body zones with damage and poise scales, parts that break, blades that bounce off walls (Jolt capsule sweep), layered culling for hordes, hitbox history for lag compensation (`khy/HitboxHistory.h`), attacks limited to zones, timing from the clip, hit stop, super armour / invulnerable / cancel windows; `khy/HitboxView.h` draws them; docs/HITBOXES.md). `games/duel` (1v1, bot on the AI core, 2 players; fists, knees and feet against the bones, F3 hitbox view) and `games/goblin_horde` (waves, crowd AI, ragdolls). docs/COMBAT.md. GPU skinning (ENG-G08). Lua `combat.*` (weapons, stances, blocks, feints); goblin_horde plays online. **Being worked on:** blades that resist, bind and push back. |
| Debris budget | 🟢 | `PhysicsModule::setDebrisBudget` (default 200 broken pieces, oldest sleeping piece removed first), slider in the Physics panel. |
| Network authority / reconciliation | 🟡 | Host is authoritative for Jolt bodies; clients simulate their copies and steer them to the host's (docs/NETWORKING.md). Breakables, FEMFX and Jolt, break into the host's pieces everywhere. **Not yet:** FEMFX objects that aren't breakables (a thrown soft ball) are still per machine. |
| FEMFX <-> Jolt bridge (`khy/PhysicsBridge.h`) | 🟢 | Jolt bodies near moving FEMFX pieces become kinematic proxies with impulses handed back; small pieces become Jolt convex-hull rubble (at most 6 per step, budget 800) (docs/PHYSICS_BRIDGE.md, #7, #31). A push from FEMFX acts in the same step, and only pieces that can't break further go to Jolt. |

## UI (RmlUi + ImGui)

| System | Status | Notes |
|---|---|---|
| RmlUi Vulkan backend | 🟢 | Real custom render interface, not a stub — text, `<input>` (text/checkbox/radio/range/select), `<textarea>`, `<progress>` all confirmed working. |
| RmlUi image loading | 🟢 | See Rendering section — `<img>`/`background-image` real via `stb_image`. |
| RmlUi context resize handling | 🟢 | Context dimensions genuinely track the swapchain extent every frame. |
| RmlUi panel *positioning* at different window sizes | 🟢 | Percentage-based, genuinely scales — see `docs/BUGS.md` BUG-018. |
| RmlUi scaling (position *and* size) | 🟢 | Everything in `dp`; dp ratio follows window height x user UI scale (`UiModule::setUiScale()`). See `docs/BUGS.md` BUG-022. |
| RmlUi range slider interaction (click + drag) | 🟢 | Real click-to-jump and real continuous drag, both bypassing a genuine RmlUi internal-widget limitation — see `docs/BUGS.md` BUG-011. |
| RmlUi hit-testing across multiple simultaneous documents | 🟢 | See `docs/BUGS.md` BUG-012 — was fundamentally broken (most panels effectively unclickable), now fixed everywhere it's been found. **Any new panel/document added in the future needs the same `pointer-events` treatment from day one, or this regresses for that panel specifically — see BUG-012's own fix description before adding a new UI document.** |
| RmlUi panel dragging (move by title bar) | 🟢 | Real, general mechanism (`draggable-handle` class + nearest-positioned-ancestor search) — see `docs/BUGS.md` BUG-013/BUG-014. |
| RmlUi debugger (Outlines, etc.) | 🟢 | Real GPU-resource-lifetime bugs found and fixed — see `docs/BUGS.md` BUG-002. |
| RmlUi text rendering (`font-family` on every rule) | 🟢 | Real, systemic gap found via a general verification sweep, not a specific bug report — `font-family` does not reliably inherit through the RmlUi DOM in this project's setup, so several elements across all four generated documents silently rendered no text at all (Material Grid's card labels/stats, confirmed missing in a real screenshot). Fixed everywhere found — see `docs/BUGS.md` BUG-024. **Any new RCSS rule that displays text needs `font-family` set explicitly, every time — this is now a standing rule, not just a one-off fix.** |
| Color management (sRGB) | 🟢 | Colors linearized before writing to the sRGB swapchain, premultiplied UI blending — see `docs/BUGS.md` BUG-021. Needs a real-GPU look (HW-005). |
| RmlUi Vulkan backend features | 🟢 | Transforms, gradients (`linear/radial/conic`, repeating), stencil clip masks, premultiplied alpha, sRGB, and layers: `filter`, `box-shadow`, `backdrop-filter`, `mask-image` (ENG-G09) — all implemented. |
| RmlUi input | 🟢 | Text input (SDL3), HiDPI mouse mapping, keeps updating while paused, captures the mouse from gameplay/camera (`Application::uiCapturesMouse()`), F5 reloads styles. See `docs/BUGS.md` BUG-032. |
| UI showcase (`rmlui_demo`) | 🟢 | Main menu, settings, inventory (drag & drop), HUD, dialogue/chat, loading — see docs/HISTORY.md "The demo suite". Verified by screenshots + simulated clicks/drags/typing. |
| Player settings | 🟢 | `khy::EngineSettings` (JSON or YAML, unit-tested) + `khy::SettingsModule` (applies fullscreen, VSync, FPS cap, FOV, shadows, brightness, UI scale, dev overlay, sensitivity, physics steps, MSAA, render scale, worker threads and background fps through `ResourceGovernor`, with per-device defaults from the hardware target). Master / music / effects volumes and mute-when-unfocused reach `AudioModule`'s mixer (they were stored but never applied until 2026-09-27). |
| ImGui integration | 🟢 | Full canonical demo confirmed working (buttons, sliders, color pickers, drag/drop, tables, trees, tabs, plotting, text editing). |
| ImGui + RmlUi coexistence | 🟢 | Both receive every SDL event; no conditional capture-blocking exists between them (confirmed directly while investigating BUG-012, ruled out as a cause). |
| Font fallback chain | 🟢 | Noto Sans + Noto Color Emoji, documented in docs/HISTORY.md. |
| Marketplace UI (game browsing) | 🟢 | Real `MarketplaceIndex` backing it (see Content pipeline), not just static demo content. |
| Start menu and local players (`khy::LobbyModule`, `khy/Lobby.h`) | 🟢 | Press A to join (up to 4 seats), per-player name and look, 0-5 CPU players with difficulty, hot-plug "press A to join" toast, choices saved per game; Climb Race uses it (docs/LOBBY.md). The dungeon's co-op uses it too. |

## Input

| System | Status | Notes |
|---|---|---|
| Input actions and devices (`khy::InputMap`, `khy::InputDevices`, `InputModule`) | 🟢 | Bind anything to anything: chords, double tap, hold, analog shaping, contexts; a map per player, twin devices (HOSAS flight sticks), rebinding capture, left-handed preset, controller menu navigation; `input.json`/`.yml`; virtual devices for CI (`KHY_VIRTUAL_INPUT`) (docs/INPUT.md). The engine demos share one set of controls, with the keys on a card on screen (`khy::DemoControlsModule`). |
| Button prompts (`khy::ButtonPrompts`) | 🟢 | Xelu CC0 glyphs that follow the device used last (keyboard, Xbox, PlayStation, Switch, Steam Deck, touch) and the player's rebinding; `<prompt>` RML element, Lua `input.prompt*`. |
| Touch (`khy::TouchGestures`, `khy::GestureRecognizer`, on-screen controls) | 🟡 | Tap, double tap, long press, swipes, two-finger drag, pinch and twist, bound to actions or read per frame; on-screen sticks and buttons made from a game's own actions, which the player can move and size (docs/TOUCH.md). The demos run on Android phones with them. **Not yet:** a check on many kinds of touch screens (HARDWARE_TESTS.md HW-016). |

## Animation, characters and AI

| System | Status | Notes |
|---|---|---|
| Clip animation (`khy::Animator`, `khy::AnimRig`) | 🟢 | Clip sampling, 1D and 2D blend spaces (gradient band, ENG-G19), crossfading state machine, two-bone IK, biped foot placement, retargeting (docs/MOVEMENT.md). CCD with bend limits and A-pose/T-pose rest matching in retargeting (ENG-G19), all shown in demos/anim_demo. Layers with masks (a punch over a run), additive clips, mirroring and fades from data (`anim.*`, docs/ANIMATION_PLAYER.md); motion matching (docs/MOTION_MATCHING.md). |
| Character movement (`khy::Locomotion`) | 🟢 | Walk, run, jump, vault, climb, ledge hang and shimmy, ledge leaps, wall run; replayable from inputs for the network (`LocomotionReplay`) (docs/MOVEMENT.md). |
| Procedural animation (`khy/ProceduralAnim.h`) | 🟢 | Gaits for any number of legs (walk/trot/gallop by speed), leg placement, look-at, FABRIK, masked and additive pose blending, active ragdolls on Jolt motors that stagger and get up; play blocks Shove / Look at; `demos/procedural_demo` (docs/PROCEDURAL_ANIMATION.md). FEMFX-only builds fall back to a plain knock-over. |
| AI core (`khy::ai`) | 🟢 | Perception, needs, utility decisions, steering and flocking, Recast/Detour navmesh, teaching by example, species in JSON/YAML, Lua `ai.*`; deterministic per seed. Used by farm_demo, pet_companion, platoon, duel and goblin_horde (docs/AI.md). Navmeshes in tiles that change while the game runs, links for jumps, ladders and drops, area costs, behaviour trees (Lua `bt.*`) and crowds of up to 1,024 (`crowd.*`). **Not yet:** learning from rewards. |
| Orders and squads (`khy/Orders.h`, `OrderBridge.h`, `OrderScript.h`) | 🟢 | Selection, click/tap/wheel meanings, formations, standing orders carried out by the AI core; picture palette, nodes and Lua `order.*`; pet_companion and platoon (docs/COMMANDS.md). |
| State machines (`khy/StateMachine.h`, `ScriptStateMachine.h`) | 🟢 | Flat, hierarchical, pushdown, parallel and history states from one data-driven runtime: events, guards, timed transitions, save/load by path, rollback snapshots, `MachineSet` for hundreds; Lua `fsm.*`, node-graph nodes, StateChanged hook, state anims; HFSM2 vendored as the compile-time C++ option and checked against it (docs/STATE_MACHINES.md). The editor's State Machine panel draws and saves them. |
| Living town (`khy::LifeSim`) | 🟡 | Phase 1 of the living-world sim (docs/LIVING_TOWN.md): a clock and days of the week, homes and households, jobs with shifts and days, a plan per person per day from their traits (sleep, work, lunch out, errands to open shops, park/plaza/walks, evenings out), people setting off in time for each step and going indoors (hidden, not drawn), outdoor posts (busker, hot dog vendor) and seats; follow camera and person card, save/load, deterministic. Drives `khy::CrowdTown` in demos/crowd_demo, whose sky follows the clock. **Not yet:** needs and utility choices, commerce (money, stock, prices), relationships and events, sim LOD, narrator. Wildlife is built ([WILDLIFE.md](WILDLIFE.md)). |

## Play-to-make (docs/PLAY_TO_MAKE.md)

| System | Status | Notes |
|---|---|---|
| Simple: play blocks (`khy/PlayBlocks.h`, `khy/PlayScript.h`) | 🟢 | Picture palette in the sandbox's Play mode: drag out people and props, a bat that ragdolls, finger and gamepad play; Lua `play.*` with Hit/Clicked/Placed/FellOver/StoodUp events. Blocks from files, a door that swings, rules (`rules.*`), and Play / Stop for your own level. |
| Intermediate: node graph (`khy/NodeGraph.h`, sandbox `GraphEditor`) | 🟡 | Nodes generated from the bound Lua API and compiled to Lua ("Show Lua", errors shown on the node), per-thing and per-level graphs saved with the level, RmlUi editor in Drawflow's look, mouse/touch/gamepad. Group blocks into your own block. **Not yet:** watching a graph's values while it runs, a real touchscreen check. |
| Advanced: Lua | 🟢 | The same blocks from plain Lua (`play.*`). A placed thing can carry its own Lua file, which reloads on save. |

## Content pipeline

| System | Status | Notes |
|---|---|---|
| Game manifest format (`game.json`) | 🟢 | Real parser, real unit-tested (`GameManifest`). |
| Marketplace index (multi-game discovery) | 🟢 | Real, unit-tested (`MarketplaceIndex`). |
| Mesh -> physics volume (`khy::voxelizeToTets`) | 🟢 | Runtime, any mesh (open ones too), fitted to the surface; the offline CGAL tool was removed (GPL, superseded) — see docs/HISTORY.md "Content pipeline". |
| FBX/OBJ model import (`khy::loadModel`) | 🟢 | ufbx-based: meshes, materials, texture resolution, skeletons, skin weights, sampled clips. Unit-tested (incl. real Synty character when installed). |
| glTF 2.0 model import (`khy::loadModel` on `.gltf`/`.glb`) | 🟢 | cgltf-based (vendored, third_party/cgltf): meshes (indexed, strips, fans, quantized and sparse accessors), metallic-roughness materials with their maps, textures inside the file, skins and skeletal clips (step, linear, cubic-spline), into the same `ModelData` as FBX. Morph targets and emissive too. **Not yet:** node animation without a skin, alpha modes, Draco/meshopt, KTX2 images inside the file. Unit-tested (`GltfAsset.*`). |
| Model rendering (`khy::ModelModule`) | 🟢 | Instances, PBR lit/textured, shadows, GPU skinning (`engine/shaders/skin.comp`; `KHY_CPU_SKINNING=1` for the CPU path), clip playback, bone posing, bone overlay. Mip maps, texture variants per instance, world-space overlay (Synty Prototype grid). Frustum culling, instanced draws, front-to-back order, skinning over worker threads. Normal, roughness and metallic maps. Levels of detail by screen size, with impostors far away (docs/LOD.md). |
| Synty packs | 🟢 | POLYGON Prototype, Town, Nature, Farm, City and Fantasy characters, Dogs and SIDEKICK used by real scenes and games (docs/SCENES.md), found by name through `AssetCatalog`. Loaded from the git-ignored `assets/synty/` or `KHY_ASSETS_DIR` — see `assets/README.md`; never committed. |
| Ragdolls | 🟢 | Physics-agnostic `khy::RagdollDesc` + `buildHumanoidRagdoll()` behind `IRagdollPhysics`. On Jolt (`RigidBodyModule`, preferred by `bestRagdollPhysics()`): swing-twist cone and twist limits, hinged knees and elbows with bend ranges, limbs that collide with each other; FEMFX (`PhysicsModule`) remains a fallback. `blendPoses()` blends back to animation (the Synty demo stands up where the body landed). Four-legged preset and per-joint overrides (docs/RAGDOLLS.md); active ragdolls with motors in docs/PROCEDURAL_ANIMATION.md. |
| Asset browser / sandbox editor | 🟡 | `games/sandbox`: `khy::AssetCatalog` finds every pack on disk (any layout), filter by pack/category/search, thumbnail grid (`khy::ThumbnailModule`: offscreen render to an ImGui atlas, background loading, disk cache per pack), ghost placement with grid snap + rotate + stacking, select/move/duplicate/delete, multi-select, move/rotate/scale gizmo, undo/redo, levels saved as khy.scene (spawn, lights, per-object Jolt collision) that khy_demo loads and walks. Opens in **Play mode** (Simple level of docs/PLAY_TO_MAKE.md): big-picture palette, drag people/props into the world, grab to move, a bat that ragdolls whoever it hits (`khy/PlayBlocks.h`; Jolt ragdolls in the default build, landing on the floor and on placed pieces' boxes), playable with a finger (two-finger turn/pinch via `khy::TouchGestures` in `OrbitCameraModule`) or a gamepad (ring cursor, A drags, LB/RB along the palette), Build/F2 for the editor (its panels are RmlUi too, and work with the pad's pointer and buttons). Built on engine pieces: `khy::DebugDrawModule`, `khy/Picking.h`, `khy::SceneFile`, `OrbitCameraModule::Controls::Editor`. The full editor is a tool of its own ("The editor" below). **Not yet:** FEMFX collision with placed statics inside the sandbox. |
| Destructible Synty props | 🟢 | Any prop: voxelized + surface-fitted tets, material fracture patterns (splinters / Voronoi chunks / radial glass / shards / metal dents), prop's own mesh embedded and drawn deforming/breaking, settle-then-arm thresholds, runaway guard. Debris budget and rubble handoff to Jolt; break sounds are synthesized (Audio row). **Not yet:** collision for static placed meshes, impact-point-aware radial glass, particles on break. |
| Liquids (`khy::ParticleFluid`) | 🟡 | PBF particle liquid with temperature, per-material viscosity/solidification, SDF colliders, budget; `demos/melt_demo`. Smooth surface via `khy::FluidSurfaceRenderer` (screen-space fluid). A second solver for clear water (`khy::MpmWater`, on the GPU or CPU) with refraction, foam, melting and freezing, and crates that float, sink and get carried (`demos/water_demo`). **Being worked on:** how the water looks. **Not yet:** two-way coupling with FEMFX bodies. |
| Meltable solids (`khy::MeltVolume`) | 🟡 | Voxel density+temperature, latent-heat melting into liquid particles, marching-tetrahedra surface, chamfer SDF. Any closed model can melt and freeze again in the clear water (row above). **Not yet:** burning and charring. |
| Ocean + buoyancy (`khy::OceanWaves`, `khy::FloatingBodies`, `khy::OceanRenderer`) | 🟡 | Gerstner swell from wind (CPU = GPU), point-sampled Archimedes buoyancy with drag, heave damping, ballast; `demos/sea_demo`. Shallows, foam at the shore and depth colour; lakes, rivers and seas from Lua (`water.*`). **Not yet:** an underwater view, refraction, wakes, FEMFX bodies as floaters. |
| Lua scripting | 🟢 | `khy::ScriptVM` + `khy::ScriptModule` (SCRIPTING.md): GMod-style hooks/timers, hot reload, per-script globals, runaway scripts hard-stopped (coroutine yield past `pcall`), memory cap, per-script CPU time. More than 100 tables and 1,300 functions: physics, models/animation, FEMFX breakables, RmlUi documents, scenes, input, audio, camera, net (`sv_` realm, `net.send`), mood, store (saves), server, `play.*` blocks, `order.*`, `ai.*`; the API reference is generated from the bindings (`engine/api/khy_lua_api.json`, one page per table in the manual). Example game: `games/first_lua_game` (break-the-targets, in khy_demo). What `sv_` scripts spawn is replicated (bodies, breakables, balls). Characters (`character.*`) too. |
| Audio (`khy::AudioMixer`, `khy::AudioModule`) | 🟢 | docs/AUDIO.md: synthesized impacts per material (Jolt and FEMFX contacts, breaks), footsteps from the character's feet, ray-traced room reverb with wall echoes (turning probes that find narrow doors, into the next room too), sound round through openings with diffraction, occlusion through several walls by material and thickness, air absorption, a per-frame ray budget, stereo, binaural or Steam Audio's measured HRTF (`KHY_ENABLE_STEAM_AUDIO`, custom SOFA files) for headphones, UI earcons, navigation pings, sound visualizer with captions, WAV recording of the mix (`KHY_AUDIO_RECORD`); `demos/audio_demo` with a station per case. Buses, snapshots, ducking and reverb zones; music in layers that follow the game, on the beat (`music.*`). **Not yet:** per-source room reverb, music streamed from disk, Doppler, a Steam Audio build in CI. |
| Scene files (`khy::SceneFile`, `khy::SceneLoader`) | 🟢 | `*.scene.json` names pack assets (never ships them); the loader places models and adds Jolt mesh or box collision; Lua `scene.*`; Town block, Forest trail, Farm and the showcase course (docs/SCENES.md). |
| Wave Function Collapse (`khy/Wfc.h`, `WfcModels.h`, Lua `wfc.*`) | 🟡 | docs/WFC.md (task 162): simple tiled model (side labels, symmetry copies) and overlapping model; square, hex and cube grids with wrap and masks; backtracking, restarts, seeds, step mode; fixed cells, border, count and path constraints (with exits, articulation points); worker jobs (`wfc.start`); the editor's Wave Function Collapse view; `demos/wfc_demo` (dungeon + town block from Synty pieces), `LAYOUT=wfc` in the dungeon demo. Not yet: the procedural city's room clutter (156d), 3D overlapping model. |

## The editor

| System | Status | Notes |
|---|---|---|
| The editor (`khy editor`, docs/EDITOR.md) | 🟡 | Runs inside the playing game, one window: scene tree, inspector, place, move and save things, prefabs, colliders, interactions, undo. Panels for code (Lua with completion and checks), node graphs, materials, terrain, lighting, effects, sounds, UI, timeline, behaviour, zones, 2D and wires. Project history with or without Git. **Being worked on:** every piece of a level made in the editor instead of in scripts. **Not yet:** exporting for the web, macOS, iOS and consoles from its window. |
| Animation Studio | 🟢 | Plays clips safely on a copy of a character, steps frames, finds clipping, trims and fixes clips; State Machine panel, Motion Recorder. |
| AI assistant panel (docs/ASSISTANT.md) | 🟢 | Optional: a chat with your own model, local or online, which reads the manual and the project and asks before big changes. |
| Export Game (docs/EXPORT.md) | 🟢 | One window: a folder for Windows or Linux, or an Android app; also `khy export`. |

## Worlds

| System | Status | Notes |
|---|---|---|
| Terrain (docs/TERRAIN.md) | 🟢 | Hills, mountains, islands and heightmaps with distance detail, erosion, rivers, biomes, holes, scattered plants and grass; brushes in the editor and in Lua (`terrain.*`). **Not yet:** more than four layers, sculpting shared online. |
| Voxel worlds (docs/VOXELS.md) | 🟡 | A first round: digging and building, smooth or blocky. **Not yet:** far terrain, paths for AI in each chunk, streaming. |
| Level streaming (docs/SCENES.md) | 🟢 | Cells load and unload around the players within a budget, with a floating origin for far travel (`world.*`). |
| World generators (docs/WORLD_GENERATORS.md) | 🟢 | One seed, one command: dungeons, cities and Wave Function Collapse layouts (`khy gen`, Lua `gen.*`). |
| 2D games (docs/TWO_D.md) | 🟢 | Tilemaps, sprites, 2D physics and lights from Lua (`twod.*`). |
| Virtual reality (docs/XR.md) | 🟡 | OpenXR on Vulkan: two eyes, controllers and rumble, tested in a simulated headset. **Not yet:** a run on a real headset, menus in the world, headsets that work on their own. |

## Networking

| System | Status | Notes |
|---|---|---|
| Replication measurement/demo | 🟢 | `NetworkModule` genuinely measures and displays what *would* be sent. |
| Real network transport | 🟢 | `khy::net::EnetTransport` (UDP, reliable + unreliable channels, LAN discovery), loopback and lag/jitter/loss simulation for tests; `NetModule` hosts and joins games (docs/NETWORKING.md); up to 8 local players per connection (`addLocalPlayer`). Join codes with UDP hole punch and relay fallback; every connection encrypted end to end (X25519 + XChaCha20-Poly1305, `khy/net/SecureTransport.h`, #44). Matchmaking by rating on the relay; browser players join over WebSocket, voice included. **Not yet:** remembering a server's key per address, region relays picked by ping. |
| Authority / reconciliation model | 🟡 | `NetServer`/`NetClient`: owner-predicted players checked against speed limits, walls and flying (`WorldMoveCheck`) and corrected, or (competitive, `KHY_NET_REPLAY=1`) server-side input replay: the host runs every player's `Locomotion` from their inputs, clients predict and rewind (`khy/net/InputReplay.h`, docs/NETWORKING.md "Input replay"); server-authoritative bodies with snapshot interpolation, reliable events, host-spawned objects, breakables that break into the host's pieces everywhere. Rollback for fighting games (`khy/Rollback.h`, `games/rollback_fight`), with spectators and join codes. 1,000 players measured on one 12-core machine (four servers of 250). **Not yet** (docs/NETWORKING.md "Not yet"): lockstep (#28), lag-compensated hits and player-vs-player collision under input replay, predicted breaks on clients. |
| Dedicated servers | 🟡 | `khy_server` (docs/SERVER_HOSTING.md): settings file + env + flags, password, admin/ban/allow list, console, clean stop; roles `physics` (scene collision + move checks), `leaderboard`, `directory` (self-hostable server list); Docker image + compose. Saves (#45): player records, leaderboards in the store, rotating backups; the game's Network panel lists a directory's servers. `relay` (join codes, #44) and `scripts` (server Lua) roles. What server scripts spawned and what players built survives a restart (#45), several servers can share one leaderboard (#46), and runs can be verified by replaying them. **Not yet:** a lockstep role (#28), more than about 250 players on one server. |
| Storage | 🟢 | `khy::storage` (docs/STORAGE.md): one interface, SQLite built in (default), Valkey and PostgreSQL optional, same conformance tests on all four (checked against real Valkey 8 and PostgreSQL 17); khy_server `storage` setting. Lua `store.*` for games and server scripts (one collection per game); backups (SQLite, memory). World saves on servers use it. |
| Voice chat | 🟢 | `VoiceModule` (docs/NETWORKING.md "Voice"): Opus with FEC, push-to-talk / voice activated / open mic, server-routed nearby / team / everyone channels with flood caps and mutes, jitter buffer and loss concealment, 3D playback through the mixer. Microphone cleaned before coding: RNNoise noise suppression, SpeexDSP echo cancellation on the mixer's output (HW-018 waits for a real mic). |
| Anti-cheat (non-invasive) | 🟡 | `KHY_SHIPPING` builds compile out dev panels, Lua console, hot reload and debug switches; per-role server authority (`AuthorityPolicy`, `checkEvent`); fog of war for players (`Visibility`, `NetModule::fogOfWar`); game rules (`GameRules`); optional Kreative DRM licences (`khy::license`, `khy_license`, docs/DRM.md); `InputSanity` flags turbo, macros, noiseless sticks, inhuman reactions; sealed data (`khy::seal`, `khy_seal`). Server-side input replay (`KHY_NET_REPLAY`). Next (docs/ANTI_CHEAT.md): fog of war for projectiles and sounds (#49), input sanity on the server (#51), data digest at join (#52), reports and review queue (#53), aim analysis (#54), Lua net checks (#55), DRM activation service (#58); game rules work in every tier (Lua, nodes, blocks and the server). |
| DLC and mods | 🟡 | Content packs (`khy::packs`, `khy_packs`, docs/MODDING.md): `pack.json` folders laid out like the game's data (the Nexus/Vortex convention), Factorio-style dependencies, the player's load order (`mods.json`), DLC ownership through entitlements, host-shared DLC for guests, a layered case-insensitive mount with conflicts, and the session content a join compares. Every scripted game loads packs from `mods/` and `dlc/`, with a Mods page to switch and order them. **Not yet:** a Vortex extension, Steam Workshop, mod.io, sending mods to joining players, selling DLC (#61). |
| Kreative DRM (`khy/License.h`, `khy_license`) | 🟡 | Optional, never on by default: one activation then a signed offline licence, machine ids hashed per game, an unlock licence for when a service shuts down, DLC entitlements for content packs (docs/DRM.md). **Not yet** (#58): the activation service as a `khy_server` role and the "is this you?" screens. |

## Tooling / dev experience

| System | Status | Notes |
|---|---|---|
| GPU profiler (`VulkanProfiler`) | 🟢 | Real integration, not a stub. |
| `StatsModule` | 🟢 | Real GPU timing per pass. |
| Runtime profiler (`khy::Profiler`) | 🟢 | Every module call timed every frame (Performance panel's per-module table), captures of zones from all threads plus GPU time and memory to a Perfetto/Chrome trace (panel button, `KHY_PROFILE`, Lua `profile.*`), your own zones (`KHY_PROFILE_SCOPE`, `profile.push`). docs/PROFILING.md. |
| Localization (`khy::Localization`, `khy::bidi`) | 🟢 | JSON string tables (engine + game layers), CLDR plurals for ~70 languages, placeholders, fallback chain, locale numbers, language switch in Settings, Arabic shaping and bidi reordering, fonts per language; every UI text node is translated by RmlUi's `TranslateString`. Shipped: en, nl, de, fr, es, ar, he (drafted, need native review). Fonts and input for Chinese, Japanese, Korean, Thai and Hindi are there; **not yet:** translations in those. docs/LOCALIZATION.md. |
| Accessibility (`khy::Accessibility`, `khy::Subtitles`) | 🟡 | Captions (Lua `subtitles.*`, size and box in settings), colour-blind correction, high contrast class, reduce motion (shake, motion blur), UI scale, speech on Linux, macOS and Windows, and the menus as a tree for screen readers (AccessKit; TalkBack on Android). **Not yet:** checked with Orca, Narrator and TalkBack. docs/ACCESSIBILITY.md. |
| Crash reports (`khy::crash`) | 🟢 | On in every game: a text file (reason, address, backtrace, GPU/tier/modules/language, last 128 log lines) when the process dies by a signal or an uncaught exception, on its own stack, then the process dies as before. Sending is the player's opt-in plus a game's own uploader (a `khy_server` can collect them). Linux, macOS, Android and Windows (with a minidump). docs/CRASH_REPORTS.md. |
| Automatic levels of detail (`khy/LodChain.h`, `ModelModule`) | 🟢 | docs/LOD.md: up to three simpler index lists per big mesh part (meshoptimizer over the part's own vertices, so skinned and morphed parts work), switched by on-screen size with hysteresis, per view, in every pass (main, shadows, instanced batches); a measured error budget per level; `graphics.autoLod`/`lodBias`, `KHY_LOD=0`. Same picture, a fraction of the triangles. Impostors for far models and an optional cross-fade. **Not yet:** levels cooked ahead of time. |
| Blend shapes and facial animation (`khy/Morph.h`, `khy::FaceRig`, `face.*`) | 🟢 | docs/FACIAL_ANIMATION.md: glTF morph targets (names, default weights, sparse offsets) applied before skinning on both the GPU and CPU skinning paths (identical pictures), per-instance weights, a facial rig of expressions and mouth shapes that resolves ARKit, VRM, VRoid and Oculus names, easing, automatic blinking, text lip-sync and voice-level mouth, Lua `face.*`. **Not yet:** weights animated inside a clip, VRM files' own expression presets, morphs on unskinned meshes, eye look. |
| Headless verification workflow (Xvfb + lavapipe) | 🟢 | This is how every visual claim in this project's whole history has actually been checked — screenshot or log-inspect, never "should work." See docs/HISTORY.md "Build" and `docs/AI_GUIDE.md`. |
| `docs/BUGS.md` (this pair, bug side) | 🟢 | Defect log by ID (BUG-001...), symptom -> root cause -> fix; updated in the same session as each fix. |
| `docs/ROADMAP.md` (this file) | 🟢 | Per-system status; updated with every status change. |
| Scripted physics benchmark (`KHY_PHYSICS_BENCH`) | 🟢 | Same scenes at the same simulation ticks on every machine, one comparable `BENCH RESULT:` line. `KHY_PHYSICS_THREADS` overrides the worker count; the pool respects CPU affinity, so `taskset -c 0` really is 1 thread. |
| Benchmark suite (`khy_bench` + stress test in CI) | 🟢 | Headless CPU cases plus the showcase stress test on every push to main, history and trend charts on the `benchmark-data` branch; Docker hardware profiles and `KHY_VRAM_BUDGET_MB`. docs/BENCHMARKS.md. |
| `docs/HARDWARE_TESTS.md` | 🟢 | Checklist of everything only real hardware can answer, with what to send back. |
| `tools/physics_lab` (`khy_physics_lab`) | 🟢 | Headless FEMFX experiments, no window/GPU: `fracture` (stability of every pattern), `shoot` (threshold tuning), `volcano` (worst-case load), `freefall`, `rest`. |
| Cross-platform builds | 🟡 | `docker compose -f build-setup/docker-compose.yml run --rm linux / windows / android` (build-setup/docker/). Linux: builds + all tests pass in the container. Windows: MinGW-w64 cross build of every game and tool, unit tests pass under Wine. Android: native build with FEMFX off. macOS: native build and unit tests on Kees's Intel Mac (`.forgejo/workflows/macos.yml`, by hand; docs/VM_TESTS.md). Windows-MSVC: manual "Platforms" GitHub workflow. Browser: `cmake --preset web` (WebGL2, docs/WEB.md); a WebGPU backend later. iOS: builds as an app with Xcode, not run on a device yet. |
| Starter template + `tools/new_game` | 🟢 | `games/template`: a character that walks, runs, jumps, vaults and climbs, a third-person camera and a Lua level; `tools/new_game NAME` copies it; the tutorials grow it (docs/tutorials/). |
| Cookbook (`docs/cookbook/`, `games/cookbook`) | 🟢 | 70 tested Lua recipes from hello to A*, flocking and IK, with screenshots; every recipe runs headless in CI (`tools/docs_site/run_recipes.py`). |
| AI assistant support (`AGENTS.md`, `docs/skills/`, `tools/check_game`, `llms.txt`) | 🟢 | Five self-contained skills (make a game, Lua, explain, check and debug, C++); `tools/check_game` runs a game headless and ends with OK or FAILED (checked in CI); `llms-full.txt` on the docs site (docs/AI_ASSISTANTS.md). |
| Docs site (the manual book) and showcase website (Hugo) | 🟢 | The manual (`tools/docs_site/book.py`) built with `--strict` to GitHub Pages on every push, Lua API reference generated from the bindings (docs/DOCS_SITE.md); engine.kreative-kompas.com is the Hugo site in Docker (`docs/website/`). |
| Releases and packaging (`tools/packaging`, release.yml) | 🟡 | `v*` tags build a Windows zip and a Linux tarball with checksums and third-party licences, plus Android apps (docs/RELEASES.md); a download holds the editor, the games and demos, and Export Game. macOS and iOS `.app` bundles are built ([MACOS.md](MACOS.md)). **Not yet** (#57): code signing, a bundled software Vulkan driver, a run on a real Mac or iPhone. |
| Playtest checklist (`docs/PLAYTEST_CHECKLIST.md`) | 🟢 | The look-and-feel pass through every demo for a person to tick off, grouped by demo. |

---

## Coming (not in this code yet)

- **Direct3D 12**: a second renderer for Windows, and the road to Xbox. In progress; it will start switched off.
- **Better people in the character creator**: new free (CC0) base bodies, a realistic one and an anime one. In progress.
- **Hair files**: hair made in Blender, loaded as strands or sculpted locks. In progress.
- **The level made in the editor**: roads, buildings and every other piece placed and saved there, not in scripts. In progress.
- **WebGPU** in the browser, **lockstep** for strategy games, **console basics**: planned.

Plans in plain words, with what was set aside: the [website's roadmap](https://engine.kreative-kompas.com/roadmap/).

---

## How these files relate

- **`docs/AI_GUIDE.md`** — process rules or an AI/human picking up this repo
  needs to follow (verify before claiming, read real source over
  memory, small slices, etc.). Rarely changes.
- **`docs/ROADMAP.md`** (this file) — current-state snapshot, by system.
  Update when a system's status genuinely changes.
- **`docs/BUGS.md`** — specific defects, symptom → root cause → fix, cross-
  referenceable by ID. Update every time you find or fix something,
  in the same session.
- **`docs/PERFORMANCE_NOTES.md`** — real, researched architecture notes on
  how production destruction systems (RayFire, Chaos) actually solve
  the performance problems Khymera is hitting, plus a "Status" section at
  the top with measured before/after numbers and the current next steps.
- **`docs/HARDWARE_TESTS.md`** — what needs a real machine to check (a real
  GPU, many cores, the min-spec emulation, how it looks and feels), with
  exact commands and what to send back. The AI side does the code and
  sandbox measurements; this is the human side's list.
- **`docs/PLAYTEST_CHECKLIST.md`** — the look-and-feel pass a person makes
  through every demo, grouped by demo, with the thread each area came from.
  Notes written there become `docs/BUGS.md` rows or fixes.
- **`docs/GO_TO_MARKET.md`** — the free-only plan for launching and funding
  the engine, with the launch gate (which milestones must be closed).
  Open work is tracked as GitHub issues labelled `M1`/`M2`/`M3`.
- **`docs/HISTORY.md`**'s own "Immediate next slices" — the fuller narrative
  of *how* and *why*, kept for depth/reasoning. Not a replacement for
  the files above, which exist specifically so that depth doesn't
  have to be re-read (or re-derived) just to answer "does X work yet?"
