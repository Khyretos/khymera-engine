---
id: editor/panel-menu-on-a-bottom-group-ran-off-screen
title: "The panel menu on a minimised bottom group ran off the screen"
area: editor
kind: fix
status: queued
date: 2026-12-08
tasks: [G132, G284]
tags: [editor, docking, imgui, menus]
what: "The arrow menu at a panel group's corner on a minimised bottom group opened under its tab bar, past the window's edge: only its first row showed and Restore could not be reached."
why: "ImGui pins that docking menu under the tab bar with SetNextWindowPos(Always) every frame, and a pinned window is never kept on the screen."
how: "Our menu handler turns the pin off after the first (hidden) frame (SetWindowPosAllowFlags), so ImGui places it as any popup: at the arrow, flipped above when there is no room. Moving it with SetWindowPos inside the popup drew an empty box (content clipped to the old place)."
purpose: "Every editor menu stays whole on the screen wherever its button is."
---
Proof: uitest proof check G132 (tools/editor/uitest/proof_1206.py) on n124: menu, Minimise, menu again (Restore
reachable above the tabs), Restore. Before, the same run broke on "no control called 'Restore'".

G284 (every panel black, only the side bar left, 4 Dec) was not reproduced since n80; the editor now logs its windows
and layout once when no panel but the left column has drawn for 120 frames (EditorModule::watchLostPanels), so a
return of it can be read in the log.
