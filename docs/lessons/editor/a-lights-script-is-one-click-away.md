---
id: editor/a-lights-script-is-one-click-away
title: "A light's script is one click away, like a model's (E8)"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G291]
tags: [editor, lights, scripts, code, context-menu]
what: "Kees (voice notes 3-4 Dec): any item should take or show its script. Models had Add Script / Open Script; a light's right-click menu had nothing, so a lamp a script placed gave no way to its code."
why: "A light placed with light.point lives in a script; without a link you hunt for the file by its saved key."
how: "The light's menu reads its key (\"level.lua light#2\"), finds that script among the loaded ones and offers Open Script (Code view). The sun and lights the C++ makes say they have no script and that + Add > Light (a prefab) takes one through Add component > Script."
purpose: "Every thing in the scene leads to the code that drives it, or says plainly why it has none."
---
Code: engine/src/modules/EditorShellUi.cpp, the tree's right-click menu (Kind::Light).
Not yet seen on the PC.
