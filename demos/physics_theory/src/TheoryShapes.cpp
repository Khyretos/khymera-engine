#include "TheoryShapes.h"

#include "khy/DistanceMap.h"
#include "khy/RigidWorld.h"

#include <cmath>

namespace khy_theory {
namespace {

constexpr float kTau = 6.2831853f;

// Turns an outline in the (distance from the axis, height) plane round the y axis. The outline runs counter-clockwise
// (the solid on its left). closedLoop: the last point joins the first (a ring, a pipe). Otherwise the outline starts
// and ends on the axis (a cup, a ball) and those two ends are single corners.
TheoryShape lathe(const std::vector<glm::vec2>& outline, bool closedLoop, int around) {
    TheoryShape s;
    const int n = int(outline.size());
    std::vector<std::vector<uint32_t>> at(static_cast<size_t>(n), std::vector<uint32_t>(static_cast<size_t>(around)));
    for (int i = 0; i < n; ++i) {
        const bool pole = !closedLoop && (i == 0 || i == n - 1);
        if (pole) {
            s.points.push_back({0.0f, outline[size_t(i)].y, 0.0f});
            for (int j = 0; j < around; ++j) at[size_t(i)][size_t(j)] = uint32_t(s.points.size() - 1);
            continue;
        }
        for (int j = 0; j < around; ++j) {
            const float a = kTau * float(j) / float(around);
            at[size_t(i)][size_t(j)] = uint32_t(s.points.size());
            s.points.push_back({outline[size_t(i)].x * std::cos(a), outline[size_t(i)].y, outline[size_t(i)].x * std::sin(a)});
        }
    }
    const int segments = closedLoop ? n : n - 1;
    for (int i = 0; i < segments; ++i) {
        const int i1 = (i + 1) % n;
        for (int j = 0; j < around; ++j) {
            const int j1 = (j + 1) % around;
            const uint32_t p00 = at[size_t(i)][size_t(j)], p10 = at[size_t(i1)][size_t(j)], p01 = at[size_t(i)][size_t(j1)], p11 = at[size_t(i1)][size_t(j1)];
            if (p00 != p01) // not at a pole
                for (uint32_t x : {p00, p10, p01}) s.indices.push_back(x);
            if (p10 != p11)
                for (uint32_t x : {p10, p11, p01}) s.indices.push_back(x);
        }
    }
    return s;
}

} // namespace

TheoryShape makeRing(float middle, float tube) {
    std::vector<glm::vec2> outline;
    const int steps = 12;
    for (int j = 0; j < steps; ++j) {
        const float b = kTau * float(j) / float(steps);
        outline.push_back({middle + tube * std::cos(b), tube * std::sin(b)});
    }
    TheoryShape s = lathe(outline, true, 20);
    s.name = "ring";
    s.colour = {0.72f, 0.74f, 0.78f}; // steel: not orange, which is the touch view's tint
    return s;
}

TheoryShape makeTube(float outer, float inner, float height) {
    const float h = height * 0.5f;
    TheoryShape s = lathe({{inner, -h}, {outer, -h}, {outer, h}, {inner, h}}, true, 20);
    s.name = "tube";
    s.colour = {0.35f, 0.62f, 0.9f};
    return s;
}

TheoryShape makeCup(float outer, float inner, float height, float floor) {
    const float h = height * 0.5f;
    TheoryShape s = lathe({{0.0f, -h}, {outer, -h}, {outer, h}, {inner, h}, {inner, -h + floor}, {0.0f, -h + floor}}, false, 20);
    s.name = "cup";
    s.colour = {0.55f, 0.8f, 0.45f};
    return s;
}

TheoryShape makeDumbbell(float weight, float bar, float length) {
    const float h = length * 0.5f, w = length * 0.22f; // each weight is 22% of the length
    TheoryShape s = lathe({{0.0f, -h}, {weight, -h}, {weight, -h + w}, {bar, -h + w}, {bar, h - w}, {weight, h - w}, {weight, h}, {0.0f, h}}, false, 16);
    s.name = "dumbbell";
    s.colour = {0.72f, 0.5f, 0.85f};
    return s;
}

TheoryShape makeBall(float radius) {
    std::vector<glm::vec2> outline;
    const int steps = 10;
    for (int j = 0; j <= steps; ++j) {
        const float t = -kTau * 0.25f + kTau * 0.5f * float(j) / float(steps);
        outline.push_back({j == 0 || j == steps ? 0.0f : radius * std::cos(t), radius * std::sin(t)});
    }
    TheoryShape s = lathe(outline, false, 16);
    s.name = "ball";
    s.colour = {0.9f, 0.3f, 0.3f};
    s.ballRadius = radius;
    return s;
}

TheoryShape makeCrate(const glm::vec3& h) {
    TheoryShape s;
    for (int i = 0; i < 8; ++i) s.points.push_back({(i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z});
    // Each side as two faces, counter-clockwise seen from outside.
    s.indices = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    s.name = "crate";
    s.colour = {0.75f, 0.6f, 0.4f};
    return s;
}

void measure(TheoryShape& shape) {
    shape.volume = khy::DistanceMap::volume(shape.points, shape.indices);
    shape.wrap = khy::convexHullTriangles(shape.points, 1.0e-4f);
    double sum = 0.0;
    for (size_t i = 0; i + 2 < shape.wrap.size(); i += 3)
        sum += glm::dot(glm::dvec3(shape.wrap[i]), glm::cross(glm::dvec3(shape.wrap[i + 1]), glm::dvec3(shape.wrap[i + 2])));
    shape.wrapVolume = float(std::fabs(sum) / 6.0);
    shape.dented = shape.wrapVolume > 1e-9f && shape.volume < 0.9f * shape.wrapVolume;
}

} // namespace khy_theory
