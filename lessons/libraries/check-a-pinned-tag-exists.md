---
id: libraries/check-a-pinned-tag-exists
title: A pin protects you only while its source still updates
area: libraries
kind: method
status: merged
date: 2026-11-13
tasks: [102]
tags: [ci, pins, renovate, hugo, versions]
what: A lint job pinned to v9 kept working while the registry behind it had been frozen for months.
why: A pin that silently stops updating hides real releases and fixes.
how: Ask the registry itself whether each new tag exists before writing it down; compare the built output files, not just 'builds without errors'.
source: job sheet TEST-102-citools.md
---

## Lesson (tested in the cloud)

A pinned version protects you only while the place you pinned still gets updates. Our lint job said "v9" and kept working, so nothing looked wrong; but the registry behind that name was frozen in February and the real v9 and v10 moved elsewhere. I only found it because I checked that the new tag exists before writing it down, and it did not. So for every pin in this hand-off I asked the registry itself whether the tag is there, instead of trusting the release notes. The other half of the lesson is Hugo: "builds without errors" was false on the first try, and the comparison of the 87 output files is what turns "it builds now" into "it builds the same site".

From the job sheet TEST-102-citools.md (task 102).
