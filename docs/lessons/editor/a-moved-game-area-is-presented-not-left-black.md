---
id: editor/a-moved-game-area-is-presented-not-left-black
title: "A game area moved mid-frame gets the picture stretched into it, not a black half"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G784]
tags: [editor, renderer, display rect, ctrl+j, resize]
what: "On every Ctrl+J, the first frame showed half of the UI view's game picture black (bottom half on close, top on open); the next frames were clean. Same with the game UI hidden and on the build before G760c."
why: "The display rect is set at the start of the frame from the game's area; the editor moves the area later, in its UI, after the scene's size and passes were set up. The picture went into last frame's rect while the panels around it were laid out for the new one."
how: "Renderer::setPresentRect: ApplicationVulkan compares the area after the UI with the one at the start; when it moved, the tone map and overlay draw into the new rect this frame (the old-size picture, stretched once). setDisplayRect clears it next frame."
purpose: "Any layout change that moves the game's area shows a whole picture on every frame."
---
Found by Windows A/B/C runs on 5d4b9a34d (all identical). The scene's size stays latched for the frame because screen GI, reflections, shadow rays and contact shadows are prepared with it before the UI runs.
