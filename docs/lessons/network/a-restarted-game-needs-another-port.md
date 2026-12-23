---
id: network/a-restarted-game-needs-another-port
title: A game killed and started again joins from another port
area: network
kind: fix
status: queued
date: 2026-12-20
tasks: [G862]
tags: [join, enet, encryption, rejoin]
what: A joining socket always took the first free port of the discovery range, so a killed game started again got the same port.
why: The host keeps the killed run's session for 10-15 s and keeps sending to that port. ENet tells sessions apart by 2 bits, so those packets got into the new join (2 of 3 re-joins failed or froze).
how: The client port starts at a random one of the first few ports and goes round; a drop in the first 5 s or 8 s with no snapshot is left and tried again from another port.
purpose: Joining again right after a crash or a kill works, and a frozen join says why instead of standing connected.
proof: []
---

G862, Windows client on 6bf8a6347 (run A, 20 Dec): three kill-and-rejoin tries. Try 1 failed 0.6 s after "Connected"
("too many packets that failed their check"); try 2 connected and then got nothing (11 B/s for 35 s, no message); try 3 was clean.
Both bad tries first logged "got encrypted data before the server's hello": the old session's packets on the same port.

Fix (khy/net/EnetTransport.h, NetModule): `clientDiscoveryPort` starts at a random port among the first `kSweepPorts` (where a
host's tunnel announcements reach) and goes round the range. NetModule counts a join as in only after 5 s with snapshots
arriving; a drop before that, or 8 s without a new snapshot, is left and tried again with `avoidClientPort` set to the
port the failed try used. Test: `NetEnet.AClientPortGoesRoundTheRangeAndAvoidsTheOneAFailedTryUsed`.
Check on two PCs: kill the client (Task Manager / Stop-Process -Force) and start it at once, 5 times: 5 of 5 play.
