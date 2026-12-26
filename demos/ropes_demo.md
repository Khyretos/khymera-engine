# Ropes and chains demo

Five short scenes of things held by links (task 153). Every link is a body and
every tie a joint (Lua `physics.joint`, docs/SCRIPTING.md "Joints"), so links
knock into each other and into the world.

Start it with `./khy demo ropes` (or `./khy game ropes_demo`).

| Key | Scene | What you see |
|---|---|---|
| 1 | Hanging chains | five steel chains under a beam; a ball on a rope swings through them |
| 2 | Wrecking ball | a steel ball on a 14-link chain (the chain of task 144d) knocks over a stack of crates |
| 3 | Rope bridge | planks tied end to end between two posts; three crates fall on it and it sags |
| 4 | Swing | a seat on two chains, pushed every three seconds |
| 5 | Tied crates | a crate on a slack rope from a beam; two crates tied together are thrown and tug each other |

`Tab` and `Page Up` change scene, `R` plays the scene again, `T` toggles slow
motion, `F4` flies a drone camera. The game settings (the editor's game
settings too) change the link length and density, the wrecking ball's density
and start angle, the bridge's planks and slack, and the swing's push.

The links are capsules held end to end by ball joints, the usual game chain.
A ring through a ring would need a hollow collision shape, which a convex hull
can't be.

## Checks from the command line

`KHY_OPTION_RO_SCENE=n` starts in scene n. `KHY_OPTION_RO_CHECK=1` plays every
scene for 8 s and prints `[ro-check]` lines (bodies, joints, frame time), then quits.
