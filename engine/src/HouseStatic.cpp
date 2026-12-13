#include "khy/HouseStatic.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <map>

namespace khy::housestatic {

namespace {

// A flat colour for each kind of material (Material::like).
glm::vec3 colourOf(const std::string& like) {
    if (like == "brick") return { 0.55f, 0.27f, 0.20f };
    if (like == "concrete") return { 0.62f, 0.62f, 0.60f };
    if (like == "wood") return { 0.55f, 0.40f, 0.25f };
    if (like == "glass") return { 0.55f, 0.72f, 0.82f };
    if (like == "metal") return { 0.48f, 0.50f, 0.54f };
    if (like == "soft") return { 0.78f, 0.76f, 0.68f };
    return { 0.6f, 0.6f, 0.6f };
}

} // namespace

ModelData model(const housekit::House& house, const Options& options) {
    ModelData out;
    std::map<std::string, size_t> meshOf; // material kind -> mesh index
    // Which faces to leave out: a face of a box whose middle lies inside another box (a wall's face on a floor slab, two layers touching)
    // is hidden. Checked against the boxes with a small grid-free test (the house has a few hundred to a thousand pieces).
    struct Box { glm::vec3 c, half; glm::mat3 axes; };
    std::vector<Box> boxes;
    boxes.reserve(house.pieces.size());
    for (const housekit::Piece& p : house.pieces) boxes.push_back({ p.pos, p.size * 0.5f, glm::mat3_cast(p.rot) });
    auto inside = [&](const glm::vec3& point, size_t skip) {
        for (size_t i = 0; i < boxes.size(); ++i) {
            if (i == skip) continue;
            const glm::vec3 d = glm::transpose(boxes[i].axes) * (point - boxes[i].c);
            if (std::abs(d.x) < boxes[i].half.x - 1e-3f && std::abs(d.y) < boxes[i].half.y - 1e-3f && std::abs(d.z) < boxes[i].half.z - 1e-3f) return true;
        }
        return false;
    };
    for (size_t i = 0; i < house.pieces.size(); ++i) {
        const housekit::Piece& p = house.pieces[i];
        const auto mat = house.materials.find(p.material);
        const std::string like = mat != house.materials.end() ? mat->second.like : std::string("other");
        auto it = meshOf.find(like);
        if (it == meshOf.end()) {
            ModelMaterial m;
            m.name = like;
            m.baseColor = colourOf(like);
            m.roughness = like == "glass" ? 0.1f : 0.85f;
            out.materials.push_back(m);
            ModelMesh mesh;
            mesh.name = like;
            mesh.material = static_cast<uint32_t>(out.materials.size() - 1);
            out.meshes.push_back(std::move(mesh));
            it = meshOf.emplace(like, out.meshes.size() - 1).first;
        }
        ModelMesh& mesh = out.meshes[it->second];
        const glm::mat3 axes = boxes[i].axes;
        const glm::vec3 half = boxes[i].half;
        for (int face = 0; face < 6; ++face) { // +x -x +y -y +z -z
            const int axis = face / 2;
            const float sign = (face & 1) ? -1.0f : 1.0f;
            const glm::vec3 normal = axes[axis] * sign;
            if (options.dropHidden && inside(p.pos + normal * (half[axis] + 0.02f), i)) continue;
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            const glm::vec3 centre = p.pos + normal * half[axis];
            const glm::vec3 du = axes[u] * half[u], dv = axes[v] * half[v];
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
            const glm::vec3 corners[4] = { centre - du - dv, centre + du - dv, centre + du + dv, centre - du + dv };
            for (int k = 0; k < 4; ++k) {
                ModelVertex vert;
                vert.position = corners[k];
                vert.normal = normal;
                vert.uv = { (k == 1 || k == 2) ? 1.0f : 0.0f, (k >= 2) ? 1.0f : 0.0f };
                mesh.vertices.push_back(vert);
            }
            // Wound so the face looks outward.
            const bool flip = glm::dot(glm::cross(du, dv), normal) < 0.0f;
            const uint32_t order[6] = { 0, 1, 2, 0, 2, 3 };
            for (int k = 0; k < 6; ++k) mesh.indices.push_back(base + order[flip ? 5 - k : k]);
        }
    }
    bool first = true;
    for (const ModelMesh& mesh : out.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            out.boundsMin = first ? v.position : glm::min(out.boundsMin, v.position);
            out.boundsMax = first ? v.position : glm::max(out.boundsMax, v.position);
            first = false;
        }
    return out;
}

HlodResult bake(const housekit::House& house, const Options& options, const glm::vec3& pos, float yaw) {
    const ModelData m = model(house, options);
    // The house kit's frame to the town's: turned about the vertical like khy::streetplan (local (x, z) -> (x cos + z sin, -x sin + z cos)).
    const glm::mat4 at = glm::translate(glm::mat4(1.0f), pos) * glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0, 1, 0));
    const HlodItem item{ &m, at };
    HlodOptions o;
    o.ratio = std::clamp(options.ratio, 0.01f, 1.0f);
    o.flatColours = false;
    if (options.ratio >= 1.0f) { // no simplification: merge only
        HlodResult r;
        std::vector<HlodItem> items{ item };
        r.model = hlodMerge(items, nullptr);
        r.items = 1;
        r.trianglesBefore = r.trianglesAfter = r.model.triangleCount();
        r.partsBefore = r.partsAfter = r.model.meshes.size();
        return r;
    }
    return hlodBake(std::span<const HlodItem>(&item, 1), o);
}

} // namespace khy::housestatic
