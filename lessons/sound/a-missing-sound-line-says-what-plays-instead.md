---
id: sound/a-missing-sound-line-says-what-plays-instead
title: "A missing sound's log line says what plays in its place"
area: sound
kind: fix
status: queued
date: 2026-12-21
tasks: [G953]
tags: [audio, editor, logs]
what: "In a starter project with no sound library the Assistant's ping logged \"No sound for 'ui.activate' (no sound library): silent\" while its generated chime played. The line read generatedSounds, but playChime makes its chime whatever that says, and gun or ambience events have no generated sound even when it is on."
why: "G953 proof run (phone thread, shadow desktop): the log contradicted what was heard."
how: "fromLibrary takes generatedInstead from its caller (impacts and steps: generatedSounds, earcons: the generated flag, chime: always, plain events: never). AudioModule::missingSoundLine builds the line and says whether it is a warning (a library that lacks the event with nothing in its place)."
purpose: "A tester reading the log knows whether a sound really was silent."
proof: [engine/src/modules/AudioModule.cpp, tests/test_audio.cpp]
source: "EDITOR, G953 on 5367be345"
---

## How to check it

`khy_tests --gtest_filter=AudioModule.AMissingSoundSaysWhatPlaysInItsPlace`, then the G953 line in a fresh starter
project: after an Assistant answer the log says `No sound for 'ui.activate' (no sound library): the generated one
plays` and the chime is heard.

## The lesson

A log line about a fallback must come from the code that takes the fallback. A setting the lookup reads is not the
same as what the caller does next.
