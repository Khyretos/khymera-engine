---
id: controls/a-controller-types-on-the-on-screen-keyboard
title: "A controller types on the on-screen keyboard with a cursor"
area: controls
kind: fix
status: queued
date: 2026-12-06
tasks: [G231]
tags: [gamepad, keyboard, text, ui, virtual-input]
what: "In KD's first morning a pad player could not type a name on the contract and always signed as 'New guy': the on-screen keyboard took only touch and the mouse."
why: "VirtualKeyboard had no cursor, and nothing opened the keyboard for a pad when a text field took the keys; the pads also still walked the player while a field was typed in."
how: "VirtualKeyboard focus/moveFocus/pressFocus; VirtualInputModule opens it when a field takes the keys after a pad press (padTyping, on by default): d-pad/stick move, A types, B Backspace, X space, Y Shift, Start Enter, Back closes. InputModule::setPadsTyping masks pad actions while it is open."
purpose: "Every text field a player can reach with a pad must be typeable with a pad, as on consoles."
---
Tests: VirtualKeyboard.APadCursorMovesOverTheKeysAndTypesTheOneUnderIt, VirtualInput.PadTypingIsOnByDefaultAndTakesNoButtonsUntilAFieldOpensIt.
A game gets it by adding VirtualInputModule. Not yet seen on the PC with a real pad.
