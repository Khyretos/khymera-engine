---
id: editor/docs-list-follows-a-link
title: "A link to a page lower in Docs left its lit row scrolled out of the list"
area: editor
kind: fix
status: queued
date: 2026-12-13
tasks: [G619]
tags: [editor, docs]
what: "Docs > Game: a link on a page opened a page further down the list; the row lit up but stayed out of sight, so the list didn't show which page was open."
why: "The list only scrolled by hand; following a link changed the picked page without telling the list."
how: "Following a page link sets DocsViewState::revealPage; the list scrolls the lit row to its middle once (gui::setScrollHereY) when gui::isItemVisible says it is out of view."
purpose: "The list always shows where you are, like an editor's file tree revealing the open file."
---
Proof: before/after shots on the same build: a link on the first page to a page low in a long list.
