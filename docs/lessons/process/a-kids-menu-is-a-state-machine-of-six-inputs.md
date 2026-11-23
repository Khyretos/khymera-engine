---
id: process/a-kids-menu-is-a-state-machine-of-six-inputs
title: "A kids' menu is a small state machine fed six inputs, so a test can play it"
area: process
kind: technique
status: queued
date: 2026-11-23
tasks: [209]
tags: [gpmn, kids, gamepad, menu]
what: "kke::KidsMenu decides what the goal menu shows and what up, down, left, right, accept and back do; a game draws its view() table and feeds it presses."
why: "A menu that lives in its drawing code cannot be tested without a window, and one that needs text entry cannot be driven with a pad."
how: "Screens are Goals, Params, Made and Played; numbers are steppers that stop at their limits, names come from lists the game gives and wrap round, accept on a row steps it on, and Play it re-checks that the diagram can be finished."
purpose: "Test a whole game being made with a pad (tests/test_kids_menu.cpp presses the inputs and then runs the diagram); build every other front end on the same class."
proof: []
---

## What happened

Task 209g: the goal menu was written as a controller first. The test presses Down, Accept, Right, Right, Down, Right, Right, Down, Accept, Accept and ends with a diagram that runs to a win when the player enters the picked zone and to a loss when the timer runs out.

## Watch for

Name lists wrap round, so a test that presses left an even number of times on two names is back where it started.
