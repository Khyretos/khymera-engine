---
id: animation/machine-regions-name-their-animation-layer
title: "State machine regions name their animation layer and states run behaviour trees"
area: animation
kind: technique
status: queued
date: 2026-12-13
tasks: [G158]
tags: [state machine, animation layers, bone mask, behaviour tree, editor]
what: "A machine's parallel regions could not say which animation layer they play on, so Legs and Arms states fought over one clip. AI behaviour trees ran beside the machine, not inside its states."
why: "Unity's Animator layers and Unreal's State Tree tasks are what designers expect from a visual state machine editor."
how: "A state's layer (index, bone mask, weight, additive) is inherited by the states inside it. Layered machines play through the model's AnimPlayer. A state's behaviour names a bt.define tree, made on enter, ticked each step and freed on exit. The panel shows both live."
---
Proof: tests StateMachine.LayersAndBehavioursReadWriteAndCheck, ScriptStateMachine.RegionsPlayTheirClipsOnTheirLayers,
ScriptStateMachine.AStateRunsItsBehaviourTreeWhileActive, MachineDoc.LayersAndBehavioursAreEditsLikeTheRest, and editor
shots of a CB mannequin whose Legs (layer 0) walk while its Arms (layer 1, from spine_01) chop.
