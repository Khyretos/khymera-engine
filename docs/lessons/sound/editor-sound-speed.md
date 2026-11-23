---
id: sound/editor-sound-speed
title: The editor's sound player has a speed field
area: sound
kind: fix
status: queued
date: 2026-11-23
tasks: [218]
tags: [editor, sound player, pitch, playback speed]
what: "Kees asked for a playback speed number in the editor's sound player (drag from 0 to 10, type more), and said Stop deleted the sound. Stop only stops the voice in the Sound window, and nothing there deletes a file; the speed field is new."
why: To judge a sound at another speed (slowed down for a heavy hit, sped up for a light one) without leaving the editor.
how: "The Sound window got a Speed drag field (0.05 to 10, Ctrl+click types up to 16) that restarts the sound at the new speed; the mixer accepts pitch 0.05 to 16 (was 0.25 to 4), as kMinPitch and kMaxPitch."
purpose: A sound can be tried at any speed the mixer plays, in the editor and in a game (audio.play pitch).
settings:
  - name: pitch
    default: 1
    range: 0.05 to 16
    does: playback speed of a voice (2 = an octave up)
proof: []
---

## What happened

The player had Play and Stop only. The report that Stop deleted a sound could not be reproduced in the Sound window (EditorMediaUi.cpp): Stop calls `mixer().stop(voice)` and nothing else. If it happens in another panel, the editor thread should look at that one.

## The fix

`engine/include/kke/AudioMixer.h` (`kMinPitch`, `kMaxPitch`), `engine/src/AudioMixer.cpp`, `engine/src/modules/EditorMediaUi.cpp` (the Speed field), `docs/AUDIO.md`, `tests/test_audio.cpp` (10x is accepted, 0.001 clamps to 0.05).

## How to check it

`kke_tests --gtest_filter='AudioMixer.*'`; in the editor double-click a sound, drag Speed to 10 and press Play.

## Lesson

Clamp a playback speed to what the mixer can really do, and say the numbers in one place.
