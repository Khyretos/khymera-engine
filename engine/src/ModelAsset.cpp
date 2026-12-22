#include "khy/DataFile.h"
#include "khy/ModelAsset.h"
#include "khy/Isolation.h"
#include "khy/Parse.h"
#include "khy/Log.h"

#include "khy/Mocap.h"
#include "khy/CookedFile.h"
#include "khy/ModelCache.h"
#include "khy/ModelPrefetch.h"
#include "khy/Hash.h"
#include "khy/RuntimeFolder.h"
#include "ModelAssetDetail.h"

#include <nlohmann/json.hpp>
#include <ufbx.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <system_error>
#include <utility>

namespace khy {

namespace fs = std::filesystem;

namespace {

glm::mat4 toGlm(const ufbx_matrix& m) {
    // ufbx_matrix is a 3x4 affine matrix stored as 4 columns.
    glm::mat4 r(1.0f);
    for (int c = 0; c < 4; ++c) {
        r[c][0] = static_cast<float>(m.cols[c].x);
        r[c][1] = static_cast<float>(m.cols[c].y);
        r[c][2] = static_cast<float>(m.cols[c].z);
    }
    return r;
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Takes the file name from any path, whichever slash the author's OS used.
std::string baseName(const std::string& path) {
    size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

// Finds `fileName` (case-insensitively) in one of `dirs`, not recursing.
std::string findInDirs(const std::string& fileName, const std::vector<fs::path>& dirs) {
    const std::string wanted = toLower(fileName);
    for (const fs::path& dir : dirs) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) continue;
        fs::path direct = dir / fileName;
        if (fs::is_regular_file(direct, ec)) return direct.string();
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec) && toLower(entry.path().filename().string()) == wanted) return entry.path().string();
        }
    }
    return {};
}

// The words of a file name: lower-case letters and digits, split at anything else.
std::vector<std::string> nameWords(const std::string& stem) {
    std::vector<std::string> words;
    std::string w;
    for (const char c : stem) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            w += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else if (!w.empty()) {
            words.push_back(std::move(w));
            w.clear();
        }
    }
    if (!w.empty()) words.push_back(std::move(w));
    return words;
}

// Task 202b: a texture renamed since the model was exported. Polytope's swords name
// "PT_Medieval_Weapons_Texture_01_mask.png" (the author's old folder); the pack ships
// "PT_Weapons_Texture_01_mask.png". An image in `dirs` whose words are all in the wanted name, or
// the wanted name's all in its, with the same last word (mask, base, normal, 01) and at least
// three words shared. The most words shared wins, then the fewest left over, then the first folder.
std::string closestByWords(const std::string& stem, const std::vector<fs::path>& dirs) {
    const std::vector<std::string> want = nameWords(stem);
    if (want.size() < 3) return {};
    std::string best;
    size_t bestShared = 0, bestExtra = 0;
    for (const fs::path& dir : dirs) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) continue;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string ext = toLower(entry.path().extension().string());
            if (ext != ".png" && ext != ".tga" && ext != ".jpg" && ext != ".jpeg" && ext != ".bmp") continue;
            const std::vector<std::string> have = nameWords(entry.path().stem().string());
            if (have.empty() || have.back() != want.back()) continue;
            const auto in = [](const std::vector<std::string>& word, const std::vector<std::string>& all) {
                return std::all_of(word.begin(), word.end(), [&all](const std::string& x) { return std::find(all.begin(), all.end(), x) != all.end(); });
            };
            if (!in(have, want) && !in(want, have)) continue;
            const size_t shared = std::min(have.size(), want.size());
            const size_t extra = std::max(have.size(), want.size()) - shared;
            if (shared < 3) continue;
            // At least two of the shared words must say which texture it is: "texture", "tex" and numbers
            // are in every name (a closest-name match on them put water on shop walls, 2026-11-25).
            const std::vector<std::string>& fewer = have.size() <= want.size() ? have : want;
            const size_t telling = size_t(std::count_if(fewer.begin(), fewer.end(), [](const std::string& x) {
                return x != "texture" && x != "textures" && x != "tex" && x != "material" &&
                       !std::all_of(x.begin(), x.end(), [](unsigned char ch) { return std::isdigit(ch) != 0; });
            }));
            if (telling < 2) continue;
            if (best.empty() || shared > bestShared || (shared == bestShared && extra < bestExtra)) {
                best = entry.path().string();
                bestShared = shared;
                bestExtra = extra;
            }
        }
    }
    return best;
}

// Resolves a texture the file refers to: the path it writes (relative to the
// file, then absolute) when that file exists inside the model's own folders,
// else its file name in `dirs`, else the same name as .png/.tga/...
std::string resolveTexture(const modelcache::TextureRef& tex, const std::string& modelPath, const ModelLoadOptions& options,
                           const std::vector<fs::path>& dirs) {
    if (!tex.present()) return {};
    for (const std::string* written : { &tex.relative, &tex.filename })
        if (std::string found = detail::writtenTexture(modelPath, *written, options); !found.empty()) return found;
    return detail::findTextureFile(!tex.relative.empty() ? tex.relative : tex.filename, dirs);
}

// The file's own strings, not ufbx's `filename` (which is joined to the folder the file was read from): the
// model cache hands them to every copy of the same file.
modelcache::TextureRef textureRef(const ufbx_texture* tex) {
    if (!tex) return {};
    return { std::string(tex->absolute_filename.data, tex->absolute_filename.length),
             std::string(tex->relative_filename.data, tex->relative_filename.length) };
}

// A material as the file says it, its textures looked for on this machine.
ModelMaterial resolveMaterial(const modelcache::SourceMaterial& src, const std::string& modelPath, const std::vector<fs::path>& searchDirs,
                              const ModelLoadOptions& options) {
    auto resolve = [&](const modelcache::TextureRef& tex) { return resolveTexture(tex, modelPath, options, searchDirs); };
    ModelMaterial mat;
    mat.name = src.name;
    mat.baseColor = src.baseColor;
    if (src.albedo.present()) {
        mat.albedoTextureOriginal = !src.albedo.filename.empty() ? src.albedo.filename : src.albedo.relative;
        mat.albedoTexture = resolve(src.albedo);
        // A textured material's color is a tint; FBX exporters often
        // leave it at mid-grey, which would darken the texture.
        if (!mat.albedoTexture.empty()) mat.baseColor = glm::vec3(1.0f);
    }
    detail::applyTextureOptions(mat, src.albedo.present(), options);
    mat.normalTexture = resolve(src.normal);
    if (src.pbr) {
        if (src.hasRoughness) mat.roughness = src.roughness;
        mat.roughnessTexture = resolve(src.roughnessMap);
        if (src.hasMetallic) mat.metallic = src.metallic;
        mat.metallicTexture = resolve(src.metallicMap);
        if (!mat.roughnessTexture.empty()) mat.roughness = 1.0f;
        if (!mat.metallicTexture.empty()) mat.metallic = 1.0f;
    }
    return mat;
}

struct CornerKey {
    uint32_t position, normal, uv;
    bool operator==(const CornerKey& o) const { return position == o.position && normal == o.normal && uv == o.uv; }
};
struct CornerKeyHash {
    size_t operator()(const CornerKey& k) const {
        return (static_cast<size_t>(k.position) * 73856093u) ^ (static_cast<size_t>(k.normal) * 19349663u) ^ (static_cast<size_t>(k.uv) * 83492791u);
    }
};

} // namespace

