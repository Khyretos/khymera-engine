---
id: feel/hold-for-a-tool-wheel
title: "Hold a button for a tool wheel; a tap of the same button keeps its old job"
area: feel
kind: technique
status: queued
date: 2026-11-25
tasks: [220]
tags: [input, controls, tool, wheel, radial, demo, controller, mouse]
what: "Tools were picked from a menu in a corner the player could not always reach, or by stepping through them one by one."
why: "Kees: a tool wheel, held on a pad shoulder or a key, is how games let you pick from many tools without leaving the action."
purpose: "Every demo with a tool list gets the wheel for free: hold LB or G, point, let go."
how: "khy::ToolWheel (on khy::RadialMenu) points with the mouse's move or the right stick. LB held 0.3 s opens it and LB's scene-before became a tap (Trigger::Tap vs Trigger::Hold on one button do not clash). While open the 'game' context is off, so the camera stands still, and a 'wheel' context with the pointing actions is on."
---
The mouse brought back to the middle means "never mind"; a flicked stick let go to the middle keeps its pick, so flick and release works on a pad.
DemoControlsModule draws it in the controls bar's RmlUi document, so it shows in every demo that calls items(), with no per-demo code.
