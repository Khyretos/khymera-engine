#include "khy/AssetCatalog.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/KnownPacks.h"
#include "khy/Log.h"
#include "khy/MaterialList.h"
#include "khy/ModelAsset.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <map>
#include <cstdlib>
#include <regex>
#include <set>
#include <string_view>
#include <thread>

namespace khy {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool startsWith(const std::string& s, const char* prefix) { return s.rfind(prefix, 0) == 0; }

bool isModelFile(const fs::path& p) {
    std::string ext = lower(p.extension().string());
    return ext == ".fbx" || ext == ".obj" || ext == ".gltf" || ext == ".glb";
}

// Folder names that mean "this is inside a pack", never a pack itself.
bool isAssetTypeFolder(const std::string& name) {
    static const std::set<std::string> kNames = {
        "characters", "character", "fbx", "obj", "staticmeshes", "static_meshes", "meshes", "models", "textures",
        "materials", "prefabs", "_sourcefiles", "sourcefiles", "source", "animations", "props", "environment",
        "buildings", "vehicles", "weapons", "fx", "icons",
    };
    return kNames.count(lower(name)) != 0;
}

// Errors worth trying again: network shares and busy devices recover.
bool isTransient(const std::error_code& ec) {
    if (ec == std::errc::io_error || ec == std::errc::resource_unavailable_try_again || ec == std::errc::interrupted ||
        ec == std::errc::device_or_resource_busy || ec == std::errc::timed_out)
        return true;
#if defined(ESTALE) && !defined(_WIN32)
    if (ec.category() == std::system_category() && ec.value() == ESTALE) return true; // NFS handle went stale
#endif
    return false;
}

// Reads the file system for one scan: every read is retried on transient
// errors, and what still fails is recorded (and logged), never dropped.
class Walker {
public:
    Walker(const CatalogScanOptions& options, std::vector<CatalogScanError>& errors) : m_options(options), m_errors(errors) {}

    // Runs `op(ec, attempt)` until it succeeds, fails for good, or runs
    // out of attempts. Returns the last error (empty on success).
    template <class Op>
    std::error_code retry(Op op) {
        std::error_code ec;
        const int attempts = std::max(1, m_options.attempts);
        int delayMs = m_options.firstRetryDelayMs;
        for (int attempt = 1; attempt <= attempts; ++attempt) {
            ec.clear();
            op(ec, attempt);
            if (!ec || !isTransient(ec) || attempt == attempts) return ec;
            std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
            delayMs *= 2;
        }
        return ec;
    }

    void fail(const fs::path& path, const std::string& what, const std::error_code& ec) {
        std::string message = what + ": " + ec.message();
        if (isTransient(ec)) message += " (after " + std::to_string(std::max(1, m_options.attempts)) + " attempts)";
        log::get("Assets")->warn("can't read '{}': {}", path.string(), message);
        m_errors.push_back({ path.string(), message });
    }

    // The entries of one folder, sorted by path. False (and recorded) if
    // it can't be listed.
    bool list(const fs::path& dir, std::vector<fs::directory_entry>& out) {
        std::error_code ec = retry([&](std::error_code& e, int attempt) {
            out.clear();
            if (m_options.injectListingError) {
                e = m_options.injectListingError(dir.string(), attempt);
                if (e) return;
            }
            fs::directory_iterator it(dir, e);
            for (; !e && it != fs::directory_iterator(); it.increment(e)) out.push_back(*it);
        });
        if (ec) {
            fail(dir, "listing the folder", ec);
            out.clear();
            return false;
        }
        std::sort(out.begin(), out.end(), [](const fs::directory_entry& a, const fs::directory_entry& b) { return a.path() < b.path(); });
        return true;
    }

    // Every folder and regular file under `dir` (depth first, sorted),
    // until `visit(path, isDirectory)` returns false. Symlinked folders
    // are only entered with `followLinks`; a broken link is an error.
    template <class Visit>
    bool walk(const fs::path& dir, bool followLinks, Visit visit) {
        std::vector<fs::directory_entry> entries;
        if (!list(dir, entries)) return true;
        for (const fs::directory_entry& entry : entries) {
            fs::file_status st;
            std::error_code ec = retry([&](std::error_code& e, int) { st = entry.symlink_status(e); });
            if (ec) { fail(entry.path(), "reading file type", ec); continue; }
            const bool link = fs::is_symlink(st);
            if (link) {
                ec = retry([&](std::error_code& e, int) { st = fs::status(entry.path(), e); });
                if (ec) { fail(entry.path(), "following link", ec); continue; }
                if (!fs::exists(st)) { fail(entry.path(), "following link", std::make_error_code(std::errc::no_such_file_or_directory)); continue; }
            }
            if (fs::is_directory(st)) {
                if (!visit(entry.path(), true)) return false;
                if ((!link || followLinks) && !walk(entry.path(), followLinks, visit)) return false;
            } else if (fs::is_regular_file(st)) {
                if (!visit(entry.path(), false)) return false;
            }
        }
        return true;
    }

private:
    const CatalogScanOptions& m_options;
    std::vector<CatalogScanError>& m_errors;
};

bool containsModels(Walker& walker, const fs::path& dir) {
    bool found = false;
    walker.walk(dir, false, [&](const fs::path& p, bool isDir) {
        if (!isDir && isModelFile(p)) found = true;
        return !found;
    });
    return found;
}

const std::vector<std::string>& categoryOrder() {
    static const std::vector<std::string> order = { "Characters", "Character parts", "Buildings", "Props", "Environment",
                                                    "Vehicles", "Weapons", "FX", "Primitives", "Icons", "Scenes", "Other" };
    return order;
}

} // namespace

