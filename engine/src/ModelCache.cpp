#include "khy/ModelCache.h"
#include "khy/Isolation.h"

#include "khy/CookedFile.h"
#include "khy/Hash.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <type_traits>

namespace khy::modelcache {

namespace {

namespace fs = std::filesystem;

// Bump when loadModel's output for the same file and options changes, or the
// layout below does: every older cached model is then a miss.
constexpr uint32_t kVersion = 8; // 2: ModelMesh::foliage, 3: clip lists (<file>.khy-clips.json), 4: rigid parts on bones, clip files of plain nodes, 5: skins bound in another pose, 6: blend shape weights in clips, 7: texture paths as the file writes them (6 kept them joined to the folder first loaded from), 8: ufbx 0.25 (smoothing groups above the first eight)
constexpr char kMagic[8] = { 'K', 'H', 'Y', 'M', 'O', 'D', 'E', 'L' };

static_assert(std::is_trivially_copyable_v<ModelVertex> && sizeof(ModelVertex) == 64, "bump kVersion when ModelVertex changes");
static_assert(std::is_trivially_copyable_v<glm::mat4> && sizeof(glm::mat4) == 64);

struct Writer {
    std::vector<uint8_t> b;
    void raw(const void* p, size_t n) {
        const size_t o = b.size();
        b.resize(o + n);
        if (n) std::memcpy(b.data() + o, p, n);
    }
    template <class T> void pod(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        raw(&v, sizeof v);
    }
    void count(size_t n) { pod(static_cast<uint64_t>(n)); }
    void str(const std::string& s) {
        count(s.size());
        raw(s.data(), s.size());
    }
    template <class T> void array(const std::vector<T>& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        count(v.size());
        raw(v.data(), v.size() * sizeof(T));
    }
};

// Every read is checked against what is left, so a damaged file is a miss,
// never a crash or a huge allocation.
struct Reader {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    bool raw(void* out, size_t n) {
        if (!ok || static_cast<size_t>(end - p) < n) return ok = false;
        if (n) std::memcpy(out, p, n);
        p += n;
        return true;
    }
    template <class T> bool pod(T& v) { return raw(&v, sizeof v); }
    // A count of items at least `itemBytes` each: never more than the bytes left could hold.
    bool count(size_t& n, size_t itemBytes) {
        uint64_t v = 0;
        if (!pod(v)) return false;
        if (itemBytes > 0 && v > static_cast<uint64_t>(end - p) / itemBytes) return ok = false;
        if (itemBytes == 0 && v > (uint64_t(1) << 32)) return ok = false;
        n = static_cast<size_t>(v);
        return true;
    }
    bool str(std::string& s) {
        size_t n = 0;
        if (!count(n, 1)) return false;
        s.assign(reinterpret_cast<const char*>(p), n);
        p += n;
        return true;
    }
    template <class T> bool array(std::vector<T>& v) {
        size_t n = 0;
        if (!count(n, sizeof(T))) return false;
        v.resize(n);
        return raw(v.data(), n * sizeof(T));
    }
};

void putTexture(Writer& w, const TextureRef& t) {
    w.str(t.filename);
    w.str(t.relative);
}
bool getTexture(Reader& r, TextureRef& t) { return r.str(t.filename) && r.str(t.relative); }

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

namespace {
// G376 (BUILD 64bfb2a0a: CB's first start with an empty cache folder took 3.6-4.1 s, the next ones 1.4 s): an exported
// game may carry its caches, warmed on the machine that packed it, in "<program folder>/cache-seed" (the start's model
// list, the shape fits, the cut parts, the textures: everything under its own cache folder). The first time the folder
// is asked for, each seed file not here yet is copied in; a file already here is kept. KHY_CACHE_SEED=0 skips it.
void seedOnce(const std::string& gameDir) {
    static std::once_flag once;
    std::call_once(once, [&gameDir] {
        if (const char* v = std::getenv("KHY_CACHE_SEED"); v && std::string_view(v) == "0") return;
        const char* program = runtimeBasePath();
        if (!program) return;
        std::error_code ec;
        const fs::path seed = fs::path(reinterpret_cast<const char8_t*>(program)) / "cache-seed";
        if (!fs::is_directory(seed, ec)) return;
        const fs::path to = fs::path(reinterpret_cast<const char8_t*>(gameDir.c_str()));
        int copied = 0, kept = 0;
        for (auto it = fs::recursive_directory_iterator(seed, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const fs::path rel = fs::relative(it->path(), seed, ec);
            if (ec || rel.empty()) continue;
            const fs::path dst = to / rel;
            if (fs::exists(dst, ec)) {
                ++kept;
                continue;
            }
            fs::create_directories(dst.parent_path(), ec);
            if (fs::copy_file(it->path(), dst, ec) && !ec) ++copied;
            ec.clear();
        }
        log::get("Assets")->info("cache seed: {} file(s) copied from the program's cache-seed, {} already here", copied, kept);
    });
}
} // namespace

std::string folder() {
    if (const char* v = std::getenv("KHY_MODEL_CACHE"); v && *v) return std::string(v) == "0" ? std::string() : std::string(v);
    const std::string base = platform::userCacheDir();
    if (base.empty()) return std::string();
    const std::string own = exportedCacheName(); // an exported game has caches of its own (khy/RuntimeFolder.h)
    if (!own.empty()) seedOnce(base + "/khymera-engine/" + own);
    return base + "/khymera-engine" + (own.empty() ? std::string() : "/" + own) + "/models";
}

std::string pathFor(const std::string& modelPath, const std::vector<uint8_t>& bytes, const ModelLoadOptions& options) {
    // FBX only: glTF already loads about as fast as the cache would, and an
    // OBJ's .mtl lives in another file whose changes the key wouldn't see.
    if (lower(fs::path(modelPath).extension().string()) != ".fbx") return {};
    const std::string dir = folder();
    // Cooked art stays out of the cache: `bytes` is what was read (already decrypted), so the file itself says.
    if (dir.empty() || cooked::isCooked(bytes) || cooked::isCookedFile(modelPath)) return {};
    // The options that change the meshes, skeleton or clips. Texture options
    // don't: textures are resolved after the cache.
    Writer key;
    key.pod(kVersion);
    key.pod(static_cast<uint8_t>(options.loadAnimations));
    key.pod(static_cast<uint8_t>(options.allowNoMeshes));
    key.pod(options.animationSampleRate);
    key.pod(static_cast<uint8_t>(options.fixUnitMismatch));
    key.pod(options.tinyModel);
    key.pod(static_cast<uint8_t>(options.clipsInPlace));
    key.pod(static_cast<uint8_t>(options.splitFoliage));
    key.pod(static_cast<uint8_t>(options.clipList));
    // Only some clips sampled: a different model too (nothing added without a list, so older entries stay good).
    if (!options.clipsContaining.empty()) {
        key.pod(static_cast<uint64_t>(options.clipsContaining.size()));
        for (const std::string& part : options.clipsContaining) {
            key.pod(static_cast<uint64_t>(part.size()));
            key.raw(part.data(), part.size());
        }
    }
    // The clip list cuts the clips: a changed list is a different model.
    if (options.clipList) {
        isolation::ifstream list(clipListPath(modelPath), std::ios::binary);
        const std::string text{ std::istreambuf_iterator<char>(list), std::istreambuf_iterator<char>() };
        key.pod(static_cast<uint64_t>(text.size()));
        key.raw(text.data(), text.size());
    }
    const uint64_t h = hash64(bytes.data(), bytes.size(), hash64(key.b.data(), key.b.size()));
    char name[32];
    std::snprintf(name, sizeof name, "%016llx.kkm", static_cast<unsigned long long>(h));
    return (fs::path(dir) / name).string();
}

std::vector<uint8_t> serialize(const Baked& baked) {
    Writer w;
    w.raw(kMagic, sizeof kMagic);
    w.pod(kVersion);
    const ModelData& m = baked.model;
    w.pod(m.boundsMin);
    w.pod(m.boundsMax);
    w.count(baked.materials.size());
    for (const SourceMaterial& s : baked.materials) {
        w.str(s.name);
        w.pod(s.baseColor);
        putTexture(w, s.albedo);
        putTexture(w, s.normal);
        putTexture(w, s.roughnessMap);
        putTexture(w, s.metallicMap);
        const uint8_t flags = static_cast<uint8_t>((s.pbr ? 1 : 0) | (s.hasRoughness ? 2 : 0) | (s.hasMetallic ? 4 : 0));
        w.pod(flags);
        w.pod(s.roughness);
        w.pod(s.metallic);
    }
    w.count(m.meshes.size());
    for (const ModelMesh& mesh : m.meshes) {
        w.str(mesh.name);
        w.array(mesh.vertices);
        w.array(mesh.indices);
        w.pod(mesh.material);
        w.pod(static_cast<uint8_t>(mesh.skinned));
        w.pod(static_cast<uint8_t>(mesh.foliage));
        w.count(mesh.morphs.size());
        for (const ModelMorphTarget& t : mesh.morphs) {
            w.str(t.name);
            w.array(t.vertices);
            w.array(t.positions);
            w.array(t.normals);
        }
        w.array(mesh.morphWeights);
    }
    w.count(m.bones.size());
    for (const ModelBone& b : m.bones) {
        w.str(b.name);
        w.pod(static_cast<int32_t>(b.parent));
        w.pod(b.localRest);
        w.pod(b.inverseBind);
    }
    w.count(m.animations.size());
    for (const ModelAnimation& a : m.animations) {
        w.str(a.name);
        w.pod(a.duration);
        w.pod(a.sampleRate);
        w.count(a.frames.size());
        for (const auto& f : a.frames) w.array(f);
        w.count(a.morphNames.size());
        for (const std::string& name : a.morphNames) w.str(name);
        w.count(a.morphFrames.size());
        for (const auto& f : a.morphFrames) w.array(f);
    }
    return std::move(w.b);
}

bool deserialize(const std::vector<uint8_t>& bytes, Baked& out) {
    Reader r{ bytes.data(), bytes.data() + bytes.size() };
    char magic[8];
    uint32_t version = 0;
    if (!r.raw(magic, sizeof magic) || std::memcmp(magic, kMagic, sizeof kMagic) != 0 || !r.pod(version) || version != kVersion) return false;
    Baked b;
    ModelData& m = b.model;
    r.pod(m.boundsMin);
    r.pod(m.boundsMax);
    size_t n = 0;
    if (!r.count(n, 8)) return false;
    b.materials.resize(n);
    for (SourceMaterial& s : b.materials) {
        uint8_t flags = 0;
        if (!(r.str(s.name) && r.pod(s.baseColor) && getTexture(r, s.albedo) && getTexture(r, s.normal) && getTexture(r, s.roughnessMap) &&
              getTexture(r, s.metallicMap) && r.pod(flags) && r.pod(s.roughness) && r.pod(s.metallic)))
            return false;
        s.pbr = flags & 1;
        s.hasRoughness = flags & 2;
        s.hasMetallic = flags & 4;
    }
    if (!r.count(n, 8)) return false;
    m.meshes.resize(n);
    for (ModelMesh& mesh : m.meshes) {
        uint8_t skinned = 0, foliage = 0;
        if (!(r.str(mesh.name) && r.array(mesh.vertices) && r.array(mesh.indices) && r.pod(mesh.material) && r.pod(skinned) && r.pod(foliage)))
            return false;
        if (foliage > static_cast<uint8_t>(FoliagePart::Trunk)) return false;
        mesh.skinned = skinned != 0;
        mesh.foliage = static_cast<FoliagePart>(foliage);
        if (!r.count(n, 8)) return false;
        mesh.morphs.resize(n);
        for (ModelMorphTarget& t : mesh.morphs)
            if (!(r.str(t.name) && r.array(t.vertices) && r.array(t.positions) && r.array(t.normals))) return false;
        if (!r.array(mesh.morphWeights)) return false;
    }
    if (!r.count(n, 8)) return false;
    m.bones.resize(n);
    for (ModelBone& bone : m.bones) {
        int32_t parent = -1;
        if (!(r.str(bone.name) && r.pod(parent) && r.pod(bone.localRest) && r.pod(bone.inverseBind))) return false;
        bone.parent = parent;
    }
    if (!r.count(n, 8)) return false;
    m.animations.resize(n);
    for (ModelAnimation& a : m.animations) {
        if (!(r.str(a.name) && r.pod(a.duration) && r.pod(a.sampleRate) && r.count(n, 8))) return false;
        a.frames.resize(n);
        for (auto& f : a.frames)
            if (!r.array(f)) return false;
        if (!r.count(n, 8)) return false;
        a.morphNames.resize(n);
        for (std::string& name : a.morphNames)
            if (!r.str(name)) return false;
        if (!r.count(n, 8)) return false;
        a.morphFrames.resize(n);
        for (auto& f : a.morphFrames)
            if (!r.array(f)) return false;
    }
    if (!r.ok || r.p != r.end) return false;
    // Indices that point past what was read would crash the renderer later.
    for (const ModelMesh& mesh : m.meshes) {
        if (!b.materials.empty() ? mesh.material >= b.materials.size() : mesh.material != 0) return false;
        for (uint32_t i : mesh.indices)
            if (i >= mesh.vertices.size()) return false;
        // And so would a joint past the skeleton (each vertex's bone matrix), or a morph past the mesh.
        if (mesh.skinned)
            for (const ModelVertex& v : mesh.vertices)
                for (int k = 0; k < 4; ++k)
                    if (v.joints[k] >= std::max<size_t>(m.bones.size(), 1)) return false;
        for (const ModelMorphTarget& t : mesh.morphs) {
            if (t.positions.size() != t.vertices.size() || (!t.normals.empty() && t.normals.size() != t.vertices.size())) return false;
            for (uint32_t i : t.vertices)
                if (i >= mesh.vertices.size()) return false;
        }
    }
    for (const ModelAnimation& a : m.animations) {
        for (const auto& f : a.frames)
            if (f.size() != m.bones.size()) return false;
        for (const auto& f : a.morphFrames)
            if (f.size() != a.morphNames.size()) return false;
    }
    for (size_t i = 0; i < m.bones.size(); ++i)
        if (m.bones[i].parent >= static_cast<int>(i)) return false;
    out = std::move(b);
    return true;
}

std::vector<uint8_t> readAll(const std::string& path) {
    isolation::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const std::streamoff size = in.tellg();
    if (size <= 0) return {};
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size)) return {};
    return bytes;
}

bool writeAtomically(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    // Two threads may write the same file at once: each its own temporary.
    const std::string tmp = path + ".tmp" + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id()) & 0xFFFFFF);
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            out.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

