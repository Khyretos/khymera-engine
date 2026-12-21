// Low-poly trees from the space-colonisation skeleton (khy/TreeKit.h).
#include "khy/TreeKit.h"

#include "khy/TreeGrowth.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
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

// How a species wears its leaves: round blobs on the branch ends; stacked cones round the stem (a spruce, G875: blobs on a
// narrow crown read as a column); or blobs with long hanging fringes under the outer ones (a willow, G875: without them it
// read as a round oak).
enum class LeafForm : uint8_t { Blobs, Cones, Weeping };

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
    LeafForm form = LeafForm::Blobs;
};

const Species kSpecies[kTreeSpeciesCount] = {
    { "oak", { 5.5f, 7.5f }, { 2.4f, 3.2f }, 0.30f, 0.50f, 0.15f, 0.55f, { 0.9f, 1.3f }, { 1.0f, 0.8f },
      { { 0.30f, 0.22f, 0.14f }, { 0.38f, 0.28f, 0.18f } }, { { 0.20f, 0.38f, 0.12f }, { 0.30f, 0.46f, 0.14f } }, 0.05f },
    { "tall oak", { 9.0f, 12.0f }, { 2.6f, 3.4f }, 0.40f, 0.40f, 0.20f, 0.70f, { 1.0f, 1.5f }, { 1.0f, 0.85f },
      { { 0.28f, 0.20f, 0.13f }, { 0.36f, 0.26f, 0.17f } }, { { 0.17f, 0.34f, 0.11f }, { 0.26f, 0.42f, 0.13f } }, 0.04f },
    { "birch", { 6.0f, 8.5f }, { 1.3f, 1.9f }, 0.35f, 0.45f, 0.25f, 0.50f, { 0.6f, 0.9f }, { 0.9f, 1.1f },
      { { 0.80f, 0.78f, 0.72f }, { 0.90f, 0.88f, 0.82f } }, { { 0.40f, 0.55f, 0.16f }, { 0.52f, 0.62f, 0.18f } }, 0.08f },
    { "spruce", { 8.0f, 11.0f }, { 1.6f, 2.3f }, 0.12f, 0.10f, 0.30f, 0.60f, { 0.7f, 1.0f }, { 0.75f, 1.7f },
      { { 0.26f, 0.18f, 0.12f }, { 0.32f, 0.22f, 0.14f } }, { { 0.08f, 0.24f, 0.14f }, { 0.12f, 0.31f, 0.17f } }, 0.02f, LeafForm::Cones },
    { "pine", { 8.0f, 10.5f }, { 2.4f, 3.2f }, 0.62f, 0.85f, 0.10f, 0.60f, { 0.9f, 1.3f }, { 1.3f, 0.55f },
      { { 0.42f, 0.26f, 0.15f }, { 0.52f, 0.32f, 0.18f } }, { { 0.14f, 0.32f, 0.16f }, { 0.20f, 0.40f, 0.18f } }, 0.10f },
    { "willow", { 5.0f, 6.5f }, { 3.0f, 3.8f }, 0.30f, 0.55f, -0.10f, 0.50f, { 0.8f, 1.1f }, { 1.0f, 0.8f },
      { { 0.30f, 0.26f, 0.18f }, { 0.38f, 0.32f, 0.22f } }, { { 0.32f, 0.48f, 0.18f }, { 0.42f, 0.55f, 0.20f } }, 0.06f, LeafForm::Weeping },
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
    out.reserve(size_t(most));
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


// One flat triangle, its normal facing `outward` (a point away from which the front face looks; flipped winding if needed).
void addTri(ModelMesh& mesh, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& outward) {
    glm::vec3 n = glm::cross(b - a, c - a);
    if (glm::length(n) < 1e-9f) return;
    n = glm::normalize(n);
    const bool flip = glm::dot(n, outward) < 0.0f;
    if (flip) n = -n;
    const uint32_t base = uint32_t(mesh.vertices.size());
    for (const glm::vec3& p : { a, b, c }) {
        ModelVertex vx;
        vx.position = p;
        vx.normal = n;
        vx.uv = glm::vec2(0.5f);
        mesh.vertices.push_back(vx);
    }
    if (flip) mesh.indices.insert(mesh.indices.end(), { base, base + 2, base + 1 });
    else mesh.indices.insert(mesh.indices.end(), { base, base + 1, base + 2 });
}

// A single folded leaf (4 triangles, both sides): from `base` out along `dir`, `length` long and `width` wide, its middle rib
// raised along `fold` so the two halves catch the light differently, as a real leaf does.
void addLeaf(ModelMesh& mesh, const glm::vec3& base, const glm::vec3& dir, const glm::vec3& fold, float length, float width) {
    const glm::vec3 side = glm::normalize(glm::cross(dir, fold) + glm::vec3(1e-5f));
    const glm::vec3 tip = base + dir * length;
    const glm::vec3 mid = base + dir * (length * 0.45f);
    const glm::vec3 l = mid + side * (width * 0.5f) - fold * (width * 0.18f), r = mid - side * (width * 0.5f) - fold * (width * 0.18f);
    addTri(mesh, base, l, tip, fold);
    addTri(mesh, base, tip, r, fold);
    addTri(mesh, base, tip, l, -fold);
    addTri(mesh, base, r, tip, -fold);
}

// A stem: `sides`-sided tapered tube from a to b.
void addStem(ModelMesh& mesh, const glm::vec3& a, const glm::vec3& b, float r0, float r1, int sides) {
    const glm::vec3 ax = glm::normalize(b - a);
    const glm::vec3 sd = glm::normalize(glm::cross(ax, std::abs(ax.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const glm::vec3 other = glm::cross(ax, sd);
    for (int k = 0; k < sides; ++k) {
        const float a0 = float(k) / float(sides) * 2.0f * kPi, a1 = float(k + 1) / float(sides) * 2.0f * kPi;
        const glm::vec3 o0 = sd * std::cos(a0) + other * std::sin(a0), o1 = sd * std::cos(a1) + other * std::sin(a1);
        const glm::vec3 p0 = a + o0 * r0, p1 = a + o1 * r0, q0 = b + o0 * r1, q1 = b + o1 * r1;
        const glm::vec3 out = o0 + o1;
        addTri(mesh, p0, p1, q1, out);
        addTri(mesh, p0, q1, q0, out);
    }
}

// What makes a bush style: its hull (the shape the leaf shell follows), cluster sizes, leaf count and colours.
struct BushLook {
    const char* name;
    glm::vec3 hull[2];      // half sizes (m): x and z across, y the height of the hull (its foot just in the ground)
    float boxiness;         // 0: an ellipsoid hull; 1: a clipped hedge (a rounded box)
    float cluster[2];       // shell cluster radius (m)
    glm::vec2 squash;       // cluster shape (x sideways, y up)
    int shell;              // clusters on the shell
    int leaves;             // single leaves sticking out
    float leafLength[2];    // m
    float leafUp;           // how much the leaves point up rather than straight out (wild: up like shoots)
    glm::vec3 leaf[2];      // the mid leaf colour range
    glm::vec3 flower[3];    // flower colours a seed picks from (flowering only)
    int flowers;
};

const BushLook kBushes[kBushStyleCount] = {
    { "round", { { 0.65f, 0.55f, 0.65f }, { 0.85f, 0.70f, 0.80f } }, 0.0f, { 0.20f, 0.30f }, { 1.0f, 0.85f }, 22, 36, { 0.20f, 0.30f }, 0.35f,
      { { 0.24f, 0.44f, 0.15f }, { 0.33f, 0.52f, 0.17f } }, {}, 0 },
    { "hedge", { { 1.10f, 0.50f, 0.45f }, { 1.40f, 0.62f, 0.55f } }, 0.85f, { 0.16f, 0.24f }, { 1.0f, 0.8f }, 30, 28, { 0.14f, 0.20f }, 0.25f,
      { { 0.16f, 0.34f, 0.12f }, { 0.22f, 0.40f, 0.14f } }, {}, 0 },
    { "flowering", { { 0.60f, 0.50f, 0.60f }, { 0.75f, 0.62f, 0.75f } }, 0.0f, { 0.18f, 0.26f }, { 1.0f, 0.85f }, 20, 26, { 0.18f, 0.26f }, 0.35f,
      { { 0.20f, 0.40f, 0.15f }, { 0.28f, 0.47f, 0.17f } }, { { 0.92f, 0.45f, 0.62f }, { 0.96f, 0.92f, 0.88f }, { 0.98f, 0.82f, 0.30f } }, 18 },
    { "wild", { { 0.55f, 0.65f, 0.55f }, { 0.75f, 0.85f, 0.70f } }, 0.0f, { 0.16f, 0.24f }, { 0.75f, 1.35f }, 18, 48, { 0.30f, 0.45f }, 0.75f,
      { { 0.30f, 0.46f, 0.16f }, { 0.40f, 0.54f, 0.18f } }, {}, 0 },
};

// A point of the hull in direction d (unit): the ellipsoid, pulled toward a rounded box by boxiness (superellipse, power 2..6).
glm::vec3 hullPoint(const glm::vec3& d, const glm::vec3& half, float boxiness) {
    const float n = 2.0f + 4.0f * boxiness;
    const float m = std::pow(std::pow(std::abs(d.x), n) + std::pow(std::abs(d.y), n) + std::pow(std::abs(d.z), n), 1.0f / n);
    return (d / std::max(m, 1e-4f)) * half;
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
    // Cones: one per tier (kConeSides x 2 jagged sides + the same under it), the branches hidden inside. Weeping: a fringe under each blob.
    constexpr int kConeSides = 9;
    const int tiers = sp.form == LeafForm::Cones ? std::clamp(int(std::lround((sp.height[0] + sp.height[1]) * 0.5f * (1.0f - sp.bottom) / 1.5f)), 4, 7) : 0;
    auto cost = [&](const Cut& c, int n) {
        if (sp.form == LeafForm::Cones) return c.segments * sides * 2 + tiers * kConeSides * 2;
        return c.segments * sides * 2 + n * (sp.form == LeafForm::Weeping ? 40 : 20);
    };
    for (int round = 0; round < 24; ++round) {
        cut = cutBranches(skeleton, minRadius);
        clusters = std::min(int(cut.tips.size()), std::max(options.maxClusters, 1));
        if (cost(cut, clusters) <= budget) break;
        minRadius *= 1.3f;
    }
    // A last resort for a tiny budget: fewer clusters.
    while (clusters > 1 && cost(cut, clusters) > budget) --clusters;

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
    // G464: another pack's colours, keeping this seed's own tone round the species' middle.
    auto recolour = [](glm::vec3 own, const glm::vec3 (&range)[2], const glm::vec3& want) {
        if (want.x < 0.0f) return own;
        const glm::vec3 mid = glm::max(0.5f * (range[0] + range[1]), glm::vec3(1e-3f));
        return glm::clamp(want * (own / mid), glm::vec3(0.0f), glm::vec3(1.0f));
    };
    leaf.baseColor = recolour(leaf.baseColor, sp.leaf, options.leaves);
    bark.baseColor = recolour(bark.baseColor, sp.bark, options.bark);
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
    // Under cones only the stem shows: the thickest child of each stem node, from the root up.
    std::vector<char> stem(nodes.size(), 0);
    for (const int i : cut.keep) {
        const int p = nodes[size_t(i)].parent;
        stem[size_t(i)] = p < 0 || (stem[size_t(p)] && thickest[size_t(p)] == i) ? 1 : 0;
    }
    for (const int i : cut.keep) {
        const int p = nodes[size_t(i)].parent;
        if (p < 0) continue;
        if (sp.form == LeafForm::Cones && !stem[size_t(i)]) continue;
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
    const std::vector<int> at = sp.form == LeafForm::Cones ? std::vector<int>{} : spread(cut.tips, clusters);
    float topY = 0.0f;
    for (const int i : at) topY = std::max(topY, nodes[size_t(i)].position.y);
    for (const int i : at) {
        const glm::vec3 p = nodes[size_t(i)].position;
        const float r = rng.range(sp.cluster[0], sp.cluster[1]);
        ModelMesh& m = p.y > topY * 0.72f ? top : dark;
        addBlob(m, place(p + glm::vec3(0.0f, r * 0.3f, 0.0f)), r, sp.blobSquash, rng);
        if (sp.form != LeafForm::Weeping) continue;
        // A willow's curtain: a long narrow fringe hanging from the blob, a little further out, ending well above the ground.
        const glm::vec2 out(p.x, p.z);
        const glm::vec2 dir = glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec2(1.0f, 0.0f);
        const float hang = std::min(rng.range(2.0f, 2.8f), std::max(0.6f, (p.y - 0.9f) / (2.0f * r)));
        const glm::vec3 c = p + glm::vec3(dir.x * r * 0.35f, -r * hang * 0.75f, dir.y * r * 0.35f);
        addBlob(dark, place(c), r * 0.8f, glm::vec2(0.45f, hang), rng);
    }
    // A spruce: stacked cones round the stem, widest at the crown's foot, each tier's rim jagged and turned its own way.
    if (sp.form == LeafForm::Cones) {
        const float foot = g.crownBottom, span = std::max(1.0f, g.crownTop - g.crownBottom);
        for (int t = 0; t < tiers; ++t) {
            const float share = float(t) / float(tiers);
            const float y0 = foot + span * share * 0.92f;
            const float h = span / float(tiers) * 1.9f;
            const float rad = (g.crownRadius * 1.1f * (1.0f - share) + 0.35f) * rng.range(0.92f, 1.08f);
            const float turn = rng.range(0.0f, 2.0f * kPi);
            const glm::vec3 apex(0.0f, std::min(y0 + h, g.crownTop + 0.4f), 0.0f), hub(0.0f, y0 + h * 0.18f, 0.0f);
            ModelMesh& m = t + 1 >= tiers - 1 ? top : dark;
            glm::vec3 rim[kConeSides];
            for (int k = 0; k < kConeSides; ++k) {
                const float a = turn + float(k) / float(kConeSides) * 2.0f * kPi;
                const float rk = rad * (k % 2 ? 0.78f : 1.0f);
                rim[k] = glm::vec3(std::cos(a) * rk, y0 - (k % 2 ? 0.0f : 0.12f * rad), std::sin(a) * rk);
            }
            for (int k = 0; k < kConeSides; ++k) {
                const glm::vec3 a = rim[k], b = rim[(k + 1) % kConeSides];
                const glm::vec3 mid = (a + b) * 0.5f;
                addTri(m, place(a), place(b), place(apex), place(glm::vec3(mid.x, rad * 0.6f, mid.z))); // faces out and up
                addTri(m, place(a), place(b), place(hub), place(glm::vec3(0.0f, -1.0f, 0.0f)));          // the underside, seen from below
            }
        }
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

const char* bushStyleName(BushStyle style) { return kBushes[std::clamp(int(style), 0, kBushStyleCount - 1)].name; }

ModelData lowPolyBush(BushStyle style, uint32_t seed, const LowPolyBushOptions& options) {
    const BushLook& look = kBushes[std::clamp(int(style), 0, kBushStyleCount - 1)];
    Rng rng(uint64_t(seed) * 32u + uint64_t(style) + 7u);
    const float size = std::clamp(options.size, 0.2f, 5.0f);
    const int budget = std::max(options.maxTriangles, 80);
    const glm::vec3 half = glm::mix(look.hull[0], look.hull[1], glm::vec3(rng.unit(), rng.unit(), rng.unit())) * size;
    const glm::vec3 centre(0.0f, half.y * 0.92f, 0.0f); // the foot a little in the ground, so no gap shows under it
    const bool flowering = look.flowers > 0;

    // What fits: 3 to 5 inner masses (20 each), stems (5 sides x 2 each), then shell clusters (20), flowers (8), leaves (4).
    const int masses = 3 + int(rng.unit() * 2.99f);
    const int stems = 3 + int(rng.unit() * 2.99f);
    int shell = look.shell, leaves = options.leaves >= 0 ? options.leaves : look.leaves, flowers = look.flowers;
    auto cost = [&] { return masses * 20 + stems * 10 + shell * 20 + flowers * 8 + leaves * 4; };
    while (cost() > budget && leaves > 0) leaves = std::max(0, leaves - 4);
    while (cost() > budget && flowers > 0) flowers = std::max(0, flowers - 2);
    while (cost() > budget && shell > 4) --shell;

    ModelData d;
    const glm::vec3 mid = glm::mix(look.leaf[0], look.leaf[1], rng.unit()) * rng.range(0.94f, 1.06f);
    auto material = [](const char* name, const glm::vec3& c, float rough) {
        ModelMaterial m;
        m.name = name;
        m.baseColor = glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f));
        m.roughness = rough;
        return m;
    };
    d.materials = { material("stems", glm::vec3(0.30f, 0.22f, 0.14f), 0.9f), material("leaves dark", mid * 0.62f, 0.8f),
                    material("leaves", mid, 0.75f), material("leaves light", mid * 1.30f + glm::vec3(0.03f, 0.04f, 0.0f), 0.75f) };
    if (flowering) d.materials.push_back(material("flowers", look.flower[size_t(rng.unit() * 2.99f)], 0.6f));
    ModelMesh stemMesh, dark, leafMesh, light, flowerMesh;
    stemMesh.name = "stems";
    stemMesh.foliage = FoliagePart::Trunk;
    stemMesh.material = 0;
    dark.name = "leaves dark";
    leafMesh.name = "leaves";
    light.name = "leaves light";
    flowerMesh.name = "flowers";
    for (ModelMesh* m : { &dark, &leafMesh, &light, &flowerMesh }) m->foliage = FoliagePart::Leaves;
    dark.material = 1;
    leafMesh.material = 2;
    light.material = 3;
    flowerMesh.material = 4;

    // Stems from the ground into the bush (seen between the lowest clusters).
    for (int k = 0; k < stems; ++k) {
        const float a = (float(k) + rng.unit() * 0.6f) / float(stems) * 2.0f * kPi;
        const glm::vec3 foot(std::cos(a) * half.x * 0.12f, -0.05f, std::sin(a) * half.z * 0.12f);
        const glm::vec3 top(std::cos(a) * half.x * 0.45f, half.y * rng.range(0.7f, 1.0f), std::sin(a) * half.z * 0.45f);
        addStem(stemMesh, foot, top, 0.035f * size, 0.015f * size, 5);
    }
    // The inner masses: big dark blobs that fill the bush, so no sky shows through between the shell clusters.
    for (int k = 0; k < masses; ++k) {
        const glm::vec3 o(rng.range(-0.35f, 0.35f) * half.x, rng.range(-0.2f, 0.25f) * half.y, rng.range(-0.35f, 0.35f) * half.z);
        const float r = std::min({ half.x, half.y, half.z }) * rng.range(0.70f, 0.85f);
        addBlob(dark, centre + o, r, glm::vec2(half.x / std::max(half.y, 0.05f) * 0.8f, 1.0f) * glm::vec2(1.0f, 0.95f), rng);
    }
    // The shell: clusters spread over the hull (a golden-angle spiral, jittered), the foot ring left out (it sits in the ground).
    // Upper ones get the sunlit tone, the lowest ring the dark one.
    auto onHull = [&](int k, int n, float jitter) {
        const float y = 1.0f - (float(k) + 0.5f) / float(n) * 1.25f; // 1 .. -0.25: the top down to just under the middle
        const float r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float a = float(k) * 2.39996323f + rng.range(-jitter, jitter);
        const glm::vec3 dir = glm::normalize(glm::vec3(std::cos(a) * r, y, std::sin(a) * r));
        return std::pair<glm::vec3, glm::vec3>(centre + hullPoint(dir, half, look.boxiness), dir);
    };
    for (int k = 0; k < shell; ++k) {
        const auto [p, dir] = onHull(k, shell, 0.5f);
        const float r = rng.range(look.cluster[0], look.cluster[1]) * size;
        ModelMesh& m = dir.y > 0.45f ? light : (dir.y < -0.05f ? dark : leafMesh);
        addBlob(m, p - dir * (r * 0.35f), r, look.squash, rng);
    }
    // Flowers: small octahedra on the upper shell, just out of the leaves.
    for (int k = 0; k < flowers; ++k) {
        const auto [p, dir] = onHull(k * 7 + 3, flowers * 7 + 6, 0.8f);
        if (dir.y < -0.1f) continue;
        const float r = rng.range(0.05f, 0.08f) * size;
        const glm::vec3 c = p + dir * (look.cluster[1] * size * 0.55f);
        const glm::vec3 v[6] = { c + glm::vec3(r, 0, 0), c - glm::vec3(r, 0, 0), c + glm::vec3(0, r * 0.6f, 0), c - glm::vec3(0, r * 0.6f, 0),
                                 c + glm::vec3(0, 0, r), c - glm::vec3(0, 0, r) };
        static const int f[8][3] = { { 0, 2, 4 }, { 4, 2, 1 }, { 1, 2, 5 }, { 5, 2, 0 }, { 0, 4, 3 }, { 4, 1, 3 }, { 1, 5, 3 }, { 5, 0, 3 } };
        for (const auto& t : f) addTri(flowerMesh, v[t[0]], v[t[1]], v[t[2]], (v[t[0]] + v[t[1]] + v[t[2]]) / 3.0f - c);
    }
    // Single leaves out of the shell: they break the outline (the plain look of a smooth ball was the complaint).
    for (int k = 0; k < leaves; ++k) {
        const auto [p, dir] = onHull(k * 5 + 1, leaves * 5 + 4, 1.2f);
        const glm::vec3 out = glm::normalize(glm::mix(dir, glm::vec3(0.0f, 1.0f, 0.0f), look.leafUp * rng.range(0.6f, 1.0f)));
        const glm::vec3 fold = glm::normalize(glm::cross(glm::cross(out, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f, 0, 0), out));
        const float len = rng.range(look.leafLength[0], look.leafLength[1]) * size;
        ModelMesh& m = dir.y > 0.35f ? light : leafMesh;
        addLeaf(m, p - dir * (len * 0.25f), out, fold.y < 0.0f ? -fold : fold, len, len * 0.42f);
    }

    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const ModelMesh* m : { &stemMesh, &dark, &leafMesh, &light, &flowerMesh })
        for (const ModelVertex& v : m->vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
    if (lo.x <= hi.x) {
        d.boundsMin = lo;
        d.boundsMax = hi;
    }
    for (ModelMesh* m : { &stemMesh, &dark, &leafMesh, &light, &flowerMesh })
        if (!m->vertices.empty()) d.meshes.push_back(std::move(*m));
    return d;
}

} // namespace khy
