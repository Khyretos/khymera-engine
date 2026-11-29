#include "khy/ProbeMeshScene.h"

#include "khy/CookedFile.h"
#include "khy/ModelAsset.h"

#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace khy {

namespace {

float toLinear(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

constexpr int kMaxSide = 128; // textures are box-filtered down to this: the bake wants a surface's colour, not its detail

} // namespace

glm::vec3 ProbeMeshScene::Image::at(glm::vec2 uv) const {
    if (width <= 0 || height <= 0) return glm::vec3(1.0f);
    uv -= glm::floor(uv); // repeat
    const int x = std::clamp(int(uv.x * float(width)), 0, width - 1), y = std::clamp(int(uv.y * float(height)), 0, height - 1);
    return linear[size_t(y) * size_t(width) + size_t(x)];
}

const ProbeMeshScene::Image* ProbeMeshScene::image(const std::string& path) {
    if (path.empty()) return nullptr;
    auto found = m_images.find(path);
    if (found != m_images.end()) return found->second.get();
    std::unique_ptr<Image> img;
    std::vector<uint8_t> bytes;
    if (cooked::readAssetFile(path, bytes, nullptr)) {
        int w = 0, h = 0, channels = 0;
        if (uint8_t* px = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &channels, 4)) {
            // Box-filter down to at most kMaxSide on the longer side.
            const int step = std::max(1, (std::max(w, h) + kMaxSide - 1) / kMaxSide);
            img = std::make_unique<Image>();
            img->width = std::max(1, w / step);
            img->height = std::max(1, h / step);
            img->linear.resize(size_t(img->width) * size_t(img->height));
            for (int y = 0; y < img->height; ++y)
                for (int x = 0; x < img->width; ++x) {
                    glm::vec3 sum(0.0f);
                    int count = 0;
                    for (int sy = y * step; sy < std::min(h, (y + 1) * step); ++sy)
                        for (int sx = x * step; sx < std::min(w, (x + 1) * step); ++sx) {
                            const uint8_t* p = px + (size_t(sy) * size_t(w) + size_t(sx)) * 4;
                            sum += glm::vec3(toLinear(static_cast<float>(p[0]) / 255.0f), toLinear(static_cast<float>(p[1]) / 255.0f), toLinear(static_cast<float>(p[2]) / 255.0f));
                            ++count;
                        }
                    img->linear[size_t(y) * size_t(img->width) + size_t(x)] = count ? sum / float(count) : glm::vec3(1.0f);
                }
            stbi_image_free(px);
        }
    }
    const Image* out = img.get();
    m_images[path] = std::move(img);
    return out;
}

namespace {

// What a model's materials say that the bake reads (colours, glow, their maps), as one number.
uint64_t materialSignature(const ModelData& data) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](const void* p, size_t n) {
        const auto* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    for (const ModelMaterial& m : data.materials) {
        mix(&m.baseColor, sizeof m.baseColor);
        mix(&m.emissive, sizeof m.emissive);
        mix(m.albedoTexture.data(), m.albedoTexture.size());
        mix(m.emissiveTexture.data(), m.emissiveTexture.size());
    }
    return h;
}

} // namespace

