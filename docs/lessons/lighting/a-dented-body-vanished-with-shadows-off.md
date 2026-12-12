---
id: lighting/a-dented-body-vanished-with-shadows-off
title: "A dented vehicle body vanished when shadows were off"
area: lighting
kind: fix
status: queued
date: 2026-12-12
tasks: [G598]
tags: [rendering, models, instancing, shadows]
what: "With vehicle dents on, a bike's body stopped drawing and only its wheels showed; the bike beside it, never hit, vanished too."
why: "The model draw frame only stepped in the shadow pass. With shadows off it stood still, so a copy drawn instanced once (two bikes alike) kept its 'drawn instanced this frame' mark after the dent took it out of the batch, and the single draws skipped it for good."
how: "ModelModule::frameAtShadows / frameAtView: the shadow pass steps the frame when it runs, otherwise the first view does; one step a frame either way. CPU skinning, keyed on the same frame, is fixed with it."
purpose: "Anything deformed in place (dents, bent parts) draws whether or not the game has shadows on."
---
Proof: Chaos Buddies, two stand-in bikes outside the red base, the right one hit six times by script, camera held, frame 560 at 30 fps fixed: dents off (bodies), dents on before (wheels only), dents on after (bodies, right one dented). Test ModelViews.TheDrawFrameStepsOnceAFrameWithShadowsOnOrOff.
