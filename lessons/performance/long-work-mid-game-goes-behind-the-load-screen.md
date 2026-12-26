---
id: performance/long-work-mid-game-goes-behind-the-load-screen
title: "Long work mid-game goes behind the load screen; the start logs where its time went"
area: performance
kind: fix
status: merged
date: 2026-11-16
tasks: [217b]
tags: [load screen, freeze, island, terrain, erosion, Tab, scene switch, startup, first picture, timeline]
what: "Tab between the crowd town and the plane froze the picture for 1-4 s when the island had to be made again (erosion, some 20,000 trees), which looks like a hang. The start took about 3 s to the first picture, with no way to see which step."
why: "Kees 2026-11-15: a wait is fine, a wait that looks like a hang is not (he cancels commands that only needed time). Goal: a window within a second."
how: "Application::showLoadScreen(what) / hideLoadScreen(): the start's load screen (finished logo and bar) at any time, from update or a key, moved by the same reportLoading calls (terrain erosion already reports its drops); the logo's buffers are retired after the frames in flight. The crowd demo wraps the island rebuild in it whenever it happens after the start. The start: Application logs once 'window shows its first picture N ms after the program started (SDL and the window opened .., GPU device and renderer .., engine set-up .., the game's modules made .., logo made .., first picture ..)', so each machine shows which step to make faster."
purpose: "Any main-thread work over ~100 ms after the start that can't be split up or moved to a worker: show the load screen and report progress. Any start: read the first-picture line before guessing what is slow."
settings:
  - name: KHY_LOAD_SCREEN
    default: 1
    range: 0 or 1
    does: 0 turns the load screen off, at the start and in the middle of a game
proof: [showcase/3d-gameplay/task217b/]
related: [performance/a-start-never-looks-frozen]
---

## Tests

Cloud run of ./crowd_demo: the log has the first-picture line (0.8 s on software Vulkan in the cloud).
Tab with a new island size shows the logo and bar instead of a frozen frame (TEST-217b.md step 4).
