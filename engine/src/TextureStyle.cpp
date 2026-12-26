#include "khy/TextureStyle.h"
#include "khy/JsonRead.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
float toSrgb(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }
float luma(const glm::vec3& c) { return glm::dot(c, glm::vec3(0.2126f, 0.7152f, 0.0722f)); }

// Summed-area tables of colour and colour squared (per pixel, sRGB 0..1, wrapping round: textures tile).
struct Sat {
    uint32_t w = 0, h = 0;
    std::vector<glm::dvec3> sum, sq; // (w + 1) x (h + 1)
    glm::dvec3 at(const std::vector<glm::dvec3>& t, uint32_t x, uint32_t y) const { return t[size_t(y) * (w + 1) + x]; }
};

// Mean and variance of the box x0..x1, y0..y1 (inclusive, inside the picture).
void boxStats(const Sat& s, int x0, int y0, int x1, int y1, glm::vec3& mean, float& variance) {
    const uint32_t a = uint32_t(x0), b = uint32_t(y0), c = uint32_t(x1 + 1), d = uint32_t(y1 + 1);
    const double n = double(c - a) * double(d - b);
    const glm::dvec3 sum = s.at(s.sum, c, d) - s.at(s.sum, a, d) - s.at(s.sum, c, b) + s.at(s.sum, a, b);
    const glm::dvec3 sq = s.at(s.sq, c, d) - s.at(s.sq, a, d) - s.at(s.sq, c, b) + s.at(s.sq, a, b);
    const glm::dvec3 m = sum / n;
    mean = glm::vec3(m);
    const glm::dvec3 v = sq / n - m * m;
    variance = float(v.x + v.y + v.z);
}

} // namespace

bool TextureStyle::isNone() const {
    return !(strength > 0.0f) || (soften <= 0.0f && levels <= 1 && std::abs(saturation - 1.0f) < 1e-4f && tintAmount <= 0.0f);
}

void stylizeImage(uint8_t* rgba, uint32_t width, uint32_t height, const TextureStyle& style) {
    if (!rgba || width == 0 || height == 0 || style.isNone()) return;
    const size_t n = size_t(width) * height;
    std::vector<glm::vec3> src(n), out(n);
    for (size_t i = 0; i < n; ++i) src[i] = glm::vec3(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2]) / 255.0f;
    // 1. Edge-keeping smooth (Kuwahara): each pixel takes the mean of the calmest of the four boxes it is a corner of,
    // so flat areas lose their grain and an edge between two areas stays sharp.
    const int radius = int(std::lround(std::clamp(style.soften, 0.0f, 1.0f) * float(std::max(width, height)) / 64.0f));
    if (radius >= 1 && width > uint32_t(2 * radius) && height > uint32_t(2 * radius)) {
        Sat s;
        s.w = width;
        s.h = height;
        s.sum.assign(size_t(width + 1) * (height + 1), glm::dvec3(0.0));
        s.sq = s.sum;
        for (uint32_t y = 0; y < height; ++y) {
            glm::dvec3 row(0.0), rowSq(0.0);
            for (uint32_t x = 0; x < width; ++x) {
                const glm::dvec3 c(src[size_t(y) * width + x]);
                row += c;
                rowSq += c * c;
                s.sum[size_t(y + 1) * (width + 1) + x + 1] = s.sum[size_t(y) * (width + 1) + x + 1] + row;
                s.sq[size_t(y + 1) * (width + 1) + x + 1] = s.sq[size_t(y) * (width + 1) + x + 1] + rowSq;
            }
        }
        const int W = int(width), H = int(height), r = radius;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                // Boxes kept inside the picture near its edges (no wrap: cheaper, and a tile's border pixels are few).
                const int xl = std::max(x - r, 0), xr = std::min(x + r, W - 1), yt = std::max(y - r, 0), yb = std::min(y + r, H - 1);
                const int boxes[4][4] = { { xl, yt, x, y }, { x, yt, xr, y }, { xl, y, x, yb }, { x, y, xr, yb } };
                float best = 1e30f;
                glm::vec3 pick = src[size_t(y) * width + size_t(x)];
                for (const auto& b : boxes) {
                    glm::vec3 mean;
                    float v = 0.0f;
                    boxStats(s, b[0], b[1], b[2], b[3], mean, v);
                    if (v < best) {
                        best = v;
                        pick = mean;
                    }
                }
                out[size_t(y) * width + size_t(x)] = pick;
            }
    } else {
        out = src;
    }
    // 2. Brightness in soft steps, colour by saturation and the tint; each pixel keeps its own hue.
    const int levels = std::clamp(style.levels, 0, 32);
    const float soft = std::clamp(style.stepSoftness, 0.0f, 1.0f);
    const float sat = std::clamp(style.saturation, 0.0f, 3.0f), tintAmount = std::clamp(style.tintAmount, 0.0f, 1.0f);
    const glm::vec3 tintLin(toLinear(style.tint.x), toLinear(style.tint.y), toLinear(style.tint.z));
    const float tintLuma = std::max(luma(tintLin), 1e-4f);
    const float strength = std::clamp(style.strength, 0.0f, 1.0f);
    for (size_t i = 0; i < n; ++i) {
        glm::vec3 c = out[i]; // sRGB: steps are spaced as the eye sees brightness
        if (levels >= 2) {
            const float y = std::max(luma(c), 1e-4f);
            const float f = y * float(levels - 1);
            const float base = std::floor(f), t = f - base;
            // A step's edge: hard at softness 0, a smooth ramp over the whole step at 1.
            const float half = 0.5f * soft;
            const float e = half <= 0.0f ? (t < 0.5f ? 0.0f : 1.0f) : glm::smoothstep(0.5f - half, 0.5f + half, t);
            const float stepped = std::clamp((base + e) / float(levels - 1), 0.0f, 1.0f);
            c *= stepped / y;
        }
        glm::vec3 lin(toLinear(std::clamp(c.x, 0.0f, 1.0f)), toLinear(std::clamp(c.y, 0.0f, 1.0f)), toLinear(std::clamp(c.z, 0.0f, 1.0f)));
        const float l = luma(lin);
        lin = glm::max(glm::mix(glm::vec3(l), lin, sat), glm::vec3(0.0f));
        if (tintAmount > 0.0f) lin = glm::mix(lin, tintLin * (l / tintLuma), tintAmount);
        lin = glm::clamp(lin, glm::vec3(0.0f), glm::vec3(1.0f));
        const glm::vec3 styled(toSrgb(lin.x), toSrgb(lin.y), toSrgb(lin.z));
        const glm::vec3 final = glm::mix(src[i], styled, strength);
        for (int k = 0; k < 3; ++k) rgba[i * 4 + size_t(k)] = uint8_t(std::lround(std::clamp(final[k], 0.0f, 1.0f) * 255.0f));
    }
}

