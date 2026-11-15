---
id: controls/start-stop-in-the-world
title: Mini-games start and stop at a button in the world, never with a hidden key
area: controls
kind: direction
status: merged
date: 2026-11-15
tasks: [166]
tags: [minigame, button, interact, prompt, overlay, quit, way-out]
what: "Break-the-targets started on T from anywhere and its results screen had only 'Play again': no way to close it or stop playing."
why: "A key that starts a game from anywhere is hidden and easy to hit by accident, and a screen without a way out traps the player."
how: "A stand in the world (a post with a green cap) and Lua button.add: next to it the prompt 'E Start target practice' shows; E starts, the cap turns red and E stops. Walking 40 m off ends the round, the results close by themselves after 8 s or with Close."
purpose: "Every mini-game or activity in a demo or game starts and stops at a button in the world, says what the button does now, and always has a way out on the same button."
kees: "id like to remove or make it an action in the world where you start and stop it by pressing a button in the game, not triggering it with a keypress because that screen cannot be removed and it does not have a quit or cancel button"
source: Kees 2026-11-15 02:37
settings:
  - name: button.add reach
    does: "m from the player's feet; 2.2 by default"
  - name: LEAVE_METRES (targets.lua)
    does: "40: walking further off ends the round"
  - name: RESULTS_SECONDS (targets.lua)
    does: "8: the results close by themselves"
proof: [tests/test_world_buttons.cpp]
related: [controls/one-shared-layout, feel/improve-every-demo]
---

## How

`button.add{pos, label, reach, action = "interact", press = fn}` (docs/SCRIPTING.md). The engine draws
the prompt low in the middle of the screen and runs `press`; the script builds the look (two
`physics.box`) and changes the words with `button.label`. A game that also reads interact (kke_demo's
push) skips it while `ScriptModule::buttonInReach()` is set.

## Soucouyant result (2026-11-15)

Merged with 166 on soucouyant (PC batch 16, HEAD 666cfb8f). Follow-up 166b: the 'E Start target practice' prompt hides behind the open showcase panel.
