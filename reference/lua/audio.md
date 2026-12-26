# audio

Sounds - play files in 3D or flat, music, mixing buses, ducking and reverb.

Sound (khy/AudioModule.h). Sound files (WAV, FLAC, MP3) live in the game's folder; play them by
path or by the id audio.sound gives. A sound with a `pos` is heard from there, fading with
distance; without one it plays flat (UI, voice-over). Each sound has a category (effects,
footsteps, voice, ambience, ui, music, alerts) that the player's volume settings and the game's
own buses scale. The mixer plays 32 voices at once; the quietest give way. Each script can play
64 sounds at a time (ScriptModule::maxSoundsPerScript).


## audio.beep(hz, seconds) -> sound

A short made-up electronic beep (a timer, a detonator); returns a sound id for audio.play.

Made once for each pitch and length (khy/WeaponSounds.h synthBeep, the destruction demo's C4 beeps); the same pitch and length give the same id.
- `hz` (number): Its pitch, 20 to 20000
- `seconds` (number): How long, above 0 and at most 5
- returns `sound` (integer): For play

```lua
audio.play(audio.beep(2600, 0.05), {pos = c4, volume = 0.5, range = 25})
```

## audio.bus(category, volume?, seconds?) -> volume

Sets a sound category's game volume (over the player's settings); returns it.

The game's own volume for a category (effects, footsteps, voice, ambience, ui, music,
alerts), on top of the player's volume settings, gliding over `seconds`. Without a volume it
only reads.

- `category` (string): A category name
- `volume` (number, optional): 0 silent, 1 normal; omit to read
- `seconds` (number, optional): Glide time (default 0)
- returns `volume` (number): Where it is going

## audio.clearDucks()

Removes every ducking rule.

Every category plays at its own volume again.

## audio.clicks(times) -> sound

Short made-up mechanical clicks at the given times; returns a sound id for audio.play.

Made once for each list of times (khy/WeaponSounds.h synthClicks, the destruction demo's C4 pressed onto a wall).
- `times` (number[]): 1 to 4 times in seconds, 0 to 5, when each click falls
- returns `sound` (integer): For play

```lua
audio.play(audio.clicks({0, 0.07}), {pos = c4, volume = 0.6, range = 15})
```

## audio.duck(by, target, opts?)

Lowers one category while another plays (music under dialogue).

While `by` is playing, `target` drops to `volume`. Setting a pair again changes it. 32 rules at most.
- `by` (string): The category that ducks: "voice"
- `target` (string): The category that drops: "music"
- `opts` (table, optional): How

```lua
audio.duck("voice", "music", {volume = 0.3})
```

## audio.event(name, opts?) -> voice, reason

Plays a recording of a sound-library event; returns the voice, or nil and why.

A sound event of the game's sound library (khy::SoundLibrary, docs/AUDIO.md "The sound
library"): "footstep.stone", "ambience.cave_drips", "fire.torch". One of the event's recordings
is picked each time (the heavy ones from `intensity` up) and played the way audio.play plays a
file, so it can loop, follow something (audio.move) and fade (audio.volume, audio.stop). Nil and
why when the library has no recording for it (then it is silent; never a generated sound).

- `name` (string): The event's name, as in assets/sounds/sound_events.yaml
- `opts` (table, optional): How it plays: audio.play's fields and intensity
- returns `voice` (Handle|nil): For stop, move, volume, playing
- returns `reason` (string|nil): Why it wasn't played

## audio.impact(pos, material?, intensity?)

Plays a made-up hit sound for a material at a place (no file needed).

The engine's own impact synth (khy/ImpactSynth.h), the sound of that material being hit this hard.
- `pos` (Vec): Where
- `material` (integer|string, optional): An id or name from audio.materials()
- `intensity` (number, optional): 0..1 (default 0.7)

```lua
audio.impact(hit.pos, "Wood", 0.9)
```

## audio.impacts(settings) -> values

Sets or reads how physics contacts sound; returns the values now.

Contact sounds by the energy of the blow: byEnergy, quietJoules, fullJoules, pitchMass, pitchLow, pitchHigh,
perMaterial, bodyCooldown, threshold, maxPerFrame, pairCooldown. Breakables coming apart: breakSounds (on/off),
maxBreaks (a frame). The volume of each kind of destruction sound, 0 (off) to 2, 1 = as recorded: impactVolume,
crumbleVolume, glassVolume, gunfireVolume, explosionVolume. Fields left out keep their value.

- `settings` (table): the values to change; omit to read
- returns `values` (table): the settings now

## audio.materials() -> materials

The sound materials by name, with their ids ({Stone = 1, Wood = 2...}).

Every material the impact sounds know; physics bodies take the id as `material`.
- returns `materials` (table): {name = id}

## audio.move(voice, pos)

Moves one of this script's 3D sounds (a sound that follows something).

Sets where the voice is heard from.
- `voice` (Handle): From audio.play
- `pos` (Vec): World position

## audio.music(sound, opts?) -> ok, reason

Plays one looping music track (crossfades from the last); nil fades out.

The game's one music track. A new one crossfades over `fade` seconds; nil fades it out. For
music in layers that follows the game, see music.* (khy/MusicDirector.h).

- `sound` (integer|string|nil): An id from audio.sound, a file path, or nil to stop
- `opts` (table, optional): How
- returns `ok` (boolean|nil): true when it started (nothing when stopping)
- returns `reason` (string|nil): Why it couldn't play

```lua
audio.music("music/theme.ogg", {fade = 3})
```

## audio.play(sound, opts?) -> voice, reason

Plays a sound, in 3D at a place or flat; returns the voice, or nil and why.

Plays a sound once (or looping). With `pos` it is heard from there and fades with distance
between `near` and `range`; it gets the "effects" category unless told otherwise. Without
`pos` it plays flat as "ui". Returns nil and why when it isn't played (too quiet or far, or
quieter than the 32 playing).

