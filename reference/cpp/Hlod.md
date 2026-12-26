# khy/Hlod.h

Hierarchical level of detail for a streamed world (task 72b, docs/SCENES.md "HLOD"): what Unreal's World Partition calls an HLOD. When a cell is too far to be loaded as it is, a single cheap stand-in for everything in it is drawn instead. It is made by baking: every model the cell holds, placed where it stands, is merged into one mesh (parts that share a material become one part), then simplified with meshoptimizer (MeshLod.h).

- `struct HlodItem`: One thing a cell holds: a model and where it stands (its matrix, in the world).
- `struct HlodOptions`: How the stand-in is made.
- `struct HlodImage`: An RGBA picture (row 0 on top), 8 bits per channel, sRGB.
- `bool empty() const`: no picture (nothing was baked)
- `struct HlodResult`: What a bake made.
- `ModelData hlodMerge(std::span<const HlodItem> items, size_t* skipped = nullptr)`: Every item's meshes in one model: placed by its transform (normals follow), meshes with the same material joined into one part. Skinned models are left out (a stand-in does not move). `skipped` (optional) counts them.
- `bool averageImageColour(const std::filesystem::path& file, glm::vec3& out)`: The average colour of an image file (linear 0..1, alpha ignored); false when it cannot be read.
- `HlodResult hlodBake(std::span<const HlodItem> items, const HlodOptions& options = {})`: Merges and simplifies: the stand-in for a cell.
- `bool hlodWriteAtlas(HlodResult& result, const std::filesystem::path& png, std::string* error = nullptr)`: Writes the atlas as a PNG and points the model's atlas material at it (so hlodWriteObj and a preview use the file). False with `error` set.
- `bool hlodWriteObj(const ModelData& model, const std::filesystem::path& file, std::string* error = nullptr)`: Writes a model as Wavefront OBJ with a .mtl beside it (colour and albedo texture per material), which loadModel reads back. False with `error` set when it cannot.
