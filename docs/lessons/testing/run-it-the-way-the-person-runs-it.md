---
id: testing/run-it-the-way-the-person-runs-it
title: "Test a run the way the person starts it: an automatic mode skips the title menu"
area: testing
kind: fix
status: merged
date: 2026-11-15
tasks: [201]
tags: [startup, title menu, intro, harness, autopilot, sparring]
what: "Kees ran `KHY_OPTION_SPAR=auto ./khy demo dungeon` and waited 2-3 minutes for a fight that started in under a second in every test run."
why: "Every test, video job and trace set KHY_MAIN_MENU=0 and KHY_SKIP_INTRO=1, so nobody ever saw what a plain start does: the logo intro, then the title menu waiting for a click, with the self-playing fight behind it."
how: "The dungeon demo's KHY_OPTION_SPAR=auto now starts at once with no intro and no title menu (GameShellModule::setStartOnTitle(false), Application::setIntroEnabled(false)), like the flying demo's autopilot and the goblin horde's bot. SPAR=1, where you fight yourself, keeps the menu."
purpose: "Any mode that plays by itself (a bot, an autopilot, a filmed demo): start it straight into play, and check the hand-off command without the harness switches before giving it to a person."
settings:
  - name: KHY_OPTION_SPAR=auto
    default: "no intro, no title menu"
    range: "auto (by itself) or 1 (you fight, menu first)"
    does: "how the sparring hall starts"
proof: [demos/dungeon_demo/src/main.cpp]
related: [animation/held-weapons-sit-in-the-palm-and-stay-out-of-the-floor]
---

## What happened

Task 201 (2026-11-15). The hand-off's "Run:" line was the demo command without the harness switches.
Kees's log went silent for 28 s after "mood 'cave'". The logo intro plays there; it is meant to take
4.5 s, and why it took 28 s on his screen is not measured. Then nothing happened, because the title
menu was waiting for Play. Two traces on the PC with
`KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1` both started in 0.35 s, with no stall and no disk walk. The one
difference was those two switches.

## The fix

`demos/dungeon_demo/src/main.cpp`: when `KHY_OPTION_SPAR=auto`, `shell.setStartOnTitle(false)` and
`app.setIntroEnabled(false)`.

## How to check it

Run `KHY_OPTION_SPAR=auto ./khy demo dungeon` with no other variables. The first `spar: you ...` line
comes within about 3 s of the first log line (cloud: 2.8 s on a CPU renderer). Before the fix, nothing
came until someone clicked Play.

## Lesson

Run the exact command you hand a person, with none of the test harness's switches, before you hand
it over. A mode that plays by itself should skip the logo and the title menu.

## Soucouyant result (2026-11-15)

Merged at 5c6c2ef4 (3096 pass): Kees's exact command (KHY_OPTION_SPAR=auto ./khy demo dungeon) takes 1.4 s from mood cave to the first swing, down from 2-3 minutes; the intro is 4.5 s, the logo length. Logs /media/development/Software/khymera-engine/showcase/3d-gameplay/task202/start-plain.log and start-intro.log.
