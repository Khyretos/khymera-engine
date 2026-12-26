# player

The player character

The player's body in Chaos Buddies and Kreative Destruction: walking, hands, held items, gestures and swings. Game table, not the engine.

## player.actionHeld(action) -> down

Whether this player holds an action's button down now (their own devices only).

G517: input.held reads player 1's devices; this reads the devices of the player whose table it is (players[i].actionHeld). false before they joined.

- `action` (string): An action name (input.json), such as "jump"
- returns `down` (boolean): true while held

## player.actionPressed(action) -> pressed

Whether this player pressed an action's button this frame (their own devices only).

G517: input.pressed reads player 1's devices; this reads the devices of the player whose table it is (players[i].actionPressed). false before they joined.

- `action` (string): An action name (input.json), such as "jump"
- returns `pressed` (boolean): true on the frame it was pressed

## player.aim(on)

Aims over the shoulder while on; the camera comes in to 2 m and the view narrows.

Chaos Buddies' third-person aim (SPEC 3 #12): while on, shots and thrown items go to the crosshair. Off puts the camera back.

- `on` (boolean): true while aiming

## player.balance() -> balance

The body's balance as drawn, every frame on the ground.

sep is how far (m) the right foot is to the body's right of the left one (below 0: the feet are crossed); off is how far (m) the centre of mass is outside the feet while standing still; bad is how long (s) either has lasted (crossed, or off more than 3 cm). The walking tour falls with ragdoll.limp after 0.25 s (demos/walk_demo/scripts/walk.lua). nil without an animated body.

- returns `balance` (table): {sep, off, bad, crossed}

## player.body() -> inst

The player's character model instance (for models.* and combat.body), or nil.

Use it to play effects on the body or to get its hurt boxes.

- returns `inst` (integer): Model instance id; nil without a body

## player.bone(name) -> pos

Where a bone of the player's body is drawn, in the world, or nil.

