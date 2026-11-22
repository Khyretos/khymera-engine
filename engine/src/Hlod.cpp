#include "kke/Hlod.h"

#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <system_error>
#include <tuple>

namespace kke {

namespace {

bool sameMaterial(const ModelMaterial& a, const ModelMaterial& b) {
    return a.name == b.name && a.albedoTexture == b.albedoTexture && a.baseColor == b.baseColor && a.alphaTest == b.alphaTest;
}

} // namespace

ModelData hlodMerge(std::span<const HlodItem> items, size_t* skipped) {
    ModelData out;
    std::vector<size_t> partOfMaterial; // out.meshes index for each out material, once made
    size_t left = 0;
    for (const HlodItem& item : items) {
        if (!item.model || item.model->isSkinned()) {
            ++left;
            continue;
        }
        const glm::mat4& m = item.transform;
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(m)));
        // Each of the model's materials, found or added in the merged model.
        std::vector<uint32_t> remap(item.model->materials.size());
        for (size_t i = 0; i < remap.size(); ++i) {
            const auto it = std::find_if(out.materials.begin(), out.materials.end(), [&](const ModelMaterial& o) { return sameMaterial(o, item.model->materials[i]); });
            if (it == out.materials.end()) {
                out.materials.push_back(item.model->materials[i]);
                partOfMaterial.push_back(size_t(-1));
                remap[i] = uint32_t(out.materials.size() - 1);
            } else {
                remap[i] = uint32_t(it - out.materials.begin());
            }
        }
        for (const ModelMesh& src : item.model->meshes) {
            if (src.skinned || src.indices.empty()) continue;
            const uint32_t material = src.material < remap.size() ? remap[src.material] : 0;
            if (out.materials.empty()) {
                out.materials.emplace_back();
                partOfMaterial.push_back(size_t(-1));
            }
            if (partOfMaterial[material] == size_t(-1)) {
                partOfMaterial[material] = out.meshes.size();
                ModelMesh part;
                part.name = out.materials[material].name.empty() ? "hlod" : "hlod " + out.materials[material].name;
                part.material = material;
                out.meshes.push_back(std::move(part));
            }
            ModelMesh& dst = out.meshes[partOfMaterial[material]];
            const uint32_t base = uint32_t(dst.vertices.size());
            for (ModelVertex v : src.vertices) {
                v.position = glm::vec3(m * glm::vec4(v.position, 1.0f));
                const glm::vec3 n = normalMatrix * v.normal;
                v.normal = glm::dot(n, n) > 0.0f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
                v.joints = glm::uvec4(0u);
                v.weights = glm::vec4(0.0f);
                dst.vertices.push_back(v);
            }
            // A mirroring transform turns the triangles inside out: flip them back.
            const bool flip = glm::determinant(glm::mat3(m)) < 0.0f;
            for (size_t i = 0; i + 2 < src.indices.size(); i += 3) {
                dst.indices.push_back(base + src.indices[i]);
                dst.indices.push_back(base + src.indices[flip ? i + 2 : i + 1]);
                dst.indices.push_back(base + src.indices[flip ? i + 1 : i + 2]);
            }
        }
    }
    if (skipped) *skipped = left;
    bool any = false;
    for (const ModelMesh& mesh : out.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            out.boundsMin = any ? glm::min(out.boundsMin, v.position) : v.position;
            out.boundsMax = any ? glm::max(out.boundsMax, v.position) : v.position;
            any = true;
        }
    return out;
}

