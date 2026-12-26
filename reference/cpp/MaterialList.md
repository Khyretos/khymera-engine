# khy/MaterialList.h

Synty's MaterialList_*.txt (at the root of a POLYGON / NatureBiomes pack): which material slot each mesh part uses in the pack's Unity project, and the images that slot draws. The FBX files hold placeholder materials ("lambert2058", no texture), so for foliage this list is the only place that says leaves are leafPatch_04.tga and branches Branches_01.tga (cut-out images), not the pack atlas. The format:

- `struct MaterialListSlot`: One material slot of a mesh: its name and options.
- `struct MaterialList`: A pack's material list: each mesh and its slots.
- `void parseMaterialList(std::istream& in, MaterialList& into)`: Adds what `in` lists to `into`.
- `[[nodiscard]] bool readMaterialList(const std::string& path, MaterialList& into)`: The same from a file; false when it can't be read.
- `std::string materialListTexture(const MaterialListSlot& slot, FoliagePart part)`: The image (file name, as listed) a slot draws on a part, or "" when it draws none the engine can use: "Albedo" for plain materials; for foliage the leaf image on leaves and the trunk image on the trunk (Unknown: the leaves). Triplanar, water and other shader-specific maps are left alone: they aren't mapped by the mesh's UVs.
- `const std::vector<MaterialListSlot>* findMaterialListMesh(const MaterialList& list, const std::string& meshName)`: The slots of a mesh part, by its name; a part listed under its finest authored LOD only ("..._LOD0") is found from any of its levels. Null when the list doesn't have it.
