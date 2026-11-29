---
id: sound/music-can-start-part-way-in
title: Music can start part way into a segment, every layer at the same point
area: sound
kind: technique
status: queued
date: 2026-11-23
tasks: [F39]
tags: [music, audio]
what: "Adaptive music could only enter a segment at its start, so a loaded game or a boss that comes back began the song again."
why: Hearing the intro each time a saved game loads makes the music feel like a loop, not a score.
how: "VoiceDesc::startSeconds sets where a voice starts (a loop wraps, a one-shot past its end ends); MusicDirector::playFrom and playFromBar give every layer the same offset, and Lua has music.playFrom and music.playFromBar."
purpose: Use playFromBar to resume a segment at a bar of its tempo map.
proof: []
---

## What happened

F39 listed "entering a segment part way" as not yet done.

## The fix

The mixer starts a voice at a cursor offset. The director passes one offset to all layers so they stay in sync, and the tempo map turns a bar into seconds.

## How to check it

`khy_tests --gtest_filter='ScheduledVoices.*:MusicDirector.*:ScriptMusic.*'`.

## Lesson

Give every layer of a segment the same start offset, or they drift apart from the first sample.
