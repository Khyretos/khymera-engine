---
id: editor/ui-view-frame-was-painted-over
title: "The UI view's screen frame showed no game and no pages: painted over and hidden"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G289]
tags: [editor, ui-view, rmlui, preview, frame]
what: "In the UI view with a screen picked (1920 x 1080 monitor, shown at 30%), the frame showed black with only the element outlines: the game and its scaled pages were not visible (Kees 7 Dec, tennis)."
why: "Two causes. paintGaps took the game's picture from m_sceneUi, which only the Scene view sets, so in the UI view it painted night over the frame. And the views hide every game module's UI outside the scene views, UiModule too, so its pages were never laid out or drawn there."
how: "paintGaps uses the UI view's game area (m_sceneRect, back in UI points) there (EditorShellUi.cpp), and the UI view keeps UiModule shown (EditorViews.cpp, allowed)."
purpose: "Every view that shows the game keeps its picture visible: a new view that sets a game area must also tell paintGaps where it is."
---
Before and after pictures: tennis, KHY_EDITOR_UI_SCREEN=1 KHY_EDITOR_RUN=150:workspace.ui.
