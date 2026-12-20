---
id: editor/start-hook-panels-outlive-the-saved-panel-list
title: "A panel a KHY_EDITOR_* start hook opens stays open"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G934]
tags: [editor, panels, prefs, start-hooks]
what: "KHY_EDITOR_LEVEL=1 did not open the Level panel by itself; it showed only after View > Panels > Level."
why: "Shadow-desktop proof of G934 on f6489df32, 20 Dec (SEEN)."
how: "The start hooks run in frameStart and set m_showLevel; the first renderUi then read prefs.json and restorePanels() put every saved open flag back, shutting the Level panel again (a run without KHY_SHOTS or KHY_EDITOR_RUN reads the saved list). loadPrefsOnce() now reads prefs and the saved panels once, before the start hooks, and renderUi only calls it again (it does nothing the second time). The same held for KHY_EDITOR_THINGS, _WIRES, _ZONES and the rest."
purpose: "A recipe's KHY_EDITOR_* line shows its panel on a person's own editor, not only in picture runs."
proof: [engine/src/modules/EditorModule.cpp, engine/include/khy/modules/EditorModule.h]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

With a prefs.json that has the Level panel closed, start the editor with KHY_EDITOR=1 KHY_EDITOR_LEVEL=1 and no KHY_SHOTS or KHY_EDITOR_RUN: the Level panel is open and in front at the first frame. Close it and restart without KHY_EDITOR_LEVEL: it stays closed. Not run here.

## The lesson

Saved state that is put back "at the first frame" must be put back before anything else asks for its own state that frame, or it quietly undoes the ask.
