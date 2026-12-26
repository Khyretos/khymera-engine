# combat

Melee fighters - weapons with combo tables, directional swings and guards, feints, parries, builds.

Melee combat (khy/Combat.h, khy/Moveset.h, docs/COMBAT.md, task 175). A fighter has a weapon (a
combo table in assets/combat/<name>.combo.json or the game's combat/ folder), a build (light,
medium, heavy: speed against power) and a hand. Each frame the script places every fighter from
its body, presses light or heavy from a side, raises the guard to a side, and calls combat.step:
it starts buffered moves, follows the combo table (light x3, heavy x2, mixes), resolves the swings
and returns what landed. combat.started tells which clip to play (mirrored for the other side or
a left hand) and how fast. Weight means intention, not slowness: a wind-up can be feinted, the
active part is committed, a chained recovery is short. Fighters belong to the script that added them.


## combat.add(options) -> id

A new fighter with a weapon, a build and a hand.

build is light (60 kg, quick, hits softer), medium, heavy (95 kg, slow, hits hard, hard to move)
or {mass, strength, agility}. directional = true (default) makes blocks hold only the guarded
side. parryReturn is how much of a parried swing's momentum goes back at the attacker (1.5).

- `options` (table): {team = 0, weapon = "sword_shield", build = "medium", hand = "right"|"left", directional = true, health = 100, parryReturn = 1.5, pos, facing}
- returns `id` (integer): The fighter

```lua
local hero = combat.add({ team = 0, weapon = "sword_shield", build = "light", pos = Vec(0, 0, 0) })
local brute = combat.add({ team = 1, weapon = "hammer", build = "heavy", pos = Vec(0, 0, -2), facing = Vec(0, 0, 1) })
```

## combat.approach(id, dt) -> step

How the body turns and steps to the chosen enemy this frame, within its limits.

Returns velocity (m/s, move the body by it), facing (a Vec to face), yaw (degrees), distance, reaches (within
reach) and arrived (within stopDistance). The turn is at most turnRate and the step at most stepSpeed: an enemy
out of reach is only faced, and the step never goes past stopDistance. Nothing is moved: the game moves its body.
nil when no enemy is chosen (combat.pickTarget or combat.lock first).

- `id` (integer): The fighter
- `dt` (number): Seconds this frame (above 0, at most 1)
- returns `step` (table): velocity, facing, yaw, distance, reaches, arrived; nil without an enemy

```lua
local s = combat.approach(hero, dt)
if s and not s.arrived then models.move(heroBody, heroPos + s.velocity * dt) end
```

## combat.block(id, on, side?)

Raises or lowers the guard, to a side.

Raised just before a blow lands (the weapon's parry window, 0.18 s for a sword) it parries.
- `id` (integer): The fighter
- `on` (boolean): Guard up
- `side` (string, optional): left, right or top, as the blocker sees it

```lua
combat.block(hero, input.held("block"), "left")
```

## combat.body(id, body, options?) -> boxes

The fighter's hurt boxes ride its model's bones, so a hit lands where the blade touches.

The model's body is fitted once (head, chest, belly, arms, legs: the duel's exact hitboxes) and
every combat.step places the capsules on the bones as posed, so only a blade that touches the body
hits, and the hit says the zone. nil takes them off (the plain capsule again). With wounds = true a blade's
edge cuts the neck and the limbs off once it has cut deep enough, and a thrust into the head or the neck kills
at once (docs/COMBAT.md "Vital points and wounds"). Every part also resists a blade (cut through at once, or the
blade stops in it), cut limbs bleed, and a limb that comes off is drawn cut off on the body (drawCuts = false leaves
that to the game; models.cutBones).

- `id` (integer): The fighter
- `body` (integer|nil): The fighter's model instance, or nil
- `options` (table, optional): {wounds = false, drawCuts = true}
- returns `boxes` (integer): How many hurt boxes the body has (0 when cleared)

## combat.bodyContact(id, on?, measureOnly?) -> on

Keeps a fighter's own arms out of its own body while it fights from a style.

Body contact (docs/KONTACT.md, "Body contact"): the body model is cut into a piece per bone; pieces joined at a
joint ignore each other, the rest may touch and cannot pass. While the fighter holds a weapon with a style file
its elbows swing round the body first, then the weapon (both hands with it) or the free hand gives way.
The first fighter of a body model pays for the cut (a second or so for a detailed model); the others share it.
With `measureOnly` the pose is left as the style placed it and combat.formInfo's selfBefore says how deep the
arms are inside the body, for an old-against-new comparison.

