---
id: editor/assistant-history-lists-the-open-one-and-deletes-one
title: "Assistant History lists the open conversation too and deletes one at a time"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G287, G133]
tags: [assistant, history, conversations, delete]
what: "With two conversations, the assistant's History listed only one: the open one was left out. The only way to delete was 'Delete old conversations', all of them at once."
why: "khy_assistant.py --chats listed only the kept chat-<time>.json files; chat.json (the open one) was never in the answer. The popup had one delete button for the whole list."
how: "--chats also answers 'open' (chat_summary of chat.json); History shows it first, marked '(open now)', not pickable. Each kept row has a bin that asks twice (--delete-chat <file>, kept files only, never the open one or a path elsewhere)."
purpose: "History shows every conversation of the project, and you can delete a single one without losing the rest."
---
Test: test_khy_assistant.py KeptChats.test_the_open_one_is_listed_and_one_kept_one_can_go. PC proof: the G287/G133 Opus rows again (History shows 2 rows after New conversation, one bin press asks, the second deletes that one).
