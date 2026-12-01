---
id: animation/a-held-things-still-arm-lets-go-to-climb
title: A held thing's still arm lets go when the body climbs, hangs or vaults
area: animation
kind: fix
status: queued
date: 2026-12-01
tasks: [rule]
tags: [climb, mantle, hold, still, tool, hammer, hands, edge, HoldInHand]
what: "Climbing a 2.1 m block with the claw hammer in hand, the hammer's arm stayed hanging at the hip the whole climb, 24-28 cm off the edge, while the other hand gripped the top. With a held thing that names no still bones the same climb put both hands on the edge."
why: A climber reaches for the top with both hands. A hand left hanging reads as a broken climb, and the body is then pulled up by one arm.
how: "The held thing's 'still' bones (interactions.json, Animation Studio > Hold in hand) keep the standing arm only on the ground or in a jump, as the hold itself does (poseHeld). In a climb, a hang, a vault, a ladder or a wall run the arm is the clip's and the edge grip's; the tool stays in the hand and follows."
purpose: Any layer that pins a limb for a held thing (still bones, hold poses, carry arms) is a ground layer. Moves that need the hands (climb, hang, vault, ladder) take the limb back.
kees: (the KD 2.1 m climb asked for both hands against the edge)
source: The PC run of KD tests/climb_high.lua, 2026-12-01 (claw 281 mm walking, 243 mm running; stand-in tool 31 mm)
settings:
  - name: KHY_OPTION_HOLD (climb_high test)
    default: none
    range: 1 or low
    does: "holds the magnet stand-in in the right hand (1 up; low held low as the claw hammer, without its still bones)"
proof: [games/kreative_destruction/tests/climb_high.lua]
related: [animation/hold-a-tool-by-its-grips, animation/layers-must-not-pop-the-pose]
---

## How it was found

The PC run had three variants. The claw hammer (low, tilted 110 degrees, still arm) missed the edge by 24-28 cm with the
right hand. The magnet held up reached it (31 mm). In the cloud the magnet held low and tilted like the claw also reached
it (20 mm), so the low hold was not the cause. What was left was the claw's own entry: `"still": ["upperarm_r",
"lowerarm_r", "hand_r"]`, which HoldInHand applied in every state, a climb too.

## The rule

`HoldInHand::apply(..., allowed)` gets `allowed = false` outside Ground and Air (PlayerBody.cpp). Its weight then drops,
and comes back over a quarter second once the body is on the ground again.
