// khy_impostor: bakes impostors, the far card of a model's levels of detail
// (ENG-F62, docs/LOD.md "Impostors"). Offline and on the CPU: the same files
// on every machine, no GPU needed (CI, a build server).
//
//   khy_impostor MODEL...                 bake each model file (or every model under a folder)
//   khy_impostor --out DIR MODEL...       write the files there (default: beside each model)
//   khy_impostor --frames N --size PX     views per side (8) and pixels per view (128)
//   khy_impostor --textures DIR ...       also look for the models' textures here
//   khy_impostor --catalog DIR ...        the asset packs' folder (e.g. assets/synty): a model in one of its packs gets
//                                         its textures as the game finds them (the pack's atlas, Synty's leaf and trunk
//                                         pictures). Without it, a model under a folder named synty uses that folder (G109).
//                                         Repeatable. A pack model whose own folder holds no pictures (a project's copy
//                                         of a few FBX files) is looked up by its pack and file name in every --catalog
//                                         folder and in $KHY_ASSETS_DIR (and its synty folder), and baked from that copy
//   khy_impostor --list-textures MODEL... print the picture files each model is drawn with, found as the game finds them
//                                         ("texture <path>" lines; nothing is baked): tools/project/gather_assets.py copies
//                                         exactly these into a project (b68: the town's forest trees came without theirs)
//   khy_impostor --allow-plain ...        write a pack model's card even when its pictures were not found (white);
//                                         without it such a card is not written, so a bake never makes a game look worse
//   khy_impostor --only FILE ...          only the models whose file stem (name without extension, any case) is a line of FILE (G478:
//                                         tools/project/used_models.py lists the ones a game's levels and scripts name)
//   khy_impostor --min-size M ...         no card for a model whose largest side is under M metres: a small prop is gone
//                                         long before a card would show (G478: the bake of a whole pack was 907 MB)
//   khy_impostor --budget-mb N ...        after the run the cards in --out add up to N megabytes at most, else exit code 3
//   khy_impostor --missing ...            only models with no card yet (in --out, or beside the model)
//   khy_impostor --lods ...               also build every part's levels of detail into the model cache
//                                         (khy/ModelCache.h), so the game never simplifies one mid-frame;
//                                         models with bones get their levels too (task 125)
//
// For each model it writes <stem>.impostor.png (colour and coverage),
// <stem>.impostor_normal.png (model-space normals) and <stem>.impostor.json.
// A game puts them in its impostors/ folder; ModelModule finds them by the
// model's file name and uses the card for the last, smallest stage.
// Models with bones, and animation files with no mesh, are skipped. Exit code 0 = nothing failed.

#include "khy/AssetCatalog.h"
#include "khy/Impostor.h"
#include "khy/SceneLoader.h"
#include "khy/Parse.h"
#include "khy/ModelAsset.h"
#include "khy/ModelCache.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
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
    std::fprintf(stderr, "usage: khy_impostor [--out DIR] [--frames N] [--size PX] [--textures DIR] [--catalog DIR] [--missing] [--lods] [--only FILE] [--min-size M] [--budget-mb N] MODEL_OR_FOLDER...\n");
    return 2;
}

std::string canonicalKey(const fs::path& p) {
    std::error_code ec;
    const fs::path c = fs::weakly_canonical(p, ec);
    return (ec ? p : c).lexically_normal().string();
}

// G109: the packs' catalogs, each scanned once, and the asset a model file is in them.
struct Catalogs {
    std::map<std::string, std::shared_ptr<const khy::AssetCatalog>> byRoot;
    std::shared_ptr<const khy::AssetCatalog> get(const fs::path& root) {
        const std::string key = canonicalKey(root);
        auto it = byRoot.find(key);
        if (it == byRoot.end()) it = byRoot.emplace(key, std::make_shared<const khy::AssetCatalog>(khy::AssetCatalog::scan(key))).first;
        return it->second;
    }
    // The catalog asset for `model` in `root`, or (no root) in the nearest folder above it named synty.
    const khy::CatalogAsset* findIn(const fs::path& model, const fs::path& root, std::shared_ptr<const khy::AssetCatalog>& catalog) {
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
        for (const khy::CatalogAsset& a : catalog->assets)
            if (canonicalKey(a.path) == want) return &a;
        return nullptr;
    }
    // The same model in another asset folder: the longest tail of its path (pack folder ... file name) that is a file
    // under one of `roots` (b68: the crowd demo's forest trees load from demos/crowd_demo/assets/synty, a copy of the FBX
    // files only, whose pictures are in assets/synty). `source` becomes that copy.
    const khy::CatalogAsset* findElsewhere(const fs::path& model, const std::vector<fs::path>& roots, fs::path& source,
                                           std::shared_ptr<const khy::AssetCatalog>& catalog) {
        std::vector<fs::path> parts;
        for (const fs::path& part : fs::absolute(model).lexically_normal()) parts.push_back(part);
        const std::string self = canonicalKey(model);
        for (size_t k = 1; k + 2 <= parts.size(); ++k) { // at least a folder and the file
            fs::path tail;
            for (size_t i = k; i < parts.size(); ++i) tail /= parts[i];
            for (const fs::path& root : roots) {
                std::error_code ec;
                const fs::path there = root / tail;
                if (!fs::is_regular_file(there, ec) || canonicalKey(there) == self) continue;
                if (const khy::CatalogAsset* a = findIn(there, root, catalog)) {
                    source = there;
                    return a;
                }
            }
        }
        return nullptr;
    }
};

} // namespace