std::string categoryForAssetName(const std::string& name) {
    std::string n = lower(name);
    if (startsWith(n, "sk_")) return "Characters";
    if (startsWith(n, "sm_chr_") || startsWith(n, "sm_character")) return "Character parts";
    if (startsWith(n, "sm_bld_") || startsWith(n, "sm_building")) return "Buildings";
    if (startsWith(n, "sm_prop_")) return "Props";
    if (startsWith(n, "sm_env_") || startsWith(n, "sm_generic_") || startsWith(n, "sm_nature")) return "Environment";
    if (startsWith(n, "sm_veh_") || startsWith(n, "sm_vehicle")) return "Vehicles";
    if (startsWith(n, "sm_wep_") || startsWith(n, "sm_weapon")) return "Weapons";
    if (startsWith(n, "fx_") || startsWith(n, "sm_fx_")) return "FX";
    if (startsWith(n, "sm_primitive")) return "Primitives";
    if (startsWith(n, "sm_icon")) return "Icons";
    if (n.find("demo") != std::string::npos || n.find("scene") != std::string::npos) return "Scenes";
    return "Other";
}

AssetCatalog AssetCatalog::scan(const std::string& rootPath, const CatalogScanOptions& options) {
    AssetCatalog catalog;
    Walker walker(options, catalog.errors);
    fs::path root(rootPath);
    fs::file_status rootStatus;
    std::error_code ec = walker.retry([&](std::error_code& e, int) { rootStatus = fs::status(root, e); });
    if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory) walker.fail(root, "reading the asset folder", ec);
    if (!fs::is_directory(rootStatus)) return catalog;

    // Decide what the packs are.
    std::vector<fs::path> packDirs;
    bool rootIsPack = false;
    std::vector<fs::directory_entry> top;
    walker.list(root, top);
    for (const fs::directory_entry& entry : top) {
        fs::file_status st;
        ec = walker.retry([&](std::error_code& e, int) { st = fs::status(entry.path(), e); });
        if (ec) { walker.fail(entry.path(), "reading file type", ec); continue; }
        if (!fs::is_directory(st)) {
            if (fs::is_regular_file(st) && isModelFile(entry.path())) rootIsPack = true;
            continue;
        }
        std::string name = entry.path().filename().string();
        if (isAssetTypeFolder(name)) {
            rootIsPack = true;
            continue;
        }
        // Packs kept together in a folder of their own ("Synty/POLYGON_Town"):
        // a folder that isn't a known pack but holds known packs by name
        // is searched one level down instead.
        std::vector<fs::path> candidates{ entry.path() };
        if (!knownPack(name)) {
            std::vector<fs::directory_entry> inner;
            walker.list(entry.path(), inner);
            std::vector<fs::path> nested;
            for (const fs::directory_entry& e : inner) {
                std::error_code innerEc;
                if (e.is_directory(innerEc) && knownPack(e.path().filename().string())) nested.push_back(e.path());
            }
            if (!nested.empty()) candidates = nested;
        }
        for (const fs::path& dir : candidates) {
            // Any spelling of a wanted pack's name, or a folder whose name
            // isn't a known pack but whose contents are (khy/KnownPacks.h).
            const std::string dirName = dir.filename().string();
            if (!options.onlyPacks.empty() && std::none_of(options.onlyPacks.begin(), options.onlyPacks.end(), [&](const std::string& want) {
                    if (samePack(want, dirName)) return true;
                    return !knownPack(dirName) && samePack(want, identifyPackFolder(dir.string()).name);
                }))
                continue;
            if (containsModels(walker, dir)) packDirs.push_back(dir);
        }
    }
    if (rootIsPack || packDirs.empty()) {
        packDirs.clear();
        if (containsModels(walker, root)) packDirs.push_back(root);
    }
    std::sort(packDirs.begin(), packDirs.end());

    // Each pack is walked on its own core (OPTIMIZATION.md #52): a folder of
    // packs is tens of thousands of files, and the walk is all waiting on the
    // file system. Results are merged in pack order, so nothing depends on timing.
    struct PackScan {
        CatalogPack pack;
        std::vector<CatalogAsset> assets;
        std::vector<CatalogScanError> errors;
    };
    std::vector<PackScan> scans(packDirs.size());
    auto scanPack = [&](size_t index) {
        const fs::path& dir = packDirs[index];
        PackScan& out = scans[index];
        Walker packWalker(options, out.errors);
        CatalogPack& pack = out.pack;
        // The pack's name: a known pack by any spelling or by its contents,
        // else the folder's name without the download's suffix.
        pack.name = identifyPackFolder(dir.string()).name;
        pack.root = dir.string();

        std::map<std::string, fs::path> byStem; // lower-case stem -> chosen file
        std::vector<fs::path> images;
        std::vector<fs::path> materialLists;
        packWalker.walk(dir, false, [&](const fs::path& p, bool isDir) {
            if (isDir) {
                if (lower(p.filename().string()) == "textures") pack.textureDirs.push_back(p.string());
                return true;
            }
            std::string ext = lower(p.extension().string());
            // The pack's MaterialList_*.txt: at its root, or one folder down
            // (POLYGON Shops keeps Shops/MaterialList_PolygonShops.txt and
            // Generic/MaterialList_PolygonGeneric.txt; read only at the root,
            // the shops' walls found no brick image, task 156g).
            if (ext == ".txt" && (p.parent_path() == dir || p.parent_path().parent_path() == dir) &&
                lower(p.filename().string()).find("materiallist") != std::string::npos)
                materialLists.push_back(p);
            if (ext == ".png" || ext == ".tga" || ext == ".jpg") images.push_back(p);
            if (!isModelFile(p)) return true;
            std::string key = lower(p.stem().string());
            auto found = byStem.find(key);
            // Prefer FBX over OBJ (FBX carries skeletons/materials);
            // otherwise keep the first seen in sorted order for stability.
            if (found == byStem.end() || (lower(found->second.extension().string()) != ".fbx" && ext == ".fbx")) byStem[key] = p;
            return true;
        });
        std::sort(pack.textureDirs.begin(), pack.textureDirs.end());
        std::sort(images.begin(), images.end());
        std::sort(materialLists.begin(), materialLists.end());
        if (!materialLists.empty()) {
            auto list = std::make_shared<MaterialList>();
            for (const fs::path& file : materialLists)
                if (!readMaterialList(file.string(), *list)) log::get("Assets")->warn("could not read the material list {}", file.string()); // its materials are missing from the catalog
            pack.materialList = std::move(list);
            for (const fs::path& img : images) {
                pack.images.try_emplace(lower(img.filename().string()), img.string());
                pack.imageStems.try_emplace(lower(img.stem().string()), img.string());
            }
        }
        for (const fs::path& img : images) {
            std::string n = lower(img.stem().string());
            bool helper = n.find("emission") != std::string::npos || n.find("normal") != std::string::npos ||
                          n.find("_mask") != std::string::npos || n.find("metallic") != std::string::npos;
            if (helper) continue;
            // Prototype's world grids are "..._Texture_Grid_NN". A bare "grid"
            // also matches sprite sheets (POLYGON_Particle_FX's Wings_Grid,
            // a butterfly flipbook) that would tile over the whole world.
            if (n.find("_texture_grid") != std::string::npos) { pack.overlayTextures.push_back(img.string()); continue; }
            if (img.string().find(".mayaSwatches") != std::string::npos) continue; // Maya's thumbnails
            // "..._texture_NN" or "..._texture_NN_X" (Town's _01_A, _01_B),
            // or a bare "Texture_01" (small packs, Pirates): a variant of the atlas.
            if (isTextureVariantName(n)) {
                pack.textureVariants.push_back(img.string());
                if (pack.defaultTexture.empty() && n.find("_texture_01") != std::string::npos) pack.defaultTexture = img.string();
            }
        }
        if (pack.defaultTexture.empty() && !pack.textureVariants.empty()) pack.defaultTexture = pack.textureVariants.front();
        if (pack.defaultTexture.empty()) {
            // Packs that don't follow the _Texture_01 naming (Nature's
            // "PolygonNature_01", Pumpkin's "POLYGON_Pumpkin_Tex", a lone
            // "Adults.png"): the atlas is the shallowest image, preferring
            // atlas-like names over ground/leaf/grass detail textures.
            int bestScore = 1 << 30;
            for (const fs::path& img : images) {
                std::string n = lower(img.stem().string());
                if (img.string().find(".mayaSwatches") != std::string::npos || n.find("emission") != std::string::npos ||
                    n.find("normal") != std::string::npos || n.find("_mask") != std::string::npos || n.find("grid") != std::string::npos)
                    continue;
                const fs::path rel = img.lexically_relative(dir);
                const int depth = static_cast<int>(std::distance(rel.begin(), rel.end()));
                int score = depth * 10;
                if (n.find("polygon") != std::string::npos || n.find("tex") != std::string::npos) score -= 5;
                // A detail texture (water, grass, sky) is never the atlas, whatever its name ends in.
                for (const char* detail : { "water", "grass", "leaf", "leaves", "sky", "cloud", "terrain", "foliage", "glass", "particle" })
                    if (n.find(detail) != std::string::npos) score += 20;
                if (n.find("_01") != std::string::npos) score -= 2;
                if (score < bestScore) { bestScore = score; pack.defaultTexture = img.string(); }
            }
        }

        for (auto& [key, path] : byStem) {
            CatalogAsset a;
            a.name = path.stem().string();
            a.path = path.string();
            a.pack = pack.name;
            a.category = categoryForAssetName(a.name);
            a.skinned = a.category == "Characters";
            out.assets.push_back(std::move(a));
            ++pack.assetCount;
        }
    };
    std::atomic<size_t> next{ 0 };
    auto work = [&] {
        for (size_t i = next++; i < scans.size(); i = next++) scanPack(i);
    };
    const size_t threads = std::min<size_t>(scans.size(), std::clamp(platform::usableCpuCount(), 1u, 8u));
    std::vector<std::thread> pool;
    for (size_t t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
    for (PackScan& scan : scans) {
        for (CatalogScanError& e : scan.errors) catalog.errors.push_back(std::move(e));
        for (CatalogAsset& asset : scan.assets) catalog.assets.push_back(std::move(asset));
        catalog.packs.push_back(std::move(scan.pack));
    }

    auto rank = [](const std::string& c) {
        const auto& order = categoryOrder();
        return static_cast<int>(std::find(order.begin(), order.end(), c) - order.begin());
    };
    std::sort(catalog.assets.begin(), catalog.assets.end(), [&](const CatalogAsset& x, const CatalogAsset& y) {
        if (x.pack != y.pack) return x.pack < y.pack;
        if (x.category != y.category) return rank(x.category) < rank(y.category);
        return x.name < y.name;
    });
    return catalog;
}

