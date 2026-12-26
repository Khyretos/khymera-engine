---
id: controls/one-interaction-system
title: "One interaction system: a white outline, the prompt where you are, a list for several"
area: controls
kind: direction
status: merged
date: 2026-11-15
tasks: [208]
tags: [interact, prompt, outline, pickup, focus, list, cursor, mouse, menus]
what: "Each demo showed what you could use its own way (khy_demo's HUD pickup prompt, the walk demo's controls bar, the script buttons' prompt) and nothing marked the thing itself. With the mouse grabbed, menus could not be reached."
why: "A player looks at the thing, not at a list of keys: the thing has to light up and say what the button does there. Several prompt systems drift apart, and a static prompt for something out of reach teaches the player to ignore prompts."
how: "khy::InteractionModule (engine) picks the focus with khy_demo's pickup rule (in reach of the feet sideways to the box, in front rather than behind, nearest wins, a priority for script buttons, the focus kept until another is clearly better), outlines it in white (the screen outline of its box, drawn with the UI) and prompts 'E Pick up the lantern' at 30% from the bottom. Several actions (a chair: Sit, Pick up, from interactions.json tags) show as a short list the wheel or d-pad up/down moves through. The press is an event to the owner. F6 (InputModule, every game) frees the mouse; a click in the game or a controller button takes it back."
purpose: "Everything a player can use in any game goes through InteractionModule (C++ things().add / offer, Lua interact.add, button.add): no game builds its own reach prompt again, and no prompt shows for something out of reach."
kees: "one event based interaction system for every 3D demo, modelled on khy_demo's proximity pickup ... walking near an interactable shows a white outline ... a prompt in the lower half of the screen ... several actions show a small scrollable list ... a global quick key brings the mouse cursor back"
source: Kees via the coordinator 2026-11-15 (task 208)
settings:
  - name: InteractionModule::Settings (Lua interact.look{})
    does: "color/alpha (white 0.95), width 2.2 px at 1080p, glow 7 px at 0.22, pulse 0.18 at 0.8 Hz, pad 3 px, bottom 0.30 of the screen, rows 5, outline / prompt / debug"
  - name: Interactables::Tuning
    does: "facingWeight 0.6 m, minFacing -0.2, close 0.45 m (any direction counts), keep 0.25 m (no flicker)"
  - name: Interactable reach / above / below
    does: "1.8 m sideways to the box, the box at most 1.6 m above or 1.4 m below the feet"
  - name: KHY_INTERACT_DEBUG=1
    does: "the debug view: everything within 12 m outlined grey with its name and 'in reach', the focus white"
  - name: cursor.free
    does: "F6 by default, rebindable in Controls (Menus)"
proof: [tests/test_interactables.cpp]
related: [controls/start-stop-in-the-world, controls/one-shared-layout, feel/improve-every-demo]
---

## How

- C++: `app.addModule<khy::InteractionModule>()`, then `things().add(thing)` for fixed things or
  `things().offer(key, thing)` every frame for things the game finds itself (khy_demo's items, cars,
  the plane, flowers: `ShowcaseModule::offerInteractions`, with `inReach = true` because the game's own
  reach test already chose them). `setPlayerSource` says where the feet are (the starter player and
  khy_demo do it); `addBlocker` hides it while a bag or a vehicle is on.
- Lua: `interact.add{inst | pos, size, name, actions = {...}, on = fn(id, action)}`, `interact.set`,
  `interact.remove`, `interact.focus()`, `interact.look{}`. Without `actions`, a model's tags in
  `interactions.json` give them (`khy::actionsForTags`).
- `button.add` buttons are offered to it (priority 1, no outline: the script builds their look).
- Games that zoom on the wheel skip it while `listOpen()` (khy_demo does).

## Left for later

The outline is ImGui drawing: shipping builds (KHY_SHIPPING) hide ImGui, so there it needs a 3D
pass (an inverted-hull or a stencil outline of the mesh). The other 3D demos still need wiring
(TEST-208.md lists them).

## Soucouyant result (2026-11-15)

Merged at 263daca5 (0 warnings, 3131 pass). The build thread added the Interaction brick to walk_demo and the games/showcase game.json. khy_demo 237 fps average at 1440p. Proof: showcase/3d-gameplay/task208/ (walk-lantern-brazier.mp4, walk-vase-list.png). Open: KHY_INTERACT_DEBUG=1 draws nothing (no grey outlines, no reach labels).