namespace detail {

std::vector<fs::path> textureSearchDirs(const std::string& modelPath, const ModelLoadOptions& options) {
    const fs::path modelDir = fs::path(modelPath).parent_path();
    std::vector<fs::path> dirs = { modelDir };
    // The pack's own Textures folder, however deep the model sits in it: a Synty pack keeps its models in
    // Models/<kind>/ and its images in Textures/ (and Textures/<kind>/) at its root, while the FBX names the
    // artist's path (U:\Dropbox\SyntyStudios\...). Up to 4 folders up, never past the project
    // (a game.json) or its assets folder: a game reads only its own files.
    std::error_code ec;
    fs::path at = modelDir;
    for (int up = 0; up < 5 && !at.empty(); ++up) {
        for (const char* name : { "Textures", "textures", "Texture", "texture" }) {
            const fs::path t = at / name;
            if (!fs::is_directory(t, ec)) continue;
            dirs.push_back(t);
            for (fs::directory_iterator it(t, ec), end; !ec && it != end; it.increment(ec))
                if (it->is_directory(ec)) dirs.push_back(it->path());
        }
        if (fs::exists(at / "game.json", ec) || at.filename() == "assets") break;
        const fs::path parent = at.parent_path();
        if (parent == at) break;
        at = parent;
    }
    for (const std::string& extra : options.textureSearchPaths) dirs.emplace_back(extra);
    return dirs;
}

std::string writtenTexture(const std::string& modelPath, const std::string& written, const ModelLoadOptions& options) {
    if (written.empty()) return {};
    std::string slashes = written;
    std::replace(slashes.begin(), slashes.end(), '\\', '/');
#ifndef _WIN32
    if (slashes.size() > 1 && slashes[1] == ':') return {}; // a Windows drive: no such folder here
#endif
    std::error_code ec;
    const fs::path modelDir = fs::absolute(fs::path(modelPath), ec).lexically_normal().parent_path();
    const fs::path asWritten(slashes);
    const fs::path file = (asWritten.is_absolute() ? asWritten : modelDir / asWritten).lexically_normal();
    // The model's own folders: its project (game.json) or assets folder, up to 5 up, else the folder above its
    // own; and the folders this load was told to look in. A path out of them (the artist's PC, an exported copy
    // of the game, another project) is never followed.
    fs::path own = modelDir.parent_path();
    fs::path at = modelDir;
    for (int up = 0; up < 5 && !at.empty(); ++up) {
        if (fs::exists(at / "game.json", ec)) {
            own = at;
            break;
        }
        const fs::path parent = at.parent_path();
        if (at.filename() == "assets") {
            own = fs::exists(parent / "game.json", ec) ? parent : at;
            break;
        }
        if (parent == at) break;
        at = parent;
    }
    std::vector<fs::path> allowed = { own };
    for (const std::string& extra : options.textureSearchPaths) allowed.emplace_back(extra);
    if (isolation::inside(file, allowed) && fs::is_regular_file(file, ec)) return file.string();
    // A project's own model names its pictures in the project's assets folder (../assets/...). A download keeps those
    // files in its shared assets folder instead (runtime/assets), under the same names.
    const fs::path inAssets = file.lexically_relative(own / "assets");
    const char* base = runtimeBasePath();
    if (!base || inAssets.empty() || *inAssets.begin() == "..") return {};
    const fs::path shared = (fs::path(base) / "assets" / inAssets).lexically_normal();
    if (!isolation::inside(shared, { fs::path(base) / "assets" }) || !fs::is_regular_file(shared, ec)) return {};
    return shared.string();
}

std::string findTextureFile(const std::string& fileName, const std::vector<fs::path>& dirs) {
    const std::string name = baseName(fileName);
    if (name.empty()) return {};
    const std::string stem = fs::path(name).stem().string();
    auto sameStem = [&]() -> std::string {
        for (const char* ext : { ".png", ".tga", ".jpg", ".jpeg", ".bmp" })
            if (std::string found = findInDirs(stem + ext, dirs); !found.empty()) return found;
        return {};
    };
    // Our image loader reads no TIFF: a converted copy beside it comes first
    // (tools/unity_store/unity_materials.py writes one per .tif).
    std::string ext = fs::path(name).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".tif" || ext == ".tiff")
        if (std::string found = sameStem(); !found.empty()) return found;
    if (std::string found = findInDirs(name, dirs); !found.empty()) return found;
    if (std::string found = sameStem(); !found.empty()) return found;
    std::string close = closestByWords(stem, dirs);
    if (!close.empty()) log::get("Assets")->info("texture '{}' isn't here: using {}, the closest name", name, close);
    return close;
}

void applyTextureOptions(ModelMaterial& mat, bool namesTexture, const ModelLoadOptions& options) {
    if (options.textureOverride) {
        if (std::string texture = options.textureOverride(mat.name); !texture.empty()) {
            mat.albedoTexture = std::move(texture);
            mat.baseColor = glm::vec3(1.0f);
            return;
        }
    }
    // G670 (BUILD 64bfb2a0a: the Synty bulldozer's tracks drew rainbow stripes): a track material ("Tracks1") whose own
    // track texture isn't here got the pack atlas or the closest-named file, and the track's long UV strip ran across
    // every colour patch. A pack's track with no texture of its own here (none found, or only a guess by a close name)
    // is plain dark steel instead. A game's own "track" material with its own texture is left alone.
    const auto stem = [](const std::string& f) { return toLower(fs::path(f).stem().string()); };
    const bool packImport = static_cast<bool>(options.atlasForMissing) || options.atlasForUntextured;
    if (packImport && toLower(mat.name).find("track") != std::string::npos &&
        (mat.albedoTexture.empty() || stem(mat.albedoTexture) != stem(mat.albedoTextureOriginal))) {
        log::get("Assets")->info("material '{}' has no track texture here ({}): drawn plain dark steel", mat.name,
                                 mat.albedoTexture.empty() ? std::string("none") : fs::path(mat.albedoTexture).filename().string());
        mat.albedoTexture.clear();
        mat.baseColor = glm::vec3(0.07f, 0.07f, 0.075f);
        mat.roughness = 0.75f;
        mat.metallic = 0.3f;
        return;
    }
    // A texture the file names that isn't here (Synty's artist .psd): the pack atlas its name points at.
    if (mat.albedoTexture.empty() && namesTexture && options.atlasForMissing && !mat.albedoTextureOriginal.empty()) {
        if (std::string atlas = options.atlasForMissing(mat.albedoTextureOriginal); !atlas.empty()) {
            log::get("Assets")->info("material '{}' names '{}', which isn't here: using the pack atlas {}", mat.name,
                                     fs::path(mat.albedoTextureOriginal).filename().string(), atlas);
            mat.albedoTexture = std::move(atlas);
            mat.baseColor = glm::vec3(1.0f);
            return;
        }
    }
    if (mat.albedoTexture.empty() && !options.assetTexture.empty()) {
        // Synty's road points at an artist's missing .psd; its own
        // road texture is the right one, not the pack atlas.
        mat.albedoTexture = options.assetTexture;
        mat.baseColor = glm::vec3(1.0f);
    }
    if (!namesTexture && options.textureForMaterial) {
        mat.albedoTexture = options.textureForMaterial(mat.name);
        if (!mat.albedoTexture.empty()) {
            mat.baseColor = glm::vec3(1.0f);
            log::get("Assets")->debug("material '{}' names no texture: {} by its name", mat.name, mat.albedoTexture);
        }
    }
    // A pack's untextured glass (a Synty vehicle's windows: "Glass", no image) would get the pack atlas and land on
    // whatever colour patch its UVs point at (the pickup's red). Glass instead: dark blue-grey and smooth.
    if (mat.albedoTexture.empty() && !namesTexture && options.atlasForUntextured && toLower(mat.name).find("glass") != std::string::npos) {
        mat.baseColor = glm::vec3(0.16f, 0.2f, 0.25f);
        mat.roughness = 0.08f;
        mat.metallic = 0.0f;
        return;
    }
    const bool neutral = std::max({ mat.baseColor.r, mat.baseColor.g, mat.baseColor.b }) -
                         std::min({ mat.baseColor.r, mat.baseColor.g, mat.baseColor.b }) < 0.1f;
    if (mat.albedoTexture.empty() && !options.fallbackTexture.empty() && (namesTexture || (options.atlasForUntextured && neutral))) {
        mat.albedoTexture = options.fallbackTexture;
        // G835 (BUILD a00c71acb: the Synty lever drew black, not red): a found texture already drops the file's colour
        // (resolveMaterial: exporters leave it grey or dark), but the pack default for a missing one kept it, so the
        // atlas was multiplied by the FBX colour. Now white the same way; KHY_PACK_DEFAULT_TINT=1 keeps the old tint.
        static const bool keepTint = [] {
            const char* v = std::getenv("KHY_PACK_DEFAULT_TINT");
            return v != nullptr && v[0] == '1';
        }();
        const glm::vec3 fileColor = mat.baseColor;
        if (!namesTexture || !keepTint) mat.baseColor = glm::vec3(1.0f);
        if (namesTexture)
            log::get("Assets")->info("material '{}' names '{}', which isn't here: using the pack's default {} (file colour "
                                     "{:.2f} {:.2f} {:.2f}{})",
                                     mat.name, fs::path(mat.albedoTextureOriginal).filename().string(), mat.albedoTexture,
                                     fileColor.r, fileColor.g, fileColor.b, keepTint ? ", kept" : ", dropped");
    }
}

