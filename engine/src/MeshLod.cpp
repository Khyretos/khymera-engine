#include "kke/MeshLod.h"

#include <glm/gtc/constants.hpp>
#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace kke {

namespace {

// Byte-wise comparison needs no padding inside a vertex.
static_assert(sizeof(ModelVertex) == 64, "ModelVertex must stay tightly packed for vertex welding");

size_t weldMesh(ModelMesh& m) {
    if (m.vertices.empty() || m.indices.empty()) return 0;
    const size_t before = m.vertices.size();
    std::vector<unsigned int> remap(before);
    const size_t unique = meshopt_generateVertexRemap(remap.data(), m.indices.data(), m.indices.size(), m.vertices.data(), before, sizeof(ModelVertex));
    std::vector<ModelVertex> vertices(unique);
    meshopt_remapVertexBuffer(vertices.data(), m.vertices.data(), before, sizeof(ModelVertex), remap.data());
    std::vector<uint32_t> indices(m.indices.size());
    meshopt_remapIndexBuffer(indices.data(), m.indices.data(), m.indices.size(), remap.data());
    meshopt_optimizeVertexCache(indices.data(), indices.data(), indices.size(), unique);
    meshopt_optimizeVertexFetch(vertices.data(), indices.data(), indices.size(), vertices.data(), unique, sizeof(ModelVertex));
    m.vertices = std::move(vertices);
    m.indices = std::move(indices);
    return before - unique;
}

} // namespace

size_t weldModel(ModelData& model) {
    size_t removed = 0;
    for (ModelMesh& m : model.meshes) removed += weldMesh(m);
    return removed;
}

ModelData simplifyModel(const ModelData& model, float ratio, const SimplifyOptions& options) {
    ModelData out = model;
    weldModel(out);
    ratio = std::clamp(ratio, 0.0f, 1.0f);
    for (ModelMesh& m : out.meshes) {
        const size_t triangles = m.indices.size() / 3;
        if (triangles < 64 || ratio >= 1.0f) continue;
        const size_t target = std::max<size_t>(3, static_cast<size_t>(static_cast<float>(triangles) * ratio) * 3);
        // Normals and UVs (5 floats) weigh in so seams and shading survive.
        std::vector<float> attributes(m.vertices.size() * 5);
        for (size_t v = 0; v < m.vertices.size(); ++v) {
            const ModelVertex& mv = m.vertices[v];
            float* a = &attributes[v * 5];
            a[0] = mv.normal.x;
            a[1] = mv.normal.y;
            a[2] = mv.normal.z;
            a[3] = mv.uv.x;
            a[4] = mv.uv.y;
        }
        const float w = options.attributeWeight;
        const float weights[5] = { w, w, w, w, w };
        std::vector<uint32_t> indices(m.indices.size());
        float error = 0.0f;
        unsigned int flags = 0;
        if (options.lockBorders) flags |= meshopt_SimplifyLockBorder;
        if (options.acrossSeams) flags |= meshopt_SimplifyPermissive;
        if (options.prune) flags |= meshopt_SimplifyPrune;
        const size_t count = meshopt_simplifyWithAttributes(
            indices.data(), m.indices.data(), m.indices.size(), &m.vertices[0].position.x, m.vertices.size(), sizeof(ModelVertex), attributes.data(),
            5 * sizeof(float), weights, 5, nullptr, target, options.maxError, flags, &error);
        indices.resize(count);
        // Drop the vertices nothing uses any more.
        std::vector<ModelVertex> vertices(m.vertices.size());
        const size_t kept = meshopt_optimizeVertexFetch(vertices.data(), indices.data(), indices.size(), m.vertices.data(), m.vertices.size(),
                                                        sizeof(ModelVertex));
        vertices.resize(kept);
        meshopt_optimizeVertexCache(indices.data(), indices.data(), indices.size(), kept);
        m.vertices = std::move(vertices);
        m.indices = std::move(indices);
    }
    return out;
}

std::vector<uint32_t> simplifyIndices(const ModelMesh& m, float ratio, float maxError) {
    const size_t triangles = m.indices.size() / 3;
    if (triangles < 64 || ratio >= 1.0f || m.vertices.empty()) return m.indices;
    // Indices that treat every corner at one position as one vertex (still pointing at real vertices).
    std::vector<uint32_t> shadow(m.indices.size());
    meshopt_generateShadowIndexBuffer(shadow.data(), m.indices.data(), m.indices.size(), &m.vertices[0].position.x, m.vertices.size(),
                                      sizeof(glm::vec3), sizeof(ModelVertex));
    const size_t target = std::max<size_t>(3, static_cast<size_t>(static_cast<float>(triangles) * std::clamp(ratio, 0.0f, 1.0f)) * 3);
    std::vector<uint32_t> out(shadow.size());
    float error = 0.0f;
    const size_t count = meshopt_simplify(out.data(), shadow.data(), shadow.size(), &m.vertices[0].position.x, m.vertices.size(),
                                          sizeof(ModelVertex), target, maxError, meshopt_SimplifyPermissive | meshopt_SimplifyPrune, &error);
    out.resize(count);
    return out;
}

