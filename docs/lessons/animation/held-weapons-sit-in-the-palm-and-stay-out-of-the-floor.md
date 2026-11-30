---
id: animation/held-weapons-sit-in-the-palm-and-stay-out-of-the-floor
title: A held weapon sits in the palm, stays out of the floor, and its blade touches what it hits
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [175b]
tags: [combat, weapons, grip, clipping, floor, handedness, knockdown, get-up, hitboxes, timing, facing]
what: "In the 175 sparring video the partner's sword stood through the floor at rest, the partner sat on the floor for good after a knockdown, a left-handed fighter still held the sword in the right hand, the blade never touched the body it hit, the arms flailed and the partner had its back to you."
why: "Kees hates clipping, and a weapon in the floor or a body that never gets up breaks the fight at a glance; a left-handed fighter has to look left-handed."
how: "Hold the weapon by its handle in the measured palm (khy::weaponGrip), blade out past the thumb; every frame turn it about the handle just far enough that neither end is under the feet (khy::liftHeldOffFloor); carry in the hand the fighter uses (player.hold{hand}) and let the swing clip drive that arm; play a get-up clip the moment combat has the body up again; hurt boxes on the bones and the blade as the hit capsule; time the clip so its strike (hand furthest forward while moving) is mid active window; stand at blade reach; never mirror a one-hand clip onto the empty hand; turn a model by its own front (models.front)."
purpose: "Any game that puts a sword, axe, torch or tool in a character's hand: grip from the hand, guard against the floor, and hand the arm to the swing clip while it plays."
kees: "the partner's weapon goes through the floor at rest (175 PC run, 2026-11-15)"
source: "Task 175's PC run (batch 23, showcase/3d-gameplay/task175/); fixed in task 175b (ScriptCombat.cpp, PlayerBody.cpp, sparring.lua)"
settings:
  - name: combat.wield grip
    default: 0.12
    range: 0..1
    does: "where on the weapon's long side the palm holds it (0 = the pommel end); 0.12 is a one-hand sword's handle"
  - name: combat.wield handle
    default: "0.02 m"
    range: 0.005-0.06 m
    does: how thick the handle is, so the palm sits on its skin, not inside it
  - name: kHeldFloorClearance
    default: "0.02 m"
    range: 0-0.05 m
    does: how far above the fighter's feet the tip and the pommel stay; the item turns about the handle only as far as that needs
  - name: player.strike hitAt / anim.strikeAt
    default: "windup + active / 2"
    range: "rate clamped 0.4-3"
    does: "the clip's strike (khy::boneStrikeAt, measured on the hips for an arms layer) lands at this time, in the middle of combat's active window"
  - name: sparring spacing
    default: "0.35 m + 0.7 x blade length (0.95 m for the 0.85 m sword)"
    range: 0.8-1.4 m
    does: "how far apart the fighters stand; at 1.4 m the tip passed 0.5 m short of the body"
  - name: player.hold hand
    default: right
    range: left or right
    does: which hand carries; the sparring hall's HAND=left uses left
proof: [tests/test_weapon_grip.cpp, showcase/3d-gameplay/task175b/]
related: [animation/weight-means-intention-not-slowness, effects/held-flames-burn-in-the-basket]
---

## What happened

Task 175's PC run (2026-11-15): the sparring partner's sword hung from its wrist bone by the model's
own origin with the model's +Y out of the bone. With the arm down at rest the blade pointed straight
down from a hand about 0.75 m up, so a 0.85 m sword stood about 10 cm into the floor. After a
knockdown the partner played Death01 and never left it: combat got it up after its knockdown time
(1.8-2.2 s), but the script only changed the body's loop when the loop it wanted changed, and it
wanted the same stance loop as before the fall. And `HAND=left` mirrored the swings, but the player
still carried the sword in the right hand, held up where a torch is carried by the arm IK, so the
empty left arm swung.

## The fix

