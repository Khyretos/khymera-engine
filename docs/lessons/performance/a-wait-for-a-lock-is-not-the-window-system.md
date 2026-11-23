---
id: performance/a-wait-for-a-lock-is-not-the-window-system
title: Time the wait for SDL's joystick lock apart, so a slow pump is named right
area: performance
kind: technique
status: queued
date: 2026-11-23
tasks: [PF6d]
tags: [events, sdl, profiling, pad-thread]
what: "Window::pollEvents takes and lets go of SDL_LockJoysticks before SDL_PumpEvents (only with the pad thread) and reports the wait as 'events: pad lock'."
why: SDL_PumpEvents reached 5.4 ms in 9 demos. Its udev hotplug part takes the joystick lock, which the pad thread holds while reading pads, so some of that "system" time may be a wait, not the window system.
how: The lock is taken (recursive, so the pump still gets it at once) and timed; padsMs and systemMs start after it. The hitch text says "mostly waiting for the pad thread's joystick lock".
purpose: "One profile run on the PC says whether the 5.4 ms is the lock (then: read pads in shorter slices) or the compositor (then: nothing cheap to cut, write that down)."
proof: []
---

Reading SDL 3 source (events/SDL_events.c, SDL_PumpEventMaintenance): the pump runs D-Bus, the video driver, udev poll, audio, sensors and, with the hint off, not the joysticks. The test is `BenchRecorder.AnEventsHitchNamesThePartOfThePump`.
