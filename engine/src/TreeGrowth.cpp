// Space colonisation trees with pipe-model branch thickness (khy/TreeGrowth.h for the sources).
#include "khy/TreeGrowth.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace khy {

namespace {

constexpr float kPi = 3.14159265358979f;

// SplitMix64: the same numbers for the same seed on every machine.
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float unit() { return float(next() >> 40) / float(1ull << 24); } // 0..1
};

// Nodes by cell, for "the nearest node within the radius of influence".
struct NodeGrid {
    float cell;
    std::unordered_map<uint64_t, std::vector<int>> cells;
    static uint64_t key(int x, int y, int z) {
        return (uint64_t(uint32_t(x)) * 73856093ull) ^ (uint64_t(uint32_t(y)) * 19349663ull) ^ (uint64_t(uint32_t(z)) * 83492791ull);
    }
    glm::ivec3 at(const glm::vec3& p) const { return glm::ivec3(glm::floor(p / cell)); }
    void add(int node, const glm::vec3& p) {
        const glm::ivec3 c = at(p);
        cells[key(c.x, c.y, c.z)].push_back(node);
    }
    // The nearest node to p closer than `within`, or -1.
    int nearest(const std::vector<TreeNode>& nodes, const glm::vec3& p, float within) const {
        const glm::ivec3 c = at(p);
        const int reach = int(std::ceil(within / cell));
        int best = -1;
        float bestD = within * within;
        for (int z = -reach; z <= reach; ++z)
            for (int y = -reach; y <= reach; ++y)
                for (int x = -reach; x <= reach; ++x) {
                    const auto it = cells.find(key(c.x + x, c.y + y, c.z + z));
                    if (it == cells.end()) continue;
                    for (const int n : it->second) {
                        const glm::vec3 d = nodes[size_t(n)].position - p;
                        const float d2 = glm::dot(d, d);
                        if (d2 < bestD) {
                            bestD = d2;
                            best = n;
                        }
                    }
                }
        return best;
    }
};

} // namespace

float treeCrownRadius(const TreeGrowthSettings& s, float height) {
    const float span = s.crownTop - s.crownBottom;
    if (span <= 0.0f || height < s.crownBottom || height > s.crownTop) return 0.0f;
    const float t = (height - s.crownBottom) / span;
    const float w = std::clamp(s.crownShape, 0.05f, 0.95f);
    // 0 at the crown's bottom and top, widest at w: half a sine wave stretched so its peak sits there.
    const float u = t < w ? 0.5f * t / w : 0.5f + 0.5f * (t - w) / (1.0f - w);
    return s.crownRadius * std::pow(std::sin(u * kPi), 0.7f);
}

TreeSkeleton growTree(const TreeGrowthSettings& settings, const glm::vec3& base) { return growForest(settings, { base }); }

