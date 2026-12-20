#pragma once

#include "khy/EngineSettings.h"

namespace khy {

// The resource governor (docs/ACTION_PLAN.md 1.6): "run with what it needs;
// take everything only if the user says so". Turns the player's
// Performance settings and the machine into one budget that the engine
// follows: how many worker threads physics may start, the frame cap, the
// frame cap while the window is in the background, and the render scale.
// Pure logic, unit-tested in tests/test_resource_governor.cpp.
// The render scale that keeps a width x height picture within `megapixels` (0 = no cap): the requested scale, lowered if needed,
// never below 0.4 (the picture is then over the budget on a very large panel) and never above 1.
float scaleForPixelBudget(float requested, float megapixels, float width, float height);

// What this machine may spend: worker threads, frame caps, the render scale and a cap on the picture's pixels.
struct ResourceBudget {
    int workerThreads = 1;           // physics / job threads, including the main one
    // Threads one physics step may use while the main thread only waits for it (the FEMFX soft-body step): the worker share
    // plus the core the governor keeps free, never more than the usable cores (row 182). Equal to workerThreads when the
    // player chose a count or turned performance.stepBorrowsCore off.
    int stepThreads = 1;
    float frameRateLimit = 0.0f;     // 0 = none (vsync or unlimited)
    float backgroundFrameRate = 0.0f; // cap while unfocused or minimized, 0 = same as focused
    float renderScale = 1.0f;         // 3D resolution relative to the window
    float pixelBudgetMpx = 0.0f;      // cap on the 3D picture's pixels, megapixels (0 = none)
    bool useEverything = false;
};

// Cores this process may run on (CPU affinity and container limits on
// Linux, not just what the machine has). At least 1.
unsigned usableCpuCount();

// The rules:
// - "Use everything": every usable core, no caps except the player's own.
// - Otherwise: leave room for the OS and whatever else runs (a browser,
//   voice chat, a stream): half the cores, but every core but one up to
//   4 cores (4 -> 3: half starved FEMFX on a 4-core PC, row 182), at
//   least 1, at most 8; with
//   vsync off and no limit set, 144 fps is the cap (past that the GPU
//   only makes heat); 15 fps in the background.
// - An explicit worker count or frame limit from the player always wins.
// - A step the main thread only waits for (FEMFX) may also take the core
//   left free (stepThreads): nothing else of the game runs then. Not with
//   the player's own count, nor with performance.stepBorrowsCore off.
ResourceBudget computeBudget(const EngineSettings& settings, unsigned usableCores);

} // namespace khy
