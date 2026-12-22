#include "khy/Lightmap.h"
#include "khy/LightmapPlaces.h"

// Credit: see khy/Lightmap.h (xatlas for the unwrap; cosine-weighted hemisphere samples).

#include "khy/LightProbes.h"
#include "khy/Mesh.h"
#include "khy/ModelAsset.h"
#include "khy/SoftwareBvh.h"
#include "khy/SpotLight.h"

#include "khy/Isolation.h"
#include "khy/Uuid.h"

#include <nlohmann/json.hpp>
#include <stb_image_write.h>
#include <xatlas.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace khy {

LightmapMesh lightmapMesh(const ModelData& model, const glm::mat4& transform) {
    LightmapMesh out;
    const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(transform)));
    for (const ModelMesh& mesh : model.meshes) {
        out.partVertexStart.push_back(static_cast<uint32_t>(out.positions.size()));
        out.partIndexStart.push_back(static_cast<uint32_t>(out.indices.size()));
        if (mesh.skinned) continue; // it moves
        const uint32_t base = static_cast<uint32_t>(out.positions.size());
        for (const ModelVertex& v : mesh.vertices) {
            out.positions.push_back(glm::vec3(transform * glm::vec4(v.position, 1.0f)));
            const glm::vec3 n = normalMatrix * v.normal;
            const float len = glm::length(n);
            out.normals.push_back(len > 1e-12f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f));
        }
        for (uint32_t i : mesh.indices) out.indices.push_back(base + i);
    }
    out.partVertexStart.push_back(static_cast<uint32_t>(out.positions.size()));
    out.partIndexStart.push_back(static_cast<uint32_t>(out.indices.size()));
    return out;
}

LightmapMesh lightmapMesh(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, const glm::mat4& transform) {
    LightmapMesh out;
    const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(transform)));
    out.positions.reserve(vertices.size());
    out.normals.reserve(vertices.size());
    for (const Vertex& v : vertices) {
        out.positions.push_back(glm::vec3(transform * glm::vec4(v.position, 1.0f)));
        const glm::vec3 n = normalMatrix * v.normal;
        const float len = glm::length(n);
        out.normals.push_back(len > 1e-12f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f));
    }
    out.indices = indices;
    return out;
}

void lightmappedVertices(const std::vector<Vertex>& vertices, const LightmapLayout::Placed& placed, std::vector<Vertex>& outVertices,
                         std::vector<uint32_t>& outIndices) {
    outVertices.clear();
    outIndices = placed.indices;
    outVertices.reserve(placed.from.size());
    for (size_t v = 0; v < placed.from.size() && v < placed.uv.size(); ++v) {
        Vertex out = placed.from[v] < vertices.size() ? vertices[placed.from[v]] : Vertex{};
        out.uv = placed.uv[v];
        outVertices.push_back(out);
    }
}

