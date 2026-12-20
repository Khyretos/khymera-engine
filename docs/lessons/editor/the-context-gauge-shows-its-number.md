---
id: editor/the-context-gauge-shows-its-number
title: "The Assistant's context circle shows its share, so it is not taken for a busy spinner"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G287, G133]
tags: [editor, assistant, gauge]
what: "During the G287/G133 checks, a busy spinner seemed to stay under the mic after every finished answer, in both sessions."
why: "Assistant checks on c53eef97d, 20 Dec (SEEN)."
how: "It was the context circle (Kees 2026-12-04): a grey ring with a short orange arc for the share of the model's context in use. Early in a conversation the arc is a few percent, which looks just like a loading spinner. The share is now written in the ring's middle, sized to fit its hole (a smaller size for 100), and turns red at 80% along with the arc. The tooltip uses the same number."
purpose: "A gauge that stands still never looks like the editor is still working."
proof: [engine/src/modules/EditorAssistantUi.cpp]
source: "EDITOR, check finding 20 Dec"
---

## How to check it

Open the Assistant and ask a question. When the answer is in, the circle under the mic has a number in its middle (for example 2), and hovering it shows the same percent in the "Context" tooltip. The three working dots are gone. Not run here.

## The lesson

A part-filled ring is the shape everyone knows as "loading": a gauge drawn that way needs its number on it, or it will be read as busy.
