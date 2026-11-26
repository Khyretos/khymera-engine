// kke_impostor: bakes impostors, the far card of a model's levels of detail
// (ENG-F62, docs/LOD.md "Impostors"). Offline and on the CPU: the same files
// on every machine, no GPU needed (CI, a build server).
//
//   kke_impostor MODEL...                 bake each model file (or every model under a folder)
//   kke_impostor --out DIR MODEL...       write the files there (default: beside each model)
//   kke_impostor --frames N --size PX     views per side (8) and pixels per view (128)
//   kke_impostor --textures DIR ...       also look for the models' textures here
//   kke_impostor --catalog DIR ...        the asset packs' folder (e.g. assets/synty): a model in one of its packs gets
//                                         its textures as the game finds them (the pack's atlas, Synty's leaf and trunk
//                                         pictures). Without it, a model under a folder named synty uses that folder (G109)
//   kke_impostor --missing ...            only models with no card yet (in --out, or beside the model)
//   kke_impostor --lods ...               also build every part's levels of detail into the model cache
//                                         (kke/ModelCache.h), so the game never simplifies one mid-frame;
//                                         models with bones get their levels too (task 125)
//
// For each model it writes <stem>.impostor.png (colour and coverage),
// <stem>.impostor_normal.png (model-space normals) and <stem>.impostor.json.
// A game puts them in its impostors/ folder; ModelModule finds them by the
// model's file name and uses the card for the last, smallest stage.
// Models with bones are skipped (an impostor cannot move). Exit code 0 = all baked.

#include "kke/AssetCatalog.h"
#include "kke/Impostor.h"
#include "kke/SceneLoader.h"
#include "kke/Parse.h"
#include "kke/ModelAsset.h"
#include "kke/ModelCache.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

bool isModel(const fs::path& p) {
    std::string e = p.extension().string();
    for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e == ".fbx" || e == ".obj" || e == ".gltf" || e == ".glb";
}

int usage() {
    std::fprintf(stderr, "usage: kke_impostor [--out DIR] [--frames N] [--size PX] [--textures DIR] [--catalog DIR] [--missing] [--lods] MODEL_OR_FOLDER...\n");
    return 2;
}

std::string canonicalKey(const fs::path& p) {
    std::error_code ec;
    const fs::path c = fs::weakly_canonical(p, ec);
    return (ec ? p : c).lexically_normal().string();
}

// G109: the packs' catalogs, each scanned once, and the asset a model file is in them.
struct Catalogs {
    std::map<std::string, std::shared_ptr<const kke::AssetCatalog>> byRoot;
    std::shared_ptr<const kke::AssetCatalog> get(const fs::path& root) {
        const std::string key = canonicalKey(root);
        auto it = byRoot.find(key);
        if (it == byRoot.end()) it = byRoot.emplace(key, std::make_shared<const kke::AssetCatalog>(kke::AssetCatalog::scan(key))).first;
        return it->second;
    }
    // The catalog asset for `model`: in `root` when given, else in the nearest folder above it named synty.
    const kke::CatalogAsset* find(const fs::path& model, const fs::path& root, std::shared_ptr<const kke::AssetCatalog>& catalog) {
        fs::path where = root;
        if (where.empty())
            for (fs::path p = fs::absolute(model).parent_path(); !p.empty() && p != p.root_path(); p = p.parent_path())
                if (p.filename() == "synty") {
                    where = p;
                    break;
                }
        if (where.empty()) return nullptr;
        catalog = get(where);
        const std::string want = canonicalKey(model);
        for (const kke::CatalogAsset& a : catalog->assets)
            if (canonicalKey(a.path) == want) return &a;
        return nullptr;
    }
};

} // namespace

