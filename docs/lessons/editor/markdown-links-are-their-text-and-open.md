---
id: editor/markdown-links-are-their-text-and-open
title: "Docs > Game showed Markdown links as raw [text](target)"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G617]
tags: [editor, docs, markdown]
what: "The Docs > Game page and the Code view's Markdown preview drew '`[docs/SPEC.md](docs/SPEC.md)`' exactly as written: the small Markdown reader knew bold, code and pictures on their own line, but no links."
why: "flowText cut a paragraph only at ** and ` marks, and a paragraph without those marks skipped it and was drawn as plain text."
how: "designdocs::spans cuts a line into text and links ([t](u), [t](<u>), inline ![alt](f), <https://...>). flowText draws a link's words cyan and underlined, with the target in a tip. A web link opens the browser. A page link opens that design page in Docs, or the file in the Code view, and says so when no file is there."
purpose: "A design page reads as written and its links go to the page they name, as in any Markdown viewer."
---
Proof: tests DesignDocs.ALinkIsItsTextWithWhereItGoes and DesignDocs.APageLinkIsReadBesideThePageAndWebLinksAreLeft. Before/after shots of Docs > Game (Chaos Buddies README) on the same build, and a click on the link that opens the linked page.
