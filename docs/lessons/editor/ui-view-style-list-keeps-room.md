---
id: editor/ui-view-style-list-keeps-room
title: "The UI view's Style list was one row high with the bottom panel open"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G760]
tags: [editor, layout]
what: "BUILD on 1bad4bd02: with the bottom panel open, the picked element's Style list showed one row under the box model; after Ctrl+J the guide card also left the game frame."
why: "The upper part took a fixed 58% of a short column, the box model ate most of it. The card's cause is not known from the code: no run in the cloud."
how: "Upper part = max(58%, column - 7.5 lines) so Source keeps its heading and a few lines. KHY_UI_TAB_TRACE=1 logs the frame, the UI origin and the picked box whenever they change, for the card."
purpose: "The Style list is usable with the bottom panel open; the card's cause is found from one PC log."
---
Proof: PC picture of KHY_EDITOR_UI_PICK=card with the bottom panel open; for the card, KHY_UI_TAB_TRACE=1 log lines before and after view.panel.
