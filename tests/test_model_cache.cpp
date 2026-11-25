#include "kke/CookedFile.h"
#include "kke/Isolation.h"
#include "kke/ModelAsset.h"
#include "kke/ModelCache.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
using kke::modelcache::Baked;
using kke::modelcache::SourceMaterial;

namespace {

// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}

// Points the model cache at a fresh folder for one test, and back after.
struct CacheFolder {
    fs::path dir;
    std::string old;
    explicit CacheFolder(const char* name) : dir(fs::temp_directory_path() / name) {
        fs::remove_all(dir);
        if (const char* v = std::getenv("KKE_MODEL_CACHE")) old = v;
        setEnv("KKE_MODEL_CACHE", dir.string());
    }
    ~CacheFolder() {
        setEnv("KKE_MODEL_CACHE", old);
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    size_t files() const {
        size_t n = 0;
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(dir, ec)) n += e.path().extension() == ".kkm";
        return n;
    }
};

std::vector<uint8_t> readBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

void expectSameModel(const kke::ModelData& a, const kke::ModelData& b) {
    ASSERT_EQ(a.meshes.size(), b.meshes.size());
    for (size_t i = 0; i < a.meshes.size(); ++i) {
        const kke::ModelMesh &x = a.meshes[i], &y = b.meshes[i];
        EXPECT_EQ(x.name, y.name);
        EXPECT_EQ(x.material, y.material);
        EXPECT_EQ(x.skinned, y.skinned);
        EXPECT_EQ(x.foliage, y.foliage);
        EXPECT_EQ(x.indices, y.indices);
        ASSERT_EQ(x.vertices.size(), y.vertices.size());
        EXPECT_EQ(0, std::memcmp(x.vertices.data(), y.vertices.data(), x.vertices.size() * sizeof(kke::ModelVertex))) << "mesh " << i;
        ASSERT_EQ(x.morphs.size(), y.morphs.size());
        for (size_t t = 0; t < x.morphs.size(); ++t) {
            EXPECT_EQ(x.morphs[t].name, y.morphs[t].name);
            EXPECT_EQ(x.morphs[t].vertices, y.morphs[t].vertices);
            EXPECT_EQ(x.morphs[t].positions, y.morphs[t].positions);
            EXPECT_EQ(x.morphs[t].normals, y.morphs[t].normals);
        }
        EXPECT_EQ(x.morphWeights, y.morphWeights);
    }
    ASSERT_EQ(a.bones.size(), b.bones.size());
    for (size_t i = 0; i < a.bones.size(); ++i) {
        EXPECT_EQ(a.bones[i].name, b.bones[i].name);
        EXPECT_EQ(a.bones[i].parent, b.bones[i].parent);
        EXPECT_EQ(a.bones[i].localRest, b.bones[i].localRest);
        EXPECT_EQ(a.bones[i].inverseBind, b.bones[i].inverseBind);
    }
    ASSERT_EQ(a.animations.size(), b.animations.size());
    for (size_t i = 0; i < a.animations.size(); ++i) {
        EXPECT_EQ(a.animations[i].name, b.animations[i].name);
        EXPECT_EQ(a.animations[i].duration, b.animations[i].duration);
        EXPECT_EQ(a.animations[i].sampleRate, b.animations[i].sampleRate);
        EXPECT_EQ(a.animations[i].frames, b.animations[i].frames);
    }
    ASSERT_EQ(a.materials.size(), b.materials.size());
    for (size_t i = 0; i < a.materials.size(); ++i) {
        const kke::ModelMaterial &x = a.materials[i], &y = b.materials[i];
        EXPECT_EQ(x.name, y.name);
        EXPECT_EQ(x.baseColor, y.baseColor);
        EXPECT_EQ(x.metallic, y.metallic);
        EXPECT_EQ(x.roughness, y.roughness);
        EXPECT_EQ(x.albedoTexture, y.albedoTexture);
        EXPECT_EQ(x.albedoTextureOriginal, y.albedoTextureOriginal);
        EXPECT_EQ(x.normalTexture, y.normalTexture);
        EXPECT_EQ(x.roughnessTexture, y.roughnessTexture);
        EXPECT_EQ(x.metallicTexture, y.metallicTexture);
    }
    EXPECT_EQ(a.boundsMin, b.boundsMin);
    EXPECT_EQ(a.boundsMax, b.boundsMax);
    EXPECT_EQ(a.sourcePath, b.sourcePath);
}

// A one-triangle ASCII FBX whose material names `relative` (and, as an artist's file does, a path on their PC).
std::string texturedFbx(const std::string& relative) {
    return R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {
    FBXHeaderVersion: 1003
    FBXVersion: 7400
}
Objects:  {
    Geometry: 100, "Geometry::tri", "Mesh" {
        Vertices: *9 {
            a: 0,0,0,100,0,0,0,100,0
        }
        PolygonVertexIndex: *3 {
            a: 0,1,-3
        }
    }
    Model: 200, "Model::tri", "Mesh" {
    }
    Material: 300, "Material::stone", "" {
        ShadingModel: "lambert"
    }
    Texture: 400, "Texture::stone", "" {
        Type: "TextureVideoClip"
        FileName: "U:/Artist/Textures/Stone.psd"
        RelativeFilename: ")" + relative + R"("
    }
}
Connections:  {
    C: "OO",200,0
    C: "OO",100,200
    C: "OO",300,200
    C: "OP",400,300, "DiffuseColor"
}
)";
}

