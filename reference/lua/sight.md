# sight

Line-of-sight reveal - foes your character can't see fade out, even through see-through walls.

The camera often sees more than the player's character does: from behind, over a wall the
camera fade (player.cameraFade) made see-through. sight.* hides what the character itself
can't see (khy/ai/Sightlines.h, G597): a watched thing (a foe) shows while it is inside the
cone round where the character faces or where the camera looks, and a ray from the
character's eyes reaches its head, chest or knees. Closer than `near` or past `range` it
always shows. The rays are one budget for everything watched (rays per second, the longest
unchecked first), so ten foes cost what three did, only checked less often. The engine fades
each watched model copy out and in (its own opacity, under models.opacity's) and, once gone,
its shadow too. Off until a game turns it on with sight.setup{on = true}.


## sight.forget(key)

Stops watching a thing; its copy shows again.

For a thing that is now a friend, or gone for good. Things not watched for a second are
forgotten on their own.

- `key` (any): The thing

```lua
sight.forget(rival.id)
```

## sight.hidden(key) -> hidden, opacity

Whether the viewer can't see a watched thing now, and how much of it shows.

For what the copy's fade doesn't cover: a name sign over its head, a sound, a marker.

- `key` (any): The thing
- returns `hidden` (boolean): Out of sight (false when not watched)
- returns `opacity` (number): How much of it shows (1 when not watched)

```lua
if sight.hidden(rival.id) then sign.move(rival.sign, Vec(0, -100, 0)) end
```

## sight.setup(opts)

The tunables; sight.setup{on = true} turns the reveal on.

Fields left out keep what they were. The script that calls it owns it: when that script
stops, sight goes off and everything shows again.

- `opts` (table): The tunables

```lua
sight.setup{on = true, raysPerSecond = 70, cone = 100, fade = 0.2}
```

## sight.stats() -> stats

What sight costs - things watched, rays and ms over the last second.

For a HUD line or a proof log: whether it is on, how many things are watched, the rays and
checks since the start, the rays and milliseconds over the last whole second.

- returns `stats` (table): {on, watched, rays, checks, raysPerSecond, ms}

```lua
local s = sight.stats(); print(s.watched, s.raysPerSecond, s.ms)
```

## sight.viewer(feet, facing?, look?)

Who sees this frame (your character); sight.viewer(false) shows everything.

Call it each frame with the player's character: its feet, where its body faces and where
the camera looks (either direction may be left out). sight.viewer(false): nobody sees (split
screen, a menu, the character is down), so nothing is hidden.

- `feet` (Vec|boolean): The viewer's feet; false: nobody
- `facing` (Vec, optional): Where its body faces
- `look` (Vec, optional): Where the camera looks

```lua
sight.viewer(me.pos(), me.facing(), camera.forward())
```

## sight.watch(key, feet, instances?) -> hidden, opacity

Hide this thing while the viewer can't see it; call it each frame.

Give where its feet are and its model copies: its body and what it carries (a crate, a
weapon). The engine fades them together while the viewer can't see it. A copy left out of
the list since the last call (put down, thrown) shows again; a new one (picked up) takes the
fade at once. Without copies only sight.hidden tells. Not watched for a second (it died, the
round ended): shown and forgotten. One key per script.

- `key` (any): The thing: a number or a string
- `feet` (Vec): Where its feet are now
- `instances` (integer|table, optional): Its model copy to fade, or a list: its body and what it carries (up to 16)
- returns `hidden` (boolean): Out of the viewer's sight at the last check
- returns `opacity` (number): How much of it shows now (1 solid .. 0 gone)

```lua
sight.watch(rival.id, rival.pos, {rival.inst, rival.crate})
```
