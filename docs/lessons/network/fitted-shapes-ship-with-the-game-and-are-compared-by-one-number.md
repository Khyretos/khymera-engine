---
id: network/fitted-shapes-ship-with-the-game-and-are-compared-by-one-number
title: Fitted shapes ship with the game and host and joiner compare one number for them
area: network
kind: technique
status: queued
date: 2026-12-21
tasks: ["G813"]
tags: [kontact, shapes, shape fit, join, packaging, determinism, protocol]
what: "Shapes fitted at start (shapes.fit) can come out a hair apart on two machines, so online a crate rests or a wheel meets a kerb a little differently on each screen, and nothing said so."
why: "Comparing bytes of float shapes fails on harmless noise; comparing nothing hides a real mismatch (an older build, shapes cooked apart). A number over the shapes counted in 0.1 mm and 1/10000 turns, by key, is the same for the same shapes and changes when a part moves 1 mm."
how: "tools/packaging/ship_shapes.py copies the packing PC's fits into <game>/shapes/shape-fits.bin; the engine reads it before the first fit (FitCache::readShipped) so no machine fits them; shapefit::shapesNumber (FNV-1a, by key, q and -q the same) goes in HelloMsg/WelcomeMsg::shapes (protocol 14). Different numbers are logged on both sides (NetClient::shapesDiffer, NetServer::shapesDiffered); KHY_NET_SAME_SHAPES=1 turns the joiner away."
purpose: "Any online game whose collision comes from shapes made on the player's machine: ship them, and compare a counted number at join the way breakables compare their seed."
source: HARD tasks thread, G813, 2026-12-21
---

## Check

`ShapeFit.ShippedFitsAreFoundAndTheirNumberChangesOnlyWhenAShapeMoves` (order and 1e-6 noise keep the number, 1 mm
changes it, shipped fits are found and never written to the user's cache) and
`NetSession.AJoinerWithOtherShapesIsToldAndTurnedAwayOnlyWhenTheServerAsks`. `tools/packaging/test_ship_shapes.py`
holds the engine's number for one file, so the script and the engine cannot drift apart.

## Open

`tools/export` does not run ship_shapes.py yet, and exact shapes cooked at import are not in the number.