// The same model file in two places, as a game and its exported copy are: "first" holds its texture where the
// file points (assets/Textures), "second" holds it in the pack's own Textures folder.
struct TwoCopies {
    fs::path root, first, second, firstModel, secondModel, firstTexture, secondTexture;
    explicit TwoCopies(const char* name) : root(fs::temp_directory_path() / name) {
        fs::remove_all(root);
        first = root / "export" / "runtime";
        second = root / "game";
        const std::string fbx = texturedFbx("..\\..\\Textures\\Stone.png");
        firstModel = first / "assets" / "pack" / "FBX" / "wall.fbx";
        secondModel = second / "assets" / "pack" / "FBX" / "wall.fbx";
        firstTexture = first / "assets" / "Textures" / "Stone.png";
        secondTexture = second / "assets" / "pack" / "Textures" / "Stone.png";
        for (const fs::path& file : { firstModel, secondModel, firstTexture, secondTexture }) fs::create_directories(file.parent_path());
        std::ofstream(firstModel, std::ios::binary) << fbx;
        std::ofstream(secondModel, std::ios::binary) << fbx;
        std::ofstream(firstTexture, std::ios::binary) << "png";
        std::ofstream(secondTexture, std::ios::binary) << "png";
    }
    ~TwoCopies() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

// Every field the format holds, with values that are easy to get wrong.
Baked sample() {
    Baked b;
    SourceMaterial m;
    m.name = "Atlas";
    m.baseColor = { 0.5f, 0.25f, 0.125f };
    m.albedo = { "U:/Artist/Atlas_01.png", "Textures/Atlas_01.png" };
    m.normal = { "", "n.png" };
    m.pbr = true;
    m.hasRoughness = true;
    m.roughness = 0.3f;
    m.metallicMap = { "metal.png", "" };
    b.materials = { m, SourceMaterial{} };
    kke::ModelMesh mesh;
    mesh.name = "Body";
    mesh.material = 1;
    mesh.skinned = true;
    mesh.foliage = kke::FoliagePart::Leaves;
    for (int i = 0; i < 4; ++i) {
        kke::ModelVertex v;
        v.position = { float(i), -float(i), 0.5f };
        v.joints = { 0u, 1u, 0u, 0u };
        v.weights = { 0.75f, 0.25f, 0.0f, 0.0f };
        mesh.vertices.push_back(v);
    }
    mesh.indices = { 0, 1, 2, 2, 3, 0 };
    kke::ModelMorphTarget t;
    t.name = "smile";
    t.vertices = { 1, 3 };
    t.positions = { { 0, 0.1f, 0 }, { 0, 0.2f, 0 } };
    mesh.morphs.push_back(t);
    mesh.morphWeights = { 0.5f };
    b.model.meshes.push_back(mesh);
    kke::ModelBone root, child;
    root.name = "root";
    child.name = "spine";
    child.parent = 0;
    child.localRest[3] = glm::vec4(0, 1, 0, 1);
    b.model.bones = { root, child };
    kke::ModelAnimation a;
    a.name = "Walk";
    a.duration = 1.0f / 15.0f;
    a.frames = { { glm::mat4(1.0f), glm::mat4(2.0f) }, { glm::mat4(3.0f), glm::mat4(4.0f) }, { glm::mat4(5.0f), glm::mat4(6.0f) } };
    b.model.animations.push_back(a);
    b.model.boundsMin = { -1, 0, -1 };
    b.model.boundsMax = { 1, 2, 1 };
    return b;
}

} // namespace

