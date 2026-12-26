---
id: sound/a-ping-asked-for-plays-without-the-games-sounds
title: "The Assistant's ping plays its own chime, and the editor finds the project's sounds"
area: sound
kind: fix
status: queued
date: 2026-12-20
tasks: [G138]
tags: [editor, assistant, sound-library, earcons]
what: "\"Ping when it answers or asks\" was silent in the Starter Game. In the KD copy it was silent too, until KHY_SOUNDS_DIR named KD's assets/sounds."
why: "Phone-thread G138 retry on dbd4c24c8, 20 Dec: the log said \"No sound for 'ui.activate' (no sound library): silent\"."
how: "The ping played the earcon through the game's sound library only, and a new project has none. The editor also looked for the library only next to the program and in the folders above it, never in the open project. Now AudioModule::playChime plays the library's ui.activate when the library has it and the generated earcon otherwise, whatever generatedSounds and the menu-sound setting say. loadLibrary also tries the open project's assets/sounds/sound_events.* first, the way an isolated game already does. KHY_SOUNDS_DIR and the sound library setting still win."
purpose: "A sound the person switched on is heard in every project, and an editor opened on a game uses that game's sounds."
proof: [engine/src/modules/AudioModule.cpp, engine/include/khy/modules/AudioModule.h, engine/src/modules/EditorAssistantUi.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

Starter Game, Assistant ping on: ask a question, and when the answer comes a short chime plays. Open KD from the launcher with no KHY_SOUNDS_DIR: the log says "Sound library: 61 events from <kd>/assets/sounds/...", and the ping is KD's ui.activate. Not run here.

## The lesson

A sound the person asked for can't depend on the game having made one: give it a sound of its own to fall back on, and look for the game's sounds where the game keeps them.
