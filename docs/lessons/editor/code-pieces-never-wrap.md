---
id: editor/code-pieces-never-wrap
title: "A script's hover preview wrapped long lines into one-letter columns"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G759]
tags: [editor, layout]
what: "BUILD on 1bad4bd02: hovering a .lua file in Files showed its lines broken into columns one letter wide."
why: "codeLines draws a line as coloured pieces side by side; a tooltip pushes a capped wrap width (G618), and every piece that started past that edge wrapped on its own."
how: "codeLines pushes no wrapping (pushTextWrapPos(-1)) for its lines; fileHead already cuts them at 90 letters."
purpose: "Code previews read as code in tooltips, Source Control diffs and the UI view."
---
Proof: a PC picture of the Files hover preview of scripts/guide.lua.
