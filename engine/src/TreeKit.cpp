// Low-poly trees from the space-colonisation skeleton (khy/TreeKit.h).
#include "khy/TreeKit.h"

#include "khy/TreeGrowth.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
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
    float unit() { return float(next() >> 40) / float(1ull << 24); }                  // 0..1
    float range(float a, float b) { return a + (b - a) * unit(); }                    // a..b
};

// What makes a species: crown, growth, colours, leaf blobs. All of it data, so a game can read it and a test can check it.
struct Species {
    const char* name;
    float height[2];     // crown top (m), the range the seed picks from
    float radius[2];     // crown radius (m)
    float bottom;        // crown bottom as a share of the top (the clear trunk)
    float shape;         // TreeGrowthSettings::crownShape
    float up;            // tropism: negative weeps
    float step;          // growth segment (m): bigger = fewer, straighter branches
    float cluster[2];    // leaf blob radius (m)
    glm::vec2 blobSquash; // x: sideways, y: vertical scale of a blob (spruce: narrow and tall)
    glm::vec3 bark[2];   // the colour range (lerped)
    glm::vec3 leaf[2];
    float lean;          // sideways lean of the whole tree, radians (at most)
};

const Species kSpecies[kTreeSpeciesCount] = {
    { "oak", { 5.5f, 7.5f }, { 2.4f, 3.2f }, 0.30f, 0.50f, 0.15f, 0.55f, { 0.9f, 1.3f }, { 1.0f, 0.8f },
      { { 0.30f, 0.22f, 0.14f }, { 0.38f, 0.28f, 0.18f } }, { { 0.20f, 0.38f, 0.12f }, { 0.30f, 0.46f, 0.14f } }, 0.05f },
    { "tall oak", { 9.0f, 12.0f }, { 2.6f, 3.4f }, 0.40f, 0.40f, 0.20f, 0.70f, { 1.0f, 1.5f }, { 1.0f, 0.85f },
      { { 0.28f, 0.20f, 0.13f }, { 0.36f, 0.26f, 0.17f } }, { { 0.17f, 0.34f, 0.11f }, { 0.26f, 0.42f, 0.13f } }, 0.04f },
    { "birch", { 6.0f, 8.5f }, { 1.3f, 1.9f }, 0.35f, 0.45f, 0.25f, 0.50f, { 0.6f, 0.9f }, { 0.9f, 1.1f },
      { { 0.80f, 0.78f, 0.72f }, { 0.90f, 0.88f, 0.82f } }, { { 0.40f, 0.55f, 0.16f }, { 0.52f, 0.62f, 0.18f } }, 0.08f },
    { "spruce", { 8.0f, 11.0f }, { 1.6f, 2.3f }, 0.12f, 0.10f, 0.30f, 0.60f, { 0.7f, 1.0f }, { 0.75f, 1.7f },
      { { 0.26f, 0.18f, 0.12f }, { 0.32f, 0.22f, 0.14f } }, { { 0.08f, 0.24f, 0.14f }, { 0.12f, 0.31f, 0.17f } }, 0.02f },
    { "pine", { 8.0f, 10.5f }, { 2.4f, 3.2f }, 0.62f, 0.85f, 0.10f, 0.60f, { 0.9f, 1.3f }, { 1.3f, 0.55f },
      { { 0.42f, 0.26f, 0.15f }, { 0.52f, 0.32f, 0.18f } }, { { 0.14f, 0.32f, 0.16f }, { 0.20f, 0.40f, 0.18f } }, 0.10f },
    { "willow", { 5.0f, 6.5f }, { 3.0f, 3.8f }, 0.30f, 0.55f, -0.10f, 0.50f, { 0.8f, 1.1f }, { 0.8f, 1.5f },
      { { 0.30f, 0.26f, 0.18f }, { 0.38f, 0.32f, 0.22f } }, { { 0.32f, 0.48f, 0.18f }, { 0.42f, 0.55f, 0.20f } }, 0.06f },
    { "bushy", { 2.5f, 3.8f }, { 1.4f, 2.0f }, 0.10f, 0.45f, 0.10f, 0.35f, { 0.6f, 0.9f }, { 1.1f, 0.9f },
      { { 0.30f, 0.22f, 0.14f }, { 0.36f, 0.26f, 0.17f } }, { { 0.22f, 0.40f, 0.14f }, { 0.34f, 0.50f, 0.16f } }, 0.05f },
    { "gnarled", { 4.0f, 6.0f }, { 1.6f, 2.4f }, 0.35f, 0.60f, 0.05f, 0.45f, { 0.5f, 0.8f }, { 1.0f, 0.7f },
      { { 0.22f, 0.17f, 0.13f }, { 0.30f, 0.23f, 0.17f } }, { { 0.30f, 0.34f, 0.12f }, { 0.42f, 0.40f, 0.14f } }, 0.18f },
};

