# Trigger areas (zones)

A zone is a box, a sphere or an upright capsule in the world that tells you when something goes in, stays in and comes
out. You don't test "is the player in it?" every frame yourself.

```lua
zone.track("player", 1, function() return player.position() end)   -- only a Lua-only game needs this line

zone.add {
  name = "door pad", pos = Vec(0, 1, 2), size = Vec(2, 3, 2), who = "player",
  onEnter = function(e) print("in", e.kind, e.id) end,
  onLeave = function(e) print("out") end,
  inside  = function(e, dt) end,          -- every frame it stays in
}
```

`docs/cookbook/recipes/zone_door.lua` is the door that opens when you stand on the pad. The functions are in
[the Lua API](reference/lua-api.md) (`zone.add`, `set`, `remove`, `find`, `list`, `inside`, `count`, `has`, `track`,
`untrack`); the hooks `ZoneEnter` and `ZoneLeave` fire for every zone too, with `{zone, name, kind, id}`.

## What counts as a thing

Each thing has a **kind** and an **id**:

| Kind | Where it comes from | Id |
|---|---|---|
| `player` | a C++ game's character (`ScriptModule::setPlayerFeet`), or your own `zone.track` | 1 |
| `body` | every physics body that is moving or just woke up | the body's id |
| `agent` | the navmesh crowd (`crowd.add`) | the agent's id |
| anything else | `zone.track(kind, id, function)` | what you give |

A zone's `who = "player body"` lets only those kinds count; empty lets all of them.

## Rules

- **Fast things:** a thing that moves further than the zone is wide in one frame still counts. The step from where it was
  to where it is is tested as a line, so it gets its Enter and its Leave in the same frame.
- **Sleeping bodies** stay inside; they are not asked about again until they wake.
- **A thing that goes away** (a body removed, an agent gone, `zone.untrack`) gets a Leave.
- **A zone that is removed** (`zone.remove`, or its script unloads) just stops: no Leave.
- **A zone that moves** (`zone.set`) lets out what it no longer holds, with a Leave, on the next frame.
- At most 4096 zones and 1024 tracked things. 1,000 zones and 200 moving things cost about 1.3 ms an update on one
  core in the worst case (everything near everything); a normal level is far below that.
- No physics library is behind it: the host of an online game works out the same answer for everyone from the same
  positions (docs/DETERMINISM.md).

## In the editor

The **Zones** tab (Scene view, bottom panels): every zone with its shape, which script made it, how many things are
inside and how many entered so far. **Draw** shows every zone in the scene view (green when something is inside, blue when
empty; the picked one is thicker with its name). Pick one to change its shape, position, size, radius, height and turn
while the game runs. **Box, Sphere, Capsule** make a zone where the camera looks (it exists with no script); **Save**
(Ctrl+S too) writes `zones.json` next to the game's scripts:

- zones made in the editor are listed under `added`, and exist whenever the game starts;
- a script's zone that you moved or resized is saved under `changed` by its **name**, and its script's `zone.add` then
  takes that place and size. Give your zones names.

`KKE_EDITOR_ZONES=door` opens the panel on a zone; `KKE_EDITOR_ZONES_STEP=add,sphere,capsule,next,move,grow,save` does one
step every 90 frames (for pictures).

## Replaces

The hand-made test in the old `zone_door.lua` (six comparisons each frame).