// The regex (^|_)texture_\d+(_[a-z0-9]{1,3})?$ by hand: std::regex took most
// of a pack scan's time (OPTIMIZATION.md #52); a test checks the two agree.
bool isTextureVariantName(const std::string& n) {
    static constexpr char kWord[] = "texture_";
    constexpr size_t kLen = sizeof(kWord) - 1;
    for (size_t at = n.find(kWord); at != std::string::npos; at = n.find(kWord, at + 1)) {
        if (at != 0 && n[at - 1] != '_') continue;
        size_t i = at + kLen;
        const size_t digits = i;
        while (i < n.size() && n[i] >= '0' && n[i] <= '9') ++i;
        if (i == digits) continue;
        if (i == n.size()) return true;
        const size_t tail = n.size() - i - 1;
        if (n[i] != '_' || tail < 1 || tail > 3) continue;
        bool ok = true;
        for (size_t k = i + 1; k < n.size(); ++k) ok = ok && ((n[k] >= 'a' && n[k] <= 'z') || (n[k] >= '0' && n[k] <= '9'));
        if (ok) return true;
    }
    return false;
}

bool samePackFile(const std::string& path, const CatalogAsset& asset) {
    if (asset.pack.empty() || path.empty()) return false;
    const std::filesystem::path a = std::filesystem::path(path).lexically_normal(), b = std::filesystem::path(asset.path).lexically_normal();
    std::vector<std::string> pa, pb;
    for (const auto& part : a) pa.push_back(part.string());
    for (const auto& part : b) pb.push_back(part.string());
    size_t i = pa.size(), j = pb.size();
    auto isPack = [&](const std::string& folder) { return folder == asset.pack || packBaseName(folder) == asset.pack; };
    bool first = true; // the file name itself is no pack folder
    while (i > 0 && j > 0 && !pa[i - 1].empty()) {
        --i, --j;
        if (!first && isPack(pa[i]) && isPack(pb[j])) return true; // the pack's folder, maybe named as it was extracted
        if (pa[i] != pb[j]) return false;
        first = false;
    }
    return false;
}

