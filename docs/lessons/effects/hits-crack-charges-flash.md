---
id: effects/hits-crack-charges-flash
title: "A hammer hit sprays chips and dust; a charge flashes, burns and leaves a cloud"
area: effects
kind: technique
status: queued
date: 2026-11-25
tasks: [218, 225]
tags: [hammer, c4, explosion, flash, light, dust, chips, crack, demolition]
what: "Cracking hits only played a shockwave ring and a C4 the general explosion: no chips off the wall, no flash lighting the scene, no lingering dust where the wall was."
why: "Kees 2026-11-24 22:47: cartoony and violent; the hammer cracks the wall over a few hits, the C4 is an explosion far stronger than the hammer."
how: "Two built-in effects: wall_crack (chunky chips sprayed out along the hit's normal, a dust puff) and demolition (a white flash glow, a fireball, a ground ring, sparks, chunky shards, a low dust cloud and a rising smoke column). light.flash{pos, color, intensity, range, seconds} lights the scene for a moment and goes by itself (intensity x the square of the time left)."
purpose: "Every hit on a wall and every explosion: melee tools, guns on stone, charges, grenades."
kees: "it should be very cartoony, very violent"
source: "Kees 2026-11-24 22:47 (voice note relayed by the coordinator). The engine side; a game plays them (Chaos Buddies items.lua)."
settings:
  - name: light.flash intensity / range / seconds
    default: "8 / 12 / 0.3"
    range: "- / m / s"
    does: how bright the flash starts, how far it reaches, how long until it is gone
related: [destruction/hammer-cracks-then-bursts, destruction/blast-throws-pieces-out-not-along]
---

## Lesson

Sell a hit with what flies off it: chips along the normal and a puff of
dust on every crack, so the wall reads as hurt before it breaks. Sell an
explosion with light first (a flash that lights the scene for a few
frames), then fire, then what it threw, then the cloud that hangs where
the wall was.

## Proof [theory]

Not yet looked at in frames: the cloud run of Chaos Buddies with the effects comes next.
