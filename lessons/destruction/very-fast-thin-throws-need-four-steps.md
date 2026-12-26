---
id: destruction/very-fast-thin-throws-need-four-steps
title: "Very fast throws of thin hollow things need 4 physics steps a frame"
area: destruction
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [physics, steps, tunnelling, fast, throw, kontact, settings]
purpose: "Any game that throws cups, bottles, cans or other thin hollow things hard."
what: "Kontact section 59: a cup thrown into a cup at 20 m/s and more passed through about 1 throw in 100 with 2 steps a frame; with 4, none. Spin made no difference."
why: "Making only the frame of a fast throw take 4 steps would put the whole world on 4 while anything flies that fast, so it is a game's choice."
how: "game.json \"physics\": {\"stepsPerFrame\": 4}, the editor's Game settings > Physics > Steps a frame, or physics.setStepsPerFrame(4). Each step costs about as much as the first."
---
Measured in the Kontact bench (300 throws a row, hooked at the end): 2 steps, 30 m/s: 2 to 4 through; 4 steps: 0 to 1. Test: tests/test_rigid_world.cpp StepsPerFrameCanBeSetWhileItRuns (the setting only). [theory] in a game until a PC run.
