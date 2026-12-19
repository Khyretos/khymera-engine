#pragma once

// Shared vertex and index buffers that meshes are copied into on the GPU (ModelModule's GPU-culled meshes: a pass
// binds them once and draws runs of meshes with one multi-draw call). Only the bookkeeping lives here, with no
// graphics API: where each part goes, the copies to record, and when a buffer grows. Copies placed but not yet
// recorded go to whichever buffer is there when they are; a grown buffer's old contents (what was recorded into
// it) are moved first, once, and the old buffer is handed back to be retired after the frame that reads it.
//
//   B   a buffer the arena owns (ModelModule: std::shared_ptr<rhi::Buffer>)
//   Src what a copy reads from (ModelModule: VkBuffer); srcOf(B) turns an old arena buffer into one

#include <algorithm>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {

// Shared vertex and index buffers that meshes are copied into once and drawn from.
template <class B, class Src>
class GeometryArena {
// Where one mesh lives in the arena: its first vertex and its index ranges.
public:
    struct Part {
        uint32_t vertexBase = 0;        // in vertices
        uint32_t fullFirst = 0;         // the part's own indices: first index
        std::vector<uint32_t> lodFirst; // each level-of-detail list: first index
    };
    // One copy to the GPU: from where, to where and how many bytes.
    struct Copy {
        Src src;
        bool index = false; // into the index buffer (else the vertex buffer)
        uint64_t to = 0;    // bytes
        uint64_t bytes = 0;
    };
    // One list to append: where it is read from and its size in bytes.
    struct Source {
        Src src;
        uint64_t bytes = 0;
    };
    using Make = std::function<B(uint64_t bytes, bool index)>;
    using SrcOf = std::function<Src(const B&)>;

    GeometryArena(Make make, SrcOf srcOf, uint32_t vertexStride, uint64_t minBytes = uint64_t(4) << 20)
        : m_make(std::move(make)), m_srcOf(std::move(srcOf)), m_stride(vertexStride), m_min(minBytes) {}

    // The part for a mesh key, or null.
    const Part* find(uint64_t key) const {
        const auto it = m_parts.find(key);
        return it == m_parts.end() ? nullptr : &it->second;
    }
    // Places a part (its vertices and its own indices) the first time, and any level lists it has gained since.
    // False when the sizes don't fit the formats (it is drawn from its own buffers then).
    bool place(uint64_t key, const Source& vertices, const Source& indices, const std::vector<Source>& lods) {
        auto it = m_parts.find(key);
        const bool have = it != m_parts.end();
        if (have && it->second.lodFirst.size() >= lods.size()) return true;
        uint64_t vertexBytes = have ? 0 : vertices.bytes, indexBytes = have ? 0 : indices.bytes;
        for (size_t i = have ? it->second.lodFirst.size() : 0; i < lods.size(); ++i) indexBytes += lods[i].bytes;
        if (vertexBytes % m_stride != 0 || indexBytes % sizeof(uint32_t) != 0) return false;
        for (const Source& l : lods)
            if (l.bytes % sizeof(uint32_t) != 0) return false;
        grow(m_vertices, false, vertexBytes);
        grow(m_indices, true, indexBytes);
        Part& p = have ? it->second : m_parts[key];
        if (!have) {
            p.vertexBase = static_cast<uint32_t>(m_vertices.used / m_stride);
            add(m_vertices, false, vertices);
            p.fullFirst = static_cast<uint32_t>(m_indices.used / sizeof(uint32_t));
            add(m_indices, true, indices);
        }
        for (size_t i = p.lodFirst.size(); i < lods.size(); ++i) {
            p.lodFirst.push_back(static_cast<uint32_t>(m_indices.used / sizeof(uint32_t)));
            add(m_indices, true, lods[i]);
        }
        return true;
    }
    // A part whose model is gone: its space is not reused.
    void forget(uint64_t key) { m_parts.erase(key); }

    // The copies to record now, in order (moves of grown buffers first), and the old buffers they read, to retire
    // after this frame. Everything placed so far counts as written once they are recorded.
    std::vector<Copy> takeCopies(std::vector<B>* retired) {
        std::vector<Copy> out;
        out.reserve(m_moves.size() + m_copies.size());
        out.insert(out.end(), m_moves.begin(), m_moves.end());
        out.insert(out.end(), m_copies.begin(), m_copies.end());
        m_moves.clear();
        m_copies.clear();
        if (retired) {
            for (B& b : m_old) retired->push_back(std::move(b));
        }
        m_old.clear();
        m_vertices.written = m_vertices.used;
        m_indices.written = m_indices.used;
        m_vertices.moving = m_indices.moving = false;
        return out;
    }
    // True when copies are waiting.
    bool pending() const { return !m_moves.empty() || !m_copies.empty(); }

    // The vertex buffer.
    const B& vertices() const { return m_vertices.buffer; }
    // The index buffer.
    const B& indices() const { return m_indices.buffer; }
    // The bytes of vertices used.
    uint64_t vertexBytes() const { return m_vertices.used; }
    // The bytes of indices used.
    uint64_t indexBytes() const { return m_indices.used; }
    // How much the vertex or index buffer can hold, in bytes.
    uint64_t capacity(bool index) const { return index ? m_indices.capacity : m_vertices.capacity; }

private:
    // One GPU buffer (vertices or indices): its size, the bytes taken, and the bytes recorded into it.
    struct Store {
        B buffer{};
        uint64_t capacity = 0, used = 0, written = 0;
        bool moving = false; // a move of its old contents is still to be recorded
    };
    // A bigger buffer (1.5x what is needed, at least the minimum) when `more` bytes don't fit; what was recorded moves over.
    void grow(Store& s, bool index, uint64_t more) {
        if (s.used + more <= s.capacity) return;
        const uint64_t size = std::max<uint64_t>((s.used + more) * 3 / 2, m_min);
        B bigger = m_make(size, index);
        if (s.capacity > 0) {
            // Only what was recorded into the old one moves, and only from the first buffer of this frame's growths
            // (a second growth's buffer has nothing recorded in it yet).
            if (s.written > 0 && !std::exchange(s.moving, true)) m_moves.push_back({ m_srcOf(s.buffer), index, 0, s.written });
            m_old.push_back(std::move(s.buffer));
        }
        s.buffer = std::move(bigger);
        s.capacity = size;
    }
    // Takes `from`'s bytes at the end: a copy to record.
    void add(Store& s, bool index, const Source& from) {
        if (from.bytes > 0) m_copies.push_back({ from.src, index, s.used, from.bytes });
        s.used += from.bytes;
    }

    Make m_make;
    SrcOf m_srcOf;
    uint32_t m_stride;
    uint64_t m_min;
    Store m_vertices, m_indices;
    std::unordered_map<uint64_t, Part> m_parts;
    std::vector<Copy> m_moves, m_copies;
    std::vector<B> m_old;
};

} // namespace khy
