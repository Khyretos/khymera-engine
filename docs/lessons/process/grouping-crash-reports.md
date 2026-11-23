---
id: process/grouping-crash-reports
title: Crash reports are grouped by reason and the first game frames, not by address
area: process
kind: technique
status: queued
date: 2026-11-23
tasks: [F68]
tags: [crashes, tools]
what: "Players' crash reports arrived one by one, so ten reports of one bug looked like ten bugs."
why: Addresses in a backtrace move with every run, and the first frames are always the crash handler and the C library.
how: "tools/crashes/group_crashes.py takes the reason with its numbers removed plus the first four game frames as module+offset, hashes that, and writes groups.json and a static index.html."
purpose: Run it on the server's crash inbox to see which crash hit the most players.
proof: []
---

## What happened

F68 wrote and sent reports but had no way to see which ones were the same crash.

## The fix

The signature skips the handler and system frames and keeps module+offset, so the same build gives the same signature on every machine and run.

## How to check it

`python3 tools/crashes/test_group_crashes.py`.

## Lesson

Group on what stays the same between runs, and take out what moves.