- `id` (integer): The fighter
- `on` (boolean, optional): true (default) switches it on, false off
- `measureOnly` (boolean, optional): true: measure only, the pose is not changed
- returns `on` (boolean): true when it is on; false when it was switched off or the body has no skin to cut

```lua
combat.bodyContact(hero)
local i = combat.formInfo(hero)
print(i.selfBefore * 100, i.selfAfter * 100) -- cm inside the body as placed, and left
```

## combat.brain(id, personality?)

Gives a fighter an enemy mind (patrol, circle, attack, guard, flee); nil takes it away.

The personality table is all optional numbers: sightRange, sightCone, hearRange, alertTime, attackRange, circleRadius,
patrolSpeed, walkSpeed, runSpeed, aggression, reaction (seconds it needs to read a swing), accuracy (how often it reads
the side right), parryChance, dodgeChance, woundedHealth, woundedTime, courage, fleeMorale, woundMorale, allyDeathMorale,
moraleRecovery, cowerTime, maimMorale (morale lost per limb cut off), crawlSpeed (m/s it crawls without a leg). seed fixes its random choices. patrol is a list of Vecs it walks round while nothing is wrong.
Two sets of numbers make a grunt and a boss; reaction and accuracy are the difficulty.

- `id` (integer): The fighter
- `personality` (table, optional): The numbers; nil takes the mind away

## combat.dodge(id) -> rolled

A short roll no swing lands in, for stamina.

From idle, or in the recovery of a swing that is over (dodge-cancel: the roll takes the rest of it;
CombatStats::dodgeCancel in C++). A swing may start again once 60% of the roll has passed (dodgeChainAt), so a dodge
goes into an attack. A wind-up or a swing that is still active cannot be dodged out of.

- `id` (integer): The fighter
- returns `rolled` (boolean): True if it started

## combat.feint(id) -> feinted

Takes back a swing still early in its wind-up, for a little stamina.

False once the swing is committed (its active part) or after its feint window.
- `id` (integer): The fighter
- returns `feinted` (boolean): True if it was taken back

## combat.flick(id, aim) -> enemy

Moves a hard lock to the next enemy the stick flicks toward, seen from the locked one.

Nothing without a hard lock. Walks along a line of enemies one flick at a time. Stays put when nobody is that way.
- `id` (integer): The fighter
- `aim` (Vec): The flick direction on the ground
- returns `enemy` (integer): The enemy locked now, nil without a hard lock

## combat.formAdvance(id) -> metres

Metres a style's steps carried the fighter forward since the last call.

A style's passing step goes one stance forward with the cut. Move the body that far along its facing each
frame, so the planted foot stays where it stands. 0 for a weapon without a style.

- `id` (integer): The fighter
- returns `metres` (number): How far to move the body forward

```lua
heroPos = heroPos + heroFacing * combat.formAdvance(hero)
```

## combat.formAim(id, yaw?, pitch?)

Where a fighter's next attacks go - degrees to its right and up of straight ahead.

For a weapon with a style file ("form" in its combo file, docs/WEAPON_FORMS.md): every attack that starts after
this call is turned to the aim, the strike all the way and the wind-up and the end part of it. The style caps
both angles (the body turns for more). Nothing happens for a weapon without a style.

- `id` (integer): The fighter
- `yaw` (number, optional): Degrees to the fighter's right (negative: left), default 0
- `pitch` (number, optional): Degrees up (negative: down), default 0

```lua
combat.formAim(hero, 20, -10)
combat.press(hero, "light", "top")
```

## combat.formDraw(id, drawn?, seconds?)

Takes the weapon up into its style's guard, or puts it away.

Put away, the clip's body shows again. Nothing happens for a weapon without a style.
- `id` (integer): The fighter
- `drawn` (boolean, optional): true (default) takes it up, false puts it away
- `seconds` (number, optional): How long it takes, default 0.4

## combat.formInfo(id) -> info

What a fighter's style came to last frame, for tests and films.

