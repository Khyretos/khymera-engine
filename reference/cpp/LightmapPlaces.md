# khy/LightmapPlaces.h

Where each copy of a kept lightmap stood when it was baked, and what it was (task 87 round 2): written beside the copies' ids in lightmaps/<name>.lightmap.json ("places"), so the game can lay the atlas out the same way when some copies are not in the scene (the unwrap needs every copy's mesh, in bake order) and still draw the ones that are, and say which went. A record from before has none: then a missing copy means none are drawn.

- `struct LightmapCopyPlace`: One copy of a kept lightmap, as it was baked.
- `std::string lightmapRecordJson(const LightmapRecord& record, const std::vector<LightmapCopyPlace>& places)`: The record as JSON, with one place per copy (in the copies' order) after the copies.
- `std::vector<LightmapCopyPlace> lightmapRecordPlaces(const std::string& text)`: The places in a record's text: one per copy, or none (a record from before, or one whose places don't match its copies).
- `std::filesystem::path lightmapLayoutFile(const std::filesystem::path& picture)`: Row 87 round 3: the atlas a bake laid out, kept beside its picture, so the game draws with it at once instead of unwrapping every copy again (xatlas took about 40 s, the game frozen, on the CB arena's 519 copies), and a missing copy needs no mesh at all. "lightmaps/level.png" -> "lightmaps/level.layout".
- `struct LightmapLayoutSize`: One mesh's size as the bake laid it out: a copy whose mesh has another size now (its model changed) can't use it.
- `bool writeLightmapLayout(const std::filesystem::path& file, const LightmapLayout& layout, const std::vector<LightmapMesh>& meshes)`: Writes `layout`, laid out from `meshes` (in order), to `file` (binary). False when it can't be written.
- `bool readLightmapLayout(const std::filesystem::path& file, LightmapLayout& out, std::vector<LightmapLayoutSize>& sizes, std::string* error = nullptr)`: Reads it back, each mesh's input size in `sizes`: false and why for no file, another format or a damaged one.
- `bool layoutFits(const LightmapLayoutSize& size, const LightmapMesh& mesh)`: Whether `mesh` is the one `size` was laid out from (same vertex and index counts).
- `struct LightmapCopyBox`: A copy's box in the world, for flatDressing.
- `std::vector<size_t> flatDressing(const std::vector<LightmapCopyBox>& boxes)`: Row 87 round 3: which copies are flat dressing (thinner than 1 cm, lying on another copy: road paint, a decal): baked, the paint hides the ground under it from the sky and other paint on the same spot hides it, so both came out black. They are left out of a bake and keep live light. Indices into `boxes`, in order.