std::string packBaseName(const std::string& folder) {
    // The same rule as tools/fetch_assets.sh.
    static const std::regex kSuffix(R"([_ ]?(Source[_ ]?Files|SourceFiles|Source_Files|Source[_ ]?Sprites|\[Source\]|\[Pro\]|Unity_20[0-9_]+|Unreal).*$)");
    static const std::regex kCopy(R"( \([0-9]+\)$)");
    std::string base = std::regex_replace(std::regex_replace(folder, kSuffix, ""), kCopy, "");
    return base.empty() ? folder : base;
}

const CatalogPack* AssetCatalog::pack(const std::string& name) const {
    for (const CatalogPack& p : packs) if (p.name == name) return &p;
    // Any spelling of it: a folder name, as scenes saved them (khy/KnownPacks.h).
    for (const CatalogPack& p : packs) if (samePack(p.name, name)) return &p;
    return nullptr;
}

std::vector<std::string> AssetCatalog::categories() const {
    std::vector<std::string> result;
    for (const std::string& c : categoryOrder()) {
        if (std::any_of(assets.begin(), assets.end(), [&](const CatalogAsset& a) { return a.category == c; })) result.push_back(c);
    }
    return result;
}

std::vector<const CatalogAsset*> AssetCatalog::filter(const std::string& packName, const std::string& category, const std::string& search) const {
    std::string needle = lower(search);
    std::vector<const CatalogAsset*> result;
    for (const CatalogAsset& a : assets) {
        if (!packName.empty() && a.pack != packName) continue;
        if (!category.empty() && a.category != category) continue;
        if (!needle.empty() && lower(a.name).find(needle) == std::string::npos) continue;
        result.push_back(&a);
    }
    return result;
}

