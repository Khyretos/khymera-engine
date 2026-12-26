---
id: editor/clip-viewer-bones-fly-scroll-and-let-go
title: "G169: Clip Viewer bones didn't fly or scroll, its overlay stayed, Docs hid tools"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G169]
tags: [editor, animation, docking, layout]
what: "BUILD g45 on b302d76a4: a Bones list pick didn't fly the camera; a joint clicked in the view wasn't scrolled to in the list; the bone overlay stayed after leaving the Clip Viewer; the timeline was 55 px at 1920x1080; Docs docked beside the Scene view filled the Animation view."
why: "Fly-to-bone existed only in the Studio (studioFrameBone). The Clip Viewer's 'visible' flag was only cleared by its own panel, which isn't drawn outside its view. Three fixed columns beside the stage left the timeline the remainder. Docs beside the Scene view lives in the game's own node, which the Animation view's tools share."
how: "EditorClipUi: clipFrameBone on a list pick; scrollToBone on a scene pick; clipLeftView (from viewPanels) lets go of the pose and the overlay; narrow, the timeline goes full width on top with clips and side tabs under it. EditorViews: Docs in the middle node isn't drawn outside the scene views (and is no longer moved by the G348 check); showDocs elsewhere moves it to the bottom panel."
purpose: "The Clip Viewer works like the Studio and leaves nothing behind; a docked Docs never hides a view."
---
Proof: the G169 run (Docs beside Scene view; Clip Viewer: pick calf_r in the list, click a joint in the view; back to Scene) and the Clip Viewer at 1920x1080.
