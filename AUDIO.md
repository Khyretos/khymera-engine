# AUDIO.md — the audio engine

docs/ACTION_PLAN.md 2.2. What exists, how it works, why it's built this way,
and what's next. Code: `khy/AudioMixer.h`, `khy/ImpactSynth.h`,
`khy/Footsteps.h`, `khy/RoomAcoustics.h`, `khy/modules/AudioModule.h`,
`khy/modules/SoundVisualizerModule.h`, `khy/WavFile.h`; tests:
`tests/test_audio.cpp`, `tests/test_footsteps.cpp`,
`tests/test_room_acoustics.cpp`, `tests/test_wav_file.cpp`; listen:
`khy_audio_preview` and the audio demo (`demos/audio_demo`).

## What you get today

- **Physics makes sound.** Jolt contacts (crates, props, anything with a
  `BodyDesc::material`), FEMFX objects hitting each other or the floor
  (`PhysicsModule::frameImpacts`) and FEMFX breaks
  (`PhysicsModule::frameBreaks`) play impacts of the materials involved: a wood crate on stone is a
  knock *and* a thud; glass breaking is a hard glass hit plus a few
  smaller ones for the pieces.
- **Recorded sounds from your own sound library.** Every impact, step,
  break, menu sound, shot, explosion and ambience is an *event*
  (`impact.metal`, `footstep.dirt`, `ui.focus`, `gun.rifle`) that plays
  one of a few recordings from the sound packs on your machine, never the
  same one twice running ("Sound library" below). An event with no file
  is logged once (`No sound for 'ui.activate' (no sound library): ...`),
  ending in what plays instead: `silent`, or `the generated one plays`.
  The old synthesized sounds (modal synthesis, below) are still there for
  a machine with no library: `KHY_GENERATED_SOUNDS=1` or the Audio panel's
  checkbox. They stand in for impacts, steps and menu sounds only; a sound
  the person asked for (the editor's Assistant ping) always gets its
  generated chime.
- **3D.** Constant-power stereo pan, inverse-distance fall-off, a fade
  near the maximum distance, and a gentle high cut for sounds behind you
  (the cheapest front/back cue there is).
- **Engines and tyres.** Cars sound like their engines without any
  recordings (`khy::EngineSound`, below): a V8's burble, a buzzy four, a
  screaming V10, rising through the revs, popping off the throttle, and
  the tyres squeal when they slide.
- **Footsteps.** The showcase character's feet make steps on whatever
  they land on (a ray under each foot finds the ground's material): soft
  when walking, harder when sprinting, one loud step per foot on landing.
- **Rooms sound like rooms.** A few dozen rays around the listener every
  0.25 s measure the space: a stone hall rings for seconds, a padded room
  is dry (soft walls send little back), a field has no reverb at all.
  Every spatial sound goes through that room's reverb.
- **Echoes.** The walls around you each send back a delayed copy from
  their side: a slap off a hall's far wall 80 ms later, the ceiling above,
  nothing outdoors.
- **Sound comes through doors.** A sound behind a wall that has a way
  round (a door or window the room rays found, to the outside or into the
  next room) is heard from the opening, as far away as the path through
  it, duller the sharper it had to bend, instead of straight through the
  wall.
- **Headphones mode.** Audio panel > Spatial > Binaural (or
  `KHY_AUDIO_BINAURAL=1`): each ear hears a sound slightly later and darker
  when it faces away, which gives real left/right and helps front/back.
  Built with Steam Audio (`-DKHY_ENABLE_STEAM_AUDIO=ON`), **HRTF** uses
  measured ears instead: sounds above and below you, too.
- **Walls muffle.** Every wall between you and a sound counts, by its
  material and its thickness: a thin wood partition lets more through
  than a thick one, two walls less than one. Worked out when the sound
  starts (not even its first milliseconds come through the wall) and
  again every 0.1 s. Walls eat the highs first.
- **Air.** Far sounds lose their highs (~22 kHz up close, ~5 kHz at 50 m).
- **Sound you can see** (`SoundVisualizerModule`): every sound is a mark
  on a ring around the screen centre in the direction it comes from (top
  = ahead), sized by loudness, coloured by category, thinner and labelled
  "(muffled)" through a wall, with captions like "Metal Impact". Sounds
  with no place (UI, music) are captioned at the bottom; the mood's own
  ambience loop is not, since it never stops. Marks
  linger (0.8 s default) so short impacts can be seen. Everything is
  adjustable and saved to `accessibility.json`: on/off, ring and mark
  size, opacity, quietest sound shown, how long marks stay, per-category
  visibility and colour, captions. On by default in khy_demo and audio_demo;
  the sandbox has it in its panels, off until switched on.
- **Works with no sound card.** miniaudio falls back to its null device;
  failing that the module mixes "silently" on the game thread, so the
  visualizer, logs and tests behave the same in CI and on servers.
  A sound device that does not answer in 4 s (a stuck sound server) is
  given up on the same way (`startAudioOutput`, "No audio output: the
  sound device did not answer in 4 s" in the log): the game starts silent
  and quits normally, instead of hanging at start.
- **Budgets** (OPTIMIZATION.md rule 5): 32 voices; a new sound steals the
  quietest voice or is dropped if it would be the quietest; at most 8
  impacts per frame (strongest first) and 80 ms between two sounds from
  the same pair of bodies, so a collapsing pile doesn't machine-gun. At
  most `maxRaysPerFrame` (160) occlusion rays per frame for rechecks: with
  many sounds playing, the most overdue are rechecked first and the rest
  keep their last value a frame longer. The cost stays flat.
- **Menus and pings, by ear.** Moving focus, pressing buttons, toggling
  checkboxes and dragging sliders in any RmlUi menu play short earcons.
  **Q** (d-pad down on a controller, rebindable) pings your surroundings:
  one ping per direction, clockwise from straight ahead, higher the closer
  the wall, an airy "open" sound where there's nothing in range.
- **Try it:** `KHY_AUDIO_TOUR=1 ./games/khy_demo` plays every material in turn,
  walking around you (front, right, back, left). The Audio panel (F1) has
  volumes per category, "hear each material" buttons, and the visualizer
  settings. `KHY_AUDIO=off` disables the output device. A run with a fixed
  frame time (`KHY_FIXED_DT`) is silent too, so sound follows the game's
  clock; `KHY_AUDIO=on` opens the device anyway.
- **The audio demo** (`./demos/audio_demo`): ten stations side by side, one
  per case: open field, small stone room, great hall, padded room, the
  same knock behind wood, glass and stone, a sound round through a door,
  falling crates of six materials, footsteps on six grounds, a tick
  circling your head (binaural) and pings. Turning the camera turns your
  ears; the panel says what to listen for and shows what the engine
  measured, with switches for reverb, muffling, openings and binaural.
  `KHY_AUDIO_DEMO_TOUR=1` visits every station and logs the numbers,
  `KHY_AUDIO_DEMO_EXIT=1` closes it after the tour.
- **Record what played:** `KHY_AUDIO_RECORD=out.wav` (any game) saves the
  whole mix as a WAV when the game closes, with or without a sound card;
  `AudioModule::startRecording/stopRecording` from code.
- **Listen without the engine:** `./tools/khy_audio_preview [dir]` writes a WAV
  per material (soft, medium, hard) and two stereo files: a knock walking
  around the listener, and the same behind a wood wall.

## Sounds and music from scripts

A game's own sound files (WAV, FLAC, MP3, Ogg Vorbis or Opus (.opus), in the game's folder) play
from Lua (`audio.*`, [SCRIPTING.md](SCRIPTING.md)):

```lua
local hit = audio.sound("sounds/hit.wav")            -- loaded once; nil + reason when missing
audio.play(hit, { pos = enemy.pos, volume = 0.8, pitch = 0.9 + math.random() * 0.2 })
local hum = audio.play("sounds/engine.wav", { pos = car.pos, loop = true, category = "effects" })
audio.move(hum, car.pos)                             -- every frame, to follow it
audio.volume(hum, 0.3, 0.5)                          -- glide to 0.3 in 0.5 s
audio.stop(hum, 1.0)                                 -- fade out over 1 s

audio.music("music/town.mp3")                        -- loops; a new track crossfades (1.5 s)
audio.music("music/battle.mp3", { fade = 0.5, volume = 1.0 })
audio.music(nil)                                     -- fade out

audio.duck("voice", "music")                         -- dialogue pushes the music down to 0.35
audio.snapshot({ music = 0.4, effects = 0 }, 0.3)    -- the pause menu
audio.snapshot({})                                   -- back to normal
audio.bus("ui", 0.5)                                 -- one category's volume
```

- `audio.play(sound, {...})`: `pos` makes it 3D (heard from there, with
  occlusion and the room's reverb; without it plays centred), `volume`
  (0..4), `pitch` (0.05..16, also the speed), `loop`, `near` (full volume
  inside, 1 m) and `range` (silent beyond, 60 m), `fade` (seconds in),
  `category`. Returns the voice, or nil and why: a sound that would be the
  quietest of 32 playing is dropped.
- **Categories** are the mixer's buses: `effects`, `footsteps`, `voice`,
  `ambience`, `ui`, `music`, `alerts`. The player's volume settings set
  them (music, effects); `audio.bus` and `audio.snapshot` are the game's
  own gain on top, gliding over the seconds given. `effects` in a snapshot
  also sets footsteps, ambience and alerts unless they're named.
- **Ducking** (`audio.duck(by, target, {volume, attack, release})`): while
  `by` plays, `target` drops to `volume` (0.35) in about `attack` (0.08 s)
  and comes back in about `release` (0.6 s). It listens to what you
  actually hear, so a far, quiet voice doesn't duck anything.
- What a script plays stops when the script reloads or unloads (a 50 ms
  fade, no click), and so does music it started. A script plays at most
  `ScriptModule::maxSoundsPerScript` (64) at once.
- C++: `AudioMixer::fade`, `setBusGain`, `addDuck` (`DuckRule`),
  `VoiceDesc::pitch` and `fadeIn`; `AudioModule::cachedSound`,
  `playMusic` and `stopMusic`.

## Sound library

Task 145 (Kees, 2026-11-13: "i have thousands of sounds and effects start
using them because the generated ones are horrible"). The engine plays
recordings, chosen per event by a data file:

```yaml
# assets/sounds/sound_events.yaml; the packs' files sit next to it
version: 1
packs:
  "Shapeforms Audio Free Sound Effects":
    licence: "Shapeforms Audio License Agreement"
    ship: packed             # packed / check / no: may it go out in a release ("Licences and credits")
    credit: "..."            # when the licence asks for credit: a line of SOUND_CREDITS.txt
events:
  impact.metal:
    files: ["Shapeforms Audio Free Sound Effects/Impacts/metal_hit_01.wav", "..."]
    heavy: ["..."]           # these instead for hard hits (from heavyFrom, 0.6)
    gain: 0.8                # optional; pitchJitter: 0.04 (each play +-4%)
  ui.focus: ["lolurio Free Cozy Game UI SFX Pack/hover.flac"]
```

- **Events.** `impact.<material>`, `footstep.<material>` and
  `break.<material>` (material names in lower case: stone, wood, metal,
  glass, rubber, dirt, plastic, default, or a game's own),
  `ui.<earcon>` (focus, activate, back, error, toggle_on, toggle_off,
  tick), `ambience.<mood ambience>` (meadow_day, night_crickets, ...;
  before `assets/ambience/`), and whatever a game plays itself with
  `AudioModule::playEvent("gun.rifle", position)` (Lua: `audio.event(name,
  {pos, loop, volume, intensity, ...})`, which returns a voice to move,
  fade and stop like `audio.play`'s): the showcase uses
  `gun.rifle`, `gun.pistol`, `gun.dry_fire`, `gun.reload`, `explosion`,
  `tree.chop`, `tree.fall`, `plant.pick`; the dungeon demo `fire.torch`
  (a looping crackle), `fire.ignite` and `music.dungeon`; the destruction
  demo `gun.pistol`, `gun.rifle`, `explosion` and `tool.jackhammer` (one
  blow of the breaker; stone impacts until the library has a breaker
  recording), its generated sounds only where there is no library. A name the file doesn't have
  falls back a level: `impact.glass` -> `impact`.
- **Where.** `KHY_SOUNDS_DIR`, else the nearest `assets/sounds` up from
  the working folder or the executable, like the Synty packs
  (`KHY_SOUNDS_DIR=off`: no library, for comparing with
  `KHY_GENERATED_SOUNDS=1`). The packs
  are licensed: `assets/sounds/` is ignored by git, never goes into
  `play/`, and a release carries the files only cooked ("Licences and
  credits" below).
- **Making the mapping.** `tools/sounds/map_sounds.py --source <folder of
  pack zips> --out assets/sounds` reads the zips (no unpacking of whole
  packs), picks files for every event by the word rules in
  `tools/sounds/sound_rules.json`, unpacks only those (Ogg converted to
  FLAC: the decoder reads WAV, FLAC and MP3), copies each pack's licence
  into `assets/sounds/licences/`, and writes `sound_events.yaml` and
  `sound_mapping_report.md` (what each event got, the next best, events
  with nothing, events borrowing another's files, the music packs it
  kept out) and `SOUND_CREDITS.txt`. Edit the YAML by hand to taste.
- **How the rules match (145b).** Whole words only, with common endings:
  `step` finds "Footsteps", `drip` finds "dripping", `break` finds
  "Breaking"; `back` never finds "FEEDBACK", `ball` never "Fireball".
  Capitals split words ("GUNAuto_Assault" is gun, auto, assault). One
  sound shipped as WAV and OGG, Mono and Stereo, HD and SD counts once.
  A rule can prefer a pack or a folder in it (`"400 Sounds Pack/UI"`),
  take only those (`onlyPacks`), ask for its words in the file's own name
  (`inName`), name files by hand first (`files`, shell patterns), and
  borrow another event's files when the library has nothing for it
  (`fallback`, said so in the YAML and the report).
- **Music never stands in for a sound.** Music packs (a name that says
  music, tracks, loops, tunes... and not sfx or sounds, one carrying
  AlkaKrab's music licence, or listed in `musicPacks`) give no effect and
  no ambience: an ambience is a recording of a place. The first run had
  picked music tracks for night, wind, town and water.
- **No generated sounds.** `free-ambience-loops-audio` is excluded: its
  README says the sounds are AI-generated (ElevenLabs). Duplicate zips
  (`Interface_Bleeps_OGG (1)`, the SoupTonic ogg zip) are excluded too.
  An excluded pack's old unpacked files are removed on the next run.
- **Never.** A path through a `SILENT HILL` folder is refused when the
  mapping loads (`SoundLibrary::isForbidden`, an error in the log) and
  fails `tools/ci/check_sound_events.py`: those sounds are ripped from a
  commercial game. The check also fails when the rules stop excluding
  the AI-generated pack, or a mapping names a file from it or from a
  music pack; `tools/sounds/test_map_sounds.py` holds the first run's
  wrong picks to their fix. The same check fails on demo or game code that makes
  its own sounds, except the engine notes it lists (cars, planes: they
  follow the revs, recorded loops are task 145 round 2).
  `--list` prints every event and its file.
- **Variation.** Each play picks one of the event's files (the same seed
  the same file, for replays) and shifts the pitch a little; softer hits
  play the recording softer.

## Licences and credits

Every pack the mapping uses allows its sounds inside Kees's games, sold
ones too, and none allows handing the files out. So the sounds never go
into git or a download as loose files: a release carries them **cooked**,
like the Synty art ([COOKED_ART.md](COOKED_ART.md)). The engine reads
every sound through `khy::cooked::readAssetFile` (plain and cooked alike),
`tools/bake` (with art) runs `khy_cook --sounds assets/sounds --out
<cooked>/sounds`, and `package.sh` refuses any raw WAV, FLAC, Ogg or MP3
under `runtime/assets/sounds`. Shapeforms' licence says it in as many
words: its files must not be extractable from the game.

`ship:` per pack in the YAML (from `packLicences` in the rules):

| ship | Means | Packs |
|---|---|---|
| `packed` | the licence is on record and allows it inside a game, cooked | NOX Essentials (CC0), ObsydianX interface pack (CC0), Convenience Store (SFX CC0; its music is CC BY-NC: never in a sold game), lolurio, Helton Yan, JDSherbert, Shapeforms |
| `check` | no licence inside the zip | 400 Sounds Pack, Classic Arcade SFX, FreeSFX, Horror SFX Complete, Interface Bleeps, RPG_Essentials_Free, Free Fantasy SFX (TomMusic) |
| `no` | the licence does not allow it | (none in use) |

**Nothing is left out for its licence.** `ship:` is a note for you. A bake
or an export packs every sound the project holds, cooked, whatever its
pack's note says or when there is none: whether a pack may be handed out is
your call, so take out of the project what you don't want to ship. Without a
sound library a project from the editor's download shows a warning in
Problems ("No sound library"), which
`tools/packaging/check_kits_in_download.py` fails on; cook one with
`khy_cook --sounds assets/sounds --out <cooked>/sounds` and package it with
`package.sh --cooked <cooked>`.

**Credits.** `credit:` lines become `SOUND_CREDITS.txt`, written by
`map_sounds.py` next to the mapping and by `khy_cook --sounds` for a
release, where `package.sh` puts it beside LICENSE.txt and the README
names it. Only packs the events use are listed. Today: "UI Sound Effects
by lolurio" (CC BY 4.0, the wording its licence asks for), "Old-School
Shonen SFX by Helton Yan" (CC BY 4.0), "Ultimate UI SFX Pack by
JDSherbert", and "Convenience Store sounds by Tim Reichert" (asked, not
required). AlkaKrab's music (not used for sounds) needs his permission in
an open-source game; closed games are fine.

## Reverb zones

The ray-traced room probe gives every place its own reverb by itself. For
the places a level designer wants to sound a certain way (a cathedral, a
sewer pipe, under water), a reverb zone overrides it (ENG-F42):

```lua
audio.reverbZone{ pos = Vec(0, 4, 30), size = Vec(20, 10, 40), preset = "cathedral" }  -- a box
audio.reverbZone{ pos = Vec(-12, 0, 5), radius = 6, preset = "cave", fade = 3, priority = 1 }
audio.reverbZone{ pos = Vec(0, -2, 0), radius = 50, preset = "underwater", wet = 0.6 }  -- a preset, adjusted
local rt60, wet, zone = audio.reverb()   -- what the listener hears now
```

Presets: `outdoors`, `room`, `bathroom`, `hall`, `cathedral`, `cave`,
`sewer`, `arena`, `forest`, `underwater`; `rt60`, `wet`, `damping` and
`preDelay` change one. Inside a zone its reverb replaces the probed room's;
over its `fade` metres (2) outside it the two blend, so walking in glides.
The higher `priority` wins where zones overlap (a bathroom inside a hall).
Zones sound even with the room probe off. `audio.removeReverbZone(id)`
takes one away; they go with the script that made them. C++:
`AudioModule::reverbZones()` (khy/ReverbZones.h).

## Adaptive music

`audio.music(file)` plays one looping track and crossfades to the next. A score
that follows the game needs more: layers that come in with the tension, a
change of tune that lands on the beat, a sting over the top. `khy::MusicDirector`
(`khy/MusicDirector.h`, ENG-F39) is what Wwise's and FMOD's music systems and
Unreal's MetaSounds music do, as data, with Lua as `music.*`.

| Part | Is |
|---|---|
| **Segment** | a piece of music with a `bpm`, `beatsPerBar` and a length in `bars` (0 takes the stems' length), made of layers that play in sync and loop together. A segment with `loop = false` plays once, then goes to its `next`. Its tempo and metre may change part way: `tempo` (below) |
| **Layer** | a stem (a sound file) with a *parameter band*: it is silent below `from`, rises to full at `full` (no `full`: it switches on at `from`), and falls to silence between `fadeFrom` and `to`. `parameter` says which value drives it (default `"intensity"`); `gain` and `fade` (seconds a change takes) tune it. Every layer always plays, silent ones at gain 0, so a layer that fades in is already in time |
| **Transition** | how to get from one segment to another: `when` = `immediate`, `next_beat`, `next_bar` (the default), `grid` (every `gridBars` bars) or `end` (when the segment ends); `fadeOut` and `fadeIn`; `via` names a bridge segment played in between (explore, then a sting, then combat). Rules match `from` and `to` (`"*"` for any); the first match wins |
| **Stinger** | a one-shot on the next beat or bar (or at once), over the music |

```lua
music.define{
  segments = {
    { name = "explore", bpm = 100, bars = 8, layers = {
        { sound = "music/explore_pad.ogg" },
        { sound = "music/explore_drums.ogg", from = 0.3, full = 0.6 },          -- drums come in as tension rises
        { sound = "music/explore_lead.ogg", fadeFrom = 0.8, to = 1.0 } } },       -- and the lead gives way to combat
    { name = "combat", bpm = 140, bars = 8, layers = {
        { sound = "music/combat_bass.ogg" },
        { sound = "music/combat_lead.ogg", parameter = "danger", from = 0.5 } } },
    { name = "victory", bpm = 120, bars = 2, loop = false, next = "explore",
      layers = { { sound = "music/victory.ogg" } } },
  },
  transitions = {
    { from = "explore", to = "combat", when = "next_beat", fadeOut = 0.3 },
    { to = "victory", when = "end" },
    { when = "next_bar" },                                                       -- anything else: the next bar line
  },
  stingers = { { name = "hit", sound = "music/hit.ogg", when = "next_beat" } },
}

music.play("explore")
hook.Add("Think", "score", function() music.intensity(threat()) end)          -- 0 to 1, from the game
hook.Add("PlayerSpotted", "score", function() music.play("combat") end)        -- lands on the next beat
hook.Add("MusicBar", "score", function(e) print("bar", e.bar, e.segment) end)
```

The moment of a transition is found **inside the mixer, to the sample**
(`AudioMixer::playScheduled`): the new segment's voices wait until the playing
one has reached the boundary, then all start in the same sample, whatever the
game's frame rate does. A bridge segment starts what follows it the same way,
from its own end. A request made while one is waiting replaces it (the waiting
voices are dropped and nothing is faded); asking for the segment that is
playing cancels it.

| Function | Does |
|---|---|
| `music.define{segments, transitions, stingers}` | the score (more calls add to it); true, or false and where it is wrong |
| `music.load(file)` | the same from a JSON file inside the game's folder |
| `music.play(segment)`, `music.playNow(segment [, fadeIn])`, `music.stop([fade])` | by the transition rules / at once / fade out |
| `music.playFrom(segment, seconds [, fadeIn])`, `music.playFromBar(segment, bar [, fadeIn])` | at once, part way in (a saved game or a boss that returns); every layer starts at the same point; a loop wraps a number past its end |
| `music.stinger(name)` | a one-shot on its beat or bar |
| `music.intensity([v])`, `music.param(name [, v])` | the numbers the layers follow |
| `music.current()`, `music.pending()`, `music.playing()`, `music.beat()`, `music.bar()`, `music.position()` | where it is |
| `music.tempo()` | the tempo and beats per bar now: `bpm, beatsPerBar` (0, 0 with no music) |

### Tempo changes inside a segment

A piece that speeds up into its chorus, or drops to 3/4 for a bridge, is still
one segment: its stems were recorded that way, and `tempo` tells the director
where the beats and bars fall, so beat and bar events, transitions and
stingers stay on them.

```lua
{ name = "chase", bpm = 120, bars = 16, layers = { ... },
  tempo = {
    { bar = 4, bpm = 150, ramp = true },   -- bars 0-3 speed up evenly to 150, reached at bar 4
    { bar = 8, beatsPerBar = 3 },          -- 3/4 from bar 8, still 150
    { bar = 12, bpm = 100 } } }            -- a jump to 100 at bar 12
```

- A change is at the start of bar `bar` (1 or later, counted from 0, before
  the segment's last bar); `bpm` and `beatsPerBar` left out keep what was
  there. Bars go up.
- `ramp = true` glides the tempo from the one before, evenly per beat (an
  accelerando or ritardando), instead of jumping. Beat times on a ramp are
  worked out exactly (a logarithm), not added up frame by frame.
- `next_bar` lands on the bar lines of whatever metre is playing, `grid`
  counts bars whatever their length, and `bars` is the length in those bars.
  Hooks report the beat inside the bar it is in (0-2 in 3/4).
- Mistakes are named: `segments[0]: segment 'chase' tempo change 2: bars must
  go up (bar 4 after bar 8)`.

C++: `MusicSegmentDef::tempo` (`MusicTempoChange`), and
`MusicDirector::tempoMap(name)` gives a `MusicTempoMap` (seconds at a beat,
beat at a time, bars, the tempo at a beat). Tested in tests/test_music.cpp
(`MusicTempoMap`, `BeatsBarsTransitionsAndStingersFollowTheTempoMap`).

Hooks: `MusicBeat {segment, beat, bar}`, `MusicBar {segment, bar}`,
`MusicSegment {segment}` (one began), `MusicEnded {segment}`, `MusicStinger {name}`.
The music belongs to the script that started it: unloading it stops the music and
takes the score away. Limits: 256 segments, 16 layers each, 1,024 transitions.

From C++: `khy::MusicDirector` over a `MusicBackend` (`MixerMusicBackend` is the
mixer; the tests use one with a clock), and `AudioMixer::playScheduled(descs,
{reference, atSeconds, fadeOut, fadeOutSeconds})` and `voiceSeconds(id)` for your
own scheduling.

Not done: a transition that lands in the middle of the new segment (it always starts at its beginning), and ducking the music under a
stinger (the Music bus can be ducked by category: "Buses, ducking and snapshots").

## How it works

### Output: miniaudio, mixing: ours

miniaudio (public domain / MIT-0, one .c/.h) opens the device on every
platform (PulseAudio/PipeWire/ALSA/JACK, WASAPI, CoreAudio, AAudio/
OpenSL, Web Audio) and decodes WAV/FLAC/MP3, and Ogg Vorbis through stb_vorbis (Sean Barrett, public domain / MIT; `AudioModule::loadSound`); Ogg Opus (.opus) through opusfile and libogg (Xiph, BSD-3) over libopus, 48 kHz, mixed to one channel (`KHY_ENABLE_OPUS_FILES`, on by default).
Its engine/node-graph/resource-manager parts are compiled out.

A sound library recording that has not been decoded yet is decoded on a
worker thread (`Settings::decodeOnWorker`, on while a device plays): the
voice starts at once but silent (`VoiceDesc::loading`) and plays from the
start when the file is ready. A one-shot that would start more than
`maxLoadWait` (0.15 s) late ends unheard instead; a loop (music, ambience)
waits for it. Before, a music track decoded inside the frame took 60 to
100 ms (task 162e). A silent run (tests, CI) decodes at once, so every run
is the same. Decoded recordings stay in the cache (256 files).

The mixer is our own (`khy::AudioMixer`, ~250 lines) because the mix is
what the accessibility layer, the occlusion rays and the benchmarks need
to see into, and because it has to give the same result with or without
a device, for tests. Per voice per block: gain (distance, category,
master, occlusion), constant-power pan, a one-pole low-pass (occlusion +
behind), gains ramped across the block (no clicks when something moves),
16.16 fixed-point read position with linear interpolation (any sample
rate). A soft knee above 0.9 instead of hard clipping.

Threading: the device thread calls `mix()`; the game thread calls
`play/setListener/setTransmission`. One mutex, held for one ~10 ms block.
If that ever shows in a profile, the next step is a lock-free command
queue (SPSC ring) from game thread to mixer.

### Impacts: modal synthesis

A struck object rings at a few resonant frequencies (modes), each a
decaying sine; the contact itself adds a short burst of noise. What
makes a material recognizable is the *ratio* between modes, how fast they
die, and the colour of the noise:

| Material | Modes (ratios) | Ring | Noise | Why |
|---|---|---|---|---|
| Metal | 1, 2.76, 5.40, 8.93, 13.34 | 1.4 s | little | free-bar ratios: inharmonic, bell-like |
| Glass | 1, 2.32, 4.25, 6.63, 9.38 @ 1.6 kHz | 0.7 s | bright tick | thin plate: high, long |
| Wood | 1, 2.57, 4.2, 6.1 @ 190 Hz | 0.12 s | mid | damped, hollow knock |
| Stone | 1, 1.74, 2.9, 4.3 @ 260 Hz | 0.06 s | a lot | mostly the crunch |
| Rubber | 1, 1.5 @ 90 Hz | 0.05 s | dark | a thud |
| Dirt | 1 @ 70 Hz | 0.03 s | dark, long | a soft thump |

Each mode is a recursive oscillator (`y[n] = 2cos(w)·y[n-1] - y[n-2]`):
one multiply-add per sample instead of a `sin()`. The noise goes through
two one-pole low-passes (-12 dB/octave). Harder hits raise the upper
modes and the noise cutoff (brighter, like real knocks); `size` scales
frequency by 1/size. A seed jitters mode frequencies (±3%), amplitudes
and phases.

`ImpactBank` caches 4 intensity levels × 4 variants per material, made
on first use (0.1-1 ms each). Fully cached, every default material is
up to ~10 MB of float PCM, most of it metal's 1.4 s ring; a scene
usually touches a fraction. Storing int16 would halve it (backlog). Repeated hits cost a lookup.

The numbers were tuned by ear and by `ImpactSynth.MaterialsAreDistinguishable`
(metal and glass ring 4x longer than wood; brightness order glass >
metal > wood > rubber, stone > dirt), not taken from measurements of
real objects. A game changes or adds materials through
`AudioModule::materials().set(id, ...)`.

### Material ids

`AudioMaterialTable` ids: 0 Default, 1 Stone, 2 Wood, 3 Metal, 4 Glass,
5 Rubber, 6 Dirt, 7 Plastic. They're the same numbers as
`RigidWorld::BodyDesc::material` (khy_demo's level is 1 = stone, its
crates 2 = wood). FEMFX objects use `Material::audioMaterial`; when it's
-1 the engine guesses from the physical numbers (metallic → metal,
smooth and stiff → glass, soft → rubber, dense → stone, light → wood).

### Occlusion

`AudioModule::soundPath(listener, source)` is what a sound hears through:
`occlusionQuery(listener, source) -> 0..1` and, when that is muffled, a
way round (below). The default query is Jolt: a ray to the sound; each
wall it enters is measured by a second ray back from the sound restricted
to that wall (its thickness), and lets through its material's
`transmission` (stone 0.1, wood 0.35, glass 0.5, all for ~30 cm) to the
power thickness / 0.3 m (clamped to 0.5..3). Then the ray carries on past
that wall, up to four walls. Two rays per wall; replace the query for
anything else.

The path is worked out in `AudioModule::play` (and `playImpact`,
`playFootstep`) before the voice starts: `VoiceDesc::transmission` and
`via` go in with it, so the first block is already right. Every 0.1 s
after that it is rechecked, within the frame's ray budget.

The mixer turns transmission into gain and a one-pole low-pass
(400 Hz + 17.6 kHz x t^2): walls eat highs first. Distance adds air
absorption, a cutoff of 22 kHz / (1 + d / 15 m).

### Reverb, echoes and openings

`khy::probeRoom` casts two sets of rays through `AudioModule::roomRay`
(Jolt by default):

- a **sphere** of `rays` (32) directions (a Fibonacci sphere): the
  **mean distance** of the hits (room size), average **absorption** (each
  material's `AudioMaterial::absorption`; an escaping ray counts as 1),
  **ceiling** (share of the upward rays that hit) and its height;
- a **level ring** of `ringRays` (24) at ear height: **walls** and
  **openings**. A level ray never ends on a flat floor, so a big hall's
  floor can't pass for a way out. A ray is an opening when it escapes, or
  when it goes more than 0.5 m past the wall its neighbours hit (a door
  into the next room: the opening remembers where it passes the wall,
  `through`, and how far it stays free, `reach`).

From those: **RT60** from Sabine's formula for a room of that "radius"
(0.0537 r / a); **wet** from walls and roof (a field 0, an alley a little,
a hall a lot) times how reflective the surfaces are (a padded room is dry
even closed); damping from absorption; pre-delay from the distance.

`khy::RoomTracker` keeps the result steady: each probe is turned by the
golden angle from the last (`RoomProbeSettings::rotation`), so over a few
probes the rays cover the gaps between each other and a door narrower
than the spacing is found; the numbers blend (40% per probe) so the
reverb doesn't wobble; openings are remembered for 6 probes (1.5 s) or
until a ray finds a wall there; moving more than 2 m at once (a teleport)
starts over, and the module then probes four times at once, so the room is
right before the first sound.

The reverb (`khy::Reverb`) is Freeverb's structure (Jezar, public domain):
8 damped combs and 4 all-passes per ear, each comb's feedback set so the
tail falls 60 dB in the room's RT60 (g = 10^(-3 d / RT60)). It is one send
bus in the mixer: every spatial voice feeds it by `VoiceDesc::reverbSend`
and its distance gain's square root (far sounds are mostly room). Changes
glide over a block, so walking through a door doesn't click.

**Echoes** (early reflections): the tracker keeps the wall distance in 24
directions around you; `RoomTracker::echoes` makes one tap per wall (bins
within 4 ms merge) plus the ceiling: delayed by the way there and back
(2d / 343 m/s), quieter by that extra path and the wall's absorption,
from the wall's side. The mixer reads them off a 0.2 s delay line of the
reverb send (`AudioMixer::setEchoes`, up to 8): a tap that moves fades
out and back in at its new delay, so nothing clicks. Walls within a metre
are left out (they fold into the direct sound). Cost: 8 multiply-adds per
sample, whatever is playing.

When a sound is muffled, `findOpening` tries the three openings most in
its direction at two points each (just past the gap and 3 m further; 3 and
6 m out for open air): if the listener sees that point and the point sees
the sound, the mixer places the sound at the opening
(`AudioMixer::setVia`) at the full path length. It is duller the sharper
it bends round the edge (transmission 0.95 straight through down to 0.4
for a U-turn: diffraction loses highs first), and never quieter than
straight through the wall. This is the "ambient rays" idea of
WhoStoleMyCoffee/raytraced-audio.

**Diffraction round edges (ENG-F41).** No door that way (a pillar, a car,
a low wall, the corner of a building): `khy::findDiffractionEdge` takes the
point where the straight line first hits (`AudioModule::blockQuery`, Jolt)
and tries points to its left, right and above, 0.5, 1, 2 and 4 m out, the
first each way that both the listener and the sound see; the shortest of
the three wins and the mixer places the sound there. How loud is physics,
not a guess: Maekawa's barrier formula (`khy::maekawaLossDb`), 10 log10(3
+ 20 N) dB with N = 2 delta / lambda for the extra path delta, taken at
500 Hz for the transmission (5 dB right at the shadow line, ~15 dB half
a metre round), and the mixer's low-pass then takes the highs as it does
for walls, so a sound round a corner is dull as well as quiet. Used when
it is louder than straight through the obstacle; `settings.diffraction`
turns it off. Up to 26 rays per occluded sound per recheck, inside the
frame's ray budget.

**Cost** (khy_bench, 10 ms of output, debug build on the CI VM):
`audio_mix_32_voices` 0.42 ms; `audio_mix_32_voices_full` (binaural, 8
echoes, every voice occluded, air absorption) 0.83 ms. Rays: the room
probe is 56 per 0.25 s, an occluded sound 2 per wall plus up to 12 for
its way through an opening (or 26 round an edge), per 0.1 s, capped per frame.

### Binaural

A spherical head of radius 8.75 cm. The far ear hears a sound later by
Woodworth's interaural time difference, (a/c)(θ + sin θ) for lateral angle
θ (up to ~0.66 ms), read from a 64-sample delay line per voice with a
fractional, ramped delay. Each ear then has Brown & Duda's (1998) head
shadow: a one-pole shelf, H(s) = (α s + β)/(s + β) with β = 2c/a, lifting
highs up to +6 dB for the ear facing the sound and cutting them ~20 dB for
the one behind the head. No HRTF data sets, no licences.

### Steam Audio

Build with `-DKHY_ENABLE_STEAM_AUDIO=ON` (CMake downloads the SDK, v4.8.1,
pinned by hash, and its licence; `libphonon` goes next to the games: 40 MB
on Linux and 53 MB on Windows since 4.8, twice what 4.6 was).
Then the Audio panel's Spatial list has **HRTF (headphones, measured)**,
the audio demo a "Steam Audio HRTF" button, and `KHY_AUDIO_HRTF=1` starts
in it (`KHY_AUDIO_HRTF=my_ears.sofa` with your own measured HRTF, from a
SOFA file). What it adds over Binaural: elevation (a sound above you
sounds above you) and a measured front/back difference.

How: the mixer hands each spatial voice's block (already distance-,
occlusion- and air-filtered) to a `khy::Spatializer`
(`AudioMixer::setSpatializer`) with its direction in the listener's
space; `khy::SteamAudioSpatializer` runs one `IPLBinauralEffect` per voice
on Steam Audio's default HRTF (RMS-normalized, then scaled to the
built-in model's loudness so switching doesn't jump). Steam Audio works
in 256-sample frames and the mixer's blocks can be any length, so each
voice has a FIFO in and out: 5.3 ms of latency. The 32 effects are made
up front; the audio thread never allocates. Room reverb, echoes and
non-spatial sounds stay ours.

If Steam Audio can't start (no `libphonon`, a bad SOFA file), the reason
is logged once and the mode falls back to Binaural. Cost (khy_bench,
debug build of the engine, Steam Audio's own release library):
`audio_mix_32_voices_steam_audio` 1.24 ms per 10 ms of output with 32
voices, against 0.83 ms for the same case with the built-in model.
Tests: `tests/test_spatializer.cpp` (the interface with a fake, always;
Steam Audio itself when built with it: right/left, elevation, loudness
from five directions, overflow, a bad SOFA file).

### Footsteps

`khy::FootstepDetector` finds steps in any animation: a foot that rose
clear of the ground and comes back down is a step. It watches each foot
bone's height above the ground under it and learns the rig's resting
ankle height by itself, so it works on slopes, stairs and any character
without per-clip markers. `khy::CharacterFootsteps` binds the foot bones
by name (UE, Mixamo, Synty), casts a ray under each foot for the ground's
material and calls `AudioModule::playFootstep`. The sound
(`synthesizeFootstep`) is the ground's own modes struck softly (heel, then
toe) plus a scuff of its noise: long for dirt, a tick on stone.

### Engines and tyres

`khy::EngineSound` (`khy/EngineSound.h`) synthesizes a car from its revs,
throttle, tyre slide and speed, after Andy Farnell's engine model
(*Designing Sound*, MIT Press 2010): every cylinder firing is a short
pulse of pressure (revs/60 x cylinders/2 a second), each cylinder a
little louder or softer and, for a cross-plane V8, a little early or late
(the burble); the pulses ring the exhaust pipe (two resonant band-passes)
and the block (a low-pass that opens with the throttle); intake noise
pulses with the firings; off the throttle at high revs the pipe pops.
The tyres are noise through a narrow wavering band-pass near 1 kHz, the
square of the slide loud, plus a low road rumble with speed. Presets:
`inline4()`, `inline6()`, `v8()`, `v10()`; every field in `Params` can be
changed (cylinders, rev range, pipe resonance, lope, roughness,
brightness, intake, pops).

It writes mono samples: push them into a `khy::AudioStream` played by a
spatial voice and move the voice with the car
(`AudioMixer::setPosition`). games/racing/src/Sound.cpp gives the players'
cars and the nearest others one each (8 at once), written 0.1 s ahead of
the speakers. Tests: tests/test_engine_sound.cpp (it fires at the revs,
throttle is louder, sliding squeals, the same seed is the same sound).

### FEMFX impacts

FEMFX's collision report (one contact per object pair per step, approach
faster than 1 m/s) gives the tet and barycentric point of each contact;
the contact's velocity comes from `FmGetInterpolatedVelocity`. FEMFX's
floor is a plane it handles itself and doesn't report, so a landing is
found from a piece's centre of mass: falling fast one step, stopped the
next, with its lowest point at the floor. It sounds like stone.

### Breakables crumbling and shattering (row 28)

A breakable made of Jolt pieces (`khy::RigidBreakables`: scripts'
`breakable.*`, props, the destruction demo) that comes apart with loose
pieces adds a break to one queue (`RigidBreakables::collectBreaks`, on
while an AudioModule runs). Each frame `AudioModule::handleRigidBreaks`
plays them as `break.<kind>`, the kind from the fracture material's name
(or the object's audio material): glass, window and mirror shatter
(`break.glass`); wood, timber and plywood splinter (`break.wood`); steel
and metal tear (`break.metal`); plastic and cardboard crack
(`break.plastic`); stone, brick, concrete, plaster and the rest crumble
(`break.stone`). As loud as the loose pieces are heavy: silent at
`breakQuietKg` (0.3 kg: a chip's landing knock is enough), full at
`breakFullKg` (300 kg), on a log scale. At most `maxBreaksPerFrame` (4)
a frame, the heaviest first, and breaks of one kind within `breakMerge`
(2 m) of each other in a frame are one sound, as loud as all of them: a
wall coming down in fifty bodies is one crumble. No recording of the
kind: a hard hit of the material instead. Off: `breakSounds` false, Lua
`audio.impacts{breakSounds = false}`, or `KHY_OPTION_BREAK_SOUNDS=breaks`.
`KHY_OPTION_BREAK_SOUNDS=off` (or `0`) silences every destruction sound
for the run: `break.*`, `impact.*` (the pieces' knocks, recorded or made),
gun and explosion events, whatever a script or the editor sets later. The
log's last "Audio:" line says how many it kept quiet.

`tools/sounds/map_sounds.py` gives these events (`"free": true` rules)
only files from packs under a free licence (CC0, CC BY, public domain): a
pack the rules' `packLicences` names, or one whose own licence file says
so (read while indexing: `--reindex` once after an older index).
`--free-pack NAME` counts a pack as free for one run. The report lists,
for a free event with nothing, what the other packs have and under which
licence.

### Destruction volumes (row 28)

Each kind of destruction sound has its own volume, 0 (off) to 2, 1 = as
recorded: `impactVolume` (`impact.*`), `crumbleVolume` (`break.*` but
glass), `glassVolume` (`break.glass`), `gunfireVolume` (any event with a
`gun` part: `gun.rifle`, `cb.gun.handgun`) and `explosionVolume` (any
with an `explosion` part). Set them in the editor's Sound Graph panel
("Impact sounds") or with Lua `audio.impacts{crumbleVolume = 0.6, ...}`.
`AudioModule::eventVolume(event)` gives the share; library sounds get it
already, and a game playing its own fallback sound for an event
multiplies by it (the destruction demo does). They sit under the
player's Effects volume, which still turns all of them down together.

**Free sounds only.** The rules for `break.*`, `gun.rifle`,
`gun.pistol` and `explosion` carry `"free": true` in
`tools/sounds/sound_rules.json`: `map_sounds.py` takes their files only
from packs whose `packLicences` licence is CC0, CC BY, CC BY-SA or public
domain (`free_licence`; not non-commercial). No free pack with a match
leaves the event empty, and the mapping report says so; the game then
plays its fallback (the demo's own sound, or a hit of the material).

## Accessibility

- **Deaf / hard of hearing:** the visualizer above, plus captions. Every
  sound carries a category and a material so a game can filter or
  describe it. The ring and captions are RmlUi (the game needs a
  UiModule), drawn every frame from `frameStart`: they stay up with the
  developer panels hidden, in shipping builds, and when a game hides the
  module's panel with `setUiVisible(false)`. Only its settings window is
  ImGui ("Customize..." in the Audio panel).
- **Blind / low vision:** materials are made to be told apart by ear
  (different mode ratios, ring times and noise), front/back gets a tone
  cue, walls audibly muffle, sounds come through the doorway they really
  come through, and Binaural mode gives headphone users a real left/right.
  UI earcons (`AudioModule::playEarcon`, fired by UiModule for every
  document) make menus usable by ear; navigation pings (`audio.ping`, Ctrl+Q)
  tell you where the walls and the open ways are. Next: a "describe what I
  hear" mode.

## Research notes (the links from the original brief)

- **WhoStoleMyCoffee/raytraced-audio** (MIT, Godot): rays from the
  listener measure the room for reverb, per-source rays muffle sounds
  behind walls, "ambient" rays find openings so outside sound pans
  toward doors. Our occlusion is its per-source ray; room rays and the
  openings trick are built the same way.
- **JustGoscha/ray-tracing-audio** (MIT, JS): ray-traced reflections,
  binaural output, a live ray visualizer; reference for reflections and
  for the visualizer.
- **Vercidium Audio** (read 2026-09-26): a ray-traced audio SDK (C, C#,
  JS; Godot first) with occlusion, permeation, EAX reverb and air
  absorption. **Not FOSS**: free for non-commercial use only, A$300 per
  commercial game (Indie), source code only with the Studio licence.
  Every game made with Khymera would need its own licence, so it can't be a
  dependency. The same techniques are being built here on Jolt instead.
- **Steam Audio** (Apache-2.0): now the optional HRTF backend (below).
  Its reflection and pathing simulation (baked probes, geometry export)
  is not used: the ray-traced room above covers that at a fraction of
  the cost and with no baking step.

## Next, in order

1. Sliding/rolling loops from resting contacts; Doppler; a sound in
   another room getting that room's reverb (per-source rooms).
2. Streaming music from files (today a track is decoded whole: about
   11 MB per minute), reverb zones a level author places.
3. A "describe what I hear" mode (spoken captions).
4. Lock-free command queue if the mixer lock ever shows up.
5. A Steam Audio build in CI (today only the default build is tested
   there; its tests run with the option on).