TreeSkeleton growForest(const TreeGrowthSettings& s, const std::vector<glm::vec3>& bases) {
    TreeSkeleton out;
    if (bases.empty()) return out;
    Rng rng(s.seed);
    const float influence = std::max(s.influence, 0.05f), kill = std::clamp(s.kill, 0.01f, influence), step = std::max(s.step, 0.01f);
    // The points: each crown filled evenly (by volume), shared by every tree.
    std::vector<glm::vec3> points;
    for (const glm::vec3& b : bases)
        for (int i = 0, tries = 0; i < std::max(s.points, 1) && tries < s.points * 30; ++tries) {
            const float h = s.crownBottom + (s.crownTop - s.crownBottom) * rng.unit();
            const float a = rng.unit() * 2.0f * kPi, r = s.crownRadius * std::sqrt(rng.unit());
            if (r > treeCrownRadius(s, h)) continue;
            points.push_back(b + glm::vec3(std::cos(a) * r, h, std::sin(a) * r));
            ++i;
        }
    NodeGrid grid{ influence, {} };
    auto addNode = [&](const glm::vec3& p, int parent, int tree) {
        out.nodes.push_back({ p, parent, tree, 0, 0.0f });
        if (parent >= 0) ++out.nodes[size_t(parent)].children;
        grid.add(int(out.nodes.size()) - 1, p);
        return int(out.nodes.size()) - 1;
    };
    // The trunks: straight up from each foot until the crown's points can pull the top.
    for (size_t t = 0; t < bases.size(); ++t) {
        int top = addNode(bases[t], -1, int(t));
        for (int k = 0; k < int(s.crownTop / step) + 1; ++k) {
            const glm::vec3 p = out.nodes[size_t(top)].position;
            bool pulled = false;
            for (const glm::vec3& q : points)
                if (glm::distance(q, p) < influence) {
                    pulled = true;
                    break;
                }
            if (pulled) break;
            top = addNode(p + glm::vec3(0.0f, step, 0.0f), top, int(t));
        }
    }
    // Growth: every point pulls its nearest node; pulled nodes grow one segment; reached points are used up.
    std::vector<glm::vec3> pull;
    std::vector<int> pulls;
    for (out.steps = 0; out.steps < s.maxSteps && !points.empty(); ++out.steps) {
        const size_t before = out.nodes.size();
        pull.assign(before, glm::vec3(0.0f));
        pulls.assign(before, 0);
        for (const glm::vec3& q : points) {
            const int n = grid.nearest(out.nodes, q, influence);
            if (n < 0) continue;
            const glm::vec3 d = q - out.nodes[size_t(n)].position;
            const float len = glm::length(d);
            if (len < 1e-6f) continue;
            pull[size_t(n)] += d / len;
            ++pulls[size_t(n)];
        }
        bool grew = false;
        for (size_t n = 0; n < before; ++n) {
            if (pulls[n] == 0) continue;
            const float len = glm::length(pull[n]);
            if (len < 1e-3f) continue; // pulled evenly from every side: no way to go
            glm::vec3 dir = pull[n] / len + s.tropism;
            if (glm::length(dir) < 1e-4f) continue;
            dir = glm::normalize(dir);
            const glm::vec3 p = out.nodes[n].position + dir * step;
            // Two points pulling a node the same way again (a point it can't reach): stop rather than stack nodes.
            if (grid.nearest(out.nodes, p, step * 0.2f) >= 0) continue;
            addNode(p, int(n), out.nodes[n].tree);
            grew = true;
        }
        if (!grew) break;
        // Points a new node reached are used up.
        std::erase_if(points, [&](const glm::vec3& q) {
            const int n = grid.nearest(out.nodes, q, kill);
            return n >= 0;
        });
    }
    out.pointsLeft = points.size();
    // The pipe model, from the tips down: a node carries the cross-sections of everything it holds up. Children always
    // come after their parent, so one pass backwards adds every branch into its parent.
    const float n = std::clamp(s.pipeExponent, 1.0f, 4.0f), tip = std::pow(std::max(s.tipRadius, 1e-4f), n);
    std::vector<float> carried(out.nodes.size(), 0.0f);
    for (size_t i = out.nodes.size(); i-- > 0;) {
        if (out.nodes[i].children == 0) carried[i] = tip;
        out.nodes[i].radius = std::pow(carried[i], 1.0f / n);
        if (out.nodes[i].parent >= 0) carried[size_t(out.nodes[i].parent)] += carried[i];
    }
    if (s.relocate) {
        // Each node half way to its parent: smaller branching angles, a smoother line (Runions et al., Fig. 1e).
        std::vector<glm::vec3> was(out.nodes.size());
        for (size_t i = 0; i < out.nodes.size(); ++i) was[i] = out.nodes[i].position;
        for (size_t i = 0; i < out.nodes.size(); ++i)
            if (const int p = out.nodes[i].parent; p >= 0 && out.nodes[size_t(p)].parent >= 0) out.nodes[i].position = (was[i] + was[size_t(p)]) * 0.5f;
    }
    return out;
}

