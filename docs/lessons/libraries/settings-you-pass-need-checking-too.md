---
id: libraries/settings-you-pass-need-checking-too
title: After a library update check the settings you pass to it
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [spdlog, fmt, macros, web]
what: fmt 12 set FMT_CONSTEVAL itself after our setting, so our switch silently stopped switching.
why: A removed switch does not fail, it just stops working.
how: Search the build files for every setting of the library and look each one up in the new headers; prove it with tiny programs.
source: job sheet TEST-102-spdlog.md
---

## Lesson (tested in the cloud)

A switch that no longer exists does not fail, it just stops switching. The web build passed `FMT_CONSTEVAL=` (empty) to turn a check off. In fmt 12 the library sets that name itself, after our setting, so ours is overwritten: the only sign is one "macro redefined" warning, in a build the cloud does not even run. I found it by searching our build files for every `FMT_` and `SPDLOG_` setting and looking each one up in the new headers, then proved it with two three-line programs: with the old switch a wrong format string was still refused when compiling (so the check was on), with the new switch it compiled (check off, as intended). After a library update, the settings you pass to it need the same check as the functions you call.

From the job sheet TEST-102-spdlog.md (task 102).
