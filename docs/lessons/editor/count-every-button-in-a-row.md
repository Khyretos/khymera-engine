---
id: editor/count-every-button-in-a-row
title: "The Assistant's dock button sat past the panel's edge"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G764]
tags: [editor, layout, assistant]
what: "BUILD on 1bad4bd02: the AI Assistant panel's header row ran past the panel at 1920x1080 and 2560x1440, so the Dock button (G141) was off-screen."
why: "The model box takes the row's width minus a counted number of buttons. History (G133) was added to the row later but not to the count, so the row was one button too wide."
how: "EditorAssistantUi: count 6 buttons (5 popped out), and every button after New uses sameLineIfFits so a miscount wraps instead of hiding a button."
purpose: "Every header button of the Assistant is on screen at any panel width."
---
Proof: PC pictures of the Assistant panel at 1920x1080 and 2560x1440 with the Dock button inside the panel.