void finishModel(ModelData& model, const ModelLoadOptions& options) {
    bool first = true;
    auto grow = [&](const glm::vec3& p) {
        if (first) { model.boundsMin = model.boundsMax = p; first = false; }
        model.boundsMin = glm::min(model.boundsMin, p);
        model.boundsMax = glm::max(model.boundsMax, p);
    };
    std::vector<glm::mat4> restSkin;
    if (!model.bones.empty()) {
        std::vector<glm::mat4> locals(model.bones.size());
        for (size_t b = 0; b < model.bones.size(); ++b) locals[b] = model.bones[b].localRest;
        restSkin = computeSkinMatrices(model, locals);
    }
    for (const ModelMesh& m : model.meshes) {
        for (const ModelVertex& v : m.vertices) {
            if (m.skinned) {
                glm::vec3 p, n;
                skinVertex(v, restSkin, p, n);
                grow(p);
            } else {
                grow(v.position);
            }
        }
    }
    if (options.clipsInPlace) makeClipsInPlace(model);
}

} // namespace detail

bool ModelData::isSkinned() const {
    return std::any_of(meshes.begin(), meshes.end(), [](const ModelMesh& m) { return m.skinned; });
}

int ModelData::findBone(const std::string& name) const {
    for (size_t i = 0; i < bones.size(); ++i) {
        if (bones[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

size_t ModelData::triangleCount() const {
    size_t n = 0;
    for (const ModelMesh& m : meshes) n += m.indices.size() / 3;
    return n;
}

namespace {

// One entry of a clip list (<file>.khy-clips.json): a named range of a take.
struct ClipCut {
    std::string name, take;
    double first = 0.0, last = 0.0; // frames on the file's timeline
    double fps = 0.0;               // 0 = the file's frame rate
};

// The clip list, or nothing when there is none or it doesn't parse (the
// file then loads with its takes as they are).
std::vector<ClipCut> readClipList(const std::string& listPath) {
    std::vector<ClipCut> cuts;
    isolation::ifstream in(listPath, std::ios::binary);
    if (!in) return cuts;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const nlohmann::json doc = khy::datafile::parseJsonSafe(text);
    if (!doc.is_object() || !doc.contains("clips") || !doc["clips"].is_array()) return cuts;
    const double fps = doc.value("fps", 0.0);
    for (const nlohmann::json& c : doc["clips"]) {
        if (!c.is_object() || !c.contains("name") || !c["name"].is_string()) continue;
        ClipCut cut;
        cut.name = c["name"].get<std::string>();
        cut.take = c.contains("take") && c["take"].is_string() ? c["take"].get<std::string>() : cut.name;
        cut.first = c.value("first", 0.0);
        cut.last = c.value("last", cut.first);
        cut.fps = c.value("fps", fps);
        if (cut.last < cut.first) std::swap(cut.first, cut.last);
        cuts.push_back(std::move(cut));
    }
    return cuts;
}

// What the FBX (or OBJ) holds: meshes, skeleton and clips, with its
// materials as the file names them. Everything the model cache keeps:
// a change to what this makes needs kVersion in ModelCache.cpp bumped, or
// models cached before it keep loading the old way.
modelcache::Baked parseUfbx(const std::string& path, const std::vector<uint8_t>& bytes, const ModelLoadOptions& options) {
    ufbx_load_opts opts{};
    opts.target_axes = ufbx_axes_right_handed_y_up;
    opts.target_unit_meters = static_cast<ufbx_real>(1.0f);
    // Bake the unit/axis conversion into geometry and node transforms,
    // so nothing downstream has to know the file was centimeters Z-up.
    opts.space_conversion = UFBX_SPACE_CONVERSION_MODIFY_GEOMETRY;
    opts.generate_missing_normals = true;
    // OBJ materials live in a separate .mtl file; don't fail if it (or
    // anything else external) is missing.
    opts.load_external_files = true;
    opts.ignore_missing_external_files = true;
    // No clips wanted (scene props, collision): don't parse the curves at
    // all. An animation library FBX is mostly curves: the UAL mannequin
    // parses in 29 ms instead of 115 ms (docs/OPTIMIZATION.md #47).
    opts.ignore_animation = !options.loadAnimations;

    opts.filename.data = path.c_str();
    opts.filename.length = path.size();
    ufbx_error error{};
    ufbx_scene* scene = ufbx_load_memory(bytes.data(), bytes.size(), &opts, &error);
    if (!scene) {
        throw std::runtime_error("loadModel: '" + path + "': " + std::string(error.description.data, error.description.length));
    }
    std::unique_ptr<ufbx_scene, void (*)(ufbx_scene*)> guard(scene, ufbx_free_scene);

    modelcache::Baked baked;
    ModelData& model = baked.model;

    // ---- materials, as the file says them (textures are looked for later)
    std::unordered_map<const ufbx_material*, uint32_t> materialIndex;
    for (size_t i = 0; i < scene->materials.count; ++i) {
        const ufbx_material* src = scene->materials.data[i];
        modelcache::SourceMaterial mat;
        mat.name = std::string(src->name.data, src->name.length);
        const ufbx_material_map& base = src->pbr.base_color.has_value ? src->pbr.base_color : src->fbx.diffuse_color;
        if (base.has_value) {
            mat.baseColor = glm::vec3(static_cast<float>(base.value_vec3.x), static_cast<float>(base.value_vec3.y),
                                      static_cast<float>(base.value_vec3.z));
        }
        const ufbx_texture* tex = base.texture ? base.texture : src->fbx.diffuse_color.texture;
        // A texture node with no file name is no texture.
        mat.albedo = textureRef(tex);
        const ufbx_texture* normalTex = src->fbx.normal_map.texture;
        if (normalTex == nullptr && src->pbr.normal_map.texture != src->fbx.bump.texture) {
            normalTex = src->pbr.normal_map.texture;
        }
        mat.normal = textureRef(normalTex);
        if (src->features.pbr.enabled) {
            mat.pbr = true;
            mat.hasRoughness = src->pbr.roughness.has_value;
            mat.roughness = static_cast<float>(src->pbr.roughness.value_real);
            mat.roughnessMap = textureRef(src->pbr.roughness.texture);
            mat.hasMetallic = src->pbr.metalness.has_value;
            mat.metallic = static_cast<float>(src->pbr.metalness.value_real);
            mat.metallicMap = textureRef(src->pbr.metalness.texture);
        }
        materialIndex[src] = static_cast<uint32_t>(baked.materials.size());
        baked.materials.push_back(std::move(mat));
    }

    // ---- skeleton: every node any skin cluster uses, plus their ancestors
    // up to (not including) the scene root, in parent-before-child order.
    std::unordered_set<const ufbx_node*> boneNodes;
    for (size_t s = 0; s < scene->skin_deformers.count; ++s) {
        const ufbx_skin_deformer* skin = scene->skin_deformers.data[s];
        for (size_t c = 0; c < skin->clusters.count; ++c) {
            for (const ufbx_node* n = skin->clusters.data[c]->bone_node; n && !n->is_root; n = n->parent) boneNodes.insert(n);
        }
    }
    // An animation-only file (allowNoMeshes) has no skin to name its bones:
    // take the skeleton nodes themselves, so its clips load by bone name.
    if (boneNodes.empty() && options.allowNoMeshes) {
        for (size_t i = 0; i < scene->nodes.count; ++i) {
            const ufbx_node* node = scene->nodes.data[i];
            if (!node->bone) continue;
            for (const ufbx_node* n = node; n && !n->is_root; n = n->parent) boneNodes.insert(n);
        }
        // Some exporters (3ds Max dummies: MalberS' animal clips) mark no
        // node as a bone: then every node that holds nothing else is one.
        if (boneNodes.empty())
            for (size_t i = 0; i < scene->nodes.count; ++i) {
                const ufbx_node* node = scene->nodes.data[i];
                if (!node->is_root && !node->mesh && !node->light && !node->camera) boneNodes.insert(node);
            }
    }
    std::unordered_map<const ufbx_node*, int> boneIndex;
    std::function<void(const ufbx_node*)> visit = [&](const ufbx_node* node) {
        if (boneNodes.count(node)) {
            ModelBone bone;
            bone.name = std::string(node->name.data, node->name.length);
            auto parentIt = node->parent ? boneIndex.find(node->parent) : boneIndex.end();
            bone.parent = parentIt != boneIndex.end() ? parentIt->second : -1;
            // A top-level bone carries its whole world transform, so any
            // non-bone ancestors (an armature root, the unit conversion)
            // are accounted for without being bones themselves.
            bone.localRest = toGlm(bone.parent >= 0 ? node->node_to_parent : node->node_to_world);
            boneIndex[node] = static_cast<int>(model.bones.size());
            model.bones.push_back(std::move(bone));
        }
        for (size_t i = 0; i < node->children.count; ++i) visit(node->children.data[i]);
    };
    if (scene->root_node) visit(scene->root_node);

    // ---- meshes
    // Bones some skin binds (their inverseBind is the cluster's).
    std::vector<bool> bound(model.bones.size(), false);
    for (size_t s = 0; s < scene->skin_deformers.count; ++s) {
        const ufbx_skin_deformer* skin = scene->skin_deformers.data[s];
        for (size_t c = 0; c < skin->clusters.count; ++c) {
            auto it = boneIndex.find(skin->clusters.data[c]->bone_node);
            if (it == boneIndex.end() || bound[static_cast<size_t>(it->second)]) continue; // the first skin's bind is the bone's
            model.bones[static_cast<size_t>(it->second)].inverseBind = toGlm(skin->clusters.data[c]->geometry_to_bone);
            bound[static_cast<size_t>(it->second)] = true;
        }
    }
    for (size_t mi = 0; mi < scene->meshes.count; ++mi) {
        const ufbx_mesh* mesh = scene->meshes.data[mi];
        const ufbx_skin_deformer* skin = mesh->skin_deformers.count ? mesh->skin_deformers.data[0] : nullptr;
        std::vector<int> clusterToBone;
        // A skin bound in another pose than the first skin of its bones (a
        // cougar's spots, tusks, a second body): its vertices are moved into
        // that bind, cluster by cluster, so one inverse bind per bone fits all.
        std::vector<glm::mat4> clusterFix;
        bool fixBind = false;
        if (skin) {
            for (size_t c = 0; c < skin->clusters.count; ++c) {
                const ufbx_skin_cluster* cluster = skin->clusters.data[c];
                auto it = boneIndex.find(cluster->bone_node);
                clusterToBone.push_back(it != boneIndex.end() ? it->second : -1);
                glm::mat4 fix(1.0f);
                if (it != boneIndex.end()) {
                    fix = glm::inverse(model.bones[static_cast<size_t>(it->second)].inverseBind) * toGlm(cluster->geometry_to_bone);
                    for (int col = 0; col < 4; ++col)
                        for (int row = 0; row < 3; ++row)
                            fixBind = fixBind || std::abs(fix[col][row] - (col == row ? 1.0f : 0.0f)) > (col == 3 ? 1e-4f : 1e-5f);
                }
                clusterFix.push_back(fix);
            }
        }
        // A rigid part under a bone (antlers, tusks, a helmet parented to
        // the head): it moves with that bone, wholly. Its vertices go into
        // the bone's bind space, as a skin's would.
        int rigidBone = -1;
        glm::mat4 rigidPlace(1.0f);
        if (!skin && mesh->instances.count == 1 && !model.bones.empty()) {
            const ufbx_node* holder = mesh->instances.data[0];
            for (const ufbx_node* n = holder->parent; n && !n->is_root && rigidBone < 0; n = n->parent)
                if (auto it = boneIndex.find(n); it != boneIndex.end()) rigidBone = it->second;
            if (const auto self = boneIndex.find(holder); self != boneIndex.end()) rigidBone = self->second;
            if (rigidBone >= 0) {
                const size_t b = static_cast<size_t>(rigidBone);
                const ufbx_node* boneNode = nullptr;
                for (const auto& [node, index] : boneIndex)
                    if (index == rigidBone) boneNode = node;
                const glm::mat4 boneWorld = toGlm(boneNode->node_to_world);
                if (!bound[b]) {
                    model.bones[b].inverseBind = glm::inverse(boneWorld);
                    bound[b] = true;
                }
                // inverseBind * v = the vertex in the bone's space at rest.
                rigidPlace = glm::inverse(model.bones[b].inverseBind) * glm::inverse(boneWorld) * toGlm(holder->geometry_to_world);
            }
        }
        const bool skinned = skin != nullptr || rigidBone >= 0;

        // Static meshes are baked into model space once per node that uses
        // them (FBX instancing); skinned meshes stay in geometry space.
        std::vector<glm::mat4> placements;
        if (skin) {
            placements.push_back(glm::mat4(1.0f));
        } else if (rigidBone >= 0) {
            placements.push_back(rigidPlace);
        } else {
            for (size_t i = 0; i < mesh->instances.count; ++i) placements.push_back(toGlm(mesh->instances.data[i]->geometry_to_world));
            if (placements.empty()) placements.push_back(glm::mat4(1.0f));
        }

        std::vector<uint32_t> triIndices(mesh->max_face_triangles * 3);
        for (const glm::mat4& placement : placements) {
            const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(placement)));
            const bool flipWinding = glm::determinant(glm::mat3(placement)) < 0.0f;
            for (size_t pi = 0; pi < mesh->material_parts.count; ++pi) {
                const ufbx_mesh_part& part = mesh->material_parts.data[pi];
                if (part.num_triangles == 0) continue;
                // Foliage (splitFoliage): the leaves, then the trunk, each a part of its own.
                const bool byColour = options.splitFoliage && mesh->vertex_color.exists;
                for (const FoliagePart half : { FoliagePart::Leaves, FoliagePart::Trunk }) {
                    if (!byColour && half == FoliagePart::Trunk) break;
                    ModelMesh out;
                    out.foliage = byColour ? half : FoliagePart::Unknown;
                    out.name = std::string(mesh->name.data, mesh->name.length);
                    if (out.name.empty() && mesh->instances.count) out.name = std::string(mesh->instances.data[0]->name.data, mesh->instances.data[0]->name.length);
                    out.skinned = skinned;
                    const ufbx_material* srcMat = part.index < mesh->materials.count ? mesh->materials.data[part.index] : nullptr;
                    auto matIt = srcMat ? materialIndex.find(srcMat) : materialIndex.end();
                    out.material = matIt != materialIndex.end() ? matIt->second : 0;

                    std::unordered_map<CornerKey, uint32_t, CornerKeyHash> dedup;
                    for (size_t fi = 0; fi < part.face_indices.count; ++fi) {
                        ufbx_face face = mesh->faces.data[part.face_indices.data[fi]];
                        uint32_t numTris = ufbx_triangulate_face(triIndices.data(), triIndices.size(), mesh, face);
                        for (uint32_t t = 0; t < numTris; ++t) {
                            uint32_t tri[3] = { triIndices[static_cast<size_t>(t) * 3], triIndices[t * 3 + 1], triIndices[t * 3 + 2] };
                            if (flipWinding) std::swap(tri[1], tri[2]);
                            if (byColour) {
                                float blue = 0.0f;
                                for (uint32_t ix : tri) blue += static_cast<float>(ufbx_get_vertex_vec4(&mesh->vertex_color, ix).z);
                                if ((blue >= 1.5f ? FoliagePart::Leaves : FoliagePart::Trunk) != half) continue;
                            }
                            for (uint32_t ix : tri) {
                                CornerKey key{ mesh->vertex_position.indices.data[ix],
                                               mesh->vertex_normal.exists ? mesh->vertex_normal.indices.data[ix] : 0u,
                                               mesh->vertex_uv.exists ? mesh->vertex_uv.indices.data[ix] : 0u };
                                auto [it, inserted] = dedup.try_emplace(key, static_cast<uint32_t>(out.vertices.size()));
                                if (inserted) {
                                    ModelVertex v;
                                    ufbx_vec3 p = ufbx_get_vertex_vec3(&mesh->vertex_position, ix);
                                    v.position = glm::vec3(placement * glm::vec4(p.x, p.y, p.z, 1.0f));
                                    if (mesh->vertex_normal.exists) {
                                        ufbx_vec3 n = ufbx_get_vertex_vec3(&mesh->vertex_normal, ix);
                                        glm::vec3 nn = normalMatrix * glm::vec3(n.x, n.y, n.z);
                                        float len = glm::length(nn);
                                        v.normal = len > 1e-8f ? nn / len : glm::vec3(0, 1, 0);
                                    }
                                    if (mesh->vertex_uv.exists) {
                                        ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, ix);
                                        v.uv = glm::vec2(uv.x, static_cast<ufbx_real>(1.0f) - uv.y); // FBX is bottom-left origin, Vulkan top-left
                                    }
                                    if (skin) {
                                        const ufbx_skin_vertex& sv = skin->vertices.data[mesh->vertex_indices.data[ix]];
                                        // Keep the 4 strongest influences (of any number), renormalized.
                                        std::array<std::pair<float, int>, 4> top{}; // strongest first
                                        for (uint32_t w = 0; w < sv.num_weights; ++w) {
                                            const ufbx_skin_weight& sw = skin->weights.data[sv.weight_begin + w];
                                            int bone = sw.cluster_index < clusterToBone.size() ? clusterToBone[sw.cluster_index] : -1;
                                            std::pair<float, int> cand{ bone >= 0 ? static_cast<float>(sw.weight) : 0.0f, std::max(bone, 0) };
                                            if (cand.first <= top[3].first) continue;
                                            size_t k = 3;
                                            for (; k > 0 && top[k - 1].first < cand.first; --k) top[k] = top[k - 1];
                                            top[k] = cand;
                                        }
                                        float total = 0.0f;
                                        for (const auto& pick : top) total += pick.first;
                                        for (uint32_t w = 0; w < 4; ++w) {
                                            bool used = total > 0.0f;
                                            v.joints[static_cast<glm::length_t>(w)] = used ? static_cast<uint32_t>(top[w].second) : 0u;
                                            v.weights[static_cast<glm::length_t>(w)] = used ? top[w].first / total : 0.0f;
                                        }
                                        if (total <= 0.0f) v.weights[0] = 1.0f; // unweighted vertex: follow bone 0
                                        if (fixBind) {
                                            glm::vec3 pos(0.0f), nrm(0.0f);
                                            float sum = 0.0f;
                                            for (uint32_t w = 0; w < sv.num_weights; ++w) {
                                                const ufbx_skin_weight& sw = skin->weights.data[sv.weight_begin + w];
                                                if (sw.cluster_index >= clusterFix.size() || clusterToBone[sw.cluster_index] < 0) continue;
                                                const glm::mat4& f = clusterFix[sw.cluster_index];
                                                const float wt = static_cast<float>(sw.weight);
                                                pos += wt * glm::vec3(f * glm::vec4(v.position, 1.0f));
                                                nrm += wt * (glm::mat3(f) * v.normal);
                                                sum += wt;
                                            }
                                            if (sum > 0.0f) {
                                                v.position = pos / sum;
                                                if (glm::length(nrm) > 1e-8f) v.normal = glm::normalize(nrm);
                                            }
                                        }
                                    } else if (rigidBone >= 0) {
                                        v.joints[0] = static_cast<uint32_t>(rigidBone);
                                        v.weights[0] = 1.0f;
                                    }
                                    out.vertices.push_back(v);
                                }
                                out.indices.push_back(it->second);
                            }
                        }
                    }
                    if (!out.indices.empty()) model.meshes.push_back(std::move(out));
                }
            }
        }
    }
    if (model.meshes.empty() && !options.allowNoMeshes) throw std::runtime_error("loadModel: '" + path + "' contains no triangle meshes");

    // ---- animations (skinned models only), sampled per bone
    if (options.loadAnimations && !model.bones.empty()) {
        std::vector<const ufbx_node*> nodeOfBone(model.bones.size(), nullptr);
        for (auto& [node, index] : boneIndex) nodeOfBone[static_cast<size_t>(index)] = node;
        // One clip: the stack's curves from t0 to t1 (seconds on the file's
        // timeline), sampled per bone.
        auto sample = [&](const ufbx_anim_stack* stack, double t0, double t1, std::string name) {
            ModelAnimation anim;
            anim.name = std::move(name);
            anim.sampleRate = options.animationSampleRate;
            anim.duration = static_cast<float>(std::max(0.0, t1 - t0));
            int frameCount = std::max(1, static_cast<int>(std::lround(anim.duration * anim.sampleRate)) + 1);
            anim.frames.resize(static_cast<size_t>(frameCount));
            for (int f = 0; f < frameCount; ++f) {
                double t = std::min(t1, t0 + f / static_cast<double>(anim.sampleRate));
                auto& locals = anim.frames[static_cast<size_t>(f)];
                locals.resize(model.bones.size());
                for (size_t b = 0; b < model.bones.size(); ++b) {
                    const ufbx_node* node = nodeOfBone[b];
                    ufbx_transform tr = ufbx_evaluate_transform(stack->anim, node, t);
                    glm::mat4 local = toGlm(ufbx_transform_to_matrix(&tr));
                    // Top-level bones: prepend the (static) world transform
                    // of their non-bone parent, matching localRest.
                    if (model.bones[b].parent < 0 && node->parent) local = toGlm(node->parent->node_to_world) * local;
                    locals[b] = local;
                }
            }
            model.animations.push_back(std::move(anim));
        };
        auto wanted = [&](const std::string& name) {
            return options.clipsContaining.empty() || std::any_of(options.clipsContaining.begin(), options.clipsContaining.end(), [&](const std::string& part) {
                       return name.find(part) != std::string::npos;
                   });
        };
        const std::vector<ClipCut> cuts = options.clipList ? readClipList(clipListPath(path)) : std::vector<ClipCut>{};
        if (cuts.empty()) {
            for (size_t ai = 0; ai < scene->anim_stacks.count; ++ai) {
                const ufbx_anim_stack* stack = scene->anim_stacks.data[ai];
                std::string name(stack->name.data, stack->name.length);
                if (wanted(name)) sample(stack, stack->time_begin, stack->time_end, std::move(name));
            }
        } else if (scene->anim_stacks.count > 0) {
            const double fileFps = scene->settings.frames_per_second > 0.0 ? scene->settings.frames_per_second : 30.0;
            for (const ClipCut& cut : cuts) {
                if (!wanted(cut.name)) continue;
                // The take by name; a file with one take uses it whatever
                // the list calls it (Unity's "Take 001").
                const ufbx_anim_stack* stack = nullptr;
                for (size_t ai = 0; ai < scene->anim_stacks.count && !stack; ++ai) {
                    const ufbx_anim_stack* s = scene->anim_stacks.data[ai];
                    if (cut.take == std::string(s->name.data, s->name.length)) stack = s;
                }
                if (!stack && scene->anim_stacks.count == 1) stack = scene->anim_stacks.data[0];
                if (!stack) continue;
                const double fps = cut.fps > 0.0 ? cut.fps : fileFps;
                // Frames count on the file's timeline (Unity's firstFrame /
                // lastFrame); kept inside the take.
                const double t0 = std::clamp(cut.first / fps, stack->time_begin, stack->time_end);
                const double t1 = std::clamp(cut.last / fps, t0, stack->time_end);
                sample(stack, t0, t1, cut.name);
            }
        }
    }

    // ---- bounds (rest pose for skinned meshes), clips in place
    detail::finishModel(model, options);
    const bool hasVertices = std::any_of(model.meshes.begin(), model.meshes.end(), [](const ModelMesh& m) { return !m.vertices.empty(); });
    if (options.fixUnitMismatch && model.bones.empty() && hasVertices && std::abs(scene->settings.unit_meters - 0.01) < 1e-6) {
        const glm::vec3 size = model.boundsMax - model.boundsMin;
        if (std::max(size.x, std::max(size.y, size.z)) < options.tinyModel) {
            for (ModelMesh& m : model.meshes)
                for (ModelVertex& v : m.vertices) v.position *= 100.0f;
            model.boundsMin *= 100.0f;
            model.boundsMax *= 100.0f;
        }
    }
    return baked;
}


} // namespace

std::string clipListPath(const std::string& modelPath) { return modelPath + ".khy-clips.json"; }

std::string authoredLodBase(const std::string& meshName, int* level) {
    if (level) *level = -1;
    // "<base>_LOD<digits>", any case.
    size_t end = meshName.size();
    size_t digits = end;
    while (digits > 0 && std::isdigit(static_cast<unsigned char>(meshName[digits - 1]))) --digits;
    if (digits == end || digits < 5 || end - digits > 3) return meshName;
    if (toLower(meshName.substr(digits - 4, 4)) != "_lod") return meshName;
    if (level) *level = khy::toInt(meshName.c_str() + digits);
    return meshName.substr(0, digits - 4);
}

size_t makeTwoSided(ModelMesh& mesh) {
    // A triangle by its corners' positions, whichever corner comes first:
    // the back of (a, b, c) is (a, c, b).
    struct Key {
        glm::vec3 a, b, c;
        bool operator==(const Key& o) const { return a == o.a && b == o.b && c == o.c; }
    };
    struct KeyHash {
        size_t operator()(const Key& k) const {
            size_t h = 0;
            for (const glm::vec3* v : { &k.a, &k.b, &k.c })
                for (int i = 0; i < 3; ++i) h = h * 1000003u ^ std::hash<float>()((*v)[i]);
            return h;
        }
    };
    auto keyOf = [&](uint32_t i0, uint32_t i1, uint32_t i2) {
        glm::vec3 p[3] = { mesh.vertices[i0].position, mesh.vertices[i1].position, mesh.vertices[i2].position };
        // Rotate so the smallest corner (x, then y, then z) leads; the winding stays.
        auto less = [](const glm::vec3& l, const glm::vec3& r) { return l.x != r.x ? l.x < r.x : l.y != r.y ? l.y < r.y : l.z < r.z; };
        int first = less(p[1], p[0]) ? 1 : 0;
        if (less(p[2], p[first])) first = 2;
        return Key{ p[first], p[(first + 1) % 3], p[(first + 2) % 3] };
    };
    const size_t tris = mesh.indices.size() / 3;
    if (tris == 0) return 0;
    std::unordered_set<Key, KeyHash> faces;
    for (size_t t = 0; t < tris; ++t) faces.insert(keyOf(mesh.indices[t * 3], mesh.indices[t * 3 + 1], mesh.indices[t * 3 + 2]));
    size_t backed = 0;
    for (size_t t = 0; t < tris; ++t)
        if (faces.count(keyOf(mesh.indices[t * 3], mesh.indices[t * 3 + 2], mesh.indices[t * 3 + 1]))) ++backed;
    if (backed * 2 > tris) return 0; // the file has the backs already
    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.reserve(mesh.vertices.size() * 2);
    for (uint32_t v = 0; v < base; ++v) {
        ModelVertex back = mesh.vertices[v];
        back.normal = -back.normal;
        mesh.vertices.push_back(back);
    }
    mesh.indices.reserve(mesh.indices.size() * 2);
    for (size_t t = 0; t < tris; ++t) {
        const uint32_t a = mesh.indices[t * 3], b = mesh.indices[t * 3 + 1], c = mesh.indices[t * 3 + 2];
        mesh.indices.insert(mesh.indices.end(), { base + a, base + c, base + b });
    }
    return tris;
}

size_t makeThinSheetsTwoSided(ModelData& model, float thickness, float minSpan) {
    size_t added = 0;
    for (ModelMesh& m : model.meshes) {
        if (m.skinned || !m.morphs.empty() || m.vertices.empty()) continue;
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const ModelVertex& v : m.vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
        const glm::vec3 size = hi - lo;
        const float smallest = std::min({ size.x, size.y, size.z });
        const float biggest = std::max({ size.x, size.y, size.z });
        if (smallest < thickness && biggest > minSpan) added += makeTwoSided(m);
    }
    return added;
}

size_t keepFinestAuthoredLods(ModelData& model) {
    std::unordered_map<std::string, int> finest; // base name -> lowest level in the file
    for (const ModelMesh& m : model.meshes) {
        int level = -1;
        const std::string base = authoredLodBase(m.name, &level);
        if (level < 0) continue;
        auto [it, inserted] = finest.try_emplace(base, level);
        if (!inserted) it->second = std::min(it->second, level);
    }
    if (finest.empty()) return 0;
    const size_t before = model.meshes.size();
    model.meshes.erase(std::remove_if(model.meshes.begin(), model.meshes.end(),
                                      [&](const ModelMesh& m) {
                                          int level = -1;
                                          const std::string base = authoredLodBase(m.name, &level);
                                          return level >= 0 && level != finest[base];
                                      }),
                       model.meshes.end());
    return before - model.meshes.size();
}

namespace {

// What the options do once the file's parts and materials are in: authored
// LODs dropped, then parts the options name a texture for given a material
// of their own (one per texture, shared by the parts that use it).
void textureMeshes(ModelData& model, const ModelLoadOptions& options);

void boundsAgain(ModelData& model) {
    model.boundsMin = model.boundsMax = glm::vec3(0.0f);
    ModelLoadOptions boundsOnly;
    boundsOnly.clipsInPlace = false;
    detail::finishModel(model, boundsOnly); // bounds of what is left
}

void applyPartOptions(ModelData& model, const ModelLoadOptions& options) {
    if (options.finestAuthoredLod && keepFinestAuthoredLods(model) > 0) boundsAgain(model);
    if (options.textureForMesh) textureMeshes(model, options);
    if (options.edit) {
        const size_t parts = model.meshes.size();
        options.edit(model);
        if (model.meshes.size() != parts) boundsAgain(model);
    }
}

void textureMeshes(ModelData& model, const ModelLoadOptions& options) {
    std::unordered_map<std::string, uint32_t> byTexture; // "<material>|<image>" -> material
    // The materials each mesh name's parts use that the file left untextured (MeshTexture::slots).
    std::unordered_map<std::string, std::unordered_set<uint32_t>> untextured;
    for (const ModelMesh& m : model.meshes)
        if (m.material < model.materials.size() && model.materials[m.material].albedoTextureOriginal.empty()) untextured[m.name].insert(m.material);
    for (ModelMesh& m : model.meshes) {
        MeshTexture look = options.textureForMesh(m.name, m.foliage);
        if (look.image.empty() && !look.slots.empty()) {
            // Several images for one part, split by material: a material with its own texture keeps it; the one the
            // file left untextured (a fence's wire, "lambert2") gets the one image of the list that isn't the pack's
            // atlas. Anything less clear stays as it was (the atlas).
            std::unordered_set<std::string> own;
            for (const MeshTexture::Slot& sl : look.slots)
                if (!sl.atlas && !sl.image.empty()) own.insert(sl.image);
            const auto u = untextured.find(m.name);
            const bool mine = u != untextured.end() && u->second.size() == 1 && u->second.count(m.material);
            const bool glass = m.material < model.materials.size() && model.materials[m.material].baseColor != glm::vec3(1.0f) &&
                               toLower(model.materials[m.material].name).find("glass") != std::string::npos;
            if (own.size() != 1 || !mine || glass) continue;
            look.image = *own.begin();
            // A cut-out image (Synty names them so: Fence_Alpha.tga) is drawn from both sides with its holes; any
            // other (a wall's brick) as an ordinary surface.
            const std::string stem = toLower(fs::path(look.image).stem().string());
            look.twoSided = stem.find("alpha") != std::string::npos || stem.find("cutout") != std::string::npos;
        }
        const std::string& image = look.image;
        if (image.empty()) continue;
        if (look.twoSided && !m.skinned && m.morphs.empty()) makeTwoSided(m);
        const uint32_t from = m.material < model.materials.size() ? m.material : 0;
        auto [it, inserted] = byTexture.try_emplace(std::to_string(from) + "|" + image + (look.twoSided ? "|card" : ""),
                                                    static_cast<uint32_t>(model.materials.size()));
        if (inserted) {
            ModelMaterial mat = model.materials[from];
            mat.name = fs::path(image).stem().string();
            mat.albedoTexture = image;
            mat.alphaTest = look.twoSided;
            mat.baseColor = glm::vec3(1.0f);
            mat.normalTexture.clear(); // the file's own map (if any) was for its texture, not this one
            model.materials.push_back(std::move(mat));
        }
        m.material = it->second;
    }
}

} // namespace

// ---- Model prefetch (khy/ModelPrefetch.h) ----
namespace modelprefetch {
namespace {

struct Entry {
    enum class State { Queued, Running, Done, Failed } state = State::Queued;
    std::string path;
    ModelLoadOptions options; // only the plain fields keyFor names
    std::vector<uint8_t> bytes;
    modelcache::Baked baked;
};

struct Prefetch {
    std::mutex mutex;
    std::condition_variable changed;
    std::unordered_map<std::string, std::unique_ptr<Entry>> entries;
    std::deque<std::string> queue;
    std::vector<std::string> asked; // this start's loads, in order (the next list)
    std::unordered_set<std::string> askedSet;
    bool recording = false;
    std::vector<std::thread> workers;
    bool stopping = false;
    int queued = 0, served = 0; // for the log: how many the list had, how many loads it answered
    double waitedMs = 0.0;      // the main thread's waits on a worker still parsing
    double partMs[static_cast<int>(LoadPart::Count)] = {}; // addTime's sums since start()
    ~Prefetch() { // a program that ends while workers still run (an error during the start): they finish the file they are on
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        for (std::thread& t : workers)
            if (t.joinable()) t.join();
    }
};

constexpr char kClipSeparator = '\x1f'; // between the clip names of a key (ASCII unit separator)

Prefetch& state() {
    static Prefetch p;
    return p;
}

// key: "<path>\t<loadAnimations> <allowNoMeshes> <rate> <fixUnitMismatch> <tinyModel> <clipsInPlace> <splitFoliage> <clipList>"
// then, when clipsContaining has names, "\t" and the names with kClipSeparator between them (clip names hold '|').
bool fromKey(const std::string& key, std::string& path, ModelLoadOptions& o) {
    const size_t tab = key.find('\t');
    if (tab == std::string::npos || tab == 0) return false;
    path = key.substr(0, tab);
    int anim = 1, noMesh = 0, unit = 1, inPlace = 1, foliage = 0, list = 1;
    float rate = 30.0f, tiny = 0.1f;
    if (readNumbers(std::string_view(key).substr(tab + 1), ' ', anim, noMesh, rate, unit, tiny, inPlace, foliage, list) != 8)
        return false;
    o.loadAnimations = anim != 0;
    o.allowNoMeshes = noMesh != 0;
    o.animationSampleRate = rate;
    o.fixUnitMismatch = unit != 0;
    o.tinyModel = tiny;
    o.clipsInPlace = inPlace != 0;
    o.splitFoliage = foliage != 0;
    o.clipList = list != 0;
    o.clipsContaining.clear();
    if (const size_t names = key.find('\t', tab + 1); names != std::string::npos) {
        for (size_t at = names + 1; at <= key.size();) {
            const size_t end = std::min(key.find(kClipSeparator, at), key.size());
            if (end > at) o.clipsContaining.push_back(key.substr(at, end - at));
            at = end + 1;
        }
    }
    return true;
}

// What loadModel does before the materials: the file, then the model cache or the parse (and the cache written).
bool readAndParse(const std::string& path, const ModelLoadOptions& options, std::vector<uint8_t>& bytes, modelcache::Baked& baked) {
    std::string readError;
    if (!cooked::readAssetFile(path, bytes, &readError)) return false;
    const std::string cachePath = modelcache::pathFor(path, bytes, options);
    if (cachePath.empty() || !modelcache::read(cachePath, baked)) {
        baked = parseUfbx(path, bytes, options);
        if (!cachePath.empty()) modelcache::write(cachePath, baked);
    }
    return true;
}

void workerLoop() {
    Prefetch& p = state();
    for (;;) {
        Entry* e = nullptr;
        {
            std::unique_lock<std::mutex> lock(p.mutex);
            while (!p.stopping && !p.queue.empty()) {
                const auto it = p.entries.find(p.queue.front());
                p.queue.pop_front();
                if (it != p.entries.end() && it->second->state == Entry::State::Queued) {
                    e = it->second.get();
                    e->state = Entry::State::Running;
                    break;
                }
            }
            if (!e) return; // the list is done (or the program is ending)
        }
        bool ok = false;
        try {
            ok = readAndParse(e->path, e->options, e->bytes, e->baked);
        } catch (...) {
            ok = false; // loadModel parses it again on its own thread and reports the error the usual way
        }
        {
            std::lock_guard<std::mutex> lock(p.mutex);
            e->state = ok ? Entry::State::Done : Entry::State::Failed;
        }
        p.changed.notify_all();
    }
}

int workerCount() {
    const char* v = std::getenv("KHY_MODEL_PREFETCH");
    if (v && *v) return std::max(0, khy::toInt(v));
    return std::max(1, static_cast<int>(std::thread::hardware_concurrency()) / 2);
}

} // namespace

std::string listFile(const std::string& game) {
    if (workerCount() == 0) return {};
    const std::string dir = modelcache::folder();
    if (dir.empty()) return {};
    char name[48];
    std::snprintf(name, sizeof name, "start-%016llx.prefetch", static_cast<unsigned long long>(hash64(game.data(), game.size())));
    return (fs::path(dir) / name).string();
}

std::string keyFor(const std::string& path, const ModelLoadOptions& o) {
    char tail[96];
    std::snprintf(tail, sizeof tail, "\t%d %d %g %d %g %d %d %d", o.loadAnimations ? 1 : 0, o.allowNoMeshes ? 1 : 0,
                  static_cast<double>(o.animationSampleRate), o.fixUnitMismatch ? 1 : 0, static_cast<double>(o.tinyModel),
                  o.clipsInPlace ? 1 : 0, o.splitFoliage ? 1 : 0, o.clipList ? 1 : 0);
    std::string key = path + tail;
    for (size_t i = 0; i < o.clipsContaining.size(); ++i) key += (i == 0 ? '\t' : kClipSeparator) + o.clipsContaining[i];
    return key;
}

void note(const std::string& key) {
    Prefetch& p = state();
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.recording && p.askedSet.insert(key).second) p.asked.push_back(key);
}

bool take(const std::string& key, std::vector<uint8_t>& bytes, modelcache::Baked& baked) {
    Prefetch& p = state();
    std::unique_lock<std::mutex> lock(p.mutex);
    const auto it = p.entries.find(key);
    if (it == p.entries.end()) return false;
    Entry* e = it->second.get();
    if (e->state == Entry::State::Queued) { // not started: the caller is faster doing it now than waiting
        p.entries.erase(it);
        return false;
    }
    const auto waitFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
    p.changed.wait(lock, [e] { return e->state == Entry::State::Done || e->state == Entry::State::Failed; });
    p.waitedMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - waitFrom).count();
    const bool ok = e->state == Entry::State::Done;
    if (ok) {
        ++p.served;
        bytes = std::move(e->bytes);
        baked = std::move(e->baked);
    }
    p.entries.erase(key);
    return ok;
}

