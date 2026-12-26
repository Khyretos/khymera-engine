---
id: animation/crawl-keeps-its-still-frame-until-up
title: "Getting up from a crawl: the still frame stays until the crawl has faded out"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122h]
tags: [crawl, pop, blend, getting-up]
what: "Standing up out of the crawl the pelvis, thighs and arms turned 31-49 degrees in one frame, and the crawl meter showed a limb at 10.3 m/s (limit 6)."
why: "A body that snaps as it stands up is the kind of pop Kees sees at once."
how: "The crawl is drawn over one still frame of the clip, taken afresh each frame until the crawl is half in (122e), because the first frames are still the upright walk. Fading out, the weight passed under that half again and the still frame was swapped for the live clip (the walk by then) in one frame, half blended in. Now once the crawl has been half in, the still frame stays until it has faded out completely."
purpose: "games/template's crawl (PlayerCrawl), any blend over a frozen base pose."
kees: "(no quote: found in the PC run's log)"
source: "122g PC route log (2026-11-15 19:00 UTC): frame 4930."
settings:
  - name: Crawl::Settings baseUntil
    default: 0.5
    range: 0 to 1
    does: the still frame is retaken until the crawl is this far in (only on the way in)
related: [animation/crawl-through-low-spaces, animation/a-held-foot-settles-onto-the-ground]
---

## Lesson

A rule that is right on the way into a blend ("take the base afresh until
half in") can be wrong on the way out. Give it a direction.

## Proof

Cloud, walk_demo from the gap through the crawl to the run (1500 frames):
crawl limbs at most 9.54 -> 4.23 m/s. Unit test
PlayerCrawl.StandingUpIntoAnotherClipDoesNotPop.

## Soucouyant result (2026-11-16)

Merged at 17d7d978 (0 warnings, 3184 pass). check_log passes for route, end, throw, riser and settle-after. Proof: showcase/3d-gameplay/task122h/. Crawl at 5.97 m/s; no stand-up pop.
