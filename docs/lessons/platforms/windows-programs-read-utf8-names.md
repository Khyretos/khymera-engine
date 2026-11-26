---
id: platforms/windows-programs-read-utf8-names
title: "Windows: a game in a folder with an accented letter lost its model and its log"
area: platforms
kind: fix
status: queued
date: 2026-11-26
tasks: [223]
tags: [windows, unicode, export, file-names, manifest]
what: "An exported Windows game named Tom's Café Game drew its player as a box and wrote no log; the same files under a plain name worked."
why: "A game must run wherever the person puts it, under any name: C:\\Users\\Zoë, a folder called Café."
how: "Narrow file names on Windows are read in the PC's code page, while the engine holds them as UTF-8. Every Windows program now carries assets/branding/kk-utf8.manifest (activeCodePage UTF-8, Windows 10 1903 and later) through kk-utf8.rc, added to every program kke_collect_programs finds."
purpose: "Test Windows exports under a name with a space, an apostrophe and an accented letter, and look at the picture: nothing warned."
kees: "Everything must work in the exported game"
source: "names run on the Windows test PC, 2026-11-26"
proof: [tools/packaging/test_game_names.py]
---

## What happened

The export check on the test PC with the name `Tom's Café Game`: exit 0, no warning (no log file was
written to hold one), 7 art files read instead of 25, and a plain box where the mannequin stands.

## The fix

`CMakeLists.txt`: on Windows every program gets `assets/branding/kk-utf8.rc`. Rebuilt, the same
folder read 25 files, wrote its log and drew the mannequin.

## How to check it

Rename an exported Windows folder and program to a name with an accented letter, run it, and compare
its picture with the plain name's. A cooked export only opens with the program of its own bake.
