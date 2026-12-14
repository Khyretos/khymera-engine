---
id: editor/narrow-tabs-keep-the-open-ones-name
title: "G351: narrow Studio showed icon-only tabs and a two-row library"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G351]
tags: [editor, layout, narrow, tabs]
what: "BUILD g46 on be78b53e6 at 1200x1000: Isolate was whole, but the Studio's tabs were four bare icons (no way to tell which is open) and the stacked library showed two rows."
why: "The G754 icon fallback dropped every name; the stacked library took 33% of a column whose lower part is only a hint while nobody is on the stage."
how: "EditorStudioUi: icon-only tabs keep the open tab's name; the stacked library takes 60% of the column with nobody staged, 42% with a character (at least 12 em)."
purpose: "A narrow Studio still says where you are and shows enough of the library to pick from."
---
Proof: Studio at KHY_WINDOW=1200x1000: the open tab reads its name, the library shows about ten rows.
