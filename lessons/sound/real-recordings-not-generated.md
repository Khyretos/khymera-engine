---
id: sound/real-recordings-not-generated
title: Use Kees's recorded sounds, never generated ones
area: sound
kind: direction
status: standing
date: 2026-11-13
tasks: [145, 145b]
tags: [sound, library, recordings, synthesis, licence, silent hill]
what: "Every game sound comes from Kees's own sound library through named sound events. No new generated (synthesized) sounds. Never use the Silent Hill folder: it is ripped from a commercial game."
why: Kees finds the generated sounds horrible; real recordings sell impacts, steps and ambience.
how: Games call AudioModule::playEvent with event names (impact.metal, ui.focus, gun.rifle, tree.chop); a local mapping file picks his files; a CI check fails on new synthesis and on the Silent Hill folder.
purpose: When a game needs a sound, add or reuse an event and map it to a recording; never synthesize one in code.
kees: Also i have thousands of sounds and effects start using them because the generated ones are horrible
source: Kees 2026-11-13 17:56
settings:
  - name: KHY_SOUNDS_DIR
    default: assets/sounds up the tree
    range: a folder or off
    does: where the mapped sound files are; off = silent
  - name: KHY_GENERATED_SOUNDS
    default: 0
    range: 0 or 1
    does: 1 allows the old synthesized sounds (for comparisons only)
proof: [showcase/sound/task145b/board/]
related: [sound/match-sound-names-by-whole-words, sound/route-sounds-through-events]
---

## Rules that came with it

- The files stay local (like the Synty packs) and are never committed; licences are checked per pack.
- Credit is needed for lolurio, Helton Yan and JDSherbert; Shapeforms files must not be extractable;
  AlkaKrab music needs permission only for an open-source game; the AI-generated free-ambience-loops
  pack is dropped; 8 packs without a licence in the zip wait for Kees to name their store.
- A missing event is silent plus one log line, so a missing pack is obvious.
- Allowed synthesis: car, plane and vehicle engine notes (until the mixer can pitch a recorded loop).
