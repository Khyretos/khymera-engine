---
id: editor/rebuild-what-can-change-behind-a-copy
title: A UI that copies a row must rebuild what can change behind it
area: editor
kind: method
status: merged
date: 2026-11-13
tasks: [128]
tags: [editor, inspector, mood, labels]
what: The Inspector title kept the mood name from when the row was picked.
why: A stale title shows the wrong state.
how: Rebuild changeable parts when drawing; keep the copied label only as 'what was picked'. Grep a new member's name across the class's files.
source: job sheet TEST-128.md
---

## Lesson (tested)

A UI that copies a row when it is picked must rebuild anything that can change behind it (here the mood name) when it draws, and keep the copied label only as "what was picked". Tested: the new test shows both sides of it: the stored label of a row picked under clear_day still says "Mood: clear_day" (what the old title showed), while the title built from the loaded mood says "Mood: golden_hour"; it passes in the cloud. Side lesson: a new class member can hide a file-local helper of the same name in another .cpp of the same class; grep the name across the class's files first.

From the job sheet TEST-128.md (task 128).
