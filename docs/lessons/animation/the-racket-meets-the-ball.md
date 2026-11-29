---
id: animation/the-racket-meets-the-ball
title: The racket face meets the ball, on the ball's own frame
area: animation
kind: fix
status: merged
date: 2026-11-21
tasks: [199]
tags: [tennis, racket, swing, contact, strike surface, ik, arm, gaze, timing]
what: "The racket swung past the ball: the stroke was timed to the swing's own clock and posed in body space, so the face was centimetres to half a metre away when the ball left it."
why: "Kees: the racket doesn't meet the ball correctly."
how: "Play.cpp predicts the meet point each step (ballAhead, flight plus bounce) and times the forward swing to reach t = 0 there; the hit frame snaps the swing clock to 0 and hands Body the exact contact point and face in world space. Body.cpp turns them into the body frame, aims the racket's StrikeSurface (task 196, the face as a two-sided plane) so its sweet spot sits one ball radius behind the ball along the shot, picks the most level shaft the arm can still reach (0.97 of arm length), then runs a closed loop of up to 4 IK passes that keeps the reached orientation and only shifts by the miss. Arms use the body-aware solveHumanArm (human limits, no penetration). Gaze turns the head to the ball."
purpose: "Any hit with a held tool (bat, sword, club) should be timed to the target's predicted point and closed with a reach-aware loop, not posed from a fixed path."
kees: "the racket doesn't meet the ball correctly"
source: cloud bot rallies, lavapipe, 90 s level 3
settings:
  - name: Reach margin
    does: "0.97 of arm length: the shaft is levelled only as far as the hand can still get there"
  - name: atContact blend
    does: "smooth(-0.6, -0.05, t) in, 1 - smooth(0.05, 0.4, t) out: the face turns to the shot only round the hit"
  - name: Serve toss
    does: "(0.4, 5.4, -0.35) m/s, s = side: comes down over the racket shoulder"
  - name: Serve planes
    does: "flat 2.6, slice 2.5, kick 2.4 m"
  - name: KHY_TENNIS_SWINGLOG=1
    does: "logs every contact and a per-stroke summary at quit"
proof: [tests/test_tennis.cpp]
related: [physics/a-net-catches-like-a-pocket]
---

Measured gap between the ball and the face's middle, bot rallies:
before, drive 8.1 cm average (54 worst), serve 17 cm; after, drive 2.5
(9.2 worst), flat 2.6, slice 1.2, drop 1.4, kick serve 5.4; arms in the
body 0.0 cm. The face is still 20-28 deg off the shot line on average
for drives (closed for topspin), worth a look on the PC video.
