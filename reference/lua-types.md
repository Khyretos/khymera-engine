# Value types

- `Vec` (class): A 3D vector (x, y, z) in metres; every position, direction and push is one.
- `Thing` (alias): The id of a placed thing (a play block, a person, a prop); 0 or nil is nobody.
- `BodyId` (alias): The id of a physics body made with physics.box or physics.sphere.
- `ModelId` (alias): A loaded model asset (models.load); spawn it as many times as you like.
- `InstanceId` (alias): One placed model in the world (models.spawn); anim.* and face.* take it.
- `DocId` (alias): An open RmlUi document (ui.open, ui.load).
- `Handle` (alias): A number naming something the engine keeps for you (a light, an effect, a timeline).
- `Color` (alias): A colour as Vec(r, g, b) or {r, g, b}, each 0..1.
- `Uuid` (alias): An id that never changes: 36 characters, as in 3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f.
- `Entity` (class): A placed thing found by its id (scene.byId): its kind, its thing number and the script that placed it.
- `Asset` (class): A project asset found by its id (asset.byId, asset.list): kind, path and name.
