# Animation player: clips played from code

`kke::AnimPlayer` (`engine/include/kke/AnimPlayer.h`) plays a character's
clips straight from a script or from C++: no animation graph to build
first. When the jump starts, the game calls `anim.play(hero, "Jump_Start")`
and the player fades the jump in and everything else on that layer out.
Your game's own logic (a state machine, a behaviour tree, plain `if`s)
decides **what** plays; the player does **how**: fades, layers, bone
masks, mixers, events, root motion.

The design follows [Animancer](https://kybernetik.com.au/animancer/docs/)
(Kybernetik's Unity asset): the same ideas, written from its public
documentation for this engine. None of its code is used.

It is pure CPU and deterministic (no clocks, no randomness), so the same
calls give the same poses on every machine, in replays, in rollback and on
a server. Its output is the same `Pose` the older `kke::Animator` makes,
so the procedural layers in [PROCEDURAL_ANIMATION.md](PROCEDURAL_ANIMATION.md)
(foot placement, look-at, IK) run after it unchanged.

![Three mannequins: one runs and punches, one swings a sword, one flinches](cookbook/media/anim_player.jpg)

The recipe behind that picture: [anim_player.lua](cookbook/recipes/anim_player.lua).

## Words

| Word | Means |
|---|---|
| state | something that makes a pose: one clip, a mixer of states, or a custom source. Made the first time you play a clip; later plays reuse it. |
| weight | how much a state counts on its layer, 0 to 1. Fades move it. |
| layer | states blended together. Layer 0 is the whole body; higher layers go on top through a bone mask, replacing (override) or adding (additive). |
| normalized time | time ÷ length: 0 at the start, 1 at the end, 2.5 halfway through the third loop. Events use it. |
| mixer | a state made of other states, weighted by a number (linear), a point (2D), or by hand (manual). |

## In Lua

```lua
local man = models.load("assets/animations/UAL1_Standard.fbx")
local hero = models.spawn(man, { pos = Vec(0, 0, 0), yaw = 180 })

anim.play(hero, "Idle_Loop")                          -- no fade: the first pose
anim.play(hero, "Walk_Loop", 0.25)                    -- fade over 0.25 s
anim.play(hero, "Jump_Start", { fade = 0.1, mode = "fromStart", loop = false })
```

A clip is found by its name: the whole name, then the name after a
`Armature|` prefix, then the same ignoring case, then the first clip whose
name contains it (`"Walk"` finds `Walk_Loop`). `models.clips(model)` lists
them.

### Fades

`fade` is seconds. `mode` says how:

| mode | |
|---|---|
| `fixedSpeed` (default) | weights move at 1/fade per second, so a state already halfway in arrives in half the time |
| `fixedDuration` | every weight arrives in exactly `fade` seconds |
| `fromStart` | restart the clip; if it is still showing (weight over 0.1) a copy keeps fading out from where it was, so a second punch never pops. At most three copies. |
| `normalizedSpeed`, `normalizedDuration`, `normalizedFromStart` | the same, with `fade` a fraction of the clip's length |

`curve` shapes the fade: `linear` (default), `smooth`, `easeIn`, `easeOut`.
Other options: `layer`, `speed`, `loop`, `start` (normalized time to start
at; restarts like `fromStart`).

### Inertialization

A cross-fade plays both poses for the length of the fade and mixes them:
in the middle, arms swim through each other and the body is in neither
move. `inertialize = true` switches at once instead and lets the old
motion die out: on the switch the player measures how far, and how fast,
each bone was from the new pose, and adds that difference back on top,
shrinking it on a critically damped spring. The body keeps its momentum,
then settles into the new move, and only one pose is sampled.

```lua
anim.play(hero, "Idle_Loop", { inertialize = true })  -- this switch
anim.inertialize(hero, true, 0.1)                     -- every play() from now on; 0.1 s half-life
```

`halfLife` is how long the offset takes to halve: 0.08 to 0.15 s suits a
person (short is snappy, long a slow heavy settle). In transitions JSON
it is `"inertialize": true`; in C++ `AnimPlay::inertialize` and
`AnimPlayer::inertialization` (`byDefault`, `halfLife`). The code is
[kke/Inertialization.h](../engine/include/kke/Inertialization.h), learned
from David Bollo's GDC 2018 talk on Gears of War's transitions and Daniel
Holden's spring article (theorangeduck.com, 2021); no code from either.

### Layers and masks

```lua
anim.layer(hero, 1, { mask = { "spine_01" } })        -- the spine and everything above it
anim.play(hero, "Punch_Jab", { layer = 1, fade = 0.1, mode = "fromStart", loop = false })
anim.stop(hero, 1, 0.2)                               -- fade layer 1 out
anim.layer(hero, 2, { additive = true })              -- adds its change on top
anim.layer(hero, 1, { weight = 0.5, fade = 0.3 })     -- fade the layer itself
```

Mask bones are matched forgivingly (`"Spine_01"` finds `spine_01`); the
named bones and everything under them count. An additive layer adds what
each clip changes against its own first frame (`fromRest = true`: against
the rest pose), so a flinch or breathing clip works over any other clip.

### Mixers

```lua
anim.mixer(hero, "move", {
  kind = "linear", param = "speed",
  children = { { "Idle_Loop", 0 }, { "Walk_Loop", 1.4 }, { "Jog_Fwd_Loop", 3 }, { "Sprint_Loop", 6 } },
})
anim.play(hero, "move", 0.2)
anim.set(hero, "speed", 2.2)        -- at once
anim.set(hero, "speed", 2.2, 8)     -- eased toward it (8 per second)
```

| kind | children | parameter |
|---|---|---|
| `linear` | `{ "Clip", value }` | one number |
| `2d` | `{ "Clip", x, y }` | two numbers (`param` and `paramY`, default `param .. "Y"`); direction and speed (polar) |
| `cartesian` | `{ "Clip", x, y }` | the same, comparing x and y as they are |
| `manual` | `"Clip"` | none: `anim.weight(hero, "mixer", child, weight)` |

Children play at the mixer's normalized time, so a walk and a jog of
different lengths put their feet down together. A child can name another
mixer (mixers of mixers). The 2D weights are the engine's blend-space
weights (gradient band interpolation), the same as `kke::BlendSpace2D`.

### Events

```lua
anim.event(hero, "move", 0.25, "step")      -- a quarter through each cycle
anim.event(hero, "Jump_Land", "end", 0.8)   -- the "end" event at 0.8 instead of 1
hook.Add("AnimEvent", "steps", function(e)
  -- e.instance, e.clip (the state's name), e.name, e.state (id), e.isEnd
end)
```

An event fires when the state's normalized time passes it, once per pass
(a looping state every cycle). Every playing state also fires `"end"`
(`e.isEnd = true`) when it passes its end time (default 1), which is where
a one-shot hands over to the next clip. A state that is fading out stays
quiet.
A one-shot (`loop = false`) holds its last frame after its end, so on an
additive or upper-body layer play the next clip or fade the layer out
(`anim.stop(hero, 1, 0.25)`) from its `"end"` event; otherwise its last
pose stays on top (a flinch would leave the head bowed). `anim.time(hero, state, t)` jumps without firing what it skips;
`anim.time(hero, state, t, true)` fires them.

### Transitions as data

Fades, speeds and events can live in a JSON file a designer edits, with
fades for particular pairs (Animancer's transition library):

```json
{
  "transitions": [
    {"name": "idle", "clip": "Idle_Loop", "fade": 0.4},
    {"name": "jump", "clip": "Jump_Start", "fade": 0.1, "mode": "fromStart", "loop": false,
     "events": [{"at": 0.4, "name": "takeoff"}], "end": 0.9}
  ],
  "fades": [
    {"from": "run", "to": "jump", "fade": 0.05},
    {"from": "*", "to": "idle", "fade": 0.3}
  ]
}
```

```lua
assert(anim.transitions(hero, "anims/hero.json"))   -- a file in the game's folder, or the JSON text
anim.play(hero, "jump")                              -- uses its fade, unless a "fades" rule matches
```

The most specific rule wins (the exact pair, then `"*"` to it, then it to
`"*"`). Unknown fields are errors, so a typo shows at once.

### Root motion

```lua
anim.extractRootMotion(man)               -- once per model: clips now play in place
local step = anim.rootMotion(hero)        -- each frame: how far the clips moved it, in the world
```

The base layer's states blend their travel by weight, mixers included.

### Feet above the floor

A blend of two clips can do what neither clip does: halfway between a jog and a sprint, or in the tenth of a second
after an inertialized switch, a bent leg can put the toes 2 to 15 cm under the ground. So after the player poses a
character, the engine raises the hips just enough that neither ankle goes lower than the model's clips ever put it,
and neither ball lower than where most of them put it on the ground (task 46d-e, `kke/FootFloor.h`, the body rule "no
clipping"). Clips that don't stand on the floor are found by themselves (their feet go more than 5 cm under where the
others' do: swimming, a jump's loop in the air) and while one plays the floor is left alone. It walks only the bones
from the root to the feet, about ten a character: a thousand characters cost about 7 ms in a Debug build, far less in
Release. A character that hangs from a ledge or places its own feet on uneven ground turns it off:

```lua
anim.feetAboveFloor(climber, false)   -- in C++: models.setFeetAboveFloor(id, false); models.floorLift(id) says how far
```

### Asking

`anim.state(hero, "move")` gives `{id, key, time, normalized, length,
weight, target, speed, loop, playing, finished, layer}`.
`anim.speed(hero, state, 0)` pauses one state; `anim.layer(hero, n)`
gives `{weight, additive, current}`; `anim.get(hero, "speed")` a parameter.

## Retargeting: one clip library, any rig

Every skeleton is matched through one shared humanoid skeleton: the
UE-mannequin bone names `canonicalBoneName` gives (`pelvis`, `spine_01`,
`thigh_l`, `hand_r`, `index_02_l`...; `kke::isHumanBoneName`). Mixamo,
VRM/VRoid, MakeHuman, Synty (old and new), UAL and BVH motion capture
names all map onto it, and `PoseRetarget` handles rigs that rest in
different poses (A-pose vs T-pose) and point their bones differently.

```lua
local hero = models.load("characters/knight.glb")
local lib = models.load("assets/animations/UAL1_Standard.fbx")
local knight = models.spawn(hero, { pos = Vec(0, 0, 0) })
models.retarget(hero, lib)                -- every library clip, made for the knight's skeleton
anim.play(knight, "Sword_Attack", 0.1)    -- running players can play them at once
```

A rig whose names nothing recognises can be named by hand; ask which
bones aren't recognised first:

```lua
local names, unknown = models.boneNames(hero)          -- {file name = canonical}, {unrecognised}
models.boneNames(hero, { Hip_Ctrl = "pelvis", L_Leg_Up = "thigh_l" })
```

### Mirroring

```lua
models.mirror(man, "Armature|Punch_Cross", "Cross_Left")   -- a new clip, playable at once
```

![A right cross and its mirror image, side by side](cookbook/media/anim_mirror.jpg)

Each bone takes its partner's change from rest (thigh_l from thigh_r,
index_02_l from index_02_r), reflected through the character's middle
plane, so it works whatever way the rig's bone axes point as long as the
rest pose is symmetric. Spine and head mirror onto themselves; travel to
the side flips.

## In C++

```cpp
#include "kke/AnimPlayer.h"

kke::AnimPlayer* p = models->animPlayer(instance);   // ModelModule makes and runs it
p->play("Idle_Loop", 0.0f);

kke::AnimState* move = p->linearMixer("move", {{"Idle_Loop", 0}, {"Walk_Loop", 1.4f}, {"Jog_Fwd_Loop", 3}});
move->bindParameter("speed");
p->play(*move, 0.2f);
p->smoothParameter("speed", 2.0f);

kke::AnimPlay punch;
punch.layer = 1;
punch.fade = 0.1f;
punch.mode = kke::FadeMode::FromStart;
punch.loop = false;
p->layer(1).mask = kke::boneMask(model, {"spine_01"});
kke::AnimState* s = p->play("Punch_Jab", punch);
s->onEnd = [&](kke::AnimState&) { p->stop(1, 0.2f); };
```

Without ModelModule (a server, a test), make it on an `AnimationSet` and
call `update(dt)`; `pose()` is the result (`poseToLocals` for bone
matrices). Callbacks (`onEvent`, `onEnd`) run at the end of `update()`, so
a callback that plays something takes effect on the next one.
`customState(key, fn)` plays any pose source as a state: a whole
`kke::Animator`, procedural motion, a ragdoll pose; it fades and layers
like a clip (Animancer's "controller state").

`ModelModule::playAnimation` and `models.play` still play one clip the old
way; calling them hands the instance back from its player.

### Clip edits (the editor's clip viewer)

A trim, bone fixes and held joint limits made in the editor's clip viewer
(docs/EDITOR.md "The clip viewer") are kept in `editor_animation.json` next
to the scripts and laid over the clips when the set samples them
(`kke/AnimEdits.h`); the clip files never change. `ModelModule`'s sets get
them by themselves. A player a game owns gets them when the game names it
with its set and the skeleton the set was made from:

```cpp
m_watch.watch("Player", *m_player, m_instance, m_set.get(), &m_rig); // kke/LiveWatch.h
```

The edits apply live as they change in the editor; clip states take a
trimmed length at once (`AnimPlayer::refreshClipLengths`).

## Compared with Animancer

| Animancer | Here |
|---|---|
| `Play(clip)`, states made on demand, keys | `play(name)`, `clipState(clip, key)`, `find(key)` |
| Fade modes, FromStart copies (threshold 0.1, max 3), custom easing | `FadeMode`, the same numbers, `FadeCurve` |
| Layers: weight, AvatarMask, additive | `AnimLayer`: weight + fade, `mask` (per bone 0..1), `additive`, `additiveFromRest` |
| Linear / Cartesian / Directional / Manual mixers, nesting, synchronisation | the same four, nestable, per-child sync |
| Parameters, smoothed parameters | `setParameter`, `smoothParameter`, `bindParameter` |
| Events, end events, RaiseEventsDuringFadeOut, Time vs MoveTime | the same rules (`eventsWhileFadingOut`, `setTime` / `moveTime`) |
| Transitions, transition libraries | `AnimTransition` + `AnimFadeRule`, JSON |
| Controller states | `customState` |
| Humanoid retargeting, mirroring | the canonical skeleton + `PoseRetarget`, `mirrorAnimation` |

Not here yet: per-bone fades on weighted mask layers (masks are fixed,
the layer weight fades), inertialization, the editor's view of a player.
Unit tests: `tests/test_anim_player.cpp`, `tests/test_anim_rig.cpp`
(`AnimMirror.*`).
