# khy/RayMeshWork.h

The buffers a mesh's ray geometry is made from, as the ray scene last used them (or finds them now).

- `struct RayMeshBuffers`: The buffers a mesh's ray geometry is made from, as the ray scene last used them (or finds them now).
- `enum class RayMeshWork`: What has to be done to a mesh's ray geometry before this frame's rays.
- `constexpr RayMeshWork rayMeshWork(const RayMeshBuffers& had, const RayMeshBuffers& has)`: An update may only move corners: Vulkan wants the corner numbers as they were at the last build, and what a card does with others is up to its driver. Buffers are told apart by address and size. The objects that hold them don't do: memory that was freed is handed out again, so a new buffer can stand where an old one did.
