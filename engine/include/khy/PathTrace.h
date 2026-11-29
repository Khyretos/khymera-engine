#pragma once
// The path-traced reference view (task 68b, docs/PATH_TRACE.md): a developer switch that replaces the real-time picture
// with a path-traced one of the same scene, built up over frames while the camera holds still, as ground truth for
// look checks ("is the real-time light right?"). Never for games: it is slow on purpose and only the editor and
// developer tools turn it on.
//
// It traces the frame's ray scene (khy::RayScene, classic mode: the full meshes, their normals and vertex colours, the
// colour a part mostly shows) with inline ray queries (VK_KHR_ray_query): a camera ray per pixel per frame, the sun as
// a direct light with its shadow traced, the sky's average light for rays that leave the scene, diffuse bounces
// chosen by cosine, and Russian roulette after the third bounce. The picture goes through the same tone map and post
// as the real-time one, so the two compare one to one. Without ray query it stays off and says why.
//
// Learned from (ideas only, no code copied): Kajiya, "The Rendering Equation", SIGGRAPH 1986; Pharr, Jakob and
// Humphreys, "Physically Based Rendering", 4th ed. (2023), chapters on Monte Carlo integration, cosine-weighted
// hemisphere sampling and Russian roulette; Jarzynski and Olano, "Hash Functions for GPU Rendering", JCGT 9(3) 2020,
// for the PCG hash that seeds each pixel's random numbers.

#include <cstdint>
#include <string>

namespace khy::pathtrace {

// What the trace does; the editor's Path traced panel edits these.
struct Settings {
    int bounces = 4;          // diffuse bounces after the first hit (0 = direct light only)
    int maxSamples = 1024;    // samples per pixel before it stops adding (the picture is done)
    float sunScale = 1.0f;    // the sun's light, times this (1 = as the game lights it)
    float skyScale = 1.0f;    // the sky's light, times this
};

// Turns the reference view on or off (KHY_PATH_TRACE=1 starts with it on). It starts again from no samples.
void setOn(bool on);
// True while the reference view is on.
bool on();
// The settings in use; a change starts the picture again.
Settings settings();
// Changes the settings and starts the picture again.
void setSettings(const Settings& settings);
// Throws the samples away and starts again (the scene changed in a way the view can't see, a light moved).
void restart();

// What the renderer reports back each frame.
struct Stats {
    int samples = 0;           // samples per pixel in the picture now
    bool available = true;     // false: this device can't trace (no ray query); `reason` says so
    std::string reason;
};
// The renderer's last report.
Stats stats();

// For the renderer (engine/src/backends/render/vulkan/PathTracePass.cpp): a number that changes on every restart(),
// switch and settings change; a new number means the samples so far are thrown away.
uint64_t generation();
// For the renderer: what stats() returns from now on.
void report(const Stats& stats);

} // namespace khy::pathtrace