ModelData treeModel(const TreeSkeleton& tree, int sides, float leafSize, const glm::vec3& barkColour, const glm::vec3& leafColour, uint32_t seed) {
    ModelData d;
    ModelMaterial bark;
    bark.name = "bark";
    bark.baseColor = barkColour;
    bark.roughness = 0.9f;
    ModelMaterial leaf;
    leaf.name = "leaves";
    leaf.baseColor = leafColour;
    leaf.roughness = 0.7f;
    d.materials = { bark, leaf };
    ModelMesh wood;
    wood.name = "trunk";
    wood.foliage = FoliagePart::Trunk;
    wood.material = 0;
    ModelMesh leaves;
    leaves.name = "leaves";
    leaves.foliage = FoliagePart::Leaves;
    leaves.material = 1;
    const std::vector<TreeNode>& nodes = tree.nodes;
    sides = std::clamp(sides, 3, 32);
    // Each node's direction and a side direction carried down the branch (parallel transport), so the bark doesn't twist.
    std::vector<glm::vec3> along(nodes.size(), glm::vec3(0.0f, 1.0f, 0.0f)), side(nodes.size(), glm::vec3(1.0f, 0.0f, 0.0f));
    std::vector<int> thickest(nodes.size(), -1); // each node's thickest child: the branch that carries on its stem
    for (size_t i = 0; i < nodes.size(); ++i) {
        const int p = nodes[i].parent;
        if (p < 0) continue;
        if (thickest[size_t(p)] < 0 || nodes[size_t(thickest[size_t(p)])].radius < nodes[i].radius) thickest[size_t(p)] = int(i);
        const glm::vec3 a = nodes[i].position - nodes[size_t(p)].position;
        if (glm::length(a) < 1e-6f) continue;
        along[i] = glm::normalize(a);
        const glm::quat turn(along[size_t(p)], along[i]); // the shortest turn from the parent's direction to this one
        glm::vec3 sd = turn * side[size_t(p)];
        sd -= along[i] * glm::dot(sd, along[i]);
        side[i] = glm::length(sd) > 1e-5f ? glm::normalize(sd) : glm::normalize(glm::cross(along[i], glm::vec3(0.0f, 0.0f, 1.0f)) + glm::vec3(1e-4f));
    }
    auto ring = [&](const glm::vec3& at, const glm::vec3& ax, const glm::vec3& sd, float r, float v) {
        const glm::vec3 other = glm::cross(ax, sd);
        for (int k = 0; k <= sides; ++k) {
            const float a = float(k) / float(sides) * 2.0f * kPi;
            const glm::vec3 out = sd * std::cos(a) + other * std::sin(a);
            ModelVertex vx;
            vx.position = at + out * r;
            vx.normal = out;
            vx.uv = glm::vec2(float(k) / float(sides), v);
            wood.vertices.push_back(vx);
        }
    };
    float barkV = 0.0f;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const int p = nodes[i].parent;
        if (p < 0) continue;
        const TreeNode& from = nodes[size_t(p)];
        // A side branch starts as thick as itself; the stem's own continuation as thick as the stem.
        const float r0 = thickest[size_t(p)] == int(i) ? from.radius : nodes[i].radius;
        const uint32_t base = uint32_t(wood.vertices.size());
        const float len = glm::distance(from.position, nodes[i].position);
        ring(from.position, along[i], side[i], r0, barkV);
        ring(nodes[i].position, along[i], side[i], nodes[i].radius, barkV + len / std::max(2.0f * kPi * r0, 0.05f));
        for (int k = 0; k < sides; ++k) {
            const uint32_t a = base + uint32_t(k), b = a + 1, c = a + uint32_t(sides) + 1, e = c + 1;
            wood.indices.insert(wood.indices.end(), { a, c, b, b, c, e });
        }
    }
    // Leaves: crossed cards at the branch ends and the thinnest twigs, more where more is carried (the pipe model read the
    // other way: leaves in proportion to the wood under them).
    Rng rng(seed);
    float thinnest = 1e30f;
    for (const TreeNode& n : nodes) thinnest = std::min(thinnest, n.radius);
    for (size_t i = 0; i < nodes.size() && leafSize > 0.0f; ++i) {
        const TreeNode& n = nodes[i];
        if (n.parent < 0 || n.radius > thinnest * 2.2f) continue;
        const int cards = n.children == 0 ? 2 : 1;
        for (int c = 0; c < cards; ++c) {
            const float yaw = rng.unit() * 2.0f * kPi, tilt = (rng.unit() - 0.5f) * 0.9f, sz = leafSize * (0.7f + 0.6f * rng.unit());
            const glm::vec3 centre = n.position + along[i] * sz * 0.35f;
            for (int cross = 0; cross < 2; ++cross) {
                const float a = yaw + float(cross) * kPi * 0.5f;
                const glm::vec3 u(std::cos(a), tilt, std::sin(a));
                const glm::vec3 w = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + along[i] * 0.5f);
                const glm::vec3 normal = glm::normalize(glm::cross(u, w));
                const glm::vec3 hu = glm::normalize(u) * sz * 0.5f, hw = w * sz * 0.5f;
                const glm::vec3 corner[4] = { centre - hu - hw, centre + hu - hw, centre + hu + hw, centre - hu + hw };
                for (int face = 0; face < 2; ++face) {
                    const uint32_t base = uint32_t(leaves.vertices.size());
                    for (int k = 0; k < 4; ++k) {
                        ModelVertex vx;
                        vx.position = corner[k];
                        vx.normal = face == 0 ? normal : -normal;
                        vx.uv = glm::vec2(k == 1 || k == 2 ? 1.0f : 0.0f, k >= 2 ? 1.0f : 0.0f);
                        leaves.vertices.push_back(vx);
                    }
                    if (face == 0) leaves.indices.insert(leaves.indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
                    else leaves.indices.insert(leaves.indices.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
                }
            }
        }
    }
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const ModelMesh* m : { &wood, &leaves })
        for (const ModelVertex& v : m->vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
    if (lo.x <= hi.x) {
        d.boundsMin = lo;
        d.boundsMax = hi;
    }
    d.meshes.push_back(std::move(wood));
    if (!leaves.vertices.empty()) d.meshes.push_back(std::move(leaves));
    return d;
}

} // namespace khy