size_t AssetCatalog::addOwnModels(const std::string& dir, const std::string& packName) {
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) return 0;
    // Every model under the folder, whatever its subfolders are called:
    // one pack, not the pack detection scan() does for asset stores.
    CatalogPack pack;
    pack.name = packName;
    pack.root = dir;
    pack.own = true;
    std::map<std::string, fs::path> byStem; // lower-case stem -> chosen file
    // A pack scan() already read stays that pack's: an isolated project keeps its pack copies in its own
    // assets/synty (R7), inside this folder, and listed again here they came first as "game/<name>", so
    // the game's interactions.json entries ("POLYGON_Construction/<name>") no longer matched (KD b59: the
    // sledgehammer's editor grips were lost and its hands fell back to the model's shape).
    std::vector<fs::path> scanned;
    for (const CatalogPack& p : packs)
        if (!p.own && !p.root.empty()) scanned.push_back(fs::weakly_canonical(p.root, ec));
    const auto inScanned = [&](const fs::path& file) {
        const fs::path f = fs::weakly_canonical(file, ec);
        for (const fs::path& r : scanned) {
            const fs::path rel = f.lexically_relative(r);
            if (!rel.empty() && rel.generic_string().rfind("..", 0) != 0) return true;
        }
        return false;
    };
    const CatalogScanOptions options;
    Walker walker(options, errors); // a folder it can't read goes in errors, like scan()
    walker.walk(fs::path(dir), false, [&](const fs::path& p, bool isDir) {
        if (isDir) {
            if (lower(p.filename().string()) == "textures") pack.textureDirs.push_back(p.string());
            return true;
        }
        if (!isModelFile(p) || inScanned(p)) return true;
        const std::string key = lower(p.stem().string());
        auto found = byStem.find(key);
        if (found == byStem.end()) byStem[key] = p;
        return true;
    });
    std::sort(pack.textureDirs.begin(), pack.textureDirs.end());
    std::vector<CatalogAsset> own;
    for (auto& [key, path] : byStem) {
        CatalogAsset a;
        a.name = path.stem().string();
        a.path = path.string();
        a.pack = packName;
        a.category = categoryForAssetName(a.name);
        a.skinned = a.category == "Characters";
        own.push_back(std::move(a));
    }
    pack.assetCount = own.size();
    if (own.empty()) return 0;
    packs.insert(packs.begin(), std::move(pack));
    assets.insert(assets.begin(), own.begin(), own.end());
    return own.size();
}

const CatalogAsset* AssetCatalog::find(const std::string& name) const {
    for (const CatalogAsset& a : assets) if (a.name == name) return &a;
    return nullptr;
}

const CatalogAsset* AssetCatalog::find(const std::string& name, const std::vector<std::string>& preferred) const {
    for (const std::string& want : preferred) {
        for (const CatalogAsset& a : assets) {
            if (a.name != name) continue;
            const CatalogPack* p = pack(a.pack);
            if (samePack(a.pack, want) || (p && fs::path(p->root).filename().string() == want)) return &a;
        }
    }
    return find(name);
}

const CatalogAsset* AssetCatalog::findQualified(const std::string& name, std::string* why) const {
    const size_t slash = name.find('/');
    if (slash == std::string::npos) return find(name);
    if (name.find('/', slash + 1) != std::string::npos) return nullptr;
    const std::string packName = name.substr(0, slash), assetName = name.substr(slash + 1);
    const CatalogPack* p = pack(packName);
    if (!p) return nullptr;
    for (const CatalogAsset& a : assets)
        if (a.name == assetName && pack(a.pack) == p) return &a;
    if (why) *why = "'" + name + "' not found: pack '" + p->name + "' has no '" + assetName + "'";
    return nullptr;
}

bool cc0OnlyAssets() {
#ifdef KHY_CC0_ONLY
    return true;
#else
    const char* e = std::getenv("KHY_ASSETS_CC0");
    return e && *e && std::string_view(e) != "0";
#endif
}

bool isPaidAssetPath(const std::string& path) {
    // Folder names, whatever comes before them: assets/synty, assets/unity-store, assets/sprites, assets/sounds,
    // assets/animations/mixamo, assets/animations/synty ("assets/animations" itself is Quaternius's, CC0).
    std::vector<std::string> parts;
    std::string part;
    for (char c : path + "/") {
        if (c == '/' || c == '\\') {
            if (!part.empty()) parts.push_back(lower(part));
            part.clear();
        } else {
            part += c;
        }
    }
    for (size_t i = 0; i < parts.size(); ++i) {
        const std::string& p = parts[i];
        if (p == "synty" || p == "unity-store" || p == "mixamo") return true;
        if ((p == "sprites" || p == "sounds") && i > 0 && parts[i - 1] == "assets") return true;
    }
    return false;
}

const char* assetRootSetting() {
    if (const char* root = std::getenv("KHY_ASSET_ROOT"); root && *root) return root;
#ifdef KHY_DEFAULT_ASSET_ROOT
    return KHY_DEFAULT_ASSET_ROOT;
#else
    return nullptr;
#endif
}

