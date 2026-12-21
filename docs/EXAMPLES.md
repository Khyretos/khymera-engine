# Examples

Every example that comes with the engine, by chapter and by what it uses. Each one is a
small, complete script that runs in the starter game: save it into the game's `scripts/`
folder and it starts at once. The editor's Examples page shows the same list, from
`engine/api/khy_examples.json`; open an example there to read it, run it, or copy it into your game.

75 examples call 276 of the engine's 1341 Lua functions, from 62 of its 112 tables. Every function's own example, one or two lines, is in the [Lua API reference](reference/lua-api.md) and in the editor's tooltips.

This page is made by `tools/api_index/examples_index.py`; CI fails when it is out of date.
Don't edit it by hand: change the recipe's opening comment instead.

## First steps

Taught in [First steps](cookbook/first-steps.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [hello.lua](cookbook/recipes/hello.lua) | Your first script | first steps | `Vec`, `physics.box` |
| [pyramid.lua](cookbook/recipes/pyramid.lua) | Loops inside loops build a pyramid of crates, and G rebuilds it after you've knocked it down | first steps | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove` |
| [rain.lua](cookbook/recipes/rain.lua) | A timer drops a ball every fifth of a second, somewhere random, and the oldest ones go so there are never more than 60 | first steps | `Vec`, `physics.remove`, `physics.sphere`, `timer.Create`, `timer.Remove`, `timer.Simple` |

## Input

Taught in [Input](cookbook/input.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [prompts.lua](cookbook/recipes/prompts.lua) | Show the player which button to press, as a picture of that button on the device they are using right now: a key on the keyboard, A on an Xbox pad, Cross on a PlayStation pad, a tap on a touch screen | intermediate | `hook.Add`, `input.define`, `input.glyph`, `input.pressed`, `input.promptText`, `input.style` ... |
| [settings_menu.lua](cookbook/recipes/settings_menu.lua) | Your game's own rows in the shared Settings menu | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `khy.log`, `light.point` ... |
| [throw.lua](cookbook/recipes/throw.lua) | Your own controls | intermediate | `Vec`, `camera.forward`, `camera.position`, `hook.Add`, `input.define`, `input.held` ... |
| [toggle.lua](cookbook/recipes/toggle.lua) | One key, two ways | intermediate | `Vec`, `hook.Add`, `input.define`, `input.held`, `input.pressed`, `physics.remove` ... |

## Moving things

Taught in [Moving things](cookbook/moving.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [guard_states.lua](cookbook/recipes/guard_states.lua) | The patrol guard grown into a state machine | intermediate | `Vec`, `fsm.condition`, `fsm.create`, `fsm.define`, `fsm.send`, `hook.Add` ... |
| [launch_pad.lua](cookbook/recipes/launch_pad.lua) | Anything that lands on the pad is fired into the air | intermediate | `Vec`, `hook.Add`, `physics.box`, `physics.remove`, `physics.sphere`, `physics.velocity` ... |
| [patrol.lua](cookbook/recipes/patrol.lua) | A guard that walks between waypoints, waits at each, and turns back | first steps | `Vec`, `hook.Add`, `physics.box`, `physics.position`, `physics.setVelocity`, `physics.velocity` |
| [pet.lua](cookbook/recipes/pet.lua) | A ball that follows you around like a pet | intermediate | `Vec`, `hook.Add`, `physics.position`, `physics.remove`, `physics.setVelocity`, `physics.sphere` ... |
| [roll_ball.lua](cookbook/recipes/roll_ball.lua) | A ball you steer with the arrow keys, relative to where the camera looks, and hop with Right Ctrl | intermediate | `Vec`, `camera.forward`, `hook.Add`, `input.define`, `input.held`, `input.pressed` ... |

## Cameras

Taught in [Cameras](cookbook/cameras.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [cutscene.lua](cookbook/recipes/cutscene.lua) | A fly-around of a crate tower that ends on a close-up and holds it | intermediate | `Vec`, `camera.directing`, `camera.path`, `camera.release`, `hook.Add`, `input.define` ... |

## Gameplay

Taught in [Gameplay](cookbook/gameplay.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [bounce.lua](cookbook/recipes/bounce.lua) | What the physics settings do, side by side | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove` ... |
| [effects.lua](cookbook/recipes/effects.lua) | Particle effects by name | intermediate | `Vec`, `fx.define`, `fx.move`, `fx.play`, `fx.start`, `fx.wind` ... |
| [explosion.lua](cookbook/recipes/explosion.lua) | Press B to blow up the heap | intermediate | `Vec`, `audio.impact`, `camera.shake`, `hook.Add`, `input.define`, `input.pressed` ... |
| [instant_bounce.lua](cookbook/recipes/instant_bounce.lua) | Instant bounce: a room lit only by light bouncing in through its door and off its walls, with a lamp that switches on and off and walks along the room, and the sun going round fast | intermediate | `Vec`, `camera.hold`, `clock.start`, `hook.Add`, `khy.log`, `khy.time` ... |
| [interaction_try.lua](cookbook/recipes/interaction_try.lua) | Try what the thing in front of you can do, in any game | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `interact.anims`, `interact.blow` ... |
| [lamps.lua](cookbook/recipes/lamps.lua) | Eight coloured point lights in a ring plus one warm lamp above a pillar, with smooth range falloff and optional shadows | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `khy.log`, `khy.time` ... |
| [level_play.lua](cookbook/recipes/level_play.lua) | Build a blockout level (made in the editor's Level panel, or imported from TrenchBroom) and walk around in it | intermediate | `Vec`, `blockout.boxes`, `blockout.problems`, `physics.box`, `physics.hull`, `player.teleport` |
| [levels_of_detail.lua](cookbook/recipes/levels_of_detail.lua) | A line of mannequins walking away from the camera, each farther than the one before | intermediate | `Vec`, `anim.play`, `hook.Add`, `input.define`, `input.pressed`, `models.autoLod` ... |
| [living_sky.lua](cookbook/recipes/living_sky.lua) | A living sky: twinkling stars, the Milky Way, shooting stars, and clouds that change shape, take the sun's and the moon's light and drop shadows that drift over the ground | intermediate | `Vec`, `camera.hold`, `clock.pause`, `clock.set`, `clock.start`, `hook.Add` ... |
| [mist.lua](cookbook/recipes/mist.lua) | Low mist that parts round you, swirls behind you when you run and closes again; balls thrown through it leave their own trails, a swing throws it aside, and a breeze rolls it along | intermediate | `Vec`, `camera.forward`, `camera.position`, `camera.target`, `hook.Add`, `input.define` ... |
| [natural_light.lua](cookbook/recipes/natural_light.lua) | Natural light, every way the engine lights a scene, on one courtyard under a living sky: the sun by day and the moon by night, with volumetric clouds drifting over (their shadows dim the direct light and, through each probe's sun share, the bounce light too) | intermediate | `Vec`, `camera.hold`, `clock.pause`, `clock.set`, `clock.start`, `hook.Add` ... |
| [parts_kinds.lua](cookbook/recipes/parts_kinds.lua) | Three kinds of object made from parts, with no new C++: a lamp (a transform and a light), a door (a trigger area, some state, and later flammable) and a barrel (a model and a body) | intermediate | `Vec`, `thing.add`, `thing.create`, `thing.get`, `thing.query`, `thing.register` ... |
| [rays.lua](cookbook/recipes/rays.lua) | ENG-F86: sun and moon shadows, shadow map against ray query against our software rays, on one scene | intermediate | `Vec`, `camera.hold`, `clock.pause`, `clock.set`, `clock.start`, `hook.Add` ... |
| [round.lua](cookbook/recipes/round.lua) | A whole game round | intermediate | `Vec`, `hook.Add`, `physics.box`, `physics.position`, `physics.remove`, `store.load` ... |
| [shading_rate.lua](cookbook/recipes/shading_rate.lua) | ENG-F06: variable-rate shading, each mode in turn on one scene, with what it saves | intermediate | `Vec`, `camera.hold`, `clock.pause`, `clock.start`, `hook.Add`, `khy.log` ... |
| [shooter.lua](cookbook/recipes/shooter.lua) | Click to shoot where the camera looks | intermediate | `Vec`, `camera.forward`, `camera.position`, `hook.Add`, `input.pressed`, `physics.box` ... |
| [wire_door.lua](cookbook/recipes/wire_door.lua) | A door wired to a button | intermediate | `Vec`, `physics.box`, `physics.remove`, `player.position`, `timer.Simple`, `wire.on` ... |
| [zone_door.lua](cookbook/recipes/zone_door.lua) | A trigger zone | intermediate | `Vec`, `physics.box`, `physics.remove`, `player.position`, `timer.Create`, `timer.Remove` ... |

## Algorithms

Taught in [Algorithms](cookbook/algorithms.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [astar.lua](cookbook/recipes/astar.lua) | A chaser that finds its way to you around walls with A* (A-star), the path-finding most games use | intermediate | `Vec`, `hook.Add`, `physics.box`, `physics.position`, `physics.remove`, `physics.setVelocity` ... |
| [compass.lua](cookbook/recipes/compass.lua) | A compass to a beacon, in vector maths | first steps | `Vec`, `camera.forward`, `light.point`, `player.position`, `timer.Create` |
| [flocking.lua](cookbook/recipes/flocking.lua) | Boids | intermediate | `Vec`, `hook.Add`, `physics.position`, `physics.setVelocity`, `physics.sphere`, `physics.velocity` ... |
| [maze.lua](cookbook/recipes/maze.lua) | A new maze every time you press M | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove` |
| [terrain.lua](cookbook/recipes/terrain.lua) | Hills from noise | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.remove` |
| [valley.lua](cookbook/recipes/valley.lua) | An open valley with the engine's terrain and a day going by in a minute | intermediate | `Vec`, `clock.start`, `clock.time`, `hook.Add`, `input.define`, `input.pressed` ... |

## Animation and IK

Taught in [Animation and IK](cookbook/animation.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [anim_player.lua](cookbook/recipes/anim_player.lua) | Animation played straight from a script (docs/ANIMATION_PLAYER.md) | intermediate | `Vec`, `anim.event`, `anim.layer`, `anim.mixer`, `anim.play`, `anim.set` ... |
| [caterpillar.lua](cookbook/recipes/caterpillar.lua) | Procedural animation with no animation at all | first steps | `Vec`, `hook.Add`, `physics.position`, `physics.setVelocity`, `physics.sphere` |
| [ik_arm.lua](cookbook/recipes/ik_arm.lua) | Two-bone inverse kinematics, worked out in Lua so you can see the maths | intermediate | `Vec`, `hook.Add`, `physics.position`, `physics.setVelocity`, `physics.sphere` |
| [motion_matching.lua](cookbook/recipes/motion_matching.lua) | Two mannequins follow the same plan, a speed that changes every 2.5 s, each round its own circle | intermediate | `Vec`, `anim.get`, `anim.match`, `anim.matchGoal`, `anim.matchInfo`, `anim.mixer` ... |

## Physics

Taught in [Physics](cookbook/physics.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [bullets.lua](cookbook/recipes/bullets.lua) | Bullets that go through what they hit by what it is made of (bullet.fire, docs/MATERIALS.md "bullet_limit") | intermediate | `Vec`, `bullet.fire`, `bullet.made`, `camera.forward`, `camera.position`, `hook.Add` ... |
| [collapse.lua](cookbook/recipes/collapse.lua) | Buildings that carry their own weight | intermediate | `Vec`, `breakable.blast`, `breakable.pieces`, `breakable.stress`, `breakable.structure`, `breakable.sturdiness` ... |
| [glass.lua](cookbook/recipes/glass.lua) | Things that really break (FEMFX) | intermediate | `Vec`, `breakable.ball`, `breakable.box`, `breakable.pieces`, `camera.forward`, `camera.position` ... |
| [walls.lua](cookbook/recipes/walls.lua) | Invisible walls and glass | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `physics.box`, `physics.setVelocity` ... |

## Sound

Taught in [Sound](cookbook/audio.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [score.lua](cookbook/recipes/score.lua) | Music that follows the game | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `light.point`, `music.bar` ... |
| [sounds.lua](cookbook/recipes/sounds.lua) | One crate of every sound material, dropped in a row | intermediate | `Vec`, `audio.impact`, `audio.materials`, `camera.forward`, `camera.position`, `hook.Add` ... |

## The world

Taught in [The world](cookbook/world.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [decals.lua](cookbook/recipes/decals.lua) | Marks on the ground and walls | intermediate | `Vec`, `camera.forward`, `camera.position`, `decal.place`, `decal.textures`, `hook.Add` ... |
| [endless_field.lua](cookbook/recipes/endless_field.lua) | A world bigger than you'd ever load at once | intermediate | `Vec`, `hook.Add`, `physics.box`, `physics.raycast`, `physics.remove`, `physics.sphere` ... |
| [languages.lua](cookbook/recipes/languages.lua) | Every word in the player's language | intermediate | `hook.Add`, `input.define`, `input.pressed`, `loc.language`, `loc.languages`, `loc.number` ... |
| [material_graph.lua](cookbook/recipes/material_graph.lua) | Three surfaces made from nodes (docs/MATERIAL_GRAPH.md), baked to texture maps and worn by a ball and a cube each: a brick wall, rusty steel and mossy stone | intermediate | `Vec`, `hook.Add`, `matgraph.bake`, `models.move`, `models.spawn` |
| [moods.lua](cookbook/recipes/moods.lua) | The whole look of the level in one word | first steps | `hook.Add`, `input.define`, `input.pressed`, `mood.current`, `mood.list`, `mood.set` |
| [pond.lua](cookbook/recipes/pond.lua) | A pond with waves, and crates that float in it | intermediate | `Vec`, `hook.Add`, `physics.box`, `physics.position`, `physics.setVelocity`, `physics.velocity` ... |
| [scenes.lua](cookbook/recipes/scenes.lua) | Whole levels from scene files | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `scene.list`, `scene.loadAsync` ... |
| [stroll.lua](cookbook/recipes/stroll.lua) | A little scene on a timeline | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `light.point`, `light.set` ... |
| [talking_head.lua](cookbook/recipes/talking_head.lua) | A character who talks to you | intermediate | `Vec`, `face.expression`, `face.expressions`, `face.say`, `hook.Add`, `input.define` ... |
| [window_light.lua](cookbook/recipes/window_light.lua) | A dark hut lit only through its window | first steps | `Vec`, `physics.box`, `portal.add`, `portal.leak` |

## People and creatures

Taught in [People and creatures](cookbook/ai.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [market.lua](cookbook/recipes/market.lua) | A busy market | intermediate | `Vec`, `crowd.add`, `crowd.arrived`, `crowd.go`, `hook.Add`, `models.clips` ... |
| [orders.lua](cookbook/recipes/orders.lua) | Tell a companion what to do | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `light.point`, `order.follow` ... |
| [sentry.lua](cookbook/recipes/sentry.lua) | A guard run by a behaviour tree | intermediate | `Vec`, `bt.create`, `bt.describe`, `bt.tick`, `crowd.add`, `crowd.arrived` ... |
| [villagers.lua](cookbook/recipes/villagers.lua) | People with minds of their own | intermediate | `Vec`, `ai.actor`, `ai.add`, `ai.anims`, `ai.follow`, `ai.free` ... |

## Game systems

Taught in [Game systems](cookbook/systems.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [accessibility.lua](cookbook/recipes/accessibility.lua) | A game that respects what the player turned on in Settings (LANGUAGE AND ACCESSIBILITY) | intermediate | `Vec`, `accessibility.announce`, `accessibility.colorBlind`, `accessibility.highContrast`, `accessibility.reduceMotion`, `accessibility.screenReader` ... |
| [editing.lua](cookbook/recipes/editing.lua) | Drive the live editor from a script, the same edits the inspector makes, with undo | intermediate | `Vec`, `editor.dirty`, `editor.light`, `editor.place`, `editor.redo`, `editor.save` ... |
| [kids_goal_menu.lua](cookbook/recipes/kids_goal_menu.lua) | A goal menu a child can drive with a gamepad alone | intermediate | `hook.Add`, `hook.Remove`, `input.define`, `input.pressed`, `kidsmenu.done`, `kidsmenu.input` ... |
| [replay.lua](cookbook/recipes/replay.lua) | A run the game can prove | intermediate | `Vec`, `hook.Add`, `hook.Remove`, `physics.box`, `player.position`, `replay.claim` ... |
| [rules.lua](cookbook/recipes/rules.lua) | Rules the game keeps, written as rules | intermediate | `Vec`, `hook.Add`, `physics.box`, `player.position`, `rules.add`, `rules.broken` ... |
| [saves.lua](cookbook/recipes/saves.lua) | Save the game and load it back | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `player.position`, `player.teleport` ... |
| [window.lua](cookbook/recipes/window.lua) | The game's window | first steps | `hook.Add`, `input.define`, `input.pressed`, `window.display`, `window.displays`, `window.fullscreen` |
| [wrap_engine_function.lua](cookbook/recipes/wrap_engine_function.lua) | Change what an engine function does for YOUR script only | first steps | `Vec` |

## 2D games

Taught in [2D games](cookbook/twod.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [tower.lua](cookbook/recipes/tower.lua) | A 2D game, drawn over everything else | intermediate | `Vec`, `hook.Add`, `input.define`, `input.pressed`, `timer.Create`, `twod.background` ... |

## Multiplayer

Taught in [Multiplayer](cookbook/networking.md).

| Example | What it shows | Level | Uses |
|---|---|---|---|
| [sv_arena.lua](cookbook/recipes/arena_server/sv_arena.lua) | A dedicated server's script (docs/SERVER_HOSTING.md) (with the other `arena_server` scripts) | intermediate | `hook.Add`, `khy.time`, `server.kick`, `server.name`, `server.say`, `server.score` ... |
| [scores.lua](cookbook/recipes/net_scores/scores.lua) | Every player's side (with the other `net_scores` scripts) | intermediate | `hook.Add`, `hook.Run`, `input.define`, `input.pressed`, `net.playerId`, `net.role` ... |
| [sv_scores.lua](cookbook/recipes/net_scores/sv_scores.lua) | The scoreboard's truth (with the other `net_scores` scripts) | first steps | `hook.Add`, `hook.Run`, `khy.time`, `net.connected`, `net.send` |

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
| `Vec` | [hello.lua](cookbook/recipes/hello.lua), [pyramid.lua](cookbook/recipes/pyramid.lua), [rain.lua](cookbook/recipes/rain.lua), [settings_menu.lua](cookbook/recipes/settings_menu.lua), [throw.lua](cookbook/recipes/throw.lua), [toggle.lua](cookbook/recipes/toggle.lua), [guard_states.lua](cookbook/recipes/guard_states.lua), [launch_pad.lua](cookbook/recipes/launch_pad.lua) ... |
| `accessibility` | [accessibility.lua](cookbook/recipes/accessibility.lua) |
| `ai` | [villagers.lua](cookbook/recipes/villagers.lua) |
| `anim` | [levels_of_detail.lua](cookbook/recipes/levels_of_detail.lua), [anim_player.lua](cookbook/recipes/anim_player.lua), [motion_matching.lua](cookbook/recipes/motion_matching.lua) |
| `asset` | none yet: see its functions in the Lua API reference |
| `audio` | [explosion.lua](cookbook/recipes/explosion.lua), [sounds.lua](cookbook/recipes/sounds.lua) |
| `blockout` | [level_play.lua](cookbook/recipes/level_play.lua) |
| `breakable` | [collapse.lua](cookbook/recipes/collapse.lua), [glass.lua](cookbook/recipes/glass.lua) |
| `bt` | [sentry.lua](cookbook/recipes/sentry.lua) |
| `bullet` | [bullets.lua](cookbook/recipes/bullets.lua) |
| `button` | none yet: see its functions in the Lua API reference |
| `callout` | none yet: see its functions in the Lua API reference |
| `camera` | [throw.lua](cookbook/recipes/throw.lua), [roll_ball.lua](cookbook/recipes/roll_ball.lua), [cutscene.lua](cookbook/recipes/cutscene.lua), [explosion.lua](cookbook/recipes/explosion.lua), [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [living_sky.lua](cookbook/recipes/living_sky.lua), [mist.lua](cookbook/recipes/mist.lua), [natural_light.lua](cookbook/recipes/natural_light.lua) ... |
| `carry` | none yet: see its functions in the Lua API reference |
| `cart` | none yet: see its functions in the Lua API reference |
| `cb` | none yet: see its functions in the Lua API reference |
| `cblobby` | none yet: see its functions in the Lua API reference |
| `cbnet` | none yet: see its functions in the Lua API reference |
| `cbplayers` | none yet: see its functions in the Lua API reference |
| `character` | none yet: see its functions in the Lua API reference |
| `charge` | none yet: see its functions in the Lua API reference |
| `city` | none yet: see its functions in the Lua API reference |
| `clock` | [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua), [shading_rate.lua](cookbook/recipes/shading_rate.lua), [valley.lua](cookbook/recipes/valley.lua) |
| `codeedit` | none yet: see its functions in the Lua API reference |
| `combat` | none yet: see its functions in the Lua API reference |
| `console` | none yet: see its functions in the Lua API reference |
| `controls` | none yet: see its functions in the Lua API reference |
| `coop` | none yet: see its functions in the Lua API reference |
| `crowd` | [market.lua](cookbook/recipes/market.lua), [sentry.lua](cookbook/recipes/sentry.lua) |
| `data` | none yet: see its functions in the Lua API reference |
| `decal` | [decals.lua](cookbook/recipes/decals.lua) |
| `dep` | none yet: see its functions in the Lua API reference |
| `door` | none yet: see its functions in the Lua API reference |
| `dormancy` | none yet: see its functions in the Lua API reference |
| `editor` | [editing.lua](cookbook/recipes/editing.lua) |
| `face` | [talking_head.lua](cookbook/recipes/talking_head.lua) |
| `fastener` | none yet: see its functions in the Lua API reference |
| `felling` | none yet: see its functions in the Lua API reference |
| `fsm` | [guard_states.lua](cookbook/recipes/guard_states.lua) |
| `fx` | [effects.lua](cookbook/recipes/effects.lua) |
| `gen` | none yet: see its functions in the Lua API reference |
| `graph` | none yet: see its functions in the Lua API reference |
| `hearing` | none yet: see its functions in the Lua API reference |
| `hook` | [pyramid.lua](cookbook/recipes/pyramid.lua), [prompts.lua](cookbook/recipes/prompts.lua), [settings_menu.lua](cookbook/recipes/settings_menu.lua), [throw.lua](cookbook/recipes/throw.lua), [toggle.lua](cookbook/recipes/toggle.lua), [guard_states.lua](cookbook/recipes/guard_states.lua), [launch_pad.lua](cookbook/recipes/launch_pad.lua), [patrol.lua](cookbook/recipes/patrol.lua) ... |
| `house` | none yet: see its functions in the Lua API reference |
| `impact` | none yet: see its functions in the Lua API reference |
| `input` | [pyramid.lua](cookbook/recipes/pyramid.lua), [prompts.lua](cookbook/recipes/prompts.lua), [settings_menu.lua](cookbook/recipes/settings_menu.lua), [throw.lua](cookbook/recipes/throw.lua), [toggle.lua](cookbook/recipes/toggle.lua), [roll_ball.lua](cookbook/recipes/roll_ball.lua), [cutscene.lua](cookbook/recipes/cutscene.lua), [bounce.lua](cookbook/recipes/bounce.lua) ... |
| `interact` | [interaction_try.lua](cookbook/recipes/interaction_try.lua) |
| `khy` | [settings_menu.lua](cookbook/recipes/settings_menu.lua), [cutscene.lua](cookbook/recipes/cutscene.lua), [effects.lua](cookbook/recipes/effects.lua), [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [lamps.lua](cookbook/recipes/lamps.lua), [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua) ... |
| `kidsmenu` | [kids_goal_menu.lua](cookbook/recipes/kids_goal_menu.lua) |
| `light` | [settings_menu.lua](cookbook/recipes/settings_menu.lua), [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [lamps.lua](cookbook/recipes/lamps.lua), [compass.lua](cookbook/recipes/compass.lua), [score.lua](cookbook/recipes/score.lua), [stroll.lua](cookbook/recipes/stroll.lua), [orders.lua](cookbook/recipes/orders.lua), [accessibility.lua](cookbook/recipes/accessibility.lua) ... |
| `loc` | [languages.lua](cookbook/recipes/languages.lua) |
| `materials` | none yet: see its functions in the Lua API reference |
| `matgraph` | [material_graph.lua](cookbook/recipes/material_graph.lua) |
| `mist` | [mist.lua](cookbook/recipes/mist.lua) |
| `models` | [levels_of_detail.lua](cookbook/recipes/levels_of_detail.lua), [rays.lua](cookbook/recipes/rays.lua), [anim_player.lua](cookbook/recipes/anim_player.lua), [motion_matching.lua](cookbook/recipes/motion_matching.lua), [material_graph.lua](cookbook/recipes/material_graph.lua), [stroll.lua](cookbook/recipes/stroll.lua), [talking_head.lua](cookbook/recipes/talking_head.lua), [market.lua](cookbook/recipes/market.lua) ... |
| `mood` | [mist.lua](cookbook/recipes/mist.lua), [moods.lua](cookbook/recipes/moods.lua) |
| `music` | [score.lua](cookbook/recipes/score.lua) |
| `nav` | [market.lua](cookbook/recipes/market.lua), [sentry.lua](cookbook/recipes/sentry.lua), [villagers.lua](cookbook/recipes/villagers.lua) |
| `net` | [scores.lua](cookbook/recipes/net_scores/scores.lua), [sv_scores.lua](cookbook/recipes/net_scores/sv_scores.lua) |
| `online` | none yet: see its functions in the Lua API reference |
| `order` | [orders.lua](cookbook/recipes/orders.lua) |
| `physics` | [hello.lua](cookbook/recipes/hello.lua), [pyramid.lua](cookbook/recipes/pyramid.lua), [rain.lua](cookbook/recipes/rain.lua), [settings_menu.lua](cookbook/recipes/settings_menu.lua), [throw.lua](cookbook/recipes/throw.lua), [toggle.lua](cookbook/recipes/toggle.lua), [guard_states.lua](cookbook/recipes/guard_states.lua), [launch_pad.lua](cookbook/recipes/launch_pad.lua) ... |
| `play` | [bat.lua](cookbook/recipes/play/bat.lua), [ouch.lua](cookbook/recipes/play/ouch.lua) |
| `player` | [guard_states.lua](cookbook/recipes/guard_states.lua), [pet.lua](cookbook/recipes/pet.lua), [interaction_try.lua](cookbook/recipes/interaction_try.lua), [level_play.lua](cookbook/recipes/level_play.lua), [mist.lua](cookbook/recipes/mist.lua), [wire_door.lua](cookbook/recipes/wire_door.lua), [zone_door.lua](cookbook/recipes/zone_door.lua), [astar.lua](cookbook/recipes/astar.lua) ... |
| `players` | none yet: see its functions in the Lua API reference |
| `portal` | [window_light.lua](cookbook/recipes/window_light.lua) |
| `prefab` | none yet: see its functions in the Lua API reference |
| `probes` | [instant_bounce.lua](cookbook/recipes/instant_bounce.lua), [natural_light.lua](cookbook/recipes/natural_light.lua) |
| `process` | [kids_goal_menu.lua](cookbook/recipes/kids_goal_menu.lua) |
| `profile` | [shading_rate.lua](cookbook/recipes/shading_rate.lua) |
| `ragdoll` | none yet: see its functions in the Lua API reference |
| `rays` | [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua) |
| `replay` | [replay.lua](cookbook/recipes/replay.lua) |
| `rooms` | none yet: see its functions in the Lua API reference |
| `rulebook` | none yet: see its functions in the Lua API reference |
| `rules` | [rules.lua](cookbook/recipes/rules.lua) |
| `saves` | [saves.lua](cookbook/recipes/saves.lua) |
| `scene` | [scenes.lua](cookbook/recipes/scenes.lua) |
| `server` | [sv_arena.lua](cookbook/recipes/arena_server/sv_arena.lua) |
| `settings` | [settings_menu.lua](cookbook/recipes/settings_menu.lua) |
| `shading` | [shading_rate.lua](cookbook/recipes/shading_rate.lua) |
| `shapes` | none yet: see its functions in the Lua API reference |
| `sight` | none yet: see its functions in the Lua API reference |
| `sign` | none yet: see its functions in the Lua API reference |
| `sky` | [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua) |
| `slots` | none yet: see its functions in the Lua API reference |
| `spline` | none yet: see its functions in the Lua API reference |
| `store` | [round.lua](cookbook/recipes/round.lua) |
| `subtitles` | [languages.lua](cookbook/recipes/languages.lua), [talking_head.lua](cookbook/recipes/talking_head.lua) |
| `surf` | none yet: see its functions in the Lua API reference |
| `teams` | none yet: see its functions in the Lua API reference |
| `terrain` | [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua), [rays.lua](cookbook/recipes/rays.lua), [shading_rate.lua](cookbook/recipes/shading_rate.lua), [valley.lua](cookbook/recipes/valley.lua) |
| `thing` | [parts_kinds.lua](cookbook/recipes/parts_kinds.lua) |
| `timeline` | [stroll.lua](cookbook/recipes/stroll.lua) |
| `timer` | [rain.lua](cookbook/recipes/rain.lua), [launch_pad.lua](cookbook/recipes/launch_pad.lua), [explosion.lua](cookbook/recipes/explosion.lua), [mist.lua](cookbook/recipes/mist.lua), [shooter.lua](cookbook/recipes/shooter.lua), [wire_door.lua](cookbook/recipes/wire_door.lua), [zone_door.lua](cookbook/recipes/zone_door.lua), [astar.lua](cookbook/recipes/astar.lua) ... |
| `tune` | none yet: see its functions in the Lua API reference |
| `twod` | [tower.lua](cookbook/recipes/tower.lua) |
| `ui` | [prompts.lua](cookbook/recipes/prompts.lua), [round.lua](cookbook/recipes/round.lua), [motion_matching.lua](cookbook/recipes/motion_matching.lua), [kids_goal_menu.lua](cookbook/recipes/kids_goal_menu.lua), [scores.lua](cookbook/recipes/net_scores/scores.lua) |
| `vehicle` | none yet: see its functions in the Lua API reference |
| `video` | none yet: see its functions in the Lua API reference |
| `view` | none yet: see its functions in the Lua API reference |
| `vkeyboard` | none yet: see its functions in the Lua API reference |
| `voxel` | none yet: see its functions in the Lua API reference |
| `vpad` | none yet: see its functions in the Lua API reference |
| `water` | [pond.lua](cookbook/recipes/pond.lua) |
| `weather` | [living_sky.lua](cookbook/recipes/living_sky.lua), [natural_light.lua](cookbook/recipes/natural_light.lua) |
| `wfc` | none yet: see its functions in the Lua API reference |
| `window` | [window.lua](cookbook/recipes/window.lua) |
| `wire` | [wire_door.lua](cookbook/recipes/wire_door.lua) |
| `world` | [endless_field.lua](cookbook/recipes/endless_field.lua) |
| `zone` | [wire_door.lua](cookbook/recipes/wire_door.lua), [zone_door.lua](cookbook/recipes/zone_door.lua) |

## In the editor

`engine/api/khy_examples.json` holds, for each example: `id`, `file`, `title`, `summary`, `chapter`,
`page`, `picture`, `lines`, `level`, `functions`, `tables` and `hooks`. `byFunction` maps each
function (`physics.box`) to the examples that call it, so a tooltip can offer "see it in
maze.lua"; `tablesWithoutExamples` is the list of what still needs one.

