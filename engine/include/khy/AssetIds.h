#pragma once

// AssetIds: a UUID for every asset file of a project (task 234, docs/UUIDS.md).
//
// Each asset (a model, picture, sound, font, script, level, prefab, UI page ...)
// has a small sidecar file next to it, `crate.glb.meta`:
//
//     { "format": "khy.meta", "version": 1, "uuid": "3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f" }
//
// The id stays with the asset when it is renamed or moved *through the engine or
// the editor* (move the file and its .meta together, `AssetRegistry::move`). Move
// them by hand and the .meta must travel with the file: that is why it is a visible
// file beside it. A copy made with the file manager copies the .meta too, so two
// files then share an id; `scan` notices and gives the newer copy a fresh id
// (the report says which). A project is its own world: ids of one project are never
// looked up in another.

#include "khy/Uuid.h"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace khy {

namespace assetids {

// Which kind of asset a project file is ("model", "image", "sound", "video", "font", "script", "ui", "scene", "level",
// "prefab", "animation", "data"), or "" when the file is not an asset (a .meta, a source file, a README).
// `relative` is the path inside the project with '/' separators.
std::string kindOf(const std::string& relative);
// Folders a scan never enters: .git, .khy, build outputs, hidden folders.
bool skipFolder(const std::string& name);
// "crate.glb" -> "crate.glb.meta".
std::filesystem::path sidecarOf(const std::filesystem::path& asset);
// The id in an asset's sidecar; nullopt when there is none or it is damaged (`damaged` says which).
[[nodiscard]] std::optional<Uuid> read(const std::filesystem::path& asset, bool* damaged = nullptr);
// Writes the sidecar (atomically). False and why when the folder cannot be written.
[[nodiscard]] bool write(const std::filesystem::path& asset, const Uuid& id, std::string* error = nullptr);

} // namespace assetids

// One asset of a project.
struct AssetRecord {
    Uuid id;
    std::string path;   // inside the project, '/' separators: "assets/models/crate.glb"
    std::string kind;   // assetids::kindOf
};

// What a scan found and did.
struct AssetScanReport {
    int files = 0;                 // assets looked at
    int created = 0;               // new sidecars written
    int repaired = 0;              // damaged sidecars replaced
    // Two files with one id (a copy made outside the engine): the first keeps it, the others got a new one.
    struct Duplicate {
        std::string id;
        std::string keptBy;
        std::vector<std::string> reissued;
    };
    std::vector<Duplicate> duplicates;
    std::vector<std::string> orphans; // sidecars whose asset is gone ("old.png.meta")
    std::vector<std::string> unwritable; // assets whose sidecar could not be written (read-only folder)
};

// All the assets of one project folder, by id and by path.
class AssetRegistry {
public:
    // Reads the project folder. With `create` every asset without an id gets one (and a sidecar);
    // without it the registry is read-only and such assets are left out (a game that ships without sidecars still runs).
    AssetScanReport scan(const std::filesystem::path& projectDir, bool create = true);

    // The project folder last scanned.
    const std::filesystem::path& root() const { return m_root; }
    // The asset with this id; nullptr when the project has none.
    const AssetRecord* find(const Uuid& id) const;
    const AssetRecord* find(const std::string& id) const;        // text form; nullptr when it is not a UUID
    const AssetRecord* findPath(const std::string& relative) const; // by path under the root; nullptr when unknown
    const std::vector<AssetRecord>& records() const { return m_records; } // every asset known
    // The id of the asset at this path, made (and written) when it has none yet. nullopt for a non-asset or an unwritable folder.
    [[nodiscard]] std::optional<Uuid> idOf(const std::string& relative, bool create = true);
    // Moves or renames an asset with its sidecar, so its id survives. False and why when it cannot.
    bool move(const std::string& from, const std::string& to, std::string* error = nullptr);

private:
    void index(); // the id and path lookups again, from m_records
    std::filesystem::path m_root;
    std::vector<AssetRecord> m_records;
    std::map<Uuid, size_t> m_byId;
    std::map<std::string, size_t> m_byPath;
};

} // namespace khy
