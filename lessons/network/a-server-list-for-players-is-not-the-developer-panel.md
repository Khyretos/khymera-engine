---
id: network/a-server-list-for-players-is-not-the-developer-panel
title: "A server list for players is not the developer panel"
area: network
kind: fix
status: queued
date: 2026-12-20
tasks: ["83"]
tags: [server-list, directory, game-shell, menu, kit]
what: "Row 83 kit run on c3abab003: the Windows client logged 'Server list: 1 server' but no one could press Join, because the list was only in the F1 Network panel, which needs showDebugOverlay and an old layout.ini put it off-screen."
why: "The server list lived in a developer ImGui window, and its answer was read in update(), which the title's frozen game skips. A player-facing list needs the game menu, and a proof needs a way to join from the list without a click."
how: "khy/net/ServerBrowser.h holds the rules (rows, why a server can't be joined, which one KHY_NET=list joins). GameShell's title has Play online (Internet servers + On this network + Refresh), NetModule::joinListed joins for the panel, the page and KHY_NET=list[:NAME], and the list is polled in frameStart."
purpose: "Any game with a NetModule shows its server list to players, and a PC proof can join from the list unattended."
proof: []
---

Row 83 step 2. Tests `ServerBrowser.*` (4). Proof: the kit's directory with a surf_demo client, `KHY_NET=list` (log
"Server list: joining '<name>' at <host>:27960" then the join) and `KHY_MAIN_MENU=online` (a picture of the page with the kit's server).
A replay records the picked join as `join:ADDRESS:PORT`, never `list`, so it joins the same server again.
