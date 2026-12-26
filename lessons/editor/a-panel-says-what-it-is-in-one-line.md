---
id: editor/a-panel-says-what-it-is-in-one-line
title: "A panel says what it is in one line; the long steps open on request"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G351]
tags: [editor, assistant, ui-view, polish, panels]
what: "The panel pass of 6 Dec (Kees: many small panels still unrefined): the Assistant's setup steps filled its whole column in every view when no model answered, and the UI view named twelve layers the same way, ui.open in <script>."
why: "A panel that shouts setup steps or repeats one label hides what it holds; a name has to tell rows apart."
how: "Assistant: one line (No AI model answers: why) with Retry, the steps folded under How to set it up. UI view: a page a script made from text is named by its id or its first element's id, with the script after it."
purpose: "Each panel reads at a glance: what it is, and what to do next."
---
Code: engine/src/modules/EditorAssistantUi.cpp (the setup card), EditorUiTab.cpp (docLabel). The full list of panels, gaps and the
EP polish items is the panel audit the EDITOR thread wrote for LIST on 6 Dec.