namespace {
// Says once that a CC0-only build skipped a licensed folder.
void saidSkipped(const std::string& what) {
    static bool said = false;
    if (said) return;
    said = true;
    log::get("Assets")->info("CC0-only build: skipping {} (licensed or non-free packs are never used; docs/BUILDING.md \"Two ways to build\")", what);
}

// The folders findAssetFolder(s) accept, in order, each once. `visit` gets
// each new one and returns false to stop the walk (findAssetFolder stops at
// the first, so its callers pay for one stat as before).
template <class Visit>
void eachAssetFolder(const std::string& relative, const std::vector<std::string>& envVars, const std::string& executableDir,
                     std::vector<std::string>* searched, Walker& walker, Visit visit) {
    auto consider = [&](const fs::path& p) {
        if (searched) searched->push_back(p.string());
        fs::file_status st;
        std::error_code ec = walker.retry([&](std::error_code& e, int) { st = fs::status(p, e); });
        // Not being there is the normal answer; anything else is worth saying.
        if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory) walker.fail(p, "checking for the asset folder", ec);
        return fs::is_directory(st);
    };
    auto canonical = [&](const fs::path& p) {
        std::error_code ec;
        fs::path c = fs::weakly_canonical(p, ec);
        return ec ? p.string() : c.string(); // the path as given still names the folder
    };
    // CC0-only (task 58): a licensed folder is not looked for, and no setting can point at one.
    if (cc0OnlyAssets() && isPaidAssetPath(relative)) {
        saidSkipped(relative);
        if (searched) searched->push_back(relative + " (CC0-only build: not used)");
        return;
    }
    std::vector<std::string> seen;
    // False when `visit` says stop.
    auto found = [&](const fs::path& p) {
        std::string c = canonical(p);
        if (std::find(seen.begin(), seen.end(), c) != seen.end()) return true;
        seen.push_back(c);
        return visit(c);
    };
    // Project isolation (docs/ISOLATION.md): an exported game finds assets in its own runtime/ folder only, never
    // through a setting, KHY_ASSET_ROOT or the folders above it.
    if (isolatedProject()) {
        // The project's own folder first (games/<name>/assets/...: the copies it owns), then the runtime folder (the
        // shared basics the build copied in; in an export, the cooked art). Nothing else.
        static const fs::path project = isExportedGame() ? fs::path() : currentProjectFolder();
        if (!project.empty()) {
            const fs::path own = project / relative;
            if (consider(own) && !found(own)) return;
        }
        if (const char* runtime = runtimeBasePath()) {
            const fs::path inside = fs::path(runtime) / relative;
            if (consider(inside)) found(inside);
        }
        return;
    }
    std::error_code cwdError;
    fs::path cwd = fs::current_path(cwdError);
    if (cwdError) walker.fail(".", "reading the working directory", cwdError);
    for (const std::string& var : envVars) {
        if (const char* v = std::getenv(var.c_str()); v && *v && !cc0OnlyAssets() && consider(v) && !found(v)) return;
    }
    // KHY_ASSET_ROOT: the folder that holds assets/ (and samples/, scenes/ ...), for a build folder on another disk
    // that cannot walk up to it (218-28). A root that is not a folder is said so, once.
    if (const char* root = assetRootSetting()) {
        std::error_code rootError;
        if (!fs::is_directory(root, rootError)) {
            static bool said = false;
            if (!said) {
                said = true;
                log::get("Assets")->error("KHY_ASSET_ROOT is '{}', which is not a folder: set it to the folder that holds assets/ (docs/ASSETS.md)", root);
            }
            if (searched) searched->push_back(std::string(root) + " (KHY_ASSET_ROOT: not a folder)");
        } else {
            // The folder that holds assets/, or assets/ itself (then "assets/synty" is just "synty" under it).
            const fs::path rooted = fs::path(root) / relative;
            if (consider(rooted) && !found(rooted)) return;
            if (relative.rfind("assets/", 0) == 0) {
                const fs::path inside = fs::path(root) / relative.substr(7);
                if (consider(inside) && !found(inside)) return;
            }
        }
    }
    for (fs::path base : { cwd, fs::path(executableDir) }) {
        if (base.empty()) continue;
        // "bin/runtime/" and "bin/runtime" are the same folder: without
        // this the first step up stayed where it was.
        if (!base.has_filename() && base.has_parent_path()) base = base.parent_path();
        // Five folders up: from a build's bin/runtime/ that reaches the
        // folder the repository sits in (khymera-engine/worktrees/integration/
        // build/bin/runtime -> khymera-engine/assets/synty), docs/ASSETS.md.
        for (int up = 0; up <= 5; ++up) {
            const fs::path candidate = base / relative;
            if (consider(candidate) && !found(candidate)) return;
            if (!base.has_parent_path() || base.parent_path() == base) break;
            base = base.parent_path();
        }
    }
}

