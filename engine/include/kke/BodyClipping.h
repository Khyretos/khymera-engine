#pragma once
// Learned from (idea only, no code): capsule physics assets as Unreal's Physics Asset Editor and Unity's Ragdoll Wizard
// make them; closest points of two segments: Ericson 2005, "Real-Time Collision Detection" (Morgan Kaufmann), 5.1.9.

#include "kke/ModelAsset.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

// Body clipping: where a pose puts one part of a character into another (a hand through the chest, a knee through
// the other knee). The editor's Animation Studio and Motion Recorder show it (G157, docs/EDITOR.md "Animation
// Studio"). The body is a capsule per bone, measured once from the skin: each bone's segment runs to its child
// (or along its own vertices for an end bone) and its radius is how far that bone's vertices lie from it. A pose
// then clips where two capsules that are not neighbours in the skeleton overlap deeper than they already do at
// rest (an arm hanging against the side touches the torso at rest; only more than that counts). The same idea as
// the capsule "physics asset" Unreal's Physics Asset Editor and Unity's Ragdoll Wizard make from a skeleton; the
// closest points between two segments are kke/Hitboxes.h's closestSegmentPoints (Ericson 5.1.9).
namespace kke {

// One bone's capsule: from the bone's origin to tip, radius thick.
struct BodyCapsule {
    int bone = -1;            // index into ModelData::bones
    glm::vec3 tip{ 0.0f };    // the segment's far end in the bone's own space (its start is the bone's origin)
    float radius = 0.0f;      // in the bone's own space
};

// A model's capsules and which pairs of them count, measured once (measureBodyCapsules).
struct BodyCapsules {
    std::vector<BodyCapsule> capsules;
    std::vector<int> parentCapsule;   // per capsule: the capsule of its nearest measured ancestor, or -1
    std::vector<float> restDepth;     // per pair (i * n + j, i < j): the overlap at rest over the two radii, already allowed
    std::vector<unsigned char> checked; // per pair: 1 when the pair is far enough apart in the skeleton to count
    // How many capsules there are.
    size_t size() const { return capsules.size(); }
};

// One place a pose clips.
struct BodyClip {
    int a = -1, b = -1;       // bone indices
    float depth = 0.0f;       // how far past rest the capsules overlap, in model units
    float share = 0.0f;       // depth over the thinner capsule's radius (1 = right through it)
    glm::vec3 at{ 0.0f };     // the middle of the overlap, in the space the bones were given in
};

// Measures the capsules from the model's skinned meshes and its rest pose. Fingers and toes get none (they touch all the
// time), nor bones with fewer than `minVertices` vertices of their own (twist bones). Empty for a model without skin.
BodyCapsules measureBodyCapsules(const ModelData& model, int minVertices = 24);

// The places `bones` (one matrix per bone of the model, model or world space: each bone's own space into it, as
// ModelModule::boneWorld and the Clip Viewer's modelSpaceBones give) clips deeper than `minShare` of the thinner
// capsule, deepest first.
std::vector<BodyClip> findBodyClipping(const BodyCapsules& body, const std::vector<glm::mat4>& bones, float minShare = 0.25f);

// A capsule's two ends and radius in the bones' space.
void capsuleIn(const BodyCapsule& c, const std::vector<glm::mat4>& bones, glm::vec3& from, glm::vec3& to, float& radius);

} // namespace kke
