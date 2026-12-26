---
id: testing/a-reactive-effect-needs-proof-it-was-reached
title: An effect that reacts needs proof that it was reached
area: testing
kind: method
status: merged
date: 2026-11-12
tasks: [96]
tags: [mist, lua, player position, proof]
what: "The mist's tests passed but the clip showed mist ignoring the player: Lua had no player position."
why: Tests of the effect do not prove the game drives it.
how: Log that the reaction happened in the real demo; see the body.
source: thread lesson file mist-demo/lesson.md
---

## The lesson as written by its thread

### What went wrong

The ground mist worked. Its eight tests passed. The first clip still showed mist that ignored the player.

The recipe pushed the mist "where the player is". In khy_demo there was no `player` for Lua, so the recipe fell back to the camera. A third-person camera floats behind and above the character, higher than the top of the mist. A push above the mist does nothing, by design (a bird should not stir it). Nothing failed and nothing was logged. It only looked dead.

### The rule

When something is allowed to be ignored silently, give it a counter.

`GroundMist::pushesLanded()` (Lua: `mist.info().pushes`) says how many of a frame's pushes touched mist. If you push every frame and it reads 0, the pushes are in the wrong place. The recipe now prints that number and warns after three quiet seconds. The demo's own run ends with `mist demo: done` or `mist demo: FAILED`, so a capture that shows dead mist can no longer pass.

### Three checks, each tested

1. Push at the thing, not at the camera.
   Test: `Cookbook.MistRecipePartsTheMistUnderAThirdPersonCamera` runs the real recipe with a camera 4.5 m up and 6 m behind, and no `player`. The mist must part under the character.
2. Count what was reached.
   Test: `GroundMist.CountsThePushesThatReachIt`. Three pushes: hips in the mist, a camera above it, one off the map. The counter must read 1.
3. On a hill, "inside the mist" is measured from the ground there, not from height 0.
   Test: `GroundMist.PartsOnAHillside`. A walker 3 m up a slope parts the mist once the mist is given the ground.

### Try it yourself

```lua
mood.set("misty_morning")
mist.set{coverage = 1}
hook.Add("Think", "try", function()
  mist.push(camera.position(), 0.6)          -- wrong: at the camera
  print(mist.info().pushes)                  -- 0 in a third-person game
end)
```
Change `camera.position()` to `player.position() + Vec(0, 0.9, 0)` and the number becomes 1 and the mist opens.

### Why a look-check in a real scene matters

The top-down test picture proved the fluid worked. It could not show that the game around it pushed in the wrong place. A demo with the real camera and the real character did. For anything that reacts to the player, the look-check is a walk with the player's camera, plus a number in the log that says the reaction happened.

From the thread lesson file mist-demo/lesson.md.
