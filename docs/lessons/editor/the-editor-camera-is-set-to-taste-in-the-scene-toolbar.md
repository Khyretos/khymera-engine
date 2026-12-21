---
id: editor/the-editor-camera-is-set-to-taste-in-the-scene-toolbar
title: "The editor's camera is set to taste in the scene toolbar, and the toolbar scrolls"
area: editor
kind: fix
status: queued
date: 2026-12-21
tasks: [G1018]
tags: [editor, camera, navigation, toolbar, prefs]
what: "The free camera drew as far as the game's far plane or a guess from its focus (Kees saw 900 m, then 2,646 m), flew at a fixed feel and zoomed a fixed 15% a notch. Nothing let a user set how far the view draws or how the camera moves. A narrow scene view also cut its toolbar off at the right edge."
why: "G1018, Kees 21 Dec 13:02Z: view distance, speed, precision and snappy or smooth movement belong to the editor, set in the toolbar, with a standard of 1000 m, the same on any computer."
how: "Prefs viewDistance, lookSpeed, zoomStep and glide (prefs.json, per user). FlyCamera::farPlane, glide (move eases, coast, finishZoom) and stop() on every jump. A Camera settings button and popup beside the camera button, View > Camera Settings, step camera.view=. The strip scrolls past its last squeeze step: scroll bar, wheel moves it."
purpose: "Anyone can move through a map the way they like, fast or slow, near or far, and every toolbar button can be reached in a narrow view."
proof: [engine/src/EditorView.cpp, engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorShellUi.cpp, tests/test_editor_view.cpp, tests/test_editor_shell.cpp]
source: "EDITOR, G1018 on 40992f280"
---

## How to check it

Run `khy_tests --gtest_filter=EditorView.CameraSettingsGlideZoomStepTurnAndViewDistance:EditorShell.PrefsRoundTripAndForgiveBadFiles`.
In the editor, open the camera-with-a-cog button in the scene toolbar. Set the view distance to 500 m and then 5000 m
while looking along a long level: far things go and come back. Pick Smooth and fly: the camera eases in and glides to a
stop. Close and open the editor: the settings are kept. Make the scene view narrow: a scroll bar shows under the toolbar
and the wheel over it scrolls the buttons.

## The lesson

A view distance has to stay out of the way of what the user looks at: the far plane is the chosen distance, but never
shorter than half again the distance to the camera's target, or zooming out over a city shows an empty ground. A smooth
camera also needs a way to stop: framing, a view cube face or a typed place drop any glide left, or the camera drifts
away from where it was sent. A popup opened by a command instead of a click has no mouse position in a scripted run, so
ImGui put it off screen: place it under its button.