LightmapLayout layoutLightmap(const std::vector<LightmapMesh>& meshes, const LightmapLayoutOptions& options) {
    LightmapLayout layout;
    if (meshes.empty()) {
        layout.error = "no meshes";
        return layout;
    }
    for (size_t m = 0; m < meshes.size(); ++m) {
        const LightmapMesh& mesh = meshes[m];
        if (mesh.indices.empty() || mesh.indices.size() % 3 != 0) {
            layout.error = "mesh " + std::to_string(m) + ": no whole triangles";
            return layout;
        }
        if (!mesh.normals.empty() && mesh.normals.size() != mesh.positions.size()) {
            layout.error = "mesh " + std::to_string(m) + ": not one normal per position";
            return layout;
        }
        for (uint32_t i : mesh.indices)
            if (i >= mesh.positions.size()) {
                layout.error = "mesh " + std::to_string(m) + ": an index past its positions";
                return layout;
            }
    }
    std::unique_ptr<xatlas::Atlas, void (*)(xatlas::Atlas*)> atlas(xatlas::Create(), xatlas::Destroy);
    for (size_t m = 0; m < meshes.size(); ++m) {
        const LightmapMesh& mesh = meshes[m];
        xatlas::MeshDecl decl;
        decl.vertexPositionData = mesh.positions.data();
        decl.vertexPositionStride = sizeof(glm::vec3);
        decl.vertexCount = static_cast<uint32_t>(mesh.positions.size());
        if (!mesh.normals.empty()) {
            decl.vertexNormalData = mesh.normals.data();
            decl.vertexNormalStride = sizeof(glm::vec3);
        }
        decl.indexData = mesh.indices.data();
        decl.indexCount = static_cast<uint32_t>(mesh.indices.size());
        decl.indexFormat = xatlas::IndexFormat::UInt32;
        const xatlas::AddMeshError added = xatlas::AddMesh(atlas.get(), decl, static_cast<uint32_t>(meshes.size()));
        if (added != xatlas::AddMeshError::Success) {
            layout.error = "mesh " + std::to_string(m) + ": " + xatlas::StringForEnum(added);
            return layout;
        }
    }
    xatlas::ChartOptions charts;
    xatlas::PackOptions pack;
    pack.texelsPerUnit = std::max(0.01f, options.texelsPerMeter);
    pack.padding = options.padding;
    pack.bilinear = true;
    pack.maxChartSize = options.maxSize;
    xatlas::Generate(atlas.get(), charts, pack);
    // One atlas only: past maxSize, pack again at the texel density that fits (xatlas scales by the side it reached).
    for (int tries = 0; tries < 4 && (atlas->width > options.maxSize || atlas->height > options.maxSize); ++tries) {
        const float side = float(std::max(atlas->width, atlas->height));
        pack.texelsPerUnit *= 0.95f * float(options.maxSize) / side;
        xatlas::PackCharts(atlas.get(), pack);
    }
    if (atlas->width == 0 || atlas->height == 0 || atlas->meshCount != meshes.size()) {
        layout.error = "xatlas made no atlas";
        return layout;
    }
    layout.width = atlas->width;
    layout.height = atlas->height;
    layout.texelsPerMeter = atlas->texelsPerUnit;
    layout.meshes.resize(meshes.size());
    for (size_t m = 0; m < meshes.size(); ++m) {
        const xatlas::Mesh& out = atlas->meshes[m];
        LightmapLayout::Placed& placed = layout.meshes[m];
        placed.from.resize(out.vertexCount);
        placed.uv.resize(out.vertexCount);
        for (uint32_t v = 0; v < out.vertexCount; ++v) {
            placed.from[v] = out.vertexArray[v].xref;
            placed.uv[v] = glm::vec2(out.vertexArray[v].uv[0] / float(layout.width), out.vertexArray[v].uv[1] / float(layout.height));
        }
        placed.indices.assign(out.indexArray, out.indexArray + out.indexCount);
    }
    return layout;
}

