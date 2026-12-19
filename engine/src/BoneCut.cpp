// A limb cut off, drawn on a skinned body (khy/BoneCut.h, task 177).
#include "khy/BoneCut.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

namespace khy {

std::vector<bool> boneBranch(const std::vector<int>& parents, int root) {
    const int n = static_cast<int>(parents.size());
    std::vector<bool> in(parents.size(), false);
    if (root < 0 || root >= n) return in;
    for (int b = 0; b < n; ++b) {
        // Up the parent links until the root, a bone already known, or the top (at most n steps: no loops).
        int at = b;
        for (int steps = 0; at >= 0 && at < n && steps <= n; ++steps) {
            if (at == root || (at != b && in[static_cast<size_t>(at)])) {
                in[static_cast<size_t>(b)] = true;
                break;
            }
            at = parents[static_cast<size_t>(at)];
        }
    }
    return in;
}

void cutBoneWorld(const std::vector<int>& parents, std::vector<glm::mat4>& world, const std::vector<int>& cut, int keep) {
    const int n = static_cast<int>(std::min(parents.size(), world.size()));
    // Shrinking about a joint `o`: the point o stays, everything else comes to it.
    auto shrinkAbout = [](const glm::vec3& o) {
        return glm::translate(glm::mat4(1.0f), o) * glm::scale(glm::mat4(1.0f), glm::vec3(kCutShrink)) * glm::translate(glm::mat4(1.0f), -o);
    };
    if (keep >= 0 && keep < n) {
        const std::vector<bool> branch = boneBranch(parents, keep);
        const glm::mat4 s = shrinkAbout(glm::vec3(world[static_cast<size_t>(keep)][3]));
        for (int b = 0; b < n; ++b)
            if (!branch[static_cast<size_t>(b)]) world[static_cast<size_t>(b)] = s * world[static_cast<size_t>(b)];
    }
    for (int root : cut) {
        if (root < 0 || root >= n) continue;
        const std::vector<bool> branch = boneBranch(parents, root);
        const glm::mat4 s = shrinkAbout(glm::vec3(world[static_cast<size_t>(root)][3]));
        for (int b = 0; b < n; ++b)
            if (branch[static_cast<size_t>(b)]) world[static_cast<size_t>(b)] = s * world[static_cast<size_t>(b)];
    }
}

} // namespace khy
