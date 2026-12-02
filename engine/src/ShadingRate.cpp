#include "khy/ShadingRate.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace khy {

bool shadingRateModeFromName(const std::string& name, ShadingRateMode& out) {
    if (name == "off") out = ShadingRateMode::Off;
    else if (name == "foveated") out = ShadingRateMode::Foveated;
    else if (name == "adaptive") out = ShadingRateMode::Adaptive;
    else if (name == "both") out = ShadingRateMode::Both;
    else return false;
    return true;
}

const char* shadingRateModeName(ShadingRateMode mode) {
    switch (mode) {
    case ShadingRateMode::Foveated: return "foveated";
    case ShadingRateMode::Adaptive: return "adaptive";
    case ShadingRateMode::Both: return "both";
    case ShadingRateMode::Off: break;
    }
    return "off";
}

ShadingRateParams effectiveShadingRate(const ShadingRateParams& game, const std::string& playerMode, float playerStrength) {
    ShadingRateParams out = game;
    if (!std::isfinite(out.strength)) out.strength = 0.5f;
    if (!std::isfinite(playerStrength)) playerStrength = 1.0f;
    ShadingRateMode own = ShadingRateMode::Off;
    if (playerMode != "game" && shadingRateModeFromName(playerMode, own)) out.mode = own; // "off" included
    out.strength = std::clamp(out.strength * std::max(playerStrength, 0.0f), 0.0f, 1.0f);
    if (!std::isfinite(out.gaze.x) || !std::isfinite(out.gaze.y)) out.gaze = glm::vec2(0.5f);
    out.gaze = glm::clamp(out.gaze, glm::vec2(0.0f), glm::vec2(1.0f));
    if (out.strength <= 0.0f) out.mode = ShadingRateMode::Off; // nothing to save
    return out;
}

namespace shadingrate {

Fovea fovea(float strength) {
    const float s = std::clamp(strength, 0.0f, 1.0f);
    Fovea f;
    // Half a view's height = 1: at 16:9 the sides are 1.78 away from the
    // middle and the corners 2.04. Strength 0.5 keeps a circle as tall as
    // the view at full rate; 1 keeps a bit less than half of that.
    f.full = 1.5f + (0.45f - 1.5f) * s;
    f.half = 2.5f + (1.0f - 2.5f) * s;
    f.quarter = s > 0.5f;
    if (s <= 0.0f) f.full = f.half = 1e9f; // nothing coarse
    return f;
}

uint8_t foveatedRate(glm::vec2 pixel, glm::vec2 viewOrigin, glm::vec2 viewSize, glm::vec2 gaze, float strength) {
    if (viewSize.x <= 0.0f || viewSize.y <= 0.0f) return kFull;
    const Fovea f = fovea(strength);
    const glm::vec2 centre = viewOrigin + gaze * viewSize;
    const float d = glm::length(pixel - centre) / (0.5f * viewSize.y);
    if (d < f.full) return kFull;
    if (d < f.half || !f.quarter) return kHalf;
    return kQuarter;
}

float perceivedLuma(glm::vec3 light) {
    const float l = std::max(0.0f, glm::dot(light, glm::vec3(0.2126f, 0.7152f, 0.0722f)));
    if (!std::isfinite(l)) return 1.0f;
    return std::sqrt(l / (1.0f + l)); // 0..1, darker steps count more (as the eye sees them)
}

float adaptiveThreshold(float strength) { return 0.04f * std::clamp(strength, 0.0f, 1.0f); }

uint8_t adaptiveRate(float stepX, float stepY, float strength) {
    const float t = adaptiveThreshold(strength);
    const bool quarter = strength > 0.5f;
    auto axis = [&](float step) -> uint32_t {
        if (!(step < t)) return 0; // also NaN
        return quarter && step < 0.25f * t ? 2u : 1u;
    };
    return encode(axis(stepX), axis(stepY));
}

glm::vec2 tileSteps(const float* luma, uint32_t width, uint32_t height) {
    double sx = 0.0, sy = 0.0;
    uint32_t nx = 0, ny = 0;
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x) {
            const float v = luma[size_t(y) * width + x];
            if (x + 1 < width) {
                sx += static_cast<double>(std::abs(luma[size_t(y) * width + x + 1] - v));
                ++nx;
            }
            if (y + 1 < height) {
                sy += static_cast<double>(std::abs(luma[size_t(y + 1) * width + x] - v));
                ++ny;
            }
        }
    return { nx ? float(sx / nx) : 0.0f, ny ? float(sy / ny) : 0.0f };
}

