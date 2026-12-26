---
id: ui/a-bar-beside-a-panel-stops-where-the-panel-starts
title: "G905: a button bar beside a side panel stops where the panel starts"
area: ui
kind: fix
status: queued
date: 2026-12-19
tasks: [G905]
tags: [ui, rmlui, layout, character-creator, editor]
what: "In the character creator's Realistic/Anime buttons sat under the panel's 'Create your character' title when the view was narrow (the editor's scene view, Windows list E on 49e3e11e1)."
why: "The top bar (#views) was placed with left and top only, so it was as wide as its buttons and ran under the panel on the right (drawn after it, so on top); the bottom bar (#actions) already stopped at right: 470dp."
how: "#views gets right: 470dp too (the panel's 16dp margin + 440dp width + a gap): its inline buttons wrap to a second row before the panel."
purpose: "An absolutely placed bar beside a fixed-width panel always names its right edge, so a narrow window wraps it instead of hiding it."
---
Proof: character_creator in the editor (scene view about 1000 px wide) before and after on one build: after, Realistic and Anime are on a second row left of the panel and the title reads clear.
