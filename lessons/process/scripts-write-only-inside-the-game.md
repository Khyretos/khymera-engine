---
id: process/scripts-write-only-inside-the-game
title: "Lua's video.record writes only into the game's folder or user://, and only a .webm"
area: process
kind: fix
status: queued
date: 2026-11-28
tasks: [rule]
tags: [security, sandbox, lua, mods, video, paths]
what: "video.record took any absolute path, so a script or a downloaded mod could write (overwrite) any file the player can, outside the game."
why: "A game's scripts and its mods are other people's code; what they may touch on the player's computer has to be the engine's rule, not their good manners."
how: "khy::videoRecordPath (ScriptModule.h): a relative path under the game's folder or 'user://name' under userDataFolder(\"recordings\"); no full path, no '..' out, no link that leads out (weakly_canonical, then the path must stay under the root), and only .webm so it can't replace a script. Refused with the reason as video.record's second result. Same idea as Godot's res:// and user://. Tests: VideoRecordPath.*."
purpose: "Every Lua call that writes a file: resolve it against the game's folder or user://, refuse the rest with a reason."
proof: [tests/test_video_record_path.cpp, engine/src/modules/ScriptBindings.cpp]
source: "Coordinator 2026-11-28 13:54 NL (gap found on claude/integration since 481b83bc0)"
related: []
---

## How to check it

`khy_tests --gtest_filter='VideoRecordPath.*'`: a game-folder file and user:// pass; /etc, a folder next to the game,
'..' (also through user://), a .lua, a .txt, an empty name and a link out are refused, each with a reason.

## Lesson

Any path a script hands the engine is untrusted: give scripts named roots, never the whole disk.
