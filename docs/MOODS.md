# Moods: sky, light, air and sound

A **mood** sets how a scene feels in one line: the sky behind everything,
the sun, the fill light, the haze in the air, the colour look and a
background sound. Every demo has one.

```cpp
app.setMood("golden_hour");   // C++, before app.run() or any time after
```

```lua
mood.set("night")             -- Lua, any time: the world changes at once
```

Try any mood on any game without editing it:

```sh
KHY_MOOD=night ./games/climb_race
```

`KHY_MOOD` stands in for every mood the game asks for, at start and later
(`app.setMood`, `mood.set`). The editor is not the game: a mood you pick
in its Lighting panel, or one `KHY_EDITOR_LOOK` names, always switches.
So `KHY_MOOD=night KHY_EDITOR_LOOK=dusk` opens on night and then shows
dusk ([EDITOR.md](EDITOR.md)).

A Lua game run from the launcher names its mood in `game.json` (`"mood": "studio"`).
`"mood": "none"` (what the **Blank** starter kit writes) means no mood at all: no
sky, fill light, fog or colour look. A plain white sun and a soft even light
still shade what you place, so it looks the same in Play as in the editor and
never flat. The scene tree shows no Mood or Sun row for them, because they are
not things of the scene (like Godot's preview sun). Add one
later with `mood.set` or the editor's Look view. Such a game's window and title
screen also show its own `title` and `description`, not those of the program
that runs it.

## The moods that come with the engine

| Mood | What it looks like | Sky | Sound |
|---|---|---|---|
| `clear_day` | Bright sun, blue sky with fair-weather clouds, a little haze far away | Kloofendal 48d Partly Cloudy | birds |
| `morning` | Low sun, clean pale sky, cool shadows | Qwantani Mid Morning | birds |
| `noon` | The sun almost straight up, a deep blue sky | Qwantani Noon | birds |
| `golden_hour` | Low warm sun, long shadows, soft golden haze | Qwantani Late Afternoon | soft wind |
| `cinematic` | The golden hour through a teal-and-orange film grade (a colour LUT) | Qwantani Late Afternoon | soft wind |
| `sunset` | Orange sun on the horizon, purple shadows | Qwantani Sunset | soft wind |
| `dusk` | Blue hour: the sun just down, a warm band at the horizon | Qwantani Dusk 2 | crickets |
| `night` | Stars, cool moonlight, dark but readable | Qwantani Night | crickets |
| `arena_night` | A night sky with a warm lamp high overhead (Duel's ring) | Qwantani Night | crickets |
| `overcast` | Thick cloud, soft light from everywhere, no hard shadows | Kloofendal Overcast | soft wind |
| `misty_morning` | Fog lying in the low ground, a pale sun breaking through | Kloofendal Misty Morning | birds |
| `stormy` | Heavy dark clouds rolling in, a cold wind | Wasteland Clouds | strong wind |
| `playful` | A clean cartoon-blue gradient sky, crisp colours (the starter game's) | gradient | none |
| `studio` | A calm grey-blue backdrop, true colours: tools and viewers | gradient | none |
| `cave` | Inside or underground: dark air, one warm light | gradient | cave drips |

The sky pictures are CC0 "pure skies" from [Poly Haven](https://polyhaven.com)
(2K HDR). The build downloads them once and checks each against its
SHA-256 (`build-setup/cmake/skies.cmake`); with `-DKHY_FETCH_SKIES=OFF`, or offline,
the moods fall back to a gradient sky and say so once in the log. The
sounds are CC0 loops from [OpenGameArt](https://opengameart.org) in
`assets/ambience/`. Credits: [DEPENDENCIES.md](DEPENDENCIES.md).

Which demo uses which mood: [SCENES.md](SCENES.md#moods).

## Make your own

A mood is a small YAML (or JSON) file. Put it in a `moods/` folder next to
your game (or in `assets/moods/`) and use its file name:
`app.setMood("my_mood")`, `mood.set("my_mood")`, `KHY_MOOD=my_mood`.

```yaml
title: Haunted evening
description: A green-tinged dusk with fog creeping over the ground.
sky:
  image: dusk            # a sky from the table above, or a path to your own .hdr
  intensity: 0.5         # how bright the picture is (1 = a normal day)
  ambientStrength: 0.8   # how much the sky lights the shadows
sun:
  azimuth: 135           # compass degrees: 0 north (-z), 90 east (+x), 180 south
  elevation: 8           # degrees above the horizon (an image sky's own sun is used when left out)
  color: "#ffb27a"
  intensity: 1.2
fill:                    # a soft light from the opposite side
  color: "#6f86c8"
  intensity: 0.35
fog:
  density: 0.02          # per metre at the fog's height
  heightFalloff: 0.2     # larger = the fog hugs the ground
  maxOpacity: 0.9
  color: sky             # or a colour
look:
  preset: cool
  slope: [0.95, 1.05, 0.95]
exposure: 1.4
ambience: night_crickets # a loop in assets/ambience (.flac, .wav or .mp3)
clouds: 0.3              # drifting clouds over a gradient sky, 0 clear .. 1 overcast (a sky picture has its own)
cloudWind: 4             # how fast they drift, m/s at the ground
```

`clouds` also covers the gradient that stands in when a sky picture is not on the machine, so a
mood never falls back to a bare sky; every engine mood sets it except `studio`, `cave`, `night` and `arena_night`. A game's
weather (`weather.*`) takes the clouds over while it runs. The editor shows both under Sky.

Colours are `"#rrggbb"` (what a colour picker gives you) or `[r, g, b]`
numbers in linear light, which may go above 1 for bright things. A typo
in a field name or a value out of range is refused with the field named,
and the lighting stays as it was.

### Sky

- **An image** (`image:`): an equirectangular HDR picture, the standard
  format for skies (Poly Haven and ambientCG publish hundreds of them
  under CC0). The engine measures it when it loads: where its sun is, how
  bright and what colour the sky is near the horizon and overhead. It then
  turns the picture so its sun sits at `sun.azimuth`, points the scene's
  sun where the picture's is, and scales it to a sensible brightness
  (`intensity` scales from there: a night sky uses a small one). A sky can
  be cropped below the horizon to halve its size
  (`tools/skies/crop_hdr.py`).
- **A gradient** (no `image:`): `zenith`, `horizon` and `ground` colours,
  `horizonFalloff` (larger = a thinner glow at the horizon), and a sun disc
  (`sunSize` in degrees, `sunDisc` brightness, `sunGlow` for the halo).
  Good for stylised games, and costs nothing.

Either way the sky also lights the scene (`lightsScene: false` turns that
off): shadows facing up take the sky's colour, faces looking down the
ground's. `ambientSaturation` (0 to 1, 0.6 by default) says how much of
the sky's colour the fill keeps; the rest stands in for light bounced off
the ground and walls, which a sky alone leaves out.

### Fog

Height fog: thickest at `height` (world y), thinning out upward, towards
the sky's colour a little above the horizon, glowing where you look into
the sun (`sunScatter`). It's worked out exactly per pixel (Inigo Quilez's
analytic height fog), so it never flickers or shows noise. `skyDistance`
(metres, 600 by default, 0 = all the way) is how much air the sky is seen
through: to infinity the fog grows like 1/elevation towards the horizon
and stays flat below it, a hard line across an empty sky.

### Look

The colour grade, applied inside the tone curve: the standard ASC CDL
(`slope`, `offset`, `power`, each one number or `[r, g, b]`) plus
`saturation`. Presets: `punchy` (more contrast and colour), `golden`
(warm, soft), `cool` (blue-green shadows), `faded` (lifted blacks, low
contrast), `none`. With AgX (the default tone curve) the look sits where
AgX's own "punchy" and "golden" looks do. `exposure` brightens or darkens
everything before the tone curve.

`lut: name` grades the finished picture with a colour LUT, a `.cube` file
as DaVinci Resolve, Photoshop and other grading tools export it (3D,
any size up to 65): `name.cube` next to the mood, in a `luts/` folder
beside the moods folder, or in `assets/luts/`. It applies after the tone
curve and the look, to the colours on screen, read with tetrahedral
interpolation (greys stay grey). The engine ships `teal_orange` and
`bleach_bypass` (made by `tools/luts/make_luts.py`).

The editor's **Lighting** panel (F2, then the Lighting tab; docs/EDITOR.md
"The Lighting panel") edits all of this live, with the sun dragged on a
sky dome and every swatch shown through the game's own tone curve and
look, and saves it to the game's own copy in its moods folder, changing
only the edited values (comments and layout stay).

## Time of day

A game without scripts adds `khy::DayNightModule` (khy/modules/DayNightModule.h): `app.addModule<khy::DayNightModule>(options)` starts the same clock and the volumetric clouds from C++ (hour, dayLength, moon light, cloud knobs); a mood chosen later stops it. It is local (not sent to other players).

A mood is one moment. The clock moves through all of them: the sun rises
in the east, crosses the south and sets in the west. The sky, the sun's
colour and strength, and the exposure follow it, through golden hour and
dusk to a moonlit night and back.

```lua
clock.start{ hour = 7, dayLength = 1200 }   -- 7 in the morning; a whole day takes 20 real minutes
clock.set(18.5)                             -- jump to half past six in the evening
print(clock.time(), clock.isDay())          -- "18:30"  true
local towardsSun, elevation = clock.sun()   -- for a sundial, or a vampire
clock.pause(); clock.resume(); clock.stop()

hook.Add("Dusk", "lamps", function() light.point{ pos = Vec(0, 3, 0), color = Vec(1, 0.8, 0.5) } end)
hook.Add("Dawn", "rooster", function() print("cock-a-doodle-doo") end)
hook.Add("Hour", "bell", function(e) if e.hour == 12 then print("noon") end end)
```

- `clock.start{...}` also takes `noon` (how high the sun climbs in
  degrees, default 62; lower for a northern winter), and `sunrise` and
  `sunset` hours (6 and 18). `clock.set(hour)` alone shows that time and
  keeps it there. `clock.dayLength(seconds)` changes the speed.
- By night the moon (opposite the sun, at least 25 degrees up) lights the
  scene in a pale blue, and the exposure rises so a night level stays
  playable.
- Stars come out as the sky darkens (two layers, bright and faint, warm and
  blue-white) and turn with the hour about the pole; the moon shows as a
  disc with its phase, `clock.moon(0.25)` (0 new, 0.5 full, the default)
  or `clock.start{ moon = 0.75 }`. A thin crescent lights the night less.
  Gradient skies only (an image sky has its own night). ENG-F82.
- **Moonlight** (task 133b): the moon's light follows its phase (full 1, a
  quarter about 0.4, new 0.06: starlight), and the moonlit sky glows a deep
  blue that fills the shadows, by the phase too. `clock.moonLight(x)` and
  `clock.moonSky(x)` scale them (0 none, 1 the engine's, up to 3). Clouds dim
  both: the weather takes the moon's light down as it does the sun's
  (overcast 0.45), and clouds in front of the moon leave a quarter of the
  sky's glow. docs/LIVING_TOWN.md "The night" shows it all together with
  street lamps.
- **Multiplayer**: the host's clock is everyone's. A host sends it to a
  player who joins and every 5 seconds while it runs; clients jump to it
  when they are more than 3 game minutes apart (a join, `clock.set` on the
  host) and otherwise keep running on their own, so the sun doesn't
  stutter. Start the clock in the host's scripts (an `sv_` script, or any
  script on a listen server); `clock.*` on a client changes only its own
  view until the next sync.
- The clock turns the scene's fill light (a mood's `fill`) off and lets
  the sky fill the shadows. Choosing a mood (`mood.set`, or a scene that
  has one) stops the clock. So does `clock.stop()`, which leaves the
  light as it is. Unloading the script that started it stops it too.
- The sun moves every frame. The sky follows when it has changed enough
  to see, at most twice a second, because each new sky is analysed again
  for ambient light and reflections (a few milliseconds on the CPU). At a
  real game speed that's every few seconds around dusk. Even at an hour
  a second, the clock cost about 10% of a frame in our software-rendered
  check.
- In C++: `khy::DayNight` (`khy/DayNight.h`) gives the look at any hour
  (`lookAt`), moves the clock (`advance`, which returns the hours, dawns
  and dusks it passed) and puts the look into a `Lighting` (`apply`).
  `ScriptModule::clock()` is the one Lua uses.

Not yet: stars and the moon drawn in the sky, clouds that move, weather
(ENG-F81), and keeping every player's clock together in multiplayer.

## Weather

Rain that builds up, snow that settles, a storm that flashes and thunders a few
seconds later: `khy::Weather` (`khy/Weather.h`, ENG-F81) is the weather of Unreal's Ultra
Dynamic Weather and Unity's weather packs as a small system any game can run, with Lua as
`weather.*`. It stays quiet until a script uses it, so a game with no weather is not touched.

A weather *type* is a handful of numbers: `clouds`, `rain`, `snow`, `fog` (0 to 1), `wind`
(m/s) and `gust` (how much it varies), `temperature` (degrees, at the warmest part of the day),
`lightning` (strikes a minute), and how much `sunlight` and `ambient` sky light get through and
how `saturation` is kept (grey days). `clear`, `partly_cloudy`, `overcast`, `drizzle`, `rain`,
`storm`, `fog`, `snow`, `blizzard` and `heat` come with the engine.

The editor's Lighting panel has a **Weather** view (docs/EDITOR.md "The Weather view"): click
a type to change to it, watch the last two minutes as graphs, turn the wind on a map that
also shows where lightning struck, and tune a type's numbers on the weather now; Copy as Lua
gives the lines for the script.

```lua
weather.set("storm")                      -- blends to it over 30 seconds (weather.set("storm", 0) is at once)
weather.random(120, 300)                  -- or let it change by itself: clear clouds over, rain eases to drizzle...
weather.define{ name = "sandstorm", fog = 0.8, wind = 20, gust = 0.9, temperature = 38, sunlight = 0.4, saturation = 0.6 }
weather.config{ transitions = { clear = { sandstorm = 1 }, sandstorm = { clear = 1 } } }   -- who may follow whom (weights)

hook.Add("Thunder", "weather", function(e) audio.play(rumble, { volume = 1 - e.distance / 8000 }) end)   -- e.distance, e.delay
hook.Add("RainStarted", "weather", function() ui.text(hud, "weather", "It begins to rain") end)
hook.Add("WeatherChanging", "weather", function(e) print(e.from .. " -> " .. e.to) end)
local s = weather.state()                 -- s.temperature, s.wetness, s.snowCover, s.windVector, s.visibility, s.flash ...
```

What it works out on top of the blend:

- **What falls.** `rainFall` and `snowFall`: snow is rain above 2 degrees.
- **Wind** that gusts around its mean (never beyond mean x (1 + gust)) and drifts a little in direction;
  `weather.wind(degrees)` says which way it blows towards (0 = north, -z; 90 = east, +x: the same bearings as the sun's azimuth). Before task 55 it counted 0 as +z: add 180 to an old value to keep its direction.
- **Temperature**, warmest at 15:00 and colder by night (`dailyRange`, 8 degrees by default). It
  follows the `clock` when one runs; `weather.time(hour)` sets it by hand, `weather.time(nil)` goes
  back to the clock.
- **Wet ground and snow cover** (`s.wetness`, `s.snowCover`, 0 to 1) for your own surfaces. Rain soaks
  the ground in about a minute of downpour; it dries slowly, faster in sun and wind, and not at all when
  frozen. Snow builds in the cold (two minutes of blizzard) and melts as it warms, faster in sun and rain,
  into wet ground.
- **Lightning.** A storm strikes about as often as its `lightning` says (at random: a seed gives the
  same storm), the flash flickers (two pulses, 0..1 in `s.flash`), and the thunder arrives
  distance / 343 s later: `Lightning {distance, bearing, delay}` then `Thunder {distance}`.
- **Visibility** in metres, from the fog, rain and snow.

What the player sees, applied by the engine. Nothing is set in stone: each part is a number the game
sets and the player's settings scale again (and `weather.lighting(false)` leaves the light alone):

| Game (Lua) | Player (settings.json `graphics.`, Settings menu WEATHER) | What it scales |
|---|---|---|
| `weather.particles(0..2)` (or true/false) | `weatherParticles` 0..1, "Rain and snow" | how much rain and snow falls on screen; 0 stops the emitters |
| `weather.surfaces(0..1)` | `weatherSurfaces` 0..1, "Wet and snowy ground" | how wet, puddled and snowy the ground looks; 0 = none |
| `weather.clouds(0..1)` | `weatherClouds` 0..1, "Clouds" | the cloud layer; 0 = none |

Each call without an argument gives the current value. They change only what is drawn: the weather
itself (`weather.state()`: wetness, snow cover, temperature, lightning) runs the same, so a game can still
make puddles splash. How strong a weather is lives in its type: `rain` from 0 (none) through
`drizzle` (0.25), `rain` (0.6) to `storm` (1), and `weather.define{ name = "shower", rain = 0.35 }` makes
any strength in between.

- **Particles.** `rain` (one to three emitters by intensity), `downpour` for a cloudburst and `snow`,
  born above the camera and falling to a floor below it, moving with it (the effects are the
  ones in [PARTICLE_EFFECTS.md](PARTICLE_EFFECTS.md)); the wind drifts them.
- **Lighting.** The sun dimmed and the sky's light, the colours greyed, a little fog added, the
  lightning's flash on top. It does this without fighting the day/night clock or a mood: it remembers
  what it wrote, field by field, and when something else changes a value that is the new base for it.
  `weather.stop()` puts back what is still its own.
- **Wet and snowy surfaces** (every lit mesh, `applyWeather` in engine/shaders/pbr_common.glsl). Wet: rough,
  porous surfaces darken (to about half), everything turns glossier, walls less than floors; once the
  ground is soaked (wetness above about 0.45) puddles form on flat ground in the low spots, dark and
  mirror-smooth. Snow: lies on faces that point up (none on walls), in patches first where the cover
  is thin, all over at full cover. Characters (models with a skeleton) get wet but never snowy. The
  patches come from world-space noise, so they stay put as the camera moves. `khy::snowAmount` and `khy::puddleAmount` (khy/Sky.h) give the same numbers on the CPU.
- **Clouds** over the gradient sky: a layer 1500 m up covering as much of the sky as the weather's
  cloud cover (a few at `partly_cloudy`, all of it at `overcast`), drifting downwind three times as fast
  as the wind at the ground. Thin edges are silver against the sun, thick ones darker; they take a
  little of the sky's colour (pink at sunset) and hide the stars and the moon. A sky *image* keeps its
  own clouds and gets none added.

A weather made by a script ends with it. Types and transitions also load from a JSON table
(`weather.config`, `Weather::fromJson`), with errors that name the field.

Not done: keeping rain and snow off covered ground (a floor under a roof gets wet too; it needs a
top-down occlusion map), snow that piles up in height, clouds with volume (they are a flat layer), and
a rainbow. Moon and stars: ENG-F82.

Tests: `tests/test_weather.cpp`, `tests/test_script_weather.cpp`.

### A living sky

Over a gradient sky (the clock's day and night, or a mood with `sky: gradient`) the sky moves:

- **Stars twinkle.** Each star flickers a few times a second, out of step with the others, more
  and with a little colour near the horizon where its light crosses more air. Stars differ in
  brightness (a few bright ones, many faint) and colour, from hot blue-white to cool orange-red.
  The brightest have a soft halo.
- **The Milky Way** is a faint band across a clear night, brighter towards its core, with dark
  dust lanes and more faint stars inside it. It turns with the stars.
- **Shooting stars**, about two a minute, each under a second.
- **Clouds change shape** as they drift: they roll on slowly on a calm day, faster in wind, and
  stretch along the wind. High wisps (cirrus) streak a fair sky. The layer is fixed to the world,
  so walking under it it passes over you.
- **Clouds take the light** of the sun by day and the moon by night: bright where the light
  reaches them, darker in their thick middles and bases, glowing at the edges looking towards the
  light. A storm's lightning lights them from inside.
- **Cloud shadows** drift over the ground, and dim the bounce light of baked light probes too
  (each probe knows how much of its light came from the sun or the moon).

**Clouds over a sky picture (G398).** The engine's clouds are drawn over the gradient sky. A mood with a
sky picture (`sky.image`) shows the picture as it is, and the moods' pictures are Poly Haven "Pure Sky" ones
with no clouds, so a cloudy weather there showed none (biomes' meadow on a PC with the pictures; without them
the gradient stood in, with clouds). `sky.cloudsOverPicture(true)` draws the weather's clouds over the picture
too (the flat layer or the volumetric one). Over a picture they fade into the picture's own horizon over its
lowest 11 degrees and none are drawn below it (G398 round 2: they ended in a hard line there). Default off,
so every other game's sky stays as it was.

**Two ways to draw the clouds**, side by side; the game picks per scene with `sky.cloudVolume`:

- **Flat** (0, the default): one painted layer, lit as above. The cheapest, and the look of every
  game made before.
- **Volumetric** (1): the same weather as a real 3D layer, marched step by step from base to top
  (Schneider's Perlin-Worley clouds, after diharaw/volumetric-clouds, MIT). Heaped cumulus with flat
  grey bases and sunlit domes, gaps you see blue sky through, clouds in front of clouds, tall
  towers in a storm, the layer curving down to the horizon, and shadows cast by the same shapes.
  Costs more GPU time (each sky pixel takes up to 72 steps); values between 0 and 1 take fewer.
  On an RX 9070 XT at 3420x1384, looking up at a cloudy noon sky: +0.69 ms a frame at 0.5 and
  +1.38 ms at 1 (of the 16.7 ms a frame has at 60 fps) when every pixel marches. They march at half
  resolution instead (a quarter of the rays, each pixel a different step offset) and blend with the
  last frames, moved to where the camera looks now; the sky reads them back smoothly at full size.
  `KHY_CLOUDS_FULL_RES=1` marches every pixel again, to compare; split screen always does. Its noise (about half a second of CPU) is
  made on a worker thread as soon as the script asks for 3D clouds, so it is ready by the first frame;
  if it is not yet, the flat layer stands in for those frames.
- **On the GL tier** (OpenGL, old laptops, the web) there is no cloud pass and no room for the 3D noise, so a
  game's `sky.cloudVolume` above 0 draws cheaper heaps instead (G911, sky.frag `cloudHeapsGl`): the flat layer's
  own noise grown into columns (taller where the layer is thicker, rounded tops, flat bases), marched in 3 to 5
  steps of at most 550 m (half a noise cell, so a low ray does not smear many heaps into one streak), lit down through each column from its top (no taps towards the sun: on an HD 4600 the first
  version cost 53 ms looking straight up). Same shapes as the flat layer, so its cloud shadows on the ground match. The
  player's "3D clouds" setting lowers the steps, and 0 brings the flat layer back. The log says
  `volumetric clouds on the GL tier: cumulus heaps from the cloud layer` once.

Each is a number for the game and a setting for the player; the two multiply. They change only what
is drawn.

| Game (Lua), each 0 = off, 1 = the engine's look | Player (settings.json `graphics.`, Settings menu SKY) |
|---|---|
| `sky.twinkle(0..2)`, `sky.meteors(0..15)` (15: a meteor shower) | `skyTwinkle` 0..1, "Twinkling and shooting stars" (0 also for players bothered by flicker) |
| `sky.starColors(0..2)` (colour and brightness spread), `sky.milkyWay(0..2)` | |
| `sky.cloudMotion(0..2)`, `sky.cloudLight(0..2)` | `cloudDetail` 0..1, "Cloud shape and light" (0 = the old flat layer, cheapest) |
| `sky.cloudShadows(0..2)` | `cloudShadows` 0..1, "Cloud shadows" |
| `sky.cloudVolume(0..1)` (0 = flat, 1 = volumetric) | `cloudVolume` 0..1, "3D clouds" (fewer steps; 0 = the flat layer even where a game uses 3D clouds) |
| `sky.cloudGlow(0..2)` (the low sun lights the clouds' undersides warm orange, then pink once it has set; strongest towards the sun) | `cloudGlow` 0..1, "Sunset glow on clouds" |

Each call without an argument gives the current value; true and false work as 1 and 0.
`sky.life()` gives them all as a table and `sky.life{ twinkle = 0.5, meteors = 0 }` sets several.
How much cloud there is stays the weather's (`weather.clouds`, `weatherClouds`).

## In C++

`app.setMood(name)` loads and applies a mood; `app.mood()` is the last one
set. Tools use `app.pickMood(name)`, which goes through even with
`KHY_MOOD` set. Everything it sets is plain data on `app.lighting()` you can change
yourself, every frame if you like (a day-night cycle is a sun direction
and a few colours changing over time):

```cpp
khy::Lighting& light = app.lighting();
light.sky.kind = khy::Sky::Kind::Gradient;   // None, Gradient or Image
light.sky.zenith = {0.05f, 0.2f, 0.7f};
light.fog.enabled = true;
light.fog.density = 0.01f;
khy::ColorGrade::preset("golden", light.grade);
light.exposure = 1.1f;
```

`khy::loadMood(name)` returns the `khy::Mood` without applying it, to
change a value first; `khy::listMoods()` lists the names it can find.
The types are in `engine/include/khy/Sky.h` and `Mood.h`.

## How it's drawn

- The sky is one full-screen triangle at the far plane, drawn first in
  every view (`khy::SkyRenderer`, `engine/shaders/sky.frag`), then fogged and
  tone mapped like every lit surface so the horizon meets the land's haze
  in the same colour. An image sky is uploaded once as half floats and
  sampled at full resolution with no mip levels (no seam where it wraps).
- The sky's light is projected to order-2 spherical harmonics (nine
  colours; Ramamoorthi and Hanrahan, 2001) once when the sky changes, with
  the sun left out (it's the key light already). Lit shaders evaluate it
  per pixel for their ambient. With no sky it is exactly the old flat
  `ambientColor`.
- All of it lives in the lighting buffer every lit shader already reads
  (`engine/shaders/lighting_ubo.glsl`): no extra passes, no temporal
  accumulation, nothing dithered ([RENDERING_PRINCIPLES.md](RENDERING_PRINCIPLES.md)).
- Shiny surfaces reflect the sky (`khy::EnvMap`): the same fill light,
  sun left out, prefiltered once per sky into six levels from mirror to
  fully rough (GGX, Karis 2013) and sampled along the reflection,
  weighted by Karis's analytic environment BRDF. Metals take the sky's
  colour and every surface brightens towards it at glancing angles.
  `ambientStrength` and `ambientSaturation` apply to it as to the fill.
  Only the sky is reflected, not the scene around it.
- Clouds that drift: the weather's (above, "Weather"). Not yet: a
  physically simulated atmosphere for skies at any time of day.
