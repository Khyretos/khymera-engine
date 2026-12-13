#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace khy {

// How one rendered frame turns real time into simulation steps (Application's loop; docs/TIMESTEP.md, G694).
//
// Fixed (the default): ticks of exactly fixedDt. The frame's time goes into an accumulator, which is capped at
// catchUp ticks, so a slow frame runs at most catchUp ticks and the rest of its time is dropped: the game runs in
// slow motion rather than spiralling (each catch-up tick makes the next frame slower). Real speed down to
// 1 / (catchUp * fixedDt) frames a second: 2 ticks of 1/60 = 30 fps, 4 = 15 fps. Same inputs, same result
// (replays, lockstep, tests).
//
// Variable: the frame's own time, in up to catchUp equal ticks of at most maxStep each. Real speed down to
// 1 / (catchUp * maxStep) fps; ticks change length with the frame rate, so physics is not repeatable and a long tick
// (a low frame rate) is less stable (stacks, fast thin things). For tools and games that care more about wall time
// than about the same result twice.
enum class StepMode : uint8_t { Fixed, Variable };

// One frame's ticks (planSteps).
struct StepPlan {
    uint32_t ticks = 0;     // simulation ticks this frame
    float tickDt = 0.0f;    // seconds each (before the time scale)
    float accumulator = 0.0f; // fixed: what is left for the next frame (interpolation alpha = accumulator / fixedDt)
    float dropped = 0.0f;   // real seconds this frame that the simulation will never run (slow motion)
};

// The engine's own catch-up cap (G694: 2 made every game run at half speed at 15 fps; a tick that costs more than it
// simulates still ends the frame's catch-up, Application::run).
inline constexpr uint32_t kDefaultCatchUpSteps = 4;
// The longest variable tick (s) unless the game says (game.json "physics": {"maxStep"}).
inline constexpr float kDefaultMaxStep = 1.0f / 30.0f;

// The ticks for one frame of `frameDt` s: fixed (accumulator carried, at most catchUp ticks of fixedDt) or variable
// (up to catchUp ticks of at most maxStep). Pure, for Application::run and tests/test_step_plan.cpp.
inline StepPlan planSteps(StepMode mode, float accumulator, float frameDt, float fixedDt, uint32_t catchUp, float maxStep) {
    StepPlan p;
    catchUp = std::max<uint32_t>(1u, catchUp);
    frameDt = std::max(0.0f, frameDt);
    if (mode == StepMode::Variable) {
        maxStep = std::clamp(maxStep, 0.001f, 0.25f);
        const float run = std::min(frameDt, maxStep * static_cast<float>(catchUp));
        p.dropped = frameDt - run;
        if (run <= 0.0f) return p;
        p.ticks = std::clamp(static_cast<uint32_t>(std::ceil(run / maxStep - 1e-4f)), 1u, catchUp);
        p.tickDt = run / static_cast<float>(p.ticks);
        return p;
    }
    const float cap = fixedDt * static_cast<float>(catchUp);
    const float total = accumulator + frameDt;
    p.accumulator = std::min(total, cap);
    p.dropped = total - p.accumulator;
    p.tickDt = fixedDt;
    // ticks are counted by the loop as it goes (a slow tick may stop it early); this is how many fit
    p.ticks = fixedDt > 0.0f ? static_cast<uint32_t>(std::floor(p.accumulator / fixedDt + 1e-5f)) : 0u;
    return p;
}

} // namespace khy
