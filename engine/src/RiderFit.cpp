// G669: a seated rider against the vehicle's shell (khy/RiderFit.h).
#include "khy/RiderFit.h"

#include "khy/TriangleBvh.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>

namespace khy {

namespace {

bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

} // namespace

std::string riderFitPartOf(const std::string& boneName) {
    std::string n = boneName;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (has(n, "head") || has(n, "neck") || has(n, "eye") || has(n, "jaw")) return "head";
    if (has(n, "hand") || has(n, "finger") || has(n, "thumb") || has(n, "index") || has(n, "middle") || has(n, "ring") ||
        has(n, "pinky") || has(n, "wrist"))
        return "hands";
    if (has(n, "arm") || has(n, "clavicle") || has(n, "shoulder") || has(n, "elbow")) return "arms";
    if (has(n, "foot") || has(n, "ball") || has(n, "toe") || has(n, "ankle")) return "feet";
    if (has(n, "thigh") || has(n, "calf") || has(n, "knee") || has(n, "leg") || has(n, "shin")) return "legs";
    return "body";
}

RiderFit checkRiderFit(const ModelData& vehicleBody, const glm::mat4& vehicleWorld, const ModelData& rider,
                       const glm::mat4& riderWorld, const std::vector<glm::mat4>& riderBones, float margin, int vertexStep) {
    RiderFit fit;
    std::vector<glm::vec3> corners;
    for (const ModelMesh& m : vehicleBody.meshes)
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
            for (size_t k = 0; k < 3; ++k) {
                const uint32_t at = m.indices[i + k];
                if (at >= m.vertices.size()) break;
                corners.push_back(glm::vec3(vehicleWorld * glm::vec4(m.vertices[at].position, 1.0f)));
            }
    if (corners.size() % 3) corners.resize(corners.size() - corners.size() % 3);
    TriangleBvh shell;
    shell.build(std::move(corners));
    if (shell.empty() || riderBones.size() != rider.bones.size()) return fit;

    std::vector<glm::vec3> joint(riderBones.size());
    for (size_t b = 0; b < riderBones.size(); ++b) joint[b] = glm::vec3(riderWorld * riderBones[b][3]);
    std::map<std::string, RiderFitPart> parts;
    const char* hiddenEnv = std::getenv("KHY_RIDER_FIT_HIDDEN");
    const bool countHidden = hiddenEnv && hiddenEnv[0] == '1';
    constexpr float kHiddenReach = 2.0f; // m past the point to look for the solid's far side
    // `from` (a joint) to `to` (a point it carries): past a surface of the shell by more than the margin?
    auto test = [&](const glm::vec3& from, const glm::vec3& to, int bone) {
        ++fit.pointsChecked;
        const glm::vec3 d = to - from;
        const float len = glm::length(d);
        if (len < 1e-4f) return false;
        const TriangleBvh::Hit hit = shell.intersect(from, d / len, len);
        if (!hit.hit) return false;
        const float depth = len - hit.distance;
        if (depth <= margin) return false;
        // G670 (BUILD a00c71acb: "feet 0.8 m through the floor" in 5 of 6 Synty cabs, none of it seen): a point past one
        // surface and before another along the same line is inside the body's solid (a Synty hull is solid under the
        // windows), hidden: it is through, but not counted. Past the last surface (a foot under the car, a head over
        // the roof) is out where it shows. KHY_RIDER_FIT_HIDDEN=1 counts hidden points too (the old measure).
        const glm::vec3 dir = d / len;
        if (!countHidden && shell.intersect(to + dir * 1e-3f, dir, kHiddenReach).hit) {
            ++fit.pointsHidden;
            return true;
        }
        const std::string& name = rider.bones[size_t(bone)].name;
        RiderFitPart& p = parts[riderFitPartOf(name)];
        p.part = riderFitPartOf(name);
        ++p.pointsOut;
        if (depth > p.depth) {
            p.depth = depth;
            p.at = to;
            p.bone = name;
        }
        return true;
    };
    // Each joint from the nearest joint up its chain that is still inside (its anchor; the root is where the body is
    // placed, the hips on the seat): an ankle under the floor is tested from the knee, and the sole under it from the
    // knee too, so its depth is how far under the floor it really is.
    // The hips sit on the seat: they and the bones above them (a root at the feet, under the seat) are where the test
    // starts, never tested (a root bone under the cushion would put every ray through it).
    int hips = -1;
    for (size_t b = 0; b < rider.bones.size() && hips < 0; ++b) {
        std::string n = rider.bones[b].name;
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (has(n, "pelvis") || has(n, "hips")) hips = int(b);
    }
    std::vector<bool> start(rider.bones.size(), false);
    for (int b = hips; b >= 0; b = rider.bones[size_t(b)].parent) start[size_t(b)] = true;
    std::vector<int> anchor(rider.bones.size());
    for (size_t b = 0; b < rider.bones.size(); ++b) {
        const int parent = rider.bones[b].parent;
        anchor[b] = int(b);
        if (parent < 0 || size_t(parent) >= b || start[b]) continue; // (parents come first; a file that breaks that is tested from itself)
        const int from = anchor[size_t(parent)];
        if (test(joint[size_t(from)], joint[b], int(b))) anchor[b] = from;
    }
    for (size_t b = 0; b < start.size(); ++b)
        if (start[b] && hips >= 0) anchor[b] = hips;
    // The skin: each n-th vertex from its strongest bone's joint.
    std::vector<glm::mat4> skin(riderBones.size());
    for (size_t b = 0; b < riderBones.size(); ++b) skin[b] = riderWorld * riderBones[b] * rider.bones[b].inverseBind;
    const size_t step = size_t(std::max(1, vertexStep));
    for (const ModelMesh& m : rider.meshes) {
        if (!m.skinned) continue;
        for (size_t i = 0; i < m.vertices.size(); i += step) {
            const ModelVertex& v = m.vertices[i];
            glm::vec4 p(0.0f);
            int strongest = -1;
            float most = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const float w = v.weights[k];
                const uint32_t b = v.joints[k];
                if (w <= 0.0f || b >= skin.size()) continue;
                p += w * (skin[b] * glm::vec4(v.position, 1.0f));
                if (w > most) { most = w; strongest = int(b); }
            }
            if (strongest < 0) continue;
            test(joint[size_t(anchor[size_t(strongest)])], glm::vec3(p), strongest);
        }
    }
    for (auto& [name, p] : parts) {
        fit.parts.push_back(p);
        fit.worst = std::max(fit.worst, p.depth);
    }
    std::sort(fit.parts.begin(), fit.parts.end(), [](const RiderFitPart& a, const RiderFitPart& b) { return a.depth > b.depth; });
    return fit;
}

} // namespace khy
