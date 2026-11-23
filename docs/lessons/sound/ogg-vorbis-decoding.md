---
id: sound/ogg-vorbis-decoding
title: The engine reads Ogg Vorbis sound files
area: sound
kind: fix
status: queued
date: 2026-11-23
tasks: [218]
tags: [audio, ogg, vorbis, decoder]
what: "The engine could not decode an Ogg Vorbis file: the website's behind-wall.ogg had to be converted to WAV by hand."
why: A game or a sound pack in .ogg (the most common free sound format) played silent with a log line, or needed converting first.
how: stb_vorbis (public domain) is built beside miniaudio, which has no Vorbis decoder; a file starting with OggS goes to it, is mixed to one channel and resampled to the mixer rate.
purpose: Drop a .ogg into a game's sounds and it plays, with no converting step.
settings: []
proof: []
---

## What happened

The PC could not decode the website's `behind-wall.ogg` (Ogg Vorbis, stereo, 48 kHz, 4.0 s) and converted it to WAV. miniaudio only decodes WAV, FLAC and MP3; Vorbis is an add-on that was never built in, so `decodeAudio` said "could not decode it".

## The fix

`engine/src/backends/miniaudio/StbVorbis.c` builds Sean Barrett's stb_vorbis (public domain / MIT, from the stb checkout) into `kke_miniaudio`. `decodeMiniaudio` sends any file that starts with `OggS` to it, averages the channels to one, and converts to the mixer's rate with `ma_convert_frames`. An Ogg that is not Vorbis (Opus) fails with a clear reason instead of a vague one. Listed in docs/DEPENDENCIES.md and docs/AUDIO.md.

## How to check it

`AudioDecode.OggVorbisFileIsReadAtTheMixersRate` decodes the real file at 48 kHz and 44.1 kHz and checks the length (192000 samples), the level and the peak against ffmpeg's own mono mix; `AudioDecode.AnOggThatIsNotVorbisSaysSoInsteadOfCrashing` covers bad input. Both fail without the fix.

## Lesson

Check which formats the sound decoder really reads before shipping a pack; .ogg needs the Vorbis add-on, and a failing decoder should say what the file was.
