#pragma once

// Layers (Kees 2026-11-26: "define the layers in the editor ... tell which layers can interact with each other ... then it
// would just be a Boolean check"). A project names up to 32 layers (game.json "collisionLayers"; bit 0 is the first) and
// lists the pairs that never touch ("layerPairsOff"). Every thing is on one or more layers, a bit mask: physics uses it
// for who collides with whom (RigidWorld::layersTouch), and any other system can test it the same way, one AND: the
// camera's see-through cuts only what is on its layers (Lighting::CameraCutout::layers), a force or a trigger can pick
// what it acts on. docs/PHYSICS.md "Collision layers".

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace khy::layers {

// The bit mask of these layer names in the project's list (unknown names are left out; none: 0).
inline uint32_t maskOf(const std::vector<std::string>& wanted, const std::vector<std::string>& all) {
    uint32_t mask = 0;
    for (const std::string& n : wanted)
        for (size_t i = 0; i < all.size() && i < 32; ++i)
            if (all[i] == n) mask |= 1u << i;
    return mask;
}

// What a thing on `on` touches when it says nothing itself: every layer, but those paired off with one of its own.
inline uint32_t touchesByDefault(uint32_t on, const std::vector<std::string>& all, const std::vector<std::pair<std::string, std::string>>& pairsOff) {
    uint32_t with = ~0u;
    for (const auto& [a, b] : pairsOff) {
        const uint32_t ma = maskOf({ a }, all), mb = maskOf({ b }, all);
        if (on & ma) with &= ~mb;
        if (on & mb) with &= ~ma;
    }
    return with;
}

// True when a pair of layers is in the list of pairs that never touch (either way round).
inline bool pairedOff(const std::string& a, const std::string& b, const std::vector<std::pair<std::string, std::string>>& pairsOff) {
    for (const auto& [x, y] : pairsOff)
        if ((x == a && y == b) || (x == b && y == a)) return true;
    return false;
}

} // namespace khy::layers