int start(const std::string& file) {
    Prefetch& p = state();
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        p.recording = !file.empty();
        for (double& ms : p.partMs) ms = 0.0;
    }
    if (file.empty()) return 0;
    isolation::ifstream in(file);
    if (!in) return 0;
    std::vector<std::unique_ptr<Entry>> list;
    std::vector<std::string> keys;
    for (std::string line; std::getline(in, line) && keys.size() < 512;) {
        auto e = std::make_unique<Entry>();
        if (!fromKey(line, e->path, e->options)) continue;
        keys.push_back(line);
        list.push_back(std::move(e));
    }
    if (keys.empty()) return 0;
    const int threads = std::min<int>(workerCount(), static_cast<int>(keys.size()));
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        for (size_t i = 0; i < keys.size(); ++i) {
            if (p.entries.count(keys[i])) continue;
            p.entries[keys[i]] = std::move(list[i]);
            p.queue.push_back(keys[i]);
        }
        p.queued = static_cast<int>(p.queue.size());
        p.served = 0;
        p.waitedMs = 0.0;
    }
    for (int i = 0; i < threads; ++i) p.workers.emplace_back(workerLoop);
    log::get("Models")->info("prefetching {} model(s) of the last start on {} thread(s) (KHY_MODEL_PREFETCH=0: off)", keys.size(), threads);
    return static_cast<int>(keys.size());
}

