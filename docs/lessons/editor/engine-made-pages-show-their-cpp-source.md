---
id: editor/engine-made-pages-show-their-cpp-source
title: "The UI view said an engine page had no source file"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G600]
tags: [editor, ui, rmlui, source]
what: "Picking the lobby page (khy_lobby.rml) in the UI view said 'Made in code with no file', and a hidden element said its box was 0dp x 0dp."
why: "Pages the engine's C++ makes from a string (ui::Page::loadText) kept no trace of where that string lives; and a hidden element has no box, so its size read as zero."
how: "Page::loadText records its caller's C++ file (std::source_location) on the page; the UI view shows that file at the element's line and opens it read only in the Code view (the install's engine source when the build path moved). A hidden element says 'hidden (not shown)'."
purpose: "Every page in the UI view leads to the text it is made from."
---
Proof: Chaos Buddies editor, UI view, div#lobby.site: before 'Made in code with no file', after 'LobbyModule.cpp:122' with the lobby's own line lit; div#home (hidden): before 'Box now: 0dp x 0dp', after 'Box now: hidden (not shown)'. Same head.
