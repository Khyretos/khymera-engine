# The path-traced reference view (task 68b)

A developer switch that swaps the real-time picture for a **path-traced one of the same scene**, built up over frames
while the camera holds still. It is ground truth for look checks: does the real-time light (shadow map, sky light,
screen-space GI, probes) land where a full trace says it should? It is slow on purpose and never runs in a game.

## Turning it on

- Editor: **View > Path Traced** opens the panel (Scene view, bottom tab); tick **Path-traced reference view**.
  **View > Path Traced: Reference View On/Off** (`pathTrace.toggle`) flips it from the command palette. While it is on,
  the scene view says **PATH TRACED n / 1024 samples** in its corner.
- Any game, from the start: `KKE_PATH_TRACE=1 ./kke game starter_game`.
- C++: `kke::pathtrace::setOn(true)` (`kke/PathTrace.h`); `pathtrace::stats()` says how many samples the picture has,
  or why it can't trace.

Moving the camera starts the picture again; so do **Restart** and any change of setting. After **Samples** (1024 by
default) it stops adding and the picture stays as it is. Turning it off shows the real-time picture of the same frame:
flip it to compare.

| Setting | Default | What it does |
|---|---|---|
| Bounces | 4 | Diffuse bounces after the first hit; 0 is direct light only |
| Samples | 1024 | Samples a pixel before it stops; the noise halves every time this is four times larger |
| Sun | 1 | The sun's light, times this |
| Sky | 1 | The sky's light for rays that leave the scene, times this |

## How it works

- **Same scene, same post.** It traces the frame's ray scene (`kke::RayScene`) in classic mode: every model as its full
  mesh with its normals and vertex colours, each part in the colour it mostly shows (the one reflections use). The
  result goes over the scene's light *before* the tone map, so exposure, bloom, colour grading and the tone mapper are
  the real-time picture's own.
- **One path per pixel per frame** (`engine/shaders/path_trace.comp`, `PathTracePass` in the Vulkan backend), through a
  random point of the pixel (anti-aliasing comes free), added to a running sum in a 32-bit float image.
- **At each hit:** the sun as a direct light with its shadow traced (next-event estimation), lit exactly as
  `engine/shaders/pbr_common.glsl` lights a diffuse surface (albedo / pi x sun x cos); then a new direction picked by
  cosine round the normal. A ray that leaves the scene brings the sky's average light (the ambient the game lights
  with). After the third bounce Russian roulette ends weak paths without biasing the average.
- **A camera ray that misses** keeps the real-time pixel, so the sky looks the same in both.
- Inline ray queries (`VK_KHR_ray_query`) only. With software rays (`KKE_SOFTWARE_RAYS=1`, or a device without ray
  query) it stays off and the panel says why: the software ray scene carries no materials.

Cost: the panel's numbers and the GPU zone "path trace" in the profiler say what a frame of paths takes; on a real
GPU it is measured on the PC (task 68b's sheet), on the cloud's llvmpipe (a CPU) it is well under a second a frame at
1280x720.

## What it does not trace (yet)

Textures (each part has one colour), shiny and metal surfaces (all diffuse), lamps and other point lights, emissive
surfaces, glass, water, particles, fog and clouds. Things that move between frames (an idle character breathing)
smear a little in the sum. Split screen and headsets keep the real-time picture.

## Pictures

`tools/editor/path_trace_shots.sh [OUT_DIR]` takes frame 300 of starter_game, climb_race and the cookbook game, real-time
and path-traced, side by side, plus the editor with the panel open.

## Sources

Ideas only; no code was copied.

- James T. Kajiya, *The Rendering Equation*, SIGGRAPH 1986: the path-tracing estimator.
- Matt Pharr, Wenzel Jakob, Greg Humphreys, *Physically Based Rendering: From Theory to Implementation*, 4th edition
  (MIT Press, 2023; free online at pbr-book.org): cosine-weighted hemisphere sampling (Malley's method), next-event
  estimation of a directional light, Russian roulette.
- Mark Jarzynski, Marc Olano, *Hash Functions for GPU Rendering*, Journal of Computer Graphics Techniques 9(3), 2020:
  the PCG hash that seeds each pixel's random numbers.
