---
id: libraries/a-number-answers-only-its-question
title: A number can only answer the question it measures
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [rnnoise, voice, audio, checksum, ears]
what: The new noise network removed 20 dB more hum, which says nothing about how a voice sounds.
why: A filter that removed everything would score even better on the hum test.
how: Measure cost, measure noise, and use ears for the voice; pin model downloads by checksum.
source: job sheet TEST-102-rnnoise.md
---

## Lesson (tested in the cloud)

A number can only answer the question it measures. Our fan-hum test says the new network removes about 20 dB more hum, and the benchmark says what it costs. Both are true and neither says how a voice sounds: a filter that removed everything, voice included, would score even better on the hum test. So this hand-off has three parts on purpose: a measurement for the cost, a measurement for the noise, and ears for the voice. And one practical thing I ran into: when I could not download the official network, a copy from somewhere else looked the same and did not fit the code (it was a newer training). The checksum in the build is what stops that from ever happening silently.

From the job sheet TEST-102-rnnoise.md (task 102).
