---
id: feel/proof-tags
title: "Proof tags: theory, proven, refactor"
area: feel
kind: direction
status: standing
date: 2026-11-24
tasks: [rule]
tags: [proof, tests, task list, hand-off, manual, click-through]
what: "A claim that something works or is done carries a tag: [theory] (written, nobody followed the steps), [proven] (reproduced by following the steps, with a link to the proof) or [refactor] (was proven, then it or something it depends on changed)."
why: Kees could not open a project or bake a game for friends, although both were reported as done. Without a tag nobody can tell what is known from what is only believed.
how: Write a step list a person (or the mouse test) can follow, follow it, and only then mark it [proven] with the picture, video or log. A step that fails or needs a hidden command is a failed test, so fix the product or the steps, never the wording. Changing code that a [proven] item relies on turns that item into [refactor] until its steps are run again.
purpose: When writing a task list, a TEST sheet, a manual page or a hand-off note, tag every done claim, so the next reader knows what to trust.
kees: Nothing is written down as a fact unless we reproduced it by following our own steps.
source: Kees 2026-11-24
settings:
  - name: "[theory]"
    does: written or coded, no one has followed the steps and seen the result
  - name: "[proven]"
    does: reproduced by following the steps (mouse-driven editor test, a TEST sheet run on the PC, or Kees himself), with a link to the proof
  - name: "[refactor]"
    does: was proven, but it or something it depends on changed since; review it and run the steps again, until then treat it as [theory]
proof: []
---

## What happened

Kees could not open a project or bake a game for friends, although both were reported as done. The reports had no
steps anyone could follow, so "done" meant "the code exists".

## The fix

Every done claim in task lists, TEST sheets, manual pages and hand-off notes carries one tag: `[theory]`, `[proven]`
or `[refactor]`. Tag meanings are in the settings above. `[proven]` always links its proof (a picture, video or log).
The editor lessons (`docs/manual/lesson-*.md`) and `docs/lessons/EDITOR-GAPS.md` use the tags from the start.

## How to check it

1. Write a step list a person (or the mouse test, `tools/editor/uitest`) can follow.
2. Follow it yourself. If a step fails or needs a hidden command, it is a failed test.
3. Mark `[proven]` and link the proof only after the steps worked.
4. When you change code another `[proven]` item relies on, mark that item `[refactor]`.

## Lesson

Never write "it works" without a tag: `[proven]` needs steps anyone can follow and a link to the picture, video or
log that shows the same result; everything else is `[theory]`, and anything reworked since is `[refactor]`.
