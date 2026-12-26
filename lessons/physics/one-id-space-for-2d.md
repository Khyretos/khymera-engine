---
id: physics/one-id-space-for-2d
title: "Every 2D thing takes its id from one counter, so remove never hits the wrong kind"
area: physics
kind: fix
status: queued
date: 2026-11-24
tasks: [G19, 234]
tags: [2d, twod, id, remove, sprite, body, bug]
what: "The 2D kit: twod.remove(arrowBody) took away the hero's sprite. Bodies (World2D) counted their own ids from 1, like sprites, so the arrow's body and the hero's sprite had the same number; and remove never removed a body at all."
why: "Bug G19 from the Kenney 2D demo: the first arrow hit deleted the hero."
how: "ScriptTwoD gives a body its id from m_next, the counter sprites, maps, lights, occluders and rigid bodies already share; World2D::add keeps a given free id. twod.remove removes a body of that id too."
purpose: "Any API where one remove(id) works on several kinds of thing."
kees: ""
source: "Bug G19 (2D thread, 2026-11-24). Test ScriptTwoD.RemovingABodyNeverRemovesASpriteWithTheSameNumber."
settings: []
related: []
---

## Lesson

When one function takes an id for many kinds of thing, every kind must
draw its ids from the same counter. Two counters make two things with
the same number, and remove takes away whichever it finds first.
