---
id: editor/ui-view-style-fields-drag-and-pick
title: "UI view styles were bare text boxes and its source could not be edited"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G545]
tags: [editor, ui, rml]
kees: "Everything that is a number should be draggable; double-clicking selects it to edit. Everything with limited values should be a drop-down."
what: "Every style (left, width, font-weight, text-align ...) was a text box to type in; the Source was grey text with no colours and no way to edit."
why: "One kind of field served every property."
how: "Numbers drag (live, one undo step when let go; double-click types; the unit stays, rmlpatch::styleNumber), fixed sets (position, display, visibility, font-weight, text-align) are drop-downs with (not set), Source is in the Code view's colours with Edit, which opens the file at the element's line."
purpose: "UI styles are changed like every other editor value."
---
Test: RmlPatch.AStyleNumberKeepsItsUnit.