namespace {

// One covered texel: the point on the surface and its two facings (the shading one, and the triangle's for the bias).
struct Texel {
    glm::vec3 position{ 0.0f }, normal{ 0.0f, 1.0f, 0.0f }, face{ 0.0f, 1.0f, 0.0f };
    bool covered = false;
};

// A number in [0, 1) from (seed, texel, sample): the same for the same three on every thread.
float unitRandom(uint32_t seed, uint32_t texel, uint32_t sample) {
    uint64_t x = (uint64_t(seed) << 40) ^ (uint64_t(texel) << 12) ^ uint64_t(sample);
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return float(x >> 40) / float(1u << 24);
}

// Two directions across `n`, so (t, b, n) is a frame.
void frameOf(const glm::vec3& n, glm::vec3& t, glm::vec3& b) {
    const glm::vec3 up = std::fabs(n.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
    t = glm::normalize(glm::cross(up, n));
    b = glm::cross(n, t);
}

// Every texel a triangle covers: the texel centres inside it (a small tolerance, so shared edges leave no gap). A
// triangle too small to hold a centre gets the texel under its middle, if no other triangle took that one.
void rasterize(const std::vector<LightmapMesh>& meshes, const LightmapLayout& layout, std::vector<Texel>& texels) {
    const float w = float(layout.width), h = float(layout.height);
    std::vector<std::pair<size_t, Texel>> small;
    for (size_t m = 0; m < meshes.size() && m < layout.meshes.size(); ++m) {
        const LightmapMesh& mesh = meshes[m];
        const LightmapLayout::Placed& placed = layout.meshes[m];
        for (size_t i = 0; i + 2 < placed.indices.size(); i += 3) {
            const uint32_t o[3] = { placed.indices[i], placed.indices[i + 1], placed.indices[i + 2] };
            glm::vec2 uv[3];
            glm::vec3 p[3], n[3];
            for (int k = 0; k < 3; ++k) {
                uv[k] = placed.uv[o[k]] * glm::vec2(w, h);
                p[k] = mesh.positions[placed.from[o[k]]];
            }
            glm::vec3 face = glm::cross(p[1] - p[0], p[2] - p[0]);
            const float area = glm::length(face);
            if (area < 1e-12f) continue;
            face /= area;
            for (int k = 0; k < 3; ++k) n[k] = mesh.normals.empty() ? face : mesh.normals[placed.from[o[k]]];
            const float d = (uv[1].x - uv[0].x) * (uv[2].y - uv[0].y) - (uv[2].x - uv[0].x) * (uv[1].y - uv[0].y);
            if (std::fabs(d) < 1e-12f) continue;
            const glm::vec2 lo = glm::min(uv[0], glm::min(uv[1], uv[2])), hi = glm::max(uv[0], glm::max(uv[1], uv[2]));
            const int x0 = std::max(0, int(std::floor(lo.x))), x1 = std::min(int(layout.width) - 1, int(std::ceil(hi.x)));
            const int y0 = std::max(0, int(std::floor(lo.y))), y1 = std::min(int(layout.height) - 1, int(std::ceil(hi.y)));
            auto texelAt = [&](float b0, float b1, float b2) {
                Texel t;
                t.position = b0 * p[0] + b1 * p[1] + b2 * p[2];
                const glm::vec3 nn = b0 * n[0] + b1 * n[1] + b2 * n[2];
                const float len = glm::length(nn);
                t.normal = len > 1e-12f ? nn / len : face;
                if (glm::dot(t.normal, face) < 0.0f) t.normal = face; // a normal flipped against its triangle: trust the triangle
                t.face = face;
                t.covered = true;
                return t;
            };
            bool any = false;
            constexpr float kEdge = -1e-4f;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const glm::vec2 c(float(x) + 0.5f, float(y) + 0.5f);
                    const float b1 = ((c.x - uv[0].x) * (uv[2].y - uv[0].y) - (uv[2].x - uv[0].x) * (c.y - uv[0].y)) / d;
                    const float b2 = ((uv[1].x - uv[0].x) * (c.y - uv[0].y) - (c.x - uv[0].x) * (uv[1].y - uv[0].y)) / d;
                    const float b0 = 1.0f - b1 - b2;
                    if (b0 < kEdge || b1 < kEdge || b2 < kEdge) continue;
                    texels[size_t(y) * layout.width + size_t(x)] = texelAt(b0, b1, b2);
                    any = true;
                }
            if (!any) {
                const glm::vec2 mid = (uv[0] + uv[1] + uv[2]) / 3.0f;
                const int x = std::clamp(int(mid.x), 0, int(layout.width) - 1), y = std::clamp(int(mid.y), 0, int(layout.height) - 1);
                small.emplace_back(size_t(y) * layout.width + size_t(x), texelAt(1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f));
            }
        }
    }
    for (auto& [at, t] : small)
        if (!texels[at].covered) texels[at] = t;
}

// Everything that can be in the way: every mesh, in one BVH.
CompressedBvh sceneBvh(const std::vector<LightmapMesh>& meshes) {
    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    for (const LightmapMesh& mesh : meshes) {
        const uint32_t base = static_cast<uint32_t>(positions.size());
        positions.insert(positions.end(), mesh.positions.begin(), mesh.positions.end());
        for (uint32_t i : mesh.indices) indices.push_back(base + i);
    }
    return buildCompressedBvh(positions, indices);
}

// Runs `texel(i)` for every texel, rows in turn across threads. Each texel depends only on itself, so any split gives
// the same picture.
template <typename F> void everyTexel(uint32_t width, uint32_t height, int threadCount, const F& texel) {
    const unsigned threads = threadCount > 0 ? unsigned(threadCount) : std::max(1u, std::thread::hardware_concurrency());
    std::atomic<uint32_t> nextRow{ 0 };
    auto work = [&] {
        for (uint32_t y = nextRow++; y < height; y = nextRow++)
            for (uint32_t x = 0; x < width; ++x) texel(size_t(y) * width + x);
    };
    if (threads <= 1) {
        work();
        return;
    }
    std::vector<std::thread> pool;
    pool.reserve(threads);
    for (unsigned k = 0; k < threads; ++k) pool.emplace_back(work);
    for (std::thread& t : pool) t.join();
}

// The share of `rays` cosine-weighted directions round `t.normal` that get out within `reach` (a ray under the
// texel's own triangle counts as blocked).
float skyShare(const CompressedBvh& bvh, const Texel& t, const glm::vec3& origin, int rays, float reach, uint32_t seed, uint32_t texel) {
    constexpr float kTwoPi = 6.28318530718f;
    glm::vec3 tx, bx;
    frameOf(t.normal, tx, bx);
    int open = 0;
    for (int s = 0; s < rays; ++s) {
        const float u1 = unitRandom(seed, texel, uint32_t(2 * s)), u2 = unitRandom(seed, texel, uint32_t(2 * s + 1));
        const float r = std::sqrt(u1), phi = kTwoPi * u2;
        const glm::vec3 dir = tx * (r * std::cos(phi)) + bx * (r * std::sin(phi)) + t.normal * std::sqrt(std::max(0.0f, 1.0f - u1));
        if (glm::dot(dir, t.face) <= 0.0f) continue; // under its own triangle
        if (!compressedBvhOccluded(bvh, origin, dir, reach)) ++open;
    }
    return rays > 0 ? float(open) / float(rays) : 1.0f;
}

} // namespace