nlohmann::json TextureStyle::toJson() const {
    return { { "strength", strength }, { "soften", soften }, { "levels", levels }, { "step_softness", stepSoftness }, { "saturation", saturation },
             { "tint", { tint.x, tint.y, tint.z } }, { "tint_amount", tintAmount } };
}

bool TextureStyle::fromJson(const nlohmann::json& in, TextureStyle& out, std::string* error) try {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!in.is_object()) return fail("a texture style must be an object");
    TextureStyle s;
    for (auto it = in.begin(); it != in.end(); ++it) {
        const std::string& k = it.key();
        if (k == "tint") {
            if (!it->is_array() || it->size() != 3 || !(*it)[0].is_number() || !(*it)[1].is_number() || !(*it)[2].is_number())
                return fail("tint must be [r, g, b] (0..1)");
            s.tint = glm::clamp(glm::vec3((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()), glm::vec3(0.0f), glm::vec3(1.0f));
            continue;
        }
        if (!it->is_number()) return fail(k + " must be a number");
        const float v = it->get<float>();
        if (!std::isfinite(v)) return fail(k + " must be a number");
        if (k == "strength") s.strength = std::clamp(v, 0.0f, 1.0f);
        else if (k == "soften") s.soften = std::clamp(v, 0.0f, 1.0f);
        else if (k == "levels") s.levels = std::clamp(int(std::lround(v)), 0, 32);
        else if (k == "step_softness") s.stepSoftness = std::clamp(v, 0.0f, 1.0f);
        else if (k == "saturation") s.saturation = std::clamp(v, 0.0f, 3.0f);
        else if (k == "tint_amount") s.tintAmount = std::clamp(v, 0.0f, 1.0f);
        else return fail("unknown texture style \"" + k + "\"");
    }
    out = s;
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

TextureStyles& TextureStyles::shared() {
    static TextureStyles styles;
    return styles;
}

void TextureStyles::set(const std::string& pattern, const TextureStyle& style) {
    if (pattern.empty()) return;
    if (style.isNone()) return remove(pattern);
    for (Rule& r : m_rules)
        if (r.pattern == pattern) {
            r.style = style;
            ++m_revision;
            return;
        }
    m_rules.push_back({ pattern, style });
    ++m_revision;
}

void TextureStyles::remove(const std::string& pattern) {
    const size_t before = m_rules.size();
    std::erase_if(m_rules, [&](const Rule& r) { return r.pattern == pattern; });
    if (m_rules.size() != before) ++m_revision;
}

bool TextureStyles::matches(const std::string& pattern, const std::string& path) {
    // Glob with * only, iterative with one backtrack point (linear for usual patterns).
    size_t p = 0, s = 0, star = std::string::npos, mark = 0;
    while (s < path.size()) {
        if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            mark = s;
        } else if (p < pattern.size() && pattern[p] == path[s]) {
            ++p;
            ++s;
        } else if (star != std::string::npos) {
            p = star + 1;
            s = ++mark;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') ++p;
    return p == pattern.size();
}

const TextureStyle* TextureStyles::find(const std::string& path) const {
    // The most specific rule: the one with the most characters that aren't *; of equal ones, the last set.
    const TextureStyle* best = nullptr;
    size_t bestLetters = 0;
    for (const Rule& r : m_rules) {
        if (!matches(r.pattern, path)) continue;
        const size_t letters = r.pattern.size() - size_t(std::count(r.pattern.begin(), r.pattern.end(), '*'));
        if (!best || letters >= bestLetters) {
            best = &r.style;
            bestLetters = letters;
        }
    }
    return best;
}

nlohmann::json TextureStyles::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    for (const Rule& r : m_rules) j[r.pattern] = r.style.toJson();
    return j;
}

bool TextureStyles::fromJson(const nlohmann::json& in, std::string* error) try {
    if (!in.is_object()) {
        if (error) *error = "texture styles must be a map of path pattern -> style";
        return false;
    }
    std::vector<Rule> rules;
    for (auto it = in.begin(); it != in.end(); ++it) {
        TextureStyle s;
        std::string why;
        if (!TextureStyle::fromJson(*it, s, &why)) {
            if (error) *error = it.key() + ": " + why;
            return false;
        }
        rules.push_back({ it.key(), s });
    }
    m_rules = std::move(rules);
    ++m_revision;
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

void TextureStyles::clear() {
    if (m_rules.empty()) return;
    m_rules.clear();
    ++m_revision;
}

} // namespace khy
