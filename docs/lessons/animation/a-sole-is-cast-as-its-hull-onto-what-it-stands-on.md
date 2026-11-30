---
id: animation/a-sole-is-cast-as-its-hull-onto-what-it-stands-on
title: "A standing sole is cast as its hull onto what it stands on"
area: animation
kind: fix
status: open
date: 2026-11-30
tasks: [241]
tags: [feet, sole, stairs, shape-cast, contact, stairs-proof]
what: "Kees 2026-11-30: a left heel clipped through a stair's edge while the right foot was planted. Jump proof: 218 frames with a sole over 5 mm into what it stands on, heels 2-4 cm; the stairs proof 1696."
why: "Feet were placed by a few rays down the foot's middle (FootPlacer) or a profile along the walk (StairGait). A sole across an edge with its ball over the tread below sank its heel into the tread above: no ray was under the heel."
how: "CharacterIk takes the sole's points from the mesh (vertices skinned to the foot and toes, lowest 1.5 cm). After the feet are placed, each standing foot's heel half and ball half are cast down as convex hulls (RigidWorld::castConvex) from soleMaxLift over the ankle; the lower half's need lifts the foot, the rest turns it about that half, less solePress (0.5 mm, Kees). Jump proof 218 to 17, stairs 1696 to 224."
purpose: "Every standing foot rests on the first thing its sole touches, never through an edge, whatever placed it."
proof: [engine/src/animation/procedural/CharacterIk.cpp, engine/src/backends/jolt/JoltWorld.cpp, tests/test_rigid_world.cpp]
source: "Kees's picture of the stair edge; RIL contact research (a sole hull cast: 0% clip, 0% float)"
related: [animation/a-stair-foot-reaches-from-where-the-body-will-really-be]
---

[theory] until a PC run (cloud runs, 320x180). One hull for the whole sole first (290 left on the stairs): walking down, the landing foot's ball was on the tread below and its heel 9-13 cm inside the step above, deeper than a lift may go. Casting heel and ball apart and turning the foot about the lower half gives the forefoot landing people make going down. Cost: about 4 us a cast on the cloud machine (the hull is built each time), 4 casts per character per frame. What is left (toes 2-20 cm in, the quick turns walking up) is a foot put a whole step off by the gait with the stair gait off: the stairs work, not the sole. KHY_NO_SOLE_CAST=1 turns it off for an A/B run; stairs_proof.sh KHY_PROOF_CAM=feet films the feet close up. PC run (2026-11-30): problem frames 186 to 17, sunk 8 to 0, worst 159 to 55 mm; left were toes on the long jump onto the stairs and the jump down. Two causes: a landing foot the foot lock was still moving to its hold was not cast (55 mm), and turning the foot about the ball half's middle pushed the toe tip past it down (2-3 cm). Now every foot that is down is cast, and the foot goes up by the most any point of the half it turns about went down. Cloud: jump proof soles 17 to 0, stairs 111 to 2. Twitch frames stay up about 20 (98 to 117 in 860 frames: the foot's turn snaps as its contact moves across an edge); easing the lift up over two frames took only 5 off and let 23 stair soles back in, so it was dropped.
