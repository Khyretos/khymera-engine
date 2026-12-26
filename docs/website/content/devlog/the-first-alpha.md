---
# The release day goes in here and in the title at build time (tools/website/release_files.py --into).
title: "29 November - 22 December: the first alpha"
date: 2026-12-22
description: "Khymera Engine 0.1.0 alpha for Windows and Linux: what you can make with it now, what is new, and what comes next."
---
The first public alpha of Khymera Engine is here, for Windows and Linux. It is free and open source.
**[Download it](/download/)**, and read the [known issues](/known-issues/) first: it is early, and few people have
tested it.

![The editor with the walking tour open and running](/media/devlog/alpha-editor-8f1d19f1c.webp)

## What you can do with it now

- **Make a game in one window.** Start from a kit, press Play, and change the game while it runs. Scripts are Lua and
  load again the moment you save.
- **Break things.** Glass shatters, wood splinters, stone crumbles, metal dents, and what loses its support falls.
- **Move well.** Vaulting, climbing, hanging and wall jumps work from the start, and characters from different packs
  share animations.
- **Play together.** Host, join, or run a server of your own.
- **Send it to a friend.** Export to Windows, Linux, Android or the browser.
- **Play on an older PC.** Settings follow your machine, and without a graphics card the engine draws on the processor.

[Area by area](/areas/) says what works and what is still rough.

![A building coming down in the destruction demo](/media/devlog/alpha-implosion-8f1d19f1c.webp)

## New since 28 November

- **Houses you can walk through.** The engine makes a row of houses, a pair or a villa by itself, with rooms,
  stairs and gardens, and checks that you can reach every room.

![A generated row of three houses, with the roof and the upper floor see-through while someone walks in](/media/devlog/alpha-houses-8f1d19f1c.webp)

- **Vehicles.** Cars dent and bend, doors and bumpers come off, and a pickup tows a trailer.
- **Trees** in many shapes, which you cut with a notch and which fall over the hinge that is left.
- **Hair** made of strands up close, and of something much cheaper far away.
- **Weapon styles as files:** a stance and four attacks for each weapon, to try and change in the new Battle Test.
- **New demos:** surf with friends, ropes and chains, and the ideas behind the physics.
- **The editor** draws roads as curves, says what Undo took back, and Save now writes everything you changed. When a panel
  meets a fault, that panel closes and the editor stays open.
- **Bigger servers.** 1,000 players at once, on four servers on one 12-core machine.
- **A safe start.** When a game stops three times in a row while starting, the next start uses safe settings.
- **Safety.** We went through the engine for weak spots. Every way we know of for a stranger to run code, or to read or
  overwrite your files, is closed. A file made on purpose to do harm can still close the program.

## What comes next

- Repairs first, from what you tell us.
- Our own two games, Kreative Destruction and Chaos Buddies: they show us what the engine still lacks.
- More of a level made in the editor instead of in scripts.
- Better people in the character creator, and older demos brought up to date.

The [roadmap](/roadmap/) has the rest.

## Good to know

- The downloads unpack and start on Windows and Linux without the source or any tools.
- We haven't measured how it runs on your PC. The benchmark in the second download does.
- Still rough: walking down stairs, clothes in layers, and lakes on phones.
- The demos come without paid art, so some show plain blocks and simple stand-in figures.

Something breaks? [Tell us](/community/).
