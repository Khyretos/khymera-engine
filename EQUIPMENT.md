# Equipment and body awareness

How a character holds and wears things, and how its arms know where its own
body is. Two headers, both pure CPU and unit-tested
(`tests/test_body_shape.cpp`):

| Header | What it gives you |
| --- | --- |
| [`khy/BodyShape.h`](../engine/include/khy/BodyShape.h) | The body as capsules fitted to the character's mesh, and an arm IK that goes round the body instead of through it |
| [`khy/Equipment.h`](../engine/include/khy/Equipment.h) | Sockets, slots and items with grips: a thing is held by its handle in the palm, and the fingers close round it |

> **Status (2026-09-28):** on main. Tennis holds its racket with it and
> Climb Race puts its hands on holds with it. A shooter's rifle (main grip
> plus foregrip) and an RPG's sword, shield and back/hip slots are the
> cases it was designed for; no demo uses the worn slots yet.

Nothing here is new: it is what Unreal calls a Physics Asset (capsules,
"sphyls", on the bones) and skeletal-mesh sockets, the collision capsules
Assassin's Creed and most third-person games keep on a skeleton, and the
slot grids of Escape from Tarkov or an ARPG's paper doll.

## The body: `BodyShape`

`BodyShape::fit(model)` builds one capsule per body part (pelvis, belly,
chest, upper chest, neck, head, thighs, calves, upper arms, forearms,
hands), each riding its bone. The sizes come from the character's own
skinned mesh: every vertex belongs to the part its strongest bone belongs
to, and the capsule wraps most of them (a percentile, so a stray vertex
doesn't inflate it). A broad Synty character and the thin UAL mannequin
both get a body their size. Without a skinned mesh the sizes come from the
bones' lengths.

Bones are found by their usual names (UAL, Unreal, Synty: `pelvis`,
`spine_01..03`, `neck_01`, `head`, `thigh_l`, `upperarm_r`, ...).

```cpp
const khy::BodyShape body = khy::BodyShape::fit(model);          // once per character model
std::vector<khy::Capsule> now = body.posed(khy::poseToModel(model, pose)); // this frame
```

## An arm that knows the body

The body-aware `solveHumanArm` overload is the plain one
([PROCEDURAL_ANIMATION.md](PROCEDURAL_ANIMATION.md)) plus the body:

1. a hand aimed inside the torso, head or legs goes to just outside them;
2. the elbow swings round the shoulder-hand line (within the arm's swivel
   range) to where neither the upper arm nor the forearm is inside the
   body, preferring where it was last frame so it doesn't flicker;
3. an arm reaching up past the head makes the head lean away (up to
   `headTilt` degrees), and it leans back upright over a few frames;
4. if nowhere is clear, the hand gives way, never more than `maxShift`;
5. whatever the hand holds (`held`, capsules in the hand bone's space) is
   kept out of the body too.

```cpp
khy::BodyAvoid avoid;                 // margin 1 cm, the other arm counts too
avoid.held = equipment.heldShape(1);  // the racket, sword or rifle in the right hand
khy::BodyAvoidState state[2];         // keep per arm, frame to frame
khy::BodyAvoidResult r = khy::solveHumanArm(model, pose, rightArm, goal, body, avoid, &state[1]);
// r.arm.hand: where the hand went; r.penetration: 0 when the arm is clear
```

It costs about 0.1 ms per arm (the plain solve about 0.05 ms).

When the hand must stay put (a climber's hand on a hold), set `maxShift`
small and move the body instead: Climb Race moves the pelvis back off the
rock by `r.penetration` and solves again
([games/climb_race/README.md](../games/climb_race/README.md)).

## Holding things: sockets, slots, grips

- A **socket** is a frame on a bone. `Equipment(model)` makes the palms,
  the back (on the upper spine), the hips and the head from the rest pose.
- A **slot** is a place something goes: `LeftHand`, `RightHand`, `Back`,
  `HipLeft`, `HipRight`, `Head`.
- An **`Equippable`** says which slots it fits, its **grips** (where on
  it a palm goes and how thick the handle is there) and its **shape**
  (capsules, for the body awareness above).

The palm socket sits on the palm's skin where a handle lies: diagonally
from the heel of the hand toward the index knuckle, +Z out of the palm.
An item held by a grip has that grip's axis in the palm, so a racket or a
sword sits in the hand, not at the wrist.

```cpp
khy::Equippable racket;
racket.slots = khy::kBothHands;
// Item space: +Y along the handle toward the head, +Z the way the palm faces.
racket.grips.push_back({ "main", glm::translate(glm::mat4(1), { 0, 0.035f, 0 }), 0.016f, 0.05f });
racket.grips.push_back({ "support", supportFrame, 0.016f, 0.045f }); // a two-handed backhand
racket.shape = { /* shaft, rim, ... */ };

khy::Equipment eq(model);
eq.equip(khy::EquipSlot::RightHand, racket);                     // grip 0
eq.equip(khy::EquipSlot::LeftHand, racket, racket.grip("support")); // the same item, second hand

// Each frame: aim the arm so the item goes where the game wants it...
khy::ArmGoal goal = eq.armGoal(1, racket, 0, wantedRacketModel);
khy::solveHumanArm(model, pose, rightArm, goal, body, avoid, &state[1]);
// ...then draw it where the hand really got to, and close the hands.
const glm::mat4 racketModel = eq.itemTransform(khy::EquipSlot::RightHand, khy::poseToModel(model, pose));
eq.closeHand(model, pose, 1);
eq.closeHand(model, pose, 0);
```

Many bodies a frame: each of these calls works out every bone again
(`khy::poseToModel`). The overloads that take a `std::vector<glm::mat4>&
world` start from bones you already have and keep them up to date only
where they move bones (`khy::updateModelBelow`), with the same result to
the bit. Tennis does this for 100 people (docs/OPTIMIZATION.md #63):

```cpp
std::vector<glm::mat4> world = khy::poseToModel(model, pose); // once
khy::solveHumanArm(model, pose, rightArm, goal, body, avoid, &state[1], khy::ArmLimits{}, world);
const glm::mat4 racketModel = eq.itemTransform(khy::EquipSlot::RightHand, world);
eq.closeHand(model, pose, 1, 1.0f, world);
```

A second hand on an item (a backhand, a rifle's foregrip) is the same
item equipped to that hand with another grip: the hand holding grip 0
places it, and `handFor` / `armGoal` tell the other arm where to reach.

## Fingers that close on what they hold: `wrapFingers`

`wrapFingers(model, pose, hand, surface, close, thumb)` curls each finger
joint toward the palm, knuckle first, until that finger touches the
surface or reaches a person's range (about 90 degrees at the knuckle, 105
in the middle, 75 at the tip; the thumb less). A `GripSurface` is handles
(capsules) and flat surfaces (planes: a rock face, a table). `closeHand`
builds the surface from the held grip's handle. Climb Race builds its own
from the hold (a ball for a jug or sloper, a thin capsule for a crimp, a
lip for an edge, and the rock).

`HandRig` (from `makeHandRig`) is what it measures from the rest pose and
the mesh: the finger bones (`_01.._03`, and the `_04_leaf` tips when the
rig has them), the palm frame, how long the hand is, how thick the
fingers are.

## Any chain onto a surface: `BendChain` and `conformChain`

`wrapFingers` is one use of a general solver (`khy/Equipment.h`): a
`BendChain` is any chain of bones (a finger, a thumb, toes, a tail, a
tentacle), root first, filled from data, never from bone names in code.
`conformChain(model, pose, world, chain, surface, close)` turns each joint,
root first, about its own hinge only (`segment x bendToward`, or a fixed
hinge per joint in `hinges`) until the rest of the chain touches the
`GripSurface` (a ray per segment, swept as the joint turns: `steps` tries out
to the limit, then `refine` halvings to the contact) or the joint reaches
`maxDegrees`. A chain that starts inside the surface bends back out by at most
`extendDegrees` per joint until it just touches. It never moves the bones
above the root. `radius` is the skin's thickness; `tipLength` stands in for a
tip bone the rig lacks. It returns how many joints touched. Kreative
Destruction's fingers and palm on a sledge handle use it (M47).

## Two hands on one handle: `forearmInHand`, `handsOntoGrips`, `clampSwingTwist`

A two-handed tool (`khy/TwoHandBody.h`, sledge, axe, spear) is placed in this
order: the slots, the hands on them, each palm turned onto the handle within
the wrist's range, then the fingers.

- `forearmInHand(rest, elbow, hand, dir)` measures each forearm in its hand
  bone's own space at rest (returns its length). Put into
  `TwoHandFrame::forearmInHand` / `forearmLength`, each elbow's IK hint is
  where that forearm puts the elbow for the hand's planned turn, so the wrist
  stays in its range (before, a sledge's top hand at the hit was turned past it
  and its palm left the handle).
- `itemFromHands(held, topHand, lowerHand)` sets the item rigidly on the top
  hand and turns its handle toward the lower hand (`TwoHandFit::slide` says how
  far that hand slid; `TwoHandHeld::gripSlide` is how far it may).
- `handsOntoGrips(rig, pose, world, held, itemModel, handBone, rest, limits,
  rolls = 24)` then turns each hand about its own bone so its palm lies on the
  handle: a round handle can be held at any roll about its line, so `rolls`
  rolls are tried, each cut back to the wrist's range, and the one whose palm
  ends nearest the handle's line wins (then the smallest turn). Rotation only.
  It returns each palm's distance from the handle (m). Kreative Destruction
  sets the count with `player.gripRolls`.
- `clampSwingTwist(local, rest, twistAxis, maxSwing, maxTwist)` (`khy/AnimRig.h`)
  is the range cut used there and for any joint: the turn from rest split into
  twist about the bone's axis and swing off it, each cut to its limit (a wrist:
  `ArmLimits::wristBend` and `pronation + wristTwist`).

## Fingers on an edge: `EdgeFingers`

`khy::EdgeFingers` (`khy/EdgeFingers.h`, task 121c) puts the fingers of a
hand that holds a ledge, a wall top or a crate's rim on the edge. The held
corner is an `EdgeSolid` (a point on the edge, the top's normal `up`, the
face's normal `out`; its `distance` is signed and round over the lip).
Each finger bends knuckle first, as `wrapFingers` does, but both ways: a
finger above the top curls until its pads touch it (pressed in by
`squeeze`, 1.5 mm), a finger in the block opens until it is out, and a
finger that can't reach the block keeps the clip's bend. Joints stay in a
person's range and, as drawn, turn at most `maxSpeed` (9 rad/s curling,
`openSpeed` 15 opening) with `maxAccel`, so catching and letting go never
flick. `apply(model, pose, hand, side, edge, hold, dt, world)` runs after
the arm IK; `hold` 0 brings the clip's fingers back. `measure` and
`contact` report each finger's gap and depth.

The starter player (`games/template/animation/PlayerFingers.cpp`) puts the knuckles
on the lip in the braced hang and the fingers on the top with it;
`KHY_EDGE_FINGERS=0` turns it off, and `KHY_ANIM_STATS=1` logs "fingers on
the edge" lines.

## Trying it

```sh
# Tennis, looking at the hands on the racket
KHY_TENNIS_BOTS=1 KHY_TENNIS_CLOSEUP_DISTANCE=1.5 ./games/tennis
# Climb Race, close behind the climber, and the hands-on-holds report
KHY_CLIMB_AUTOPILOT=1 KHY_CLIMB_CLOSEUP=1.6 KHY_CLIMB_QUIT=60 ./games/climb_race
```

## Tests

`tests/test_body_shape.cpp`, on the UAL mannequin (CC0, in
`assets/animations`): the fit matches the mesh, the animated arms are not
inside the body, six goals per arm that plain IK reaches through the body
(10 to 16 cm deep) come out clear, a hand aimed into the body stops at its
skin, a held stick stays out of the body, the palm faces where the
fingers curl, the fingers close on a handle without going through it, and
an item goes where the hand holds it.
`tests/test_edge_fingers.cpp`: fingers curl onto a top, open out of the
block, keep the clip far from it, stay under the joint speed limits
catching and letting go, and get the clip's fingers back after.

## Holding it right: items.json "hold" and the Inspector

An item that is held in a hand says how in its `items.json` entry, in the item's own space (the mesh the game draws):

```json
{ "id": "rifle", "equip": ["RightHand", "Back"],
  "hold": { "point": [0.02, 0.07, 0], "forward": "+X", "palm": "+Z", "radius": 0.016, "length": 0.06 } }
```

- `point`: where the middle of the palm goes, on the handle (metres from the item's origin).
- `forward`: the way the working end points (a rifle's muzzle, an axe's head, a blade's tip): `"+X"`, `"-Y"` ... or `[x, y, z]`.
- `palm`: the way the palm faces through the handle (an axe's flat side). It is made square to `forward`.
- `radius` and `length`: the handle's radius and half length; the fingers close round them.
- `kind`: which fingers close. `"power"` (default): all four, for a handle, an axe, a ball. `"pinch"`: thumb and index finger only, for a
  small thing (a key, a card). `"trigger"`: the index finger stays out along the frame and the other three close, for a rifle or pistol.
- `boxes`: for a grip that is not a round handle (a pistol grip, a flat plate), a list of `{ "centre": [x, y, z], "half": [x, y, z] }` blocks in the item's space.
  The fingers stop on the block's surface, like on the capsule. Each `half` size must be above 0.

In the editor (no code): select the item, Inspector > Interactions > **Held in a hand**. For a weapon or a tool (its prefab Kind, or a weapon or tool tag) the block has a **Grip** dropdown (Power, Pinch, Trigger) and **Grip blocks** (+ Add, Remove, Centre, Half size). Blocks draw in the scene view as boxes. **Move** on a block puts handles on it in the scene view: drag the arrows to move it, press R (Scale) and drag to size it; Ctrl+Z takes a drag back. They are saved as `hand` on the first grab point and `grip_blocks` in the game's interactions.json; `applyInteractionGrip()` (khy/Equipment.h) copies them to an `ItemGrip`. A game has to call it for its held items to use them: the showcase's items.json `hold` is still what the showcase reads.

On a rig with a shared finger chain (Synty POLYGON has `IndexFinger_01..04` and one `Finger_01..04` for middle, ring and pinky) those three
fingers curl together as one: `"pinch"` then curls that chain too, and `"trigger"` keeps only the index out.

Not given: the item's origin, `+Y` forward, `+Z` palm, as before. For a model placed in the editor the same three things are in
the Inspector under **Interactions > Held in a hand** (Points to, Top, Palm at, Turn grip to match, Flip) and in the Assets view
(**Which way it points**, **Where a hand holds it**); they live in the game's `interactions.json`.


### Looking at the hands up close

`KHY_DEMO_ITEMS=hold` takes one picture per held item (see "Holding it right"). `KHY_DEMO_HOLD_PIVOT=0.8` (metres) aims the camera at hand height
instead of the head, with `KHY_DEMO_HOLD_ZOOM=0.9`, `KHY_DEMO_HOLD_PITCH=20` and `KHY_DEMO_HOLD_YAW=40` for a close-up. What this showed (2026-11-25, the
mannequin): the fingers are separate and curl over a handle or grip until they touch the item's capsule. A ball sits wrong when its centre is not at the
palm: the grenade's `"hold"` has `"point": [0, 0.035, 0]` so the fingertips rest over it, and `radius` matches the ball (0.042) with a short `length`.
