---
id: lighting/a-mood-never-falls-back-to-a-bare-sky
title: "A mood has clouds of its own, so a missing sky picture still leaves a living sky"
area: lighting
kind: fix
status: queued
date: 2026-12-06
tasks: [G264, G247]
tags: [sky, mood, clouds, weather]
what: "Kees's demo review asked for a sky in particles, procedural, ragdolls, retarget, water, racing and cookbook, though all of them set a mood. The image moods fall back to a plain gradient when their Poly Haven picture is not on the machine (the cloud build cannot download it), and playful is a bare gradient."
why: "Only a weather script (ScriptWeather) put clouds in the sky; a mood had no clouds, and nothing moved them without weather."
how: "Mood fields clouds (0..1) and cloudWind (m/s), parsed, saved and in the editor's Sky rows; applyTo sets Lighting::weather.clouds; Application drifts them each frame (driftMoodClouds) unless a weather set another cover. Eleven engine moods set clouds. Test: Mood.CloudsDriftUnlessAWeatherSetsThem."
purpose: "A sky that must never look empty: give the mood clouds instead of relying on a picture or a script."
---
Over a sky picture nothing changes: the picture keeps its own clouds.

Drift precision (n78 build test): the offset was wrapped with a mod round +1e5 every frame, which rounds it to 1/128 m each frame; it now wraps only once past 1e5. Test: Mood.CloudsDriftUnlessAWeatherSetsThem.
