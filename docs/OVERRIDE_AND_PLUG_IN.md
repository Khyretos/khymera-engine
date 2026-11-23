# Override, replace and plug in

Four jobs, in the order you should try them. Take the first one that does what you need.

| I want to... | Use | Needs C++? |
|---|---|---|
| change what a game's script does | put a file with the same path in a pack ([MODDING.md](MODDING.md)) | no |
| change what an engine Lua function does for my script | wrap it in a local (below) | no |
| react to what the engine does, or let scripts talk to each other | `hook.Add`, `hook.Run` ([SCRIPTING.md](SCRIPTING.md)) | no |
| add a new Lua function or a whole system | a `kke::Module` and `ScriptVM::registerFunction` ([skills/cpp-module](skills/cpp-module/SKILL.md)) | yes |
| swap a library (physics, audio, network, window, UI, render) | a backend, registered by name ([BACKENDS.md](BACKENDS.md), [BACKEND-MODULE-GUIDE.md](BACKEND-MODULE-GUIDE.md)) | yes |

Everything marked "run" below is a test in `tests/test_override_guide.cpp` or a recipe in `docs/cookbook/recipes/` (CI compiles
every recipe). What is only read from the source says so.

## From Lua

### Replace a script of the game (or of a mod)

A pack lays its files out like the game's data folder. A file at the same path replaces the game's: a pack with
`scripts/weapons/axe.lua` runs instead of the game's `scripts/weapons/axe.lua`. Load order, dependencies and DLC are in
[MODDING.md](MODDING.md); nothing else is needed.

### Wrap an engine function (for your script)

Engine tables such as `physics`, `audio` and `models` are **read-only** to a script. Assigning to one is an error that says so, and
nothing changes for anyone (run: `AScriptCannotReplaceAnEngineFunctionForEveryone`). Keep the original in a local and call it from
your own function (run: `AScriptWrapsAnEngineFunctionInALocalAndCallsTheOriginal`):

```lua
local box = physics.box
local function orangeBox(args)
  args.color = args.color or Vec(0.95, 0.55, 0.2)
  return box(args)
end
orangeBox { pos = Vec(0, 0.3, 3), size = Vec(0.6, 0.6, 0.6) }
```

The whole recipe is [wrap_engine_function.lua](cookbook/recipes/wrap_engine_function.lua). A local belongs to its script, so saving
the file (hot reload) starts clean: nothing stacks.

### Give other scripts your version

Scripts share on purpose through `shared` (and `hook.Run`). Put the replacement there and have the other scripts call it
(run: `AReplacementMadeForOtherScriptsGoesInShared`):

```lua
local old = boat.speed
shared.speed = function() return old() + 1 end   -- one script
print(shared.speed())                             -- any other script
```

### Your own events

`hook.Run("Boarded", 3)` reaches every script that did `hook.Add("Boarded", "id", fn)` (run: `AHookOfYourOwnReachesEveryScript`).
This is how one script lets the others change its behaviour without anyone replacing anything: define the event, run it where the
decision is made, let listeners answer.

### Really replace it for everyone (a game that wants GMod's rules)

`ScriptVM::Limits::isolateScripts = false` gives one shared global table: a script's `boat.speed = ...` then replaces it for every
script (run: `WithoutIsolationAScriptReplacesTheFunctionForEveryone`). It costs the isolation that marketplace content needs
([SCRIPTING.md](SCRIPTING.md) "Safety"), so use it only in a game whose scripts you all trust.

## From C++

### Add a Lua function, or replace one

`vm.registerFunction("boat", "speed", fn)` makes `boat.speed()`. Registering the same table and name again **replaces** the first
(run: `ARegisteredFunctionRegisteredAgainReplacesTheFirst`), so a game module that registers after the engine's own wins. Register at
the end of your module's `init`, after the `ScriptModule` exists (see [skills/cpp-module](skills/cpp-module/SKILL.md) for the full
module and the argument helpers).

### Add a module

A game is a list of `kke::Module`s; `app.addModule<MyModule>()` adds one. List what it needs in `dependencies()` (the order of
`init` follows it; a missing required one stops the game with your reason), find the others with `app.getModule<T>()`. Full example:
`games/cookbook/animation/CookbookPlayer.*`, explained in [cookbook/cpp.md](cookbook/cpp.md).

For loose cooperation (use it if it is there, work alone if not) implement an interface and let others call
`app.findCapability<Interface>()` ([kke/Capabilities.h](../engine/include/kke/Capabilities.h)).

### Replace an engine module

Read from `Application.cpp` (the module list is keyed by each module's concrete type; not run here): `app.getModule<T>()` and a
`dependencies()` entry look a module up by its exact type. So:

- **Leave out the engine's module and add your own of the same type**: only works if your class *is* that type (you edited the
  engine's file).
- **Subclass it** (`class MyAudio : public kke::AudioModule`): your class has a different type, so a module that asked for
  `AudioModule` does not find it. A required dependency stops the game with that module's reason; an optional one silently gets null.
- **What to do instead, in this order**: (1) swap the *backend* behind the module (next section); (2) hook in from Lua; (3) put the
  change in the engine's module as a normal engine change, with a test.

### Swap a library behind the engine (a backend)

Physics, audio, network, the window and input, UI, tools UI and render each have one small interface in `kke/` and one backend folder.
Register yours by name and select it with a setting or an environment variable, for example
`registerPhysicsBackend("mine", factory)` then `KKE_PHYSICS=mine`. The table of interfaces and the "how to write one" sections are in
[BACKENDS.md](BACKENDS.md); [BACKEND-MODULE-GUIDE.md](BACKEND-MODULE-GUIDE.md) is the step-by-step for a small model.

### Change a module while the game runs

Build it as a hot module (`kke_add_hot_module`, `KKE_HOT_MODULE(Type)`): the game swaps it in on each rebuild and keeps what
`hotSave()` returns ([HOT_RELOAD.md](HOT_RELOAD.md)).

## Which one broke? Quick checks

- "engine tables are read-only": you assigned to `physics.x`, `audio.x`...: wrap in a local instead.
- Your wrap runs twice or stacks: you stored it somewhere that survives a reload (`shared`, a global with isolation off): guard it
  with `shared.original = shared.original or physics.box`.
- A Lua function you registered has no effect: something registered the same name after you; check the module order.
- A module is "disabled" after one error: modules that throw are disabled and logged, the game carries on.
