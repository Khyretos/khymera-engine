---
id: editor/the-assistant-sends-small-pictures-and-quit-returns-to-the-editor
title: "The assistant sends small pictures and saves as it goes; Quit returns to the editor"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, assistant, screenshot, image size, 400 error, chat history, answer file, quit, play]
what: "Kees's voice notes of 4 Dec: the assistant became unusable with a 400 error after a wide screenshot; it asked 'is this the picture?', he said yes, and it waited 10 minutes; a hang lost the whole chat; Quit in a game started from the editor closed everything."
why: "Ultrawide screenshots went to the API at full size, and with many pictures in one request the API refuses any side over 2000 px. The panel wrote the answer to a path built from its own working folder (play/runtime) while the assistant waited on another path, and the write was never checked. The chat was saved only at the end of a turn. Quit called requestClose with no hook for the editor."
how: "tools/agent/khy_assistant.py shrinks every picture to at most 1568 px on its long side (Pillow, else ffmpeg, cached by hash) and keeps only the 12 newest pictures in a request, older ones become a line of text. chat.json is written through a .part file and os.replace before the first step and after every step. The ask event carries the answer file's full path; EditorAssistantUi writes there, checks the write, falls back once and shows an error line when both fail. GameShellModule::quitGame asks onQuit first; the editor's hook closes the menu, pauses and shows the editor."
purpose: "Anything an editor tool sends to an outside API or waits on: size inputs to the API's documented limits, save state as you go, and hand over exact paths instead of rebuilding them on both sides."
kees: "It sends a picture with too big dimensions and now it's unusable ... I said yes and it waited 10 minutes."
source: "Anthropic Messages API vision docs (long side 1568 px recommended, 2000 px limit with many images). Godot's editor stops the running scene on its Stop button rather than closing the editor."
related: [editor/play-means-the-editor-steps-aside]
---

## Lesson

A tool that talks to an outside service sizes what it sends to that service's limits, saves its state after every step,
and tells the other side the exact file it will read. A game run from the editor quits back into the editor.

## Proof

tools/agent/test_khy_assistant.py: a 3440x1440 screenshot goes out at most 1568 px wide and only the 12 newest pictures
are kept. The rest is [theory] until the PC run: a wide screenshot without a 400, the Yes answer read at once, Quit from
F5 play returning to the editor.
