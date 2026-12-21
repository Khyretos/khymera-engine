---
title: Phones and small machines
description: Games export to Android with touch controls, and the engine starts on old laptops, handhelds and PCs without a graphics card.
weight: 60
---
**What works in 0.1.0**

- Games export to Android (9 or newer, with Vulkan) as an app, with touch controls on screen.
- Phone, Steam Deck and handheld profiles pick resolution, effects and frame rate on their own, and the player can still change everything.
- No graphics card? The engine notices, draws on the processor and starts at a lower resolution without heavy effects.
- A build for older processors without AVX2.
- Measured: the physics demo breaking things, drawn on the processor on one single core.

<div class="gallery">

{{< shot src="media/alpha/alpha-free-phone-showcase-c155d2443.webp" caption="The showcase's parkour lane on an Android phone, with touch controls." >}}

</div>

**Try it:** export a demo with the editor's Export window, or start any demo on an old laptop. Read more on [Potato computers welcome](/#potato), in the manual's [Android guide](/docs/ANDROID.html) and [platforms page](/docs/PLATFORMS.html).

**Still rough**

- The editor runs on a PC; phones run the games.
- Some demos are slower on phones than we want, and the low settings on phones are still being tuned.
- The iPhone, iPad and macOS builds have not run on real devices yet.
