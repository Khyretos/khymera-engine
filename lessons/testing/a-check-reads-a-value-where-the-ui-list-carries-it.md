---
id: testing/a-check-reads-a-value-where-the-ui-list-carries-it
title: "A UI check reads a setting where the UI list carries it, not from a field it cannot see"
area: testing
kind: fix
status: queued
date: 2026-12-20
tasks: [G901]
tags: [uitest, editor, snapping]
what: "The G901 uitest said FAILED (the Move step field does not read 2.50) while its own picture showed 2.50 after one click on 2.5 m."
why: "BUILD uitest run on c53eef97d, 20 Dec: the check looked for 2.50 in the items' text."
how: "The Move step field is a drag field with a hidden label (##Move step (m)); the editor's UI list reports a value only for combos, so no item ever reads 2.50. The Snapping toggle's tooltip is written from the same setting every frame (\"Handles move in steps: 2.50 m, ...\"), and the list carries whole tooltips: the check now reads it before and after the click. Every icon button is listed with the label \"##icon\", not its own id, so the check finds the arrow and the toggle by their tooltips (\"Snapping steps.\", \"Snapping. \"; cdd03b682 run)."
purpose: "A uitest that fails says something is wrong in the editor, not in the test."
proof: [tools/editor/uitest/proof_1206.py]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

tools/editor/uitest/run.sh --only G901 on an installed editor: the line says passed, "move step 2.50 after one click", with the step it had before. Not run here.

## The lesson

Before a check looks for a number on screen, find out whether the list it reads carries that number at all; read it where it does.
