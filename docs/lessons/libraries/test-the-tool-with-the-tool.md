---
id: libraries/test-the-tool-with-the-tool
title: Test a bot's config with the bot's own dry-run mode
area: libraries
kind: method
status: merged
date: 2026-11-13
tasks: [102]
tags: [renovate, config, dry run]
what: Renovate's config could only be tried on the real server, out of reach.
why: Guesses about a config file stay guesses until the tool reads it.
how: Use the tool's local report mode; it found an old setting spelling, a duplicate rule and a missed library. Read the error before assuming.
source: job sheet TEST-102-renovate.md
---

## Lesson (tested in the cloud)

Test the tool with the tool. A config file for a bot looks like something you can only try on the real server, and Kees's Forgejo is out of reach from here. But Renovate has a mode that reads a folder and only reports what it found, and that turned three guesses into facts: one setting had an old spelling, the Font Awesome rule I wrote was a duplicate of one Renovate already has, and one of my patterns missed a library because its note wraps onto a second line. It also showed the thing no reading of the file would have: every GitHub library was skipped for lack of a token. And a small one about my own tests: my first try at the "second download place" check failed, and the fault was in the test, not in the build file. I only knew that because I read the error instead of assuming.

From the job sheet TEST-102-renovate.md (task 102).
