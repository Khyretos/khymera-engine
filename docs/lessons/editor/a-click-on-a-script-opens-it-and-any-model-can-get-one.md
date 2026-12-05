---
id: editor/a-click-on-a-script-opens-it-and-any-model-can-get-one
title: "A click on a script opens it in the Code view; any model gets a script from its menu"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, script, code view, scene tree, inspector, right-click, add script, component]
what: "Kees, 4 Dec: any item should be able to get a script from the Inspector and the right-click menu, and clicking a script (the Inspector or the tree's script mark) should open it in the Code tab at once."
why: "The tree's script mark and the Inspector's Scripts section only picked the script item, which then offered to open it in the desktop's text editor; the Code view needed a second trip. A script could be added only through + Add component, not from the tree's menu."
how: "The tree's script mark picks the script and opens it in the Code view. The Inspector's Scripts section and a picked script item have Open in Code. A model's right-click menu has Add Script (the Script component, made on its prefab, opened in the Code view; one undo step) or Open Script when it has one."
purpose: "Every place that names a file of the project opens it in the editor's own view with one click, as Godot's script mark and Unity's double-click on a component's script do."
kees: "When I click on the script it should open it in the code tab immediately."
source: "Godot's scene-tree script icon opens the script editor; Unity opens a MonoBehaviour's file from its component header."
related: [editor/inspector-shows-what-drives-it]
---

## Lesson

A script shown anywhere in the editor opens in the Code view with one click, and a model gets a script from the same
menu that renames or animates it. Lights and cameras are not prefabs yet, so they get no Script component.

## Proof

[theory] until the PC run: click the orange script mark in the Scene tree, and right-click a cube > Add Script.
