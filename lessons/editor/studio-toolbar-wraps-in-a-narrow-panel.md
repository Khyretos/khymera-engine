---
id: editor/studio-toolbar-wraps-in-a-narrow-panel
title: "The Animation Studio's toolbar and note ran off the panel at 1280x720"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G754]
tags: [editor, layout]
what: "BUILD's G157 run on e9955afe5 at 1280x720: Motion Recorder and the 'Can't load ...' note were cut at the panel's edge."
why: "The toolbar used sameLine for every button and the note was drawn unwrapped."
how: "Isolate/Frame/Clear/Motion Recorder go on the next row when they don't fit (sameLineIfFits); the note wraps at the panel's edge."
purpose: "The Studio works at 1280x720."
---
Proof: the G157 uitest at 1280x720 shows the whole toolbar and a wrapped note.
