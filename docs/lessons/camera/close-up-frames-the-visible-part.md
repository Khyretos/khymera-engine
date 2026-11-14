---
id: camera/close-up-frames-the-visible-part
title: A close-up frames the face in the part of the view you can see
area: camera
kind: fix
status: merged
date: 2026-11-14
tasks: [137c, 137f]
tags: [camera, close-up, framing, panel, follow camera, rmlui]
what: The animal close-up camera sat 2.8x too far back, aimed in front of the body instead of the face, and framed behind the side panel.
why: A close-up that misses the face, or puts it behind a panel, is useless for a look check or a game.
how: Put the framing in the follow itself, measure the animal in the drawn pose, aim along where the snout points, and frame only the part of the view the panel leaves (lay the UI out first, then read its size).
purpose: Any inspect or photo camera in a game frames against the visible view and the drawn pose.
source: 137c rounds and 137f, 2026-11-13/14
proof: [showcase/3d-gameplay/task137f/]
related: [assets/follow-the-source-engines-rules]
---

## Lessons (tested)

- A follow camera that sets its target every frame silently undoes any one-off framing.
- A "head" is the bones under the head bone only for small rigs; ears and trunks hang below it. Measure the
  skull on the head bone itself; a camera's closest distance is a limit too.
- "In front of the animal" is not "in front of its face".
- An RmlUi element's size is only true after a layout: lay the document out first (`UpdateDocument`). The
  panel test failed with exactly 100% on the old code and passes with 22.8%.
- A camera that only ever steps back keeps one bad frame forever: work from the base distance each frame.

Open (animals at the bottom): rat, hen and meerkat camera inside the head; elephant ears cut.
