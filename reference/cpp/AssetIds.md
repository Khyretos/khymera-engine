# khy/AssetIds.h

AssetIds: a UUID for every asset file of a project (task 234, docs/UUIDS.md).

- `std::string kindOf(const std::string& relative)`: Which kind of asset a project file is ("model", "image", "sound", "video", "font", "script", "ui", "scene", "level", "prefab", "animation", "data"), or "" when the file is not an asset (a .meta, a source file, a README). `relative` is the path inside the project with '/' separators.
- `bool skipFolder(const std::string& name)`: Folders a scan never enters: .git, .khy, build outputs, hidden folders.
- `std::filesystem::path sidecarOf(const std::filesystem::path& asset)`: "crate.glb" -> "crate.glb.meta".
- `[[nodiscard]] std::optional<Uuid> read(const std::filesystem::path& asset, bool* damaged = nullptr)`: The id in an asset's sidecar; nullopt when there is none or it is damaged (`damaged` says which).
- `[[nodiscard]] bool write(const std::filesystem::path& asset, const Uuid& id, std::string* error = nullptr)`: Writes the sidecar (atomically). False and why when the folder cannot be written.
- `struct AssetRecord`: One asset of a project.
- `struct AssetScanReport`: What a scan found and did.
- `struct Duplicate`: Two files with one id (a copy made outside the engine): the first keeps it, the others got a new one.
- `class AssetRegistry`: All the assets of one project folder, by id and by path.
- `AssetScanReport scan(const std::filesystem::path& projectDir, bool create = true)`: Reads the project folder. With `create` every asset without an id gets one (and a sidecar); without it the registry is read-only and such assets are left out (a game that ships without sidecars still runs).
- `const std::filesystem::path& root() const`: The project folder last scanned.
- `const AssetRecord* find(const Uuid& id) const`: The asset with this id; nullptr when the project has none.
- `const AssetRecord* find(const std::string& id) const`: text form; nullptr when it is not a UUID
- `const AssetRecord* findPath(const std::string& relative) const`: by path under the root; nullptr when unknown
- `const std::vector<AssetRecord>& records() const`: every asset known
- `[[nodiscard]] std::optional<Uuid> idOf(const std::string& relative, bool create = true)`: The id of the asset at this path, made (and written) when it has none yet. nullopt for a non-asset or an unwritable folder.
- `bool move(const std::string& from, const std::string& to, std::string* error = nullptr)`: Moves or renames an asset with its sidecar, so its id survives. False and why when it cannot.
