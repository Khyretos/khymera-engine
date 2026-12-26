# scene

Load and unload scene files (placed models and bodies), at once or in the background.

Scenes (docs/SCENES.md): <name>.scene.json/.yml files in the game's scenes/ folder, the shared
scenes/ folder and installed packs. A scene places models and physics bodies at an origin and
can name a spawn point. A script can hold up to 64 scenes, and 8 background loads at a time.


## scene.byId(id) -> entity

The placed model or light with this UUID, or nil; the id survives renames and edits.

Finds a placed model or light by its UUID (docs/UUIDS.md). The id of a thing a script placed comes from the project's id and the
script's key, so it is the same on every run and every machine; a thing placed in the editor keeps the id it was given for good.
Use it instead of remembering a number or a name: `scene.byId(id):as("model")` is the thing for models.move.

- `id` (Uuid): The thing's UUID, from scene.idOf or the Inspector's ID row
- returns `entity` (Entity|nil): nil when nothing has that id right now

```lua
local id = scene.idOf(crate)           -- keep this in a save file
local e = scene.byId(id)               -- later, even after a restart
if e then models.move(e:as("model"), Vec(0, 2, 0)) end
```

## scene.cancel(ticket) -> cancelled

Drops a background load not handed over yet; true if it was found.

Cancels a scene.loadAsync of this script; its callback is not called.
- `ticket` (integer): From scene.loadAsync
- returns `cancelled` (boolean): False if it had finished or isn't this script's

## scene.current() -> name

The name of the editor's scene the game is in, or nil.

The open scene (scene.switch, game.json "startScene", the editor's File > Open Scene); nil when the game has none of the editor's scenes.
- returns `name` (string|nil): The scene's name

## scene.idOf(thing, kind?) -> id

The UUID of a placed model (or a light, with "light"), or nil when there is none.

The UUID of the model instance `thing` (models.spawn's number), or of the light in slot `thing` with kind "light" (docs/UUIDS.md).
- `thing` (integer): A model instance, or a light's slot
- `kind` (string, optional): "light" for a light's slot (default: a model)
- returns `id` (Uuid|nil): nil when there is no such thing

## scene.list() -> names

The names of every scene the game can load.

Scene names from the game's scenes/ folder, the shared one and the installed packs, sorted, each once.
- returns `names` (string[]): Scene names

## scene.load(name, origin?) -> id, missing

Loads a scene at an origin; returns its id and how many assets were missing.

Loads the scene now (the frame waits). Assets that are not installed are left out and counted.
- `name` (string): A name from scene.list()
- `origin` (Vec, optional): Where its 0, 0, 0 goes
- returns `id` (Handle|nil): For scene.unload and scene.spawnPoint
- returns `missing` (integer|string): Assets not installed, or the reason it failed

```lua
local id, missing = scene.load("town_block", Vec(0, 0, 0))
local pos, yaw = scene.spawnPoint(id)
```

## scene.loadAsync(name, origin?, fn?) -> ticket, reason

Loads a scene in the background, calling fn(id, missing) when it is in; returns a ticket.

scene.load without the wait (ENG-F64): the file and its models are read on a worker thread
while the game runs, then the scene goes into the world between frames and fn gets the scene
id and how many assets were missing, or nil and why.

- `name` (string): A name from scene.list()
- `origin` (Vec, optional): Where its 0, 0, 0 goes
- `fn` (function, optional): fn(id, missingOrReason)
- returns `ticket` (integer|nil): For scene.cancel
- returns `reason` (string|nil): No such scene, or too many scenes

## scene.loading() -> n

How many of this script's background loads are not in yet.

The number of this script's scene.loadAsync loads still in flight.
- returns `n` (integer): Loads in flight

## scene.spawnPoint(id) -> pos, yaw

Where a loaded scene says the player starts - position and yaw.

The scene's spawn point (moved by its origin) and the way to face, in degrees.
- `id` (Handle): From scene.load
- returns `pos` (Vec): Spawn position
- returns `yaw` (number): Degrees

## scene.switch(name) -> ok, reason

Goes to another of the editor's scenes before the next frame; true, or nil and why.

The editor's scenes (File > Save Scene As, scenes/<name>.scene.json in the game's folder): between this frame and the
next, the open scene's things go and this scene's come, the player moves to its spawn point (when the game's
`player.teleport` exists, as in the starter kits) and hook "SceneChanged" runs with the name, the spawn point and its
turn. What scripts placed stays: the scripts are the game's, not a scene's. game.json "startScene" says which scene the
game opens with (File > Start the Game Here).

- `name` (string): A scene in the game's scenes/ folder, without .scene.json
- returns `ok` (boolean|nil): true: it opens before the next frame
- returns `reason` (string|nil): No such scene

```lua
hook.Add("SceneChanged", "hud", function(name, spawn, yaw)
  print("now in " .. name)
end)
-- at the exit door:
scene.switch("level_2")
```

## scene.unload(id)

Takes a loaded scene's models and bodies out of the world.

Unloads a scene this script loaded.
- `id` (Handle): From scene.load
