// Faces cut out of a material into their own (khy/ModelFaceCut.h): a car's painted-on windows made glass.
#include "khy/ModelFaceCut.h"
#include "khy/JsonRead.h"

#include "AssetImage.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace khy {

namespace {
bool readVec2Pair(const nlohmann::json& v, glm::vec2& lo, glm::vec2& hi) {
    if (!v.is_array() || v.size() != 4) return false;
    for (const auto& n : v)
        if (!n.is_number()) return false;
    lo = glm::vec2(std::min(v[0].get<float>(), v[2].get<float>()), std::min(v[1].get<float>(), v[3].get<float>()));
    hi = glm::vec2(std::max(v[0].get<float>(), v[2].get<float>()), std::max(v[1].get<float>(), v[3].get<float>()));
    return true;
}
bool readVec3(const nlohmann::json& v, glm::vec3& out) {
    if (!v.is_array() || v.size() != 3) return false;
    for (int i = 0; i < 3; ++i) {
        if (!v[size_t(i)].is_number()) return false;
        out[i] = v[size_t(i)].get<float>();
    }
    return true;
}
bool inside(glm::vec2 p, glm::vec2 lo, glm::vec2 hi) { return p.x >= lo.x && p.y >= lo.y && p.x <= hi.x && p.y <= hi.y; }
bool inside(glm::vec3 p, glm::vec3 lo, glm::vec3 hi) {
    return p.x >= lo.x && p.y >= lo.y && p.z >= lo.z && p.x <= hi.x && p.y <= hi.y && p.z <= hi.z;
}
} // namespace