LightmapImage bakeLightmap(const std::vector<LightmapMesh>& meshes, const LightmapLayout& layout, const LightmapLights& lights,
                           const LightmapBakeOptions& options) {
    LightmapImage image;
    if (layout.width == 0 || layout.height == 0 || layout.meshes.size() != meshes.size()) return image;
    image.width = layout.width;
    image.height = layout.height;
    const size_t count = size_t(layout.width) * layout.height;
    image.texels.assign(count, glm::vec3(0.0f));
    image.covered.assign(count, 0);

    const CompressedBvh bvh = sceneBvh(meshes);

    std::vector<Texel> texels(count);
    rasterize(meshes, layout, texels);

    const glm::vec3 toSun = glm::length(lights.sunDirection) > 1e-6f ? glm::normalize(lights.sunDirection) : glm::vec3(0.0f, 1.0f, 0.0f);
    const bool sun = glm::dot(lights.sunColor, lights.sunColor) > 0.0f;
    const bool sky = options.skyRays > 0 && glm::dot(lights.skyColor, lights.skyColor) > 0.0f;
    auto bakeTexel = [&](size_t i) {
        const Texel& t = texels[i];
        if (!t.covered) return;
        image.covered[i] = 1;
        const glm::vec3 origin = t.position + t.face * options.bias;
        glm::vec3 light(0.0f);
        if (sun) {
            const float facing = glm::dot(t.normal, toSun);
            if (facing > 0.0f && glm::dot(t.face, toSun) > 0.0f && !compressedBvhOccluded(bvh, origin, toSun, 1e4f)) light += lights.sunColor * facing;
        }
        for (const LightmapLights::Point& lamp : lights.points) {
            glm::vec3 to = lamp.position - t.position;
            const float dist = glm::length(to);
            if (dist < 1e-4f || (lamp.range > 0.0f && dist >= lamp.range)) continue;
            to /= dist;
            const float facing = glm::dot(t.normal, to);
            if (facing <= 0.0f || glm::dot(t.face, to) <= 0.0f) continue;
            const float reach = glm::length(lamp.position - origin);
            if (compressedBvhOccluded(bvh, origin, (lamp.position - origin) / std::max(reach, 1e-6f), std::max(0.0f, reach - options.bias))) continue;
            light += lamp.color * (facing * lampFalloff(dist, lamp.range, lamp.inverseSquare) * spotShare(lamp.cone, -to));
        }
        // Cosine-weighted: the share of rays that get out is the share of the sky's light that arrives.
        if (sky) light += lights.skyColor * skyShare(bvh, t, origin, options.skyRays, options.skyReach, options.seed, uint32_t(i));
        image.texels[i] = light;
    };
    everyTexel(layout.width, layout.height, options.threads, bakeTexel);
    return image;
}

