---
id: testing/a-release-build-checks-citations-too
title: The strict release script checks citations and licences, and "ported from" counts as a technique
area: testing
kind: method
status: queued
date: 2026-11-23
tasks: [60c]
tags: [citations, release, ci]
what: tools/ci/strict_release.sh now ends with check_credits.py --release (pending list must be empty) and check_licences.py. "ported from", "adapted from", "translated from" and "reimplementation of" are technique words in check_credits.py.
why: Citations are a release blocker; a file that says it was ported from someone's code must name the source and its licence like any other borrowed idea.
how: A new file with one of those phrases and no "Learned from" or "Credit:" block fails check_credits.py. Test in tools/ci/test_check_credits.py.
purpose: No author goes uncredited and nothing is published without it.
proof: []
---

Today all 157 files that use a technique are cited and the pending list is empty; vendored folders carry their licence (check_licences.py, 143 table rows).
