// Learned from (idea only, nothing copied): the usual way to draw an anti-aliased stroke without multisampling, as in
// Dear ImGui's AddPolyline (https://github.com/ocornut/imgui, imgui_draw.cpp): a band of full colour with a thin fringe
// on each side that fades to transparent.
#include "khy/ui/Ring.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace khy::ui {

int ringSegments(float radius) {
    if (!std::isfinite(radius) || radius <= 0.0f) return 24;
    const float edge = 2.0f * 3.14159265f * radius;
    return std::clamp(static_cast<int>(std::ceil(edge / 3.0f)), 24, 512);
}

void ringArc(Mesh& mesh, const glm::vec2& centre, float radius, float thickness, float from, float to, const glm::vec4& colour,
             float feather) {
    from = std::clamp(from, 0.0f, 1.0f);
    to = std::clamp(to, 0.0f, 1.0f);
    if (!(to > from) || !(radius > 0.0f) || !(thickness > 0.0f) || colour.a <= 0.0f) return;
    thickness = std::min(thickness, radius);
    feather = std::clamp(feather, 0.0f, thickness * 0.5f);
    const float half = feather * 0.5f;
    // Four rings of corners, from the outside in: clear, solid, solid, clear. The solid band is the thickness asked for,
    // the fringes reach half a feather beyond it each way.
    const float rings[4] = { radius + half, radius - half, radius - thickness + half, radius - thickness - half };
    const glm::vec4 clear(colour.r, colour.g, colour.b, 0.0f);
    const glm::vec4 shade[4] = { clear, colour, colour, clear };
    const int steps = std::max(1, static_cast<int>(std::ceil(float(ringSegments(radius)) * (to - from))));
    const int base = static_cast<int>(mesh.vertices.size());
    for (int s = 0; s <= steps; ++s) {
        const float turn = from + (to - from) * float(s) / float(steps);
        const float a = turn * 2.0f * 3.14159265f;
        const glm::vec2 dir(std::sin(a), -std::cos(a)); // clockwise from the top, y down
        for (int r = 0; r < 4; ++r) mesh.vertices.push_back({ centre + dir * std::max(0.0f, rings[r]), shade[r] });
    }
    for (int s = 0; s < steps; ++s)
        for (int r = 0; r < 3; ++r) {
            const int a = base + s * 4 + r, b = a + 4;
            mesh.indices.insert(mesh.indices.end(), { a, b, b + 1, a, b + 1, a + 1 });
        }
}

void ringMesh(Mesh& mesh, const RingLook& look, const glm::vec2& centre, float radius) {
    const float value = std::isfinite(look.value) ? std::clamp(look.value, 0.0f, 1.0f) : 0.0f;
    const float t = look.thickness;
    // The track only where nothing is drawn over it, so a see-through fill isn't darkened by the track under it.
    const bool marked = look.markTo > look.markFrom && look.markTo > 0.0f && look.markFrom < 1.0f;
    const float m0 = marked ? std::clamp(look.markFrom, 0.0f, 1.0f) : 1.0f, m1 = marked ? std::clamp(look.markTo, 0.0f, 1.0f) : 1.0f;
    // Empty stretches: from the fill's end to the mark, and after the mark.
    ringArc(mesh, centre, radius, t, value, std::max(value, m0), look.track);
    if (marked) ringArc(mesh, centre, radius, t, std::max(value, m0), m1, look.mark);
    ringArc(mesh, centre, radius, t, std::max(value, m1), 1.0f, look.track);
    if (!marked || look.markFill.a <= 0.0f) {
        ringArc(mesh, centre, radius, t, 0.0f, value, look.fill);
        return;
    }
    ringArc(mesh, centre, radius, t, 0.0f, std::min(value, m0), look.fill);
    ringArc(mesh, centre, radius, t, m0, std::min(value, m1), look.markFill);
    ringArc(mesh, centre, radius, t, m1, value, look.fill);
}

bool parseRingColour(const std::string& text, glm::vec4& out) {
    if (text.size() < 4 || text[0] != '#') return false;
    const std::string hex = text.substr(1);
    for (char c : hex)
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    auto nibble = [&](size_t i) { return float(std::stoi(hex.substr(i, 1), nullptr, 16)) / 15.0f; };
    auto byte = [&](size_t i) { return float(std::stoi(hex.substr(i, 2), nullptr, 16)) / 255.0f; };
    switch (hex.size()) {
    case 3: out = { nibble(0), nibble(1), nibble(2), 1.0f }; return true;
    case 4: out = { nibble(0), nibble(1), nibble(2), nibble(3) }; return true;
    case 6: out = { byte(0), byte(2), byte(4), 1.0f }; return true;
    case 8: out = { byte(0), byte(2), byte(4), byte(6) }; return true;
    default: return false;
    }
}

} // namespace khy::ui
