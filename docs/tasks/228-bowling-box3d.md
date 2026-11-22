# Task 228: a Box3D physics backend and a bowling demo

You are a small local model. The guide above is your whole manual. Do this and nothing else.

## The job

1. Add a **Box3D physics backend** beside Jolt, following the guide's section 6 ladder, rungs A to C (skeleton, falling box, more
   shapes and bulk). Box3D is already fetched by the build option `KKE_ENABLE_BOX3D`; write the backend only in
   `engine/src/backends/box3d/`. Rungs D to G are optional and come after the demo works.
2. Build a **bowling demo** in `games/bowling/` using only the engine's API (`kke/...`, `RigidWorld`), in the project layout of
   `games/template/` (`game.json`, `scripts/`, `assets/`, `README.md`). Copy the closest existing demo's controls and camera.
3. Prove both, as the guide's final checklist says.

## The bowling demo, as the acceptance test

Each line is a check. All must be true. Do not change a line to make it pass.

- **Lane**: a static box lane about 1 m wide and 18 m long, with a gutter on each side (static boxes), and a back wall.
- **Pins**: ten pins in the usual triangle (4 rows) at the far end. A pin is a Dynamic Capsule or Box, about 0.38 m tall, mass about 1.5 kg.
- **Ball**: a Dynamic Sphere, radius about 0.11 m, mass about 6 kg, resting at the near end.
- **Throw**: a key (Space) or the pad button A throws the ball down the lane with `addVelocity` (about 8 m/s); left/right before the throw moves
  the ball sideways, within the lane; R resets the lane.
- **Rules**: after the ball stops or 8 seconds pass, count the pins that fell (tilted more than 45 degrees or moved more than 0.2 m,
  read with `position`/`rotation`/`isActive`). Show the count on screen. Two throws per frame, ten frames is NOT needed: one
  throw per reset is enough.
- **Backend**: it runs with `KKE_PHYSICS=box3d ./kke demo bowling`, and the log line at start says the backend name is `box3d`. With the
  default it runs on Jolt with the same rules.
- **Looks**: Synty props where the project has them (pins and ball may be simple shapes), real sounds from the sound library for roll
  and hit (play on contact from `takeContacts`; if rung D is not done, play on the throw only and say so).
- **No library headers** in `games/bowling/`: `python3 tools/ci/check_layer.py` prints OK.
- **A test** `tests/test_bowling.cpp` or a script check that throws a ball straight and asserts at least 5 pins fall on Box3D,
  and that a ball thrown into the gutter knocks fewer than 3 pins.
- **Nothing else broke**: the default build passes all tests; the new backend passes the rung tests with `KKE_PHYSICS=box3d`.

## Proof to hand in

`TEST-228.md` with Where / How to run / What to look for, the commands that were run and their output tail, two screenshots
(`./kke shot bowling`: ball at the start, pins after the throw) and a short video of one throw on each backend.
Write the report with the guide's final checklist, ticked honestly. Say where the guide was unclear.