float edgeStep() { return 0.06f; }

float blockStep() { return 0.016f; }

glm::vec3 perceivedColour(glm::vec3 light) {
    glm::vec3 out;
    for (int c = 0; c < 3; ++c) {
        const float l = std::max(0.0f, light[c]);
        out[c] = std::isfinite(l) ? std::sqrt(l / (1.0f + l)) : 1.0f;
    }
    return out;
}

namespace {
float colourStep(glm::vec3 a, glm::vec3 b) {
    const glm::vec3 d = glm::abs(a - b);
    return std::max(d.x, std::max(d.y, d.z));
}
} // namespace

glm::vec4 tileShape(const glm::vec3* colour, uint32_t width, uint32_t height) {
    const uint32_t bw = (width + 1) / 2, bh = (height + 1) / 2;
    std::vector<glm::vec3> blk(size_t(bw) * bh, glm::vec3(0.0f));
    std::vector<float> n(blk.size(), 0.0f);
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x) {
            blk[size_t(y / 2) * bw + x / 2] += colour[size_t(y) * width + x];
            n[size_t(y / 2) * bw + x / 2] += 1.0f;
        }
    glm::vec3 l(0.0f), r(0.0f), t(0.0f), b(0.0f);
    float nl = 0, nr = 0, nt = 0, nb = 0;
    glm::vec4 out(0.0f);
    for (uint32_t y = 0; y < bh; ++y)
        for (uint32_t x = 0; x < bw; ++x) {
            const glm::vec3 c = blk[size_t(y) * bw + x] / n[size_t(y) * bw + x];
            blk[size_t(y) * bw + x] = c;
            (2 * x < bw ? l : r) += c;
            (2 * x < bw ? nl : nr) += 1.0f;
            (2 * y < bh ? t : b) += c;
            (2 * y < bh ? nt : nb) += 1.0f;
            if (x > 0) out.z = std::max(out.z, colourStep(c, blk[size_t(y) * bw + x - 1]));
            if (y > 0) out.w = std::max(out.w, colourStep(c, blk[size_t(y - 1) * bw + x]));
        }
    if (nl > 0 && nr > 0 && width > 1) out.x = colourStep(l / nl, r / nr) / (0.5f * float(width));
    if (nt > 0 && nb > 0 && height > 1) out.y = colourStep(t / nt, b / nb) / (0.5f * float(height));
    return out;
}

uint8_t adaptiveRate(float stepX, float stepY, glm::vec4 shape, uint32_t width, uint32_t height, float strength) {
    const float halves = std::max(shape.x * 0.5f * float(width), shape.y * 0.5f * float(height));
    if (!(halves < 0.5f * edgeStep()) || !(std::max(shape.z, shape.w) < edgeStep())) return kFull; // also NaN
    const uint8_t r = adaptiveRate(stepX, stepY, strength);
    auto cap = [](uint32_t lv, float g) {
        while (lv > 0 && !(float(1u << lv) * g < blockStep())) --lv;
        return lv;
    };
    return encode(cap(log2Width(r), shape.x), cap(log2Height(r), shape.y));
}

uint8_t coarsest(uint8_t a, uint8_t b) {
    return encode(std::max(log2Width(a), log2Width(b)), std::max(log2Height(a), log2Height(b)));
}

float shadedFraction(const uint8_t* rates, size_t count) {
    if (!rates || count == 0) return 1.0f;
    double sum = 0.0;
    for (size_t i = 0; i < count; ++i) sum += 1.0 / double(1u << (log2Width(rates[i]) + log2Height(rates[i])));
    return float(sum / double(count));
}

} // namespace shadingrate

} // namespace khy
