# Particle effects: smoke, sparks, fire and more

`khy::ParticleEffects` (`khy/ParticleEffects.h`) is for the smoke and
sparks of action: tyre smoke from a burnout or a slide, a cloud from a
wrecked engine, dust, sparks off metal scraping a wall. A few thousand
particles at most, simulated on the CPU (position, velocity, drag, rise,
growth, fade) and drawn as camera-facing quads:

- **Smoke** is soft, lit by the sun (with its shadow) and the sky, and
  sorted back to front in every view, so thick smoke reads as a volume
  and darkens where the sun can't reach it. It thins out within a few
  metres of the camera, so a camera passing through a puff (a chase
  camera behind its own smoke trail) still sees.
- **Sparks** are additive streaks along their velocity, in linear HDR
  colour, so they bloom.
- **Glows** are soft round light, added: flames, embers, magic, a muzzle
  flash. Overlapping glows add up and bloom.
- **Flakes** are small solid cards lit by the sun and sky: confetti,
  snow, leaves, wood chips, grit, glass slivers, coins. They tumble
  (`flip`), sway (`flutter`), and come to rest on their `floor`.
- **Rings** are expanding bands of light, facing the camera or lying
  flat on the ground: a shockwave, a splash's ripple, a portal's pulse.

`khy::ParticleLibrary` (`khy/ParticleLibrary.h`) plays ready-made effects
by name ("explosion", "campfire", "confetti", below), each written as a
few lines of YAML or JSON you can copy and change. `demos/particles_demo`
shows every one of them.

For a fountain of tens of thousands of GPU particles, see
`ParticleModule` (compute shaders) instead; for liquids,
`ParticleFluid`.

## Use it

From Lua, every effect in the library is `fx.play(name, pos)` or
`fx.start(name, pos)` away, and `fx.define` adds your own
([docs/SCRIPTING.md](SCRIPTING.md), the cookbook's
[effects.lua](cookbook/recipes/effects.lua)). The first fx.* call makes the particle
pool and the library, inside that frame; `fx.prepare("torch", ...)` makes them while the
game loads instead. From C++:

```cpp
#include "khy/ParticleEffects.h"

// init():
m_fx = std::make_unique<khy::ParticleEffects>(*m_app, 8000); // at most 8000 alive

// update(dt), wherever something smokes or scrapes:
m_fx->smoke(wheelPosition, carVelocity * 0.3f, { 0.85f, 0.85f, 0.85f });      // tyre smoke
m_fx->smoke(bonnet, glm::vec3(0, 1, 0), { 0.05f, 0.05f, 0.05f }, 0.5f, 3.0f); // a dying engine
m_fx->sparks(hit.point, hit.normal, 24, 7.0f, carVelocity);                 // metal on a wall
m_fx->update(dt, wind);                                                      // moves and ages all

// renderTranslucent(ctx): once per view in split screen
m_fx->draw(ctx);

// shutdown(), or a new level:
m_fx->clear();
```

## The calls

