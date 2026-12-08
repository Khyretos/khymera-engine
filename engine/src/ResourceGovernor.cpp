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
        b.workerThreads = static_cast<int>(std::clamp(cores / 2, 1u, 8u));
        b.frameRateLimit = s.graphics.frameRateLimit > 0.0f ? s.graphics.frameRateLimit : (s.graphics.vsync ? 0.0f : 144.0f);
        b.backgroundFrameRate = p.backgroundFrameRate;
    }
    if (p.workerThreads > 0) b.workerThreads = std::min(p.workerThreads, static_cast<int>(cores) * 2);
    return b;
}

} // namespace khy
