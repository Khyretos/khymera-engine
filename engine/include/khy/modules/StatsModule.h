#pragma once

#include "khy/Module.h"

#include <deque>

namespace khy {

// The "how performant is this actually" tool: a always-on-top ImGui panel
// showing FPS, CPU frame time, and GPU frame time (via the timestamp
// queries Renderer records every frame), each with a rolling history graph
// so spikes are visible, not just the instantaneous number.
//
// Also shows real per-draw-call GPU profiling data when
// KHY_ENABLE_GPU_PROFILER is on and VulkanProfiler is actually installed
// (see docs/HISTORY.md "GPU profiler (VulkanProfiler) integration") — pulled via
// VulkanDevice::queryGpuProfilerFrameSummary(), which calls the layer's
// own vkGetProfilerFrameDataEXT. Silently omitted (not an error) when the
// profiler isn't active, exactly like the rest of this engine treats an
// unavailable optional layer.
//
// This is the module to extend first if you want more profiling: per-module
// CPU time, draw-call counts, GPU memory usage from VMA, etc. all fit the
// same "keep a small history buffer, plot it" shape.
class StatsModule : public Module {
public:
    const char* name() const override { return "Stats"; } // in logs and the module list
    bool drawsOnGlTier() const override { return true; } // ImGui panels; no GPU timings there yet

    void init(Application& app) override;
    void update(const UpdateContext& ctx) override;
    void renderUi() override;

private:
    static constexpr size_t kHistorySize = 240;
    static constexpr int kProfilerLogIntervalFrames = 120; // ~once every 2s at 60fps — see renderUi()

    Application* m_app = nullptr;
    std::deque<float> m_cpuFrameTimesMs;
    std::deque<float> m_gpuFrameTimesMs;
    void shadingRateUi(); // the variable-rate shading lines (only where the GPU has it, not on GL)
    // The stall sampler's panel.
    void stallSamplerUi();
    void renderUiOverlay() override; // ENG-F06: the shading tiles over the picture (Renderer::shadingRateTiles)
    bool m_drawn = false; // the panel was drawn last frame: allocations are counted while it is
    float m_lastDt = 0.0f;

    // Read only with KHY_QUERY_GPU_PROFILER_DATA (StatsModule.cpp); Clang notes them unused otherwise.
    [[maybe_unused]] int m_framesSinceProfilerLog = 0;
    [[maybe_unused]] int m_frameCount = 0; // see renderUi() — the profiler must not be queried before at least one full frame has been presented
};

} // namespace khy
