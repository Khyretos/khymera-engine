---
id: testing/a-rule-inside-a-module-gets-its-own-test
title: "G102's script-off case could not tick: its rules lived only inside ScriptModule"
area: testing
kind: fix
status: queued
date: 2026-12-14
tasks: [G102]
tags: [tests, prefab, camera, tick-rule]
what: "LIST could not tick G102: 949f08fb0 (taking the Script component off gives camera.hold back) had no test, so merge plus gate proved nothing about it."
why: "The three decisions (is this the component's script, does it stop, does the held shot go with it) were written inline in ScriptModule, which needs a whole Application to run, so no unit test reached them."
how: "khy/PrefabScriptRules.h holds the three rules as inline functions; ScriptPrefabs.cpp and ScriptPrefabBodies.cpp call them; PrefabPlayer.TakingTheScriptOffStopsItsBehaviourAndGivesTheCameraBack tests every case."
purpose: "A logic row ticks on merge plus a passing gate only when a test names its case."
---
Proof: the gate's khy_tests run includes PrefabPlayer.TakingTheScriptOffStopsItsBehaviourAndGivesTheCameraBack.
