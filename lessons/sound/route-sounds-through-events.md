---
id: sound/route-sounds-through-events
title: Route every sound through a named event
area: sound
kind: technique
status: merged
date: 2026-11-13
tasks: [145]
tags: [sound, events, audio, data file, playEvent]
what: Swapping synthesized sounds for recordings needed almost no demo changes, because sound calls were already in a few central places.
why: Then 'use my library' is a data change, not a code hunt.
how: One event name per call, built from the material or earcon name (impact.metal, ui.focus), mapped by a data file; a check stops new code from making its own sounds.
purpose: A game names its sounds as events from the first line of code.
source: job sheet TEST-145
settings:
  - name: assets/sounds/sound_events.yaml
    does: the local event-to-file mapping (git-ignored)
related: [sound/real-recordings-not-generated]
---

## Lesson (tested)

The engine's sound calls were already in a few central places (playImpact, playFootstep, playEarcon, the
breaks and the mood ambience), so swapping synthesis for recordings did not need every demo touched. The one
demo that made its own sounds (the showcase's guns and trees) was the only code to change, and a check now
stops new ones.
