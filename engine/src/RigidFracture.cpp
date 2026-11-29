// Credit: see khy/RigidFracture.h.
#include "khy/RigidFracture.h"
#include "khy/FractureModes.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <unordered_map>
#include <utility>

namespace khy {

namespace {

// The face of a tet opposite corner i, wound so its normal faces away from corner i.
std::array<uint32_t, 3> faceOf(const std::array<uint32_t, 4>& t, int i, const std::vector<glm::vec3>& v) {
    static constexpr int kFace[4][3] = { { 1, 2, 3 }, { 0, 3, 2 }, { 0, 1, 3 }, { 0, 2, 1 } };
    std::array<uint32_t, 3> f = { t[size_t(kFace[i][0])], t[size_t(kFace[i][1])], t[size_t(kFace[i][2])] };
    const glm::vec3 n = glm::cross(v[f[1]] - v[f[0]], v[f[2]] - v[f[0]]);
    if (glm::dot(n, v[f[0]] - v[t[size_t(i)]]) < 0.0f) std::swap(f[1], f[2]);
    return f;
}

uint64_t faceKey(std::array<uint32_t, 3> f) {
    std::sort(f.begin(), f.end());
    // 21 bits each: up to two million vertices.
    return (uint64_t(f[0]) << 42) | (uint64_t(f[1]) << 21) | uint64_t(f[2]);
}

} // namespace

RigidFracture makeRigidFracture(const TetMeshData& mesh, const std::vector<uint32_t>& chunkOfTet, float strength, float shrink) {
    RigidFracture out;
    if (mesh.tets.empty() || chunkOfTet.size() != mesh.tets.size()) return out;
    // Pieces renumbered 0..n-1 in order of their first appearance by id.
    std::map<uint32_t, uint32_t> number;
    for (uint32_t c : chunkOfTet) number.emplace(c, 0u);
    uint32_t next = 0;
    for (auto& [id, n] : number) n = next++;
    out.chunks.resize(number.size());
    std::vector<uint32_t> piece(chunkOfTet.size());
    for (size_t t = 0; t < chunkOfTet.size(); ++t) piece[t] = number[chunkOfTet[t]];

    // Volume, centre and corner points per piece.
    const std::vector<glm::vec3>& v = mesh.vertices;
    std::vector<std::vector<uint32_t>> corners(out.chunks.size());
    std::vector<glm::vec3> weighted(out.chunks.size(), glm::vec3(0.0f));
    for (size_t t = 0; t < mesh.tets.size(); ++t) {
        const std::array<uint32_t, 4>& q = mesh.tets[t];
        const float vol = std::fabs(glm::dot(v[q[1]] - v[q[0]], glm::cross(v[q[2]] - v[q[0]], v[q[3]] - v[q[0]]))) / 6.0f;
        RigidFracture::Chunk& c = out.chunks[piece[t]];
        c.volume += vol;
        weighted[piece[t]] += vol * (v[q[0]] + v[q[1]] + v[q[2]] + v[q[3]]) * 0.25f;
        for (uint32_t i : q) corners[piece[t]].push_back(i);
    }
    for (size_t c = 0; c < out.chunks.size(); ++c) {
        RigidFracture::Chunk& ch = out.chunks[c];
        ch.centre = ch.volume > 0.0f ? weighted[c] / ch.volume : glm::vec3(0.0f);
        std::sort(corners[c].begin(), corners[c].end());
        corners[c].erase(std::unique(corners[c].begin(), corners[c].end()), corners[c].end());
        for (uint32_t i : corners[c]) {
            const glm::vec3 d = v[i] - ch.centre;
            const float len = glm::length(d);
            ch.hull.push_back(len > shrink * 2.0f ? ch.centre + d * (1.0f - shrink / len) : v[i]);
        }
    }

    // Faces shared by tets of two pieces: the crack faces and the bonds.
    std::unordered_map<uint64_t, std::pair<uint32_t, int>> open; // face -> (tet, corner opposite)
    open.reserve(mesh.tets.size() * 2);
    std::map<std::pair<uint32_t, uint32_t>, size_t> bondOf;
    for (uint32_t t = 0; t < mesh.tets.size(); ++t)
        for (int i = 0; i < 4; ++i) {
            const std::array<uint32_t, 3> f = faceOf(mesh.tets[t], i, v);
            const uint64_t key = faceKey(f);
            auto it = open.find(key);
            if (it == open.end()) {
                open.emplace(key, std::make_pair(t, i));
                continue;
            }
            const uint32_t other = it->second.first;
            open.erase(it);
            const uint32_t pa = piece[t], pb = piece[other];
            if (pa == pb) continue;
            // Wound out of piece pa (this tet); reversed, out of piece pb.
            const std::array<uint32_t, 3> fo = { f[0], f[2], f[1] };
            for (uint32_t k : f) out.chunks[pa].crackFaces.push_back(v[k]);
            out.chunks[pa].crackFaceNeighbour.push_back(pb);
            for (uint32_t k : fo) out.chunks[pb].crackFaces.push_back(v[k]);
            out.chunks[pb].crackFaceNeighbour.push_back(pa);
            const float area = 0.5f * glm::length(glm::cross(v[f[1]] - v[f[0]], v[f[2]] - v[f[0]]));
            const glm::vec3 mid = (v[f[0]] + v[f[1]] + v[f[2]]) / 3.0f;
            const std::pair<uint32_t, uint32_t> key2 = std::minmax(pa, pb);
            auto [b, made] = bondOf.emplace(key2, out.bonds.size());
            if (made) {
                RigidFracture::Bond bond;
                bond.a = key2.first;
                bond.b = key2.second;
                out.bonds.push_back(bond);
            }
            RigidFracture::Bond& bond = out.bonds[b->second];
            bond.centre = (bond.centre * bond.area + mid * area) / std::max(bond.area + area, 1e-12f);
            bond.area += area;
            // Out of pa: towards b when pa is a (area-weighted, made unit below).
            bond.normal += (pa == bond.a ? 1.0f : -1.0f) * glm::cross(v[f[1]] - v[f[0]], v[f[2]] - v[f[0]]);
        }
    for (RigidFracture::Bond& b : out.bonds) {
        const float len = glm::length(b.normal);
        b.normal = len > 1e-12f ? b.normal / len : glm::vec3(0.0f);
    }
    // What is left open is the outside, in the tets' order (the same on every machine).
    std::vector<std::pair<uint32_t, int>> outside;
    outside.reserve(open.size());
    for (const auto& [key, at] : open) outside.push_back(at);
    std::sort(outside.begin(), outside.end());
    for (const auto& [t, i] : outside)
        for (uint32_t k : faceOf(mesh.tets[t], i, v)) out.chunks[piece[t]].outerFaces.push_back(v[k]);
    // Bonds in a fixed order (by their pieces), the same on every machine.
    std::sort(out.bonds.begin(), out.bonds.end(), [](const RigidFracture::Bond& x, const RigidFracture::Bond& y) {
        return x.a != y.a ? x.a < y.a : x.b < y.b;
    });
    out.bondsOfChunk.assign(out.chunks.size(), {});
    for (uint32_t i = 0; i < out.bonds.size(); ++i) {
        out.bondsOfChunk[out.bonds[i].a].push_back(i);
        out.bondsOfChunk[out.bonds[i].b].push_back(i);
    }
    // Pieces that barely touch (a sliver of a face) are held as if by a
    // quarter of a typical bond, so a tap doesn't snap them.
    if (!out.bonds.empty()) {
        std::vector<float> areas;
        areas.reserve(out.bonds.size());
        for (const RigidFracture::Bond& b : out.bonds) areas.push_back(b.area);
        std::nth_element(areas.begin(), areas.begin() + std::ptrdiff_t(areas.size() / 2), areas.end());
        out.minBondArea = 0.25f * areas[areas.size() / 2];
    }
    out.setStrength(strength);
    return out;
}

uint32_t RigidFracture::partOf(uint32_t chunk) const {
    // A piece cut out of another (later, where it was hit) is its parent's: walk up to one the structure came with.
    for (size_t guard = 0; chunk < chunks.size() && guard < chunks.size(); ++guard) {
        if (chunk < partOfChunk.size()) return partOfChunk[chunk];
        if (chunks[chunk].parent >= chunk) break;
        chunk = chunks[chunk].parent;
    }
    return UINT32_MAX;
}

size_t RigidFracture::brokenCount() const {
    return size_t(std::count_if(bonds.begin(), bonds.end(), [](const Bond& b) { return b.broken(); }));
}

void RigidFracture::setStrength(float strength) {
    for (Bond& b : bonds) b.health = std::max(strength, 1e-6f);
}

size_t RigidFracture::damage(const glm::vec3& point, float impulse, float radius, const std::vector<uint32_t>& only) {
    if (!(impulse > 0.0f) || !(radius > 0.0f)) return 0;
    std::vector<uint8_t> in;
    if (!only.empty()) {
        in.assign(chunks.size(), 0);
        for (uint32_t c : only)
            if (c < chunks.size()) in[c] = 1;
    }
    size_t broke = 0;
    if (!modes.empty() && modes[0].size() == chunks.size()) {
        // Fracture modes: the bonds across the faults this hit opens take it, the more the more the fault opens
        // there (khy/FractureModes.h), wherever they are; the bonds round the hit take it as without modes too
        // (the faults are where the object as a whole gives, the hit still chips what it hits).
        const std::vector<float> jump = fractureModeJumps(*this, point, radius);
        for (size_t k = 0; k < bonds.size(); ++k) {
            Bond& b = bonds[k];
            if (b.broken() || (!in.empty() && (!in[b.a] || !in[b.b]))) continue;
            const float d = glm::length(b.centre - point);
            const float near = d < radius ? std::min(1.0f, 2.0f * (1.0f - d / radius)) : 0.0f;
            const float share = std::max(near, jump[k] >= 0.1f ? jump[k] : 0.0f);
            if (share <= 0.0f) continue;
            b.health -= impulse * share / std::max({ b.area, minBondArea, 1e-6f });
            if (b.broken()) ++broke;
        }
        return broke;
    }
    // Steel (Material::bend) bends at one cross-section, the one nearest the hit, not at every one round it: a piece
    // freed between two bends dropped and folded both its neighbours the wrong way (cloud test, task 27).
    auto bends = [&](const Bond& b) {
        auto of = [&](uint32_t c) { return chunks[c].material < materials.size() ? materials[chunks[c].material].bend : 0.0f; };
        return of(b.a) > 0.0f && of(b.b) > 0.0f;
    };
    size_t nearestBend = bonds.size();
    float nearest = radius;
    for (size_t k = 0; k < bonds.size(); ++k) {
        const Bond& b = bonds[k];
        if (b.broken() || (!in.empty() && (!in[b.a] || !in[b.b])) || !bends(b)) continue;
        if (const float d = glm::length(b.centre - point); d < nearest) {
            nearest = d;
            nearestBend = k;
        }
    }
    for (size_t k = 0; k < bonds.size(); ++k) {
        Bond& b = bonds[k];
        if (b.broken() || (!in.empty() && (!in[b.a] || !in[b.b]))) continue;
        if (k != nearestBend && bends(b)) continue;
        const float d = glm::length(b.centre - point);
        if (d >= radius) continue;
        // Blast's min/max radius: all of it within the inner half, then down to nothing at `radius`.
        const float falloff = std::min(1.0f, 2.0f * (1.0f - d / radius));
        b.health -= impulse * falloff / std::max({ b.area, minBondArea, 1e-6f });
        if (b.broken()) ++broke;
    }
    return broke;
}

bool RigidFracture::breakBond(uint32_t a, uint32_t b) {
    if (a > b) std::swap(a, b);
    if (a >= bondsOfChunk.size()) return false;
    for (uint32_t i : bondsOfChunk[a]) {
        Bond& bond = bonds[i];
        if (bond.a == a && bond.b == b && !bond.broken()) {
            bond.health = 0.0f;
            return true;
        }
    }
    return false;
}

std::vector<std::vector<uint32_t>> RigidFracture::islands(const std::vector<uint32_t>& list) const {
    std::vector<uint32_t> sorted = list;
    std::sort(sorted.begin(), sorted.end());
    std::vector<int> group(chunks.size(), -2); // -2: not in the list, -1: not visited
    for (uint32_t c : sorted)
        if (c < chunks.size()) group[c] = -1;
    std::vector<std::vector<uint32_t>> out;
    std::vector<uint32_t> stack;
    for (uint32_t start : sorted) {
        if (start >= chunks.size() || group[start] != -1) continue;
        const int id = int(out.size());
        out.emplace_back();
        stack.assign(1, start);
        group[start] = id;
        while (!stack.empty()) {
            const uint32_t c = stack.back();
            stack.pop_back();
            out.back().push_back(c);
            for (uint32_t bi : bondsOfChunk[c]) {
                const Bond& b = bonds[bi];
                if (b.broken()) continue;
                const uint32_t o = b.a == c ? b.b : b.a;
                if (group[o] == -1) {
                    group[o] = id;
                    stack.push_back(o);
                }
            }
        }
        std::sort(out.back().begin(), out.back().end());
    }
    return out;
}

glm::vec3 RigidFracture::centreOf(const std::vector<uint32_t>& list) const {
    glm::vec3 sum(0.0f);
    float vol = 0.0f;
    for (uint32_t c : list) {
        sum += chunks[c].centre * chunks[c].volume;
        vol += chunks[c].volume;
    }
    return vol > 0.0f ? sum / vol : glm::vec3(0.0f);
}

float RigidFracture::volumeOf(const std::vector<uint32_t>& list) const {
    float vol = 0.0f;
    for (uint32_t c : list) vol += chunks[c].volume;
    return vol;
}

} // namespace khy