For tests that measure the arms, hands and fingers against the body (KD's carry_walk: how far each hand and
finger moves in the body's frame while carrying). Bone names as the rig has them: hand_r, lowerarm_l, middle_01_r.

- `name` (string): the bone's name
- returns `pos` (Vec): its world position, nil for no such bone or no body

## player.cameraFade(on?, amount?, width?, edge?, layers?, outside?, ease?) -> on, amount, width, edge, layers, outside, ease

Turns the camera fade on or off (what is between camera and you turns see-through).

The camera fade for every player. What is between the camera and you, in a cone `width` m wide round your middle and a circle a third of the screen wide, on `layers` (every layer until a call names them), turns `amount` see-through, eased in and out over about 0.15 s. Walls and breakables fade in a soft circle; other objects fade whole. It is a real blend, never a dither pattern. Characters and what they hold never fade. The camera only stops at the ground, never at a wall. While on, it replaces player.seeThrough's clear circle. Without arguments it turns it on with the last amount and width.

- `on` (boolean, optional): true turns it on, false off
- `amount` (number, optional): how see-through what is in the way gets, 0 solid .. 1 gone (0.75 to start with, so a quarter of it still shows)
- `width` (number, optional): how wide the cone is at you, in metres (2.4 to start with, your whole body)
- `edge` (number, optional): how see-through at the circle's rim, 0..1, with amount at its middle and eased between (Kees: 0.95 round the character, 0.8 for the rest); left out, amount all across
- `layers` (integer, optional): which layers fade (a mask: physics.layer("Walls")); anything not on them stays solid (boxes, items, vehicles). Left out: what an earlier call gave, else every layer
- `outside` (number, optional): how see-through the rest of the wall in the way is, outside the circle, 0..1 (Kees: 0.5, the whole area still seen); left out, solid (a call with no arguments keeps it)
- `ease` (number, optional): seconds a script body takes to fade in once met and back out after (0 to start with: at once). A body spawned with physics.box{fadeGroup} fades with every body of its group: one met, all of them fade (a storey of a house as a whole). Left out: what an earlier call gave
- returns `on` (boolean): whether it is on now
- returns `amount` (number): the amount now
- returns `width` (number): the width now, in metres
- returns `edge` (number): the rim's amount now (the amount when none was given)
- returns `layers` (integer): the layers that fade now
- returns `outside` (number): how see-through the rest of the wall is now, outside the circle
- returns `ease` (number): the ease now, in seconds (so local f = { player.cameraFade() } and player.cameraFade(table.unpack(f)) restores it all)

```lua
player.cameraFade(true)          -- 75% see-through, 2.4 m wide
player.cameraFade(true, 0.95, 2.4, 0.8, physics.layer("Walls")) -- only walls fade
player.cameraFade(true, 0.6, 1.5)
player.cameraFade(true, 0.95, 2.4, 0.8) -- 95% round you, 80% at the rim
player.cameraFade(true, 0.8, 2.4, 0.78, physics.layer("Walls"), 0.75, 0.35) -- never gone, eased over 0.35 s
```

## player.cameraFadeGroups(groups?) -> count

Fade groups the camera fade fades whether its rays meet them or not.

The fade groups (physics.box fadeGroup) that the camera fade (player.cameraFade) fades whether its rays meet them or not, eased in and out like the rest. Each call replaces the last; nil or {} for none. For what fills the view from close by without being between the camera and you, such as the storeys above you and the roof of the house you are in.

- `groups` (table, optional): the fade group numbers (1 or more); nil or {} for none; left out, only reads
- returns `count` (integer): how many groups are faded this way now

```lua
player.cameraFadeGroups({ 18, 19 }) -- the first house's storey 1 and roof
player.cameraFadeGroups({})        -- back to what the rays meet
```

## player.cameraFadeItems(amount?) -> amount

How see-through items between the camera and you get under the camera fade.

Items between the camera and you (any model copy that is not a character, not held and not on the camera fade's wall layers, such as a container or a crate) fade whole to `amount` while the camera fade (player.cameraFade) is on, in the cone round you, so you can almost see through them and still see their outline. 0 to start with: items stay solid.

- `amount` (number, optional): 0 solid .. 1 gone (Kees 9 Dec: 0.75); left out, only reads
- returns `amount` (number): the amount now

```lua
player.cameraFadeItems(0.75) -- a container in the way: a quarter of it still shows
```

## player.cameraFadeShadows(on?) -> on

Whether what the camera fade has faded still casts its shadow.

Whether a script body that the camera fade (player.cameraFade) has faded more than half way still casts its shadow. true to start with. false suits a house whose storeys above you fade: the rooms under a faded roof are lit instead of dim.

- `on` (boolean, optional): true keeps the shadows, false drops them; left out, only reads
- returns `on` (boolean): whether faded bodies cast now

```lua
player.cameraFadeShadows(false) -- faded storeys stop casting
```

## player.captureMouse(on?) -> was

Lets the mouse turn the camera (true) or frees the cursor for a panel.

A click in the view takes the mouse back as usual. Leave the value out to only read it.
- `on` (boolean, optional): Capture (true) or free (false)
- returns `was` (boolean): Was it captured before

## player.carry(size?, color?, draw?) -> centre

Carries a crate in both arms (size, colour); nil lets go; no argument gives its centre.

A cube of `size` metres drawn in front of the chest, locked to the body, hands on its sides. Chaos Buddies spins a physics crate in the hands.

- `size` (number, optional): Cube size (m); nil lets go
- `color` (Vec, optional): RGB 0 to 1
- `draw` (boolean, optional): Draw the crate
- returns `centre` (Vec): The crate centre (world); only when called with no argument and carrying

## player.carryHold(height?, gap?) -> height, gap

Sets where player.carry holds its crate (height, gap to the body); returns both.

The crate's middle `height` m above the feet (1.0 to start with) and its back face `gap` m in front of the body (0.14). Lower is how a person carries a box with the arms hanging; the arms reach for the crate wherever it is. Leave both out to read them.

- `height` (number, optional): the crate's middle above the feet, m (0.3 to 2)
- `gap` (number, optional): from the body to the crate's back face, m (0 to 0.6)
- returns `height` (number): the height now
- returns `gap` (number): the gap now

## player.charge(block?) -> ok

Sets the held tool's charge numbers, so its swing winds up while held; nil turns it off.

The block is khy/ChargedStrike.h's numbers: max_s, wind_back, sweet {from, to}, sweet_over_s, sweet_bonus, force {min, max}, force_curve, radius {min, max}, tap_s. A two-handed swing also takes wind_extra and twist_extra: how much further back and round the wind-up goes at a full charge. Read it each frame with player.chargeTick.

- `block` (table, optional): The tool's charge numbers; nil for a plain swing
- returns `ok` (boolean): true

## player.chargeTick(dt, held) -> state

One frame of a charged swing. Returns the charge, and the hit numbers on release.

While charging, the swing waits in its wind-up, as far back as the charge. On the frame the button is let go, released is true with the force, radius and damage shares (times the tool's own numbers). Without a charge block it returns nothing.

- `dt` (number): Frame time (s)
- `held` (boolean): The swing's button is down
- returns `state` (table): {charging, held, charge, sweet, windBack, released, tap, force, radius, damage}; nil without a charge block

## player.clipsOnly(on) -> on

Every body plays its jump, fall and slide from authored clips only (no made-up poses).

true turns off the slide's made pose, the jump's arm swing, trunk hinge and load crouch for every body in the game;
a slide then plays a slide clip if the clip set has one (Slide_Loop, Slide, Running_Slide, Slide_Start), else the
crouch clips. The vault clip (warped onto the fence) and the arms lowered in the air stay. No argument: the setting now.

- `on` (boolean): Clips only (true) or the made-up layers too (false); optional
- returns `on` (boolean): The setting now

## player.crouch(on?) -> on

Crouches (true) or stands where there is room (false), as the crouch button toggles it.

Standing up waits until there is room above. With no argument it only reads whether the crouch is on.

- `on` (boolean, optional): true crouches
- returns `on` (boolean): With no argument, whether the crouch is on

## player.down(on?) -> down

Knocks the player out (no move, jump or climb) or wakes them; gives the state.

With an argument it sets the state; always returns it.

- `on` (boolean, optional): true knocks out
- returns `down` (boolean): Knocked out now

## player.endStrike()

Stops the swing; the arms go back to the walk (a feint, a hit taken).

Blends back in 0.1 s.


## player.faceWay(dir, onlyBackward)

This frame the body keeps facing dir while it walks any way.

Backward and sideways steps instead of turning round; call it every frame. With the second argument true,
only while the stick points back from dir within 45 degrees.

- `dir` (Vec): flat direction to face; nil for none
- `onlyBackward` (boolean): only while walking backward

## player.facing() -> dir

The way the player faces.

A flat direction vector of the body.

- returns `dir` (Vec): Facing direction

## player.footSlide() -> steps, meanCm, worstCm, totalCm

How far a planted foot travelled over the ground per plant, since the start.

Measured only with KHY_ANIM_STATS=1 (0 steps otherwise); nil without the body. The difference of two readings is one stretch's slide: (total2 - total1) / (steps2 - steps1).

- returns `steps` (integer): plants that ended
- returns `meanCm` (number): cm a plant, on average
- returns `worstCm` (number): the worst plant
- returns `totalCm` (number): cm in all

## player.freeMouse(on)

Shows the mouse pointer for a menu (no mouse look), or gives the mouse back.

true frees the pointer so a menu's cards take clicks; false gives the mouse back to the camera if it had it before.
- `on` (boolean): Free the pointer (true) or give it back (false)

## player.gesture() -> state

How strongly each body gesture is on right now.

For debugging and tests of the gestures set by player.gestures. Gives nil without a body.

- returns `state` (table): {squeeze, balance, slope, lean, reach, crouch, picking, touchLeft, touchRight, pushLeft, pushRight}: 0 to 1, lean in degrees

## player.gestures(settings)

Turns the body's gestures on or off and tunes them.

Pass only what you change. Flags: reach, squeeze, balance, slope, wallTouch, wallPush (off by default; task 207: walking into or standing close to a wall right ahead, the free hands go flat on it, palms on the stone at shoulder height, both or the one not holding something), look, pickUp. Numbers: squeezeTurn (62), slopeLean (0.5: degrees of lean per degree of slope going up), slopeMaxLean (12: degrees at most), slopeDownShare (0.5: share of that lean, leaning back, going down), balanceArms (1), balanceSway (1), wallTouchReach (0.62), wallPushReach (0.7, m from the chest to the wall ahead), lookWeight (0.85), reachOverStrike (0.35: how much of a reach shows over a playing swing clip, so the clip's editor fixes show; 1 the reach wins), reachBend (35: degrees the back may bend toward a reach lower and further than the arms get upright, then the knees a little; 0 stays upright). The same numbers are on the editor's Procedural animation page (gestures.* in the saved procedural settings).

- `settings` (table): {reach = true, squeeze = true, ..., squeezeTurn = 62, ...}

## player.grip() -> state, edge

What the hands hold (hang, climb, vault, leap, wallrun) and the edge height.

For climbing games.

- returns `state` (string): The grip state
- returns `edge` (number): Edge height, m

## player.gripRolls(n?) -> n

How many rolls round a two-handed handle each palm tries for its best fit.

After the tool is fitted to both hands, each hand turns onto the handle: a round handle can be held at any roll, so this
many rolls are tried (every 360/n degrees), each cut back to the wrist's natural range, and the one whose palm ends
nearest the handle wins. With a number, sets it; always returns the value now.

- `n` (number, optional): Tries round the handle (1..360, default 24)
- returns `n` (number): The value now

## player.grips() -> source

Where the two-handed tool's grips came from, for tests.

"interactions.json" (the editor's grips) or "the model's shape" (the old shares of the tool's length).

- returns `source` (string): The source

## player.gun(mode, pitchDegrees?) -> ok

The arms' gun layer - held low, or aimed up/down by pitch.

The arms from the spine up (PlayerBody::setUpper): "none" lets go, "low" holds Pistol_Idle_Loop, "aim" blends
Pistol_Aim_Down/Neutral/Up by pitchDegrees (-45..45, up positive). Call it each frame while a gun is in hand.
A strike plays over it.

- `mode` (string): "none", "low" or "aim"
- `pitchDegrees` (number, optional): Where the aim points, up positive (0 by default)
- returns `ok` (boolean): true; false and why without an animated body

## player.gunOnce(what) -> ok

Plays a gun clip once on the arms (shoot, reload), then back to player.gun's pose.

"shoot" (Pistol_Shoot), "reload" (Pistol_Reload), "throw" (OverhandThrow, else Spell_Simple_Shoot) or "place"
(Interact), on the arms' layer, then back to the pose player.gun set.

- `what` (string): "shoot", "reload", "throw" or "place"
- returns `ok` (boolean): true; false and why without an animated body

## player.hand(side?) -> pos

Where a hand was drawn last frame (world), or nil.

So a thrown stone can sit in the hand and leave from it.

- `side` (string, optional): "left" or "right"
- returns `pos` (Vec): Hand position; nil without a body

## player.handsInPiece(reset?) -> r

How deep the hands went into the carried piece, and what the finger wrap cost.

Every carry frame each finger's segments, the thumb's and the palm are measured against the piece's own chunks as
drawn (khy::surfaceDepth). Returns the worst since the last reset; a test fails above 0 mm.

- `reset` (boolean, optional): true clears the numbers after reading them
- returns `r` (table): {worst = mm, part = "right index segment 2", frames, inFrames (over 0.5 mm), fingerUs (mean per frame), fingerUsMax}

## player.handsReach(opts?) -> reach

How the body reaches cart grips past the arms (bow below the shoulders, lean above).

For a cart held by player hands (KD's barrow, PlayerModule::handsOn). Grips below the shoulders: the body bows from the waist up to opts.bow degrees (35). Grips above them, as with a barrow tipped over a skip's rim: a bow would only lower the shoulders, so the whole body leans forward from the ankles up to opts.lean degrees (35; 0 keeps the bow only, as before), the feet staying where they stand. Both ease at opts.speed degrees a second (90); opts.slack m (0.02) is kept short of a straight arm. Fields left out stay as they are. This player. The returned short is how far (m) the grips stood past the arms' reach last frame after the lean or bow (0 = in reach): grips 1.0 m ahead of the feet and 1.75 m up are at the edge of any lean, so step the player closer while short is over a few cm. leaned and bowed are the degrees drawn last frame, for proof logs.

- `opts` (table, optional): {bow = 0..80, lean = 0..50, speed = 1..720, slack = 0..0.3}; omit to read
- returns `reach` (table): {bow, lean, speed, slack, short, leaned, bowed}

```lua
player.handsReach{lean = 30} -- lean further into a high tip
```

## player.held() -> top, head, raise

The held item's top, head and how far it is raised; nil when nothing is held.

Read in an update it is where the body put it last frame: use player.onHeld to move things with it. Raise is 0 at the side to 1 carried up.

- returns `top` (Vec): Top of the item
- returns `head` (Vec): Middle of its head (where a torch burns)
- returns `raise` (number): 0 to 1

## player.heldItem() -> inst

The held item's model instance (combat.wield {placed = true}: its blade), or nil.

The model instance of what player.hold put in the hand.

- returns `inst` (integer): Model instance id; nil when nothing is held

## player.hold(model, opts?) -> ok, why

Puts a model in the player's hands; nil puts it away.

Without grip, the model's first grab point in interactions.json decides where the hand holds it (place, turn and radius); grab = true prefers that grab point to a given grip. hand = "left" carries it in the left hand.
low = true carries it at the side, the arm hanging; restTilt then leans its handle forward from upright, in degrees (125 = forward and down, as a tool rests).
The thing's "carry" in interactions.json (set in the editor, Animation Studio > Holding: low, rest tilt, hand, both hands, support, weight) wins over these options, which are only the fallback; an edit there shows on the player at once.

- `model` (integer): A model id (models.load); nil puts it away
- `opts` (table, optional): {grip = 0.25, radius = 0.02, low = false, restTilt = 0, hand = "right", grab = false, scale = 1, armSwing = false}: scale draws it that much bigger or smaller about its grip (an oversized pack weapon); armSwing = true keeps the walk or run clip's arm swing, the thing riding the hand (a C4, a grenade) instead of held up in front with the arm still
- returns `ok` (boolean): true when done; false and why otherwise
- returns `why` (string): Why not (only with false)

## player.holdAdjust(m?)

Turns the held item about its handle (16 numbers); nil resets it.

A column-major 4x4 matrix in the item's own space (combat.heldAdjust gives it), so the weapon's striking side leads the swing.

- `m` (table, optional): 16 numbers; nil resets

## player.holster(holster) -> ok

Says where a stowed tool goes (hip or back) and how it swings there.

Fields: slot ("hip", "hip_left" or "back"), swing, spring, damping, maxAngle, loopBelowTop, out, tiltOut. Fields left out keep what they were. player.stow(true) puts the tool there.
The held thing's "worn" in interactions.json (Animation Studio > Holding) wins over these fields.

- `holster` (table): The holster's settings
- returns `ok` (boolean): true

## player.interactLook(metres?) -> metres

How much the camera looking at a thing counts when choosing what you would use.

Metres of distance a thing straight where the camera looks is worth (the shared interaction system's lookWeight); 0, the default, counts only the distance and the body's facing. Chaos Buddies sets it so the item you look at wins over the nearest one. No argument only reads it.

- `metres` (number, optional): The weight
- returns `metres` (number): The weight now

## player.joined() -> in

Whether this player is in the game now.

G517: player 1 once started; players 2 to 4 (players[i]) from joining until they leave.

- returns `in` (boolean): true while in

## player.jump(options?)

Jumps, vaults or climbs, whatever the way ahead offers, as the jump button does.

For scripted tours and tests.

- `options` (table, optional): {hold = seconds}: the button held that long (a standing squat jump or a running long jump); a tap otherwise

## player.jumpCharge() -> load, kind

How far the held jump button has charged the jump, for a charge bar.

While a jump winds up on the ground (the button held), the charge 0..1 and its kind: "tap" (not held long enough
to be a hold yet), "squat" (standing or walking: the deeper crouch, higher jump) or "leap" (running: the longer
leap). Nothing once it takes off or when no jump is winding up. Chaos Buddies draws its charge bar from it.

- returns `load` (number|nil): 0..1 of the full charge; nil when no jump is winding up
- returns `kind` (string|nil): "tap", "squat" or "leap"

## player.jumpFeel(feel?) -> feel

The jump's height and gravity going up, past the top and on a tap; every player.

The height (m, a held jump's top over the ground) stays whatever rise is: a heavier rise only takes off faster, so
the jump spends less time in the air. shortHop is the gravity going up once the button is let go (keep it at least
rise, or a tap goes higher than a hold). chargeS is how long a standing hold takes to the deepest crouch, chargeBoost
the share of take-off speed a full charge adds, tapS the press shorter than which it is a tap (a small hop), and moving
at leapSpeed or faster a jump is the forward leap (leapUp of the jump's take-off, the run's speed times leapForward). A hold at squatSpeed or faster (under leapSpeed) takes off as the moving jump, the speed kept, not the standing squat (0: every slower hold squats).
leapChargeS on makes the running hold a charged leap (further by leapChargeForward, higher by leapChargeUp at the full
charge, off on the let-go); skipS is the tap's wind-up; chargeMoving = true winds up every jump on the move too (a
hold charges), false takes off at once on the move; tapOnRelease = true makes a tap take off the moment it is let go. Fields left out keep their value. Chaos Buddies sets it from
arena.lua's Inspector (arena.jump.*).

- `feel` (table, optional): {height = m, rise = x, fall = x, shortHop = x, chargeS = s, chargeBoost = share, tapS = s, leapSpeed = m/s, squatSpeed = m/s, leapUp = share, leapForward = x, leapChargeS = s, leapChargeForward = share, leapChargeUp = share, skipS = s, chargeMoving = bool, tapOnRelease = bool}: gravity times x; the standing charge, the tap and the running leap
- returns `feel` (table): {height, rise, fall, shortHop} now

## player.look(pos?)

The head turns to a point; nil stops.

A gesture of the body; see player.gestures.

- `pos` (Vec, optional): World point; nil stops

## player.looking() -> seconds

Seconds since the player last turned the camera (mouse or stick).

Huge before the first turn. Use it to hand the camera back to a script after the player stops looking.

- returns `seconds` (number): Seconds

## player.loseGrip() -> ok

The hands let go and the body falls.

For climbing games (barbed wire, a hit).

- returns `ok` (boolean): true when they let go

## player.mayFall(allowed?)

A scripted fall the test-run fall guard leaves alone.

In a test run the fall guard (khy/SpawnGuard.h) fails the run when the player drops below y -5 with no ground under it (fell out of the level). player.mayFall(true) before a fall that is meant (off a roof into nothing, a respawn test); player.mayFall(false) checks again. Nothing happens in a game played by hand.

- `allowed` (boolean, optional): true (the default) to allow the fall, false to check again

## player.motionReport(json?) -> report

What the motion verifier found so far ("PASS: ..." or "FAIL: ...").

Pair with player.verifyMotion. Gives "no animated body" without a body.

- `json` (boolean, optional): The report as JSON
- returns `report` (string): The report

## player.motionResets() -> n

How many times the body forgot its motion state (each teleport counts).

For tests of player.teleport; every teleport resets the body's motion, however short the jump.
- returns `n` (integer): Resets so far

## player.noJump(on?) -> on

With on, Jump does nothing (a game gives it another job); returns the setting.

player.noJump(true) makes the jump button and player.jump do nothing until player.noJump(false). Kreative
Destruction's wheelbarrow uses it so Jump lets go of the handles without also jumping over them. Without an
argument it only returns the setting.

- `on` (boolean, optional): true: no jumping; false: jumping as usual; omit to read the setting
- returns `on` (boolean): no jumping now

## player.noVault(on?) -> on

With on, no vault, climb or hang (Jump still jumps); returns the setting.

player.noVault(true) turns off the automatic vault over low walls, the climb and the ledge hang until
player.noVault(false); jumping stays. Chaos Buddies uses it while a crate is held in both hands. Without an
argument it only returns the setting.

- `on` (boolean, optional): true: no vault, climb or hang; false: as usual; omit to read the setting
- returns `on` (boolean): The setting now

## player.onHeld(fn)

Calls fn(top, head, raise) every frame something is held, after the body placed it.

A flame moved from an update lags a frame behind the torch; this does not.

- `fn` (function): fn(top, head, raise); nil to stop

## player.pickUp(pos, opts?) -> ok

Bends down, the hand takes an item, and stands up.

The instance goes from the world; with a model the player carries it (player.hold).

- `pos` (Vec): Where the item lies
- `opts` (table, optional): {instance = id, model = id, grip = 0.25, radius = 0.02, low = false}
- returns `ok` (boolean): true when started

## player.pin(opts, seconds?)

Holds the two-handed tool still at a place (a crowbar wedged in a joint); nil lets it go.

Kreative Destruction (Kees 2026-11-29: the crowbar wedged between two pieces, "socketed grips so the hands stay
stuck to it"): the tool's own point `point` (item space, metres) goes to `pos`, its +Z along `forward`, its +Y
toward `up` (as models.aim), eased in over `seconds`. Both hands stay on its grips as far as the arms reach
(khy::TwoHandFrame::itemPin). player.pin(nil [, seconds]) eases it back to the hold; player.pinned() is true once
it is all the way in. One-handed (the claw on a nail): the hand on its grip; when the grip is over `reach` m from
the shoulder the body bows in to it (and the knees bend), at most `bow` degrees; `reverse` turns the hand 180 degrees
round the handle (the back of a hammer on a nail).

- `opts` (table|nil): {pos, point = Vec(0, 0, 0), forward = Vec(0, 0, 1), up = Vec(0, 1, 0), seconds = 0.25, reach = 0.5, bow = 40, reverse = false}; nil lets go
- `seconds` (number, optional): With nil: how long it eases back to the hold

## player.pinned() -> pinned

Is the tool held still by player.pin, all the way in.

True once player.pin has eased the tool all the way to its place; false while easing or let go.

- returns `pinned` (boolean): Held still

## player.poseCheck(on?) -> result

Starts or reads the pose check on the two-handed hold and swing.

player.poseCheck(true) starts it; without an argument it reads. A test fails the swing when bad > 0.

- `on` (boolean, optional): true starts, false stops
- returns `result` (table): {frames, bad, report}: frames checked, frames with a fault, "rule part amount at t s" lines worst first

## player.position() -> pos

The player's feet position.

World position of the character.

- returns `pos` (Vec): Feet position

## player.push(velocity)

A shove on top of the walk that fades in about a quarter second.

Horizontal m/s added to the walk; the body keeps facing where it faced (it is moved, not walked). On the ground
and sliding only. Chaos Buddies bounces you back off a wall you slapped with it.

- `velocity` (Vec): The shove, m/s (y ignored)

## player.reach(pos, opts?) -> ok

A hand goes out to a point and back.

A gesture; the hand holds out for `hold` seconds.

- `pos` (Vec): World point
- `opts` (table, optional): {hand = "left" or "right", hold = 0.6, weight, palm = Vec, fingers = Vec, twist, lean, ease} (weight 0..1, an IK weight: how much shows over the clip; left out, a playing swing clip mostly wins, gestures reachOverStrike. palm: the way the palm faces at pos, the hand turned flat to it, e.g. minus a wall's normal for a slap with pos about 3 cm out from the wall; fingers: the way the fingers point along it, default on along the arm. twist: degrees the chest turns with it, + to the left (left out: toward the point, up to 30); lean: degrees back (+) or forward (-); ease: s to get there from nothing (default 0.4))
- returns `ok` (boolean): true when started

## player.rebound(amount, seconds?)

A hard hit bounces the swing or strike back a share of its wind-up, then to rest.

Call it at the hit (or a little before: it waits for the swing to reach its hit). amount 0..1 is the share of the
wind-up's arc it goes back (KD: concrete 0.35, steel 0.45, wood 0.1, cardboard 0), over seconds (0.12 by default),
easing out.

- `amount` (number): How far back it bounces, as a share (0..1) of the wind-up's arc
- `seconds` (number, optional): How long the bounce takes, in seconds (0.12 when left out)

## player.ride(vehicle?, opts?) -> ok, why

Sits the player on a vehicle or in a model with a vehicle rig, or gets off.

player.ride(id) sits on a vehicle.spawn vehicle; the move keys throttle, reverse and steer it and jump is the
handbrake. player.ride() gets off beside it. {drive = false} sits without the keys driving (a script drives).
{camera = {distance = 7, height = 2.4}} puts the chase camera that far behind and that high over the seat while
riding (eased in and out; the player's zoom still adds); while the vehicle moves and the mouse rests it eases round
behind it. player.ride(model) sits in a placed model with a vehicle rig (Animation Studio > Object > Vehicle: an excavator,
a skid loader): on its seat, the hands on the sticks' grips as the sticks move; each axis the rig names is read
from the game's action of that name, else left_x/left_y from move and right_x/right_y from look (player.rideInputs
wins over both); the model drives along its +z and turns with the rig's drive. The camera sits at the rig's
cockpit eye in first person and at its chase place in third person (V switches), and its HUD box shows the
sticks. Gives false and the reason when there is no such vehicle or rig.

- `vehicle` (integer, optional): A vehicle.spawn id; left out: get off
- `opts` (table, optional): {drive = false, camera = {distance, height}}
- returns `ok` (boolean): Seated, or off
- returns `why` (string): Why not

```lua
player.ride(bike)
```

## player.rideBody() -> body

The seated copy of the player's body, or nil when not riding.

A model copy, for vehicle.riderFit and the models functions.
- returns `body` (InstanceId|nil): The seated body

## player.rideInputs(axes?)

The axes a ridden rig reads, over the player's own controls (a script driving it).

Names are the rig's own inputs (the Vehicle section's drive, stick and joint inputs), each -1..1. They stay until
the next call or until the player gets off.

- `axes` (table, optional): name = -1..1; left out: the player's own controls again

```lua
player.rideInputs{ boom = 1, left_y = 0.5 }
```

## player.riding() -> vehicle

The vehicle or rigged model the player sits in, or nil.

Ask this rather than remembering player.ride calls - the player also gets off when the vehicle goes.
- returns `vehicle` (integer|nil): A vehicle.spawn id, or the rigged model

```lua
if player.riding() == bike then player.ride() end
```

## player.seeThrough(on?, share?, layers?, outside?) -> on, share, layers, outside

Turns the camera see-through on or off (walls between camera and you are hidden).

Off unless a game turns it on (Chaos Buddies does, for its "Walls" layer). What is on `layers` and nearer the camera than you, from your shins up, is hidden in a circle round you that covers `share` of the screen, its rim soft. Outside the circle, the rest of that wall in the way is `outside` see-through (0.5: half), so it still shows the camera is in a wall. Characters and what they hold are never hidden. Without arguments it only reports.

- `on` (boolean, optional): true turns it on, false off
- `share` (number, optional): the share of the screen the circle clears, 0..1 (0.8 to start with)
- `layers` (integer, optional): which collision layers it may hide, a mask (physics.layer("Walls")); nothing else is hidden
- `outside` (number, optional): how see-through the rest of the wall in the way is, outside the circle, 0 solid .. 1 gone (0.5 to start with)
- returns `on` (boolean): whether it is on now
- returns `share` (number): the share of the screen now
- returns `layers` (integer): the layers it may hide now
- returns `outside` (number): how see-through the rest of the wall in the way is now

## player.setBody(kind) -> ok, why

Draws the player as the male or the female mannequin; the pose and clips stay.

"male" is the UAL mannequin; "female" is UAL's Mannequin_F.fbx, found in a "Universal Animation Library" folder under
assets/animations (the same 66 bones, so every clip plays on it). Chaos Buddies picks it from its Body setting.

- `kind` (string): "male" or "female"
- returns `ok` (boolean): true when that body is drawn
- returns `why` (string): Why not (no file, other bones, no animated body)

## player.setBodyVisible(on) -> ok

Draws the player's own body or hides it, shadow and all.

Physics, camera and animation go on. models.visible can't do this, because the player's body is not a model a script spawned.
- `on` (boolean): true draws it, false hides it
- returns `ok` (boolean): Always true

## player.skin(model) -> ok

Uses a character model instead of the mannequin; nil goes back.

Pass models.load("SK_Character_...").

- `model` (integer): A model id; nil goes back
- returns `ok` (boolean): true when changed

## player.slide() -> state

"slide" while sliding, "slidejump" in the air after jumping out of a slide, else nil.

For the player. A slide is a crouch pressed at sprint speed (the engine's Locomotion slide). Chaos Buddies' slide slaps read it (slap.lua).

- returns `state` (string): "slide", "slidejump" or nil

## player.speedScale(scale?, opts?) -> scale

How fast the player moves, as a factor of normal.

Chaos Buddies slows a player down while carrying a crate; no argument only reads it.

- `scale` (number, optional): The factor
- `opts` (table, optional): {sprint}: false, the sprint button runs at the run's pace; true gives the sprint back
- returns `scale` (number): The factor now

## player.stand(feet, facing?, opts?)

Walks the player to a spot in a few slow steps, then turns him on the spot to face a way.

For a job the hands do at a place (Kreative Destruction: pulling a nail). The turn eases like the swing
stance's (at most 240 degrees a second). player.standing() says how far it got; player.stand(nil) lets go.

- `feet` (Vec): Where to stand; nil lets go
- `facing` (Vec, optional): The way to face (flat)
- `opts` (table, optional): {seconds = 1.5}: the most the walk takes

## player.standing() -> state

How far player.stand got.

nil (not standing anywhere), "walking", "turning" or "there".

- returns `state` (string): nil, walking, turning or there

## player.steer(dir?, opts?)

Walks the player that way while the stick is idle; nil stops.

For scripted walks and bots. dir must be finite.

- `dir` (Vec, optional): The way to walk (flat); nil stops
- `opts` (table, optional): {slow = true} to walk slowly, {fast = true} to sprint, {toWall = true} for a run meant to meet a wall (else a test run needs 8 m free ahead), {upTo = m} when the run ends that far ahead (the next point of a route: only that much must be free)

## player.still(on?) -> on

With on, he stands still (no walk, jump or vault) while a menu has the sticks.

player.still(true) stands him still: the move stick, jump and crouch do nothing (no walk, jump, vault, climb or crouch) until
player.still(false); the camera still turns. Chaos Buddies' shop menu uses it while the pad picks cards. Without an
argument it only returns the setting.

- `on` (boolean, optional): true: standing still; false: moving as usual; omit to read the setting
- returns `on` (boolean): standing still now

## player.stopRise()

Takes the player's upward speed away and keeps the walking speed.

Stops a throw into the air without stopping the run, which player.teleport to the same spot would do.

## player.stow(on)

Puts the held tool on the back (true) or back into the hands (false).

The hands are free to carry meanwhile.

- `on` (boolean): true stows

## player.stowed() -> stowed

Is the held tool on the back.

See player.stow.

- returns `stowed` (boolean): true while stowed

## player.strideFeel(opts?) -> feel

The run's least play rate, and the walk, jog and sprint clips' measured strides.

opts.runRateMin (0.5..1.5): running, the jog and sprint clips play no slower than this share of their own pace; what is still too long comes out of the steps (stride warp). 0.8 by default: a slower, longer stride; 1: the clip's own cadence. opts.natural = true: the speed picks the walk/jog/sprint blend whose own strides cover it, each clip at its own cadence (no rate or warp; KHY_STRIDE_NATURAL=1). opts.stairGait = false: no stair gait, a flight is walked like a slope (the clip's steps, the feet on the treads by the foot IK); opts.stairPace = false: no slower on stairs, the run and sprint keep their speed (true: a stair's pace, the stair gait's legs' limit). Every player. Returns {runRateMin, natural, stairGait, stairPace, walk, jog, sprint, walkAt, jogAt, sprintAt}: m/s each clip's stride covers (0 before the body loads) and the speed each is blended in at.

- `opts` (table, optional): {runRateMin = number, natural = boolean, stairGait = boolean, stairPace = boolean}; omit to read
- returns `feel` (table): {runRateMin, natural, stairGait, stairPace, walk, jog, sprint, walkAt, jogAt, sprintAt}

## player.strike(clips, opts?) -> ok

Plays a swing clip on the arms; true when one played.

The first name that is a clip plays. hitAt (seconds) sets the clip's rate so the weapon hand is fastest then: pass combat's windup + active / 2 and the blade is in the target while combat tests the hit. rate is the fallback. mask lists the bones the clip moves, with everything under them: {"clavicle_r"} swings the right arm only and the head stays where the walk has it; without it the whole upper body takes the clip.

- `clips` (string): A clip name or a list of names (table)
- `opts` (table, optional): {rate = 1, mirror = false, hitAt = 0, mask = {"clavicle_r"}, face = Vec}
- returns `ok` (boolean): true when a clip played (false too when the body has none of the mask's bones)

## player.superpower(seconds?)

No human speed limits on the body for some seconds (a dash, a blink).

At most 60 s.

- `seconds` (number, optional): How long

## player.swing(opts?) -> ok

Starts the two-handed tool swing (sledgehammer), optionally aimed at a point.

With `target` (world, the crosshair's hit) the striking face meets that point looking `face` (into the surface; default: from the player to the target). The body turns to its stance and, in the wind-up, steps there (up to 1 m) so the head reaches.
A stance closer than `stay` m and turned less than `stayTurn` degrees from how you stand is swung from where you
stand (no step or turn between hits; 0 = always step).

- `opts` (table, optional): {seconds = 1.2, hitAt = 0.6, target = Vec, face = Vec, style = "side", stay = 0, stayTurn = 20}
- returns `ok` (boolean): true when a swing started

## player.swingClearance(reset?) -> r

How deep the two-handed tool went into the body in a swing, and the palms off the handle.

The whole tool (a capsule along its longest side) against the body's parts but the arms, every swing frame, after the
tool is fitted to the drawn hands. Returns the worst since the last reset.

- `reset` (boolean, optional): true clears the numbers after reading them
- returns `r` (table): {worst = mm, at = s into the swing, frames, inFrames (over 5 mm), gripOff, topOff, lowOff = mm palm skin to the handle axis}

## player.swinging() -> state

Seconds into the swing, "walking" on the way to its stance, nil when none.

Lets a script land the hit when the head really gets there.

- returns `state` (number): Seconds into the swing, or the string "walking"; nil when not swinging

## player.teleport(pos, facing?, opts?)

Puts the player somewhere, optionally turned.

`facing` (a flat Vec) also turns the body and puts the camera behind it, level.

- `pos` (Vec): Where the feet go
- `facing` (Vec, optional): The way they face
- `opts` (table, optional): {seated = true}: put in a seat (a passenger moved into a vehicle each frame): the test-run spawn guard leaves it unchecked, since a seat is inside the vehicle's body

## player.traversal(on?) -> on

Turns vaults, climbs and ledge grabs on or off; jumping stays.

Off while the player carries something, for example. Without an argument it only reads.
- `on` (boolean, optional): true on, false off
- returns `on` (boolean): Whether they are on now

## player.tune(settings) -> set, skipped

Sets the player's walk, posture, rubble and first-person tunables by name, no rebuild.

G876: what a game used to set in its own C++ (PlayerModule fields, tuneLocomotion, tuneFirstPerson), by name. Top keys: smoothEdges, rubbleGlide, solidToCharacters, rubblePassMass, rubblePassHeight, rubblePassKick (the capsule's: from the next start), autoPosture (false: no crouch or crawl by itself under something low), lieHoldS, lieDoubleTapS, aimZoom, hideBodyInFirstPerson, fullShadowInFirstPerson, autoDuck (true: the back and neck still bend under a low roof with autoPosture off), roofMinMass (kg a moving body weighs at least to count as a roof, 80), crawlSpeed (m/s on hands and knees, 0.42; the crouch walk is locomotion.crouchSpeed), postureEase (1/s, 8), headTop (m from the head bone to the top of the head, 0.2), proneSpeed (G120 part 2: m/s flat on the belly, 0.3), pronePivot (m the camera's pivot comes down to lying flat, 0.4), proneCameraEase (1/s, 2.5). Groups, as a table inside or a dotted key: locomotion (every number and on/off of the walk: runSpeed, sprintSpeed, turnSpeedFactor, wallClimbMaxHeight, autoVaultHeight, longJumpMinSpeed, jumpSpeed, ...; the body's clip speeds follow runSpeed etc. only from the next start), lowGap (the low-space ladder, khy::LowGapSettings: height, margin, reach, rayHead, rayTorso, rayHips, rayKnees, standRoom, duckRoom, crouchRoom, crouchCapsule, crawlCapsule, capsuleStep, proneRoom, proneCapsule, proneRadius) and firstPerson (up, forward, lookDownForward, bobSmoothing, swayFollow, leadFollow, headScale, foldNeck). The same keys in the game's data/player_tuning.json are read at the start, over the game's C++ defaults, and again when the file is saved (player.tune's keys stay over it). The editor shows them as rows (PlayerModule::tuningProps). player.tuning() gives every value now.

- `settings` (table): {autoPosture = false, locomotion = {runSpeed = 5, sprintSpeed = 8}, firstPerson = {forward = 0.1}}
- returns `set` (integer): how many keys were set
- returns `skipped` (string): the keys with no such tunable or the wrong kind of value, comma-separated ("" when none)

```lua
player.tune({ locomotion = { runSpeed = 5, sprintSpeed = 8, wallClimbMaxHeight = 0 }, autoPosture = false })
```

## player.tuning() -> json

Every player tunable now, as the JSON text player_tuning.json takes.

G876: write it to the game's data/player_tuning.json (trimmed to what you change) to keep a tuning; see player.tune.

- returns `json` (string): one JSON object, key to value

## player.verifyMotion(on)

Turns the engine's motion verifier on or off.

Read what it found with player.motionReport.

- `on` (boolean): true turns it on

## player.view(name?, pitch?, yaw?) -> name

First or third person (the V key); with a pitch it turns the view up or down.

"first" is the full-body first person: look down and you see your body.

- `name` (string, optional): "first" or "third"
- `pitch` (number, optional): Degrees, minus is down
- `yaw` (number, optional): Degrees round you, as the mouse turns it (0 looks along -z, 90 along +x)
- returns `name` (string): The view now

## player.viewCycle(stops?, start?) -> index

The camera stops the view button (V, right stick click) steps through, in order.

Each stop is {view = "first" | "third", distance = metres}: distance sets the third person arm at that stop (the
mouse wheel still zooms from there). With no list it returns the stop now; an empty list puts back the plain
first/third toggle. Aiming (player.aim) still pulls a third person camera in, a close one less.

- `stops` (table, optional): { {view = "first"}, {view = "third", distance = 2.2}, {view = "third", distance = 7} }
- `start` (number, optional): The stop to begin at (1-based)
- returns `index` (number): The stop now (1-based); 0 when there is no cycle

## player.windup(clips, windBack, opts?) -> ok

Holds a charged strike's wind-up - the hand drawn back by windBack, the chest turned.

A charged strike (charge.update's windBack, khy/ChargedStrike.h): the first usable clip is held windBack (0..1)
of the way to its wind-up's end (where the hand is furthest back before the hit), the chest turned twist x windBack degrees with the hand going
back. Call it every frame the button is held; player.strike with the same clips then plays on from there.

- `clips` (table): A list of clip names (or one name)
- `windBack` (number): 0..1, charge.update's windBack
- `opts` (table, optional): {twist = degrees, mirror = false, mask = {"clavicle_r"}, face = Vec}
- returns `ok` (boolean): true when a clip is held

```lua
player.windup({"Melee_Hook"}, cs.windBack, {twist = 35})
```
