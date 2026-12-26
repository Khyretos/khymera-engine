---
id: process/check-which-build-a-screenshot-came-from
title: Check which build a screenshot came from before fixing it
area: process
kind: method
status: merged
date: 2026-11-13
tasks: [136]
tags: [phone, apk, screenshot, old build]
what: Kees's phone picture came from an old one-game APK whose bug was already fixed.
why: Fixing a fixed bug wastes a round.
how: Read the package name and layout date in the picture; reproduce on desktop in a phone-shaped window.
source: thread lesson file lessons/task136.md
---

## The lesson as written by its thread

Check which build a screenshot came from before fixing it. Kees's phone picture came from an old one-game APK
(the package name is in the Xiaomi file name; the Settings layout was pre-8-November). Its bottom-bar bug was
already fixed, which a desktop run in a phone-shaped window with KHY_PROMPT_STYLE=touch showed in minutes.

From the thread lesson file lessons/task136.md.
