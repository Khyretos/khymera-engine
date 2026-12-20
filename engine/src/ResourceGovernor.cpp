#include "khy/ResourceGovernor.h"

#include "khy/Platform.h"

#include <algorithm>
#include <cmath>

namespace khy {

unsigned usableCpuCount() { return platform::usableCpuCount(); }

float scaleForPixelBudget(float requested, float megapixels, float width, float height) {
    float scale = requested;
    if (megapixels > 0.0f && width > 0.0f && height > 0.0f) scale = std::min(scale, std::sqrt(megapixels * 1.0e6f / (width * height)));
    return std::clamp(scale, 0.4f, 1.0f);
}

ResourceBudget computeBudget(const EngineSettings& s, unsigned cores) {
    cores = std::max(1u, cores);
    const EngineSettings::Performance& p = s.performance;
    ResourceBudget b;
    b.useEverything = p.useEverything;
    b.renderScale = p.renderScale;
    b.pixelBudgetMpx = p.pixelBudgetMpx;
    if (p.useEverything) {
        b.workerThreads = static_cast<int>(cores);
        b.frameRateLimit = s.graphics.frameRateLimit;
        b.backgroundFrameRate = 0.0f;
    } else {
        // Row 182 (Windows i5-4590, 4 cores): half the cores was 2 workers, and FEMFX with 8 bodies all awake took 25.8 ms a
        // step against 14.2 ms with 4. Up to 4 cores: every core but one (4 -> 3, 3 -> 2); from 5 on, half as before
        // (phones and desktops of 8 and more cores keep their count). One core always stays free.
        b.workerThreads = static_cast<int>(std::clamp(std::max(cores / 2, std::min(cores - 1, 3u)), 1u, 8u));
        b.frameRateLimit = s.graphics.frameRateLimit > 0.0f ? s.graphics.frameRateLimit : (s.graphics.vsync ? 0.0f : 144.0f);
        b.backgroundFrameRate = p.backgroundFrameRate;
    }
    if (p.workerThreads > 0) b.workerThreads = std::min(p.workerThreads, static_cast<int>(cores) * 2);
    // Row 182 round 2: while FEMFX steps the main thread only waits (FmUpdateScene runs on it), so the core kept free for the
    // rest of the game sits idle. The step borrows it: 8 bodies all awake on the 4-core Windows PC took 16.2 ms with 3 and
    // 14.2 ms with 4. Between steps the solver's threads sleep, so the core is free again for everything else.
    b.stepThreads = b.workerThreads;
    if (p.stepBorrowsCore && p.workerThreads == 0) b.stepThreads = std::min(b.workerThreads + 1, static_cast<int>(cores));
    return b;
}

} // namespace khy
