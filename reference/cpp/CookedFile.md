# khy/CookedFile.h

Cooked art (docs/COOKED_ART.md): how a game made with KHY ships art it may use but not redistribute as source files, such as Synty packs. Their licence allows the art inside a game, not the FBX and textures themselves for anyone to lift out, which is what the engine's plain asset folders would hand over.

- `[[nodiscard]] bool readAssetFile(const std::string& path, std::vector<uint8_t>& out, std::string* error = nullptr)`: The whole file, decrypted when cooked. False (with `error`) when it can't be read, or it is cooked for another build or damaged. With KHY_ASSET_TRACE=<file> set, every path read is appended to that file (tools/packaging/bake_with_art.sh records which art a game uses).
- `void putMemoryFile(const std::string& path, std::vector<uint8_t> bytes)`: Files that exist only in memory, such as the images inside a .glb (khy/ModelAsset.h names them "<model file>#<name>"). readAssetFile() returns one of these before looking on disk, so every loader that reads art through it takes them unchanged. Putting a path again replaces it.
- `bool hasMemoryFile(const std::string& path)`: putMemoryFile gave that path
- `bool cook(const std::vector<uint8_t>& plain, std::vector<uint8_t>& out, std::string* error = nullptr)`: Plain bytes -> a cooked file's bytes (a fresh random nonce each time), and back. False when the OS has no secure random source, or the bytes aren't cooked for this build.
- `bool uncook(const std::vector<uint8_t>& cooked, std::vector<uint8_t>& out, std::string* error = nullptr)`: the way back
- `bool isCooked(const std::vector<uint8_t>& bytes)`: True when the bytes are a cooked file.
- `bool isCookedFile(const std::string& path)`: True when the file is a cooked file.