bool averageImageColour(const std::filesystem::path& file, glm::vec3& out) {
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load(file.string().c_str(), &w, &h, &n, 4);
    if (!px) return false;
    double sum[3] = { 0, 0, 0 }, weight = 0;
    // The sRGB bytes are averaged in linear light, weighted by alpha, so a see-through edge does not darken the colour.
    auto lin = [](double c) { c /= 255.0; return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    for (size_t i = 0; i < size_t(w) * size_t(h); ++i) {
        const double a = px[i * 4 + 3] / 255.0;
        for (size_t k = 0; k < 3; ++k) sum[k] += lin(px[i * 4 + k]) * a;
        weight += a;
    }
    stbi_image_free(px);
    if (weight <= 0.0) return false;
    out = glm::vec3(float(sum[0] / weight), float(sum[1] / weight), float(sum[2] / weight));
    return true;
}

HlodResult hlodBake(std::span<const HlodItem> items, const HlodOptions& options) {
    HlodResult r;
    ModelData merged = hlodMerge(items, &r.skipped);
    r.partsBefore = merged.meshes.size();
    if (options.flatColours) {
        std::map<std::string, glm::vec3> seen;
        for (ModelMaterial& m : merged.materials) {
            if (m.albedoTexture.empty()) continue;
            auto it = seen.find(m.albedoTexture);
            if (it == seen.end()) {
                glm::vec3 avg(1.0f);
                if (!averageImageColour(m.albedoTexture, avg)) avg = glm::vec3(0.6f);
                it = seen.emplace(m.albedoTexture, avg).first;
            }
            m.baseColor *= it->second;
            m.albedoTexture.clear();
            m.albedoTextureOriginal.clear();
        }
        // Parts whose material is now the same colour become one part.
        std::vector<ModelMesh> joined;
        std::vector<ModelMaterial> mats;
        for (ModelMesh& mesh : merged.meshes) {
            const ModelMaterial& mm = merged.materials[mesh.material];
            size_t at = mats.size();
            for (size_t i = 0; i < mats.size(); ++i)
                if (mats[i].baseColor == mm.baseColor && mats[i].albedoTexture == mm.albedoTexture && mats[i].alphaTest == mm.alphaTest) at = i;
            if (at == mats.size()) {
                mats.push_back(mm);
                ModelMesh part;
                part.name = mesh.name;
                part.material = uint32_t(at);
                joined.push_back(std::move(part));
            }
            ModelMesh& dst = joined[at];
            const uint32_t base = uint32_t(dst.vertices.size());
            dst.vertices.insert(dst.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
            for (uint32_t i : mesh.indices) dst.indices.push_back(base + i);
        }
        merged.meshes = std::move(joined);
        merged.materials = std::move(mats);
    }
    r.items = items.size() - r.skipped;
    r.trianglesBefore = merged.triangleCount();
    SimplifyOptions s;
    s.maxError = options.maxError;
    s.acrossSeams = options.acrossSeams;
    s.prune = options.prune;
    r.model = merged.meshes.empty() ? std::move(merged) : simplifyModel(merged, options.ratio, s);
    r.trianglesAfter = r.model.triangleCount();
    r.partsAfter = r.model.meshes.size();
    return r;
}

bool hlodWriteObj(const ModelData& model, const std::filesystem::path& file, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::error_code ec;
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
    const std::filesystem::path mtl = std::filesystem::path(file).replace_extension(".mtl");
    std::ofstream out(file);
    std::ofstream mat(mtl);
    if (!out || !mat) return fail("cannot write " + file.string());
    out << "# HLOD stand-in made by kke::hlodBake\nmtllib " << mtl.filename().string() << "\n";
    for (size_t i = 0; i < model.materials.size(); ++i) {
        const ModelMaterial& m = model.materials[i];
        mat << "newmtl mat" << i << "\nKd " << m.baseColor.x << " " << m.baseColor.y << " " << m.baseColor.z << "\n";
        if (!m.albedoTexture.empty()) mat << "map_Kd " << m.albedoTexture << "\n";
    }
    uint32_t base = 1; // OBJ counts from 1
    for (const ModelMesh& mesh : model.meshes) {
        out << "o " << (mesh.name.empty() ? "part" : mesh.name) << "\nusemtl mat" << mesh.material << "\n";
        for (const ModelVertex& v : mesh.vertices) out << "v " << v.position.x << " " << v.position.y << " " << v.position.z << "\n";
        for (const ModelVertex& v : mesh.vertices) out << "vt " << v.uv.x << " " << (1.0f - v.uv.y) << "\n"; // OBJ's v goes up
        for (const ModelVertex& v : mesh.vertices) out << "vn " << v.normal.x << " " << v.normal.y << " " << v.normal.z << "\n";
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            out << "f";
            for (int k = 0; k < 3; ++k) out << " " << base + mesh.indices[i + size_t(k)] << "/" << base + mesh.indices[i + size_t(k)] << "/" << base + mesh.indices[i + size_t(k)];
            out << "\n";
        }
        base += uint32_t(mesh.vertices.size());
    }
    return out.good() && mat.good() ? true : fail("writing " + file.string() + " failed");
}

} // namespace kke
