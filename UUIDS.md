# UUIDs: a name that never changes

Every asset and every placed thing has a UUID: 36 characters such as
`3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f`. A name or a path changes when you rename or
move a file; the UUID does not. Saved levels, scripts and the editor name a thing by its
id, so a renamed crate or a moved picture is still found.

Status of what is written here: **[theory]** until the replay in `tests/test_ids.cpp` and the
mouse tests have run it on the build PC (see `TASKS.md` 234). Nothing on this page has been
clicked through in the editor yet.

## Assets: the `.meta` file beside each one

`assets/models/crate.glb` has `assets/models/crate.glb.meta`:

```json
{ "format": "khy.meta", "version": 1, "uuid": "3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f" }
```

- The editor, `./khy analyze --fix` and the first run of a game in your project make the
  `.meta` files. Commit them with the assets.
- Move or rename an asset in the editor (or with `AssetRegistry::move`) and its `.meta` moves
  with it. If you move a file by hand, move its `.meta` too.
- Copied a file with the file manager? The `.meta` was copied as well, so two files share an id.
  The next scan notices (`./khy analyze` says H010), keeps the id on the older file and gives the
  copy a new one.
- A `.meta` whose asset is gone (H012) is just clutter: delete it.
- Which files get ids: models, pictures, sounds, fonts, Lua scripts, UI pages (`.rml`, `.rcss`),
  scenes, levels, prefabs and data files in the usual asset folders. Not `game.json`, not
  `editor_placed.json`, not C++ or Markdown.
- Only the project's own folder is looked at. A project is its own world (docs/ISOLATION.md).

## Things in the world

| Kind of thing | Where its id comes from | Saved in |
|---|---|---|
| Model or light a script placed | derived from the project's id and the script's key (`level.lua#3`), the same on every run and every machine; a saved id wins | `editor_placed.json` `"ids"` (only when it was saved) |
| Model the editor placed | random, made when it is placed, kept for good | `editor_placed.json` `"ids"` |
| Level brush or entity | random, made when the level is saved | the level's `"id"` |
| Scene object (`*.scene.json`, `.kkb`) | random, made by `SceneFile::ensureIds` (the sandbox does it for each object it places) | the object's `"id"` |
| A thing the engine made itself (C++) | random, for this run only (`stable` is false) | nowhere |

The project's own id is in `.khy/project.json` (docs/PROJECT_REGISTRY.md).

## In Lua

```lua
local id = scene.idOf(crate)                 -- a model's UUID (scene.idOf(slot, "light") for a light)
local e  = scene.byId(id)                    -- an Entity, or nil when nothing has it now
if e then models.move(e:as("model"), Vec(0, 2, 0)) end
print(e.kind, e.key, e.script)               -- "model", "level.lua#3", "level.lua"

local a = asset.byId(saved.hatId)            -- an Asset, or nil
local model = a and a:as("model")            -- loaded: the ModelId for models.spawn
local path  = asset.idOf("assets/models/crate.glb")
for _, s in ipairs(asset.list("script")) do print(s.path, s.id) end
```

`e:as("model" | "light" | "script")` and `a:as(<its kind>)` cast to what you need and give `nil`
and the reason for anything else.

## In the editor

Pick a model or a script light: the Inspector's **Identity** section shows its **ID** with a
Copy button. `Project > Analyze Project` (File menu) checks the ids with everything else.

## From a terminal

`./khy ids <project> [kind]` lists every asset with its id, `./khy ids <project> --find <uuid>`
says which asset has one. The same two commands are MCP tools.

## Code

`khy/Uuid.h` (`Uuid::make`, `derive`, `parse`), `khy/AssetIds.h` (`AssetRegistry`),
`khy/ProjectRegistry.h`, `ScriptModule::entityId` / `findEntity`, `Level::ensureIds`,
`SceneFile::ensureIds`. Random ids come from the operating system, never from the game's seeded
generator, so a replay cannot give two things the same id.

## Not done yet

- Moving or renaming an asset in the editor's file tree does not go through `AssetRegistry::move`
  yet (the editor's file panel is owned by the editor thread).
- Assets inside baked exports: the bake must copy the `.meta` files (bake thread).
- References by id in saved data (a prefab naming its model by id) are not written yet; today
  an id is looked up, not stored by other files.
