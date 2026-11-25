# Ragdoll demo

Seven short scenes where a person is a powered ragdoll: muscles hold the
pose while the body is animated, and the physics takes over when something
hits it. No clip plays any of the falls, the knocks or the get-ups.

Start it with `./kke demo ragdoll` (or `./kke game ragdoll_demo`).

| Key | Scene | What you see |
|---|---|---|
| 1 | Stairs | a person tumbles down stone steps, then gets up |
| 2 | Blast | an explosion throws a person into a wall |
| 3 | Wall | a person runs into a wall and is thrown at it |
| 4 | Hits | a light hit (a stagger), a heavy hit (a stumble), a knockdown |
| 5 | Slope and ledge | a fall down a 25 degree ramp and off a ledge |
| 6 | Eight bodies | eight people at once (the cost is about 2 ms on one core) |
| 7 | Getting up | one person on the back, one on the belly, each getting up their own way |

`Tab` and `Page Up` change scene, `R` plays the scene again, `T` toggles
slow motion (also the button at the top), `F4` flies a drone camera.
The sliders in the game settings change the blast push and radius, the wall
bounce, the run speed, the muscle tone and the hit strengths.

## Getting up (scene 7)

From the back the body sits up on its hands, pulls the feet in, bridges the
hips up, leans forward over the feet into a squat and stands. From the belly
it pushes up onto hands and knees, plants one foot, then the other, lunges
forward and stands. The settings are in `assets/ragdoll/humanoid.ragdoll.json`
(`riseSeconds`, `pushOffGetUp`, `getUpLean`, `getUpStagger`).

## Checks from the command line

`KKE_OPTION_RD_SCENE=n` starts in scene n. `KKE_OPTION_RD_CHECK=1` plays every
scene headless and prints `[rd-check]` lines (wall and floor penetration,
hand and foot acceleration in the air, the busiest modules), then quits.
`KKE_OPTION_RD_TRACE=1` prints the ragdoll state changes.
