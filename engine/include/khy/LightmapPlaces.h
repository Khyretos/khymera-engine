#pragma once
// Where each copy of a kept lightmap stood when it was baked, and what it was (task 87 round 2): written beside the copies'
// ids in lightmaps/<name>.lightmap.json ("places"), so the game can lay the atlas out the same way when some copies are
// not in the scene (the unwrap needs every copy's mesh, in bake order) and still draw the ones that are, and say which
// went. A record from before has none: then a missing copy means none are drawn.

#include "khy/Lightmap.h"

#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy {

// One copy of a kept lightmap, as it was baked.
struct LightmapCopyPlace {
    std::string key;           // its key in its script or the editor ("town.lua#12", "editor#3"): named when it is missing
    std::string model;         // its model file, as the engine loaded it: loaded again to lay out a missing copy
    glm::mat4 place{ 1.0f };   // where it stood (its world matrix)
};
// The record as JSON, with one place per copy (in the copies' order) after the copies.
std::string lightmapRecordJson(const LightmapRecord& record, const std::vector<LightmapCopyPlace>& places);
// The places in a record's text: one per copy, or none (a record from before, or one whose places don't match its copies).
std::vector<LightmapCopyPlace> lightmapRecordPlaces(const std::string& text);

} // namespace khy
