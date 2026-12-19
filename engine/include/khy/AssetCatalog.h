#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <system_error>
#include <string>
#include <vector>

namespace khy {

struct MaterialList;
struct MaterialListSlot;
struct MeshTexture;
// Which part of a plant a mesh is: leaves or trunk (khy/ModelAsset.h).
enum class FoliagePart : uint8_t;

// Finds model files in a folder of asset packs, whatever their layout —
// so "unzip your packs somewhere and point the engine at it" just works.
//
// Handles, verified against real Synty layouts:
//   root/POLYGON_Town/{Characters,FBX,OBJ,Textures}/...        (several packs side by side)
//   root/POLYGON_Prototype/_SourceFiles/{Characters,StaticMeshes,...}
//   root = a single pack folder itself
// Rules:
//   - a *pack* is a direct subfolder of root containing model files
//     (any depth); if root's subfolders are only asset-type folders
//     (Characters, Textures, FBX...) root itself is the pack
//   - .fbx wins over .obj with the same name (Synty ships both)
//   - category comes from the file-name prefix (Synty convention:
//     SK_ characters, SM_Bld_ buildings, SM_Prop_ props, SM_Env_ /
//     SM_Generic_ environment, SM_Veh_ vehicles, SM_Wep_ weapons...)
//   - textures: any folder named "Textures" (any case) in the pack; the
//     pack's default texture is its "*_Texture_01*" image if present;
//     "*_Texture_NN" images are its variants, "*Grid*" ones overlays.
//
// Pure file-system logic, no GPU — unit-tested in tests/test_asset_catalog.cpp.
struct CatalogAsset {
    std::string name;      // file name without extension, e.g. "SM_Prop_Crate_01"
    std::string path;      // full path to the file to load
    std::string pack;      // e.g. "POLYGON_Town"
    std::string category;  // e.g. "Props"
    bool skinned = false;  // name says it's a skinned character (SK_)
};

// One asset pack: its name, folder and texture folders.
struct CatalogPack {
    std::string name;
    std::string root;
    std::vector<std::string> textureDirs;
    std::string defaultTexture; // may be empty
    // Recoloured versions of the pack's atlas that share its UVs
    // ("*_Texture_01".."*_Texture_10"), sorted; includes defaultTexture.
    std::vector<std::string> textureVariants;
    // World-space overlay patterns ("*_Grid_*": POLYGON Prototype's
    // measuring grids), sorted.
    std::vector<std::string> overlayTextures;
    size_t assetCount = 0;
    // Synty's MaterialList_*.txt at the pack root or one folder down (khy/MaterialList.h),
    // merged; null when the pack has none. With `images` (lower-case file
    // name -> path, every image in the pack) it gives each mesh part the
    // texture the pack's Unity project draws it with (meshTexture).
    std::shared_ptr<const MaterialList> materialList;
    std::map<std::string, std::string> images;
    // The same by lower-case name without extension (the building packs'
    // lists name images that way); the first in sorted order on a clash.
    std::map<std::string, std::string> imageStems;
    // A game's own models folder (addOwnModels): no atlas guessing, and
    // its models load with their animations.
    bool own = false;
};

// A file or folder the scan could not read, even after retrying.
struct CatalogScanError {
    std::string path;
    std::string message; // the OS error, e.g. "Input/output error (after 4 attempts)"
};

// How to scan: how often to try again when reading fails, and more.
struct CatalogScanOptions {
    // Reads that fail with a transient error (I/O error on a network
    // share, busy, timed out, interrupted, stale handle) are retried this
    // many times in total, waiting firstRetryDelayMs, then twice that...
    int attempts = 4;
    int firstRetryDelayMs = 25;
    // Only these top-level pack folders (by pack name, packBaseName(), or
    // folder name); empty = all. A
    // game that needs two packs out of a big shared cache skips walking
    // the rest (a 70-pack cache takes most of a minute on a network share).
    std::vector<std::string> onlyPacks;
    // Tests only: return an error to make listing `dir` fail on this
    // attempt (1-based), as if the file system had.
    std::function<std::error_code(const std::string& dir, int attempt)> injectListingError;
};

// A pack atlas variant by its lower-case file stem: "..._texture_01", "..._texture_01_a", "texture_02".
bool isTextureVariantName(const std::string& lowerStem);

// A pack's name from its folder: the download's suffix off, so a pack
// extracted as it came is found by the same name as one fetched by
// tools/fetch_assets.sh ("POLYGON_Street_Racer_SourceFiles_v3",
// "POLYGON_Nature_Source_Files_v2", "PolygonTown_Source_Files",
// "SIDEKICK_Starter_Unreal_v1_0_0", "POLYGON_Town (1)" -> "POLYGON_Street_Racer",
// "POLYGON_Nature", "PolygonTown", "SIDEKICK_Starter", "POLYGON_Town").
std::string packBaseName(const std::string& folder);

// True when `path` is the same file of `asset`'s pack in another copy of that pack: the trailing folders agree from the
// file name up to and including the pack's folder ("/repo/assets/synty/POLYGON_Nature/FBX/SM_Tree_01.fbx" and
// "/game/assets/synty/POLYGON_Nature/FBX/SM_Tree_01.fbx"). A file of the same name in another pack is not.
bool samePackFile(const std::string& path, const CatalogAsset& asset);

// The packs and the assets found in them.
struct AssetCatalog {
    std::vector<CatalogPack> packs;
    std::vector<CatalogAsset> assets;   // sorted by pack, category, name
    // Everything that couldn't be read. Each one is also logged as a
    // warning; the rest of the scan carries on without it. Empty when the
    // scan saw every file.
    std::vector<CatalogScanError> errors;

