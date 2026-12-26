---
id: camera/free-camera-flies-like-a-drone
title: A free camera feels like a drone when every input sets a wanted speed the camera eases to
area: camera
kind: technique
status: merged
date: 2026-11-15
tasks: [217]
tags: [camera, free camera, drone, photo mode, smoothing, acceleration, controller, mouse, frame rate]
what: "The demos' free camera (an orbit camera in editor controls) started and stopped dead, moved the point it orbits instead of itself, had no up and down on a controller and the same speed at 2 m and at 200 m; Kees found it annoying: it did not feel like a drone."
why: "Kees 2026-11-15 (city 156j): \"the free camera is anoying, it does not feel like a drone\". A view you can't steer smoothly is a view you can't frame a shot with."
how: "khy::DroneCamera (pure, tested) + khy::DroneCameraModule (every developer build, F4 or the controller's Share / touchpad press). (1) Inputs set a wanted velocity; the real one follows with v += (want - v) * (1 - exp(-dt/T)), exact on every frame rate; T is short while speeding up (0.30 s) and longer when letting go (0.55 s), so it answers at once and glides to a stop. (2) Level flight (the view's yaw only) plus its own up and down (Space/E, C/Q, the triggers): moving never tilts the picture, like a gimbal. (3) Speed grows with the height over the ground (twice as fast at 2 x 15 m), so a town crosses as fast from high up as a street near the ground. (4) Mouse turns and wheel steps go into a pending amount eaten up with the same lag (0.07 s, 0.20 s): a jerk of the hand is a smooth pan; stick turns ease in and out (0.12 s). (5) A ground function keeps it 0.6 m over the ground; a long hitch is cut to 0.1 s so a load never flings it away. (6) Its own input context: the player does not walk under the drone, and the toggle stays in a context of its own so it always works."
purpose: "Any free, photo-mode or spectator camera: ease to wanted speeds instead of setting positions, keep the view level, scale speed with height, and make every time constant a setting."
kees: "the free camera is anoying, it does not feel like a drone"
source: "Glenn Fiedler, Fix Your Timestep! (frame-rate independence); Rory Driscoll, Frame Rate Independent Damping Using Lerp (the exponential form); DJI's tripod and cine flight modes for the feel. Reimplemented, nothing copied."
settings:
  - name: Speed (Settings, Controls, Drone camera)
    default: 10 m/s
    range: 1 to 60
    does: level flight near the ground; Shift or a left-stick click 3x
  - name: Faster when high
    default: 1
    range: 0 to 3 (0 = the same speed everywhere)
    does: the speed-up per height over 15 m
  - name: Getting going / Gliding to a stop
    default: 0.30 s / 0.55 s
    range: 0 to 1.5 / 0 to 2.5
    does: the lag's time constants speeding up and letting go
  - name: Turn speed / Turn smoothing / Mouse smoothing
    default: 100 deg/s / 0.12 s / 0.07 s
    does: how fast and how softly it turns
  - name: KHY_DRONE=1, KHY_DRONE_SPEED, KHY_DRONE_ACCEL, KHY_DRONE_BRAKE, KHY_DRONE_TURN, KHY_DRONE_LOOK
    default: "off"
    does: start flying a few frames in, and the settings for one run (videos)
proof: [showcase/3d-gameplay/task217/]
related: [camera/overview-sets-its-draw-distance]
---

## Tests

tests/test_drone_camera.cpp: it eases up to speed and glides to a stop; the same distance after a
second at 30 and at 144 fps; climbs, and never under the ground; faster high up (and not with the
setting at 0); boost; a mouse jerk turns smoothly to the full amount; stick turns ease in and stop;
pitch stops short of straight up; a wheel notch is a smooth step along the view; a five-second
hitch moves it at most a tenth of a second's worth; the drone's actions live in their own context.

## Soucouyant result (2026-11-16)

Merged at e769294c (0 warnings, 3151 pass). The drone glides and climbs, never goes under the ground, 118-137 fps. Proof: showcase/3d-gameplay/task217/drone-flight.mp4. Open: not yet tested with a real pad.
