---
id: world/an-editor-writes-where-the-user-keeps-things
title: An editor never writes into the source tree; shipped data is read, the user's file wins
area: world
kind: fix
status: queued
date: 2026-11-23
tasks: [158]
tags: [blueprint, edits, user-data]
what: The city plans editor wrote city-<seed>-b<unit>.json into demos/crowd_demo/data/blueprints whenever that folder existed.
why: A run changed the checkout, and the same edits would not follow the user to an installed game.
how: The edits folder is KKE_TOWN_EDITS or userDataFolder("crowd_demo")/blueprints. data/blueprints ships edits that are only read; the user's file wins; taking every edit out writes an empty file so a shipped one does not come back.
purpose: Running a demo leaves git status clean.
proof: []
---

Related: 218-31 (pieces up after a wall out) was the merged room being furnished again; the test says what must hold.
