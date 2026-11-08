# Examples

Every example that comes with the engine, by chapter and by what it uses. Each one is a
small, complete script that runs in the starter game: save it into the game's `scripts/`
folder and it starts at once. The editor's Examples page shows the same list, from
`api/kke_examples.json`; open an example there to read it, run it, or copy it into your game.

41 examples call 101 of the engine's 562 Lua functions, from 26 of its 51 tables. Every function's own example, one or two lines, is in the [Lua API reference](reference/lua-api.md) and in the editor's tooltips.

This page is made by `tools/api_index/examples_index.py`; CI fails when it is out of date.
Don't edit it by hand: change the recipe's opening comment instead.

## First steps

Taught in [First steps](cookbook/first-steps.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [hello.lua](cookbook/recipes/hello.lua) | Your first script | first steps | `physics.box` |
| [pyramid.lua](cookbook/recipes/pyramid.lua) | Loops inside loops build a pyramid of crates, and G rebuilds it after you've knocked it down | first steps | `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove` |
| [rain.lua](cookbook/recipes/rain.lua) | A timer drops a ball every fifth of a second, somewhere random, and the oldest ones go so there are never more than 60 | first steps | `physics.remove`, `physics.sphere`, `timer.Create`, `timer.Remove`, `timer.Simple` |

## Input

Taught in [Input](cookbook/input.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [prompts.lua](cookbook/recipes/prompts.lua) | Show the player which button to press, as a picture of that button on the device they are using right now: a key on the keyboard, A on an Xbox pad, Cross on a PlayStation pad, a tap on a touch screen | intermediate | `hook.Add`, `input.define`, `input.glyph`, `input.pressed`, `input.promptText`, `input.style` ... |
| [settings_menu.lua](cookbook/recipes/settings_menu.lua) | Your game's own rows in the shared Settings menu | intermediate | `hook.Add`, `input.define`, `input.pressed`, `kke.log`, `light.point`, `light.set` ... |
| [throw.lua](cookbook/recipes/throw.lua) | Your own controls | first steps | `camera.forward`, `camera.position`, `hook.Add`, `input.define`, `input.held`, `physics.sphere` |
| [toggle.lua](cookbook/recipes/toggle.lua) | One key, two ways | first steps | `hook.Add`, `input.define`, `input.held`, `input.pressed`, `physics.remove`, `physics.sphere` |

## Moving things

Taught in [Moving things](cookbook/moving.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [guard_states.lua](cookbook/recipes/guard_states.lua) | The patrol guard grown into a state machine | intermediate | `fsm.condition`, `fsm.create`, `fsm.define`, `fsm.send`, `hook.Add`, `physics.box` ... |
| [launch_pad.lua](cookbook/recipes/launch_pad.lua) | Anything that lands on the pad is fired into the air | intermediate | `hook.Add`, `physics.box`, `physics.remove`, `physics.sphere`, `physics.velocity`, `timer.Create` ... |
| [patrol.lua](cookbook/recipes/patrol.lua) | A guard that walks between waypoints, waits at each, and turns back | first steps | `hook.Add`, `physics.box`, `physics.position`, `physics.setVelocity`, `physics.velocity` |
| [pet.lua](cookbook/recipes/pet.lua) | A ball that follows you around like a pet | first steps | `hook.Add`, `physics.position`, `physics.remove`, `physics.setVelocity`, `physics.sphere`, `physics.velocity` |
| [roll_ball.lua](cookbook/recipes/roll_ball.lua) | A ball you steer with the arrow keys, relative to where the camera looks, and hop with Right Ctrl | intermediate | `camera.forward`, `hook.Add`, `input.define`, `input.held`, `input.pressed`, `physics.position` ... |

## Cameras

Taught in [Cameras](cookbook/cameras.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [cutscene.lua](cookbook/recipes/cutscene.lua) | A fly-around of a crate tower that ends on a close-up and holds it | intermediate | `camera.directing`, `camera.path`, `camera.release`, `hook.Add`, `input.define`, `input.pressed` ... |

## Gameplay

Taught in [Gameplay](cookbook/gameplay.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [bounce.lua](cookbook/recipes/bounce.lua) | What the physics settings do, side by side | intermediate | `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove`, `physics.setVelocity` ... |
| [effects.lua](cookbook/recipes/effects.lua) | Particle effects by name | intermediate | `fx.define`, `fx.move`, `fx.play`, `fx.start`, `fx.wind`, `hook.Add` ... |
| [explosion.lua](cookbook/recipes/explosion.lua) | Press B to blow up the heap | intermediate | `audio.impact`, `camera.shake`, `hook.Add`, `input.define`, `input.pressed`, `physics.box` ... |
| [instant_bounce.lua](cookbook/recipes/instant_bounce.lua) | Instant bounce: a room lit only by light bouncing in through its door and off its walls, with a lamp that switches on and off and walks along the room, and the sun going round fast | intermediate | `camera.hold`, `clock.start`, `hook.Add`, `kke.log`, `kke.time`, `light.move` ... |
| [lamps.lua](cookbook/recipes/lamps.lua) | Eight coloured point lights in a ring plus one warm lamp above a pillar, with smooth range falloff and optional shadows | intermediate | `hook.Add`, `input.define`, `input.pressed`, `kke.log`, `kke.time`, `light.move` ... |
| [living_sky.lua](cookbook/recipes/living_sky.lua) | A living sky: twinkling stars, the Milky Way, shooting stars, and clouds that change shape, take the sun's and the moon's light and drop shadows that drift over the ground | intermediate | `camera.hold`, `clock.pause`, `clock.set`, `clock.start`, `hook.Add`, `kke.log` ... |
| [natural_light.lua](cookbook/recipes/natural_light.lua) | Natural light, every way the engine lights a scene, on one courtyard under a living sky: the sun by day and the moon by night, with volumetric clouds drifting over (their shadows dim the direct light and, through each probe's sun share, the bounce light too) | intermediate | `camera.hold`, `clock.pause`, `clock.set`, `clock.start`, `hook.Add`, `kke.log` ... |
| [rays.lua](cookbook/recipes/rays.lua) | ENG-F86: sun and moon shadows, shadow map against ray query against our software rays, on one scene | intermediate | `camera.hold`, `clock.pause`, `clock.set`, `clock.start`, `hook.Add`, `kke.log` ... |
| [round.lua](cookbook/recipes/round.lua) | A whole game round | intermediate | `hook.Add`, `physics.box`, `physics.position`, `physics.remove`, `store.load`, `store.save` ... |
| [shading_rate.lua](cookbook/recipes/shading_rate.lua) | ENG-F06: variable-rate shading, each mode in turn on one scene, with what it saves | intermediate | `camera.hold`, `clock.pause`, `clock.start`, `hook.Add`, `kke.log`, `kke.time` ... |
| [shooter.lua](cookbook/recipes/shooter.lua) | Click to shoot where the camera looks | intermediate | `camera.forward`, `camera.position`, `hook.Add`, `input.pressed`, `physics.box`, `physics.raycast` ... |
| [zone_door.lua](cookbook/recipes/zone_door.lua) | A trigger zone | first steps | `hook.Add`, `physics.box`, `physics.remove`, `timer.Create`, `timer.Remove` |

## Algorithms

Taught in [Algorithms](cookbook/algorithms.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [astar.lua](cookbook/recipes/astar.lua) | A chaser that finds its way to you around walls with A* (A-star), the path-finding most games use | intermediate | `hook.Add`, `physics.box`, `physics.position`, `physics.remove`, `physics.setVelocity`, `physics.sphere` ... |
| [flocking.lua](cookbook/recipes/flocking.lua) | Boids | intermediate | `hook.Add`, `physics.position`, `physics.setVelocity`, `physics.sphere`, `physics.velocity` |
| [maze.lua](cookbook/recipes/maze.lua) | A new maze every time you press M | intermediate | `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove` |
| [terrain.lua](cookbook/recipes/terrain.lua) | Hills from noise | intermediate | `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove` |
| [valley.lua](cookbook/recipes/valley.lua) | An open valley with the engine's terrain and a day going by in a minute | intermediate | `clock.start`, `clock.time`, `hook.Add`, `input.define`, `input.pressed`, `terrain.create` ... |

## Animation and IK

Taught in [Animation and IK](cookbook/animation.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [anim_player.lua](cookbook/recipes/anim_player.lua) | Animation played straight from a script (docs/ANIMATION_PLAYER.md) | intermediate | `anim.event`, `anim.layer`, `anim.mixer`, `anim.play`, `anim.set`, `anim.stop` ... |
| [caterpillar.lua](cookbook/recipes/caterpillar.lua) | Procedural animation with no animation at all | first steps | `hook.Add`, `physics.position`, `physics.setVelocity`, `physics.sphere` |
| [ik_arm.lua](cookbook/recipes/ik_arm.lua) | Two-bone inverse kinematics, worked out in Lua so you can see the maths | intermediate | `hook.Add`, `physics.position`, `physics.setVelocity`, `physics.sphere` |

## Physics

Taught in [Physics](cookbook/physics.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [collapse.lua](cookbook/recipes/collapse.lua) | Buildings that carry their own weight | intermediate | `breakable.blast`, `breakable.pieces`, `breakable.stress`, `breakable.structure`, `breakable.sturdiness`, `hook.Add` ... |
| [glass.lua](cookbook/recipes/glass.lua) | Things that really break (FEMFX) | intermediate | `breakable.ball`, `breakable.box`, `breakable.pieces`, `camera.forward`, `camera.position`, `hook.Add` ... |
| [walls.lua](cookbook/recipes/walls.lua) | Invisible walls and glass | intermediate | `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.setVelocity`, `physics.showHidden` ... |

## Sound

Taught in [Sound](cookbook/audio.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [sounds.lua](cookbook/recipes/sounds.lua) | One crate of every sound material, dropped in a row | intermediate | `audio.impact`, `audio.materials`, `camera.forward`, `camera.position`, `hook.Add`, `input.define` ... |

## Multiplayer

Taught in [Multiplayer](cookbook/networking.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [scores.lua](cookbook/recipes/net_scores/scores.lua) | Every player's side (with the other `net_scores` scripts) | intermediate | `hook.Add`, `hook.Run`, `input.define`, `input.pressed`, `net.playerId`, `net.role` ... |
| [sv_scores.lua](cookbook/recipes/net_scores/sv_scores.lua) | The scoreboard's truth (with the other `net_scores` scripts) | first steps | `hook.Add`, `hook.Run`, `kke.time`, `net.connected`, `net.send` |

## Play to make

Taught in [Play to make](cookbook/play-to-make.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [bat.lua](cookbook/recipes/play/bat.lua) | What the bat's node graph says, written as Lua (with the other `play` scripts) | first steps | `hook.Add`, `play.ragdoll`, `play.sound` |
| [ouch.lua](cookbook/recipes/play/ouch.lua) | The Lua level of play-to-make, on the same blocks as the pictures and the node graph (with the other `play` scripts) | intermediate | `hook.Add`, `play.addScore`, `play.isDown`, `play.ragdoll`, `play.say`, `play.sound` ... |

## By table

Which examples use each part of the engine. A table with no example yet is listed too,
so the gaps are plain to see.

| Table | Examples |
|---|---|
| `Vec` | none yet: see its functions in the Lua API reference |
| `accessibility` | none yet: see its functions in the Lua API reference |
| `ai` | none yet: see its functions in the Lua API reference |
| `anim` | [anim_player.lua](cookbook/recipes/anim_player.lua) |
| `audio` | [explosion.lua](cookbook/recipes/explosion.lua), [sounds.lua](cookbook/recipes/sounds.lua) |
| `breakable` | [collapse.lua](cookbook/recipes/collapse.lua), [glass.lua](cookbook/recipes/glass.lua) |
| `bt` | none yet: see its functions in the Lua API reference |
| `camera` | [throw.lua](cookbook/recipes/throw.lua), [roll_ball.lua](cookbook/recipes/roll_ball.lua), [cutscene.lua](cookbook/recipes/cutscene.lua), [explosion.lua](cookbook/recipes/explosion.lua), [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua) ... |
| `clock` | [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua), [shading_rate.lua](cookbook/recipes/shading_rate.lua), [valley.lua](cookbook/recipes/valley.lua) |
| `crowd` | none yet: see its functions in the Lua API reference |
| `decal` | none yet: see its functions in the Lua API reference |
| `editor` | none yet: see its functions in the Lua API reference |
| `face` | none yet: see its functions in the Lua API reference |
| `fsm` | [guard_states.lua](cookbook/recipes/guard_states.lua) |
| `fx` | [effects.lua](cookbook/recipes/effects.lua) |
| `hook` | [pyramid.lua](cookbook/recipes/pyramid.lua), [prompts.lua](cookbook/recipes/prompts.lua), [settings_menu.lua](cookbook/recipes/settings_menu.lua), [throw.lua](cookbook/recipes/throw.lua), [toggle.lua](cookbook/recipes/toggle.lua), [guard_states.lua](cookbook/recipes/guard_states.lua), [launch_pad.lua](cookbook/recipes/launch_pad.lua), [patrol.lua](cookbook/recipes/patrol.lua) ... |
| `input` | [pyramid.lua](cookbook/recipes/pyramid.lua), [prompts.lua](cookbook/recipes/prompts.lua), [settings_menu.lua](cookbook/recipes/settings_menu.lua), [throw.lua](cookbook/recipes/throw.lua), [toggle.lua](cookbook/recipes/toggle.lua), [roll_ball.lua](cookbook/recipes/roll_ball.lua), [cutscene.lua](cookbook/recipes/cutscene.lua), [bounce.lua](cookbook/recipes/bounce.lua) ... |
| `kke` | [settings_menu.lua](cookbook/recipes/settings_menu.lua), [cutscene.lua](cookbook/recipes/cutscene.lua), [effects.lua](cookbook/recipes/effects.lua), [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [lamps.lua](cookbook/recipes/lamps.lua), [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua) ... |
| `light` | [settings_menu.lua](cookbook/recipes/settings_menu.lua), [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [lamps.lua](cookbook/recipes/lamps.lua) |
| `loc` | none yet: see its functions in the Lua API reference |
| `models` | [rays.lua](cookbook/recipes/rays.lua), [anim_player.lua](cookbook/recipes/anim_player.lua) |
| `mood` | none yet: see its functions in the Lua API reference |
| `music` | none yet: see its functions in the Lua API reference |
| `nav` | none yet: see its functions in the Lua API reference |
| `net` | [scores.lua](cookbook/recipes/net_scores/scores.lua), [sv_scores.lua](cookbook/recipes/net_scores/sv_scores.lua) |
| `order` | none yet: see its functions in the Lua API reference |
| `physics` | [hello.lua](cookbook/recipes/hello.lua), [pyramid.lua](cookbook/recipes/pyramid.lua), [rain.lua](cookbook/recipes/rain.lua), [settings_menu.lua](cookbook/recipes/settings_menu.lua), [throw.lua](cookbook/recipes/throw.lua), [toggle.lua](cookbook/recipes/toggle.lua), [guard_states.lua](cookbook/recipes/guard_states.lua), [launch_pad.lua](cookbook/recipes/launch_pad.lua) ... |
| `play` | [bat.lua](cookbook/recipes/play/bat.lua), [ouch.lua](cookbook/recipes/play/ouch.lua) |
| `portal` | none yet: see its functions in the Lua API reference |
| `probes` | [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [natural_light.lua](cookbook/recipes/natural_light.lua) |
| `profile` | [shading_rate.lua](cookbook/recipes/shading_rate.lua) |
| `rays` | [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua) |
| `replay` | none yet: see its functions in the Lua API reference |
| `rules` | none yet: see its functions in the Lua API reference |
| `saves` | none yet: see its functions in the Lua API reference |
| `scene` | none yet: see its functions in the Lua API reference |
| `server` | none yet: see its functions in the Lua API reference |
| `settings` | [settings_menu.lua](cookbook/recipes/settings_menu.lua) |
| `shading` | [shading_rate.lua](cookbook/recipes/shading_rate.lua) |
| `sky` | [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua) |
| `store` | [round.lua](cookbook/recipes/round.lua) |
| `subtitles` | none yet: see its functions in the Lua API reference |
| `terrain` | [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua), [shading_rate.lua](cookbook/recipes/shading_rate.lua), [valley.lua](cookbook/recipes/valley.lua) |
| `timeline` | none yet: see its functions in the Lua API reference |
| `timer` | [rain.lua](cookbook/recipes/rain.lua), [launch_pad.lua](cookbook/recipes/launch_pad.lua), [explosion.lua](cookbook/recipes/explosion.lua), [shooter.lua](cookbook/recipes/shooter.lua), [zone_door.lua](cookbook/recipes/zone_door.lua), [astar.lua](cookbook/recipes/astar.lua), [ouch.lua](cookbook/recipes/play/ouch.lua) |
| `twod` | none yet: see its functions in the Lua API reference |
| `ui` | [prompts.lua](cookbook/recipes/prompts.lua), [round.lua](cookbook/recipes/round.lua), [scores.lua](cookbook/recipes/net_scores/scores.lua) |
| `water` | none yet: see its functions in the Lua API reference |
| `weather` | [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua) |
| `window` | none yet: see its functions in the Lua API reference |
| `world` | none yet: see its functions in the Lua API reference |

## In the editor

`api/kke_examples.json` holds, for each example: `id`, `file`, `title`, `summary`, `chapter`,
`page`, `picture`, `lines`, `level`, `functions`, `tables` and `hooks`. `byFunction` maps each
function (`physics.box`) to the examples that call it, so a tooltip can offer "see it in
maze.lua"; `tablesWithoutExamples` is the list of what still needs one.