- `sound` (integer|string): An id from audio.sound, or a file path
- `opts` (table, optional): How it plays
- returns `voice` (Handle|nil): For stop, move, volume, playing
- returns `reason` (string|nil): Why it wasn't played

```lua
audio.play(bonk, {pos = Vec(0, 1, 0), volume = 0.8, pitch = 0.9 + math.random() * 0.2})
```

## audio.playing(voice) -> playing

Whether one of this script's sounds is still playing.

False once the sound ended or was stopped (or dropped for louder ones).
- `voice` (Handle): From audio.play
- returns `playing` (boolean): Still playing

## audio.preload(file) -> started, reason

Starts decoding a sound file in the background; audio.sound of it later finds it ready.

Starts decoding the file on the audio worker, so a later audio.sound or audio.music of it finds it ready and the frame
that asks doesn't wait (G376: Chaos Buddies names its music at the start and the start no longer decodes it). Without
the worker (a capture run, no audio device) it returns false and audio.sound decodes it when first used, as before.

- `file` (string): Path inside the game's folder, or "event:<library event>" (as audio.sound)
- returns `started` (boolean): True: decoding, or decoded already
- returns `reason` (string|nil): Not found, or no worker now

```lua
audio.preload("event:music.cb_tense")
```

## audio.removeReverbZone(zone)

Removes a reverb zone this script made.

The place sounds as the probed room alone again.
- `zone` (Handle): From audio.reverbZone

## audio.reverb() -> rt60, wet, zone

The reverb the listener hears now (rt60, wet, zone).

What the listener hears now, from the zones and the probed room.
- returns `rt60` (number): Seconds
- returns `wet` (number): 0..1
- returns `zone` (integer): The zone heard, 0 = the probed room alone

## audio.reverbZone(opts) -> zone

Makes a place echo like a room, hall or cave; returns its id.

A box (`size`) or sphere (`radius`) where sounds get this reverb, fading in over `fade` metres
at its edge. Presets: outdoors, room, bathroom, hall, cathedral, cave, sewer, arena, forest,
underwater; rt60, wet, damping and preDelay change the preset's. Where zones overlap, the
higher priority wins.

- `opts` (table): The zone
- returns `zone` (Handle): For removeReverbZone

```lua
audio.reverbZone{pos = Vec(0, 2, -20), size = Vec(30, 10, 40), preset = "hall"}
```

## audio.snapshot(volumes, seconds?)

Sets several categories' volumes at once (a pause menu, underwater).

Every category not named goes back to 1. "effects" sets footsteps, ambience and alerts too,
unless they are named as well.

- `volumes` (table): {music = 0.4, effects = 0, ...}
- `seconds` (number, optional): Glide time (default 0.5)

```lua
audio.snapshot({music = 0.3, effects = 0.2}, 1)
```

## audio.sound(file) -> sound, reason

Loads a sound file once; returns its id, or nil and why.

The same file always gives the same id. Up to 1024 different sounds. "event:<name>" is the first recording of that
sound-library event (assets/sounds/sound_events.yaml): the way to use a library recording, since the library is the
PC's assets/sounds while developing and the cooked copy in an exported or installed game (it cooks the events the
game's sources name). A path into assets/sounds only works on the machine that has the packs.

- `file` (string): Path inside the game's folder ("sounds/bonk.wav"), or "event:<library event>"
- returns `sound` (integer|nil): For play and music
- returns `reason` (string|nil): Not found, or not a file this engine reads

```lua
local bonk = audio.sound("sounds/bonk.wav")
local thump = audio.sound("event:cb.punch.heavy")
```

## audio.stop(voice, fade?)

Stops one of this script's sounds, at once or with a fade.

Stops the voice. A sound that already ended is fine.
- `voice` (Handle): From audio.play
- `fade` (number, optional): Seconds to fade out (default 0: at once)

## audio.volume(voice, volume, seconds?)

Glides one of this script's sounds to a volume.

Changes the voice's volume, 0..4, over `seconds` (0 is at once).
- `voice` (Handle): From audio.play
- `volume` (number): 0..4
- `seconds` (number, optional): Default 0
