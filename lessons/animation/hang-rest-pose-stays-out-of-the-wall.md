---
id: animation/hang-rest-pose-stays-out-of-the-wall
title: "Hanging: the body stays out of the wall and the arms within reach"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122c, 122e]
tags: [hang, ledge, wall, clipping, shoulders, reach, mixamo]
what: "In the hanging rest pose the body went through the wall and the shoulders looked dislocated: the hands were on the edge, but the arms were stretched past their length to reach it."
why: "Kees hates clipping, and a stretched arm reads as a broken shoulder at once. The hang clip was made for another wall and another grip height, so it never fits the edge as it is."
how: "Each hanging frame, fit the whole body before the IK: (1) push it out along the wall's normal until the trunk, thigh and knee capsules are in front of the wall face under the edge (5 mm squeeze allowed; the feet stay on the face); (2) move it toward the grip until each shoulder is within 97 % of its arm's length of where the hand holds (the edge, 3.5 cm up, 2 cm out), twice so the second pass sees the first, never back into the wall. Ease the reach part in at 14/s and out at 8/s so hanging starts and ends without a pop; the out-of-the-wall part follows the clip unblended (task 122e: eased, it arrived late and the knees were 7.2 cm in the wall as each clip blended in). Then the hand IK only bends the arm, it never has to stretch it."
purpose: "Any pose that holds on to something (hanging, climbing, pulling): fit the body to the holds and the wall first, then let the IK bend the limbs."
kees: "the rested position of when the player is hanging is completely clipping through the wall and the shoulders are dislocated."
source: Kees 2026-11-15 00:26 UTC, on the starter game's ledge after 121c
settings:
  - name: KHY_HANG_FIT
    default: KHY_ANIM_WEIGHT (1)
    range: 0 or 1
    does: fits the hanging body out of the wall and the shoulders within the arms' reach
proof: [showcase/3d-gameplay/task122c/]
related: [animation/ledge-hang-hands-on-the-edge, animation/fingers-on-the-ledge-lip, feel/no-clipping]
---

## Measure

`KHY_ANIM_STATS=1` logs "hang fit": how deep the drawn body is in the wall
at worst and how far a shoulder is past its arm's reach, next to what the
clip alone would give. Both should be about 0 with the fit on.

## Check on the PC

The fit runs only with the Mixamo hang clips (assets/animations/mixamo/,
local only); without them the hang uses the stand-in pose, which was never
in the wall. `tools/anim_weight/record_122c.sh` records the hang from the
side (`KHY_OPTION_FINGERS_CAM=wall`) and saves stills of the rest pose.

## Soucouyant result (2026-11-15)

Merged with 122c on soucouyant (PC batch 16, HEAD 666cfb8f, 2998 pass, 0 warnings). 122c landed in part: the checks that still failed on soucouyant went on to 122d, so look there before calling this fully solved.

## Soucouyant result, 122d (2026-11-15)

Better but still failing after 122d (PC batch 20, HEAD 1ae813f2, 3041 pass): the hang is 7.2 cm in the wall (was 9.9), and the knees and feet still touch the wall. Goes on in 122e.
