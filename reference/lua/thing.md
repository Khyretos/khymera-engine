# thing

Things made of parts - add and remove a model, light, trigger area, body or your own state while the game runs, and find things by their parts.

Things and parts (khy/Parts.h, docs/PARTS.md). A thing is a name and a bag of parts. Each kind of part (transform, model,
body, light, zone, state, or one you register) describes its fields once; the editor's Things panel, saving
(things.json) and the network sync all read that description. A light, a zone or a model part makes the real thing
at the thing's transform part and follows it; add and remove parts at any time (a door that is also flammable and
talks) and ask for "everything that has these parts" with thing.query.


## thing.add(id, kind, fields?) -> ok

Adds a part to a thing while the game runs.

Adds a part of a kind with the given fields (the rest are the defaults). A thing has one part of each kind.
- `id` (integer): The thing
- `kind` (string): transform, model, body, light, zone, state or one you registered
- `fields` (table, optional): field = value
- returns `ok` (boolean): false and a reason when it can't

## thing.create(opts) -> id

Makes a thing, optionally with parts; returns its id.

parts is a table of kind = {fields}, for example parts = {transform = {pos = Vec(0, 1, 0)}, light = {intensity = 3}}. A field a kind does not have, or a value that does not fit, is an error.
- `opts` (table): The thing
- returns `id` (integer): The thing

```lua
local lamp = thing.create{name = "lamp", parts = {transform = {pos = Vec(0, 2, 0)}, light = {intensity = 3, range = 8}}}
```

## thing.destroy(id)

Removes a thing and all its parts.

The real lights, zones and models go with it.
- `id` (integer): The thing

## thing.find(name) -> id

The id of the first thing with that name, or nil.

Finds a thing by its name.
- `name` (string): The thing's name
- returns `id` (integer|nil): The thing

## thing.get(id, kind, field?) -> value

A field of a part, or the whole part as a table.

With a field name, the value (numbers, words, true/false, Vec); without, a table of every field. nil when there is no such part or field.
- `id` (integer): The thing
- `kind` (string): The kind of part
- `field` (string, optional): One field
- returns `value` (any): The value, or a table of values

## thing.has(id, kind) -> has

Does the thing have a part of that kind?

True when the thing has the part.
- `id` (integer): The thing
- `kind` (string): The kind of part
- returns `has` (boolean): Whether it has it

## thing.kinds() -> kinds

The kinds of part there are and the fields each describes.

A list of {name, tip, open, fields = {{name, type, min, max, default, tip, unit, options}}}. The inspector draws from the same description.
- returns `kinds` (table): The descriptions

## thing.query(kinds) -> ids

Every thing that has all of these parts, oldest first.

Cheap enough for 10,000 things every frame (0.3 ms for a three-part query, against a 16.7 ms frame).
- `kinds` (table): A list of kinds: {"model", "state"}
- returns `ids` (table): A list of thing ids

```lua
for _, id in ipairs(thing.query{"state", "zone"}) do print(thing.get(id, "state", "line")) end
```

## thing.register(opts)

Describes a new kind of part of your own; no C++ needed.

A kind with fields: {name, type = float|int|bool|string|vec3|colour|enum, default, min, max, tip, unit, options, sync = bits}. The editor, saving and the network sync handle it from the description.
- `opts` (table): The kind

## thing.remove(id, kind) -> ok

Takes a part off a thing.

The real light, zone or model of the part goes.
- `id` (integer): The thing
- `kind` (string): The kind of part
- returns `ok` (boolean): Whether it had that part

## thing.set(id, kind, field, value?)

Changes a field of a part (a number is clamped to the field's range).

thing.set(id, kind, field, value) or thing.set(id, kind, {field = value, ...}). A value that does not fit the field's type is an error; an open kind (state) takes any field.
- `id` (integer): The thing
- `kind` (string): The kind of part
- `field` (string|table): A field name, or a table of fields
- `value` (any, optional): The value when field is a name
