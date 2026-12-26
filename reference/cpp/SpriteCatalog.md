# khy/SpriteCatalog.h

2D images for menus and HUDs (Synty INTERFACE packs, icon packs, your own), found in the sprite folder: KHY_SPRITES_DIR, else assets/sprites (searched like assets/synty, see findAssetFolder). docs/ASSETS.md.

- `struct Sprite`: Any layout works. A sprite's name is its file name without extension; its pack is the top folder (known packs by their name, KnownPacks.h); its category is the folder it's in ("Icons_Map"). RmlUi documents show one with <img src="sprite:ICON_Map_Fire"/> (or "sprite:PACK/NAME" when two packs share a name); the UI looks it up with resolveSprite().
- `struct SpriteCatalog`: The 2D images found in the packs.
- `static SpriteCatalog scan(const std::string& root)`: Never throws; a missing folder gives an empty catalog.
- `const Sprite* find(const std::string& name, const std::string& pack = {}) const`: First sprite with exactly this name, from `pack` when given (any spelling of the pack's name, samePack()), else from any pack.
- `std::string findSpriteFolder(const std::string& executableDir = {})`: The sprite folder on this machine, or "" (KHY_SPRITES_DIR, then assets/sprites under the working and executable folders).
- `std::string resolveSprite(const std::string& reference, const std::string& executableDir = {})`: "sprite:NAME" or "sprite:PACK/NAME" -> the image's path, from a catalog of findSpriteFolder() scanned on first use. Empty when the reference isn't a sprite reference or nothing matches.
- `bool isSpriteReference(const std::string& reference)`: True for "sprite:..." references.
