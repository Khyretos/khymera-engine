---
id: sound/match-sound-names-by-whole-words
title: Match sound files by whole words and pack kind
area: sound
kind: fix
status: merged
date: 2026-11-13
tasks: [145b, 175b]
tags: [sound, mapping, matcher, music packs, words, library]
what: "The sound mapper picked wrong files: 'back' in 'feedback', 'ball' in 'fireball', 'iron' in 'environment', and music tracks won the ambience slots on length alone."
why: A wrong sound is worse than none; Kees listens to every event.
how: Whole-word rules with a few endings, music packs never used for effects or ambience, the AI-generated ambience pack excluded, per-pack licence notes; and a dry run of the rules on the PC's real file list in the cloud.
purpose: Map any game's sounds with tools/sounds/map_sounds.py and listen with sound_board.py.
source: 145 PC run 2026-11-13 22:00
settings:
  - name: tools/sounds/sound_rules.json
    does: word rules, pack preferences, packLicences, fallbacks, pins
proof: [showcase/sound/task145b/board/, tools/sounds/test_map_sounds.py]
related: [sound/real-recordings-not-generated, sound/route-sounds-through-events]
---

## Lesson (tested)

Substring matching looked forgiving and was the root of most wrong picks, and letting every pack compete let
music tracks win the ambience slots. Whole words plus asking "what kind of pack is this" before "what does
the file say" fixed all of them; running the rules against the PC's real file list (an index, no audio) let
the cloud see the picks before the PC spent a run. Test a matcher on the real names, not on names you imagine.

Result: 48 of 48 events from Kees's own recordings.

## Task 175b: the file's own name, not its folders

175's PC run picked "Truck Body Movement Interior" for weapon.hit (by "body") and "Bow Blocked 1" for
bow.shot (its folder "Bow Attacks Hits and Blocks" says "attack"); "Hack and Slash" made a metal impact
a swing, and weapon.shield found nothing because no file says "shield". The combat rules now set
`"inName": true` (the words must be in the file's own name), list what they are not (vehicle, voice,
bow, energy), and pin the files picked by ear with `"files"` ("Sword Impact Hit", "Impact_flesh",
"Sword Blocked", "Block_03", "Bow Attack"). `CombatSounds` in test_map_sounds.py fails on the old rules
(4 of 4) and passes on the new. Lesson: a pack's folder names describe a group of sounds, not each one;
match the event's words in the file's name.
