#pragma once
// Where each copy of a kept lightmap stood when it was baked, and what it was (task 87 round 2): written beside the copies'
// ids in lightmaps/<name>.lightmap.json ("places"), so the game can lay the atlas out the same way when some copies are
// not in the scene (the unwrap needs every copy's mesh, in bake order) and still draw the ones that are, and say which
// went. A record from before has none: then a missing copy means none are drawn.

#include "khy/Lightmap.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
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

// Row 87 round 3: the atlas a bake laid out, kept beside its picture, so the game draws with it at once instead of
// unwrapping every copy again (xatlas took about 40 s, the game frozen, on the CB arena's 519 copies), and a missing
// copy needs no mesh at all. "lightmaps/level.png" -> "lightmaps/level.layout".
std::filesystem::path lightmapLayoutFile(const std::filesystem::path& picture);
// One mesh's size as the bake laid it out: a copy whose mesh has another size now (its model changed) can't use it.
struct LightmapLayoutSize {
    uint32_t vertices = 0; // input vertices (LightmapMesh::positions)
    uint32_t indices = 0;  // input indices
};
// Writes `layout`, laid out from `meshes` (in order), to `file` (binary). False when it can't be written.
bool writeLightmapLayout(const std::filesystem::path& file, const LightmapLayout& layout, const std::vector<LightmapMesh>& meshes);
// Reads it back, each mesh's input size in `sizes`: false and why for no file, another format or a damaged one.
bool readLightmapLayout(const std::filesystem::path& file, LightmapLayout& out, std::vector<LightmapLayoutSize>& sizes,
                        std::string* error = nullptr);
// Whether `mesh` is the one `size` was laid out from (same vertex and index counts).
bool layoutFits(const LightmapLayoutSize& size, const LightmapMesh& mesh);

// A copy's box in the world, for flatDressing.
struct LightmapCopyBox {
    glm::vec3 lo{ 0.0f }, hi{ 0.0f };
};
// Row 87 round 3: which copies are flat dressing (thinner than 1 cm, lying on another copy: road paint, a decal): baked,
// the paint hides the ground under it from the sky and other paint on the same spot hides it, so both came out black.
// They are left out of a bake and keep live light. Indices into `boxes`, in order.
std::vector<size_t> flatDressing(const std::vector<LightmapCopyBox>& boxes);

} // namespace khy
