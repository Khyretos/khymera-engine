---
title: Modular by design
description: Physics, rendering, sound, networking and more sit behind the engine's own interfaces, so they can work together, be swapped or be left out.
layout: modular
---
A game talks to the engine, never to a library. Each system sits behind one small interface of the engine's own, so
they work together, one can be swapped for another, and what a game does not need is left out.
