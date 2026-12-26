---
id: editor/the-open-scene-shows-on-its-tab
title: "The open scene shows on the Scene view's tab, and scenes open as tabs"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scenes, tabs, project]
what: "A user couldn't tell which scene or level was open or how to open another: the name showed only as a menu-bar badge (none when no scene file was open), and a scene file in Project opened as text. The Scene view's tab now says 'Scene view [name] *', scenes open as tabs, Project has Open / Open in New Tab, and File has Open Recent Scene."
why: "User 19 Dec 16:21 NL: 'I have no idea how you get to those scenes or how you actually open them ... multiple tabs with multiple scenes open ... right click a scene, open it in a new tab or open it in the current tab'."
how: "EditorScenesUi.cpp sceneViewTitle, sceneTabs (a tab bar child over the toolbar; a click opens that scene through sceneRequest, so Save / Don't Save / Cancel still asks), openSceneIn(name, newTab); the tab list follows the scene change in scenePopups and is kept in <game>/.khy/scene_tabs.json. openByKind opens a project scene as the scene."
purpose: "What is open and how to open another is on the screen where the user looks, not in a menu."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/modules/EditorFilesUi.cpp, docs/EDITOR.md]
source: "EDITOR, user message 19 Dec 16:21 NL"
---

## How to check it

See docs/EDITOR.md "Scenes: which one is open, tabs, open and save", and proof-recipe.md "Scenes".
