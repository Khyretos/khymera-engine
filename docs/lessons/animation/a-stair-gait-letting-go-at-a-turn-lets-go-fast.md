---
id: animation/a-stair-gait-letting-go-at-a-turn-lets-go-fast
title: "A stair gait that lets go at a turn about lets go fast"
area: animation
kind: fix
status: queued
date: 2026-12-20
tasks: [G172]
tags: [stairs, turn, feet, fall]
what: "Turned about on a flight from a walk up into a walk down that is a jog for the gait (the clip's legs), StairGait let go and eased its weight out at blendOut (3/s)."
why: "For about 10 frames the feet stayed 0.6-0.9 where the walk up had set them while the body turned over them: toes 7-15 cm into the risers, the feet crossed 3 cm, and walk_demo's fall rule dropped the body (the folded sit on the stairs, stairs proof c53eef97d at 46.65 s)."
how: "A let-go after a turn about mid-flight (m_sinceTurn under 0.6 s) fades at the turned-over rate (20/s), as when the body turns over its feet. KHY_STAIR_TURN_LETGO=0 = before."
purpose: "Quick turns on stairs hand the feet to the walk at once, so they step round instead of being held crossed."
proof: []
---

G172 round 2 (stairs proof on c53eef97d, KHY_STAIR_TRACE): at the three quick turns from going up into a walk down (trace
f2620, f2789, f3205) the stair gait weight went 0.95, 0.90, 0.86 ... 0.61 (blendOut) after the jog-down choice set m_active false.
The toe-in-riser frames over 2 cm with the weight between 0.6 and 0.9 are those turns; at f2796 the verifier saw the legs crossed
and walk.lua's fall rule (KHY_OPTION_FALLAFTER 0 in proofs) took the body down. Test
`StairGait.TurnedAboutIntoAJogDownLetsTheFeetGoAtOnce`.