void addTime(LoadPart part, double ms) {
    const int i = static_cast<int>(part);
    if (i < 0 || i >= static_cast<int>(LoadPart::Count)) return;
    Prefetch& p = state();
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.recording) p.partMs[i] += ms;
}

double timeMs(LoadPart part) {
    const int i = static_cast<int>(part);
    if (i < 0 || i >= static_cast<int>(LoadPart::Count)) return 0.0;
    Prefetch& p = state();
    std::lock_guard<std::mutex> lock(p.mutex);
    return p.partMs[i];
}

std::string timesText() {
    static const char* const names[] = { "parse", "materials", "textures", "meshes" };
    static_assert(std::size(names) == static_cast<size_t>(LoadPart::Count));
    Prefetch& p = state();
    std::lock_guard<std::mutex> lock(p.mutex);
    std::string text;
    for (size_t i = 0; i < std::size(names); ++i)
        text += (i ? ", " : "") + std::string(names[i]) + " " + std::to_string(std::llround(p.partMs[i])) + " ms";
    return text;
}

int finishStart(const std::string& file) {
    Prefetch& p = state();
    std::vector<std::string> asked;
    int queued = 0, served = 0;
    double waitedMs = 0.0;
    bool times = false;
    // (before recording stops: timesText reads the sums)
    const std::string timeText = timesText();
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        if (!p.recording) return 0;
        queued = p.queued;
        times = true;
        served = p.served;
        waitedMs = p.waitedMs;
        p.recording = false;
        p.stopping = true; // queued ones nobody asked for are not started
        asked = std::move(p.asked);
        p.askedSet.clear();
    }
    for (std::thread& t : p.workers) t.join();
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        p.workers.clear();
        p.entries.clear(); // prefetched but never asked for: dropped
        p.queue.clear();
        p.stopping = false;
    }
    if (queued > 0)
        log::get("Models")->info("prefetch: {} of {} model(s) were read and parsed ahead; the loads waited {:.0f} ms on the workers", served,
                                 queued, waitedMs);
    if (times) log::get("Models")->info("model loads of the start, main thread: {}", timeText);
    if (file.empty() || asked.empty()) return 0;
    std::error_code ec;
    fs::create_directories(fs::path(file).parent_path(), ec);
    std::string text;
    for (const std::string& k : asked) text += k + "\n";
    if (!modelcache::writeAtomically(file, std::vector<uint8_t>(text.begin(), text.end()))) return 0;
    return static_cast<int>(asked.size());
}

} // namespace modelprefetch

