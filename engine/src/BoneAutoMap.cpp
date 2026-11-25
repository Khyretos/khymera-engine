#include "kke/BoneAutoMap.h"

#include <algorithm>
#include <cmath>

namespace kke {

namespace {

// Where each bone is at rest, in the model's space.
std::vector<glm::vec3> restPositions(const ModelData& model) {
    std::vector<glm::mat4> world(model.bones.size());
    std::vector<glm::vec3> out(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) {
        const int p = model.bones[b].parent;
        world[b] = p >= 0 && size_t(p) < b ? world[size_t(p)] * model.bones[b].localRest : model.bones[b].localRest;
        out[b] = glm::vec3(world[b][3]);
    }
    return out;
}

struct Tree {
    std::vector<std::vector<int>> kids;
    std::vector<glm::vec3> pos;
    // Bones below `b` (not counting it), the deepest chain's length: how long a limb is.
    int depth(int b) const {
        int d = 0;
        for (int k : kids[size_t(b)]) d = std::max(d, 1 + depth(k));
        return d;
    }
    // The lowest and the highest point among `b` and everything below it: which way a limb or the spine goes, however high its
    // first bone starts (a thigh begins at the pelvis' own height, a clavicle above the chest).
    float lowest(int b) const {
        float y = pos[size_t(b)].y;
        for (int k : kids[size_t(b)]) y = std::min(y, lowest(k));
        return y;
    }
    float highest(int b) const {
        float y = pos[size_t(b)].y;
        for (int k : kids[size_t(b)]) y = std::max(y, highest(k));
        return y;
    }
    // The chain down from `b` (itself first), always into the child that has the longest line below it (a limb's own
    // bones, not the little end markers or fingers: the longest line goes on through the hand, the fingers come after).
    std::vector<int> chain(int b) const {
        std::vector<int> out{ b };
        while (!kids[size_t(out.back())].empty()) {
            int best = -1, bestDepth = -1;
            for (int k : kids[size_t(out.back())]) {
                const int d = depth(k);
                if (d > bestDepth) { bestDepth = d; best = k; }
            }
            out.push_back(best);
        }
        return out;
    }
};

} // namespace

int SlotMap::boneOf(const std::string& slot) const {
    for (size_t i = 0; i < slotOf.size(); ++i)
        if (slotOf[i] == slot) return static_cast<int>(i);
    return -1;
}

SlotMap autoMapHumanoid(const ModelData& model, const BoneAliases& aliases, const SlotMapOptions& options) {
    const size_t n = model.bones.size();
    SlotMap map;
    map.slotOf.assign(n, std::string());
    map.byShape.assign(n, 0);
    // 1. By name.
    for (size_t i = 0; i < n; ++i) {
        const auto alias = aliases.find(model.bones[i].name);
        const std::string c = canonicalBoneName(alias != aliases.end() ? alias->second : model.bones[i].name);
        if (!isHumanBoneName(c)) continue;
        if (c != "root" && map.boneOf(c) >= 0) continue; // one bone to a slot
        map.slotOf[i] = c;
        ++map.named;
    }
    auto have = [&](const std::string& slot) { return map.boneOf(slot) >= 0; };
    auto give = [&](int bone, const std::string& slot) {
        if (bone < 0 || have(slot) || !map.slotOf[size_t(bone)].empty()) return;
        map.slotOf[size_t(bone)] = slot;
        map.byShape[size_t(bone)] = 1;
        ++map.shaped;
    };

    // 2. By shape.
    if (!options.namesOnly && n > 0) {
        Tree t;
        t.pos = restPositions(model);
        t.kids.assign(n, {});
        for (size_t b = 0; b < n; ++b)
            if (const int p = model.bones[b].parent; p >= 0 && size_t(p) < n) t.kids[size_t(p)].push_back(static_cast<int>(b));
        glm::vec3 forward = modelForward(model);
        if (options.forward != glm::vec3(0.0f, 0.0f, 1.0f) && !have("thigh_l") && !have("upperarm_l")) forward = options.forward;
        float top = t.pos[0].y, bottom = t.pos[0].y;
        for (const glm::vec3& p : t.pos) { top = std::max(top, p.y); bottom = std::min(bottom, p.y); }
        const float tenth = std::max(1e-4f, 0.1f * (top - bottom)); // a tenth of the rig's height: "clearly below", "clearly above"
        const glm::vec3 left = glm::cross(glm::vec3(0, 1, 0), forward); // the character's left, as modelForward turns it
        auto isLeft = [&](int bone, int origin) { return glm::dot(t.pos[size_t(bone)] - t.pos[size_t(origin)], left) >= 0.0f; };

        // The pelvis: named, or the bone where the body splits three ways (two legs down, the spine up): the lowest such bone
        // whose children go two down and one up.
        int pelvis = map.boneOf("pelvis");
        if (pelvis < 0) {
            for (size_t b = 0; b < n && pelvis < 0; ++b) {
                int down = 0, up = 0;
                for (int k : t.kids[b]) {
                    if (t.lowest(k) < t.pos[b].y - tenth && t.depth(k) >= 2) ++down;
                    else if (t.highest(k) > t.pos[b].y + tenth && t.depth(k) >= 3) ++up;
                }
                if (down >= 2 && up >= 1) pelvis = static_cast<int>(b);
            }
            give(pelvis, "pelvis");
        }
        if (pelvis >= 0) {
            // Legs: the two children that go down. The longest line below each is thigh, calf, foot, ball.
            std::vector<int> legs;
            for (int k : t.kids[size_t(pelvis)])
                if (t.lowest(k) < t.pos[size_t(pelvis)].y - tenth && t.depth(k) >= 2) legs.push_back(k);
            for (int leg : legs) {
                const std::string side = isLeft(leg, pelvis) ? "_l" : "_r";
                const std::vector<std::string> slots = { "thigh", "calf", "foot", "ball" };
                const std::vector<int> c = t.chain(leg);
                for (size_t i = 0; i < c.size() && i < slots.size(); ++i) give(c[i], slots[i] + side);
            }
            // The spine: up from the pelvis through single-line bones to the one that branches (chest: neck and the two arms).
            int up = -1;
            for (int k : t.kids[size_t(pelvis)])
                if (t.highest(k) > t.pos[size_t(pelvis)].y + tenth && (up < 0 || t.depth(k) > t.depth(up))) up = k;
            std::vector<int> spine;
            int chest = -1;
            for (int cur = up; cur >= 0;) {
                spine.push_back(cur);
                std::vector<int> climbing;
                for (int k : t.kids[size_t(cur)])
                    if (t.highest(k) > t.pos[size_t(cur)].y - 0.02f * (top - bottom) && t.depth(k) >= 1) climbing.push_back(k);
                if (climbing.size() >= 3) { chest = cur; break; }
                if (climbing.empty()) break;
                int best = climbing[0];
                for (int k : climbing)
                    if (t.depth(k) > t.depth(best)) best = k;
                cur = best;
            }
            if (chest >= 0) {
                // spine_01 .. spine_0N, N at most 5, the chest the last.
                const size_t count = std::min<size_t>(spine.size(), 5);
                for (size_t i = 0; i < count; ++i) give(spine[i], "spine_0" + std::to_string(i + 1));
                // Off the chest: the highest line is the neck and head, the two outer lines are the arms.
                std::vector<int> lines;
                for (int k : t.kids[size_t(chest)])
                    if (t.depth(k) >= 1) lines.push_back(k);
                int neck = -1;
                for (int k : lines)
                    if (neck < 0 || std::abs(glm::dot(t.pos[size_t(k)] - t.pos[size_t(chest)], left)) < std::abs(glm::dot(t.pos[size_t(neck)] - t.pos[size_t(chest)], left)))
                        neck = k;
                if (neck >= 0) {
                    const std::vector<int> c = t.chain(neck);
                    // A line of three or more ends in a marker for the top of the head (Mixamo's HeadTop_End, a synthetic "end" bone): the
                    // head is the one before it. A line of two is neck and head (UAL, UE), the head the last.
                    int headAt = c.size() >= 3 ? static_cast<int>(c.size()) - 2 : static_cast<int>(c.size()) - 1;
                    headAt = std::max(headAt, 0);
                    give(c[size_t(headAt)], "head");
                    for (int i = 0; i < headAt && i < 2; ++i) give(c[size_t(i)], i == 0 ? "neck_01" : "neck_02");
                }
                for (int k : lines) {
                    if (k == neck) continue;
                    const std::string side = isLeft(k, chest) ? "_l" : "_r";
                    const std::vector<int> c = t.chain(k);
                    // clavicle, upperarm, lowerarm, hand when the line has four bones before the fingers; else without the clavicle.
                    // A hand has fingers (several children) or is the line's end: take the first bones up to it.
                    size_t handAt = c.size() - 1;
                    for (size_t i = 2; i < c.size(); ++i)
                        if (t.kids[size_t(c[i])].size() >= 2) { handAt = i; break; }
                    const bool clavicle = handAt >= 3;
                    size_t at = 0;
                    if (clavicle) give(c[at++], "clavicle" + side);
                    give(c[at++], "upperarm" + side);
                    if (at < c.size()) give(c[at++], "lowerarm" + side);
                    if (at < c.size()) give(c[at], "hand" + side);
                }
            }
        }
    }

    for (const char* core : { "pelvis", "spine_01", "head", "thigh_l", "thigh_r", "calf_l", "calf_r", "foot_l", "foot_r", "upperarm_l",
                              "upperarm_r", "lowerarm_l", "lowerarm_r", "hand_l", "hand_r" })
        if (!have(core)) map.missing.push_back(core);
    return map;
}

} // namespace kke