// The kept part of the skeleton and what a model of it would cost.
struct Cut {
    std::vector<int> keep;      // node indices kept (parents before children)
    std::vector<int> tips;      // kept nodes with no kept child: leaf clusters grow there
    int segments = 0;
};

// Which nodes stay: every node at least `minRadius` thick (thickness only falls towards the tips, so each kept node's parent is kept).
Cut cutBranches(const TreeSkeleton& tree, float minRadius) {
    Cut c;
    const size_t n = tree.nodes.size();
    std::vector<char> kept(n, 0);
    std::vector<int> keptChildren(n, 0);
    for (size_t i = 0; i < n; ++i) {
        const TreeNode& node = tree.nodes[i];
        if (node.parent >= 0 && !kept[size_t(node.parent)]) continue; // a child of a cut node goes too
        if (node.parent >= 0 && node.radius < minRadius) continue;
        kept[i] = 1;
        c.keep.push_back(int(i));
        if (node.parent >= 0) {
            ++keptChildren[size_t(node.parent)];
            ++c.segments;
        }
    }
    for (const int i : c.keep)
        if (keptChildren[size_t(i)] == 0 && tree.nodes[size_t(i)].parent >= 0) c.tips.push_back(i);
    return c;
}

// Every `stride`-th entry, so the clusters spread over the crown.
std::vector<int> spread(const std::vector<int>& v, int most) {
    if (int(v.size()) <= most || most <= 0) return v;
    std::vector<int> out;
    const float stride = float(v.size()) / float(most);
    for (int k = 0; k < most; ++k) out.push_back(v[size_t(float(k) * stride)]);
    return out;
}

// A flat-shaded blob (an icosahedron, 20 triangles) at `at`, its vertices pushed in and out a little so no two look alike.
void addBlob(ModelMesh& mesh, const glm::vec3& at, float radius, const glm::vec2& squash, Rng& rng) {
    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    glm::vec3 v[12] = { { -1, t, 0 }, { 1, t, 0 }, { -1, -t, 0 }, { 1, -t, 0 }, { 0, -1, t }, { 0, 1, t },
                        { 0, -1, -t }, { 0, 1, -t }, { t, 0, -1 }, { t, 0, 1 }, { -t, 0, -1 }, { -t, 0, 1 } };
    for (glm::vec3& p : v) p = glm::normalize(p) * radius * rng.range(0.82f, 1.18f) * glm::vec3(squash.x, squash.y, squash.x);
    static const int f[20][3] = { { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 }, { 11, 10, 2 },
                                  { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 }, { 3, 8, 9 },
                                  { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 } };
    for (const auto& tri : f) {
        const glm::vec3 a = at + v[tri[0]], b = at + v[tri[1]], c = at + v[tri[2]];
        glm::vec3 n = glm::cross(b - a, c - a);
        if (glm::length(n) < 1e-8f) continue;
        n = glm::normalize(n);
        if (glm::dot(n, a - at) < 0.0f) n = -n; // outwards
        const uint32_t base = uint32_t(mesh.vertices.size());
        const glm::vec3 corner[3] = { a, b, c };
        for (const glm::vec3& p : corner) {
            ModelVertex vx;
            vx.position = p;
            vx.normal = n;
            vx.uv = glm::vec2(0.5f);
            mesh.vertices.push_back(vx);
        }
        // Wound so the front face looks outwards whichever way the normal flipped.
        if (glm::dot(glm::cross(b - a, c - a), n) > 0.0f) mesh.indices.insert(mesh.indices.end(), { base, base + 1, base + 2 });
        else mesh.indices.insert(mesh.indices.end(), { base, base + 2, base + 1 });
    }
}

} // namespace