gripGap is how far (m) the second hand is off its place on the weapon, handMiss how far the first hand is off
its key, handsApart how far apart (m) the two hands are (the style asks offHand), balance how far the hips
are outside the line between the feet. unitsPerMetre is the body model's units in a metre. tip and edge are the blade as held
(the body's model space); keyTip and keyEdge what the style asked (x right, y up, z ahead).
footLeft and footRight are where the body's feet are in the world, footLeftDown and footRightDown whether each
is on the floor (not lifted in a walking step): walking in the guard, a foot on the floor stays where it is.

- `id` (integer): The fighter
- returns `info` (table|nil): {name, title, cutting, drawn, step = none|pass|lunge, stepT, leadLeft, gripGap, handMiss, handsApart, offHand, unitsPerMetre, balance, feetCrossed, feetInLine, footLeft, footRight, footLeftDown, footRightDown, tip, edge, keyTip, keyEdge}; nil without a style

## combat.formStyle(id, name, seconds?) -> changed

Changes a fighter to another style of its weapon, from where the blade is.

A weapon can have several styles (docs/WEAPON_FORMS.md): the longsword's high guard, plough and ox. The blade
goes from where it is to the new style's guard over `seconds`, the feet keep the foot they lead with, and the
next attacks are the new style's. false for a weapon without a style.

- `id` (integer): The fighter
- `name` (string): The style file's name, such as longsword_plough
- `seconds` (number, optional): How long the change takes, default 0.3
- returns `changed` (boolean): True when the fighter has a style and now holds this one

```lua
combat.formStyle(hero, "longsword_plough")
```

## combat.getUp(id)

Up early from a knockdown.

Once the ragdoll has settled, for example.
- `id` (integer): The fighter

## combat.heldAdjust(id) -> matrix

How combat turns a placed weapon (strike surface aimed, kept out of bodies).

For a weapon wielded with placed = true (player.hold puts it in the hand), combat.step works out
how the item should turn about its handle: the strike surface (the weapon's "strike" in its combo
table: edge, face or point) rolled toward the target, a thrust tilted at the nearest hurt box, and
the blade held out of other fighters' bodies. This is that turn as a 4x4 matrix (16 numbers,
column-major) in the item's space; pass it to player.holdAdjust after combat.step.

- `id` (integer): The fighter
- returns `matrix` (number[]): 16 numbers, column-major; identity when nothing turns

```lua
player.holdAdjust(combat.heldAdjust(me))
```

## combat.info(id) -> info

A fighter's state, move, bars and guard.

phase is how far through its state (0..1); speed is how fast it moves with its build and weapon (1 = average).
Wounds: armed is false once its weapon arm was cut off; holdsWound is true below half its health (play the hold-wound
pose on woundPart); limbsOff and partsOff list what was cut off.

- `id` (integer): The fighter
- returns `info` (table): {state = idle|windup|active|recovery|stunned|dodging|knockdown|dead|crawling, phase, move, step, from, health, maxHealth, stamina, maxStamina, poise, maxPoise, blocking, guard, canAttack, canFeint, held, weaponLifted, weaponKeptOut, hurtBoxes, armed, crawling, holdsWound, woundPart, limbsOff, partsOff, cut, windupLeft, alive, team, feet, facing, weapon, build, hand, speed}

## combat.lock(id, on?, opts?) -> locked

Turns the hard lock (souls style) on or off; on takes the enemy in front.

Without on it toggles. The lock stays on its enemy until that enemy dies or is further than lockRange;
then it lets go by itself (the next pickTarget says so). While it is on, combat.flick moves it.

- `id` (integer): The fighter
- `on` (boolean, optional): true, false, or nil to toggle
- `opts` (table, optional): Numbers as in pickTarget
- returns `locked` (boolean): True when the lock is on now

## combat.pickTarget(id, aim?, opts?) -> enemy

The enemy the stick points at (soft lock), or nil; a hard lock keeps its enemy.

Free-flow targeting (docs/COMBAT.md "Targeting"). aim is the stick (or the mouse) as a Vec on the ground, camera
relative. The enemy that is most in that direction, near and about to strike wins; the one already chosen has a
small bonus so the choice does not flicker; an enemy outside the cone round the stick is not chosen. A zero aim
keeps the chosen one, else takes the nearest in front. The numbers in opts stay for the fighter.

- `id` (integer): The fighter
- `aim` (Vec, optional): Stick direction on the ground; zero or nil for none
- `opts` (table, optional): Numbers for targeting (kept)
- returns `enemy` (integer): The enemy's fighter id, nil for none

```lua
local foe = combat.pickTarget(hero, Vec(stickX, 0, stickY))
```

## combat.place(id, feet, facing)

Where a fighter's feet are and which way it faces, every frame.

From the body you move; facing is any horizontal direction.
- `id` (integer): The fighter
- `feet` (Vec): Feet position
- `facing` (Vec): Facing direction

## combat.press(id, input, side?)

A light or heavy press, from a side - it starts when the fighter can.

