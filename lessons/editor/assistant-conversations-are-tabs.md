---
id: editor/assistant-conversations-are-tabs
title: "The assistant's conversations are tabs under the model picker; a double-click names one"
area: editor
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, assistant, conversation, tabs, rename, history]
what: "Kees, 4 Dec: conversation tabs under the AI picker, double-click a tab to rename it. Earlier conversations were only in the History list."
why: "Going back to a conversation took the History popup and reading timestamps; nothing said what a conversation was about."
how: "The open conversation is the first tab, the six newest kept ones follow (their name, else their first words). A click carries one on (the open one is kept in its place); a double-click names it. The click waits 0.35 s so the first half of a double-click does not switch. Names live in .khy/assistant/titles.json and move with the file when it is kept or opened (khy_assistant.py --rename-chat, --title)."
---
History still lists every kept conversation and deletes old ones.
