# probes

Light probes - bake, keep live, save and load the bounce light of a level (ENG-F15).

Light probes (docs/RENDERING_PRINCIPLES.md "Light probes"): a grid of points that each know the
light arriving from every direction, bounces included, so indoor and shaded places are lit right.
Bake them once, keep them live (they relight themselves as lights and things move), or save and
ship them with the game's scenes.


## probes.bake(opts?) -> ok, reason

Bakes a probe grid (around the static scene, or a box); true, or nil and why.

Bakes probes over the box, or around the static bodies when no box is given (a little past
the walls). The bake runs over the next frames (probes.progress). auto re-bakes when the scene
changes; live keeps the probes relighting themselves afterwards.

- `opts` (table, optional): Where and how
- returns `ok` (boolean|nil): True when the bake started
- returns `reason` (string|nil): No static bodies and no box, or nothing to bake through

```lua
probes.bake{spacing = 1.5, live = true}
```

## probes.clear()

Removes the probe grid; the sky's ambient lights everything again.

Throws the probes away.

## probes.glow(scale?) -> scale

How much glowing materials light the probes (1 as they are, 0..16).

Scales the light glowing (emissive) materials give the probes, times the player's "Light from glowing things" setting.
- `scale` (number, optional): 0 none, 1 as they are, up to 16
- returns `scale` (number): The game's value now

## probes.info() -> info

The grid there is (size, live and instant bounce state and costs), or nil.

What the probe grid is like, or nil when there is none.
- returns `info` (table|nil): {min = Vec, max = Vec, count = probes, spacing = metres, live = boolean, sweeps = live sweeps done, probeMs = slowest probe update, waitMs = time waiting, instant = instant bounce running, instantMs = its last relight, patches = its surface patches, build = how far its (re)build is, 1 = none}

## probes.live(on, opts?) -> ok, reason

Keeps the probes relighting themselves (on), or stops it; true, or nil and why.

Live probes relight themselves a few at a time (budget milliseconds a frame), keeping keep of the
old light each sweep (0.85 settles in about 15 sweeps). The sun, lamps and sky are read every frame;
models and static bodies are gathered again once they have moved and held still. Needs a grid.
instant = true: instant bounce (docs/RENDERING_PRINCIPLES.md "Instant bounce"). Each probe's rays
are traced once more (budget milliseconds a frame) and what they hit is kept as surface patches;
after that the whole grid is relit every frame from them (about a millisecond for a few thousand
probes), so a lamp switched on or the sun moving lights the room in the next frame. A level that
moves is gathered again and the patches rebuilt. The player's "Instant bounce light" setting off
falls back to the slices.

- `on` (boolean): true to start, false to stop
- `opts` (table, optional): How
- returns `ok` (boolean|nil): True when done
- returns `reason` (string|nil): When there is no grid yet

## probes.load(name) -> ok, reason

Loads probes saved with probes.save; true, or nil and why.

Loads <name>.kkprobes from the game's scenes folders (a game ships them beside its scenes), then from probes/.
- `name` (string): A plain name (letters, digits, - and _)
- returns `ok` (boolean|nil): True when loaded
- returns `reason` (string|nil): When there is no such file

## probes.progress() -> progress

How far a bake is, 0..1, or nil when none is running.

The running bake's progress.
- returns `progress` (number|nil): 0..1, or nil

## probes.save(name) -> path, reason

Saves the probes as probes/<name>.kkprobes in the game's folder; the path, or nil and why.

Writes the grid to probes/<name>.kkprobes; move it beside a scene to ship it.
- `name` (string): A plain name
- returns `path` (string|nil): Where it was written
- returns `reason` (string|nil): No probes, or the file can't be written

## probes.show(on?) -> on

Whether surfaces use the probes (false = as if there were none, to compare).

Turns the probes' light off and on without throwing them away, for comparing.
- `on` (boolean, optional): Use the probes
- returns `on` (boolean): Shown now

## probes.visibility(on?) -> on

Keep probe light out of walls (on by default; ENG-F01).

Each probe lights only what its rays could see, so light stays out of walls. The player's "Keep light out of walls" setting sets it too.
- `on` (boolean, optional): On or off
- returns `on` (boolean): On now
