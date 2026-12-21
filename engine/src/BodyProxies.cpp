#include "khy/BodyProxies.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace khy {

namespace {

// The direction the points spread most along (power iteration on their
// covariance about `centre`). Zero when they don't spread.
glm::vec3 principalAxis(const std::vector<glm::vec3>& points, const glm::vec3& centre) {
    glm::mat3 cov(0.0f);
    for (const glm::vec3& p : points) {
        const glm::vec3 d = p - centre;
        cov += glm::outerProduct(d, d);
    }
    glm::vec3 axis(1.0f, 0.7f, 0.3f);
    for (int i = 0; i < 32; ++i) {
        const glm::vec3 next = cov * axis;
        const float l = glm::length(next);
        if (l < 1e-12f) return glm::vec3(0.0f);
        axis = next / l;
    }
    return axis;
}

// The value with `share` of `values` at or below it (values are sorted in place).
float percentile(std::vector<float>& values, float share) {
    if (values.empty()) return 0.0f;
    const size_t k = std::min(values.size() - 1, static_cast<size_t>(std::lround(std::max(0.0f, share) * static_cast<float>(values.size() - 1))));
    std::nth_element(values.begin(), values.begin() + long(k), values.end());
    return values[k];
}

glm::quat fromYTo(const glm::vec3& dir) {
    const glm::vec3 y(0.0f, 1.0f, 0.0f);
    const float c = glm::dot(y, dir);
    if (c > 0.99999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (c < -0.99999f) return glm::angleAxis(glm::pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f));
    return glm::angleAxis(std::acos(std::clamp(c, -1.0f, 1.0f)), glm::normalize(glm::cross(y, dir)));
}

// G642 round 2 (BUILD P15, 23ff9c932: the T-shirt sank into the UBC woman's chest): a bone's one capsule covers the
// share `coverage` of its skin, so a bulge (breasts on spine_03, the seat on the pelvis) stays outside it and cloth
// goes through. The skin further than `bulgeMargin` out of the capsule is taken in clumps, the one standing out most
// first: each clump (the outside skin within `bulgeSize` of its highest point) gets a capsule from the bone's own
// capsule out to it, as thick as covers `bulgeCoverage` of the clump, and ending where that share of it is reached.
void addBulges(const std::vector<glm::vec3>& pts, const BodyProxy& main, const BodyProxyOptions& options, std::vector<BodyProxy>& out) {
    const glm::vec3 ab = main.b - main.a;
    const float len2 = glm::dot(ab, ab);
    auto onAxis = [&](const glm::vec3& q) {
        const float t = len2 > 1e-12f ? std::clamp(glm::dot(q - main.a, ab) / len2, 0.0f, 1.0f) : 0.0f;
        return main.a + t * ab;
    };
    std::vector<glm::vec3> outside;
    std::vector<float> excess;
    for (const glm::vec3& q : pts) {
        const float e = glm::distance(q, onAxis(q)) - main.radius;
        if (e > options.bulgeMargin) {
            outside.push_back(q);
            excess.push_back(e);
        }
    }
    const int need = std::max(2, options.minVertices / 2);
    std::vector<float> along, across;
    for (int clump = 0; clump < options.maxBulges && int(outside.size()) >= need; ++clump) {
        const size_t top = size_t(std::max_element(excess.begin(), excess.end()) - excess.begin());
        const glm::vec3 peak = outside[top];
        std::vector<glm::vec3> mine;
        for (size_t i = outside.size(); i-- > 0;) {
            if (glm::distance(outside[i], peak) > options.bulgeSize) continue;
            mine.push_back(outside[i]);
            outside[i] = outside.back();
            outside.pop_back();
            excess[i] = excess.back();
            excess.pop_back();
        }
        if (int(mine.size()) < need) continue;
        glm::vec3 middle(0.0f);
        for (const glm::vec3& q : mine) middle += q;
        middle /= float(mine.size());
        const glm::vec3 root = onAxis(middle);
        const float reach = glm::length(middle - root);
        if (reach < 1e-4f) continue;
        const glm::vec3 dir = (middle - root) / reach;
        along.clear();
        across.clear();
        for (const glm::vec3& q : mine) {
            const float t = glm::dot(q - root, dir);
            along.push_back(t);
            across.push_back(glm::length(q - root - t * dir));
        }
        const float share = std::clamp(options.bulgeCoverage, 0.0f, 1.0f);
        const float r = std::min(percentile(across, share) - options.inset, main.radius);
        const float end = percentile(along, share) - r;
        if (r < std::max(0.001f, options.minRadius) || end <= 0.0f) continue;
        BodyProxy p;
        p.bone = main.bone;
        p.radius = r;
        p.bulge = true;
        p.a = root;
        p.b = root + dir * end;
        out.push_back(p);
    }
}

} // namespace

