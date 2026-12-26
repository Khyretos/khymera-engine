# editor

Drive the live editor from a script - place, relight, tweak the mood, undo, save.

The live editor (docs/EDITOR.md) from Lua, the same edits the inspector makes, with undo. Developer builds with the editor module only.

## editor.add(asset, pos, yaw?) -> inst, why

Places a model from the asset browser (a pack asset or a game path); kept by Save.

Puts the model down with its bottom at pos, as dragging it from the asset browser does (one undo step). Save keeps it in editor_placed.json ("added") and it is placed again every run.
- `asset` (string): What models.load takes: "POLYGON_Town/SM_Prop_Crate_01" or a path in the game's folder
- `pos` (Vec): Where its bottom goes
- `yaw` (number, optional): Turn about up, degrees
- returns `inst` (InstanceId): The new instance (nil when it can't be placed)
- returns `why` (string): Why not (only with nil)

## editor.camera(view?) -> pos, yaw, pitch, look

Sets or reads the editor's own camera (turning it on); degrees.

The free camera the scene view draws from. Fields left out stay as they are; pitch stops short of straight up or down. {pos = Vec, look = Vec} stands it at pos looking at the point look, to frame a spot for a picture (BUILD 19 Dec).
- `view` (table, optional): {pos = Vec, yaw = degrees (0 looks along -z), pitch = degrees}, or {pos = Vec, look = Vec}
- returns `pos` (Vec): Where it is
- returns `yaw` (number): Degrees
- returns `pitch` (number): Degrees
- returns `look` (Vec): The point it looks at

## editor.delete(inst) -> ok

Deletes a model as Del does - removes one placed in the editor, hides one code makes.

A model placed in the editor is removed (Save forgets it); one a script makes is hidden (kept by Save); one the game's C++ makes is hidden until the game stops. One undo step.
- `inst` (InstanceId): The model
- returns `ok` (boolean): Something changed

## editor.dirty() -> dirty

True when there are edits not saved yet.

Whether edits were made since the last save.
- returns `dirty` (boolean): Unsaved edits

## editor.drop(inst) -> ok

Moves a model straight down onto the surface under it, as End does.

Lands it on the first physics shape, model or the ground (y = 0) under its bottom. One undo step.
- `inst` (InstanceId): The model
- returns `ok` (boolean): It moved (or already rested there)

## editor.duplicate(inst) -> copy, why

Copies a model beside itself, as Ctrl+D does; kept by Save.

A copy one width to the right (snapped), in the same group. Models made in code (no file) can't be copied.
- `inst` (InstanceId): The model
- returns `copy` (InstanceId): The copy (nil when it can't be copied)
- returns `why` (string): Why not (only with nil)

## editor.faces(on)

Marks the selected model's faces in the scene view - fronts green, backs red.

As Surfaces > Show faces in the inspector. Its biggest triangles get a green line along the way they face and a red one behind.
- `on` (boolean): Show (true) or hide

## editor.group(inst, name)

Puts a model in a scene tree group, as the editor's Put in group does (one undo step).

Files the model under that group in the scene tree; Save keeps it for models a script placed (editor_placed.json "groups"). "" takes it out.
- `inst` (InstanceId): Any model instance
- `name` (string): The group; slashes nest

## editor.groupInfo(path, opts?) -> info

The id, icon and script of a scene group; with an icon it sets the icon.

The id is made on first use. Gives {id, icon, script}.

- `path` (string): The group path, e.g. "Park/Trees"
- `opts` (table, optional): {icon = "tree"} sets the icon
- returns `info` (table): {id, icon, script}

## editor.light(light, edit) -> key

Edits a script's light (pos, color, intensity, range, cone); returns its saved key.

Changes a script-placed light the way the inspector does; the edit is saved under the light's key and wins over the script's numbers next time.
- `light` (Handle): From light.point
- `edit` (table): What to change
- returns `key` (string): The key the edit is saved under

## editor.lock(instance, on?) -> locked

The Scene tree's padlock: a locked model stays put and is not picked.

One undo step. Gives the state.

- `instance` (integer): A model instance
- `on` (boolean, optional): true locks, false unlocks; left out only reads
- returns `locked` (boolean): Locked now

## editor.look(edit)

Edits the mood's look - exposure, sun direction and height, sun, fill, fog.

Changes the current mood's values as the inspector does (with undo).
- `edit` (table): What to change

## editor.makePrefab(inst) -> ok, msg

Makes a prefab of a placed model and the lights around it (inspector: Make prefab).

Saves <game>/prefabs/<name>.prefab.json, named after the model's file, with every light inside its bounds (plus half a metre) as a light part. The model becomes a copy of the new prefab. docs/EDITOR.md "Prefabs".
- `inst` (InstanceId): The model
- returns `ok` (boolean): Made and saved
- returns `msg` (string): The prefab's name, or why not

## editor.model(which?, byPack?) -> asset

The model Place and the pad's Y put down; sets it or steps through the browser.

A name (as models.load takes it) sets it; a number steps to the next (1) or the previous (-1) model in the browser's order, or the next pack with byPack. The browser's filter is kept.
- `which` (string|number, optional): An asset name, or 1 / -1 to step
- `byPack` (boolean, optional): Step a pack at a time
- returns `asset` (string): The model picked now ("" when the game has none)

## editor.move(inst, by, turnDegrees?) -> ok, why

Moves a model by so many metres and turns it, one undo step (the pad's D-pad).

The model is picked (as editor.select) and moved by the offset, then turned by the degrees about its up axis. Kept by Save. Models the game's C++ made can't be moved here.
- `inst` (InstanceId): The model
- `by` (Vec): How far, in metres
- `turnDegrees` (number, optional): How far to turn it
- returns `ok` (boolean): Moved
- returns `why` (string): Why not (only with false)

## editor.moveIntoScene(file?) -> moved, note

Makes a script's models, static boxes and lights the scene's own, editable copies.

File > Move Script Content into Scene (G899). The editor places a copy of each model, static box and light the script made (boxes as the scene_box prefab, sized and tinted, with their friction; lights as scene_light prefabs), and keeps the script's own unseen, without a collider and switched off, found again every run by where the script put them. Copies keep texture, paint and models.color colours. What the script moves, shows, animates or changes stays with it. With no file, the picked things (the Scene tree's Move into Scene). One undo step; Save keeps it.
- `file` (string, optional): The script file, as "town1.lua"; nil for the picked things
- returns `moved` (integer): How many copies were made
- returns `note` (string): What moved, and what stayed with its maker and why

## editor.open(on?) -> open

Whether the editor is open; pass true or false to open or close it.

Opens or closes the editor and returns whether it is open.
- `on` (boolean, optional): Open (true) or close
- returns `open` (boolean): Open now

## editor.paint(paint, everyCopy?) -> ok, why

Paints the selected model's paint slots, for this copy or every copy; kept by Save.

As Surfaces > Paint in the inspector (one undo step), the same paint as models.paint but kept in editor_placed.json; {} takes it off. A model the game's C++ made can only take one for every copy.
- `paint` (table): {main, secondary, tertiary (Vec, sRGB 0..1), decal (a picture file)}
- `everyCopy` (boolean, optional): Every copy of its asset
- returns `ok` (boolean): Done
- returns `why` (string): Why not (only with false)

## editor.panel(panel) -> ok, why

Adds a panel of your game's own to the editor.

The panel shows the game's tune settings whose names start with `settings`, the `notes` as lines of text and a button for each name in `buttons`. A button runs hook "EditorPanel" with the panel's id and the button's name. Calling it again with the same id replaces the panel (docs/EDITOR.md "Game panels").

- `panel` (table): {id, title, tip, settings, notes (a string or a list), buttons (a string or a list)}; only id is needed
- returns `ok` (boolean): The panel was added
- returns `why` (string): Why not (only with false)

```lua
editor.panel{id = "weaponArts", title = "Weapon arts", settings = "arts", buttons = {"Reset"}}
```

## editor.part(name) -> ok

Picks one part of the selected prefab copy, as clicking it in the inspector does.

The part gets the gizmo and its fields show in the inspector. Select the copy first (editor.select or a click). An empty name picks no part.
- `name` (string): The part's name ("glow", "grip")
- returns `ok` (boolean): The selected model is a prefab copy with that part

## editor.place(instance, edit) -> key

Moves, turns, scales, tints or hides a model a script placed; returns its saved key.

Edits a script-placed model's placement; what is left out stays.
- `instance` (InstanceId): From models.spawn
- `edit` (table): What to change
- returns `key` (string): The key the edit is saved under

## editor.placeHere(asset?) -> inst, why

Puts a model where the middle of the view looks, as Place and the pad's Y do.

On the surface there (Land on surfaces), else on the ground, snapped to the grid. Kept by Save. Needs the editor open on the Scene view.
- `asset` (string, optional): The model; the picked one (editor.model) when left out
- returns `inst` (InstanceId): The new model, or nil
- returns `why` (string): Why not (only with nil)

## editor.redo() -> done

Redoes the last undone edit; true if there was one.

Redoes the last undone edit.
- returns `done` (boolean): False when there was nothing to redo

## editor.removePanel(id) -> removed

Takes a panel made with editor.panel out of the editor.

The game's settings the panel showed stay as they are.
- `id` (string): The panel's id
- returns `removed` (boolean): There was such a panel

## editor.rename(instance, name)

Renames a model in the scene tree (as F2 does); one undo step.

An empty name takes the name off; the tree shows the file's name again.

- `instance` (integer): A model instance
- `name` (string): The new name, e.g. "Big oak"

## editor.renameGroup(from, to)

Renames a group and everything in it; one undo step.

A path with / moves it inside another group.

- `from` (string): The group, e.g. "Trees"
- `to` (string): The new path, e.g. "Park/Trees"

## editor.run(command) -> ok

Runs a command of the command palette by its id, as its menu entry or shortcut does.

The ids are the palette's (Ctrl+Shift+P shows them in its tooltips, docs/EDITOR.md "Commands and shortcuts"), e.g. scene.frame flies the camera to the selection. False when there is no such command or it is disabled now.
- `command` (string): "scene.frame", "view.assets", "ui.toggle"...
- returns `ok` (boolean): It ran

## editor.save() -> ok, message

Saves the edits; returns ok and what happened.

Writes the edits to the game's files, as the editor's Save does.
- returns `ok` (boolean): True when saved
- returns `message` (string): What happened

## editor.select(inst)

Picks a model as a click does; the inspector and the gizmo follow.

The model becomes the selection (the scene tree, the inspector, the gizmo). Pictures and tests use it to show one thing.
- `inst` (InstanceId): The model

## editor.selected() -> inst

The picked model, or nil.

The model the scene view, the tree or the controller's A picked last; nil when nothing is picked or the pick is not a model.
- returns `inst` (InstanceId): The picked model, or nil

## editor.shape(name) -> ok

Picks one interaction shape of the selected model, as clicking it in the inspector does.

The grab point, sit area or use zone gets the gizmo and its fields show in the Interactions section. Select the model first (editor.select). An empty name picks none.
- `name` (string): The shape's name ("grip", "seat")
- returns `ok` (boolean): The selected model's asset has that shape

## editor.snap(metres?, degrees?) -> metres, degrees

Sets or reads the grid step and the turn step; 0 metres turns snapping off.

The steps that dragging, dropping, placing and the controller's D-pad move and turn by (Preferences > Snap).
- `metres` (number, optional): The grid step; 0 turns snapping off
- `degrees` (number, optional): The turn step
- returns `metres` (number): The grid step (0 when off)
- returns `degrees` (number): The turn step

## editor.tag(inst, tag, on, thisCopy?) -> ok, why

Gives a model a tag or takes it off, for every copy of its asset or only this copy.

As the Interactions section's tag buttons (one undo step; Save writes interactions.json). With thisCopy the copy keeps its own list, filed under its copy key (a generated piece's generator, seed and placement; a script's key otherwise), and stops following its asset.
- `inst` (InstanceId): The model
- `tag` (string): "garbage", "pickup", any word
- `on` (boolean): Give it (true) or take it off
- `thisCopy` (boolean, optional): Only this copy (default: every copy of its asset)
- returns `ok` (boolean): The tag was set
- returns `why` (string): When not: why (no key to file it under)

## editor.texture(file, everyCopy?) -> ok, why

Paints the selected model with another texture, for this copy or every copy; kept by Save.

As Surfaces > Texture in the inspector (one undo step). A path in the game's or the packs' folder, or a full path; "" puts its own back. A model the game's C++ made can only take one for every copy.
- `file` (string): The texture ("" for its own)
- `everyCopy` (boolean, optional): Every copy of its asset
- returns `ok` (boolean): Done
- returns `why` (string): Why not (only with false)

## editor.undo() -> done

Undoes the last edit; true if there was one.

Undoes the last edit.
- returns `done` (boolean): False when there was nothing to undo

## editor.visible(instance, on?) -> shown

The Scene tree's eye: shows or hides a model; Save keeps it for placed models.

Gives the state; an error when it cannot be set.

- `instance` (integer): A model instance
- `on` (boolean, optional): true shows, false hides; left out only reads
- returns `shown` (boolean): Shown now

## editor.where(inst) -> pos, scale

Where any model stands now (the console and tests).

Unlike models.position, which is for a script's own models, this reads any model, the editor's placed ones too.
- `inst` (InstanceId): A model
- returns `pos` (Vec|nil): Its position, or nil when it is gone
- returns `scale` (Vec): Its size along its own axes (not when it is gone)
