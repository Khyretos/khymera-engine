---
id: process/a-build-break-the-cloud-cannot-see-gets-a-static-check
title: A build break the cloud threads can't see gets a static check in the hand gate
area: process
kind: method
status: queued
date: 2026-12-19
tasks: [G409]
tags: [gate, guard, const, cpp, cloud]
what: "HARD's G409 patch called CharacterIk::settings() (non-const only) from the const PlayerBody::logStats(); only the PC's build said so, a gate round later."
why: "Cloud threads hand-check C++ (no builds there), and a const call is easy to miss by eye."
how: "tools/ci/check_const_calls.py: in every const member function, a call to a by-value member's or the class's own function that has no const version. It flags the G409 line, and nothing on the merged tree (which builds). In gate_hand_checks.sh and both CI files."
purpose: "A mistake a compiler would catch is caught in seconds where there is no compiler."
proof: [tools/ci/check_const_calls.py, tools/ci/test_check_const_calls.py]
source: "Windows list E on 49e3e11e1 (QW, 19 Dec 2026)"
---

## The lesson

When a whole kind of mistake only shows up in the PC's build, the cloud threads can't catch it, so it costs a gate
round each time. Write a static check for that kind and put it in the hand gate (`gate_hand_checks.sh`), where every
patch runs it. Check the check both ways: it must flag the real break (HARD's G409 r1,
`PlayerBody.cpp:603`), and it must flag nothing on the merged tree, because that tree builds, so anything it flags there
is a false alarm. It reads only what it can be sure of (a by-value member, our own classes, no templates or std types)
and stays quiet otherwise, so it can miss a case but never fails a good patch.
