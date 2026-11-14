---
id: animation/hands-stop-at-surfaces
title: Hands stop at the surface and grip real edges
area: animation
kind: fix
status: merged
date: 2026-11-14
tasks: [122b, 132e, 121c]
tags: [hands, grip, lantern, contact, grab points, clipping, jackhammer, ledge]
what: The hand went inside the lantern while picking it up. A hand must stop at the object's surface with only a small squeeze and hold a real grip point or edge from the object's geometry or collider.
why: A hand slotting through an object reads as a bug and breaks the feel of weight and contact.
how: The pick goes to the grip (Equipment::handFor, an upright carry frame) instead of the object's middle, a keep-out box stops the hand at the surface, and the grab waits until the hand is within 2.5 cm.
purpose: Every grab, carry or tool hold in a game uses grip points; check each new prop's grip close up.
kees: The hand is inside of the lantern ... a bounding box cannot go through another bounding box unless specific requirements or rules are applied.
source: Kees 2026-11-14 17:31; 132e and 121c are the same rule for the jackhammer and the ledge fingers
settings:
  - name: KKE_SKIN_PINS
    default: 1
    range: 0 or 1
    does: pins the Synty skin's hands and feet to the mannequin's ends
  - name: grab distance
    default: 2.5 cm
    does: the grab completes only when the hand is this close to the grip
proof: [showcase/3d-gameplay/task122b/]
related: [feel/no-clipping, animation/human-joint-limits, animation/ledge-hang-hands-on-the-edge]
---

## Cause (lantern)

The pick went to the lantern's middle, so the hand had to pass through the glass to get there.

## Still open with the same rule

- 132e: both hands sit wrong on the Synty jackhammer's handles (check the handle slots and the
  model's bounds).
- 121c: the fingers sit a little off the ledge lip in the hang.
- 157: shelf items must be picked up without the hand passing through them.

## Earlier lessons (122)

A pick-up must step up to the item first (the hand missed a lantern 1 m away; the tests used 0.4 m).
A wall touch whose weight ramps with distance leaves the hand hanging mid-air: go full weight inside
the reach. A grab callback that reads bones before CharacterIk gets the clip hand, not the IK hand.

## Soucouyant result (2026-11-14)

The hand inside the lantern went from 126 mm to 3.5 mm (merged at df8010cd).
While she lifts it at 2.4 s the lantern still passes through her chest:
the carried object needs the same no-penetration rule against the body
(task 122c).
