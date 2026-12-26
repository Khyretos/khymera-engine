---
id: testing/answer-the-copy-question-where-it-opens
title: "A proof click hit the editor's copy question instead of the panel"
area: testing
kind: fix
status: queued
date: 2026-12-14
tasks: [G157]
tags: [uitest, proof, modal, editor]
what: "BUILD's G157 proof run on e9955afe5 stopped at 'no Pivot field on the new animation': the 'Make your own copy?' box was open over the Animations panel."
why: "The check answered the box only right after Suggest parts. The box can open a frame later, so it was still up when Add was pressed, and that click never reached the panel."
how: "proof_1206.py: settle before answering after Suggest parts, and after Add answer it again; when it was up, press Add again. Check.keep_trying() now says whether it answered."
purpose: "The G157 proof runs to the end on the PC."
---
Proof: the next PC run of `tools/editor/uitest/run.sh proof OUT` with `UITEST_ARGS="--only G157"` reaches the tip key pictures.