namespace {

constexpr char kLodMagic[8] = { 'K', 'H', 'Y', 'L', 'O', 'D', 'S', '1' };
// The level files' own version on top of kVersion (bump it when buildLodChain changes, so loaded models stay cached):
// 1: task 194, levels never collapse across a normal or UV seam (simplifyIndicesKeepSeams).
// 2: task 194b, flat-shaded parts get faceted levels (simplifyIndicesFaceted) again.
// 3: task 194b round 2, auto-smoothed parts too (faceted tried whenever the seam-keeping level falls short).
constexpr uint32_t kLodVersion = 3;

bool readLods(const std::vector<uint8_t>& bytes, size_t vertexCount, std::vector<LodLevel>& out) {
    Reader r{ bytes.data(), bytes.data() + bytes.size() };
    char magic[8];
    uint32_t version = 0;
    size_t n = 0;
    if (!r.raw(magic, sizeof magic) || std::memcmp(magic, kLodMagic, sizeof magic) != 0 || !r.pod(version) || version != kVersion * 1000u + kLodVersion || !r.count(n, 20))
        return false;
    std::vector<LodLevel> chain(n);
    for (LodLevel& l : chain) {
        if (!(r.pod(l.ratio) && r.pod(l.error) && r.pod(l.switchBelow) && r.array(l.indices))) return false;
        if (l.indices.size() % 3 != 0) return false;
        for (uint32_t i : l.indices)
            if (i >= vertexCount) return false;
    }
    if (r.p != r.end) return false;
    out = std::move(chain);
    return true;
}

} // namespace