LightmapImage bakeLightmask(const std::vector<LightmapMesh>& meshes, const LightmapLayout& layout, const glm::vec3& sunDirection,
                            const LightmapBakeOptions& options) {
    LightmapImage image;
    if (layout.width == 0 || layout.height == 0 || layout.meshes.size() != meshes.size()) return image;
    image.width = layout.width;
    image.height = layout.height;
    const size_t count = size_t(layout.width) * layout.height;
    image.texels.assign(count, glm::vec3(0.0f));
    image.covered.assign(count, 0);
    const CompressedBvh bvh = sceneBvh(meshes);
    std::vector<Texel> texels(count);
    rasterize(meshes, layout, texels);
    const glm::vec3 toSun = glm::length(sunDirection) > 1e-6f ? glm::normalize(sunDirection) : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 sunX, sunY;
    frameOf(toSun, sunX, sunY);
    const float rim = std::tan(glm::radians(std::clamp(options.sunAngle, 0.0f, 20.0f)));
    const int sunRays = std::max(1, options.sunRays);
    constexpr float kTwoPi = 6.28318530718f;
    everyTexel(layout.width, layout.height, options.threads, [&](size_t i) {
        const Texel& t = texels[i];
        if (!t.covered) return;
        image.covered[i] = 1;
        const glm::vec3 origin = t.position + t.face * options.bias;
        float sun = 0.0f;
        if (glm::dot(t.face, toSun) > 0.0f) {
            // The sun's disc: the first ray at its middle, the rest spread over it (uniform in area), so one ray is the
            // plain shadow ray and more soften the edge as the real sun does.
            int seen = 0;
            for (int s = 0; s < sunRays; ++s) {
                glm::vec3 dir = toSun;
                if (s > 0 && rim > 0.0f) {
                    const float r = rim * std::sqrt(unitRandom(options.seed ^ 0x5u, uint32_t(i), uint32_t(2 * s)));
                    const float phi = kTwoPi * unitRandom(options.seed ^ 0x5u, uint32_t(i), uint32_t(2 * s + 1));
                    dir = glm::normalize(toSun + sunX * (r * std::cos(phi)) + sunY * (r * std::sin(phi)));
                }
                if (glm::dot(dir, t.face) > 0.0f && !compressedBvhOccluded(bvh, origin, dir, 1e4f)) ++seen;
            }
            sun = float(seen) / float(sunRays);
        }
        const float sky = skyShare(bvh, t, origin, options.skyRays, options.skyReach, options.seed, uint32_t(i));
        image.texels[i] = glm::vec3(sun, sky, 0.0f);
    });
    return image;
}

void dilateLightmap(LightmapImage& image, int passes) {
    if (image.width == 0 || image.height == 0) return;
    std::vector<uint8_t> filled = image.covered;
    // Gate 0fd09d89e: a second call started again from the covered texels alone, so it refilled the first ring and never
    // reached the next. The padding an earlier call filled holds light too.
    if (filled.size() != image.texels.size()) filled.assign(image.texels.size(), 0);
    if (image.dilated.size() == filled.size())
        for (size_t i = 0; i < filled.size(); ++i) filled[i] = uint8_t(filled[i] | image.dilated[i]);
    for (int pass = 0; pass < passes; ++pass) {
        std::vector<uint8_t> next = filled;
        std::vector<glm::vec3> texels = image.texels;
        bool grew = false;
        for (uint32_t y = 0; y < image.height; ++y)
            for (uint32_t x = 0; x < image.width; ++x) {
                const size_t i = size_t(y) * image.width + x;
                if (filled[i]) continue;
                glm::vec3 sum(0.0f);
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = int(x) + dx, ny = int(y) + dy;
                        if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= int(image.width) || ny >= int(image.height)) continue;
                        const size_t j = size_t(ny) * image.width + size_t(nx);
                        if (!filled[j]) continue;
                        sum += image.texels[j];
                        ++n;
                    }
                if (n == 0) continue;
                texels[i] = sum / float(n);
                next[i] = 1;
                grew = true;
            }
        image.texels = std::move(texels);
        filled = std::move(next);
        if (!grew) break;
    }
    image.dilated.assign(filled.size(), 0);
    for (size_t i = 0; i < filled.size(); ++i) image.dilated[i] = uint8_t(filled[i] && !(i < image.covered.size() && image.covered[i]) ? 1 : 0);
}

