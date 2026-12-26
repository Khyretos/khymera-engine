---
id: libraries/look-at-what-you-ship
title: Look at what you ship, not only at what you call
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [steam audio, binary size, licence, packaging]
what: A Steam Audio update needed no code change but its library grew from 21 to 40 MB.
why: No test and no compiler reports size, bundled code or licence changes.
how: For ready-made libraries check size, the list of bundled third-party code and the licence file.
source: job sheet TEST-102-steamaudio.md
---

## Lesson (tested in the cloud)

Look at what you ship, not only at what you call. This update needed no code change and passed every test with the same speed, so it looked like a free one. The surprise was in the folder: the library file went from 21 to 40 MB. No test and no compiler tells you that. For a ready-made library the checks that matter are the ones a packager does: size, the list of other people's code inside it (unchanged here, I compared the two lists), and the licence (same file, same checksum).

From the job sheet TEST-102-steamaudio.md (task 102).
