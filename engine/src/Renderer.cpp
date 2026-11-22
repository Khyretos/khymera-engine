#include "kke/Renderer.h"

#include <algorithm>

namespace kke {

void Renderer::updateSceneClear() { m_clearScene = sceneClearColor(m_clearSrgb, m_post); }

void Renderer::setClearColor(const glm::vec3& srgb) {
    m_clearSrgb = srgb;
    updateSceneClear();
}

void Renderer::setPostParams(const PostParams& params) {
    const bool same = params.tone == m_post.tone && params.lookSlope == m_post.lookSlope && params.lookOffset == m_post.lookOffset &&
                      params.lookPower == m_post.lookPower;
    if (same) return;
    m_post = params;
    updateSceneClear(); // the background keeps its colour under the new curve
}

void Renderer::setRenderScale(float scale) { m_renderScale = std::clamp(scale, 0.5f, 1.0f); }

ShadingRateParams Renderer::shadingRate() const {
    if (!shadingRateAvailable()) return ShadingRateParams{};
    // KKE_VRS_MODE=off|foveated|adaptive|both and KKE_VRS_STRENGTH=0..2 stand in for the player's setting
    // (benchmarks, docs/HARDWARE_TESTS.md HW-022).
    static const char* envMode = std::getenv("KKE_VRS_MODE");
    static const char* envStrength = std::getenv("KKE_VRS_STRENGTH");
    const std::string mode = envMode && *envMode ? std::string(envMode) : m_shadingRatePlayerMode;
    const float strength = envStrength && *envStrength ? std::strtof(envStrength, nullptr) : m_shadingRatePlayerStrength;
    return effectiveShadingRate(m_shadingRateGame, mode, strength);
}

void Renderer::setExtraObjectMotionWriter(const void* owner, std::function<void(const ObjectMotionPass&)> writer) {
    std::erase_if(m_extraObjectMotion, [owner](const auto& w) { return w.first == owner; });
    if (writer) m_extraObjectMotion.emplace_back(owner, std::move(writer));
}

} // namespace kke
