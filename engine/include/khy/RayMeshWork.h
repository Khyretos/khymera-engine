#pragma once
#include <cstdint>

namespace khy {

// The buffers a mesh's ray geometry is made from, as the ray scene last used them (or finds them now).
struct RayMeshBuffers {
    uint64_t vertices = 0, indices = 0;               // where the card reads them (addresses)
    uint32_t vertexCapacity = 0, indexCapacity = 0;   // how much of them the geometry spans
    uint64_t version = 0;                             // changes with every upload
    uint64_t indexVersion = 0;                        // changes when the triangles' corner numbers do
};

// What has to be done to a mesh's ray geometry before this frame's rays.
enum class RayMeshWork {
    None,   // nothing changed
    Update, // corners moved: the structure is updated
    Build,  // other corner numbers in the same buffers (a wall lost pieces): built again in place
    Remake, // other buffers: a new geometry
};

// An update may only move corners: Vulkan wants the corner numbers as they were at the last build, and what a card does with
// others is up to its driver. Buffers are told apart by address and size. The objects that hold them don't do: memory
// that was freed is handed out again, so a new buffer can stand where an old one did.
constexpr RayMeshWork rayMeshWork(const RayMeshBuffers& had, const RayMeshBuffers& has) {
    if (had.vertices != has.vertices || had.indices != has.indices || had.vertexCapacity != has.vertexCapacity || had.indexCapacity != has.indexCapacity)
        return RayMeshWork::Remake;
    if (had.indexVersion != has.indexVersion) return RayMeshWork::Build;
    return had.version != has.version ? RayMeshWork::Update : RayMeshWork::None;
}

} // namespace khy
