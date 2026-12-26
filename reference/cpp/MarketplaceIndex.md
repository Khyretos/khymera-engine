# khy/MarketplaceIndex.h

Scans directories of "game folders" and maintains a deduplicated, ordered list of GameManifests, keyed by each manifest's own `id` field — NOT by folder name or filesystem path. This is the actual mechanism behind "importing a game twice shouldn't get stuck": copying the same game folder into the marketplace directory again (even under a different folder name) re-imports the same `id` and updates the existing entry in place rather than creating a duplicate.

- `class MarketplaceIndex`: This class only builds and persists the index — it does not copy files, watch directories, or render a marketplace UI. Those are each their own future piece (see docs/HISTORY.md "Game folder convention & marketplace").
- `void scanDirectory(const std::string& marketplaceRoot)`: Scans every immediate subdirectory of marketplaceRoot and imports each one that contains a valid game.json. A subdirectory without a game.json is silently skipped (not every folder needs to be a game). A subdirectory WITH a game.json that fails to parse is skipped with a stderr warning naming it — one bad manifest doesn't abort scanning the rest.
- `bool importGame(const std::string& gameFolderPath)`: Imports (or re-imports/updates) a single game folder. Returns false without throwing if game.json is missing or invalid, for the same reason scanDirectory doesn't abort on one bad folder.
- `const std::vector<GameManifest>& games() const`: The games found.
- `size_t count() const`: How many games there are.
- `void save(const std::string& marketplaceJsonPath) const`: Persists the current list AND its order — "the marketplace's own ordering" the games() vector represents — to a marketplace.json file, independent of whatever order the filesystem happens to return subdirectories in.
- `void load(const std::string& marketplaceJsonPath)`: and back (a missing file is no index; a bad one is warned and skipped)