| Call | What |
|---|---|
| `smoke(position, velocity, color, radius = 0.35, life = 2.2, opacity = 0.55)` | one puff; `color` is an sRGB albedo: grey-white for tyres, near-black for an engine fire, brown for dust |
| `sparks(position, normal, count, speed, along = 0)` | a burst leaving the surface (`normal` points away from it) at about `speed` m/s, carried by `along` (the moving car's velocity) |
| `emit(Particle)` | any particle, every field yours (below) |
| `update(dt, wind)` | integrates everything; smoke drifts with `wind` (m/s) |
| `draw(ctx)` | from `renderTranslucent`, after everything opaque |
| `clear()`, `count()`, `capacity()` | |

When full, a new particle replaces the oldest.

`Particle`'s fields: `kind` (Smoke or Spark), `position`, `velocity`,
`color` (smoke: sRGB albedo; spark: linear light such as (6, 3, 1)),
`radius` (m at birth), `growth` (m/s the radius grows), `opacity` (at
birth, fading to 0 over its life), `life` (s), `drag` (1/s), `rise`
(m/s² up for hot smoke; sparks fall with gravity instead), `spin`
(rad/s), `stretch` (a spark's streak, in seconds of travel), `seed`
(0..1, the puff's shape).

`Particle`'s newer fields: `colorEnd` (the colour it turns to over its
life; negative keeps `color`), `flip` (rad/s a flake turns over),
`flutter` (m/s of sway while a flake falls), `thickness` (a ring's band,
as a fraction of its radius), `floor` (y of the ground: sparks bounce
off it, flakes rest on it), `shape` (a flake's outline: Square, Disc,
Shard or Star, five points), `flat` (a ring lies on the ground).

## Ready-made effects: khy::ParticleLibrary

```cpp
#include "khy/ParticleLibrary.h"

// init():
m_fx = std::make_unique<khy::ParticleEffects>(*m_app);
m_library = std::make_unique<khy::ParticleLibrary>(*m_fx);   // the built-in effects
m_library->load("assets/effects/my_effects.yaml");             // yours (adds or replaces)

// A burst, once, where something happened:
m_library->play("explosion", { hit.point, hit.normal });
m_library->play("wood_chips", { crate.position, glm::vec3(0, 1, 0), glm::vec3(0), /*scale=*/1.5f });

// Something that keeps going until you stop it:
auto fire = m_library->start("campfire", { glm::vec3(2, 0, 0) });
m_library->move(fire, { torch.position, {0, 1, 0}, torch.velocity }); // follow something
m_library->stop(fire);                                               // what's in the air finishes

// update(dt): emits for everything running, then moves every particle
m_library->update(dt, wind);
// renderTranslucent(ctx):
m_fx->draw(ctx);
```

A `Spot` is where it plays: `position`, `normal` (away from the surface;
bursts spray around it), `velocity` (of what it came from), `scale` (x
speed, size and area), `floor` (y of the ground). `play()` runs an effect
once; `start()` runs it until `stop()`. `looping(name)` says whether an
effect has a steady stream (start it) or only bursts (play it).

### The built-in effects

| Name | What |
|---|---|
| `fire` | flames licking up, smoke above them (1.5 s) |
| `campfire` | a fire that keeps burning, with embers and smoke |
| `torch` | a flame on a stick: `move()` it with the torch (its flame follows it, no trail of puffs) |
| `explosion` | a fireball, a shockwave, sparks, debris and a column of smoke |
| `smoke_column` | thick black smoke rising from something burning |
| `steam` | white steam puffing up |
| `dust` | a puff of dust: a landing, a footstep, a falling crate |
| `impact_dirt` | earth and stones kicked up by a hit |
| `sparks` | a shower of sparks off metal |
| `welding` | steady sparks and a blue-white glow |
| `muzzle_flash` | a gun's flash, sparks and a wisp of smoke, along the normal |
| `wood_chips` | splinters and dust from wood breaking |
| `stone_chips` | grit and grey dust from stone breaking |
| `wall_crack` | a hammer cracking a wall: chunky chips spraying out along the normal and a dust puff |
| `demolition` | a demolition charge: a white flash, a fireball, shards and chunks, then thick dust and smoke (pair it with `light.flash`) |
| `glass_shatter` | glinting slivers of glass |
| `splash` | droplets and a ripple on the surface |
| `rain` | rain over a 20 m square: `move()` it with the camera |
| `snow` | snow drifting down over a 20 m square |
| `leaves` | autumn leaves tumbling down |
| `confetti` | a burst of party confetti |
| `fireworks` | a firework bursting into coloured stars |
| `magic` | sparkles swirling up and a soft pulsing ring |
| `heal` | green sparkles rising round a character |
| `shockwave` | a ring of force across the ground, kicking up dust |
| `coins` | gold coins bursting out and spinning to the ground |
| `firework_rocket` | a rocket climbing on a trail of sparks that bursts into `fireworks` where it runs out |
| `dust_devil` | a whirl of dust and leaves spinning up round its spot |
| `fireflies` | fireflies drifting on turbulent air round their spot: `start()` it |
| `spark_shower` | a stream of welding sparks bouncing off whatever is on screen |
| `bubbles` | bubbles wobbling up and popping: `start()` it |
| `goo_splat` | green goo blobs flying out and a stain ring (toy-safe hits) |
| `cartoon_poof` | round white puffs and a few stars: something appears or vanishes |
| `stunned` | stars circling over a dazed head: `start()` it |
| `ui_sparkle` | a small twinkle on something to notice |
| `electric` | blue-white sparks snapping out of a broken cable: `start()` it |
| `lightning_strike` | a white flash, blue sparks, a scorch ring and smoke |
| `flies` | flies buzzing round a bin: `start()` it |
| `ground_fog` | low fog creeping over the ground: `start()` it |
| `ground_slam` | a heavy hit on the ground: a ring of force, chunks and a wall of dust |
| `laser_hit` | a laser bolt hitting a surface: red flash, sparks, ring |
| `impact_bullet` | a bullet hitting a wall: flash, a jet of grit, a puff of dust |
| `pollen` | pollen drifting in warm light: `start()` it |
| `loot_beam` | a beam of sparkles over loot with a ring at its foot: `start()` it |
| `pickup_collect` | a flash, sparkles bursting up and a ring when something is picked up |
| `poison_cloud` | a low green cloud with bubbles: `start()` it |
| `crystal_shatter` | glowing blue shards and a cold flash |
| `slash_hit` | a blade hit: a fan of white streaks and a spark |
| `steam_vent` | a hissing jet of steam along the normal: `start()` it |
| `glow_orb` | a floating orb of light with a soft pulse: `start()` and `move()` it |
| `swirl` | sparkles spiralling in (charging a spell): `start()` it |
| `portal` | a standing ring of light with sparks drawn in and mist at its foot: `start()` it |
| `sparkle_trail` | sparkles left behind something moving: `start()` and `move()` it |
| `water_drip` | drops from a leak, each a `splash_small` where it lands: `start()` it |
| `splash_small` | a few droplets and a ripple |
| `wind_gust` | faint streaks and blown leaves along the normal: `start()` it |
| `nuke` | a huge blast: flash, rising fireball, mushroom of smoke, shockwave (scale it) |
| `fire_blue` | a blue magic flame: `start()` it |
| `bonfire` | tall flames, a rush of embers and a smoke plume: `start()` it |
| `smoke_puff` | a quick grey puff |
| `magic_ribbon` | a ribbon of light winding up round its spot, sparkles trailing off it: `start()` it |

`ParticleLibrary::builtInYaml()` is the whole set as YAML: the best
place to start your own.

### Writing an effect

A file is a map of effect name to effect; an effect is a `description`
and a list of `layers`. Each layer is one kind of particle, either a
burst (`count`) or a steady stream (`rate` a second):

```yaml
lantern:
  description: A small flame with a soft glow round it
  layers:
    - kind: glow                     # smoke, spark, glow, flake or ring
      rate: 25                       # a stream; `count: 30` would be a burst
      speed: [0.2, 0.5]              # m/s, a random value between the two (or one number)
      spread: 15                     # degrees around the normal (180: every way)
      up: true                       # around world up instead of the normal
      jitter: 0.03                   # born up to this far from the spot (m)
      offset: [0, 5, 0]              # born this far from the spot (m, world axes; y is up): a column over the ground
      colors: [[6, 2.8, 0.8]]        # one picked at random: light for glow/spark/ring, sRGB for smoke/flake
      colorEnd: [1.5, 0.2, 0.03]     # what it turns to over its life
      radius: [0.05, 0.08]           # m
      growth: -0.05                  # m/s the radius grows
      life: [0.3, 0.5]               # s
      drag: 3                        # 1/s
      rise: 1.5                      # m/s² up (negative falls: -9.81 for chips and drops)
```

Every layer field: `kind`, `count`, `rate`, `duration` (a stream's
length when played once; a second if not given), `delay`, `speed`,
`spread`, `up`, `inherit` (x the spot's velocity), `follow` (0 to 1: how
much of each `move()` of a started emitter its living particles take along;
1 rides with it, 0 leaves them where they were born, so a moving emitter
trails them; the built-in `torch` uses 1, CPU layers only), `sway` (with `follow`: m/s of lean back for each metre the emitter moves; the carried `torch` flame bends away from the way it goes, 0 to 10; the torch uses 1.2), `waver` (m a flame's tip wavers side to side, slowly, even standing still, in step for the whole flame; 0 to 1; the torch uses 0.18), `jitter`, `box` (born
anywhere in this box around the spot, half sizes: rain and snow),
`colors` (or one `color`), `colorEnd`, `brightness` (+- random
brightness, 0..1), `radius`, `growth`, `opacity`, `life`, `drag`, `rise`,
`spin`, `flip`, `flutter`, `stretch`, `thickness`, `shape` (square, disc,
shard, star), `flat`. Ranges (`speed`, `radius`, `life`, `spin`, `flip`) take
one number or `[min, max]`.

Since ENG-G18 a layer can also have:

| Field | What |
|---|---|
| `sizeOverLife: [0.5, 1.5, 2]` | the radius times these, from birth to death (keys evenly spaced, 1 to 16) |
| `colorOverLife: [[6, 3, 1], [1, 0.2, 0]]` | the colour through its life, instead of `colors`/`colorEnd` |
| `opacityOverLife: [0, 1, 1, 0]` | the fade, instead of the kind's own (in, hold, out) |
| `vortex: 3` | m/s of swirl round the vertical line through the spot (negative turns the other way): a dust devil, a portal |
| `attract: 1` | m/s² pull toward the spot (negative pushes away) |
| `collide: true` | bounces off the world (sparks, glows), settles on it (flakes), slides along it (smoke), where the game has physics: one ray per particle per frame, at most 512 a frame |
| `onDeath: fireworks` | plays that effect where each particle dies (a rocket bursting, a drop splashing); at most 64 a frame |
| `trail: 0.4` | a trail of where it was in the last 0.4 s (0 to 10), drawn under it, thinning and fading to its end (ENG-F11); on the CPU 8 points of its path, on the GPU 8 points of its closed-form path (a stepped one's trail is straight back along its velocity) |
| `trailWidth: 0.8` | the trail's or ribbon's width, times the radius (1 if not given) |
| `ribbon: true` | joins a stream's particles (`rate`, not `count`), newest to oldest, into one ribbon: a magic swirl, a sword swing, exhaust. One ribbon per emitter and layer; CPU layers only |
| `turbulence: 1.2` | m/s of swirling air carrying it (ENG-F11), with `turbulenceSize: 3` the size of its eddies in m (2 if not given) |
| `flame: 2` | glows only (task 203): each one is a tongue of flame this many times as tall as it is wide (1 to 8; 0 or left out: a round glow), see Flames below. CPU layers only |
| `model: SM_FX_Shard_01` | flakes only: each one drawn as this model from the game's packs (a shard, a leaf, a coin, one of a pack's FX meshes), tumbling and settling as a flake does; see Models and pictures from packs below. CPU layers only |
| `texture: POLYGON_Particle_FX/Textures/PolygonParticles_Sparkle.png` | smoke or flakes: each one drawn as this picture (a pack's path under the packs folder, or a path in the game's folder) on a card facing the camera (with `model`: the model's own texture swapped for it). CPU layers only |
| `gpu: true` | the GPU moves this layer's particles (part 4, below): hundreds of thousands cost what a few hundred did; not with `onDeath`, the curves or `ribbon`. With `collide`, `attract` or `turbulence` the GPU steps them each frame (ENG-F11) |

`dust_devil` and `firework_rocket` use them, and the impact effects
(`explosion`, `sparks`, the chips and the glass) collide. `rain`, `snow`,
`leaves`, `confetti`, the stars of `fireworks` and `downpour` (a
cloudburst of tens of thousands of drops) are `gpu`.

### GPU particles

A `gpu` layer's particle is written once, when it is born, into a slot on
the GPU, and the vertex shader (`engine/shaders/effect_gpu.vert`) works out where
it is from its birth and the time, in closed form: drag toward the wind,
rise or gravity, growth, spin, tumbling, flutter and swirl. Nothing is
simulated or uploaded per frame, so a downpour of 28,000 drops runs about
six times faster than the same layer on the CPU (OPTIMIZATION.md #42).
The CPU copy of the same formulas, `khy::particleMotion`
(`khy/ParticleMotion.h`), is tested against the stepped simulation. A GPU
spark that reaches its floor is gone (rain hitting the ground) and a flake
rests there. `ParticleEffects::setGpuParticles(false)` or
`KHY_PARTICLES_CPU=1` moves them on the CPU instead, as ordinary particles.

**Stepped on the GPU (ENG-F11).** A `gpu` particle that attracts, has
`turbulence` or collides has no closed form, so a compute pass
(`engine/shaders/effect_step.glsl`) steps it each frame before the 3D pass, from
a state kept on the GPU; its record is still written only once. Nothing
comes back to the CPU. `collide` there needs no physics: each particle is
tested against the last frame's depth, so it bounces off (sparks, glows),
lands on (flakes) or slides along (smoke) whatever was on screen, one
frame late, at no cost per collider. Off screen or far behind what is on
screen, it flies on. Turbulence is four travelling waves of curl (no
noise texture), divergence free, so it swirls without bunching up or
thinning out. The CPU copy, `khy::particleStep` (`khy/ParticleStep.h`),
is tested against `khy::ParticleSim`. A game with none of these pays
nothing: the pass only runs while there are stepped particles. Measured
on the RX 9070 XT (particles demo, 4x MSAA): about 100,000 glows born at
50,000 a second cost 0.516 ms in closed form and 0.595 ms stepped with
turbulence and depth collisions (+0.08 ms); the CPU's frame time stays
the same, since nothing comes back from the GPU.

**Sorted (ENG-F11).** See-through GPU particles (smoke, flakes) are drawn
back to front like the CPU's: a compute pass (`engine/shaders/effect_sort.comp`)
works out each one's distance from the camera and bitonic-sorts the
(distance, slot) pairs on the GPU, blocks of 512 in shared memory and the
larger steps one dispatch each (45 dispatches for 262,144); the draw then
takes the slots in that order. Without it thick GPU smoke shows rings and
blotches where the order of the slots shows through. The eye is the first
view's of the last frame. `setGpuSort(false)` or `KHY_PARTICLE_SORT=0`
turns it off; `KHY_PARTICLE_SORT_CHECK=1` reads each order back and logs
how many were wrong (a test switch: it waits on nothing, but copies).
Glows, sparks and rings add light, so their order doesn't matter and
they are never sorted.

A mistake names the effect and what's wrong ("effect 'puff': unknown
kind 'plasma'"), and nothing from that file is added.
`ParticleLibrary::validate()` checks a file without adding it (for a
mod loader or a tool).

### Learning from the Synty particle pack

The library's set was drawn up from the effects in Synty's POLYGON
Particle FX pack (fire, smoke, explosions, dust, debris, sparks, magic,
weather, confetti, coins, hearts, portals). The pack's Unity effect
setups aren't in its source files, so the effects are our own; its
meshes (shards, chips, coins) and textures can't be shipped in the
public repo anyway (docs/ASSETS.md), and flakes draw those shapes
themselves. G887 (Dec 2026) filled the rest of the pack's 36 categories
(bubbles, cartoon, stunned, UI, electricity, lightning, bugs, fog, ground,
laser, impact, nature, loot, pickup, poison, shard, slash, steam, light,
swirl, trail, water, wind, nuke, more fire and smoke) with the 30 effects
from `bubbles` to `smoke_puff` in the table above. The pack's gore is left
out on purpose (our games are toy-like); `goo_splat` stands in for it.

### Flames

Fire used to be many small round glows, and close up it read as dots. Since task 203 the built-in
`fire`, `campfire` and `torch` use `flame` layers: a few large, soft tongues, each a card standing up
toward the camera (engine/shaders/effect_flame.glsl). Inside each, two octaves of value noise rise
through the card and tear its outline more toward the tip, so the tongues flicker, lick upward and
break apart; from what is left comes a temperature: the hottest part goes white-yellow, the rim
orange to deep red, and the edge fades softly to nothing. Tongues are mostly added light (overlaps bloom),
but each hides a little of what is behind its body, so a bright sky does not wash it to grey; they cool
from the particle's `colors` to its `colorEnd` as they rise, and fade out softly where they meet a surface
(their base in the logs). Keep flame colours low (about 1 or under): a dozen tongues overlap, and the tone
map turns much brighter light into grey-white; the `core` setting makes the middle hot and yellow-white. Each fire has a second, short-lived
layer of low, round tongues at its base, the steady body of the flame. Over the tongues a light heat
haze bends what is behind (engine/shaders/effect_haze.frag: the scene before the see-through surfaces,
a few pixels off along the same rising noise, never pulling in something nearer than the flame).

How every flame looks is `khy::ParticleEffects::FlameLook` (C++ `setFlameLook`, Lua `fx.flames{...}`):

| Field | Default | What |
|---|---|---|
| `noise` | 0.65 | 0..1, how torn and flickery the outline is (0: smooth teardrops) |
| `core` | 0.75 | 0..1, how white-hot the core is (0: the layer's own colour) |
| `edge` | 0.7 | 0..1, how deep red the edges go (0: the layer's own colour) |
| `flicker` | 1 | x how fast the noise rises (0: frozen shapes) |
| `haze` | 0.6 | 0..1, the heat haze's strength; 0 draws none (one card less per flame) |
| `hazeSize` | 1.6 | x the flame, how far the haze reaches round and above it |

The player's "Heat haze" setting (`graphics.heatHaze`, 0..1) scales the haze. The haze and the soft
base need the scene copy refraction uses (khy::BehindPass, one full-screen compute copy, each pixel's
distance in its alpha): while flames are on screen (and 10 s after) it is made even with reflections off
(`Application::wantSceneBehind`), one view only (no haze and a harder base in split screen), never on
the GL tier. The particles demo's "Flames" panel has every number and
"Round glows instead (shape only)" (or `KHY_PARTICLES_FLAMES=round`): the same layers drawn round, to
compare the shape (the old effects were also brighter).

### Models and pictures from packs

A flake layer can name a `model`, and a smoke or flake layer a `texture` (a picture), by the same names
`models.load` and the surface pictures take: a pack's asset name, or a path in the game's folder or the
packs folder. Each particle is then drawn as a copy of that model, or as that picture on a card that
always faces the camera, moved, turned, sized (its radius is half the model's largest side), tinted by
its colour (keep `colors` white for the art's own colours) and faded as the particle would be. A model
tumbles as a flake does (`spin` turns it about up, `flip` over); a flake's card thins as it flips.

```yaml
shard_burst:
  description: A pack's glass shards bursting out (falls back to shard flakes without the art)
  layers:
    - kind: flake
      count: 24
      shape: shard
      model: SM_FX_Shard_01
      colors: [[1, 1, 1]]
      speed: [3, 7]
      spread: 70
      radius: [0.05, 0.12]
      life: [1.2, 2.0]
      flip: [-8, 8]
      rise: -9.8
      collide: true
```

Paid packs ship only in private builds (docs/ASSETS.md). A build that can't find the model or picture
logs `effect look '<name>' not loaded (...): drawn as the particle's kind` once and draws those
particles as their kind (a flake card of the layer's `shape`, a smoke puff), so the effect still shows;
pick the `shape` and `colors` that stand in for the art. With the art, the log says
`effect look '<name>' drawn as a model` (or `a card`).

The copies are ordinary model copies (ScriptModule, engine/src/modules/ScriptFxLooks.cpp): lit, in the
sun's shadow, left out of lamps' shadows, drawn see-through only while they fade. At most 512 are drawn
at once (`KHY_FX_MESH_MAX`); past it the rest are not drawn that frame, so keep such layers to bursts of
tens, and use plain flakes for snow or confetti in the thousands. A picture's clear parts are cut at half
opacity (no soft edges), so a pack's soft smoke sheets read harder than the engine's own puffs: pictures
suit shards, leaves, coins and spark stars best. Cards face the first view's camera.

### Soft edges against walls and the ground (G832)

A smoke puff thins out by its distance to the surface behind it, over 0.8 of its radius, so smoke that meets a wall
or the street has no hard straight edge (engine/shaders/effect_smoke.frag). Plain glows of 0.3 m or more at birth
(a blast's flash) do the same (effect_glow.frag), as flame tongues already did. Both use the same scene copy as the
flames above, so the same limits hold: never on the GL tier, and phones refuse the copy (G460) unless
`KHY_BEHIND_PAUSE=1`. The log says once whether the first smoke and the first big glow fade ("on", "off" or
"refused"). For a before/after on one build: `KHY_SOFT_SMOKE=0` and `KHY_SOFT_GLOW=0`.

## Cost

The simulation (`khy::ParticleSim`, the CPU half, tested without a GPU)
and the quads are rebuilt on the CPU every frame, so keep
the count in the thousands; `gpu` layers cost the CPU nothing after
their birth, so they can run in the tens of thousands. On the GPU the cost that matters is
overdraw: large puffs close to the camera are what to watch. Smoke is
drawn at full resolution with no extra passes. Glows, flakes and rings
cost the same as smoke and sparks; each kind's pipeline is made only the
first time that kind is drawn. The racing demo allows 8000 alive; a
16-car oval race stays well under that (it logs the count with
`KHY_RACE_QUIT`). The particles demo with every effect at once runs
about 1000 to 2500. Flames are fewer than the old glows (a torch has about 12 alive, a campfire
about 18) but larger, and the shader reads two octaves of noise per pixel; with the haze, each flame
adds one more card and the frame one full-screen copy (about 0.1 ms at 1440p on a desktop GPU).

## Where it's used

demos/particles_demo: every effect in the library, one at a time or all
at once round a circle, with size and wind sliders (README.md there).

games/racing: tyre smoke from wheelspin and slides, burnouts on the
grid, engine smoke and fire below 45% health, sparks from hits and from
scraping walls and other cars.
