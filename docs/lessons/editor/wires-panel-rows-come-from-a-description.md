---
id: editor/wires-panel-rows-come-from-a-description
title: "G696: the Wires panel's rows come from the wire's description"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G696]
tags: [editor, wires, parts, panels]
what: "The Wires panel wrote each row by hand (Thing, Output, Thing, Input, Argument, Delay, Once) with its own range, step and tips."
why: "khy::Wire was never described in khy/EngineKinds.h."
how: "parts::wireKind() describes from, output (group When), to, input, arg, delay (0..600 s, step 0.01) and once (group Send); wireValue / setWireValue read and write a Wire kept to the range. The panel draws each section's rows from the description: the four names as lists of what the running game offers (its things, the picked thing's outputs or inputs, looked up as picked so a new thing offers its own at once), the rest with drawDescribedValue. gen_search_index.py DESCRIBED gains Wires so editor search keeps the rows."
purpose: "Everything the editor edits is described once (docs/PARTS.md)."
---
Proof: test EngineKinds.AWiresRowsAreDescribedUnderWhenAndSend; Wires panel picture before and after on one build (KHY_EDITOR_WIRES_STEP=zones,wire), same rows and values, and picking another thing under When offering its own outputs in the same frame.