// `name` in `dir` or in a folder under it, `depth` more levels down
// (sorted, so the same copy wins every time). Symlinked folders are not
// entered: a link loop can't trap the search. Errors are retried and logged
// by the walker, and an unreadable folder doesn't stop its siblings.
std::string findUnder(Walker& walker, const fs::path& dir, const std::string& name, int depth) {
    std::vector<fs::directory_entry> entries;
    if (!walker.list(dir, entries)) return {};
    std::vector<fs::path> folders;
    for (const fs::directory_entry& entry : entries) {
        fs::file_status st;
        std::error_code ec = walker.retry([&](std::error_code& e, int) { st = entry.symlink_status(e); });
        if (ec) {
            walker.fail(entry.path(), "reading file type", ec);
            continue;
        }
        if (cc0OnlyAssets() && isPaidAssetPath(entry.path().filename().string())) continue; // a licensed pack folder: not entered
        if (entry.path().filename() == name) return entry.path().string();
        if (depth > 0 && fs::is_directory(st)) folders.push_back(entry.path());
    }
    for (const fs::path& folder : folders)
        if (std::string hit = findUnder(walker, folder, name, depth - 1); !hit.empty()) return hit;
    return {};
}
} // namespace

std::vector<std::string> findAssetFolders(const std::string& relative, const std::vector<std::string>& envVars,
                                          const std::string& executableDir, std::vector<std::string>* searched) {
    const CatalogScanOptions options;
    std::vector<CatalogScanError> errors; // logged by the walker
    Walker walker(options, errors);
    std::vector<std::string> folders;
    eachAssetFolder(relative, envVars, executableDir, searched, walker, [&](const std::string& f) {
        folders.push_back(f);
        return true;
    });
    return folders;
}

std::string scriptPackFolder(const fs::path& project, bool exported, const fs::path& runtime, const fs::path& recording) {
    std::error_code ec;
    if (!exported && !recording.empty() && fs::is_directory(recording, ec)) return recording.string();
    if (!project.empty()) {
        const fs::path own = project / "assets" / "synty";
        if (fs::is_directory(own, ec)) return own.string();
    }
    if (exported && !runtime.empty()) {
        const fs::path shipped = runtime / "assets" / "synty";
        if (fs::is_directory(shipped, ec)) return shipped.string();
    }
    return {};
}

std::string findAssetFolder(const std::string& relative, const std::vector<std::string>& envVars, const std::string& executableDir,
                            std::vector<std::string>* searched) {
    const CatalogScanOptions options;
    std::vector<CatalogScanError> errors; // logged by the walker
    Walker walker(options, errors);
    std::string first;
    eachAssetFolder(relative, envVars, executableDir, searched, walker, [&](const std::string& f) {
        first = f;
        return false; // the nearest is the answer: no need to look further
    });
    return first;
}

std::string findAssetFile(const std::string& relative, const std::string& name, const std::vector<std::string>& envVars,
                          const std::string& executableDir, std::vector<std::string>* searched) {
    if (name.empty()) return {};
    if (cc0OnlyAssets() && isPaidAssetPath(name)) return {}; // asked for a licensed pack folder itself ("mixamo")
    const CatalogScanOptions options;
    std::vector<CatalogScanError> errors; // logged by the walker
    Walker walker(options, errors);
    std::string hit;
    // Folder by folder, nearest first, and done at the first that has it.
    eachAssetFolder(relative, envVars, executableDir, searched, walker, [&](const std::string& folder) {
        const fs::path direct = fs::path(folder) / name;
        fs::file_status st;
        std::error_code ec = walker.retry([&](std::error_code& e, int) { st = fs::status(direct, e); });
        if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory) walker.fail(direct, "checking for the file", ec);
        if (fs::exists(st)) hit = direct.string();
        // A pack folder under it, three folders deep (".../Unity/UAL2.fbx").
        else hit = findUnder(walker, folder, name, 3);
        return hit.empty();
    });
    return hit;
}

std::string findAnimationFile(const std::string& name, const std::string& executableDir) {
    return findAssetFile("assets/animations", name, { "KHY_ANIMATIONS_DIR" }, executableDir);
}

namespace {
// Words of a name, minus Synty prefixes and numbers, lower case.
std::vector<std::string> nameWords(const std::string& name) {
    std::vector<std::string> words;
    std::string word;
    for (char c : name + "_") {
        if (c == '_' || c == ' ' || c == ':') {
            // Words every texture has ("Texture", "Material") say nothing about which one: a material
            // "PolygonShops_Walls_Texture" matched Generic_Water_Texture.png on "texture" (export thread
            // 2026-11-25: shop walls drawn with water).
            const std::string w = lower(word);
            static const char* const kSaysNothing[] = { "generic", "texture", "textures", "material", "materials", "base", "color", "colour",
                                                        "albedo", "diffuse", "main" };
            if (word.size() >= 4 && std::none_of(std::begin(kSaysNothing), std::end(kSaysNothing), [&w](const char* n) { return w == n; }))
                words.push_back(w);
            word.clear();
        } else if (!std::isdigit(static_cast<unsigned char>(c))) {
            word += c;
        }
    }
    return words;
}
} // namespace

