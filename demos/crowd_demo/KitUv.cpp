#include "KitUv.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace kke_crowd {

namespace {

// A repeat near `measured` metres that divides `span` a whole number of times.
float snapTile(float measured, float span) {
    if (!(measured > 0.0f) || span <= 0.0f) return span;
    const float n = std::max(1.0f, std::round(span / measured));
    return span / n;
}

} // namespace

ContinuousUvResult continuousUvs(kke::ModelData& model, const std::function<bool(const kke::ModelMaterial&)>& tiles, float run, float height) {
    ContinuousUvResult out;
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const kke::ModelMesh& m : model.meshes)
        for (const kke::ModelVertex& v : m.vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
    if (hi.x <= lo.x) return out;
    const float sx = run > 0.0f ? run / (hi.x - lo.x) : 1.0f; // the fit's stretch along x
    for (size_t mi = 0; mi < model.materials.size(); ++mi) {
        if (!tiles(model.materials[mi])) continue;
        // The image's scale on these surfaces in the file: metres per UV unit along each triangle edge.
        std::vector<float> perUv;
        for (const kke::ModelMesh& m : model.meshes) {
            if (m.material != mi) continue;
            for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
                for (int e = 0; e < 3; ++e) {
                    const kke::ModelVertex& a = m.vertices[m.indices[i + static_cast<size_t>(e)]];
                    const kke::ModelVertex& b = m.vertices[m.indices[i + static_cast<size_t>((e + 1) % 3)]];
                    const float duv = glm::length(b.uv - a.uv);
                    const glm::vec3 d = b.position - a.position;
                    const float dp = glm::length(glm::vec3(d.x * sx, d.y, d.z));
                    if (duv > 1e-4f && dp > 0.05f) perUv.push_back(dp / duv);
                }
        }
        if (perUv.empty()) continue;
        std::nth_element(perUv.begin(), perUv.begin() + static_cast<std::ptrdiff_t>(perUv.size() / 2), perUv.end());
        const float measured = perUv[perUv.size() / 2];
        const glm::vec2 tile(snapTile(measured, run > 0.0f ? run : hi.x - lo.x), snapTile(measured, height > 0.0f ? height : hi.y - lo.y));
        for (kke::ModelMesh& m : model.meshes) {
            if (m.material != mi) continue;
            for (kke::ModelVertex& v : m.vertices) {
                const glm::vec3 p((v.position.x - lo.x) * sx, v.position.y - lo.y, v.position.z - lo.z);
                const glm::vec3 n = glm::abs(v.normal);
                glm::vec2 uv;
                if (n.y >= n.x && n.y >= n.z) uv = { p.x / tile.x, p.z / tile.x }; // tops and undersides
                else if (n.z >= n.x) uv = { (v.normal.z >= 0.0f ? p.x : -p.x) / tile.x, p.y / tile.y }; // the wall's faces
                else uv = { (v.normal.x >= 0.0f ? -p.z : p.z) / tile.x, p.y / tile.y }; // its ends, a window's reveals
                v.uv = { uv.x, -uv.y }; // v down the image as the files have it (up the wall: the image's top)
            }
        }
        ++out.surfaces;
        out.tile = tile;
    }
    return out;
}

} // namespace kke_crowd
