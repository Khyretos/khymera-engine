#include "khy/Isolation.h"
#include "khy/Hlod.h"
#include "AssetImage.h"

#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <system_error>
#include <tuple>

namespace khy {

namespace {

bool sameMaterial(const ModelMaterial& a, const ModelMaterial& b) {
    return a.name == b.name && a.albedoTexture == b.albedoTexture && a.baseColor == b.baseColor && a.alphaTest == b.alphaTest;
}

float srgbToLin(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }
uint8_t linToSrgb8(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    return uint8_t(std::clamp(s * 255.0f + 0.5f, 0.0f, 255.0f));
}

// Gives every opaque material's texture a cell of one atlas and moves those parts into one part. See HlodOptions::atlas.
void bakeAtlas(ModelData& model, int cellPx, HlodImage& image) {
    cellPx = std::clamp(cellPx, 8, 512);
    struct Cell {
        std::string texture;
        glm::vec3 colour{1.0f};
    };
    std::vector<Cell> cells;
    std::vector<int> cellOfMaterial(model.materials.size(), -1);
    for (const ModelMesh& mesh : model.meshes) {
        if (mesh.material >= model.materials.size() || cellOfMaterial[mesh.material] >= 0) continue;
        const ModelMaterial& m = model.materials[mesh.material];
        if (m.alphaTest) continue;
        int at = -1;
        for (size_t i = 0; i < cells.size(); ++i)
            if (cells[i].texture == m.albedoTexture && cells[i].colour == m.baseColor) at = int(i);
        if (at < 0) {
            cells.push_back({ m.albedoTexture, m.baseColor });
            at = int(cells.size()) - 1;
        }
        cellOfMaterial[mesh.material] = at;
    }
    if (cells.empty()) return;
    const int cols = int(std::ceil(std::sqrt(double(cells.size())))), rows = (int(cells.size()) + cols - 1) / cols;
    image.width = cols * cellPx;
    image.height = rows * cellPx;
    image.rgba.assign(size_t(image.width) * size_t(image.height) * 4, 255);
    for (size_t c = 0; c < cells.size(); ++c) {
        const int ox = int(c) % cols * cellPx, oy = int(c) / cols * cellPx;
        int w = 0, h = 0, n = 0;
        stbi_uc* src = cells[c].texture.empty() ? nullptr : loadAssetImage(cells[c].texture, &w, &h, &n, 4);
        for (int y = 0; y < cellPx; ++y)
            for (int x = 0; x < cellPx; ++x) {
                glm::vec3 lin = glm::vec3(1.0f);
                if (src) { // the average of the source pixels this one covers
                    const int x0 = x * w / cellPx, x1 = std::max(x0 + 1, (x + 1) * w / cellPx), y0 = y * h / cellPx, y1 = std::max(y0 + 1, (y + 1) * h / cellPx);
                    glm::vec3 sum(0.0f);
                    int count = 0;
                    for (int sy = y0; sy < std::min(y1, h); ++sy)
                        for (int sx = x0; sx < std::min(x1, w); ++sx) {
                            const stbi_uc* p = src + (size_t(sy) * size_t(w) + size_t(sx)) * 4;
                            sum += glm::vec3(srgbToLin(float(p[0]) / 255.0f), srgbToLin(float(p[1]) / 255.0f), srgbToLin(float(p[2]) / 255.0f));
                            ++count;
                        }
                    if (count) lin = sum / float(count);
                }
                lin *= cells[c].colour;
                uint8_t* px = &image.rgba[(size_t(oy + y) * size_t(image.width) + size_t(ox + x)) * 4];
                px[0] = linToSrgb8(lin.x);
                px[1] = linToSrgb8(lin.y);
                px[2] = linToSrgb8(lin.z);
                px[3] = 255;
            }
        if (src) stbi_image_free(src);
    }
    // One part for every atlased material, its UVs moved into the cells.
    ModelMesh atlasPart;
    atlasPart.name = "hlod_atlas";
    std::vector<ModelMesh> keep;
    const float inset = 0.5f; // pixels kept off a cell's edge so neighbours do not bleed in
    for (ModelMesh& mesh : model.meshes) {
        const int cell = mesh.material < cellOfMaterial.size() ? cellOfMaterial[mesh.material] : -1;
        if (cell < 0) {
            keep.push_back(std::move(mesh));
            continue;
        }
        const float u0 = (float(cell % cols * cellPx) + inset) / float(image.width), v0 = (float(cell / cols * cellPx) + inset) / float(image.height);
        const float du = (float(cellPx) - 2.0f * inset) / float(image.width), dv = (float(cellPx) - 2.0f * inset) / float(image.height);
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            ModelVertex v[3] = { mesh.vertices[mesh.indices[i]], mesh.vertices[mesh.indices[i + 1]], mesh.vertices[mesh.indices[i + 2]] };
            const glm::vec2 centroid = (v[0].uv + v[1].uv + v[2].uv) / 3.0f;
            const glm::vec2 tile = glm::floor(centroid);
            bool inside = !cells[size_t(cell)].texture.empty();
            for (const ModelVertex& x : v)
                if (x.uv.x < tile.x - 0.02f || x.uv.x > tile.x + 1.02f || x.uv.y < tile.y - 0.02f || x.uv.y > tile.y + 1.02f) inside = false;
            for (ModelVertex& x : v) {
                const glm::vec2 local = inside ? glm::clamp(x.uv - tile, 0.0f, 1.0f) : glm::vec2(0.5f); // a triangle across tiles gets the cell's middle
                x.uv = glm::vec2(u0 + local.x * du, v0 + local.y * dv);
                atlasPart.indices.push_back(uint32_t(atlasPart.vertices.size()));
                atlasPart.vertices.push_back(x);
            }
        }
    }
    // The materials left: the ones the kept parts use, then the atlas one.
    std::vector<ModelMaterial> mats;
    std::vector<int> remap(model.materials.size(), -1);
    for (ModelMesh& mesh : keep) {
        if (remap[mesh.material] < 0) {
            remap[mesh.material] = int(mats.size());
            mats.push_back(model.materials[mesh.material]);
        }
        mesh.material = uint32_t(remap[mesh.material]);
    }
    ModelMaterial am;
    am.name = "hlod_atlas";
    am.albedoTexture = "@atlas";
    atlasPart.material = uint32_t(mats.size());
    mats.push_back(am);
    keep.push_back(std::move(atlasPart));
    model.meshes = std::move(keep);
    model.materials = std::move(mats);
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
    stbi_uc* px = loadAssetImage(file.string(), &w, &h, &n, 4);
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

namespace {

// A texture read once for flatColours: its pixels (sRGB RGBA8) and its average colour (linear).
struct FlatPicture {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    glm::vec3 average{ 0.6f }; // a picture that does not load: mid grey, as before
};

// The texel a UV falls on (wrapping), linear colour; the convention of khy::bakeImpostor's reads (v = 0 is row 0).
glm::vec3 texelAt(const FlatPicture& p, glm::vec2 uv) {
    if (p.w <= 0 || p.h <= 0) return p.average;
    uv -= glm::floor(uv);
    const int x = std::min(p.w - 1, int(uv.x * float(p.w))), y = std::min(p.h - 1, int(uv.y * float(p.h)));
    const uint8_t* px = &p.rgba[(size_t(y) * size_t(p.w) + size_t(x)) * 4];
    return { srgbToLin(float(px[0]) / 255.0f), srgbToLin(float(px[1]) / 255.0f), srgbToLin(float(px[2]) / 255.0f) };
}

// HlodOptions::flatColours: every texture becomes plain colours (per triangle with texelColours), and the triangles of the
// same colour (and cut-out setting) become one part.
void flattenColours(ModelData& merged, const HlodOptions& options) {
    std::map<std::string, FlatPicture> pictures;
    auto picture = [&](const std::string& file) -> const FlatPicture& {
        auto it = pictures.find(file);
        if (it != pictures.end()) return it->second;
        FlatPicture p;
        glm::vec3 avg(1.0f);
        if (averageImageColour(file, avg)) p.average = avg;
        if (options.texelColours) {
            int n = 0;
            if (stbi_uc* px = loadAssetImage(file, &p.w, &p.h, &n, 4)) {
                p.rgba.assign(px, px + size_t(p.w) * size_t(p.h) * 4);
                stbi_image_free(px);
            } else {
                p.w = p.h = 0;
            }
        }
        return pictures.emplace(file, std::move(p)).first->second;
    };
    const float levels = float(std::clamp(options.colourLevels, 2, 255));
    // Each triangle's colour, and its key: the rounded sRGB colour and the source material's cut-out setting.
    struct Tri {
        size_t mesh, first;
        glm::vec3 colour;
        uint32_t source; // material it came from
    };
    using Key = std::tuple<int, int, int, float>;
    std::vector<Tri> tris;
    std::map<Key, size_t> count;
    std::vector<Key> keyOf;
    auto keyFor = [&](const glm::vec3& lin, float alphaTest) {
        auto q = [&](float c) { return int(std::lround(float(linToSrgb8(c)) / 255.0f * (levels - 1.0f))); };
        return Key{ q(lin.x), q(lin.y), q(lin.z), alphaTest };
    };
    for (size_t mi = 0; mi < merged.meshes.size(); ++mi) {
        const ModelMesh& mesh = merged.meshes[mi];
        const uint32_t src = mesh.material < merged.materials.size() ? mesh.material : 0;
        const ModelMaterial* mat = merged.materials.empty() ? nullptr : &merged.materials[src];
        const glm::vec3 base = mat ? mat->baseColor : glm::vec3(1.0f);
        const FlatPicture* pic = mat && !mat->albedoTexture.empty() ? &picture(mat->albedoTexture) : nullptr;
        for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            if (mesh.indices[t] >= mesh.vertices.size() || mesh.indices[t + 1] >= mesh.vertices.size() || mesh.indices[t + 2] >= mesh.vertices.size())
                continue; // a broken triangle: left out
            glm::vec3 c = base;
            if (pic) {
                const glm::vec2 uv[3] = { mesh.vertices[mesh.indices[t]].uv, mesh.vertices[mesh.indices[t + 1]].uv, mesh.vertices[mesh.indices[t + 2]].uv };
                const glm::vec2 lo = glm::min(uv[0], glm::min(uv[1], uv[2])), hi = glm::max(uv[0], glm::max(uv[1], uv[2]));
                const bool spans = hi.x - lo.x > 0.5f || hi.y - lo.y > 0.5f;
                c *= (options.texelColours && !spans) ? texelAt(*pic, (uv[0] + uv[1] + uv[2]) / 3.0f) : pic->average;
            }
            tris.push_back({ mi, t, c, src });
            const Key k = keyFor(c, mat && mat->alphaTest ? 1.0f : 0.0f);
            keyOf.push_back(k);
            ++count[k];
        }
    }
    // At most maxColours parts: the most used colours are kept, each other one goes to the nearest kept (same cut-out first).
    std::vector<std::pair<size_t, Key>> byUse;
    byUse.reserve(count.size());
    for (const auto& [k, n] : count) byUse.push_back({ n, k });
    std::stable_sort(byUse.begin(), byUse.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    const size_t keep = size_t(std::max(1, options.maxColours));
    std::map<Key, Key> target;
    for (size_t i = 0; i < byUse.size(); ++i) {
        const Key& k = byUse[i].second;
        if (i < keep) {
            target[k] = k;
            continue;
        }
        float best = 1e30f;
        Key to = byUse.front().second;
        for (size_t j = 0; j < std::min(keep, byUse.size()); ++j) {
            const Key& o = byUse[j].second;
            const float dr = float(std::get<0>(o) - std::get<0>(k)), dg = float(std::get<1>(o) - std::get<1>(k)), db = float(std::get<2>(o) - std::get<2>(k));
            const float d = dr * dr + dg * dg + db * db + (std::get<3>(o) == std::get<3>(k) ? 0.0f : 1e6f);
            if (d < best) {
                best = d;
                to = o;
            }
        }
        target[k] = to;
    }
    // One part per kept colour: its material is the first source material's, with the mean colour of its triangles and no texture.
    std::vector<ModelMesh> joined;
    std::vector<ModelMaterial> mats;
    std::vector<glm::vec3> sums;
    std::vector<size_t> counts;
    std::map<Key, size_t> partOf;
    std::vector<std::map<uint64_t, uint32_t>> shared; // per part: (source part, source vertex) -> its vertex, so the parts stay welded for the simplifier
    for (size_t i = 0; i < tris.size(); ++i) {
        const Tri& tr = tris[i];
        const Key k = target[keyOf[i]];
        auto it = partOf.find(k);
        if (it == partOf.end()) {
            ModelMaterial m = merged.materials.empty() ? ModelMaterial{} : merged.materials[tr.source];
            m.albedoTexture.clear();
            m.albedoTextureOriginal.clear();
            mats.push_back(std::move(m));
            ModelMesh part;
            part.name = merged.meshes[tr.mesh].name;
            part.material = uint32_t(mats.size() - 1);
            joined.push_back(std::move(part));
            sums.push_back(glm::vec3(0.0f));
            counts.push_back(0);
            shared.emplace_back();
            it = partOf.emplace(k, joined.size() - 1).first;
        }
        ModelMesh& dst = joined[it->second];
        const ModelMesh& from = merged.meshes[tr.mesh];
        for (int c = 0; c < 3; ++c) {
            const uint32_t src = from.indices[tr.first + size_t(c)];
            const uint64_t id = (uint64_t(tr.mesh) << 32) | src;
            auto [v, made] = shared[it->second].try_emplace(id, uint32_t(dst.vertices.size()));
            if (made) dst.vertices.push_back(from.vertices[src]);
            dst.indices.push_back(v->second);
        }
        sums[it->second] += tr.colour;
        ++counts[it->second];
    }
    for (size_t p = 0; p < mats.size(); ++p) mats[p].baseColor = counts[p] ? sums[p] / float(counts[p]) : mats[p].baseColor;
    merged.meshes = std::move(joined);
    merged.materials = std::move(mats);
}

} // namespace

HlodResult hlodBake(std::span<const HlodItem> items, const HlodOptions& options) {
    HlodResult r;
    ModelData merged = hlodMerge(items, &r.skipped);
    r.partsBefore = merged.meshes.size();
    if (options.flatColours) flattenColours(merged, options);
    r.items = items.size() - r.skipped;
    r.trianglesBefore = merged.triangleCount();
    SimplifyOptions s;
    s.maxError = options.maxError;
    s.acrossSeams = options.acrossSeams;
    s.prune = options.prune;
    r.model = merged.meshes.empty() ? std::move(merged) : simplifyModel(merged, options.ratio, s);
    if (options.atlas && !options.flatColours && !r.model.meshes.empty()) bakeAtlas(r.model, options.atlasCell, r.atlas);
    r.trianglesAfter = r.model.triangleCount();
    r.partsAfter = r.model.meshes.size();
    return r;
}

bool hlodWriteAtlas(HlodResult& result, const std::filesystem::path& png, std::string* error) {
    if (result.atlas.empty()) return true; // no atlas was baked
    std::error_code ec;
    if (png.has_parent_path()) khy::isolation::makeFolders(png.parent_path(), ec);
    if (!khy::isolation::checkWrite(png) || stbi_write_png(png.string().c_str(), result.atlas.width, result.atlas.height, 4, result.atlas.rgba.data(), result.atlas.width * 4) == 0) {
        if (error) *error = "cannot write " + png.string();
        return false;
    }
    for (ModelMaterial& m : result.model.materials)
        if (m.albedoTexture == "@atlas") m.albedoTexture = png.string();
    return true;
}

// The texture a stand-in material uses, as the MTL names it: always a name in the OBJ's own folder, because the
// OBJ loader reads map_Kd relative to that folder (an absolute path came out as ".../hlod/media/...", 72f PC run).
// A picture already there goes by its name; any other one (a leaf material's own cut-out texture) is copied next
// to the OBJ, so the hlod folder carries everything it draws and can move with the game.
static std::string hlodTextureBeside(const std::string& texture, const std::filesystem::path& obj, size_t material) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = obj.has_parent_path() ? obj.parent_path() : fs::path(".");
    const fs::path tex(texture);
    if (tex.has_parent_path() && fs::equivalent(tex.parent_path(), dir, ec)) return tex.filename().string();
    if (!tex.has_parent_path() && fs::exists(dir / tex, ec)) return tex.string(); // already a name beside the OBJ
    if (!fs::exists(tex, ec)) return tex.filename().string(); // nothing to copy: the name, never a path the loader would prefix
    fs::path dest = dir / tex.filename();
    if (fs::exists(dest, ec) && !fs::equivalent(dest, tex, ec)) {
        // Another picture of the same name is there already: the same bytes are fine, else this one gets its own name.
        if (fs::file_size(dest, ec) != fs::file_size(tex, ec))
            dest = dir / (obj.stem().string() + "_m" + std::to_string(material) + "_" + tex.filename().string());
    }
    if (!fs::exists(dest, ec)) khy::isolation::copyFile(tex, dest, fs::copy_options::overwrite_existing, ec);
    return dest.filename().string();
}

bool hlodWriteObj(const ModelData& model, const std::filesystem::path& file, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    std::error_code ec;
    if (file.has_parent_path()) khy::isolation::makeFolders(file.parent_path(), ec);
    const std::filesystem::path mtl = std::filesystem::path(file).replace_extension(".mtl");
    khy::isolation::ofstream out(file);
    khy::isolation::ofstream mat(mtl);
    if (!out || !mat) return fail("cannot write " + file.string());
    out << "# HLOD stand-in made by khy::hlodBake\nmtllib " << mtl.filename().string() << "\n";
    for (size_t i = 0; i < model.materials.size(); ++i) {
        const ModelMaterial& m = model.materials[i];
        mat << "newmtl mat" << i << "\nKd " << m.baseColor.x << " " << m.baseColor.y << " " << m.baseColor.z << "\n";
        if (!m.albedoTexture.empty()) mat << "map_Kd " << hlodTextureBeside(m.albedoTexture, file, i) << "\n";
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

} // namespace khy
