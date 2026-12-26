---
id: process/check-every-reader-of-a-setting
title: Before changing a setting's value, check how every reader parses it
area: process
kind: method
status: merged
date: 2026-11-13
tasks: [104]
tags: [environment variables, paths, KHY_]
what: Making relative KHY_* paths absolute also turned KHY_NET_REPLAY=0 into a path, which reads as 'on'.
why: One conversion broke a switch.
how: List each setting with the kind of value it holds; test that switch values and absolute paths stay as written.
source: job sheet TEST-104.md
---

## Lesson (tested in the cloud)

Before turning a setting's value into something else, check how every reader of that setting parses it. The first version made every relative `KHY_*` path absolute so programs could start from any folder, and that also changed `KHY_NET_REPLAY=0` into a full path, which the reader takes as "replay on". The review caught it; now each setting is listed with the kind of value it holds (whole path, path unless it is a switch, path after a frame number, capture suffix), and a test checks that switch values such as `0` and `1`, and absolute paths, stay exactly as written (tested: 7 RuntimeFolder tests pass).

From the job sheet TEST-104.md (task 104).
