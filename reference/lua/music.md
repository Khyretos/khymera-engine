# music

Music that follows the game - segments, layers by intensity, beat-timed changes, stingers.

The music director (khy/MusicDirector.h, docs/AUDIO.md "Music that follows the game"). A
score is segments (explore, combat...) made of layers (stems) that play in sync; each layer
fades in or out as a parameter (intensity by default) moves. Changes between segments land on
the next beat, bar or the segment's end, as the transition rules say. Stingers are one-shots
on a beat. The hooks MusicBeat, MusicBar, MusicSegment, MusicEnded and MusicStinger follow it.
For one plain music track, audio.music is enough.


## music.bar() -> bar

How many bars since the segment started.

0 in the first bar.
- returns `bar` (integer): Bars

## music.beat() -> beat

Where in the bar it is, in beats (1.5 is halfway through the second beat).

0-based and fractional.
- returns `beat` (number): Beats into the bar

## music.current() -> segment

The segment playing now ("" when none).

The one heard, not the one it is going to (music.pending).
- returns `segment` (string): A segment's name

## music.define(score) -> ok, reason

Gives the director the score (segments, transitions, stingers); true, or false and why.

More calls add to it. See docs/AUDIO.md for every field of a segment, layer and transition.
- `score` (table): {segments, transitions, stingers}
- returns `ok` (boolean): It was taken
- returns `reason` (string|nil): Where it is wrong

## music.intensity(v?) -> v

Reads or sets the intensity the layers follow, 0 calm to 1 full.

The same as music.param("intensity", v). Set it as the game's tension changes.
- `v` (number, optional): 0..1; omit to read
- returns `v` (number): Only when reading

```lua
music.intensity(math.min(1, enemiesNear / 5))
```

## music.load(file) -> ok, reason

Loads the score from a JSON file in the game's folder; true, or false and why.

The same as music.define with the file's contents.
- `file` (string): "music/score.json"
- returns `ok` (boolean): It was loaded
- returns `reason` (string|nil): Can't open it, not JSON, or where it is wrong

## music.param(name, v?) -> v

Reads or sets a named parameter that layers can follow ("danger").

A layer follows the parameter its `parameter` field names.
- `name` (string): The parameter
- `v` (number, optional): Omit to read
- returns `v` (number): Only when reading

## music.pending() -> segment

The segment the music is going to next ("" when none is waiting).

Set by music.play until its beat or bar comes.
- returns `segment` (string): A segment's name

## music.play(segment) -> ok, reason

Goes to a segment by the transition rules (on the next beat, bar...).

Returns false and why for a segment the score doesn't have.
- `segment` (string): A segment's name
- returns `ok` (boolean): It is on its way
- returns `reason` (string|nil): Why not

```lua
music.play("combat")
```

## music.playFrom(segment, seconds, fadeIn?) -> ok, reason

Cuts to a segment at once, part way in (seconds from its start), with an optional fade in.

Every layer starts at the same point; a looping segment wraps a time past its end. For a saved game or a boss that returns.
- `segment` (string): A segment's name
- `seconds` (number): Where in the segment to start
- `fadeIn` (number, optional): Seconds (default 0)
- returns `ok` (boolean): It started
- returns `reason` (string|nil): Why not

```lua
music.playFrom("combat", 12.5, 0.5)
```

## music.playFromBar(segment, bar, fadeIn?) -> ok, reason

Cuts to a segment at once, at the start of a bar (0 is the first), with a fade in.

The bar is read from the segment's tempo map, so a change of tempo or metre inside it is counted right.
- `segment` (string): A segment's name
- `bar` (integer): The bar to start at (0 is the first)
- `fadeIn` (number, optional): Seconds (default 0)
- returns `ok` (boolean): It started
- returns `reason` (string|nil): Why not

```lua
music.playFromBar("combat", 8)
```

## music.playNow(segment, fadeIn?) -> ok, reason

Cuts to a segment at once, with an optional fade in.

Ignores the transition rules (a cut scene, a game over).
- `segment` (string): A segment's name
- `fadeIn` (number, optional): Seconds (default 0)
- returns `ok` (boolean): It started
- returns `reason` (string|nil): Why not

## music.playing() -> playing

True while music plays.

False after music.stop or a segment that ends with nothing next.
- returns `playing` (boolean): It plays

## music.position() -> seconds

Seconds into the current segment's loop.

For syncing visuals to the music.
- returns `seconds` (number): Seconds

## music.stinger(name) -> ok, reason

Plays a stinger (a short hit) on its beat or bar; true, or false and why.

The MusicStinger hook runs as it plays.
- `name` (string): A stinger's name
- returns `ok` (boolean): It is queued
- returns `reason` (string|nil): No such stinger

## music.stop(fade?)

Fades the music out (1 second by default).

music.play starts it again.
- `fade` (number, optional): Seconds (default 1)

## music.tempo() -> bpm, beatsPerBar

The tempo and beats per bar now (0, 0 with no music).

They change inside a segment that has a tempo map.
- returns `bpm` (number): Beats a minute
- returns `beatsPerBar` (integer): 4 in 4/4
