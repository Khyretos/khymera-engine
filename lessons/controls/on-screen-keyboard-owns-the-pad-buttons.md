---
id: controls/on-screen-keyboard-owns-the-pad-buttons
title: "Pad A on the on-screen keyboard typed the key and closed the keyboard"
area: controls
kind: fix
status: queued
date: 2026-12-13
tasks: [G682]
tags: [gamepad, on-screen keyboard, in-game editor, input]
what: "In the in-game code editor, pressing A on the on-screen keyboard typed the key under its cursor, and the keyboard then closed. The Windows helper saw it twice on 8352c710c."
why: "Both modules took the same pad press. The keyboard (VirtualInputModule) typed with it, and the code editor's own A also toggled the keyboard. B and the D-pad were taken twice as well."
how: "InGameCodeModule::onInput leaves every pad button to the keyboard while VirtualInputModule::padHasKeyboard() is true (InGameCodeModule::keyboardTakes). Only Back closes the keyboard, as its own module says."
purpose: "A player on a controller can type a whole word on the on-screen keyboard."
---
Proof: test InGameCode.PadButtonsAreTheKeyboardsWhileItHasThePad, plus the starter game's in-game editor on a pad (live link). Before: A closes the keyboard after one letter. After: the keyboard stays open and the letters add up.