ModelData loadModel(const std::string& path, const ModelLoadOptions& options) {
    {
        const std::string ext = toLower(fs::path(path).extension().string());
        // A VRM avatar is a glTF binary with its own extension.
        if (ext == ".gltf" || ext == ".glb" || ext == ".vrm") {
            ModelData model = detail::loadGltfModel(path, options);
            applyPartOptions(model, options);
            return model;
        }
        if (ext == ".bvh") return loadBvh(path); // motion capture: a skeleton and its clip (khy/Mocap.h)
    }
    // Through khy::cooked so cooked art (docs/COOKED_ART.md) loads too;
    // the file name still resolves external files next to it.
    std::vector<uint8_t> bytes;
    modelcache::Baked baked;
    // Read and parsed already on a worker since the program started (khy/ModelPrefetch.h)?
    const std::string prefetchKey = modelprefetch::keyFor(path, options);
    modelprefetch::note(prefetchKey);
    const auto parseFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
    if (!modelprefetch::take(prefetchKey, bytes, baked)) {
        std::string readError;
        if (!cooked::readAssetFile(path, bytes, &readError)) throw std::runtime_error("loadModel: " + readError);

        // A file loaded before with the same options: its meshes and clips from
        // the model cache instead of parsing it again (docs/OPTIMIZATION.md #53).
        const std::string cachePath = modelcache::pathFor(path, bytes, options);
        if (cachePath.empty() || !modelcache::read(cachePath, baked)) {
            baked = parseUfbx(path, bytes, options);
            if (!cachePath.empty()) modelcache::write(cachePath, baked);
        }
    }

    const auto materialsFrom = std::chrono::steady_clock::now();
    modelprefetch::addTime(modelprefetch::LoadPart::Parse, std::chrono::duration<double, std::milli>(materialsFrom - parseFrom).count());
    ModelData model = std::move(baked.model);
    model.sourcePath = path;
    const std::vector<fs::path> searchDirs = detail::textureSearchDirs(path, options);
    for (const modelcache::SourceMaterial& m : baked.materials) model.materials.push_back(resolveMaterial(m, path, searchDirs, options));
    if (model.materials.empty()) {
        ModelMaterial def;
        def.name = "default";
        model.materials.push_back(def);
    }
    modelprefetch::addTime(modelprefetch::LoadPart::Materials,
                           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - materialsFrom).count());
    applyPartOptions(model, options);
    return model;
}

