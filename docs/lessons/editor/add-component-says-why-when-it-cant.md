---
id: editor/add-component-says-why-when-it-cant
title: "Add component promised a prefab for a script-placed model, then refused"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G761]
tags: [editor, layout]
what: "BUILD on 1bad4bd02: a code-placed model's Inspector said '+ Add component makes this model a prefab first', and every pick from the menu only said it can't."
why: "addComponent refuses models a script places (no editor key to swap for a prefab copy), but the button and hint did not ask the same question."
how: "componentsInspector: scriptPlaced = no prefab and not an editor key; the button is greyed with the way that works in its tooltip, and the hint says it too."
purpose: "The Inspector never offers what the click then refuses."
---
Proof: PC picture of Player #1 in the starter game: Add component greyed, hint names Make prefab.
