#include "khy/TerrainBrush.h"
#include "khy/Steps.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace khy {

const char* terrainBrushName(TerrainBrushMode mode) {
    switch (mode) {
    case TerrainBrushMode::Raise: return "Raise";
    case TerrainBrushMode::Lower: return "Lower";
    case TerrainBrushMode::Smooth: return "Smooth";
    case TerrainBrushMode::Flatten: return "Flatten";
    case TerrainBrushMode::Paint: return "Paint";
    case TerrainBrushMode::CutHole: return "Cut hole";
    case TerrainBrushMode::FillHole: return "Fill hole";
    }
    return "Raise";
}

bool terrainBrushFromName(const std::string& name, TerrainBrushMode& mode) {
    std::string n;
    for (char c : name)
        if (c != ' ' && c != '_' && c != '-') n += char(std::tolower(static_cast<unsigned char>(c)));
    static const struct {
        const char* name;
        TerrainBrushMode mode;
    } all[] = { { "raise", TerrainBrushMode::Raise },       { "lower", TerrainBrushMode::Lower },   { "smooth", TerrainBrushMode::Smooth },
                { "flatten", TerrainBrushMode::Flatten },   { "paint", TerrainBrushMode::Paint },   { "cuthole", TerrainBrushMode::CutHole },
                { "hole", TerrainBrushMode::CutHole },      { "fillhole", TerrainBrushMode::FillHole } };
    for (const auto& a : all)
        if (n == a.name) {
            mode = a.mode;
            return true;
        }
    return false;
}

Terrain::Rect applyBrush(Terrain& t, const TerrainBrush& b, const glm::vec3& at, float seconds) {
    const float k = std::clamp(b.strength, 0.0f, 1.0f);
    // Held-down brushes scale with time; 1 s of dabs at 60 fps adds up to about the same as one dab with seconds = 1.
    const float rate = std::clamp(seconds, 0.0f, 1.0f);
    switch (b.mode) {
    case TerrainBrushMode::Raise: return t.raise(at, b.radius, b.metresPerSecond * k * rate);
    case TerrainBrushMode::Lower: return t.raise(at, b.radius, -b.metresPerSecond * k * rate);
    case TerrainBrushMode::Smooth: return t.smooth(at, b.radius, std::clamp(k * rate * 8.0f, 0.0f, 1.0f));
    case TerrainBrushMode::Flatten: return t.flatten(at, b.radius, b.flattenHeight, std::clamp(k * rate * 8.0f, 0.0f, 1.0f));
    case TerrainBrushMode::Paint: return t.paint(at, b.radius, b.layer, std::clamp(k * rate * 8.0f, 0.0f, 1.0f));
    case TerrainBrushMode::CutHole: return t.hole(at, b.radius, true);
    case TerrainBrushMode::FillHole: return t.hole(at, b.radius, false);
    }
    return {};
}

bool rayTerrain(const Terrain& t, const glm::vec3& o, const glm::vec3& d, float maxDistance, glm::vec3& hit) {
    const float len = glm::length(d);
    if (!(len > 0.0f) || !(maxDistance > 0.0f)) return false;
    const glm::vec3 dir = d / len;
    const float step = std::max(0.25f, t.spacing() * 0.5f);
    float prev = 0.0f;
    bool prevAbove = true;
    for (const float s : khy::steps<float>(0.0f, maxDistance, step)) {
        const glm::vec3 p = o + dir * s;
        if (!t.contains(p.x, p.z)) {
            prevAbove = true;
            prev = s;
            continue;
        }
        const bool above = p.y >= t.heightAt(p.x, p.z);
        if (!above && prevAbove && s > 0.0f) {
            // Crossed the ground between prev and s: narrow it down.
            float lo = prev, hi = s;
            for (int i = 0; i < 20; ++i) {
                const float mid = 0.5f * (lo + hi);
                const glm::vec3 m = o + dir * mid;
                if (m.y >= t.heightAt(m.x, m.z)) lo = mid;
                else hi = mid;
            }
            hit = o + dir * (0.5f * (lo + hi));
            if (!t.isHole(hit.x, hit.z)) return true;
        }
        prevAbove = above;
        prev = s;
    }
    return false;
}

} // namespace khy
