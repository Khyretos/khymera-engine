---
id: testing/scroll-to-a-button-below-the-fold
title: "A proof clicked a button that was below the panel's fold"
area: testing
kind: fix
status: queued
date: 2026-12-14
tasks: [G157]
tags: [uitest, proof, scroll, editor]
what: "BUILD's G157 rerun on 8c2c8d126 stopped at 'no control called Make interaction': with two hand slots open, the button sits under the Slots' Add row, below the Object column's visible part."
why: "The check scrolled (reveal) to every other control on the Animations screen but clicked Make interaction by text straight away; a control outside the scrolled view is not on screen."
how: "proof_1206.py: find Make interaction through reveal() like Save and the slot buttons, and dump the screen's items when it is still missing."
purpose: "The G157 proof runs past the grips to the interaction pictures on the PC."
---
Proof: the next PC run of `tools/editor/uitest/run.sh proof OUT` with `UITEST_ARGS="--only G157"` takes C-made-interaction and saved.