std::vector<glm::mat4> computeRestPose(const ModelData& model) {
    std::vector<glm::mat4> world(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) {
        int p = model.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * model.bones[b].localRest : model.bones[b].localRest;
    }
    return world;
}

int makeClipsInPlace(ModelData& model, float minTravel) {
    const size_t bones = model.bones.size();
    if (bones == 0 || model.animations.empty()) return 0;
    std::vector<int> depth(bones, 0);
    for (size_t b = 0; b < bones; ++b) depth[b] = model.bones[b].parent >= 0 ? depth[static_cast<size_t>(model.bones[b].parent)] + 1 : 0;
    if (minTravel < 0.0f) {
        const std::vector<glm::mat4> rest = computeRestPose(model);
        glm::vec3 lo(rest[0][3]), hi(rest[0][3]);
        for (const glm::mat4& m : rest) {
            lo = glm::min(lo, glm::vec3(m[3]));
            hi = glm::max(hi, glm::vec3(m[3]));
        }
        minTravel = 0.04f * std::max(glm::length(hi - lo), 1e-3f);
    }
    auto worldOf = [&](const std::vector<glm::mat4>& locals) {
        std::vector<glm::mat4> w(bones);
        for (size_t b = 0; b < bones; ++b) {
            const int p = model.bones[b].parent;
            w[b] = p >= 0 ? w[static_cast<size_t>(p)] * locals[b] : locals[b];
        }
        return w;
    };
    int changed = 0;
    for (ModelAnimation& anim : model.animations) {
        if (anim.frames.size() < 2 || anim.frames.front().size() != bones || anim.frames.back().size() != bones) continue;
        const std::vector<glm::mat4> first = worldOf(anim.frames.front()), last = worldOf(anim.frames.back());
        int mover = -1;
        glm::vec3 travel(0.0f);
        for (size_t b = 0; b < bones; ++b) {
            glm::vec3 d = glm::vec3(last[b][3]) - glm::vec3(first[b][3]);
            d.y = 0.0f;
            if (glm::length(d) <= minTravel) continue;
            // Its own translation must carry the travel, not a turning
            // parent swinging it round (a turn-in-place clip).
            const int p = model.bones[b].parent;
            const glm::mat4 parentFirst = p >= 0 ? first[static_cast<size_t>(p)] : glm::mat4(1.0f);
            glm::vec3 own = glm::vec3(parentFirst * glm::vec4(glm::vec3(anim.frames.back()[b][3]), 1.0f)) - glm::vec3(first[b][3]);
            own.y = 0.0f;
            if (glm::length(own) <= minTravel * 0.5f) continue;
            if (mover < 0 || depth[b] < depth[static_cast<size_t>(mover)]) {
                mover = static_cast<int>(b);
                travel = d;
            }
        }
        if (mover < 0) continue;
        // Frame by frame, the drift so far comes off the mover's position
        // (in its parent's space for that frame, which may be animated).
        const int parent = model.bones[static_cast<size_t>(mover)].parent;
        const float lastFrame = static_cast<float>(anim.frames.size() - 1);
        for (size_t f = 0; f < anim.frames.size(); ++f) {
            std::vector<glm::mat4>& locals = anim.frames[f];
            glm::mat4 parentWorld(1.0f);
            if (parent >= 0) parentWorld = worldOf(locals)[static_cast<size_t>(parent)];
            glm::mat4& local = locals[static_cast<size_t>(mover)];
            const glm::vec3 drift = travel * (static_cast<float>(f) / lastFrame);
            const glm::vec3 at = glm::vec3(parentWorld * glm::vec4(glm::vec3(local[3]), 1.0f)) - drift;
            local[3] = glm::vec4(glm::vec3(glm::inverse(parentWorld) * glm::vec4(at, 1.0f)), 1.0f);
        }
        ++changed;
    }
    return changed;
}