const char* treeSpeciesName(TreeSpecies species) { return kSpecies[std::clamp(int(species), 0, kTreeSpeciesCount - 1)].name; }

size_t modelTriangleCount(const ModelData& model) {
    size_t n = 0;
    for (const ModelMesh& m : model.meshes) n += m.indices.size() / 3;
    return n;
}

ModelData lowPolyTree(TreeSpecies species, uint32_t seed, const LowPolyTreeOptions& options) {
    const Species& sp = kSpecies[std::clamp(int(species), 0, kTreeSpeciesCount - 1)];
    Rng rng(uint64_t(seed) * 16u + uint64_t(species) + 1u);
    const int sides = std::clamp(options.sides, 3, 8);
    const int budget = std::max(options.maxTriangles, 100);

    TreeGrowthSettings g;
    g.crownTop = rng.range(sp.height[0], sp.height[1]);
    g.crownBottom = g.crownTop * sp.bottom;
    g.crownRadius = rng.range(sp.radius[0], sp.radius[1]);
    g.crownShape = sp.shape;
    g.tropism.y = sp.up;
    g.step = sp.step;
    g.points = 260;
    g.influence = std::max(1.6f, g.crownRadius * 0.9f);
    g.kill = std::max(0.3f, sp.step * 0.8f);
    g.tipRadius = 0.02f;
    g.seed = seed * 8u + uint32_t(species) + 1u;
    const TreeSkeleton skeleton = growTree(g);

    const float trunkRadius = skeleton.nodes.empty() ? 0.1f : skeleton.nodes[0].radius;
    // Cut thin branches until the model fits the budget: each round drops the thinnest ones and the clusters with them.
    float minRadius = trunkRadius * 0.05f;
    Cut cut;
    int clusters = 0;
    for (int round = 0; round < 24; ++round) {
        cut = cutBranches(skeleton, minRadius);
        clusters = std::min(int(cut.tips.size()), std::max(options.maxClusters, 1));
        if (cut.segments * sides * 2 + clusters * 20 <= budget) break;
        minRadius *= 1.3f;
    }
    // A last resort for a tiny budget: fewer clusters.
    while (clusters > 1 && cut.segments * sides * 2 + clusters * 20 > budget) --clusters;

    ModelData d;
    ModelMaterial bark, leaf, light;
    const float tb = rng.unit(), tl = rng.unit();
    bark.name = "bark";
    bark.baseColor = glm::mix(sp.bark[0], sp.bark[1], tb);
    bark.roughness = 0.9f;
    leaf.name = "leaves";
    leaf.baseColor = glm::mix(sp.leaf[0], sp.leaf[1], tl) * rng.range(0.92f, 1.08f);
    leaf.roughness = 0.75f;
    light.name = "leaves light";
    light.baseColor = glm::min(leaf.baseColor * 1.28f + glm::vec3(0.02f, 0.03f, 0.0f), glm::vec3(1.0f));
    light.roughness = 0.75f;
    d.materials = { bark, leaf, light };
    ModelMesh wood;
    wood.name = "trunk";
    wood.foliage = FoliagePart::Trunk;
    wood.material = 0;
    ModelMesh dark;
    dark.name = "leaves";
    dark.foliage = FoliagePart::Leaves;
    dark.material = 1;
    ModelMesh top;
    top.name = "leaves light";
    top.foliage = FoliagePart::Leaves;
    top.material = 2;

    // The whole tree leans a little: a rotation about a random horizontal axis, applied to every point below.
    const float lean = rng.range(-sp.lean, sp.lean), leanAxis = rng.range(0.0f, 2.0f * kPi);
    const glm::quat tilt = glm::angleAxis(lean, glm::vec3(std::cos(leanAxis), 0.0f, std::sin(leanAxis)));
    auto place = [&](const glm::vec3& p) { return tilt * p; };

    // A frame carried down each branch (parallel transport) so rings of neighbouring segments line up.
    const std::vector<TreeNode>& nodes = skeleton.nodes;
    std::vector<glm::vec3> along(nodes.size(), glm::vec3(0.0f, 1.0f, 0.0f)), side(nodes.size(), glm::vec3(1.0f, 0.0f, 0.0f));
    std::vector<int> thickest(nodes.size(), -1);
    std::vector<char> kept(nodes.size(), 0);
    for (const int i : cut.keep) kept[size_t(i)] = 1;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const int p = nodes[i].parent;
        if (p < 0 || !kept[i]) continue;
        if (thickest[size_t(p)] < 0 || nodes[size_t(thickest[size_t(p)])].radius < nodes[i].radius) thickest[size_t(p)] = int(i);
        const glm::vec3 a = nodes[i].position - nodes[size_t(p)].position;
        if (glm::length(a) < 1e-6f) continue;
        along[i] = glm::normalize(a);
        const glm::quat turn(along[size_t(p)], along[i]);
        glm::vec3 sd = turn * side[size_t(p)];
        sd -= along[i] * glm::dot(sd, along[i]);
        side[i] = glm::length(sd) > 1e-5f ? glm::normalize(sd) : glm::normalize(glm::cross(along[i], glm::vec3(0.0f, 0.0f, 1.0f)) + glm::vec3(1e-4f));
    }
    auto ring = [&](const glm::vec3& at, const glm::vec3& ax, const glm::vec3& sd, float r) {
        const glm::vec3 other = glm::cross(ax, sd);
        for (int k = 0; k <= sides; ++k) {
            const float a = float(k) / float(sides) * 2.0f * kPi;
            const glm::vec3 out = sd * std::cos(a) + other * std::sin(a);
            ModelVertex vx;
            vx.position = place(at + out * r);
            vx.normal = tilt * out;
            vx.uv = glm::vec2(float(k) / float(sides), at.y * 0.25f);
            wood.vertices.push_back(vx);
        }
    };
    for (const int i : cut.keep) {
        const int p = nodes[size_t(i)].parent;
        if (p < 0) continue;
        const TreeNode& from = nodes[size_t(p)];
        const float r0 = thickest[size_t(p)] == i ? from.radius : nodes[size_t(i)].radius;
        const uint32_t base = uint32_t(wood.vertices.size());
        ring(from.position, along[size_t(i)], side[size_t(i)], r0);
        ring(nodes[size_t(i)].position, along[size_t(i)], side[size_t(i)], nodes[size_t(i)].radius);
        for (int k = 0; k < sides; ++k) {
            const uint32_t a = base + uint32_t(k), b = a + 1, c = a + uint32_t(sides) + 1, e = c + 1;
            wood.indices.insert(wood.indices.end(), { a, c, b, b, c, e });
        }
    }
    // Leaf clusters on the kept branch ends; the sunny upper third gets the lighter leaf.
    const std::vector<int> at = spread(cut.tips, clusters);
    float topY = 0.0f;
    for (const int i : at) topY = std::max(topY, nodes[size_t(i)].position.y);
    for (const int i : at) {
        const glm::vec3 p = nodes[size_t(i)].position;
        const float r = rng.range(sp.cluster[0], sp.cluster[1]);
        ModelMesh& m = p.y > topY * 0.72f ? top : dark;
        addBlob(m, place(p + glm::vec3(0.0f, r * 0.3f, 0.0f)), r, sp.blobSquash, rng);
    }

    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const ModelMesh* m : { &wood, &dark, &top })
        for (const ModelVertex& v : m->vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
    if (lo.x <= hi.x) {
        d.boundsMin = lo;
        d.boundsMax = hi;
    }
    d.meshes.push_back(std::move(wood));
    if (!dark.vertices.empty()) d.meshes.push_back(std::move(dark));
    if (!top.vertices.empty()) d.meshes.push_back(std::move(top));
    return d;
}

} // namespace khy
