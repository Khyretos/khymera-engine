---
id: editor/a-struct-given-a-new-field-needs-it-in-every-brace-init
title: "A struct given a new field needs it named in every brace-init, or GCC warns"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G926]
tags: [cpp, warnings, gcc, thumbnails]
what: "G926 added WriteJob::text (a picture's .box sidecar) but two older WriteJob{file, rgba} brace-inits in ThumbnailModule.cpp left it out, so GCC's -Wmissing-field-initializers warned on BUILD's gate. Both now pass {} for text."
why: "A gate that warns hides the next real warning; the new field's own user was written with all three, the two old ones were not looked at."
how: "grep every `WriteJob{` and `WriteJob job{` after adding the field and give each the new member, here {} (no text: a PNG)."
purpose: "A clean gate build with no warnings from the editor's thumbnail writer."
proof: [engine/src/modules/ThumbnailModule.cpp]
source: "BUILD g1221 gate, 19 Dec"
---

## Keep in mind

After adding a member to an aggregate, grep its brace-inits across the repo in the same commit.
