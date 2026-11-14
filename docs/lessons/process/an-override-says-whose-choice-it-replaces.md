---
id: process/an-override-says-whose-choice-it-replaces
title: An override switch should say whose choice it replaces
area: process
kind: method
status: merged
date: 2026-11-13
tasks: [138b]
tags: [KKE_MOOD, editor, undo, overrides]
what: KKE_MOOD swallowed the person's own picks in the editor and left undo steps that did nothing.
why: An override that silences the user is a hidden bug.
how: Split the rule into game calls (overridden) and tool calls (never). A checker in a working folder reads git's file list, not the disk.
source: job sheet TEST-138b-128bc.md
---

## Lesson (tested)

An override switch (here KKE_MOOD) should say whose choice it replaces. Written as "every setMood returns early" it also swallowed the person's own picks in the editor, without any error, and left undo steps that did nothing. Tested: before, `KKE_MOOD=night KKE_EDITOR_LOOK=dusk` logged only `mood 'night'`; with the rule split into game and tool calls it logs night and then dusk, and the tree shows "Mood: dusk". Side lesson (138b): a checker in a folder people also use as a workspace should read the version control's list, not the disk; the old checker failing the new tests proved the test catches it.

From the job sheet TEST-138b-128bc.md (task 138b).
