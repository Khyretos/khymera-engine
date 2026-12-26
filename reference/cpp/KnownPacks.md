# khy/KnownPacks.h

Which art pack a folder holds, whatever the folder is called.

- `struct KnownPack`: Folders that are neither keep their own name (packBaseName()). docs/ASSETS.md is the guide; tools/assets (khy_assets) prints what a folder holds and what each demo needs.
- `const std::vector<KnownPack>& knownPacks()`: Every pack the engine's games know about, in a stable order.
- `const KnownPack* knownPack(const std::string& nameOrFolder)`: The known pack a name or folder name means, or nullptr.
- `std::string packKey(const std::string& nameOrFolder)`: "POLYGON_Street_Racer_SourceFiles_v3", "PolygonStreetRacer", "polygon street racer v2" -> "polygonstreetracer". Two names are the same pack when their keys are equal.
- `bool samePack(const std::string& a, const std::string& b)`: packKey(a) == packKey(b)
- `struct PackIdentity`: Which pack a folder holds and how that was known.
- `enum class How : uint8_t`: How it was known: by name, by contents or not at all.
- `PackIdentity identifyPackFolder(const std::string& folder)`: What pack `folder` holds: by its name, else by the marker files in it (searched at any depth; the answer is remembered for the process, so a folder is searched once), else Unknown with its own name.
- `std::string findPackFolder(const std::string& root, const std::string& pack)`: The folder directly under `root` that holds `pack` (by name, then by contents), also one level down when packs sit in a folder of their own ("root/Synty/POLYGON_Town"). Empty if there is none.
- `std::string findFileInPack(const std::string& root, const std::string& pack, const std::string& fileName)`: The first file called `fileName` (any depth, sorted) inside `pack` under `root`, e.g. findFileInPack(assets, "Universal Animation Library 2", "UAL2.fbx"). Empty if the pack or the file isn't there.
- `std::string findPackFile(const std::string& pack, const std::string& fileName, const std::string& executableDir = {})`: The same, in the asset folders on this machine (KHY_ASSETS_DIR, KHY_SYNTY_DIR, then every assets/synty up the tree, nearest first: findAssetFolders()); the first that has the pack and the file wins.
- `struct PackContents`: What a folder of files looks like, for packs the table doesn't know (khy_assets prints this). Counts files by kind, at any depth.
- `std::string kind() const`: "Characters", "Animations", "Models", "Sprites", "Audio", "Fonts", "Unreal/Unity project" or "Empty" (the largest share wins).
- `std::string folder() const`: Where a pack like this goes: "assets/synty", "assets/sprites", or "" when the engine doesn't load this kind of pack yet.
- `PackContents analyzePackFolder(const std::string& folder)`: Looks inside a folder to find out which pack it is.
