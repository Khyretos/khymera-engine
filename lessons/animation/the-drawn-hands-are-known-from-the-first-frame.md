---
id: animation/the-drawn-hands-are-known-from-the-first-frame
title: "The drawn hands are known from the first frame"
area: animation
kind: fix
status: open
date: 2026-12-01
tasks: [158]
tags: [hands, gestures, lua, chaos-buddies, shared-player]
what: "CB on the PC: player.hand() gave nil during a slap swing."
why: "PlayerBody::pose reports the drawn hands to the gestures (reportHand) only for limbs it has looked up, and only contactIk looks them up, which runs once the feet follow the clips. A body that swings before that never reported a hand, and the report is never cleared, so nil meant it had never run at all."
how: "pose() finds hand_l and hand_r by name for the report while contactIk has not run yet."
purpose: "Scripts can ask where a hand is from the first frame the body is drawn, whatever the body is doing."
proof: [games/template/animation/PlayerBody.cpp]
source: "CB thread report 2026-12-01"
related: [animation/a-carried-piece-has-four-grips]
---

[theory] until a PC run: CB's slap right after the spawn should give a hand position, not nil.