std::vector<uint32_t> simplifyIndicesKeepSeams(const ModelMesh& m, float ratio, float maxError) {
    const size_t triangles = m.indices.size() / 3;
    if (triangles < 64 || ratio >= 1.0f || m.vertices.empty()) return m.indices;
    // Corners identical in every attribute become one vertex; corners that differ (a hard edge, a UV island) stay
    // apart: seams meshopt keeps. It simplifies a compact copy (meshopt finds seams among ALL the vertices it is
    // given, so an unused duplicate would lock its position), and the result points back at the first original corner.
    std::vector<unsigned int> remap(m.vertices.size());
    const size_t unique = meshopt_generateVertexRemap(remap.data(), m.indices.data(), m.indices.size(), m.vertices.data(), m.vertices.size(),
                                                      sizeof(ModelVertex));
    std::vector<uint32_t> first(unique, ~0u);
    for (uint32_t v = 0; v < static_cast<uint32_t>(remap.size()); ++v)
        if (remap[v] != ~0u && first[remap[v]] == ~0u) first[remap[v]] = v;
    std::vector<uint32_t> compactIndices(m.indices.size());
    for (size_t i = 0; i < compactIndices.size(); ++i) compactIndices[i] = remap[m.indices[i]];
    // Per compact vertex: position, then normal and UV, which weigh in as in simplifyModel.
    std::vector<float> positions(unique * 3), attributes(unique * 5);
    for (size_t u = 0; u < unique; ++u) {
        const ModelVertex& mv = m.vertices[first[u]];
        positions[u * 3 + 0] = mv.position.x;
        positions[u * 3 + 1] = mv.position.y;
        positions[u * 3 + 2] = mv.position.z;
        float* a = &attributes[u * 5];
        a[0] = mv.normal.x;
        a[1] = mv.normal.y;
        a[2] = mv.normal.z;
        a[3] = mv.uv.x;
        a[4] = mv.uv.y;
    }
    const float weights[5] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    const size_t target = std::max<size_t>(3, static_cast<size_t>(static_cast<float>(triangles) * std::clamp(ratio, 0.0f, 1.0f)) * 3);
    std::vector<uint32_t> out(compactIndices.size());
    float error = 0.0f;
    const size_t count = meshopt_simplifyWithAttributes(out.data(), compactIndices.data(), compactIndices.size(), positions.data(), unique,
                                                        3 * sizeof(float), attributes.data(), 5 * sizeof(float), weights, 5, nullptr, target,
                                                        maxError, 0, &error);
    out.resize(count);
    for (uint32_t& i : out) i = first[i];
    return out;
}

