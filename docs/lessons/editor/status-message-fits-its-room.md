---
id: editor/status-message-fits-its-room
title: "A long status-bar message drew over the frame rate and the game's name"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G758]
tags: [editor, layout]
what: "BUILD's G290 picture on 1bad4bd02: 'The game was quit: back in the editor...' ran over 60 fps, Vulkan and the game item."
why: "The message was drawn before the right-hand items were measured, at its full width; the right items then took max(cursor, their own place), so both drew on the same pixels."
how: "EditorShellUi statusBar: measure the right items first, cut the message to the room left with '...', the whole message in its tooltip."
purpose: "The status bar never has two items on top of each other."
---
Proof: a PC picture of the editor after Quit in the game's menu (G290 recipe): the message ends in '...' before the frame time.