- `khy::weaponGrip` (ScriptCombat.cpp): the handle (`grip` of the way up the model's long side,
  `khy::modelHeldShape`) goes in the palm `khy::Equipment` measures on the body's skin, the blade out
  past the thumb, as the starter player holds what it carries. `combat.wield` uses it whenever the
  script gives no offset or turn.
- `khy::liftHeldOffFloor`: after the item is placed, the blade's direction may point down only so far
  that the tip stays 2 cm above the fighter's feet and up only so far that the pommel does; it turns
  about the handle, keeping its heading. `combat.info(id).weaponLifted` counts the frames.
- `player.hold(model, {hand = "left"})` (PlayerBody: `holdHand`, the equip slot, the IK side, the
  palm, the fingers, the arm's keep-out capsule all follow the hand). While `player.strike` plays the
  carry's arm IK is not set, so it fades out and the clip swings the arm with the weapon in it.
- sparring.lua: the fall (`Hit_Knockback` or `Death01`) holds while the partner is down; the frame
  combat has it up, a get-up (`LayToIdle`, `KipUp`, or through `Crouch_Idle_Loop` with UAL 1 alone)
  plays before the stance loop is allowed back; the body doesn't slide while it is down.

## Then the blade (Kees, spar video: "i dont see the knife touching the character", "the hitboxes need to be exact")

Measured in the cloud run with a debug print of the blade capsule against the target's hurt boxes:
the bodies stood 1.4 m apart and the nearest the blade came was 0.5 m; and during the active window
the hand was still behind the swinger, because the clip's strike came after it. Three more things
were wrong: the partner's model faced away (UAL's mannequin faces -Z in its file, its yaw took +Z),
a one-handed swing "from the left" mirrored the clip so the empty hand swung, and the "fastest moment
of the hand" is beside the hip, past the target. Fixes: `combat.body` (hurt boxes on the bones),
the hand's strike = furthest forward while moving at a third of its top speed or more, measured
relative to the hips because the arms' layer is masked from spine_01 and rides the stance's hips,
clip rate = strike / (windup + active/2), spacing from the blade length, `models.front` for the
partner's yaw, no mirroring for `one_hand`. The cloud run after: 12 blade contacts in 21 s for each
hand, including the partner's own swings, a block, a parry and two knockdowns with get-ups.

## How to check it

`WeaponGrip.AtRestStandingOrLyingNeitherEndGoesThroughTheFloor` samples Idle_Loop, Sword_Idle,
Walk_Loop and Death01 on the UAL mannequin with an 0.85 m sword: the 175 way puts the tip under the
floor in some frames (the test asserts it does), the new grip and guard never do.
`WeaponGrip.TheHandleIsInThePalmAndTheBladePastTheThumb` checks the grip for both hands.
`WeaponGrip.ASwingsStrikeIsWithTheHandOutInFront` checks the strike time on the whole body and on the
hips; `Moveset.DirectionsAndHandedness` that a one-hand clip keeps its side. On the PC the
three sparring videos are filmed again (showcase/3d-gameplay/task175b/) and the log says "the partner
gets up" after each knockdown.

## Lesson

Put a held thing where a hand holds it (its handle in the measured palm), not at the wrist bone by
the model's origin; then keep both ends out of the floor every frame, because some pose will always
put them there. When a clip owns a move (a swing, a get-up), let it own the limb: stop the carry IK
and play the next clip on the state change, not on a loop change. For a hit to look exact, measure it:
print where the blade is against the body in the frames the hit is tested, then time the clip and
space the fighters to that, and check which way the model faces in its own file.

## Soucouyant result (2026-11-15)

Merged in PC batch 28 at 484c4165 (3087 pass, 0 warnings): the sparring partner faces you, blades meet bodies and dropped weapons rest on the floor. Videos /media/development/Software/khymera-engine/showcase/3d-gameplay/task175b/. Open: the Polytope weapons are not picked up yet (task 202).
