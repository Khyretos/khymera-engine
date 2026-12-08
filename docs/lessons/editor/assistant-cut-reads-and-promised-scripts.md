---
id: editor/assistant-cut-reads-and-promised-scripts
title: "Assistant: a cut read said it was whole, and a promised script was never written"
area: editor
kind: fix
status: queued
date: 2026-12-08
tasks: [G454]
tags: [assistant, tools, local-model]
what: "PC n130, qwen3.5:9b on a CB design page: the assistant called spawn protection and ordering missing (both exist) and ended on 'I'll write a new script' with no file. The Say tooltip covered the answer all turn."
why: "Tool answers were cut at 4000 characters mid-text while read still said every line was there, so the model never saw most of crates.lua and rules.lua; a promise in the last reply ended the turn."
how: "khy_assistant fit_result cuts a read at a whole line with lines, end, more and next_start; a reply that promises to write with no file written is sent back once to write it; the prompt says find before calling a system missing; the Say tooltip shows only before the first message."
purpose: "A tool answer never claims more than the model got, and a turn that says it will build ends with the file."
---
Tests: tools/agent/test_khy_assistant.py CutReadsAndPromises (a 944-line script read in parts, a promise sent back
until the file exists). The real check is the same question on the PC with the same local model.
