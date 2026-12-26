---
id: animation/a-hard-hit-bounces-the-swing-back
title: "A hard hit bounces the swing back"
area: animation
kind: technique
status: open
date: 2026-12-01
tasks: [158]
tags: [swing, strike, impact, rebound, hit-feel, kreative-destruction, shared-player]
what: "Kees: hits should feel chunky; hitting something hard gives feedback, a mini bounce. A swing at a wall stopped dead (or bounced a fixed 12 degrees, whatever it hit)."
why: "The two-handed swing's wall stop (TwoHandSwing solid, recoilDegrees) was one size for every material, and a one-handed strike played on through the hit."
how: "PlayerBody::rebound(amount 0..1, seconds): a two-handed swing goes back amount x its wind-up's arc over seconds (the wall stop's quarter-sine ease out, then to the carry; the swing's own settings put back when it ends); a one-handed strike's clip plays backwards that share of the way to its wind-up's end, easing out, then hands the arms back to the walk. Called before the hit (the game times its hit from the press; an aimed swing walks to its stance first) it waits up to 1.5 s for the swing to reach it. Lua player.rebound(amount, seconds) in KD, CB and the template. The game picks the amount per material (KD: concrete 0.35, steel 0.45, wood 0.1, cardboard 0)."
purpose: "Hard things push the tool back, so a hit reads as a real contact."
proof: [games/template/animation/PlayerBody.cpp, games/template/animation/PlayerBody.h, engine/include/khy/TwoHandTool.h]
source: "Kees 2026-12-01 (hit feel questions); TwoHandSwing D-51 wall stop (ours)"
related: [animation/a-carried-piece-has-four-grips]
---

[theory] until a PC run: the cloud has no sledge model, so KD's sledge hits land without a two-handed swing on the body ("rebound ...: nothing swinging" in the log), and the bounce could not be seen there. PC check: KD sledge on concrete and wood, log line "rebound 0.35 over 0.12 s: two-handed swing at ..".