std::vector<glm::mat4> computeSkinMatrices(const ModelData& model, const std::vector<glm::mat4>& locals) {
    std::vector<glm::mat4> world(model.bones.size()), skin(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) {
        int p = model.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * locals[b] : locals[b];
        skin[b] = world[b] * model.bones[b].inverseBind;
    }
    return skin;
}

void skinVertex(const ModelVertex& in, const std::vector<glm::mat4>& skinMatrices, glm::vec3& outPosition, glm::vec3& outNormal) {
    glm::vec3 p(0.0f), n(0.0f);
    for (int w = 0; w < 4; ++w) {
        float weight = in.weights[w];
        if (weight <= 0.0f || in.joints[w] >= skinMatrices.size()) continue;
        const glm::mat4& m = skinMatrices[in.joints[w]];
        p += weight * glm::vec3(m * glm::vec4(in.position, 1.0f));
        n += weight * glm::mat3(m) * in.normal;
    }
    float len = glm::length(n);
    outPosition = p;
    outNormal = len > 1e-8f ? n / len : in.normal;
}

bool flattenToRestPose(ModelData& model) {
    if (model.bones.empty() || !model.animations.empty()) return false;
    for (const ModelMesh& m : model.meshes)
        if (!m.morphs.empty()) return false;
    std::vector<glm::mat4> locals(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) locals[b] = model.bones[b].localRest;
    const std::vector<glm::mat4> rest = computeSkinMatrices(model, locals);
    for (ModelMesh& m : model.meshes) {
        if (!m.skinned) continue;
        for (ModelVertex& v : m.vertices) {
            if (v.weights != glm::vec4(0.0f)) skinVertex(v, rest, v.position, v.normal);
            v.joints = glm::uvec4(0u);
            v.weights = glm::vec4(0.0f);
        }
        m.skinned = false;
    }
    model.bones.clear();
    return true;
}

} // namespace khy
