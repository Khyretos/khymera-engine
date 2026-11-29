# Handover: the player is thrown up by broken wall pieces

For whoever works on the engine C++. Tracked in this project's `TASKS.md`, item **1.36**.
Written 2026-11-27 by the editor's assistant, from a test in the live editor.

## The problem

Walking over the pieces of a broken wall, the character suddenly shoots up into the air.
Kees: "if you walk over the debris you can see the character suddenly jumping up".

What should happen with a piece of rubble is only one of three things:
1. step onto it,
2. step over it,
3. push or kick it away.

Nothing should ever throw the player up.

## What was measured (live editor, real rubble after a small hole in the red wall)

The player was walked with `player.steer` over the pieces, and the feet's height was logged
every physics step (60 Hz).

| Walk | Pieces under it | Feet rose to | Fastest rise |
|---|---|---|---|
| 1, near (-12.7, -1.9) | one 30 cm piece | 0.30 m (0 -> 0.18 m in 2 steps) | 5.7 m/s |
| 2, near (-22.5, 2.6) | small bits, 6-14 cm tall | 0.6 m, then 0.39 -> 1.07 m in about 5 steps | **11.2 m/s** |

In walk 2 the player landed on top of the 1.07 m wire cage next to the pile. That is three
times the character's step height (0.35 m). The rise is a real flight: it leaves the pieces
fast and slows down like anything thrown, so it is not the step-up rule alone.

## Most likely cause (theory, not proven)

`engine/src/backends/jolt/JoltWorld.cpp`, the character's step update (around line 1590):

```cpp
if (grounded) {
    // On the ground: walk with it (moving platforms), jump off it.
    v = ch.GetGroundVelocity() + move;
```

On the ground the character takes on the velocity of the body it stands on. That is right
for a lift or a cart, but a broken piece counts as ground too. A small loose piece moves when
it is stood on: it tips under the capsule, or `kickLoosePieces` (same file, just below) gives
it lift and a tumble. The surface of a small tumbling piece moves fast, the character copies
that, upward part included, and is thrown.

Two other things may add to it (also theory):
- The step-up: `ExtendedUpdate` with `mWalkStairsStepUp` = `stepUp` (0.35 m,
  `engine/include/khy/RigidWorld.h` line 179) puts the body up the whole height in one or two
  steps. That is the small hop of walk 1.
- Some 10-25 cm pops happen in a single frame. That could be Jolt pushing the capsule out of
  a piece it overlaps (penetration recovery), not the ground velocity.

Related engine settings: rubble turns solid to people after it lies still
(`RigidBreakables::Options` `solidAfter` 0.4 s, `solidMinSize` 6 cm); light pieces are kicked
up to `CharacterDesc::kickMass` (25 kg); the push strength is `mMaxStrength = d.pushStrength`.

## Proposed fix

1. **Don't take ground velocity from loose rubble.** When `ch.GetGroundBodyID()` is a loose
   breakable piece (or any light dynamic body), skip `GetGroundVelocity()`, or at least drop
   its upward part (`max(0, ...)` on Y removed). Moving platforms keep working.
2. **Check the single-frame pops.** Log the character's position before and after
   `ExtendedUpdate` on the rubble; if the capsule is pushed out of overlapping pieces, limit
   how fast it may be pushed up, or leave pieces under `solidMinSize`-ish sizes walk-through
   for characters.
3. **Optional: ease the step-up** over a few frames instead of one or two (the same idea as
   the feet's `stepUpAtOnce` / `swingRiseAccel` in `FootPlacer`).

This is shared engine code: every game with a character uses it. A unit test next to
`RigidWorld.CharacterKicksALightStoneAndStepsOnAHeavyOne` would be the place to prove it:
walk a character over a few small loose boxes and assert the feet never rise more than
`stepUp`, and never faster than walking up a step.

## How to check it in the game (acceptance test)

1. Open this project in the editor, press Play, break a hole in a wall (hammer or C4) so
   pieces lie on the ground.
2. Turn off the stop-gap first (see below), so you test the engine alone.
3. Paste this in the live Lua console. It finds nothing by itself: give it a start point a
   few metres before the pile and the direction into it.

```lua
_G.dbgWalk = function(start, dir, secs)
  _G.dbgResult = nil
  player.teleport(start, dir)
  local t0, lastY, lastT, peakY, peakV = khy.time(), nil, nil, -1, 0
  hook.Add("Tick", "dbg.rubble.walk", function()
    local now = khy.time(); local t = now - t0
    local p = player.position()
    if t > 0.6 and t < 0.6 + secs then player.steer(dir) elseif t >= 0.6 + secs then player.steer(nil) end
    local vy = (lastY and now > lastT) and (p.y - lastY) / (now - lastT) or 0
    if t > 0.6 then peakY = math.max(peakY, p.y); peakV = math.max(peakV, vy) end
    lastY, lastT = p.y, now
    if t > 1.2 + secs then
      hook.Remove("Tick", "dbg.rubble.walk"); player.steer(nil)
      _G.dbgResult = string.format("peak %.2f m, fastest rise %.2f m/s", peakY, peakV)
    end
  end)
end
dbgWalk(Vec(-27, 0, 2.6), Vec(1, 0, 0), 2.2) -- then, after 4 s: print(dbgResult)
```

To find where the pieces lie: cast rays down (`physics.raycast(Vec(x, 3, z), Vec(0, -1, 0), 4)`)
over a grid and keep hits between 0.03 and 0.5 m above the ground.

**Pass:** over a pile of small pieces the peak stays under about 0.35 m above the pile and the
fastest rise stays under about 2-3 m/s; the player never ends up on top of the wire cage.
Also check by eye: the character steps onto, over, or kicks the pieces, with no hop.

## The stop-gap in this project: `scripts/rubble_guard.lua`

Until the engine is fixed, this script catches the throws from Lua: when the feet go up with
nothing under them and the player did not jump, it takes the upward speed away
(`player.teleport` to the same place) and the player drops back.

- Measured with it: the same walk peaked at 0.25 m instead of 1.2 m; it stopped 4 throws.
- What it can't do: the 10-25 cm single-frame pops still happen (it snaps them back down),
  and the teleport restarts the body's pose, which may show as a small twitch.
- Left alone: jumps (jump button held, or `shared.cb.rubbleGuard.jumped()` before a scripted
  `player.jump()`), climbing and hanging (`player.grip`), knocked out (`player.down`), and
  script teleports. A real jump-key press near rubble was not tested yet.
- `shared.cb.rubbleGuard.held` counts the throws it stopped (handy while testing).

**To test the engine fix, and once it works: delete `scripts/rubble_guard.lua`.**