bool writeLightmaskPng(const LightmapImage& image, const std::filesystem::path& file) {
    if (image.width == 0 || image.height == 0 || image.texels.size() != size_t(image.width) * image.height) return false;
    auto encode = [](float v) { return static_cast<uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    std::vector<uint8_t> rgba(size_t(image.width) * image.height * 4);
    for (size_t i = 0; i < image.texels.size(); ++i) {
        rgba[i * 4 + 0] = encode(image.texels[i].r);
        rgba[i * 4 + 1] = encode(image.texels[i].g);
        rgba[i * 4 + 2] = encode(image.texels[i].b);
        rgba[i * 4 + 3] = 255;
    }
    std::error_code ec;
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
    return stbi_write_png(file.string().c_str(), int(image.width), int(image.height), 4, rgba.data(), int(image.width) * 4) != 0;
}

std::vector<LightmappedPart> lightmappedParts(const ModelData& model, const LightmapMesh& mesh, const LightmapLayout::Placed& placed) {
    std::vector<LightmappedPart> parts;
    const size_t n = model.meshes.size();
    if (mesh.partVertexStart.size() != n + 1 || mesh.partIndexStart.size() != n + 1 || placed.indices.size() != mesh.indices.size() ||
        placed.uv.size() != placed.from.size())
        return parts;
    parts.resize(n);
    for (size_t p = 0; p < n; ++p) {
        const ModelMesh& src = model.meshes[p];
        const uint32_t firstVertex = mesh.partVertexStart[p], vertexEnd = mesh.partVertexStart[p + 1];
        if (vertexEnd - firstVertex != (src.skinned ? 0u : src.vertices.size())) return {};
        LightmappedPart& out = parts[p];
        // xatlas keeps the triangles in order: this part's are its index range; its vertices are the split ones they use.
        std::vector<uint32_t> remap(placed.from.size(), ~0u);
        for (uint32_t i = mesh.partIndexStart[p]; i < mesh.partIndexStart[p + 1]; ++i) {
            const uint32_t v = placed.indices[i];
            if (v >= placed.from.size() || placed.from[v] < firstVertex || placed.from[v] >= vertexEnd) return {};
            if (remap[v] == ~0u) {
                remap[v] = static_cast<uint32_t>(out.vertices.size());
                out.vertices.push_back(src.vertices[placed.from[v] - firstVertex]);
                out.lightmapUv.push_back(placed.uv[v]);
            }
            out.indices.push_back(remap[v]);
        }
    }
    return parts;
}

bool writeLightmapHdr(const LightmapImage& image, const std::filesystem::path& file) {
    if (image.width == 0 || image.height == 0 || image.texels.size() != size_t(image.width) * image.height) return false;
    std::error_code ec;
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
    return stbi_write_hdr(file.string().c_str(), int(image.width), int(image.height), 3, &image.texels[0].x) != 0;
}

std::filesystem::path lightmapRecordFile(const std::filesystem::path& picture) {
    std::filesystem::path file = picture;
    file.replace_extension(".lightmap.json");
    return file;
}

std::string lightmapRecordJson(const LightmapRecord& record) {
    nlohmann::json j;
    j["picture"] = record.picture;
    j["scene"] = record.scene;
    j["texelsPerMeter"] = record.texelsPerMeter;
    j["maxSize"] = record.maxSize;
    j["padding"] = record.padding;
    j["copies"] = record.copies;
    return j.dump(2) + "\n";
}

std::string lightmapRecordJson(const LightmapRecord& record, const std::vector<LightmapCopyPlace>& places) {
    nlohmann::json j = nlohmann::json::parse(lightmapRecordJson(record));
    nlohmann::json list = nlohmann::json::array();
    for (const LightmapCopyPlace& p : places) {
        nlohmann::json m = nlohmann::json::array();
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) m.push_back(p.place[c][r]);
        list.push_back({ { "key", p.key }, { "model", p.model }, { "place", m } });
    }
    j["places"] = list;
    return j.dump(2) + "\n";
}