bool ModelFaceCuts::fromJson(const nlohmann::json& j, std::string* error) try {
    auto fail = [error](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (!j.is_object()) return fail("model cuts are an object: { \"model\": [ { \"from\", \"name\", \"uv\" }, ... ] }");
    std::map<std::string, std::vector<ModelFaceCut>> all;
    for (auto m = j.begin(); m != j.end(); ++m) {
        if (m.key().rfind("_doc", 0) == 0) continue; // notes for people
        if (!m->is_array()) return fail("\"" + m.key() + "\": a list of cuts");
        for (const auto& c : *m) {
            const std::string where = "\"" + m.key() + "\"";
            if (!c.is_object()) return fail(where + ": each cut is an object");
            ModelFaceCut cut;
            if (!c.contains("from") || !c["from"].is_string()) return fail(where + ": \"from\" is the material's name");
            if (!c.contains("name") || !c["name"].is_string()) return fail(where + ": \"name\" is the new material's name");
            cut.from = c["from"].get<std::string>();
            cut.name = c["name"].get<std::string>();
            if (cut.name.empty() || cut.name == cut.from) return fail(where + ": \"name\" must be new");
            if (!c.contains("uv") || !readVec2Pair(c["uv"], cut.uvMin, cut.uvMax)) return fail(where + ": \"uv\" is [u0, v0, u1, v1]");
            if (c.contains("box")) {
                const auto& b = c["box"];
                if (!b.is_array() || b.size() != 2 || !readVec3(b[0], cut.boxMin) || !readVec3(b[1], cut.boxMax))
                    return fail(where + ": \"box\" is [[x0, y0, z0], [x1, y1, z1]]");
                const glm::vec3 lo = glm::min(cut.boxMin, cut.boxMax), hi = glm::max(cut.boxMin, cut.boxMax);
                cut.boxMin = lo;
                cut.boxMax = hi;
                cut.hasBox = true;
            }
            if (c.contains("plain")) {
                if (!c["plain"].is_boolean()) return fail(where + ": \"plain\" is true or false");
                cut.plain = c["plain"].get<bool>();
            }
            all[m.key()].push_back(cut);
        }
    }
    m_all = std::move(all);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

std::vector<ModelFaceCut> ModelFaceCuts::forModel(const std::string& model) const {
    std::vector<ModelFaceCut> out;
    for (const auto& [name, cuts] : m_all) {
        const bool match = model == name || (model.size() > name.size() && model.compare(model.size() - name.size(), name.size(), name) == 0);
        if (match) out.insert(out.end(), cuts.begin(), cuts.end());
    }
    return out;
}

CutPictures::~CutPictures() {
    if (m_pixels) stbi_image_free(m_pixels);
}

std::optional<glm::vec3> CutPictures::colourAt(const std::string& file, glm::vec2 uv) {
    if (file.empty()) return std::nullopt;
    if (file != m_file) {
        if (m_pixels) stbi_image_free(m_pixels);
        int channels = 0;
        m_file = file;
        m_pixels = loadAssetImage(file, &m_width, &m_height, &channels, 4);
    }
    if (!m_pixels || m_width <= 0 || m_height <= 0) return std::nullopt;
    const glm::vec2 w = uv - glm::floor(uv); // v as the file has it: row v * height (KHY_UV_PROBE cells, 12 Dec)
    const int x = std::clamp(static_cast<int>(w.x * static_cast<float>(m_width)), 0, m_width - 1);
    const int y = std::clamp(static_cast<int>(w.y * static_cast<float>(m_height)), 0, m_height - 1);
    const unsigned char* px = m_pixels + (static_cast<size_t>(y) * static_cast<size_t>(m_width) + static_cast<size_t>(x)) * 4;
    // As the file has it: a material's base colour is in the same space as a paint colour (models.color, Lua Vec 0..1),
    // which the renderer takes as the picture's own values (cloud shot 12 Dec: linearised, an olive body drew black).
    return glm::vec3(px[0], px[1], px[2]) / 255.0f;
}

int cutFaces(ModelData& data, const ModelFaceCut& cut, CutPictures* pictures) {
    int from = -1, to = -1;
    for (size_t i = 0; i < data.materials.size(); ++i) {
        if (from < 0 && data.materials[i].name == cut.from) from = static_cast<int>(i);
        if (to < 0 && data.materials[i].name == cut.name) to = static_cast<int>(i);
    }
    if (from < 0) return 0;
    int moved = 0;
    const size_t meshCount = data.meshes.size();
    for (size_t mi = 0; mi < meshCount; ++mi) {
        ModelMesh& src = data.meshes[mi];
        // Every material of that name (a Synty pickup has the atlas twice, its painted windows in the second copy:
        // CB uv probe 9 Dec, material 3), not only the first.
        if (src.material >= data.materials.size() || data.materials[src.material].name != cut.from || !src.morphs.empty()) continue;
        std::vector<uint32_t> keep, take;
        keep.reserve(src.indices.size());
        for (size_t t = 0; t + 2 < src.indices.size(); t += 3) {
            const ModelVertex& a = src.vertices[src.indices[t]];
            const ModelVertex& b = src.vertices[src.indices[t + 1]];
            const ModelVertex& c = src.vertices[src.indices[t + 2]];
            bool hit = inside(a.uv, cut.uvMin, cut.uvMax) && inside(b.uv, cut.uvMin, cut.uvMax) && inside(c.uv, cut.uvMin, cut.uvMax);
            if (hit && cut.hasBox) hit = inside((a.position + b.position + c.position) / 3.0f, cut.boxMin, cut.boxMax);
            std::vector<uint32_t>& into = hit ? take : keep;
            into.insert(into.end(), { src.indices[t], src.indices[t + 1], src.indices[t + 2] });
        }
        if (take.empty()) continue;
        if (to < 0) {
            ModelMaterial m = data.materials[src.material];
            m.name = cut.name;
            if (cut.plain) { // one flat colour, no maps: the swatch's own (white when its picture can't be read)
                CutPictures own;
                CutPictures& fromHere = pictures ? *pictures : own;
                const auto swatch = fromHere.colourAt(m.albedoTexture, 0.5f * (cut.uvMin + cut.uvMax));
                m.baseColor = swatch ? m.baseColor * *swatch : glm::vec3(1.0f);
                m.albedoTexture.clear();
                m.normalTexture.clear();
                m.roughnessTexture.clear();
                m.metallicTexture.clear();
                m.emissiveTexture.clear();
                m.alphaTest = false;
            }
            data.materials.push_back(m);
            to = static_cast<int>(data.materials.size() - 1);
        }
        ModelMesh part;
        part.name = src.name + "/" + cut.name;
        part.foliage = src.foliage;
        part.skinned = src.skinned;
        part.material = static_cast<uint32_t>(to);
        std::unordered_map<uint32_t, uint32_t> remap;
        for (uint32_t i : take) {
            auto [it, fresh] = remap.try_emplace(i, static_cast<uint32_t>(part.vertices.size()));
            if (fresh) part.vertices.push_back(src.vertices[i]);
            part.indices.push_back(it->second);
        }
        moved += static_cast<int>(take.size() / 3);
        src.indices = std::move(keep); // (its vertices stay: unused ones cost a little memory, nothing on screen)
        data.meshes.push_back(std::move(part)); // (may move `src`: not used after this)
    }
    return moved;
}

std::vector<UvCell> probeUvCells(const ModelData& data, int cells) {
    cells = std::max(1, cells);
    std::map<std::pair<uint32_t, int>, UvCell> found;
    for (const ModelMesh& m : data.meshes) {
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const ModelVertex& a = m.vertices[m.indices[t]];
            const ModelVertex& b = m.vertices[m.indices[t + 1]];
            const ModelVertex& c = m.vertices[m.indices[t + 2]];
            const glm::vec2 mid = (a.uv + b.uv + c.uv) / 3.0f;
            const glm::vec2 wrapped = mid - glm::floor(mid);
            const int cx = std::min(cells - 1, static_cast<int>(wrapped.x * float(cells))), cy = std::min(cells - 1, static_cast<int>(wrapped.y * float(cells)));
            UvCell& cell = found[{ m.material, cy * cells + cx }];
            const glm::vec2 uvLo = glm::min(a.uv, glm::min(b.uv, c.uv)), uvHi = glm::max(a.uv, glm::max(b.uv, c.uv));
            const glm::vec3 p = (a.position + b.position + c.position) / 3.0f;
            const glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
            if (cell.faces == 0) {
                cell.material = m.material;
                cell.uvMin = uvLo; cell.uvMax = uvHi; cell.boxMin = p; cell.boxMax = p;
            } else {
                cell.uvMin = glm::min(cell.uvMin, uvLo); cell.uvMax = glm::max(cell.uvMax, uvHi);
                cell.boxMin = glm::min(cell.boxMin, p); cell.boxMax = glm::max(cell.boxMax, p);
            }
            const float len = glm::length(n);
            if (len > 0.0f) cell.normal += n / len;
            ++cell.faces;
        }
    }
    std::vector<UvCell> out;
    out.reserve(found.size());
    for (auto& [key, cell] : found) {
        if (glm::length(cell.normal) > 0.0f) cell.normal = glm::normalize(cell.normal);
        out.push_back(cell);
    }
    std::sort(out.begin(), out.end(), [](const UvCell& x, const UvCell& y) { return x.faces > y.faces; });
    return out;
}

} // namespace khy
