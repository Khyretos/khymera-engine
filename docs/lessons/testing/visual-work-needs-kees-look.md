---
id: testing/visual-work-needs-kees-look
title: Visual work is done only after Kees's look-OK; motion needs a video
area: testing
kind: direction
status: standing
date: 2026-11-12
tasks: [rule]
tags: [look check, video, screenshots, showcase, proof]
what: Anything visual waits for Kees's look-OK; anything that moves needs a real-GPU video from soucouyant. All proof goes under the showcase folder with its exact full path.
why: Tests prove numbers, not looks; several fixes passed every test and still looked wrong to him.
how: Videos with KHY_FIXED_DT=60, KHY_SHOTS and KHY_QUIT_AT_FRAME; files in showcase/<area>/task<ID>/; the showcase page links them per task.
purpose: When tuning how a game looks, show Kees a clip of the real thing in motion, not a test picture.
kees: the mist picture does not say anything to me
source: Kees 2026-11-12 00:34 and the done test in TASKS.md
related: [testing/no-stand-in-poses-in-videos, testing/speed-videos-show-fps, effects/reactive-means-visible-motion]
---

## Folder rule

`/media/development/Software/khymera-engine/showcase/{editor,3d-gameplay,2d,physics,rendering,performance,sound}/`
on soucouyant, out of git. Every mention of a file gives its full path. Perf results go to
`khymera-engine/perf/`. New proof goes in `showcase/<area>/task<ID>/` so the showcase page (task 154)
finds it.
