#pragma once

#include "kke/ModelAsset.h"

#include <iosfwd>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace kke {

// Synty's MaterialList_*.txt (at the root of a POLYGON / NatureBiomes
// pack): which material slot each mesh part uses in the pack's Unity
// project, and the images that slot draws. The FBX files hold placeholder
// materials ("lambert2058", no texture), so for foliage this list is the
// only place that says leaves are leafPatch_04.tga and branches
// Branches_01.tga (cut-out images), not the pack atlas. The format:
//
//   Prefab Name: SM_Env_Tree_Meadow_01
//       Mesh Name: SM_Env_Tree_Meadow_01_LOD0
//           Slot: Tree_Mat_03
//               _Leaf_Texture: leafPatch_04.tga (_Leaf_Texture)
//               _Trunk_Texture: PolygonNatureBiomes_Meadow_Texture_01.png (_Trunk_Texture)
//
// ("No textures assigned" for a slot with none; Windows line ends.)
//
// The building packs (POLYGON Town, Shops, Office...) write a slot on one
// line, the image's name (no extension) in brackets:
//
//       Mesh Name: SM_Bld_Base_Wall_01
//           Slot: PolygonShops_Mat_Base_Brick_White_01 (PolygonShops_Building_Brick_White_01)
//           Slot: PolygonShops_Glass_01 (No Albedo Texture)
//           Slot: Generic_Brick (Uses custom shader)
//
// The bracket becomes the slot's "Albedo"; "Uses custom shader" names no
// image (customShader: the slot's own name is then the best guess, as in
// POLYGON Shops' Generic/Textures/Generic_Brick.png). Task 156g.

// One material slot of a mesh: its name and options.
struct MaterialListSlot {
    std::string name;
    std::vector<std::pair<std::string, std::string>> textures; // ("_Leaf_Texture", "leafPatch_04.tga"), in file order
    bool customShader = false; // "(Uses custom shader)": no image named
};

// A pack's material list: each mesh and its slots.
struct MaterialList {
    // Lower-case mesh name -> its slots, in order. A mesh listed again
    // (another prefab, or a second list of the same pack: POLYGON Shops has
    // Shops/ and Generic/ lists naming the same SM_Bld_Base_* parts) keeps
    // the entry that names more images, the first on a tie.
    std::unordered_map<std::string, std::vector<MaterialListSlot>> meshes;
    size_t prefabs = 0;
};

// Adds what `in` lists to `into`.
void parseMaterialList(std::istream& in, MaterialList& into);
// The same from a file; false when it can't be read.
[[nodiscard]] bool readMaterialList(const std::string& path, MaterialList& into);

// The image (file name, as listed) a slot draws on a part, or "" when it
// draws none the engine can use: "Albedo" for plain materials; for
// foliage the leaf image on leaves and the trunk image on the trunk
// (Unknown: the leaves). Triplanar, water and other shader-specific maps
// are left alone: they aren't mapped by the mesh's UVs.
std::string materialListTexture(const MaterialListSlot& slot, FoliagePart part);

// The slots of a mesh part, by its name; a part listed under its finest
// authored LOD only ("..._LOD0") is found from any of its levels. Null
// when the list doesn't have it.
const std::vector<MaterialListSlot>* findMaterialListMesh(const MaterialList& list, const std::string& meshName);

} // namespace kke
