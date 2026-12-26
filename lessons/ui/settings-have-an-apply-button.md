---
id: ui/settings-have-an-apply-button
title: "The Settings page has an Apply button and says what is kept"
area: ui
kind: fix
status: queued
date: 2026-11-28
tasks: [G147]
tags: [settings, menu, apply, vulkan, game-shell]
what: "Kees (voice note 13, after Vulkan on Windows worked): changing a setting there was no button to apply it. Rows already changed the game as they were picked and Back saved them, but nothing said so, and the GPU API waits for a restart."
why: "A player who sees no Apply does not trust that a change took, and leaves the page to find out."
how: "GameShellModule's Settings page: an Apply button (uses every change, saves it now, the bindings too) and a live line under it, 'Changed: Apply keeps it.' or 'Applied and kept.'; its hint says a new GPU API is used from the next start. [theory] until a PC look."
purpose: "Any settings screen: an explicit Apply, and a line that says whether everything is kept, even when changes show at once."
proof: [engine/src/modules/GameShellModule.cpp]
source: "Voice notes 2026-11-28 note 13, TASKS G147"
related: []
---

## How to check it

In any game, Esc > Settings, change Frame cap: the line under Apply says "Changed: Apply keeps it."; press Apply:
"Applied and kept.", and settings.json holds the new value.

## Lesson

Live preview and an explicit Apply are not either-or: show the change at once, and still give the button that
says it is kept.
