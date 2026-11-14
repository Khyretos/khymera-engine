---
id: libraries/write-tests-on-the-old-version-first
title: Write the tests on the old version before updating a library
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [box2d, update, tests, physics]
what: Box2D listed about fifteen changes that compile but behave differently.
why: Without tests that ran on the old version, the update has nothing to answer to.
how: Write tests in world units of what a game sees, run them on the old library, port, then break the port on purpose to see each test catch it; read old and new source of functions the engine depends on.
source: job sheet TEST-102-box2d.md
---

## Lesson (tested in the cloud)

Write the tests on the old version first. Box2D's notes list about fifteen changes that "compile but behave differently". So before touching the library I wrote 9 tests that say, in world units, what a game sees (a wheel springs along its axis and nowhere else; a hinge reads zero as it was made), and ran them on the old Box2D. Then the update had something to answer to. They passed first time after the port, which proves little by itself, so I broke the port on purpose in six ways and each break was caught by a test. The one real bug was not in my nine: it came from reading the old and new source of one function side by side. A round capsule used to become a circle and now becomes nothing. The release notes had it in one line; only the old source showed that the engine depended on it.

From the job sheet TEST-102-box2d.md (task 102).
