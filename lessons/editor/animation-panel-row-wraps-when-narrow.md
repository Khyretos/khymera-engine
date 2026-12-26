---
id: editor/animation-panel-row-wraps-when-narrow
title: "The Animation panel's Check motion button was cut off at 1280 x 720"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G754]
tags: [editor, layout, narrow]
what: "BUILD g43 on b302d76a4 at 1280x720: the Animation panel's top row (Player, Freeze, speed, reset, Check motion) ran past the panel; Check motion was cut."
why: "Every item of the row went on the same line whatever the panel's width."
how: "EditorAnimUi: Freeze and Check motion use sameLineIfFits, so they start a new line when there's no room."
purpose: "Every control of the Animation panel is whole in a small window."
---
Proof: the Animation view at KHY_WINDOW=1280x720: Check motion whole, on the next line if needed.
