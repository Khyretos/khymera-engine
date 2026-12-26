---
id: process/downloads-ship-an-allow-list
title: "A download shipped this PC's screenshots, saves and settings: pack by allow-list"
area: process
kind: fix
status: queued
date: 2026-11-26
tasks: [223]
tags: [packaging, export, saves, settings, allow-list]
what: "The batch 60 editor download had 17 test screenshots, four save files, editor_cloth.json and a settings.json in runtime/; b52 Linux exports packed saves their own check run wrote."
why: "A new person must start with a clean engine and game, not with someone else's progress."
how: "package.sh copied everything in bin/ except a list of known unwanted names, and a used build folder keeps growing new ones. tools/packaging/runtime_layout.py names what runtime/ may hold (its folders, the export's markers) and refuses saves, settings, layouts and logs anywhere; package.sh trims and then checks with it, export_game.py trims after the --verify run and checks every export, and the macOS, web and Android packers use it."
purpose: "Ship what is named, not whatever is not yet banned; and look at a folder after a program has run in it."
kees: "A download must be clean"
source: "b60 editor download test, 2026-11-26"
proof: [tools/packaging/test_runtime_layout.py, tools/packaging/test_check_package_files.py, tools/packaging/test_export_game.py]
---

## What happened

A download built from a folder the tests had run in carried their pictures and saves. A new person's settings were
already set.

## The fix

`runtime_layout.py`: `FOLDERS`, `MARKERS`, `PERSONAL`. A new folder under `runtime/` has to be added to `FOLDERS`;
until then it is left out, and `package.sh` says which files it left out.

Nobody read that line on 23 Dec 2026: `levels/` was not on the list, so five games came without their level and said
nothing. `test_runtime_layout.py` now holds every `engine_copy_runtime_file` against the list, and both release
workflows run `check_package_files.py`, which fails when a data file of a game or demo is not where its program looks.

## How to check it

`python3 tools/packaging/runtime_layout.py check <unpacked download or export>` prints nothing and exits 0.
