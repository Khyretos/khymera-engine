---
id: editor/game-design-docs-in-the-project
title: "A game's design pages live in its docs/ folder; the editor and assistant read them"
area: editor
kind: direction
status: queued
date: 2026-12-08
tasks: [G454]
tags: [editor, assistant, docs, design]
what: "Kees 8 Dec: a game's design documents and their pictures belong in the game's project, shown in the editor with no other site, and the tool assistant must read them to answer questions and build the missing systems."
why: "Design pages kept on outside sites are out of reach while making the game, and the assistant could only search the engine manual, not the game's own plan."
how: "khy/DesignDocs.h lists a project's notes and docs/**/*.md; the Docs panel's Game tab draws a page with its picture lines; khy_agent op design lists and searches them; the assistant's prompt says to read them before building."
kees: "the design documents of the game itself can be in the project of the game... and the tool assistant can also read those files and implement the missing systems"
source: "Kees, 8 Dec 2026, 11:58"
purpose: "Keep each game's plan, sketches and decisions as Markdown pages with pictures in its docs/ folder, so the editor and the assistant work from the same plan."
---
A picture shows when it is on a line of its own (`![what](pics/x.png)` or `<img src="...">`), read beside the page.
A web picture is named, not fetched. The Code view's Markdown preview draws them the same way.