std::string materialListImage(const CatalogPack& pack, const MaterialListSlot& slot, FoliagePart part) {
    const std::string file = lower(materialListTexture(slot, part));
    if (!file.empty()) {
        if (auto it = pack.images.find(file); it != pack.images.end()) return it->second;
        // The building packs name the image without its extension
        // ("PolygonShops_Building_Brick_White_01"), and a list may name a
        // .psd the pack also ships as .png: the same name, any readable kind.
        if (auto it = pack.imageStems.find(lower(fs::path(file).stem().string())); it != pack.imageStems.end()) return it->second;
        return {};
    }
    // "Uses custom shader": the slot's own name is the image's
    // (Generic_Brick -> Generic/Textures/Generic_Brick.png).
    if (slot.customShader)
        if (auto it = pack.imageStems.find(lower(slot.name)); it != pack.imageStems.end()) return it->second;
    return {};
}

MeshTexture AssetCatalog::meshTexture(const CatalogAsset& asset, const std::string& mesh, FoliagePart part) const {
    const CatalogPack* p = pack(asset.pack);
    if (!p || !p->materialList) return {};
    const std::vector<MaterialListSlot>* slots = findMaterialListMesh(*p->materialList, mesh);
    // A part with several slots is split by material in the file, in an
    // order the list doesn't give: leave those to the atlas, unless every
    // slot names the same image (POLYGON Shops' plain wall: two slots of
    // the one brick image, task 156e; drawn from the atlas it came out dark
    // with colour bands, its UVs being the brick's).
    if (!slots || slots->empty()) return {};
    auto atlas = [p](const std::string& img) {
        return img == p->defaultTexture || std::find(p->textureVariants.begin(), p->textureVariants.end(), img) != p->textureVariants.end();
    };
    const std::string image = materialListImage(*p, slots->front(), part);
    bool same = !image.empty();
    for (const MaterialListSlot& s : *slots)
        if (materialListImage(*p, s, part) != image) same = false;
    if (!same) {
        // Several images: which material gets which is textureMeshes' to work out (MeshTexture::slots).
        MeshTexture out;
        if (slots->size() < 2) return out;
        for (const MaterialListSlot& s : *slots) {
            const std::string img = materialListImage(*p, s, part);
            out.slots.push_back({ img, !img.empty() && atlas(img) });
        }
        return out;
    }
    MeshTexture out;
    out.image = image;
    out.twoSided = out.image != p->defaultTexture &&
                   std::find(p->textureVariants.begin(), p->textureVariants.end(), out.image) == p->textureVariants.end();
    return out;
}

std::string AssetCatalog::atlasFor(const std::string& missingFile) const {
    const std::string stem = lower(fs::path(missingFile).stem().string());
    const size_t cut = stem.find('_');
    const std::string prefix = stem.substr(0, cut);
    if (prefix.size() < 5 || cut == std::string::npos) return {};
    std::string best;
    int bestRank = 99;
    for (const CatalogPack& p : packs)
        for (const std::string& img : p.textureVariants) {
            const std::string n = lower(fs::path(img).stem().string());
            if (n.rfind(prefix + "_texture_", 0) != 0) continue;
            const int rank = n == prefix + "_texture_01_a" ? 0 : n == prefix + "_texture_01" ? 1 : 2;
            if (rank < bestRank || (rank == bestRank && img < best)) {
                bestRank = rank;
                best = img;
            }
        }
    return best;
}

std::string AssetCatalog::namedTexture(const CatalogAsset& asset, const std::string& material) const {
    const CatalogPack* p = pack(asset.pack);
    if (!p) return {};
    const std::vector<std::string> assetWords = nameWords(asset.name);
    const std::vector<std::string> materialWords = nameWords(material);
    if (!material.empty() && materialWords.empty()) return {};
    std::string best;
    int bestScore = 0;
    const CatalogScanOptions options;
    std::vector<CatalogScanError> lookupErrors; // logged by the walker; this lookup has nowhere else to put them
    Walker walker(options, lookupErrors);
    for (const std::string& dir : p->textureDirs) {
        walker.walk(dir, true, [&](const fs::path& file, bool isDir) {
            if (isDir) return true;
            const std::string stem = lower(file.stem().string());
            const std::string ext = lower(file.extension().string());
            if (ext != ".png" && ext != ".tga" && ext != ".jpg") return true;
            if (stem.find("normal") != std::string::npos || stem.find("emissive") != std::string::npos ||
                stem.find("metallic") != std::string::npos || stem.find("mask") != std::string::npos)
                return true;
            auto has = [&](const std::string& w) { return stem.find(w) != std::string::npos; };
            int score = 0;
            if (material.empty()) {
                // The pack atlas isn't "named after" anything.
                if (has("texture")) return true;
                for (const std::string& w : assetWords)
                    if (stem.find("_" + w + "_") != std::string::npos ||
                        (stem.size() > w.size() && stem.compare(stem.size() - w.size() - 1, std::string::npos, "_" + w) == 0))
                        score = 2;
            } else {
                bool named = false;
                for (const std::string& w : materialWords) named = named || has(w);
                if (!named) return true;
                score = 1;
                for (const std::string& w : assetWords) if (has(w)) score += 2;
                if (has("generic")) score += 1;
            }
            const std::string path = file.string();
            if (score > bestScore || (score == bestScore && score > 0 && path.size() < best.size())) {
                bestScore = score;
                best = path;
            }
            return true;
        });
    }
    return best;
}

} // namespace khy