int main(int argc, char** argv) {
    kke::ImpostorBakeOptions options;
    fs::path out;
    std::vector<std::string> textureDirs;
    std::vector<fs::path> models;
    bool missing = false, lods = false;
    fs::path catalogRoot;
    Catalogs catalogs;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--out") out = value();
        else if (a == "--frames") options.frames = kke::toInt(value().c_str());
        else if (a == "--size") options.frameSize = kke::toInt(value().c_str());
        else if (a == "--textures") textureDirs.push_back(value());
        else if (a == "--catalog") catalogRoot = value();
        else if (a == "--missing") missing = true;
        else if (a == "--lods") lods = true;
        else if (!a.empty() && a[0] == '-') return usage(); // -h, --help, or an option it doesn't know
        else {
            std::error_code ec;
            if (fs::is_directory(a, ec)) {
                for (const auto& e : fs::recursive_directory_iterator(a, ec))
                    if (e.is_regular_file() && isModel(e.path())) models.push_back(e.path());
            } else {
                models.push_back(a);
            }
        }
    }
    if (models.empty() || options.frames < 2 || options.frames > 32 || options.frameSize < 8 || options.frameSize > 1024) return usage();
    std::sort(models.begin(), models.end());
    if (!out.empty()) {
        std::error_code ec;
        fs::create_directories(out, ec);
    }
    int failed = 0, baked = 0, skipped = 0, had = 0, levelled = 0;
    for (const fs::path& m : models) {
        const fs::path base = (out.empty() ? m.parent_path() : out) / m.stem();
        std::error_code ec;
        const bool hasCard = fs::exists(base.string() + ".impostor.json", ec);
        if (missing && hasCard && !lods) {
            ++had;
            continue;
        }
        kke::ModelLoadOptions load;
        std::shared_ptr<const kke::AssetCatalog> catalog;
        if (const kke::CatalogAsset* asset = catalogs.find(m, catalogRoot, catalog)) load = kke::packLoadOptions(catalog, *asset); // as the game loads it
        load.loadAnimations = false;
        load.textureSearchPaths.insert(load.textureSearchPaths.end(), textureDirs.begin(), textureDirs.end());
        load.textureSearchPaths.push_back(m.parent_path().string());
        kke::ModelData data;
        try {
            data = kke::loadModel(m.string(), load);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "%s: %s\n", m.string().c_str(), e.what());
            ++failed;
            continue;
        }
        if (lods) {
            // The settings ModelModule uses by default: the cache is keyed by them, so the game finds these.
            size_t full = 0, coarsest = 0;
            for (const kke::ModelMesh& mesh : data.meshes) {
                const std::vector<kke::LodLevel> chain = kke::modelcache::lodChain(mesh, kke::LodSettings{});
                full += mesh.indices.size() / 3;
                coarsest += (chain.empty() ? mesh.indices.size() : chain.back().indices.size()) / 3;
            }
            if (coarsest < full) {
                std::printf("%s: levels of detail, %zu -> %zu triangles at the coarsest\n", m.string().c_str(), full, coarsest);
                ++levelled;
            }
        }
        if (missing && hasCard) {
            ++had;
            continue;
        }
        if (!data.bones.empty()) {
            std::printf("%s: has bones, no card\n", m.string().c_str());
            ++skipped;
            continue;
        }
        const kke::ImpostorAtlas atlas = kke::bakeImpostor(data, options);
        std::string error;
        if (!kke::saveImpostor(atlas, base, &error)) {
            std::fprintf(stderr, "%s: %s\n", m.string().c_str(), error.c_str());
            ++failed;
            continue;
        }
        std::printf("%s -> %s.impostor.* (%d x %d views, %d px)\n", m.string().c_str(), base.string().c_str(), atlas.frames, atlas.frames, atlas.size());
        if (atlas.plainMaterials > 0)
            std::printf("  note: %d of its %d materials baked in plain colour (no picture found; a pack model: --catalog the packs' folder)\n",
                        atlas.plainMaterials, atlas.plainMaterials + atlas.texturedMaterials);
        ++baked;
    }
    std::printf("%d baked, %d had a card, %d skipped, %d failed", baked, had, skipped, failed);
    if (lods) std::printf(", %d with levels of detail", levelled);
    std::printf("\n");
    return failed ? 1 : 0;
}
