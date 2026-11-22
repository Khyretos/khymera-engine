# Anatomy of a demo

A demo is a small program that shows one engine feature *and* all the engine's systems around it
([DEMO_COVERAGE.md](../DEMO_COVERAGE.md) says which system each demo shows, and `tools/ci` fails when one is missing).
We use `demos/voxel_demo` as the example because it is small: five files.

```
demos/voxel_demo/
  game.json       the project file
  main.cpp        the whole C++ side: which modules the demo uses
  CMakeLists.txt  how it is built
  scripts/voxels.lua   the demo itself: worlds, tools, the guided tour
  README.md       what you see, which keys, how it is built
```

## 1. `main.cpp`: pick modules

```cpp
kke::Application app("Kreative Kompas Engine - Voxels", 1280, 720);
app.setMood("clear_day");
app.addModule<kke::SettingsModule>("settings.json");      // graphics, audio, accessibility
app.addModule<kke::InputModule>("voxel_demo_input.json");  // rebindable controls
app.addModule<kke::DemoControlsModule>();                  // the controls every demo shares, and the bar that shows them
app.addModule<kke::RigidBodyModule>();                     // physics (Jolt behind the engine)
app.addModule<kke::ModelModule>();                         // models.* in Lua
app.addModule<kke::UiModule>();                            // HUD and menus
app.addModule<kke::GameShellModule>("Voxels", "...");      // pause menu, settings, quit
app.addModule<kke::AudioModule>();
app.addModule<kke::ScriptModule>(scriptsFolder);           // Lua: the demo is in here
app.addModule<starter::PlayerModule>();                    // the starter game's character
app.run();
```

A **module** is a lego piece with a lifecycle (`kke/Module.h`): `init`, `update(dt)` every frame, `fixedUpdate` at a
fixed rate (physics, netcode), `render`, `ui` for developer panels, and `onInput(const InputEvent&)` for the keyboard,
mouse, pad and touch. Modules do not know each other; they find each other through the `Application`. A module that
crashes is isolated: the rest keep running.

## 2. Lua: the demo itself

`scripts/voxels.lua` registers **hooks** (Garry's Mod style) and calls the engine's Lua tables:

```lua
hook.Add("Init", "voxels.start", function() ... voxel.create{ ... } end)   -- once, at start
hook.Add("Think", "voxels.frame", function(dt) ... end)                    -- every frame
```

The list of hooks is in [`docs/api/lua/_hooks.yaml`](../api/lua/_hooks.yaml); the tables are in the [Lua API](../reference/lua-api.md);
[SCRIPTING.md](../SCRIPTING.md) explains hot reload and the sandbox.

## 3. The player, the controls, the HUD

- **Player**: the starter game's `PlayerModule` (`games/template`) is reused, so every improvement to the character
  reaches every demo.
- **Controls**: `DemoControlsModule` gives every demo the same keys (the demo bar at the bottom shows them) and the
  third-person controller and camera. `docs/DEMO_PANEL.md` is the F3 panel.
- **HUD**: an `.rml` file shown through a `kke::ui::Page` ([the new API page](new-apis.md)).
- **Sound**: real recorded sounds, or sounds made from materials (`audio.*`, `AudioModule`).
- **Art**: Synty pieces found by name; plain shapes stand in when a pack is missing, with a log line that says so.

## 4. `CMakeLists.txt`: build

`kke_add_game(NAME main.cpp ...)` builds the program into `bin/demos/`. The rest copies `game.json`, the scripts, the
fonts and the shaders it needs next to the program, and sets two paths so scripts run **straight from the source folder
while you develop** (save, and the running demo reloads) and from the installed copy when shipped.

## 5. The rules every demo follows

1. Shows its feature, and all engine systems (coverage check).
2. Same shared controls, third-person controller and camera.
3. Real art and real sounds, not placeholders.
4. Editable in the editor; every effect has tunable numbers.
5. 0 warnings; motion has a video; visual work has a look-OK ([lessons](../lessons/index.md) hold what "good" means).
6. A README that says what you see and which keys to press.

## Make a demo of your own

```sh
tools/new_game my_demo            # start from the template
# edit games/my_demo/scripts/game.lua, or add a module
tools/check_game my_demo --shot look.jpg
```

Then add a line to `docs/DEMO_COVERAGE.md` and an entry to [`recipes.yaml`](recipes.yaml) (the check tells you if you forget).