TEST(ModelCache, RoundTripsEveryField) {
    const Baked in = sample();
    Baked out;
    ASSERT_TRUE(kke::modelcache::deserialize(kke::modelcache::serialize(in), out));
    expectSameModel(in.model, out.model);
    ASSERT_EQ(out.materials.size(), 2u);
    const SourceMaterial& m = out.materials[0];
    EXPECT_EQ(m.name, "Atlas");
    EXPECT_EQ(m.baseColor, in.materials[0].baseColor);
    EXPECT_EQ(m.albedo.filename, "U:/Artist/Atlas_01.png");
    EXPECT_EQ(m.albedo.relative, "Textures/Atlas_01.png");
    EXPECT_EQ(m.normal.relative, "n.png");
    EXPECT_TRUE(m.pbr && m.hasRoughness && !m.hasMetallic);
    EXPECT_EQ(m.roughness, 0.3f);
    EXPECT_EQ(m.metallicMap.filename, "metal.png");
    EXPECT_FALSE(out.materials[1].albedo.present());
}

// A file cut short or scribbled on is a miss, never a crash.
TEST(ModelCache, DamagedBytesAreAMiss) {
    const std::vector<uint8_t> good = kke::modelcache::serialize(sample());
    Baked out;
    for (size_t n = 0; n < good.size(); ++n) {
        const std::vector<uint8_t> cut(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(n));
        EXPECT_FALSE(kke::modelcache::deserialize(cut, out)) << "cut at " << n;
    }
    std::vector<uint8_t> longer = good;
    longer.push_back(0);
    EXPECT_FALSE(kke::modelcache::deserialize(longer, out));
    // Every byte flipped in turn: some flips still read (a vertex coordinate),
    // the rest are refused; none may crash or allocate wildly.
    for (size_t i = 0; i < good.size(); ++i) {
        std::vector<uint8_t> bad = good;
        bad[i] ^= 0xFF;
        Baked r;
        if (!kke::modelcache::deserialize(bad, r)) continue;
        for (const kke::ModelMesh& m : r.model.meshes) {
            for (uint32_t ix : m.indices) ASSERT_LT(ix, m.vertices.size());
        }
    }
}

TEST(ModelCache, OnlyPlainFbxIsCached) {
    CacheFolder cache("kke_model_cache_which");
    const std::vector<uint8_t> bytes = { 1, 2, 3, 4 };
    kke::ModelLoadOptions o;
    const std::string fbx = kke::modelcache::pathFor("a/b/Thing.FBX", bytes, o);
    EXPECT_EQ(fs::path(fbx).parent_path(), cache.dir);
    EXPECT_EQ(fs::path(fbx).extension(), ".kkm");
    EXPECT_TRUE(kke::modelcache::pathFor("a/b/thing.obj", bytes, o).empty());
    EXPECT_TRUE(kke::modelcache::pathFor("a/b/thing.glb", bytes, o).empty());
    std::vector<uint8_t> cooked(kke::cooked::kMagic, kke::cooked::kMagic + 8);
    cooked.resize(64, 0);
    EXPECT_TRUE(kke::modelcache::pathFor("a/b/thing.fbx", cooked, o).empty());
    // The options that change the result change the key; texture ones don't.
    kke::ModelLoadOptions noAnims;
    noAnims.loadAnimations = false;
    EXPECT_NE(kke::modelcache::pathFor("x.fbx", bytes, noAnims), fbx);
    kke::ModelLoadOptions textures;
    textures.textureSearchPaths = { "/somewhere" };
    textures.fallbackTexture = "atlas.png";
    EXPECT_EQ(kke::modelcache::pathFor("other/place.fbx", bytes, textures), fbx);
    setEnv("KKE_MODEL_CACHE", "0");
    EXPECT_TRUE(kke::modelcache::pathFor("a.fbx", bytes, o).empty());
}

// A cache hit still looks for the textures on this machine, with this load's
// options: the cached file keeps only what the model file said.
TEST(ModelCache, HitResolvesTexturesHere) {
    CacheFolder cache("kke_model_cache_textures");
    const fs::path dir = fs::temp_directory_path() / "kke_model_cache_textures_pack";
    fs::remove_all(dir);
    fs::create_directories(dir / "Textures");
    std::ofstream(dir / "Textures" / "Atlas_01.png") << "png";
    // Not an FBX ufbx could read: only the cache can make a model of it.
    const fs::path model = dir / "Prop.fbx";
    std::ofstream(model) << "this is not an fbx file";
    kke::ModelLoadOptions o;
    o.fallbackTexture = "fallback.png";
    o.atlasForUntextured = true;
    const std::string cached = kke::modelcache::pathFor(model.string(), readBytes(model), o);
    ASSERT_FALSE(cached.empty());
    Baked b = sample();
    b.materials[1].baseColor = glm::vec3(0.5f); // neutral, names no texture: gets the atlas
    ASSERT_TRUE(kke::modelcache::write(cached, b));

    const kke::ModelData d = kke::loadModel(model.string(), o);
    EXPECT_EQ(d.sourcePath, model.string());
    ASSERT_EQ(d.materials.size(), 2u);
    EXPECT_EQ(fs::path(d.materials[0].albedoTexture), dir / "Textures" / "Atlas_01.png");
    EXPECT_EQ(d.materials[0].albedoTextureOriginal, "U:/Artist/Atlas_01.png");
    EXPECT_EQ(d.materials[0].baseColor, glm::vec3(1.0f)); // textured: the colour was a tint
    EXPECT_EQ(d.materials[0].roughness, 0.3f);
    EXPECT_EQ(d.materials[1].albedoTexture, "fallback.png");
    EXPECT_EQ(d.meshes.size(), 1u);
    EXPECT_EQ(d.animations.size(), 1u);
    fs::remove_all(dir);
}

