---
id: performance/a-start-never-looks-frozen
title: "A start never looks frozen: a moving load screen, slow work on a worker thread"
area: performance
kind: fix
status: merged
date: 2026-11-15
tasks: [217]
tags: [loading, load screen, progress bar, startup, worker thread, background, streaming, town, frame budget, responsiveness]
what: "The town demo showed the intro's last frame (or nothing) for many seconds while it built, with the window not answering; Kees thought the PC or the command had frozen and cancelled starts that only needed time."
why: "Kees 2026-11-15: \"sometimes i think the pc or command froze and i end up canceling the command which is unnecesary because i just had to wait\". A wait is fine; a wait that looks like a hang is not."
how: "(1) Engine-wide: Application::run keeps the intro's finished logo up as a load screen with a progress bar under the name, redrawn between the modules' init() and whenever a module calls Application::reportLoading(fraction, what), at most 60 times a second, pumping the window's events (a close is kept). Each module's share of the bar is how long it took last time (a small load-times file in the user cache), so the bar runs at an even pace; the shown bar eases, never goes back and creeps while a step is quiet. Terrain::erode reports its drops, so even the island's erosion moves the bar. (2) The town: the plan (kke_crowd::buildTown, pure) and the parsing of every model file it names run on a worker thread; while it plans at the start the main thread only waits on the future and keeps the bar moving. (3) The rest (pieces, kit walls, lamps, people) is built a few milliseconds a frame from frameStart (it runs while the title menu pauses the game), under a bar at the top (kke::LoadingBarModule), so the menu runs at full speed while the town goes up. Benchmarks and recorded runs (KKE_SHOTS, KKE_FIXED_DT) still build it all at once so their frames count from a whole town."
purpose: "Every start and every big build: show movement within a second, put pure work on a worker, hand GPU work over within a frame budget; never block the main thread on something the player can't see progressing."
kees: "sometimes i think the pc or command froze and i end up canceling the command which is unnecesary because i just had to wait"
settings:
  - name: KKE_LOAD_SCREEN
    default: 1
    range: 0 or 1
    does: 0 turns the load screen off (the intro's frame stays up as before)
  - name: KKE_TOWN_STREAM
    default: "1 (0 in benchmarks and recorded runs)"
    range: 0 or 1
    does: the town goes up a little each frame behind the menu; 0 builds it all at once
  - name: KKE_TOWN_BUDGET_MS
    default: "unset: the share follows the frame (task 217b, performance/streamed-work-takes-what-the-frame-has-left)"
    range: 0.5 to 100 ms
    does: a fixed share of each frame while the town builds
proof: [showcase/3d-gameplay/task217/]
related: [performance/make-first-use-things-while-loading, performance/decode-sounds-off-the-frame]
---

## Tests

tests/test_load_progress.cpp: each step's share from last time's times, even shares when never
measured, the bar eases, never goes back and creeps while stuck, the times file round trip.
The crowd demo logs "town planned on a worker in N ms; M model files parsed there" and
"town built in S s (a little each frame)".

## Soucouyant result (2026-11-16)

Merged at e769294c (0 warnings, 3151 pass). The menu and load bar over the town work. Proof: showcase/3d-gameplay/task217/town-start.mp4, bench217.csv. Open (217b): streaming builds the town in 4-8 s against 0.3 s all at once, because each frame waits on the whole GPU queue for uploads (VulkanDevice.cpp:31, 522 waits, 721 ms); the menu over the town runs at 21-24 fps; start is still about 3 s to the window; the Tab rebuild freeze is still there.
