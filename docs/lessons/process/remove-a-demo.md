---
id: process/remove-a-demo
title: "Removing a demo: every place its name lives"
area: process
kind: method
status: merged
date: 2026-11-15
tasks: [192]
tags: [demos, cleanup, synty, ci, packaging]
what: Removing synty_demo took 30 files, not one folder; its name sat in CI loops, packaging, the APK filter, benchmarks, engine pack lists and docs.
why: A name left behind breaks a CI loop, a package check or a docs link long after the folder is gone.
how: git grep the demo name (and "<Name> demo" in prose), delete each entry, keep only history (HISTORY, BUGS, old measurements), then rerun check_demo_coverage.py --write.
purpose: Retiring a demo, game or tool cleanly once its job is done.
proof: []
---

## What happened

Kees confirmed the Synty import works, so `synty_demo` could go (task 192).
The demo folder was 6 files; its name was in 30 more.

## The fix

Every place a demo's name lives, as found for synty_demo:

- Build: `CMakeLists.txt` (`add_subdirectory`), `tools/new_game.cmake` (taken names).
- CI and releases: the demo loops in `.forgejo/workflows/{ci,release}.yml` and
  `.github/workflows/{ci,release}.yml`.
- Packaging: `tools/packaging/package.sh` (demo list, art-leak exceptions, the
  README text) and `build-setup/android/build_apk.py` (art filter exception).
- Benchmarks: `tools/benchmarks/suite.yaml` and `profile_suite.yaml`.
- Engine data: `engine/src/KnownPacks.cpp` lists which demos use each pack
  (`khy_assets needs` prints it).
- Docs: README tables, `demos/README.md`, `docs/demos/index.md`, ASSETS, SCENES,
  RAGDOLLS, BREAKABLES, RELEASES, ROADMAP, INPUT, HARDWARE_TESTS (retire the
  HW entry, keep its id), PLAYTEST_CHECKLIST (move the check to another demo),
  the docs site nav (`tools/docs_site/mkdocs.yml`) and `docs/website/data/features.yaml`.
- Generated: `python3 tools/ci/check_demo_coverage.py --write`.

History stays: docs/HISTORY.md, docs/BUGS.md, old measurements in
RENDERING_PRINCIPLES, lessons and code comments that say where a fix came from.

## How to check it

`git grep -n <demo_name>` lists only history; `check_demo_coverage.py`,
`check_game_modules.py` and the full test suite pass; `./khy demo <name>`
says there is no such demo while the other demos still start.

## Lesson

A demo's name is a dependency like any other: grep for it in every form
before you call it removed, and keep only the lines that are history.

## Soucouyant result (2026-11-15)

Merged at 2e02353c (3093 pass): ./khy demo synty reports no such demo; demo coverage 38 demos x 40 systems; editor audit /media/development/Software/khymera-engine/showcase/editor/task192/report.md has 38 rows and no synty_demo; the 28 old showcase files moved to /media/development/Software/khymera-engine-bundles/trash-192/.