std::vector<LightmapCopyPlace> lightmapRecordPlaces(const std::string& text) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return {};
    const auto copies = j.find("copies"), places = j.find("places");
    if (copies == j.end() || places == j.end() || !copies->is_array() || !places->is_array() || copies->size() != places->size()) return {};
    std::vector<LightmapCopyPlace> out;
    for (const auto& p : *places) {
        if (!p.is_object()) return {};
        LightmapCopyPlace c;
        const auto key = p.find("key"), model = p.find("model"), place = p.find("place");
        if (key == p.end() || !key->is_string() || model == p.end() || !model->is_string() || place == p.end() || !place->is_array() ||
            place->size() != 16)
            return {};
        c.key = key->get<std::string>();
        c.model = model->get<std::string>();
        for (int k = 0; k < 16; ++k) {
            if (!(*place)[size_t(k)].is_number()) return {};
            c.place[k / 4][k % 4] = (*place)[size_t(k)].get<float>();
        }
        out.push_back(std::move(c));
    }
    return out;
}

std::filesystem::path lightmapLayoutFile(const std::filesystem::path& picture) {
    std::filesystem::path f = picture;
    f.replace_extension(".layout");
    return f;
}

namespace {
constexpr char kLayoutMagic[8] = { 'K', 'H', 'Y', 'L', 'M', 'L', 'A', 'Y' };
constexpr uint32_t kLayoutVersion = 1;
} // namespace

bool writeLightmapLayout(const std::filesystem::path& file, const LightmapLayout& layout, const std::vector<LightmapMesh>& meshes) {
    if (layout.meshes.size() != meshes.size() || !layout.error.empty()) return false;
    isolation::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    const auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), sizeof v); };
    out.write(kLayoutMagic, sizeof kLayoutMagic);
    u32(kLayoutVersion);
    u32(layout.width);
    u32(layout.height);
    out.write(reinterpret_cast<const char*>(&layout.texelsPerMeter), sizeof(float));
    u32(uint32_t(meshes.size()));
    for (size_t k = 0; k < meshes.size(); ++k) {
        const LightmapLayout::Placed& p = layout.meshes[k];
        if (p.uv.size() != p.from.size()) return false;
        u32(uint32_t(meshes[k].positions.size()));
        u32(uint32_t(meshes[k].indices.size()));
        u32(uint32_t(p.from.size()));
        u32(uint32_t(p.indices.size()));
        out.write(reinterpret_cast<const char*>(p.from.data()), std::streamsize(p.from.size() * sizeof(uint32_t)));
        out.write(reinterpret_cast<const char*>(p.uv.data()), std::streamsize(p.uv.size() * sizeof(glm::vec2)));
        out.write(reinterpret_cast<const char*>(p.indices.data()), std::streamsize(p.indices.size() * sizeof(uint32_t)));
    }
    return bool(out);
}

bool readLightmapLayout(const std::filesystem::path& file, LightmapLayout& out, std::vector<LightmapLayoutSize>& sizes, std::string* error) {
    const auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    isolation::ifstream in(file, std::ios::binary);
    if (!in) return fail("no " + file.filename().string());
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t at = 0;
    const auto take = [&](void* to, size_t n) {
        if (n > bytes.size() - at) return false;
        std::memcpy(to, bytes.data() + at, n);
        at += n;
        return true;
    };
    char magic[8] = {};
    uint32_t version = 0, count = 0;
    LightmapLayout layout;
    if (!take(magic, sizeof magic) || std::memcmp(magic, kLayoutMagic, sizeof magic) != 0) return fail("not a lightmap layout");
    if (!take(&version, 4) || version != kLayoutVersion) return fail("a layout of another version");
    if (!take(&layout.width, 4) || !take(&layout.height, 4) || !take(&layout.texelsPerMeter, 4) || !take(&count, 4))
        return fail("cut short");
    std::vector<LightmapLayoutSize> got;
    for (uint32_t k = 0; k < count; ++k) {
        LightmapLayoutSize size;
        uint32_t outVertices = 0, outIndices = 0;
        if (!take(&size.vertices, 4) || !take(&size.indices, 4) || !take(&outVertices, 4) || !take(&outIndices, 4)) return fail("cut short");
        // Each part must fit in what is left before anything is made that big (a damaged count).
        const size_t need = size_t(outVertices) * (sizeof(uint32_t) + sizeof(glm::vec2)) + size_t(outIndices) * sizeof(uint32_t);
        if (need > bytes.size() - at) return fail("cut short");
        LightmapLayout::Placed p;
        p.from.resize(outVertices);
        p.uv.resize(outVertices);
        p.indices.resize(outIndices);
        take(p.from.data(), outVertices * sizeof(uint32_t));
        take(p.uv.data(), outVertices * sizeof(glm::vec2));
        take(p.indices.data(), outIndices * sizeof(uint32_t));
        for (uint32_t f : p.from)
            if (f >= size.vertices) return fail("a vertex out of range");
        for (uint32_t i : p.indices)
            if (i >= outVertices) return fail("an index out of range");
        layout.meshes.push_back(std::move(p));
        got.push_back(size);
    }
    if (at != bytes.size()) return fail("more bytes than it says");
    out = std::move(layout);
    sizes = std::move(got);
    return true;
}

