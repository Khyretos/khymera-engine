# Time steps: how real time becomes simulation ticks

The engine draws as fast as it can (or at the frame cap, `graphics.frameRateLimit`) and runs the simulation
(`fixedUpdate`: physics, scripts' fixed hooks, vehicles) in **ticks**. Code: `khy/StepPlan.h` (`planSteps`), used by
`Application::run`. G694 (Kees 13 Dec 2026).

## Fixed ticks (the default)

Every tick is exactly 1/60 s. A frame's time goes into an accumulator and the loop runs as many whole ticks as fit; the
rest waits for the next frame (drawing blends between the last two ticks, `UpdateContext::alpha`).

A slow frame may run at most **catch-up** ticks. Time beyond that is dropped, so the game runs in slow motion instead of
spiralling (each extra tick makes the next frame slower still). Real speed holds down to `1 / (catchUp x 1/60)` fps:

| catch-up | real speed down to | at 15 fps | at 10 fps |
|---|---|---|---|
| 2 (the old default, until G694) | 30 fps | 0.5x (half speed) | 0.33x |
| **4 (the default)** | **15 fps** | **1.0x** | 0.67x |
| 8 (the most) | 7.5 fps | 1.0x | 1.0x |

What it costs: on a slow frame up to catch-up ticks of CPU. A tick that takes longer than the 1/60 s it simulates always
ends the frame's catch-up (a second one would only double the stall), whatever the cap says, so a machine that can't run
the simulation in real time at all still gets slow motion, not a freeze (BUG-030).

What it keeps: the same inputs give the same result, tick for tick. Replays, lockstep online play, scripted tests and
proof films depend on that.

## Variable ticks

`"stepMode": "variable"`: each frame runs its own time, in up to catch-up equal ticks of at most `maxStep` s (1/30 s by
default). Real speed holds down to `1 / (catchUp x maxStep)` fps (4 x 1/30 s: 7.5 fps).

What it costs: physics is not repeatable (tick lengths follow the frame rate), so replays and tests drift; long ticks are
less stable (tall stacks wobble, fast thin things pass through thin walls more often, joints stretch). Drawing does not
blend (each frame ends on its last tick). For tools, editors and games that care more about wall time than the same
result twice.

## Setting it

- **Per game:** `game.json` `"physics": {"catchUpSteps": 4, "stepMode": "fixed", "maxStep": 0.033}`. In the editor: Game
  settings > Physics > Catch-up ticks, Variable ticks (saved in game.json at once). Left out: the engine's own (4, fixed,
  1/30 s).
- **Per player:** `settings.json` `"gameplay": {"catchUpSteps": 6}` (1 to 8; 0 = the game's own) wins over the game's
  cap. The old key `maxPhysicsStepsPerFrame` was saved as 2 by every engine before G694, so a 2 there is read as "not
  chosen".
- **In C++:** `Application::setMaxFixedStepsPerFrame(n)`, `Application::setStepMode(StepMode::Variable, maxStep)`.

## Seeing it

`KHY_TIME_REPORT=1` (on in proof runs, `dev::proofRun()`) logs every 5 s of wall time:

    time: game 5.00 s in 5.01 s wall = 1.00x at 15.0 fps; fixed mode, catch-up 4 (4.00 ticks a frame, 0 frames short); ticks 3.10 ms a frame

`game / wall` below 1 is slow motion; "frames short" counts frames that dropped time. The benchmark (`KHY_BENCHMARK`)
counts the same frames as "simulation behind".
