---
id: sound/the-ears-follow-the-camera-the-player-sees
title: "The ears follow the camera the player sees, not gameplay's camera"
area: sound
kind: fix
status: queued
date: 2026-12-20
tasks: [G372]
tags: [listener, camera, voice, camera.hold]
what: "AudioModule put the listener on Application::camera() during updates; a script's held or directed shot (camera.hold, camera.path) is only put on the camera after the updates, and taken off again before the next ones."
why: "A game that only holds shots (surf_beach's chase camera) never moves gameplay's camera, so the ears stayed on the scene's start camera: surf voice '57 m from the listener, range 45 m' on both PCs with the two surfers 3 m apart, so nobody was heard."
how: "The listener (and VoiceModule's talkers without AudioModule) uses Application::lastShownCamera(), the camera the last frame was drawn from."
purpose: "Sound and nearby voice are heard from where the player looks, also in games that drive the camera from a script."
proof: []
---

G372 run A r2 on fe29952fc (soucouyant host, Windows client): both logs said "player N is not heard: out of hearing range:
57 m from the listener, range 45 m" for the whole run, and the reason never changed. surf_beach puts the surfers 3 m apart on
the sand with the chase camera 6.5 m behind, and identical data on both PCs. Application::update resets the camera to
gameplay's own (`if (m_cameraDirected) m_camera = m_gameplayCamera`) before the modules' updates, so AudioModule read the
start camera every frame. Check: the G372 r3 run's out-of-range line names the listener point; after this fix it is the chase
camera (about x 64, z 17), and each side says "Hearing player" with played > 1000.