bool layoutFits(const LightmapLayoutSize& size, const LightmapMesh& mesh) {
    return size.vertices == mesh.positions.size() && size.indices == mesh.indices.size();
}

std::vector<size_t> flatDressing(const std::vector<LightmapCopyBox>& boxes) {
    constexpr float kFlat = 0.01f;   // thinner than this is paint, not a thing
    constexpr float kBelow = 0.05f;  // how far under it the top it lies on may be
    constexpr float kAbove = 0.005f; // or how far over it (paint level with the ground)
    std::vector<size_t> out;
    for (size_t i = 0; i < boxes.size(); ++i) {
        const LightmapCopyBox& a = boxes[i];
        if (a.hi.y - a.lo.y >= kFlat) continue;
        for (size_t j = 0; j < boxes.size(); ++j) {
            const LightmapCopyBox& b = boxes[j];
            if (j == i || b.hi.y < a.lo.y - kBelow || b.hi.y > a.lo.y + kAbove) continue;
            if (b.hi.x <= a.lo.x || b.lo.x >= a.hi.x || b.hi.z <= a.lo.z || b.lo.z >= a.hi.z) continue; // not under it
            out.push_back(i);
            break;
        }
    }
    return out;
}

bool parseLightmapRecord(const std::string& text, LightmapRecord& out, std::string* error) {
    const auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return fail("not a JSON object");
    LightmapRecord r;
    try { // a field of the wrong kind ("texelsPerMeter": "four") throws from value()
        r.picture = j.value("picture", std::string());
        if (r.picture.empty() || r.picture.find_first_of("/\\") != std::string::npos) return fail("\"picture\" is not a file name beside the record");
        r.scene = j.value("scene", std::string());
        r.texelsPerMeter = j.value("texelsPerMeter", r.texelsPerMeter);
        r.maxSize = j.value("maxSize", r.maxSize);
        r.padding = j.value("padding", r.padding);
        if (!(r.texelsPerMeter > 0.0f)) return fail("\"texelsPerMeter\" is not above 0");
        const auto copies = j.find("copies");
        if (copies == j.end() || !copies->is_array() || copies->empty()) return fail("no \"copies\"");
        for (const auto& c : *copies) {
            if (!c.is_string() || !Uuid::parse(c.get<std::string>())) return fail("a copy that is no id: " + c.dump());
            r.copies.push_back(c.get<std::string>());
        }
    } catch (const nlohmann::json::exception& e) {
        return fail(e.what());
    }
    out = std::move(r);
    return true;
}

std::vector<LightmapRecord> lightmapRecordsIn(const std::filesystem::path& folder, std::vector<std::string>* problems) {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (it->is_regular_file(ec) && name.size() > 14 && name.ends_with(".lightmap.json")) files.push_back(it->path());
    }
    std::sort(files.begin(), files.end());
    std::vector<LightmapRecord> out;
    for (const std::filesystem::path& f : files) {
        isolation::ifstream in(f, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        LightmapRecord r;
        std::string why;
        if (parseLightmapRecord(text, r, &why)) out.push_back(std::move(r));
        else if (problems) problems->push_back(f.filename().string() + ": " + why);
    }
    return out;
}

} // namespace khy
