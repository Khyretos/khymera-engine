---
title: Networking
description: Host and join games, find friends on your network, server-authoritative physics and dedicated servers.
weight: 50
---
**What works in 0.1.0**

- Host and join games, and find games on your network without typing an address.
- Server-authoritative physics, with compact state updates, events and corrections.
- Lag, jitter and packet loss simulation built in, so you can test a bad connection at your desk.
- A dedicated server program with a settings file, password, admin and ban lists, and a console.
- Measured: 1,000 players at once, on four servers of 250 each, on one 12-core machine.
- Deterministic sessions and replays that can prove a run.

<div class="gallery">

{{< shot src="media/alpha/G640r3-40992f280-sheet.webp" caption="Local multiplayer: split screen on OpenGL and Vulkan, and two windows." >}}

</div>

**Try it:** the showcase with `KHY_NET=host` on one PC and `KHY_NET=join` on another, or the party, tennis and racing games online. Read more on [Play together](/features/networking/) and in the manual's [networking guide](/docs/NETWORKING.html).

**Still rough**

- More players per server, a cheaper tick at large player counts, and protection against fake connections that fill the slots come after the alpha.
- What a player's own machine pays to draw a full server of 250 people is still being measured.