// The cache is shared by every copy of the same bytes: it must hold nothing about the folder the first copy was
// in (R7: a dungeon run from the source tree read, or missed, its textures in an old export folder).
TEST(ModelCache, ACopyElsewhereUsesItsOwnTextures) {
    CacheFolder cache("kke_model_cache_copies");
    const TwoCopies c("kke_model_cache_copies_art");
    const kke::ModelData there = kke::loadModel(c.firstModel.string());
    ASSERT_EQ(cache.files(), 1u);
    ASSERT_EQ(there.materials.size(), 1u);
    EXPECT_EQ(fs::path(there.materials[0].albedoTexture), c.firstTexture);

    const kke::ModelData here = kke::loadModel(c.secondModel.string()); // a hit: the same bytes
    ASSERT_EQ(cache.files(), 1u);
    ASSERT_EQ(here.materials.size(), 1u);
    EXPECT_EQ(fs::path(here.materials[0].albedoTexture), c.secondTexture);
    EXPECT_EQ(here.materials[0].albedoTextureOriginal, "U:/Artist/Textures/Stone.psd");

    Baked kept;
    ASSERT_TRUE(kke::modelcache::read(fs::directory_iterator(cache.dir)->path().string(), kept));
    ASSERT_EQ(kept.materials.size(), 1u);
    EXPECT_EQ(kept.materials[0].albedo.relative.find(c.root.string()), std::string::npos) << kept.materials[0].albedo.relative;
    EXPECT_EQ(kept.materials[0].albedo.filename, "U:/Artist/Textures/Stone.psd");

    // The first folder gone: the same answer, from the copy's own folder.
    fs::remove_all(c.first);
    EXPECT_EQ(fs::path(kke::loadModel(c.secondModel.string()).materials[0].albedoTexture), c.secondTexture);
}

TEST(Isolation, AModelCachedFromAnotherCopyReadsNothingFromThatFolder) {
    CacheFolder cache("kke_model_cache_isolated");
    const TwoCopies c("kke_model_cache_isolated_art");
    kke::loadModel(c.firstModel.string());
    kke::isolation::configure(kke::isolation::Mode::Strict, { c.second, cache.dir });
    const kke::ModelData here = kke::loadModel(c.secondModel.string());
    ASSERT_EQ(here.materials.size(), 1u);
    const std::string texture = here.materials[0].albedoTexture;
    EXPECT_FALSE(texture.empty());
    EXPECT_TRUE(kke::isolation::check(texture)) << texture;
    EXPECT_TRUE(kke::isolation::offenders().empty());
    kke::isolation::reset();
}

// A model file naming a texture outside its own folders (another project, the artist's PC) is not followed
// there, even when the file exists; a copy of it among the model's own textures is used instead.
TEST(ModelCache, APathOutOfTheModelsOwnFoldersIsNotFollowed) {
    CacheFolder cache("kke_model_cache_outside");
    const fs::path root = fs::temp_directory_path() / "kke_model_cache_outside_art";
    fs::remove_all(root);
    const fs::path model = root / "game" / "assets" / "pack" / "FBX" / "wall.fbx";
    const fs::path outside = root / "elsewhere" / "Stone.png";
    fs::create_directories(model.parent_path());
    fs::create_directories(outside.parent_path());
    std::ofstream(outside, std::ios::binary) << "png";
    std::ofstream(model, std::ios::binary) << texturedFbx("..\\..\\..\\..\\elsewhere\\Stone.png");
    kke::ModelData d = kke::loadModel(model.string());
    ASSERT_EQ(d.materials.size(), 1u);
    EXPECT_TRUE(d.materials[0].albedoTexture.empty()) << d.materials[0].albedoTexture;
    // Named as a search folder of this load, it is one of the model's own.
    kke::ModelLoadOptions o;
    o.textureSearchPaths = { outside.parent_path().string() };
    d = kke::loadModel(model.string(), o);
    EXPECT_EQ(fs::path(d.materials[0].albedoTexture), outside);
    fs::remove_all(root);
}