int main(int argc, char** argv) {
    khy::ImpostorBakeOptions options;
    fs::path out;
    std::vector<std::string> textureDirs;
    std::vector<fs::path> models;
    bool missing = false, lods = false, allowPlain = false, listTextures = false;
    std::set<std::string> onlyStems; // --only: lower-case stems, empty = every model
    bool hasOnly = false;
    float minSize = 0.0f;
    double budgetMb = 0.0;
    std::vector<fs::path> catalogRoots;
    Catalogs catalogs;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--out") out = value();
        else if (a == "--frames") options.frames = khy::toInt(value().c_str());
        else if (a == "--size") options.frameSize = khy::toInt(value().c_str());
        else if (a == "--textures") textureDirs.push_back(value());
        else if (a == "--catalog") catalogRoots.push_back(value());
        else if (a == "--allow-plain") allowPlain = true;
        else if (a == "--list-textures") listTextures = true;
        else if (a == "--missing") missing = true;
        else if (a == "--lods") lods = true;
        else if (a == "--min-size") minSize = khy::toFloat(value().c_str());
        else if (a == "--budget-mb") budgetMb = static_cast<double>(khy::toFloat(value().c_str()));
        else if (a == "--only") {
            hasOnly = true;
            std::ifstream list(value());
            std::string line;
            while (std::getline(list, line)) {
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                for (char& c : line) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (!line.empty()) onlyStems.insert(line);
            }
        }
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
    // Where else a pack model's pictures may be: the --catalog folders, then the asset folder the game uses.
    std::vector<fs::path> elsewhere = catalogRoots;
    if (const char* env = std::getenv("KHY_ASSETS_DIR"); env && *env) {
        elsewhere.push_back(fs::path(env) / "synty");
        elsewhere.push_back(env);
    }
    {
        std::error_code ec;
        std::erase_if(elsewhere, [&](const fs::path& r) { return !fs::is_directory(r, ec); });
    }
    int failed = 0, baked = 0, skipped = 0, had = 0, levelled = 0, plain = 0, noMesh = 0, notUsed = 0, tooSmall = 0;
    for (const fs::path& m : models) {
        if (hasOnly) {
            std::string stem = m.stem().string();
            for (char& c : stem) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (!onlyStems.count(stem)) {
                ++notUsed;
                continue;
            }
        }
        const fs::path base = (out.empty() ? m.parent_path() : out) / khy::impostorName(m);
        std::error_code ec;
        const bool hasCard = fs::exists(base.string() + ".impostor.json", ec);
        if (missing && hasCard && !lods) {
            ++had;
            continue;
        }
        // The model as the game loads it (its pack's pictures), from its own folder or, when that holds none of them,
        // from the same pack file in another asset folder.
        const bool packModel = m.lexically_normal().string().find("synty") != std::string::npos;
        fs::path source = m;
        khy::ModelData data;
        bool loaded = false, noMeshes = false;
        for (int attempt = 0; attempt < 2 && !loaded; ++attempt) {
            khy::ModelLoadOptions load;
            std::shared_ptr<const khy::AssetCatalog> catalog;
            const khy::CatalogAsset* asset = nullptr;
            if (attempt == 0) {
                for (const fs::path& root : catalogRoots)
                    if ((asset = catalogs.findIn(m, root, catalog))) break;
                if (!asset) asset = catalogs.findIn(m, fs::path(), catalog);
            } else {
                asset = catalogs.findElsewhere(m, elsewhere, source, catalog);
                if (!asset) break;
            }
            if (asset) load = khy::packLoadOptions(catalog, *asset);
            load.loadAnimations = false;
            load.allowNoMeshes = true;
            load.textureSearchPaths.insert(load.textureSearchPaths.end(), textureDirs.begin(), textureDirs.end());
            load.textureSearchPaths.push_back(source.parent_path().string());
            try {
                khy::ModelData d = khy::loadModel(source.string(), load);
                if (d.meshes.empty()) {
                    noMeshes = true;
                    break;
                }
                std::vector<char> used(d.materials.size(), 0);
                for (const khy::ModelMesh& mesh : d.meshes)
                    if (mesh.material < used.size()) used[mesh.material] = 1;
                int missingPictures = 0;
                for (size_t i = 0; i < used.size(); ++i)
                    if (used[i] && d.materials[i].albedoTexture.empty()) ++missingPictures;
                // A picture missing here and it is a pack model: try the same file in the other asset folders.
                if (attempt == 0 && missingPictures > 0 && packModel && !elsewhere.empty()) {
                    data = std::move(d);
                    continue;
                }
                data = std::move(d);
                loaded = true;
            } catch (const std::exception& e) {
                if (attempt == 1) break; // the first load stands
                std::fprintf(stderr, "%s: %s\n", m.string().c_str(), e.what());
                ++failed;
                break;
            }
        }
        if (noMeshes) { // an animation file (the wolf's clips): nothing to bake
            std::printf("%s: no mesh (animations only), skipped\n", m.string().c_str());
            ++noMesh;
            continue;
        }
        if (data.meshes.empty()) continue; // failed above
        // G486: a rig without clips is a still model for the game too (terrain.scatter freezes it), so the card is baked from
        // its rest pose. A model with clips still gets none: its copies move.
        if (khy::flattenToRestPose(data)) std::printf("%s: a rig without clips, baked at its rest pose\n", m.string().c_str());
        if (listTextures) {
            // Every picture the materials resolved to (the foliage split gives leaves and trunk their own), once each.
            std::set<std::string> seen;
            for (const khy::ModelMaterial& mat : data.materials)
                for (const std::string* t : { &mat.albedoTexture, &mat.normalTexture, &mat.roughnessTexture, &mat.metallicTexture, &mat.emissiveTexture })
                    if (!t->empty() && seen.insert(*t).second) std::printf("texture %s\n", t->c_str());
            continue;
        }
        if (source != m) std::printf("%s: pictures from %s\n", m.string().c_str(), source.string().c_str());
        if (lods) {
            // The settings ModelModule uses by default: the cache is keyed by them, so the game finds these.
            size_t full = 0, coarsest = 0;
            for (const khy::ModelMesh& mesh : data.meshes) {
                const std::vector<khy::LodLevel> chain = khy::modelcache::lodChain(mesh, khy::LodSettings{});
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
        if (minSize > 0.0f) {
            const glm::vec3 size = data.boundsMax - data.boundsMin;
            if (std::max({ size.x, size.y, size.z }) < minSize) {
                ++tooSmall;
                continue;
            }
        }
        if (!data.bones.empty()) {
            std::printf("%s: has bones and clips, no card\n", m.string().c_str());
            ++skipped;
            continue;
        }
        const khy::ImpostorAtlas atlas = khy::bakeImpostor(data, options);
        if (atlas.plainMaterials > 0 && packModel && !allowPlain) {
            // A pack draws everything with pictures: a card without them is white (b68: 172 white cards in the town).
            std::printf("%s: %d of its %d materials found no picture: no card written (the game keeps its meshes; "
                        "--catalog the packs' folder, or --allow-plain)\n",
                        m.string().c_str(), atlas.plainMaterials, atlas.plainMaterials + atlas.texturedMaterials);
            ++plain;
            continue;
        }
        std::string error;
        if (!khy::saveImpostor(atlas, base, &error)) {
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
    std::printf("%d baked, %d had a card, %d skipped, %d without pictures, %d animations only, %d failed", baked, had, skipped, plain,
                noMesh, failed);
    if (lods) std::printf(", %d with levels of detail", levelled);
    if (hasOnly) std::printf(", %d not named by the game", notUsed);
    if (minSize > 0.0f) std::printf(", %d under %.1f m", tooSmall, static_cast<double>(minSize));
    std::printf("\n");
    if (!out.empty()) {
        // The cards now in --out: what an APK or a package would carry.
        std::uintmax_t bytes = 0;
        int files = 0;
        std::error_code ec;
        for (const auto& e : fs::directory_iterator(out, ec))
            if (e.is_regular_file(ec) && e.path().filename().string().find(".impostor") != std::string::npos) {
                bytes += e.file_size(ec);
                ++files;
            }
        const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
        const bool over = budgetMb > 0.0 && mb > budgetMb;
        std::printf("cards in %s: %d files, %.1f MB%s\n", out.string().c_str(), files, mb,
                    budgetMb > 0.0 ? (over ? " : OVER the budget" : " : within the budget") : "");
        if (over) {
            std::fprintf(stderr, "khy_impostor: %.1f MB of cards is over the %.1f MB budget (--min-size, --only, --size make it smaller)\n", mb, budgetMb);
            return 3;
        }
    }
    return failed ? 1 : 0;
}
