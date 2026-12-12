---
id: editor/paused-game-is-silent-in-the-editor
title: "The game's music went on in the editor with no way to mute it"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G550]
tags: [editor, audio]
kees: "I quit the game and went to the editor but I'm still hearing the music. I can't mute the music."
what: "The game's music and sounds kept playing in the editor after leaving play, and there was no mute anywhere."
why: "Pausing stops the game's clock, not the mixer's voices; nothing in the editor touched the game's volume."
how: "AudioModule::setGameSilenced puts every sound category but Ui at 0; the editor sets it while the game is paused or the status bar's new Sound button is off (kept in the editor settings). Its own sound previews play as Ui. F5 play is always heard."
purpose: "The editor is quiet unless the game runs and its sound is on."
---
Test: AudioModule.ASilencedGameKeepsOnlyTheEditorsPreviews.
