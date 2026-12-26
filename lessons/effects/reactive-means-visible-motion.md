---
id: effects/reactive-means-visible-motion
title: "\"Reactive\" means motion you can see, caused by actions and wind"
area: effects
kind: direction
status: standing
date: 2026-11-12
tasks: [96, 96b]
tags: [mist, smoke, reactive, gust, wind, wake, video]
what: "A reactive effect shows visible motion caused by what happens: an axe swing throws a gust, a run leaves a wake, the wind drifts it. A static cleared circle round the player is not reactive."
why: Kees compared the mist to the reactive smoke in Counter-Strike 2 and the Ocarina of Time remake; a circle that follows the player felt dead.
how: Any game can fire a gust (place, direction, strength, radius) from Lua or C++; movers leave wakes; weather wind feeds the drift. The proof video shows the cause and the motion.
purpose: When a game adds smoke, mist, grass or water that should react, film the cause and the reaction together.
kees: it just has an area around the player
source: Kees 2026-11-12 11:05 (mist-demo-walk.mp4)
related: [effects/mist-reacts-to-actions-and-wind, effects/mist-moves-heavy-not-like-water, testing/a-reactive-effect-needs-proof-it-was-reached]
---

## Kees's three looks at the mist (2026-11-12)

- 00:34 a top-down test picture "does not say anything to me": show a character in a real demo.
- 08:11 it looks nice but does not react to the player.
- 11:05 only a clear area round the player; no reaction to the axe, no movement with wind or the
  player's speed; rings visible from above. "The Mist looks great as a general look."
