---
id: editor/narrow-inspector-stacks-names-over-values
title: "A narrow Inspector cut Position to '-0.' and pushed Z off the panel"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G601]
tags: [editor, layout, narrow]
what: "BUILD on 322e12fe7 at 1100 px: the Inspector's three-number rows showed '-0.' and '0.0', the third axis out of view; the status bar's texts drew over each other."
why: "The names column kept its width (at least the longest name) and the values got the sliver left. The status bar placed its right items at max(cursorPosX, their place), but cursorPosX after an item is already the next line's start, so nothing stopped them landing on the left items."
how: "propertyGrid: when the values would get under 11 em, one column: each name on a line above its value (no column line). statusBar: right items measured first and placed after the last left item; the keys label shortens to Editing/Playing and the selection (named in the Inspector) is left out when they don't fit."
purpose: "The Inspector and status bar read at 1100 px."
---
Proof: the G601 PC picture at 1100 px: Position with three whole numbers, status bar items apart.