The press waits 0.3 s for its chance (the current move's chain window, or idle). side is where the
swing starts as the fighter sees it: left, right, top (overhead), thrust, or nil for the move's own.

- `id` (integer): The fighter
- `input` (string): light or heavy
- `side` (string, optional): left, right, top, thrust or any

```lua
if input.pressed("attack") then combat.press(hero, "light", "left") end
```

## combat.remove(id)

Takes a fighter out of the fight.

Its id is no longer valid.
- `id` (integer): From combat.add

## combat.reset(id)

Full health, stamina and poise again.

A new round.
- `id` (integer): The fighter

## combat.shot(id) -> speed

A bow's arrow speed if it let go in the last combat.step.

The arrow leaves as the draw (the wind-up) ends; nil otherwise.
- `id` (integer): The fighter
- returns `speed` (number|nil): m/s, or nil

## combat.skinJudge(instance, claim) -> verdict

The host's answer to a friend's claimed hit, on the pose their screen showed.

Poses the claimed rest point with the body's pose at the friend's tick (combat.skinRecord) and checks that it lies on the skin and near where the friend saw it.
- `instance` (InstanceId): The body that was hit
- `claim` (table): {piece, rest = Vec, tick, seen = Vec [, onSkin = 0.01, seenOff = 0.25]}; the last two are the limits, in metres
- returns `verdict` (table): {ok, why ("" when ok), seenOff, skinOff, world = Vec}

## combat.skinPoint(instance, piece, rest) -> point

Where a spot on a body's skin is now, for a mark that stays on it.

Takes a rest-pose point of one of the body's pieces (combat.skinTouch gives both) and returns its place in the present pose, so a wound mark follows the arm.
- `instance` (InstanceId): The body
- `piece` (integer): The piece, as combat.skinTouch gives it
- `rest` (Vec): The point in the rest pose
- returns `point` (Vec|nil): The point in the world, nil when there is no such piece

## combat.skinRecord(instance, tick) -> newest

Keeps a body's pose for a net tick, so a friend's hit can be judged on it.

A host calls it every net tick for each body others can hit. The last 64 ticks are kept, and ticks it skipped get the same pose. combat.skinJudge reads them.
- `instance` (InstanceId): The body
- `tick` (number): The shared clock times the tick rate (net.time() * 60); fractions are dropped
- returns `newest` (integer|nil): The newest tick kept, nil when the body has no skin to cut

## combat.skinTouch(id, instance) -> touch

Where a fighter's active swing meets a body's skin now, or nil.

Follows the blade from its place at the last step to its place now, while the swing is active. A joined player claims the hit it sees with this and the host decides it with combat.skinJudge.
- `id` (integer): The fighter that strikes
- `instance` (InstanceId): The body it may hit
- returns `touch` (table|nil): {piece, rest = Vec, point = Vec, distance}: the body's piece, the spot on it in the rest pose and in the world, and how far the blade is from it

## combat.started(id) -> move

The move that began in the last combat.step, to play its clip.

clips lists the names to try in order (UAL 2's when the pack is there); mirror says to play it mirrored.
- `id` (integer): The fighter
- returns `move` (table|nil): {move, input, clip, clips, from, mirror, rate, step, windup, active, recovery, length} or nil

```lua
local s = combat.started(hero)
if s then anim.play(body, s.clips[1], { mode = "fromStart", loop = false, speed = s.rate }) end
```

## combat.step(dt) -> events

Moves every fight on by dt and returns what landed.

outcome is hit, blocked, guard broken, parried, knockdown or killed. push is the velocity to give
the target; returned the impulse a parry throws back at the attacker's weapon; wrongGuard says a
block was held to the other side; hitStop is how long both should freeze. zone is the body part
the blade touched (head, chest, arm, leg...) when the target has a body (combat.body), part its name.
Wounds (combat.body with wounds = true): cut is how the weapon met it (blunt, edge or point); vital says it
killed at once on a vital point; severed that the part came off (limb names which); dropsWeapon that the weapon
arm came off; pain that an arm came off (held in pain); crawls that a leg came off (down for good, crawling).
Blade resistance: energy and absorbed (J), cutThrough, stuck (the blade stopped in the body), bladeBack (the
momentum it lost, back at the attacker's arm); cutBone the bone drawn cut off; bled for a fighter that bled out.

- `dt` (number): Seconds, 0 to 1
- returns `events` (table): {{attacker, target, outcome, damage, point, push, returned, attack, from, wrongGuard, hitStop, height, armored, zone, part, surface, strikeScale, cut, energy, absorbed, cutThrough, stuck, bladeBack, bled, cutBone, vital, severed, limb, dropsWeapon, pain, crawls}, ...}

```lua
for _, e in ipairs(combat.step(dt)) do
  if e.outcome == "parried" then audio.event("parry", { pos = e.point }) end
end
```

## combat.swap(id, weapon) -> swapped

Takes up another weapon mid-combo; the next press starts its combo.

Only while the fighter is free: idle, in the recovery of a swing, or in the last part of a dodge. True when it
swapped. The weapon model is the script's to change (combat.wield).

- `id` (integer): The fighter
- `weapon` (string): A weapon name (combat.weapons)
- returns `swapped` (boolean): True when it took the weapon up

## combat.target(id) -> enemy, locked

The enemy chosen now (or nil) and whether it is hard locked.

The enemy is nil once it is dead.
- `id` (integer): The fighter
- returns `enemy` (integer): Fighter id or nil
- returns `locked` (boolean): True under a hard lock

## combat.think(id, dt, target?) -> step

Runs a fighter's mind one step and does what it decides (swing, guard, dodge).

It looks at target (default the nearest living enemy). Returns velocity (m/s on the ground: the game moves the body),
facing (a Vec), mode ("patrol", "alert", "approach", "circle", "attack", "guard", "dodge", "retreat", "wounded",
"flee", "cower", "dead", "crawl"), action ("light", "heavy", "guard", "dodge" or "" for what it did this step), wounded
(true on the frame it starts to hold its wound or loses a limb: play the scream) and target. Only the enemies holding a
token swing. A fighter that lost its weapon arm flees and does not come back; one that lost a leg crawls away.

- `id` (integer): The fighter (combat.brain first)
- `dt` (number): Seconds this frame (above 0, at most 1)
- `target` (integer, optional): The fighter to look at
- returns `step` (table): velocity, facing, mode, action, wounded, target

```lua
combat.brain(orc, { aggression = 0.7, reaction = 0.3 })
local s = combat.think(orc, dt)
models.move(orcBody, orcPos + s.velocity * dt)
```

## combat.tokens(team, n?) -> max, out

How many fighters of a team may strike at once (default 2).

The rest of the team circle until a token is free. The minds of a team share it.
- `team` (integer): The team
- `n` (integer, optional): The most strikers at once (at least 1)
- returns `max` (integer): The most strikers at once
- returns `out` (integer): How many tokens are out now

## combat.weapons() -> weapons

Every weapon there is, with its combo table.

Read from the game's combat/ folder first, then the engine's assets/combat (sword_shield, greatsword, hammer, dual_blades, bow).
- returns `weapons` (table): {{name, title, grip, shield, blunt, length, model, shieldModel, moves = {{id, input, clip, opener, from = {...}, next = {...}}}}, ...}

```lua
for _, w in ipairs(combat.weapons()) do print(w.name, #w.moves) end
```

## combat.wield(id, body?, item?, options?) -> how

A weapon model follows the fighter's hand, and its blade is what hits.

The item follows the body's hand every combat.step. Without offset and turn the palm holds its
handle: at the item's first grab point in interactions.json when its asset has one (the editor's
Interactions; grab = false skips it), else grip of the way up its long side from the handle's end
and handle metres thick. The handle's end is the cross guard's side or the end away from a head
(a sword standing on its point in its file is held by the hilt), the palm on the blade's flat, the
blade out past the thumb as a hand holds a sword (a model lying in its file is turned up first).
Standing idle, the blade eases into a low guard at the hand's side (forward, down and a little
out) instead of lying across the body; a swing takes the hand's own line back. With them the item's origin
goes on the bone, offset in metres and turn in degrees in the bone's frame, its +Y the blade.
Either way neither end of the item ever goes under the fighter's feet: it turns up about the
handle (info.weaponLifted counts the frames it had to). The blade runs from the handle for
length metres and is swept while a swing is active. The blade also turns out of the fighter's own
body (its hurt boxes, see combat.body; the arm holding it aside), info.weaponKeptOut counting the
frames. placed = true: something else (player.hold) already puts the item in the hand, so combat
reads where it is instead of moving it. combat.wield(id, nil) lets go.

- `id` (integer): The fighter
- `body` (integer, optional): The fighter's model instance
- `item` (integer, optional): The weapon's model instance
- `options` (table, optional): {bone = "hand_r", length, radius, grip = 0.12, handle = 0.02, offset = Vec, turn = Vec, placed = false, grab = true}
- returns `how` (string): How the hand found the handle: "grab point", "shape" or "placed" (offset/turn given); nothing when letting go
