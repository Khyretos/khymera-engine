---
id: editor/in-game-editor-asks-for-text-only-where-typed
title: "The in-game editor's file list opened the on-screen keyboard on a pad press"
area: editor
kind: fix
status: queued
date: 2026-12-13
tasks: [G638, 230]
tags: [editor, in-game, input, pad]
what: "With a controller, the in-game editor's file list popped the on-screen keyboard up by itself, and the keyboard then took the D-pad, so the list could not be walked."
why: "The editor asked the window for text input for as long as it showed. VirtualInputModule reads text input plus a pad press as a text field waiting for a pad, and opens the keyboard."
how: "InGameCodeModule::wantsTextInput() is true only for an open file with the cursor in it, or an open graph; syncTextInput() sets the window's text input from it each frame and on show/hide."
purpose: "Text input on means somewhere to type; the list is walked with the pad, keys type only in the text."
---
Proof: test InGameCode.OnlyTheOpenFileAndAGraphAskForText, and the pad run over the list before/after on the same build (no keyboard after).
