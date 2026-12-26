---
id: sound/an-excluded-pack-takes-only-its-own-copies
title: "An excluded sound pack takes its own copies with it, not every pack named alike"
area: sound
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [sounds, map_sounds, music, packs]
what: "While checking whether map_sounds could have removed Chaos Buddies' Megacity music: it deletes only the unpacked folders of excluded packs, and its exclusion test was too wide."
why: "A pack counted as excluded when its name only started like one: the exclusion \"Sounds\" (a loose folder) also took any pack whose name begins with Sounds. Not the Megacity loss: its pack is \"30 Sci-fi Space Trakcs Music Pack\", which no rule excludes; the track was never deleted: an installed game looked for it in the wrong folder (fixed in Chaos Buddies)."
how: "excluded() takes a pack whose name is an excluded one plus only a copy tail: digits, main, master, copy, v2, ogg, wav, mp3, flac (\"Pack (1)\", \"pack-main\"). Test: test_map_sounds test_an_excluded_name_takes_its_copies_but_not_packs_that_only_start_the_same."
purpose: "Anything a tool deletes by name: match the name exactly or a known copy of it, never a prefix."
---
map_sounds deletes nothing else: it only adds files that are missing.