std::vector<LodLevel> lodChain(const ModelMesh& mesh, const LodSettings& settings) {
    const std::string dir = folder();
    // Under minTriangles there is nothing to build, and nothing worth a file.
    if (dir.empty() || mesh.indices.size() / 3 < settings.minTriangles) return buildLodChain(mesh, settings);
    Writer key;
    key.pod(kVersion);
    key.pod(kLodVersion);
    key.array(settings.ratios);
    key.array(settings.errors);
    key.pod(settings.minTriangles);
    key.pod(settings.minReduction);
    key.pod(settings.pixelTolerance);
    key.pod(settings.referenceHeight);
    key.pod(settings.faceted);
    key.array(settings.maxBadShare);
    key.array(settings.facetedDegrees);
    uint64_t h = hash64(key.b.data(), key.b.size());
    h = hash64(mesh.vertices.data(), mesh.vertices.size() * sizeof(ModelVertex), h);
    h = hash64(mesh.indices.data(), mesh.indices.size() * sizeof(uint32_t), h);
    char name[32];
    std::snprintf(name, sizeof name, "%016llx.kkl", static_cast<unsigned long long>(h));
    const std::string path = (fs::path(dir) / name).string();

    std::vector<LodLevel> chain;
    if (readLods(readAll(path), mesh.vertices.size(), chain)) return chain;
    chain = buildLodChain(mesh, settings);
    Writer w;
    w.raw(kLodMagic, sizeof kLodMagic);
    w.pod(kVersion * 1000u + kLodVersion);
    w.count(chain.size());
    for (const LodLevel& l : chain) {
        w.pod(l.ratio);
        w.pod(l.error);
        w.pod(l.switchBelow);
        w.array(l.indices);
    }
    writeAtomically(path, w.b);
    return chain;
}

bool read(const std::string& path, Baked& out) { return deserialize(readAll(path), out); }

bool write(const std::string& path, const Baked& baked) { return writeAtomically(path, serialize(baked)); }

} // namespace khy::modelcache
