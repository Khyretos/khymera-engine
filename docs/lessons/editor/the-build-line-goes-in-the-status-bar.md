---
id: editor/the-build-line-goes-in-the-status-bar
title: "The build line drew over the editor's status bar: it is now the bar's last item"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G747, G703, G650]
tags: [build stamp, status bar, proof runs, overlay]
what: "In a proof run with the editor open, the build stamp (G650) drew on top of the status bar's last item, the game's name: both unreadable (Windows picture G296-ui-no-files-948658599.png, row 158 audit fault 1)."
why: "The stamp is an overlay pinned to the window's bottom right corner, the place the editor's status bar keeps its game name. It knew to rise over the on-screen keyboard (G683) but not about the bar."
how: "EditorModule::statusBar adds the line as its last item (red on a mismatch) and calls noteBuildStampShownInUi(frame); DebugUi::drawBuildStamp skips the overlay while buildStampShownInUi(frame) says the bar showed it this frame or the last. Closing the editor brings the overlay back one frame later."
purpose: "Every proof picture of the editor shows its build and the game's name, both readable."
---
Test: BuildCommit.TheOverlayStaysOffWhileTheStatusBarShowsTheLine. Picture owed on the PC: any editor proof run (KHY_EDITOR=1 with KHY_SHOTS), bottom right shows "... Chaos Buddies  build <hash>" side by side.
