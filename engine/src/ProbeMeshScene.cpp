#include "kke/ProbeMeshScene.h"

#include "kke/CookedFile.h"
#include "kke/ModelAsset.h"

#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace kke {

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
                            sum += glm::vec3(toLinear(p[0] / 255.0f), toLinear(p[1] / 255.0f), toLinear(p[2] / 255.0f));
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

void ProbeMeshScene::add(const ModelData& model, const glm::mat4& world) {
    for (const ModelMesh& mesh : model.meshes) {
        if (mesh.skinned || mesh.indices.size() < 3) continue;
        const ModelMaterial* mat = mesh.material < model.materials.size() ? &model.materials[mesh.material] : nullptr;
        const glm::vec3 base = mat ? mat->baseColor : glm::vec3(1.0f);
        const Image* tex = mat ? image(mat->albedoTexture) : nullptr;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const ModelVertex* v[3];
            bool ok = true;
            for (int k = 0; k < 3; ++k) {
                const uint32_t idx = mesh.indices[i + size_t(k)];
                if (idx >= mesh.vertices.size()) ok = false;
                else v[k] = &mesh.vertices[idx];
            }
            if (!ok) continue;
            for (int k = 0; k < 3; ++k) m_corners.push_back(glm::vec3(world * glm::vec4(v[k]->position, 1.0f)));
            glm::vec3 albedo = base;
            if (tex) albedo *= tex->at((v[0]->uv + v[1]->uv + v[2]->uv) / 3.0f);
            // Nothing in the world reflects all the light it gets: kept under 0.9 so bounces settle.
            m_albedo.push_back(glm::clamp(albedo, glm::vec3(0.0f), glm::vec3(0.9f)));
        }
    }
}

void ProbeMeshScene::build() { m_bvh.build(std::move(m_corners)); }

ProbeHit ProbeMeshScene::trace(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const {
    ProbeHit out;
    const TriangleBvh::Hit h = m_bvh.intersect(origin, dir, maxDistance);
    if (!h.hit) return out;
    out.hit = true;
    out.distance = h.distance;
    out.normal = h.normal;
    out.albedo = m_albedo[h.triangle];
    return out;
}

} // namespace kke