std::vector<uint32_t> simplifyIndicesFaceted(const ModelMesh& m, float ratio, float maxError, float* badShare, float badDegrees) {
    if (badShare) *badShare = 0.0f;
    const size_t triangles = m.indices.size() / 3;
    if (triangles < 64 || ratio >= 1.0f || m.vertices.empty()) return m.indices;
    // Corners at one position with one palette colour (UV rounded to kUvCell) are one vertex; another colour at the
    // same position stays apart, a seam meshopt never collapses across. Normals are left out on purpose: in
    // flat-shaded art every face has its own, so they would lock everything (simplifyIndicesKeepSeams' case).
    constexpr float kUvCell = 1.0f / 256.0f;
    struct Key {
        float px, py, pz;
        int32_t u, v;
    };
    std::vector<Key> keys(m.vertices.size());
    for (size_t v = 0; v < m.vertices.size(); ++v) {
        const ModelVertex& mv = m.vertices[v];
        keys[v] = { mv.position.x + 0.0f, mv.position.y + 0.0f, mv.position.z + 0.0f, static_cast<int32_t>(std::floor(mv.uv.x / kUvCell)),
                    static_cast<int32_t>(std::floor(mv.uv.y / kUvCell)) }; // + 0.0f: -0 and +0 weld
    }
    static_assert(sizeof(Key) == 20, "Key is compared byte for byte");
    std::vector<unsigned int> remap(m.vertices.size());
    const size_t unique = meshopt_generateVertexRemap(remap.data(), m.indices.data(), m.indices.size(), keys.data(), keys.size(), sizeof(Key));
    std::vector<uint32_t> compactIndices(m.indices.size());
    for (size_t i = 0; i < compactIndices.size(); ++i) compactIndices[i] = remap[m.indices[i]];
    // Every original corner of each compact vertex (one per face that met there), to pick from afterwards.
    std::vector<uint32_t> start(unique + 1, 0), corners;
    std::vector<float> positions(unique * 3);
    {
        std::vector<uint8_t> seen(m.vertices.size(), 0);
        for (uint32_t i : m.indices)
            if (!seen[i]) {
                seen[i] = 1;
                ++start[remap[i] + 1];
            }
        for (size_t u = 0; u < unique; ++u) start[u + 1] += start[u];
        corners.resize(start[unique]);
        std::vector<uint32_t> fill(start.begin(), start.end() - 1);
        std::fill(seen.begin(), seen.end(), 0);
        for (uint32_t i : m.indices)
            if (!seen[i]) {
                seen[i] = 1;
                const uint32_t u = remap[i];
                corners[fill[u]++] = i;
                positions[u * 3 + 0] = m.vertices[i].position.x;
                positions[u * 3 + 1] = m.vertices[i].position.y;
                positions[u * 3 + 2] = m.vertices[i].position.z;
            }
    }
    const size_t target = std::max<size_t>(3, static_cast<size_t>(static_cast<float>(triangles) * std::clamp(ratio, 0.0f, 1.0f)) * 3);
    std::vector<uint32_t> out(compactIndices.size());
    float error = 0.0f;
    const size_t count = meshopt_simplify(out.data(), compactIndices.data(), compactIndices.size(), positions.data(), unique, 3 * sizeof(float), target,
                                          maxError, 0, &error);
    out.resize(count);
    // Each corner of a triangle that is left takes, of the original corners at its vertex, the one whose (face's)
    // normal is closest to the triangle's own: a flat face stays flat and lit as itself, never as a neighbour.
    std::vector<uint32_t> result;
    result.reserve(out.size());
    double area = 0.0, badArea = 0.0;
    // How far each corner's normal already is from the faces it shades in the full mesh (0 for flat shading, the
    // smoothing for smooth or auto-smoothed art): a level only counts as off by what it adds on top (task 194b r2,
    // smooth-shaded Synty pieces were refused every faceted level by a flat-only measure).
    const auto angle = [](const glm::vec3& face, const glm::vec3& n) {
        const float l = glm::length(n);
        return l > 0.0f ? std::acos(std::clamp(glm::dot(face, n) / l, -1.0f, 1.0f)) : glm::pi<float>();
    };
    std::vector<float> own(m.vertices.size(), 0.0f);
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const glm::vec3& a = m.vertices[m.indices[t]].position;
        const glm::vec3 cross = glm::cross(m.vertices[m.indices[t + 1]].position - a, m.vertices[m.indices[t + 2]].position - a);
        const float len = glm::length(cross);
        if (!(len > 0.0f)) continue;
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t v = m.indices[t + k];
            own[v] = std::max(own[v], angle(cross / len, m.vertices[v].normal));
        }
    }
    const float badExtra = glm::radians(badDegrees);
    for (size_t t = 0; t + 2 < out.size(); t += 3) {
        const glm::vec3 a(positions[out[t] * 3], positions[out[t] * 3 + 1], positions[out[t] * 3 + 2]);
        const glm::vec3 b(positions[out[t + 1] * 3], positions[out[t + 1] * 3 + 1], positions[out[t + 1] * 3 + 2]);
        const glm::vec3 c(positions[out[t + 2] * 3], positions[out[t + 2] * 3 + 1], positions[out[t + 2] * 3 + 2]);
        const glm::vec3 cross = glm::cross(b - a, c - a);
        const float len = glm::length(cross);
        if (!(len > 0.0f)) continue; // a sliver with no area: nothing to draw
        const glm::vec3 face = cross / len;
        bool bad = false;
        for (int k = 0; k < 3; ++k) {
            const uint32_t u = out[t + static_cast<size_t>(k)];
            uint32_t best = corners[start[u]];
            float bestDot = -2.0f;
            for (uint32_t j = start[u]; j < start[u + 1]; ++j) {
                const glm::vec3& n = m.vertices[corners[j]].normal;
                const float d = glm::dot(face, n) / std::max(glm::length(n), 1e-12f);
                if (d > bestDot) {
                    bestDot = d;
                    best = corners[j];
                }
            }
            if (angle(face, m.vertices[best].normal) > own[best] + badExtra) bad = true;
            result.push_back(best);
        }
        area += 0.5 * static_cast<double>(len);
        if (bad) badArea += 0.5 * static_cast<double>(len);
    }
    if (badShare && area > 0.0) *badShare = static_cast<float>(badArea / area);
    return result;
}

} // namespace kke
