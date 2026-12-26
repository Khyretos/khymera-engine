# khy/ModelCache.h

The model cache (docs/OPTIMIZATION.md #53, docs/ASSETS.md "Model cache"): what khy::loadModel makes of an FBX file (meshes, skeleton, sampled clips, bounds) is kept under the user's cache folder, keyed by the file's bytes and the load options that change the result. The next load reads that instead of parsing the FBX: the UAL animation library goes from ~200 ms to ~10 ms. Texture paths are not cached resolved: the strings as the file has them are (never one joined to a folder, because every copy of the same bytes shares one cached model), and they are resolved beside the file being loaded, with this load's options, every time. Cooked art (docs/COOKED_ART.md) is never cached, as it would leave the art readable on disk.

- `struct TextureRef`: A texture as the model file names it: its absolute path as written (often a folder of the artist's PC), and the path relative to the file as written. Both empty = no texture. Never a path resolved on this machine.
- `bool present() const`: True when the texture is there.
- `struct SourceMaterial`: A material as the file says it, before its textures are looked for.
- `struct Baked`: A loaded model before texture resolution: `model.materials` is empty and `materials` holds what the file said (none at all = the model's default material).
- `std::string folder()`: The cache folder, "" when the cache is off or the platform has none.
- `std::string pathFor(const std::string& modelPath, const std::vector<uint8_t>& bytes, const ModelLoadOptions& options)`: The cached file for a model file with these bytes loaded with these options; "" when this file isn't cached (not FBX, cooked art, cache off).
- `[[nodiscard]] bool read(const std::string& path, Baked& out)`: False when the file is missing, from another engine version, or damaged.
- `bool write(const std::string& path, const Baked& baked)`: Written to a temporary name and renamed, so a crash leaves no half file.
- `std::vector<LodLevel> lodChain(const ModelMesh& mesh, const LodSettings& settings)`: buildLodChain(mesh, settings), kept in the same folder by a hash of the mesh's vertices and indices and of the settings: a level of detail costs tens of milliseconds to simplify (the 80k-triangle body ~50 ms), and ModelModule builds them in the middle of a frame, the first time a model is small enough on screen to want one. Cached levels are only index lists.
- `std::vector<uint8_t> serialize(const Baked& baked)`: The bytes read() takes (tests).
- `[[nodiscard]] bool deserialize(const std::vector<uint8_t>& bytes, Baked& out)`: and back; false for another version or cut short
- `std::vector<uint8_t> readAll(const std::string& path)`: The file helpers the engine's disk caches share (pipelines too): a whole file, empty when missing; and a write to a temporary name then renamed, so a crash leaves no half file and two threads never mix their bytes.
- `bool writeAtomically(const std::string& path, const std::vector<uint8_t>& bytes)`: false when it could not write