std::vector<BodyProxy> fitBodyProxies(const ModelData& model, const BodyProxyOptions& options) {
    std::vector<BodyProxy> out;
    if (model.bones.empty()) return out;
    const char* off = std::getenv("KHY_OPTION_BODY_PROXY_BULGES");
    const bool bulges = options.bulgeMargin > 0.0f && !(off && (std::string(off) == "off" || std::string(off) == "0"));
    // Every skinned vertex, to the bone that moves most of it.
    std::vector<std::vector<glm::vec3>> byBone(model.bones.size());
    for (const ModelMesh& mesh : model.meshes) {
        if (!mesh.skinned) continue;
        for (const ModelVertex& v : mesh.vertices) {
            int best = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[best]) best = k;
            if (v.weights[best] < options.minWeight) continue;
            const uint32_t bone = v.joints[best];
            if (bone < byBone.size()) byBone[bone].push_back(v.position);
        }
    }
    std::vector<float> along, across;
    for (size_t b = 0; b < byBone.size(); ++b) {
        const std::vector<glm::vec3>& pts = byBone[b];
        if (int(pts.size()) < std::max(2, options.minVertices)) continue;
        glm::vec3 centre(0.0f);
        for (const glm::vec3& p : pts) centre += p;
        centre /= float(pts.size());
        // Along the way the skin spreads most: an arm along the arm, the
        // chest from side to side (a capsule across the chest fits it far
        // better than one up the spine, which would stand out front and back).
        glm::vec3 axis = principalAxis(pts, centre);
        if (axis == glm::vec3(0.0f)) continue;
        along.clear();
        across.clear();
        for (const glm::vec3& p : pts) {
            const glm::vec3 d = p - centre;
            const float t = glm::dot(d, axis);
            along.push_back(t);
            across.push_back(glm::length(d - t * axis));
        }
        const float trim = std::clamp(options.trimEnds, 0.0f, 0.45f);
        std::vector<float> sorted = along;
        const float lo = percentile(sorted, trim);
        const float hi = percentile(sorted, 1.0f - trim);
        const float r = percentile(across, std::clamp(options.coverage, 0.0f, 1.0f)) - options.inset;
        if (r < std::max(0.001f, options.minRadius)) continue;
        BodyProxy p;
        p.bone = int(b);
        p.radius = r;
        if (hi - lo <= 2.0f * r) {
            p.a = p.b = centre + axis * (0.5f * (lo + hi));
        } else {
            p.a = centre + axis * (lo + r);
            p.b = centre + axis * (hi - r);
        }
        out.push_back(p);
        if (bulges) addBulges(pts, p, options, out);
    }
    return out;
}

void placeBodyProxy(const BodyProxy& proxy, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, glm::vec3& a, glm::vec3& b) {
    const glm::mat4 m = proxy.bone >= 0 && size_t(proxy.bone) < skinMatrices.size() ? modelToWorld * skinMatrices[size_t(proxy.bone)] : modelToWorld;
    a = glm::vec3(m * glm::vec4(proxy.a, 1.0f));
    b = glm::vec3(m * glm::vec4(proxy.b, 1.0f));
}

void BodyProxyColliders::create(RigidWorld& world, const std::vector<BodyProxy>& proxies, const glm::mat4& modelToWorld,
                                const std::vector<glm::mat4>& skinMatrices) {
    remove(world);
    m_proxies = proxies;
    for (const BodyProxy& p : m_proxies) {
        glm::vec3 a, b;
        placeBodyProxy(p, modelToWorld, skinMatrices, a, b);
        RigidWorld::BodyDesc d;
        d.motion = RigidWorld::Motion::Kinematic;
        d.clothOnly = true;
        d.radius = p.radius;
        d.position = 0.5f * (a + b);
        const float half = 0.5f * glm::length(b - a);
        if (half < 1e-4f) {
            d.shape = RigidWorld::Shape::Sphere;
        } else {
            d.shape = RigidWorld::Shape::Capsule;
            d.halfHeight = half;
            d.rotation = fromYTo((b - a) / (2.0f * half));
        }
        m_bodies.push_back(world.add(d));
    }
}

void BodyProxyColliders::update(RigidWorld& world, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, float dt) {
    for (size_t i = 0; i < m_bodies.size() && i < m_proxies.size(); ++i) {
        glm::vec3 a, b;
        placeBodyProxy(m_proxies[i], modelToWorld, skinMatrices, a, b);
        const glm::vec3 axis = b - a;
        const float l = glm::length(axis);
        world.moveKinematic(m_bodies[i], 0.5f * (a + b), l < 2e-4f ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : fromYTo(axis / l), dt);
    }
}

void BodyProxyColliders::remove(RigidWorld& world) {
    for (RigidWorld::BodyId id : m_bodies) world.remove(id);
    m_bodies.clear();
}

} // namespace khy
