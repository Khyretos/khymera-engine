# khy/GeometryArena.h

Shared vertex and index buffers that meshes are copied into on the GPU (ModelModule's GPU-culled meshes: a pass binds them once and draws runs of meshes with one multi-draw call). Only the bookkeeping lives here, with no graphics API: where each part goes, the copies to record, and when a buffer grows. Copies placed but not yet recorded go to whichever buffer is there when they are; a grown buffer's old contents (what was recorded into it) are moved first, once, and the old buffer is handed back to be retired after the frame that reads it.

- `class GeometryArena`: Shared vertex and index buffers that meshes are copied into once and drawn from.
- `struct Part`: Where one mesh lives in the arena: its first vertex and its index ranges.
- `struct Copy`: One copy to the GPU: from where, to where and how many bytes.
- `struct Source`: One list to append: where it is read from and its size in bytes.
- `const Part* find(uint64_t key) const`: The part for a mesh key, or null.
- `bool place(uint64_t key, const Source& vertices, const Source& indices, const std::vector<Source>& lods)`: Places a part (its vertices and its own indices) the first time, and any level lists it has gained since. False when the sizes don't fit the formats (it is drawn from its own buffers then).
- `void forget(uint64_t key)`: A part whose model is gone: its space is not reused.
- `std::vector<Copy> takeCopies(std::vector<B>* retired)`: The copies to record now, in order (moves of grown buffers first), and the old buffers they read, to retire after this frame. Everything placed so far counts as written once they are recorded.
- `bool pending() const`: True when copies are waiting.
- `const B& vertices() const`: The vertex buffer.
- `const B& indices() const`: The index buffer.
- `uint64_t vertexBytes() const`: The bytes of vertices used.
- `uint64_t indexBytes() const`: The bytes of indices used.
- `uint64_t capacity(bool index) const`: How much the vertex or index buffer can hold, in bytes.
