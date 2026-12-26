# asset

The project's assets by UUID - find one by its id, ask a path for its id, list them.

Every asset of the project (a model, picture, sound, font, script, UI page, scene, level, prefab or data file) has a UUID, kept in a
small `.meta` file beside it (docs/UUIDS.md). The id stays when the file is renamed or moved through the engine or the editor, so a
save file or a script that remembers the id still finds it. Only the project's own folder is looked at.


## asset.byId(id) -> asset

The project asset with this UUID, or nil.

Finds an asset of this project by its UUID. For a model asset the model is loaded too (`a.model`, or nil and `a.why`).
- `id` (Uuid): The asset's UUID
- returns `asset` (Asset|nil): nil when this project has no asset with that id

```lua
local a = asset.byId(saved.hatId)
if a then models.spawn(a:as("model"), {pos = Vec(0, 0, 0)}) end
```

## asset.idOf(path) -> id

The UUID of the asset at a project path (made if it has none yet), or nil.

The UUID of the asset at `path` (inside the project, with /). An asset with no id yet gets one, and its .meta is written. nil for a file that is not an asset.
- `path` (string): e.g. assets/models/crate.glb
- returns `id` (Uuid|nil): nil for a missing file or a file that is not an asset

## asset.list(kind?) -> assets

Every asset of the project, or those of one kind.

The project's assets in path order, each with id, kind, path and name; `kind` narrows it (model, image, sound, font, script, ui, scene, level, prefab, data).
- `kind` (string, optional): Only this kind
- returns `assets` (Asset[]): In path order
