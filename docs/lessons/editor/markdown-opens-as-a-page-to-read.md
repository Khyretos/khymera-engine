---
id: editor/markdown-opens-as-a-page-to-read
title: "A Markdown file opens as a page to read, with Read, Split and Text buttons"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, code view, markdown, readme, preview]
what: "Kees, 4 Dec: the readme viewer should be the rendered readme itself, with a toolbar on top to switch to the code, like Trilium."
why: "A Markdown file opened as a code editor with the rendered page beside it; the only switch was Hide preview."
how: "Markdown files open in Read: the rendered page over the whole width, no text box. The tab bar has three buttons: Read, Split (the text with the page beside it, as before) and Text (the text alone). The one in use shows its name."
purpose: "A file that is mostly read (a README, a guide) opens to be read; editing is one click away."
kees: "The readme viewer should just be the immediate readme viewer itself ... the icon would be the code viewer and the regular viewer."
source: "Trilium's note toolbar (read-only and source views); VS Code's Markdown preview."
related: [editor/ui-tab-shows-how-a-page-is-built]
---

## Lesson

Open what is read as a page, with the source one button away.

## Proof

[theory] until the PC run: open a game's README.md from the Project panel.
