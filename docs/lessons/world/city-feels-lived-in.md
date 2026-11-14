---
id: world/city-feels-lived-in
title: "A city feels lived in: varied buildings, a suburb, physical items"
area: world
kind: direction
status: open
date: 2026-11-14
tasks: [156, 157, 31b]
tags: [city, buildings, suburb, procedural, shelves, items, profiles, watch dogs]
what: Every building looked the same and there was no suburban area. Shelves were one model with the items baked in. Kees wants varied shapes and sizes, a suburb, and individual physical shelf items you can grab, Skyrim/Fallout style.
why: The city sim needs an overview and a walk-around mode where the player interacts and sees citizen profiles (Watch Dogs style); sameness and fake items break that.
how: "Planned: 156 builds buildings procedurally from the Synty modular pieces (footprints, heights, roofs, setbacks, facades; Mueller et al. 2006 CGA shape grammar, Parish and Mueller 2001) plus a suburb with a seed setting; 157 places the empty shelf shells and the separate item models as sleeping physics bodies."
purpose: "Any town in a game: vary the buildings and make the things people would touch real objects."
kees: every building is the same. I don't know if you need maybe some papers on how to make buildings ... there's also no suburban area, so things like that can make the city more lively.
source: Kees 2026-11-14 18:25
related: [world/citizens-never-overlap, animation/hands-stop-at-surfaces, feel/game-vision]
---

## Done when (from the task list)

- 156: overview and walk videos showing the variety and the suburb, a seed setting, frame time against
  16.7 ms.
- 157: a video of the player picking items off a shelf; physics cost with all items asleep is tiny;
  hands do not pass through items (the 122b rule).
