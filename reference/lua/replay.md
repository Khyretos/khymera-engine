# replay

Record, save and check replays of a run; claim a result to verify (ENG-F54).

Replays (docs/DETERMINISM.md): the engine records every input of a session; played back they
give the same run tick for tick. A claim stores the run's result in the replay, so a verifier can
check the replay really reaches it.


## replay.claim(key, value) -> ok, reason

Records the run's result (key, value) into the replay; true, or false and why.

Stores a claim ("score", 1234) in the replay. Verifying the replay accepts it only when the game claims the same again. Numbers are written as Lua prints them.
- `key` (string): 1-32 of a-z 0-9 _ - .
- `value` (number|string|boolean): One line, at most 200 bytes
- returns `ok` (boolean): True when recorded
- returns `reason` (string|nil): Why not (bad key or value, or 256 claims already)

```lua
replay.claim("time", string.format("%.3f", lap))
```

## replay.diverged() -> where

nil while a replay matches its recording, else {tick, module} where it first differed.

During playback, where the run first came out different from the recording.
- returns `where` (table|nil): {tick = integer, module = "RigidBodies"}, or nil

## replay.frame() -> frame

The frame number of the replay being played.

The replay frame being played now.
- returns `frame` (integer): Frame

## replay.playing() -> playing

True while a replay is being played.

Whether the game is playing a replay back (inputs come from it, not the player).
- returns `playing` (boolean): Playing back

## replay.record(on)

Turns recording on or off.

Starts or stops recording this session.
- `on` (boolean): Record

## replay.save(name) -> path, reason

Saves this session so far as replays/<name>.khyreplay; returns the path, or nil and why.

Writes the session recorded so far, to watch again.
- `name` (string): A plain name (letters, digits, - and _)
- returns `path` (string|nil): Where it was written
- returns `reason` (string|nil): When it can't be written