std::shared_ptr<const ProbeMeshScene::Model> ProbeMeshScene::model(const ModelData& data) {
    const uint64_t materials = materialSignature(data);
    if (auto found = m_models.find(&data); found != m_models.end() && found->second->materials == materials) return found->second;
    auto out = std::make_shared<Model>();
    out->materials = materials;
    const bool glows = std::any_of(data.materials.begin(), data.materials.end(), [](const ModelMaterial& m) { return m.emissive != glm::vec3(0.0f); });
    std::vector<glm::vec3> corners;
    bool any = false;
    for (const ModelMesh& mesh : data.meshes) {
        if (mesh.skinned || mesh.indices.size() < 3) continue;
        const ModelMaterial* mat = mesh.material < data.materials.size() ? &data.materials[mesh.material] : nullptr;
        const glm::vec3 base = mat ? mat->baseColor : glm::vec3(1.0f);
        const Image* tex = mat ? image(mat->albedoTexture) : nullptr;
        const glm::vec3 glow = mat ? glm::max(mat->emissive, glm::vec3(0.0f)) : glm::vec3(0.0f);
        const Image* glowTex = glow != glm::vec3(0.0f) ? image(mat->emissiveTexture) : nullptr;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const ModelVertex* v[3];
            bool ok = true;
            for (int k = 0; k < 3; ++k) {
                const uint32_t idx = mesh.indices[i + size_t(k)];
                if (idx >= mesh.vertices.size()) ok = false;
                else v[k] = &mesh.vertices[idx];
            }
            if (!ok) continue;
            for (int k = 0; k < 3; ++k) {
                corners.push_back(v[k]->position);
                out->lo = any ? glm::min(out->lo, v[k]->position) : v[k]->position;
                out->hi = any ? glm::max(out->hi, v[k]->position) : v[k]->position;
                any = true;
            }
            glm::vec3 albedo = base;
            if (tex) albedo *= tex->at((v[0]->uv + v[1]->uv + v[2]->uv) / 3.0f);
            // Nothing in the world reflects all the light it gets: kept under 0.9 so bounces settle.
            out->albedo.push_back(glm::clamp(albedo, glm::vec3(0.0f), glm::vec3(0.9f)));
            if (glows) {
                glm::vec3 e = glow;
                if (glowTex) e *= glowTex->at((v[0]->uv + v[1]->uv + v[2]->uv) / 3.0f);
                out->emissive.push_back(e);
            }
        }
    }
    out->bvh.build(std::move(corners));
    m_models[&data] = out; // replaces one made before its materials changed
    return out;
}

void ProbeMeshScene::reuse(const ProbeMeshScene& other) {
    for (const auto& [data, m] : other.m_models) m_models.emplace(data, m);
}

void ProbeMeshScene::add(const ModelData& data, const glm::mat4& world) {
    const std::shared_ptr<const Model> m = model(data);
    if (m->bvh.empty()) return;
    Instance inst;
    inst.model = m.get();
    inst.toModel = glm::inverse(world);
    inst.normalToWorld = glm::transpose(glm::mat3(inst.toModel));
    for (int c = 0; c < 8; ++c) {
        const glm::vec3 corner((c & 1) ? m->hi.x : m->lo.x, (c & 2) ? m->hi.y : m->lo.y, (c & 4) ? m->hi.z : m->lo.z);
        const glm::vec3 w = glm::vec3(world * glm::vec4(corner, 1.0f));
        inst.lo = c ? glm::min(inst.lo, w) : w;
        inst.hi = c ? glm::max(inst.hi, w) : w;
    }
    m_placedTriangles += m->bvh.triangles();
    m_instances.push_back(inst);
}

size_t ProbeMeshScene::storedTriangles() const {
    size_t n = 0;
    for (const auto& [data, m] : m_models) n += m->bvh.triangles();
    return n;
}

// Halves on the longest axis of the copies' centres, down to two a leaf; a node's children side by side.
void ProbeMeshScene::buildNode(uint32_t at, uint32_t first, uint32_t count) {
    Node nd;
    nd.lo = m_instances[m_order[first]].lo;
    nd.hi = m_instances[m_order[first]].hi;
    glm::vec3 clo(1e30f), chi(-1e30f);
    for (uint32_t i = first; i < first + count; ++i) {
        const Instance& in = m_instances[m_order[i]];
        nd.lo = glm::min(nd.lo, in.lo);
        nd.hi = glm::max(nd.hi, in.hi);
        const glm::vec3 c = (in.lo + in.hi) * 0.5f;
        clo = glm::min(clo, c);
        chi = glm::max(chi, c);
    }
    if (count <= 2) {
        nd.first = first;
        nd.count = count;
        m_nodes[at] = nd;
        return;
    }
    const glm::vec3 ext = chi - clo;
    const int axis = ext.x > ext.y && ext.x > ext.z ? 0 : (ext.y > ext.z ? 1 : 2);
    const uint32_t half = count / 2;
    std::nth_element(m_order.begin() + first, m_order.begin() + first + half, m_order.begin() + first + count, [&](uint32_t a, uint32_t b) {
        return m_instances[a].lo[axis] + m_instances[a].hi[axis] < m_instances[b].lo[axis] + m_instances[b].hi[axis];
    });
    nd.first = static_cast<uint32_t>(m_nodes.size());
    nd.count = 0;
    m_nodes[at] = nd;
    m_nodes.emplace_back();
    m_nodes.emplace_back();
    buildNode(nd.first, first, half);
    buildNode(nd.first + 1, first + half, count - half);
}

