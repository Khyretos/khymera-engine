#pragma once

#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// Body proxies: a capsule per bone of a skinned character, fitted to the
// skin that bone moves, that cloth and hair collide with as the character
// animates (docs/CLOTH.md, "Clothes on a moving body"). The usual game
// trade (Unreal's and Unity's cloth do the same): a dozen capsules move
// with the skeleton for a few microseconds a step, where the skin itself
// is thousands of triangles that change shape every frame and Jolt can't
// move as one body. A garment kept off its capsules, with the thickness
// and the back-stops on top, doesn't show the skin through it.
//
//   auto proxies = khy::fitBodyProxies(model);              // once per body shape
//   khy::BodyProxyColliders colliders;
//   colliders.create(world, proxies, modelToWorld, skinMatrices);
//   // every fixed step, after the animation, before world.step(dt):
//   colliders.update(world, modelToWorld, skinMatrices, dt);
//
// skinMatrices: computeSkinMatrices() (world[b] * inverseBind[b]), the same
// the renderer skins with.

// One capsule, in the model's rest (bind) space, moved by bone `bone`'s skin
// matrix. a and b are the centres of its two end spheres (a == b: a sphere).
struct BodyProxy {
    int bone = -1;
    glm::vec3 a{0.0f}, b{0.0f};
    float radius = 0.0f;
    bool bulge = false; // one of the bone's bulge capsules (BodyProxyOptions::bulgeMargin), not its own capsule
};

// How to fit the capsules: which share of the skin they cover.
struct BodyProxyOptions {
    // Which share of a bone's skin vertices lie inside its capsule (by
    // their distance from its axis): 1 = all (the widest bulge decides,
    // so the capsule stands proud of the skin elsewhere), 0.85 sits about
    // on the skin. Cloth also keeps its thickness off it.
    float coverage = 0.85f;
    // The capsule's ends: the share of the vertices along the bone that
    // are left past them, at each end (outliers, the overlap with the next
    // bone).
    float trimEnds = 0.03f;
    // A vertex counts for the bone that moves most of it, if that weight
    // is at least this.
    float minWeight = 0.5f;
    // Bones with fewer vertices than this get no capsule (fingers, toes,
    // face bones, which cloth rarely meets).
    int minVertices = 24;
    // Capsules thinner than this (m) are left out: eyelids, lips, finger
    // and toe tips. Hands and feet stay.
    float minRadius = 0.012f;
    // Shrinks every capsule by this much (m): a body proxy a little inside
    // the skin lets a tight garment touch the skin without being pushed off.
    float inset = 0.0f;
    // Skin further than this (m) out of a bone's capsule is a bulge (breasts, the seat): it gets capsules of its own
    // (fitBodyProxies). 0 = none, as before G642 round 2; so does KHY_OPTION_BODY_PROXY_BULGES=off.
    float bulgeMargin = 0.004f;
    // A bulge's clump: the outside skin within this (m) of the point standing out most.
    float bulgeSize = 0.08f;
    // At most this many bulge capsules per bone.
    int maxBulges = 4;
    // Which share of a bulge's skin its capsule covers (a bulge's tip is what shows through, so more than `coverage`).
    float bulgeCoverage = 0.95f;
};

// Capsules for every bone of `model`'s skinned meshes that moves enough of
// the skin. Empty for a model without bones.
std::vector<BodyProxy> fitBodyProxies(const ModelData& model, const BodyProxyOptions& options = {});

// A proxy where the bone is now: the two end centres, in the space the skin
// matrices put the model in (model space), then by `modelToWorld`.
void placeBodyProxy(const BodyProxy& proxy, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, glm::vec3& a, glm::vec3& b);

// The proxies as kinematic capsules in a RigidWorld that only cloth and hair
// feel (BodyDesc::clothOnly): they don't push the character, props or the
// player's own controller.
class BodyProxyColliders {
public:
    // A capsule body for each proxy, placed where its bone is now (any made before are removed first).
    void create(RigidWorld& world, const std::vector<BodyProxy>& proxies, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices);
    // Moves every capsule to where its bone is now, with the velocity that
    // takes it there in dt (so cloth is pushed, not teleported through).
    void update(RigidWorld& world, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, float dt);
    void remove(RigidWorld& world);                                               // takes every capsule out of the world
    size_t size() const { return m_bodies.size(); }                               // how many capsules
    const std::vector<RigidWorld::BodyId>& bodies() const { return m_bodies; }   // their bodies, in the proxies' order

private:
    std::vector<BodyProxy> m_proxies;
    std::vector<RigidWorld::BodyId> m_bodies;
};

} // namespace khy