    // Never throws; a missing/empty folder gives an empty catalog (no
    // error: findAssetFolder() decides whether a folder exists).
    static AssetCatalog scan(const std::string& root, const CatalogScanOptions& options = {});

    // Adds a game's own models (its `models/` folder: .glb, .gltf, .fbx,
    // .obj, any subfolders) as one pack named `packName`, searched before
    // the installed packs, so models.load and scene files find them by
    // file name. No atlas is guessed for it (defaultTexture stays empty).
    // Models inside a pack already scanned (a project's own assets/synty
    // copies) stay that pack's and are not added again.
    // Returns how many models it added; a missing folder adds none.
    size_t addOwnModels(const std::string& dir, const std::string& packName = "game");

    // A pack by name, or null.
    const CatalogPack* pack(const std::string& name) const;
    // Every category present, in a stable, friendly order.
    std::vector<std::string> categories() const;
    // Assets matching all non-empty filters; `search` is a case-
    // insensitive substring of the name.
    std::vector<const CatalogAsset*> filter(const std::string& pack, const std::string& category, const std::string& search) const;
    // First asset with exactly this name (without extension), any pack.
    const CatalogAsset* find(const std::string& name) const;
    // Same, but from the first of `packs` that has it (pack name or its
    // folder name), then any pack. Packs reuse names for different
    // models (POLYGON City and Town both have SM_Bld_Shop_01).
    const CatalogAsset* find(const std::string& name, const std::vector<std::string>& packs) const;
    // "Pack/Name" (as sprite: names): that asset from that pack only, for
    // names several packs share (the three NatureBiomes packs all have
    // SM_Env_Rock_01); a plain name is find(name). Null when it isn't
    // there; for a pack that is installed but has no such asset, `why`
    // says so (a "Pack/Name" whose pack isn't installed leaves it empty:
    // it may be a path inside the game's folder).
    const CatalogAsset* findQualified(const std::string& name, std::string* why = nullptr) const;
    // A pack image named after a word of the asset's name, for meshes
    // with no texture of their own: SM_Env_Road_01 -> PolygonTown_Road_01.
    // With `material`, one named after the material instead, preferring
    // one that also names the asset: a birch's "Leave" material gets
    // Leaves_Generic_Texture, a pine's gets Leaves_Pine_Texture.
    // Empty when nothing matches (the atlas is then the right guess).
    std::string namedTexture(const CatalogAsset& asset, const std::string& material = {}) const;
    // The atlas a missing texture's name points at, in any pack here: "PolygonShops_Walls_Texture_01.psd"
    // -> ".../PolygonShops_Texture_01_A.png" (the variant ..._Texture_01_A first, then _01, then the first).
    // Only by the name's own prefix (its first word, at least 5 letters): "" when nothing has it.
    std::string atlasFor(const std::string& missingFile) const;
    // The image the pack's MaterialList draws a mesh part of the asset
    // with (path on this machine; "" when the list doesn't say or the
    // image isn't there), two-sided unless it is the pack's atlas (leaf
    // and branch cards, cut-out images). Fits ModelLoadOptions::textureForMesh.
    MeshTexture meshTexture(const CatalogAsset& asset, const std::string& mesh, FoliagePart part) const;
};

// The image (path on this machine) a MaterialList slot of `pack` draws a
// part with: the file it names, by file name or by name without the
// extension; for a "Uses custom shader" slot, an image named like the
// slot. "" when the list names none or the pack doesn't have it.
std::string materialListImage(const CatalogPack& pack, const MaterialListSlot& slot, FoliagePart part);

// The folder a script game's catalog reads its packs from (R7 project
// isolation): the project's own assets/synty. An exported game's packs travel
// in its runtime folder (tools/packaging/export_game.py), so there it is
// <runtime>/assets/synty. `recording` is the whole pack folder the export's
// art recording run reads (KHY_RECORD_PACKS): a developer run given it uses it,
// so the run opens every image the game asks for, not only what the project
// already holds a copy of. "" when none of them is a folder.
std::string scriptPackFolder(const std::filesystem::path& project, bool exported, const std::filesystem::path& runtime,
                             const std::filesystem::path& recording = {});

// Where the asset folder is on this machine. Checked in order:
//   1. each environment variable in `envVars` that is set (first wins)
//   2. `relative` (e.g. "assets/synty") under the working directory and
//      up to 5 parent folders
//   3. the same under the executable's folder and its parents
// Returns "" if none exists. `searched` (optional) lists every place
// tried, so a demo can tell the user exactly where it looked.
std::string findAssetFolder(const std::string& relative, const std::vector<std::string>& envVars,
                            const std::string& executableDir = {}, std::vector<std::string>* searched = nullptr);

// A CC0-only build (cmake -DKHY_ASSETS=cc0, task 58; or KHY_ASSETS_CC0=1 in the environment, for a test or a check): licensed and
// non-free packs are never looked for. The asset folders findAssetFolder(s) and findAssetFile search skip assets/synty,
// assets/unity-store, assets/sprites, assets/sounds and assets/animations/{mixamo,synty}, and the environment settings that
// point at them (KHY_ASSETS_DIR ...) are ignored; the first time a search skips one it says so in the log.
bool cc0OnlyAssets();
// Whether `path` (or a relative asset folder such as "assets/synty") is in a licensed or non-free pack folder.
bool isPaidAssetPath(const std::string& path);
// The folder that holds assets/ when none is given in the environment: KHY_ASSET_ROOT, else the one a build bakes in
// (cmake -DKHY_OWN_ASSETS_DIR=...), else null.
const char* assetRootSetting();

// Every folder findAssetFolder would accept, in the same order, each once:
// findAssetFolder is the first of these.
std::vector<std::string> findAssetFolders(const std::string& relative, const std::vector<std::string>& envVars,
                                          const std::string& executableDir = {}, std::vector<std::string>* searched = nullptr);

// `name` (a file, or a folder such as "mixamo") in the first of
// findAssetFolders that has it, directly or in a folder under it up to
// three deep (the UAL2 download unpacks as
// "Universal Animation Library 2[Source]/Unity/UAL2.fbx"; symlinked folders
// are not entered). "" when none has it. Stops at the first folder that has
// it; read errors are retried and logged like the catalog's own. Use this, not findAssetFolder + name, for a file that only some of
// the folders have: a game's own bin/runtime/assets/animations (or
// play/runtime/...) has UAL1_Standard.fbx only, and must not hide UAL2.fbx
// and mixamo/ in the khymera-engine/assets/animations above it (task 138).
std::string findAssetFile(const std::string& relative, const std::string& name, const std::vector<std::string>& envVars,
                          const std::string& executableDir = {}, std::vector<std::string>* searched = nullptr);

// findAssetFile for assets/animations (and KHY_ANIMATIONS_DIR):
// findAnimationFile("UAL2.fbx", exeDir).
std::string findAnimationFile(const std::string& name, const std::string& executableDir);

// Category for a file name, by the prefix rules above ("Other" if none).
std::string categoryForAssetName(const std::string& name);

} // namespace khy
