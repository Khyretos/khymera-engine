---
id: editor/a-greyed-buttons-menu-still-opens
title: "A greyed button's right-click menu still opens (the assistant's microphone pick)"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G297]
tags: [editor, assistant, microphone, menu, disabled]
what: "The assistant's mic button is greyed until a speech server is set up, and while an answer runs. Its right-click menu, where you pick the microphone, then never opened: a greyed item is not hovered, so beginPopupContextItem never fires."
why: "You could not even see which microphones were found until speech worked, so the voice-note ask (pick the mic) looked unbuilt."
how: "gui::beginPopupContextItem opens the menu itself when the pointer is over a greyed item (isItemHovered with AllowWhenDisabled) and the menu button is released. Every greyed button with a right-click menu gets it, with the usual menu padding."
purpose: "Settings behind a button stay reachable even while the button itself can't be pressed."
---
Code: engine/src/backends/imgui/GuiImGui.cpp, beginPopupContextItem; the mic menu in engine/src/modules/EditorAssistantUi.cpp. Test: EditorUi.AGreyedButtonsRightClickMenuStillOpens.
Not yet seen on the PC; needs a shot of the menu open over a greyed mic.
