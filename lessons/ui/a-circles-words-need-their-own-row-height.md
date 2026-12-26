---
id: ui/a-circles-words-need-their-own-row-height
title: A node's words under its shape need room in the row pitch
area: ui
kind: fix
status: queued
date: 2026-11-23
tasks: [209f]
tags: [process, layout, labels]
what: In the Game process window the labels of circles one above the other overlapped (collect 5 coin, area exit).
why: The row pitch was 1.5 node heights, enough for the shapes and not for the line of words under a circle.
how: "rowH in EditorProcessUi.cpp adds 1.8 text heights (1.3 times that in kids mode). Check the picture, not the numbers: a layout that is right for shapes can still be wrong for their words."
purpose: Labels never touch the next shape.
proof: []
---

PC picture that showed it: b22-209f-process-4-watch-running-game.png.