// The real thing: the UAL animation library loads the same from the cache
// as from the FBX, and much faster. A damaged cache file is parsed again and replaced.
TEST(ModelCache, UalLoadsTheSameFromTheCache) {
    const fs::path file = fs::path(KKE_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!fs::exists(file)) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    kke::ModelData parsed;
    {
        CacheFolder off("kke_model_cache_off");
        setEnv("KKE_MODEL_CACHE", "0");
        parsed = kke::loadModel(file.string());
    }
    CacheFolder cache("kke_model_cache_ual");
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    const kke::ModelData first = kke::loadModel(file.string());
    const auto t1 = Clock::now();
    ASSERT_EQ(cache.files(), 1u);
    const kke::ModelData second = kke::loadModel(file.string());
    const auto t2 = Clock::now();
    expectSameModel(parsed, first);
    expectSameModel(parsed, second);
    ASSERT_FALSE(second.animations.empty());
    const double parseMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double hitMs = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::printf("UAL: parse and cache %.1f ms, cache hit %.1f ms\n", parseMs, hitMs);
    EXPECT_LT(hitMs, parseMs);

    // Scribble on the cached file: the next load parses again and rewrites it.
    const fs::path cached = fs::directory_iterator(cache.dir)->path();
    { std::ofstream(cached, std::ios::binary | std::ios::in | std::ios::out).seekp(40) << "garbage!garbage!"; }
    const kke::ModelData third = kke::loadModel(file.string());
    expectSameModel(parsed, third);
    Baked again;
    EXPECT_TRUE(kke::modelcache::read(cached.string(), again));
}

// Levels of detail come back from the cache exactly as built, and a damaged
// file is built again.
TEST(ModelCache, LodChainsAreKept) {
    CacheFolder cache("kke_model_cache_lods");
    // A gently bumpy 40 x 40 grid: 3200 triangles that simplify well.
    kke::ModelMesh mesh;
    const int n = 41;
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            kke::ModelVertex v;
            v.position = { float(x), 0.05f * std::sin(float(x) * 0.3f) * std::cos(float(z) * 0.2f), float(z) };
            v.uv = { float(x) / (n - 1), float(z) / (n - 1) };
            mesh.vertices.push_back(v);
        }
    for (int z = 0; z + 1 < n; ++z)
        for (int x = 0; x + 1 < n; ++x) {
            const uint32_t a = uint32_t(z * n + x), b = a + 1, c = a + uint32_t(n), d = c + 1;
            mesh.indices.insert(mesh.indices.end(), { a, c, b, b, c, d });
        }
    const kke::LodSettings settings;
    const std::vector<kke::LodLevel> built = kke::buildLodChain(mesh, settings);
    ASSERT_FALSE(built.empty());
    auto same = [&](const std::vector<kke::LodLevel>& got) {
        ASSERT_EQ(got.size(), built.size());
        for (size_t i = 0; i < got.size(); ++i) {
            EXPECT_EQ(got[i].indices, built[i].indices);
            EXPECT_EQ(got[i].ratio, built[i].ratio);
            EXPECT_EQ(got[i].error, built[i].error);
            EXPECT_EQ(got[i].switchBelow, built[i].switchBelow);
        }
    };
    same(kke::modelcache::lodChain(mesh, settings)); // built and kept
    ASSERT_EQ(cache.files() + 0, 0u);                // .kkl, not a model file
    fs::path kept;
    for (const auto& e : fs::directory_iterator(cache.dir))
        if (e.path().extension() == ".kkl") kept = e.path();
    ASSERT_FALSE(kept.empty());
    same(kke::modelcache::lodChain(mesh, settings)); // read back
    { std::ofstream(kept, std::ios::binary | std::ios::in | std::ios::out).seekp(30) << "garbage!"; }
    same(kke::modelcache::lodChain(mesh, settings)); // damaged: built again
    // Other settings are another file.
    kke::LodSettings fewer = settings;
    fewer.ratios = { 0.5f };
    fewer.errors = { 0.005f };
    EXPECT_EQ(kke::modelcache::lodChain(mesh, fewer).size(), kke::buildLodChain(mesh, fewer).size());
    size_t lodFiles = 0;
    for (const auto& e : fs::directory_iterator(cache.dir)) lodFiles += e.path().extension() == ".kkl";
    EXPECT_EQ(lodFiles, 2u);
}