void ProbeMeshScene::build() {
    m_nodes.clear();
    m_order.resize(m_instances.size());
    for (uint32_t i = 0; i < m_order.size(); ++i) m_order[i] = i;
    if (!m_instances.empty()) {
        m_nodes.reserve(m_instances.size() * 2);
        m_nodes.emplace_back();
        buildNode(0, 0, static_cast<uint32_t>(m_instances.size()));
    }
}

ProbeHit ProbeMeshScene::trace(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const {
    ProbeHit out;
    if (m_nodes.empty()) return out;
    const glm::vec3 inv(1.0f / (std::abs(dir.x) > 1e-12f ? dir.x : 1e-12f), 1.0f / (std::abs(dir.y) > 1e-12f ? dir.y : 1e-12f),
                        1.0f / (std::abs(dir.z) > 1e-12f ? dir.z : 1e-12f));
    float tMax = maxDistance;
    auto boxHit = [&](const glm::vec3& lo, const glm::vec3& hi) {
        const glm::vec3 t0 = (lo - origin) * inv, t1 = (hi - origin) * inv;
        const glm::vec3 tn = glm::min(t0, t1), tf = glm::max(t0, t1);
        return std::max(std::max(tn.x, tn.y), std::max(tn.z, 0.0f)) <= std::min(std::min(tf.x, tf.y), std::min(tf.z, tMax));
    };
    uint32_t stack[96];
    int top = 0;
    stack[top++] = 0;
    while (top > 0) {
        const Node& nd = m_nodes[stack[--top]];
        if (!boxHit(nd.lo, nd.hi)) continue;
        if (nd.count == 0) {
            if (top + 2 > 96) continue; // deeper than any real level
            stack[top++] = nd.first;
            stack[top++] = nd.first + 1;
            continue;
        }
        for (uint32_t i = nd.first; i < nd.first + nd.count; ++i) {
            const Instance& in = m_instances[m_order[i]];
            if (!boxHit(in.lo, in.hi)) continue;
            // In the model's own space the same t: the direction is carried over unnormalised.
            const glm::vec3 o = glm::vec3(in.toModel * glm::vec4(origin, 1.0f)), d = glm::mat3(in.toModel) * dir;
            const TriangleBvh::Hit h = in.model->bvh.intersect(o, d, tMax);
            if (!h.hit || h.distance >= tMax) continue;
            tMax = h.distance;
            out.hit = true;
            out.distance = h.distance;
            glm::vec3 n = in.normalToWorld * h.normal;
            const float len = glm::length(n);
            n = len > 0.0f ? n / len : glm::vec3(0.0f, 1.0f, 0.0f);
            out.normal = glm::dot(n, dir) > 0.0f ? -n : n;
            out.albedo = in.model->albedo[h.triangle];
            // A glowing triangle gives its light off its front (the side its winding faces; a mirroring
            // placement keeps h.front right, as the model's own space has the winding).
            out.emissive = h.front && !in.model->emissive.empty() ? in.model->emissive[h.triangle] : glm::vec3(0.0f);
        }
    }
    return out;
}

} // namespace khy
