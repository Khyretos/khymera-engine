---
id: editor/tooltips-stay-over-their-panel
title: "A narrow panel's tooltip reached past the panel's left side"
area: editor
kind: fix
status: queued
date: 2026-12-13
tasks: [G618]
tags: [editor, tooltip, imgui]
what: "Inspector > The game > Vendor upscalers: the header's help wrapped at 32 font sizes, wider than the Inspector docked at the screen's right edge, so ImGui pushed it left and it hung over the Performance panel."
why: "Every tooltip wrapped at one reading width, whatever the width of the panel it belonged to."
how: "gui::tooltipTextWidth(wanted) caps the wrap at the owning panel's width minus the tooltip's padding and border (never under 12 font sizes). beginTooltip, beginItemTooltip, setTooltip and ui::tip's drawTip ask it before the tooltip begins."
purpose: "A tooltip reads as part of the panel it explains; ImGui's clamp to the screen then keeps it over that panel."
---
Proof: before/after shots of the Vendor upscalers help in the Inspector on the same build.
