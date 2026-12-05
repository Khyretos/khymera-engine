---
id: editor/the-assistant-stays-usable-while-it-works
title: "The assistant stays usable while it works; each skill and tool has its own switch"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, assistant, skills, tools, copy, code block, usage, microphone]
what: "Kees, 3-4 Dec: settings, New conversation and the other buttons were greyed out while the assistant worked (only Reload was not); clicking Skills switched them all off instead of choosing which; code in an answer could not be copied; the usage circle sat at the end of the pills."
why: "One beginDisabled(running) covered the whole top row. The pills' lists showed their entries with one switch for the whole pill. Code fences were drawn as plain lines."
how: "Only Undo waits for the answer (it is still changing files); New conversation stops the answer first; the model and settings apply from the next question. Each entry in a pill's list has a checkbox, kept as pill/item in --off (khy_assistant.split_off): skills, engine and manual tools and MCP tools are left out one by one, and a pill is lit only while one of its entries is on. drawMarkdown draws a code block with a Copy button at its top right. The usage circle is under the microphone (right-click the microphone picks the input, G146)."
purpose: "A tool panel greys only what would break while it works, and every list of switches switches each entry."
kees: "Why are the settings greyed out when it starts working ... I'd like to click on the skills to see the list of skills and then being able to enable them."
source: "Claude Code's and Cursor's tool and MCP lists, a switch per entry; GitHub's copy button on code blocks."
related: [editor/the-assistant-sends-small-pictures-and-quit-returns-to-the-editor]
---

## Lesson

While a tool works, grey only the actions that would break its work, and let a list switch each of its entries.

## Proof

tools/agent/test_khy_assistant.py test_one_entry_of_a_pill_can_be_switched_off. The panel is [theory] until the PC run.
Conversation tabs (double-click to rename) are still to do.
