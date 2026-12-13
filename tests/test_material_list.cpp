#include "TestEnv.h"
#include "khy/MaterialList.h"

#include "khy/AssetCatalog.h"
#include "khy/ModelAsset.h"
#include "khy/SceneLoader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace {

// As Synty writes them: Windows line ends, four-space steps, a tree whose
// LOD0 draws leaves and trunk from one slot, a card, a triplanar rock.
const char* kList =
    "Prefab Name: SM_Env_Tree_01\r\n"
    "    Mesh Name: SM_Env_Tree_01_Branches_LOD0\r\n"
    "        Slot: Branches_01\r\n"
    "            _Leaf_Texture: Branches_01.tga (_Leaf_Texture)\r\n"
    "            _Trunk_Texture: Branches_01.tga (_Trunk_Texture)\r\n"
    "    Mesh Name: SM_Env_Tree_01_LOD0\r\n"
    "        Slot: Tree_Mat_03\r\n"
    "            _Leaf_Texture: leafPatch_04.tga (_Leaf_Texture)\r\n"
    "            _Leaf_Normal: leafPatch_04_Normals.tga (_Leaf_Normal)\r\n"
    "            _Trunk_Texture: Nature_Texture_01.png (_Trunk_Texture)\r\n"
    "    Mesh Name: SM_Env_Tree_01_LOD3\r\n"
    "        Slot: Card_Tree_01\r\n"
    "            _Leaf_Texture: treeCard_01.tga (_Leaf_Texture)\r\n"
    "\r\n"
    "Prefab Name: SM_Env_Tree_01_Alt\r\n"
    "    Mesh Name: SM_Env_Tree_01_LOD0\r\n"
    "        Slot: Something_Else\r\n"
    "            Albedo: Other.png (_Albedo_Map)\r\n"
    "\r\n"
    "Prefab Name: SM_Env_Rock_01\r\n"
    "    Mesh Name: SM_Env_Rock_01\r\n"
    "        Slot: Rock_Triplanar_01\r\n"
    "            _Triplanar_Texture_Top: RockWall_Texture_01.png (_Triplanar_Texture_Top)\r\n"
    "    Mesh Name: SM_Env_Rock_Plain_01\r\n"
    "        Slot: Plain_Mat_01\r\n"
    "            No textures assigned\r\n"
    "    Mesh Name: SM_Env_Crate_01\r\n"
    "        Slot: Atlas_Mat_01\r\n"
    "            Albedo: Nature_Texture_01.png (_Albedo_Map)\r\n"
    "            Emission: Nature_Emissive_01.png (_Emission_Map)\r\n";

khy::MaterialList parsed() {
    khy::MaterialList list;
    std::istringstream in(kList);
    khy::parseMaterialList(in, list);
    return list;
}

fs::path tempDir(const char* name) {
    fs::path d = khy_test::tempRoot() / name;
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

// A Synty-like tree as OBJ: a finest and a coarser level of the tree and
// of its branches, a card, and a part with no LOD suffix. The tree's LOD0
// has a leaf quad (vertex colour blue 1) and a trunk triangle (blue 0).
fs::path writeTreeObj(const fs::path& dir) {
    std::ofstream obj(dir / "SM_Env_Tree_01.obj");
    obj << "v 0 0 0 0.3 1 1\nv 1 0 0 0.3 1 1\nv 1 1 0 0.3 1 1\nv 0 1 0 0.3 1 1\n" // 1-4: leaves
           "v 0 0 1 0.2 0 0\nv 1 0 1 0.2 0 0\nv 0 3 1 0.2 0 0\n"                  // 5-7: trunk
           "v 0 0 2\nv 1 0 2\nv 0 1 2\n"                                          // 8-10: plain
           "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
           "o SM_Env_Tree_01_LOD0\nf 1/1 2/2 3/3 4/4\nf 5/1 6/2 7/3\n"
           "o SM_Env_Tree_01_LOD1\nf 1/1 2/2 3/3\n"
           "o SM_Env_Tree_01_LOD3\nf 8/1 9/2 10/3\n"
           "o SM_Env_Tree_01_Branches_LOD0\nf 8/1 9/2 10/3\n"
           "o SM_Env_Tree_01_Branches_LOD1\nf 8/1 9/2 10/3\n"
           "o Pebble\nf 8/1 9/2 10/3\n";
    return dir / "SM_Env_Tree_01.obj";
}

std::vector<std::string> partNames(const khy::ModelData& m) {
    std::vector<std::string> names;
    names.reserve(m.meshes.size());
    for (const khy::ModelMesh& mesh : m.meshes) names.push_back(mesh.name);
    std::sort(names.begin(), names.end());
    return names;
}

} // namespace

TEST(MaterialList, ParsesMeshesSlotsAndTextures) {
    const khy::MaterialList list = parsed();
    EXPECT_EQ(list.prefabs, 3u);
    EXPECT_EQ(list.meshes.size(), 6u);
    const auto* lod0 = khy::findMaterialListMesh(list, "SM_Env_Tree_01_LOD0");
    ASSERT_NE(lod0, nullptr);
    ASSERT_EQ(lod0->size(), 1u); // the _Alt prefab's repeat of it is not added
    EXPECT_EQ(lod0->front().name, "Tree_Mat_03");
    ASSERT_EQ(lod0->front().textures.size(), 3u);
    EXPECT_EQ(lod0->front().textures[0].first, "_Leaf_Texture");
    EXPECT_EQ(lod0->front().textures[0].second, "leafPatch_04.tga");
    const auto* plain = khy::findMaterialListMesh(list, "sm_env_rock_plain_01"); // any case
    ASSERT_NE(plain, nullptr);
    EXPECT_TRUE(plain->front().textures.empty());
}

TEST(MaterialList, PicksTheImageForEachHalf) {
    const khy::MaterialList list = parsed();
    const auto& tree = khy::findMaterialListMesh(list, "SM_Env_Tree_01_LOD0")->front();
    EXPECT_EQ(khy::materialListTexture(tree, khy::FoliagePart::Leaves), "leafPatch_04.tga");
    EXPECT_EQ(khy::materialListTexture(tree, khy::FoliagePart::Trunk), "Nature_Texture_01.png");
    EXPECT_EQ(khy::materialListTexture(tree, khy::FoliagePart::Unknown), "leafPatch_04.tga");
    const auto& branches = khy::findMaterialListMesh(list, "SM_Env_Tree_01_Branches_LOD0")->front();
    EXPECT_EQ(khy::materialListTexture(branches, khy::FoliagePart::Trunk), "Branches_01.tga");
    const auto& crate = khy::findMaterialListMesh(list, "SM_Env_Crate_01")->front();
    EXPECT_EQ(khy::materialListTexture(crate, khy::FoliagePart::Unknown), "Nature_Texture_01.png");
    // Triplanar maps aren't UV-mapped; a slot with none draws none.
    EXPECT_EQ(khy::materialListTexture(khy::findMaterialListMesh(list, "SM_Env_Rock_01")->front(), khy::FoliagePart::Unknown), "");
    EXPECT_EQ(khy::materialListTexture(khy::findMaterialListMesh(list, "SM_Env_Rock_Plain_01")->front(), khy::FoliagePart::Unknown), "");
}

TEST(MaterialList, CoarserLevelsFallBackToTheFinestListed) {
    const khy::MaterialList list = parsed();
    EXPECT_EQ(khy::findMaterialListMesh(list, "SM_Env_Tree_01_LOD2"), khy::findMaterialListMesh(list, "SM_Env_Tree_01_LOD0"));
    EXPECT_EQ(khy::findMaterialListMesh(list, "SM_Env_Tree_01_Branches_LOD1"), khy::findMaterialListMesh(list, "SM_Env_Tree_01_Branches_LOD0"));
    EXPECT_EQ(khy::findMaterialListMesh(list, "SM_Env_Bush_01_LOD0"), nullptr);
    EXPECT_EQ(khy::findMaterialListMesh(list, "SM_Env_Bush_01"), nullptr);
}

TEST(ModelAsset, AuthoredLodNames) {
    int level = 0;
    EXPECT_EQ(khy::authoredLodBase("SM_Env_Tree_01_LOD2", &level), "SM_Env_Tree_01");
    EXPECT_EQ(level, 2);
    EXPECT_EQ(khy::authoredLodBase("SM_Env_Tree_01_Branches_lod0", &level), "SM_Env_Tree_01_Branches");
    EXPECT_EQ(level, 0);
    EXPECT_EQ(khy::authoredLodBase("SM_Env_Tree_01", &level), "SM_Env_Tree_01");
    EXPECT_EQ(level, -1);
    EXPECT_EQ(khy::authoredLodBase("SM_Env_Tree_01_LOD", &level), "SM_Env_Tree_01_LOD");
    EXPECT_EQ(level, -1);
    EXPECT_EQ(khy::authoredLodBase("SM_Prop_Block_01", &level), "SM_Prop_Block_01");
    EXPECT_EQ(level, -1);
    EXPECT_EQ(khy::authoredLodBase("_LOD1", &level), "_LOD1"); // no name before it
    EXPECT_EQ(level, -1);
}

TEST(ModelAsset, KeepsOnlyTheFinestAuthoredLod) {
    const fs::path dir = tempDir("khy_tree_lods");
    const std::string path = writeTreeObj(dir).string();
    const khy::ModelData finest = khy::loadModel(path);
    EXPECT_EQ(partNames(finest), (std::vector<std::string>{ "Pebble", "SM_Env_Tree_01_Branches_LOD0", "SM_Env_Tree_01_LOD0" }));
    EXPECT_EQ(finest.triangleCount(), 2u + 1u + 1u + 1u);
    EXPECT_NEAR(finest.boundsMax.y, 3.0f, 1e-4f); // bounds of the parts kept
    khy::ModelLoadOptions all;
    all.finestAuthoredLod = false;
    EXPECT_EQ(khy::loadModel(path, all).meshes.size(), 6u);
    fs::remove_all(dir);
}

TEST(ModelAsset, SplitsFoliageByVertexColourAndTexturesEachHalf) {
    const fs::path dir = tempDir("khy_tree_foliage");
    const std::string path = writeTreeObj(dir).string();
    khy::ModelLoadOptions opts;
    opts.splitFoliage = true;
    opts.textureForMesh = [](const std::string& mesh, khy::FoliagePart part) -> khy::MeshTexture {
        if (mesh == "SM_Env_Tree_01_LOD0") return part == khy::FoliagePart::Leaves ? khy::MeshTexture{ "/leaf.tga", true, {} } : khy::MeshTexture{ "/atlas.png", false, {} };
        if (mesh == "SM_Env_Tree_01_Branches_LOD0") return { "/branches.tga", false, {} };
        return {};
    };
    const khy::ModelData m = khy::loadModel(path, opts);
    const khy::ModelMesh* leaves = nullptr;
    const khy::ModelMesh* trunk = nullptr;
    for (const khy::ModelMesh& mesh : m.meshes) {
        if (mesh.name != "SM_Env_Tree_01_LOD0") continue;
        (mesh.foliage == khy::FoliagePart::Leaves ? leaves : trunk) = &mesh;
    }
    ASSERT_NE(leaves, nullptr);
    ASSERT_NE(trunk, nullptr);
    EXPECT_EQ(trunk->foliage, khy::FoliagePart::Trunk);
    EXPECT_EQ(leaves->indices.size(), 12u); // the quad, front and back
    EXPECT_EQ(trunk->indices.size(), 3u);
    EXPECT_EQ(m.materials[leaves->material].albedoTexture, "/leaf.tga");
    EXPECT_EQ(m.materials[leaves->material].name, "leaf");
    EXPECT_EQ(m.materials[trunk->material].albedoTexture, "/atlas.png");
    EXPECT_TRUE(m.materials[leaves->material].alphaTest); // its shadow has the card's holes
    EXPECT_FALSE(m.materials[trunk->material].alphaTest);
    for (const khy::ModelMesh& mesh : m.meshes) {
        if (mesh.name == "SM_Env_Tree_01_Branches_LOD0") {
            EXPECT_EQ(m.materials[mesh.material].albedoTexture, "/branches.tga");
        } else if (mesh.name == "Pebble") {
            EXPECT_EQ(m.materials[mesh.material].albedoTexture, ""); // the file's own material
        }
    }
    fs::remove_all(dir);
}

TEST(ModelAsset, TwoSidedAddsBacksOnlyWhereMissing) {
    khy::ModelMesh card;
    for (glm::vec3 p : { glm::vec3(0, 0, 0), glm::vec3(1, 0, 0), glm::vec3(0, 1, 0) }) {
        khy::ModelVertex v;
        v.position = p;
        v.normal = { 0, 0, 1 };
        card.vertices.push_back(v);
    }
    card.indices = { 0, 1, 2 };
    EXPECT_EQ(khy::makeTwoSided(card), 1u);
    ASSERT_EQ(card.indices.size(), 6u);
    ASSERT_EQ(card.vertices.size(), 6u);
    EXPECT_EQ(card.vertices[card.indices[3]].normal, glm::vec3(0, 0, -1));
    // Front: 0 1 2; back: the same corners the other way round.
    EXPECT_EQ(card.vertices[card.indices[4]].position, glm::vec3(0, 1, 0));
    EXPECT_EQ(card.vertices[card.indices[5]].position, glm::vec3(1, 0, 0));
    EXPECT_EQ(khy::makeTwoSided(card), 0u); // it has its backs now
    EXPECT_EQ(card.indices.size(), 6u);
}

TEST(ModelAsset, ThinSheetsGetTheirBacksWhateverTheyAreCalledAndSolidThingsDoNot) {
    auto quad = [](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, khy::ModelMesh& m) {
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (glm::vec3 p : { a, b, c, d }) {
            khy::ModelVertex v;
            v.position = p;
            v.normal = { 0, 0, 1 };
            m.vertices.push_back(v);
        }
        m.indices.insert(m.indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    };
    khy::ModelData wall; // 3 m x 2.5 m plane, one sided
    wall.meshes.resize(1);
    quad({ 0, 0, 0 }, { 3, 0, 0 }, { 3, 2.5f, 0 }, { 0, 2.5f, 0 }, wall.meshes[0]);
    EXPECT_EQ(khy::makeThinSheetsTwoSided(wall), 2u);
    EXPECT_EQ(wall.meshes[0].indices.size(), 12u) << "the triangle count doubled";
    khy::ModelData block; // a 1 m cube face is not a sheet
    block.meshes.resize(1);
    quad({ 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, block.meshes[0]);
    quad({ 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 }, block.meshes[0]);
    EXPECT_EQ(khy::makeThinSheetsTwoSided(block), 0u);
    EXPECT_EQ(block.meshes[0].indices.size(), 12u);
}

TEST(AssetCatalog, MaterialListGivesEachMeshPartItsImage) {
    const fs::path root = tempDir("khy_catalog_material_list");
    const fs::path pack = root / "POLYGON_NatureBiomes_Test";
    fs::create_directories(pack / "FBX");
    fs::create_directories(pack / "Textures" / "Plants");
    std::ofstream(pack / "MaterialList_PNB_Core.txt", std::ios::binary) << kList;
    for (const char* f : { "Textures/Plants/leafPatch_04.tga", "Textures/Plants/Branches_01.tga", "Textures/Nature_Texture_01.png" })
        std::ofstream(pack / f) << "x";
    writeTreeObj(pack / "FBX");
    const khy::AssetCatalog c = khy::AssetCatalog::scan(root.string());
    const khy::CatalogAsset* tree = c.find("SM_Env_Tree_01");
    ASSERT_NE(tree, nullptr);
    const khy::CatalogPack* p = c.pack(tree->pack);
    ASSERT_NE(p, nullptr);
    ASSERT_NE(p->materialList, nullptr);
    auto name = [](const std::string& s) { return fs::path(s).filename().string(); };
    const khy::MeshTexture leaves = c.meshTexture(*tree, "SM_Env_Tree_01_LOD0", khy::FoliagePart::Leaves);
    EXPECT_EQ(name(leaves.image), "leafPatch_04.tga");
    EXPECT_TRUE(leaves.twoSided); // a cut-out card
    const khy::MeshTexture trunk = c.meshTexture(*tree, "SM_Env_Tree_01_LOD0", khy::FoliagePart::Trunk);
    EXPECT_EQ(name(trunk.image), "Nature_Texture_01.png");
    EXPECT_FALSE(trunk.twoSided); // the pack's atlas
    EXPECT_EQ(name(c.meshTexture(*tree, "SM_Env_Tree_01_Branches_LOD0", khy::FoliagePart::Trunk).image), "Branches_01.tga");
    EXPECT_EQ(c.meshTexture(*tree, "SM_Env_Tree_01_LOD3", khy::FoliagePart::Leaves).image, ""); // treeCard_01.tga isn't there
    EXPECT_EQ(c.meshTexture(*tree, "Pebble", khy::FoliagePart::Unknown).image, "");

    // Loaded as a pack asset: leaves, trunk and branches each with their image.
    const khy::ModelData m = khy::loadModel(tree->path, khy::packLoadOptions(c, *tree));
    std::vector<std::string> textures;
    for (const khy::ModelMesh& mesh : m.meshes)
        if (mesh.name != "Pebble") textures.push_back(name(m.materials[mesh.material].albedoTexture));
    std::sort(textures.begin(), textures.end());
    EXPECT_EQ(textures, (std::vector<std::string>{ "Branches_01.tga", "Nature_Texture_01.png", "leafPatch_04.tga" }));
    fs::remove_all(root);
}

// Task 156g: the building packs' one-line slots ("Name (Image)", the image without its extension), two
// lists one folder down (POLYGON Shops' Shops/ and Generic/), and "Uses custom shader" slots named
// like their image. The shops' walls found no brick before (the lists were read at the root only).
const char* kShopsList =
    "Prefab Name: SM_Bld_Base_Wall_01\r\n"
    "    Mesh Name: SM_Bld_Base_Wall_01\r\n"
    "        Slot: PolygonShops_Mat_Base_Brick_White_01 (PolygonShops_Building_Brick_White_01)\r\n"
    "        Slot: PolygonShops_Mat_Base_Brick_White_01 (PolygonShops_Building_Brick_White_01)\r\n"
    "\r\n"
    "Prefab Name: SM_Bld_Base_Wall_Window_01\r\n"
    "    Mesh Name: SM_Bld_Base_Wall_Window_01\r\n"
    "        Slot: PolygonShops_Mat_01_A (PolygonShops_Texture_01_A)\r\n"
    "        Slot: PolygonShops_Mat_Base_Brick_White_01 (PolygonShops_Building_Brick_White_01)\r\n"
    "    Mesh Name: SM_Bld_Base_Wall_Window_01_Glass\r\n"
    "        Slot: PolygonShops_Glass_01 (No Albedo Texture)\r\n";
const char* kGenericList =
    "Prefab Name: SM_Bld_Base_Wall_01\r\n"
    "    Mesh Name: SM_Bld_Base_Wall_01\r\n"
    "        Slot: Generic_Brick (Uses custom shader)\r\n"
    "        Slot: Generic_Plaster (Uses custom shader)\r\n"
    "\r\n"
    "Prefab Name: SM_Bld_Base_45_Wall_Half_01\r\n"
    "    Mesh Name: SM_Bld_Base_45_Wall_Half_01\r\n"
    "        Slot: Generic_Brick (Uses custom shader)\r\n";

TEST(MaterialList, ReadsTheBuildingPacksOneLineSlots) {
    khy::MaterialList list;
    std::istringstream shops(kShopsList), generic(kGenericList);
    khy::parseMaterialList(generic, list); // the Generic list first: the Shops one still wins the wall
    khy::parseMaterialList(shops, list);
    const auto* wall = khy::findMaterialListMesh(list, "SM_Bld_Base_Wall_01");
    ASSERT_NE(wall, nullptr);
    ASSERT_EQ(wall->size(), 2u);
    EXPECT_EQ(wall->front().name, "PolygonShops_Mat_Base_Brick_White_01");
    EXPECT_EQ(khy::materialListTexture(wall->front(), khy::FoliagePart::Unknown), "PolygonShops_Building_Brick_White_01");
    const auto* glass = khy::findMaterialListMesh(list, "SM_Bld_Base_Wall_Window_01_Glass");
    ASSERT_NE(glass, nullptr);
    EXPECT_EQ(khy::materialListTexture(glass->front(), khy::FoliagePart::Unknown), ""); // "No Albedo Texture"
    EXPECT_FALSE(glass->front().customShader);
    const auto* half = khy::findMaterialListMesh(list, "SM_Bld_Base_45_Wall_Half_01");
    ASSERT_NE(half, nullptr);
    EXPECT_EQ(half->front().name, "Generic_Brick");
    EXPECT_TRUE(half->front().customShader);
    EXPECT_TRUE(half->front().textures.empty());
}

TEST(AssetCatalog, ShopsWallsFindTheirBrickImages) {
    const fs::path root = tempDir("khy_catalog_shops_bricks");
    const fs::path pack = root / "POLYGON_Shops";
    fs::create_directories(pack / "FBX");
    fs::create_directories(pack / "Shops" / "Textures");
    fs::create_directories(pack / "Generic" / "Textures");
    std::ofstream(pack / "Shops" / "MaterialList_PolygonShops.txt", std::ios::binary) << kShopsList;
    std::ofstream(pack / "Generic" / "MaterialList_PolygonGeneric.txt", std::ios::binary) << kGenericList;
    for (const char* f : { "Shops/Textures/PolygonShops_Building_Brick_White_01.png", "Shops/Textures/PolygonShops_Texture_01_A.png", "Generic/Textures/Generic_Brick.png" })
        std::ofstream(pack / f) << "x";
    writeTreeObj(pack / "FBX");
    const khy::AssetCatalog c = khy::AssetCatalog::scan(root.string());
    const khy::CatalogAsset* any = c.find("SM_Env_Tree_01");
    ASSERT_NE(any, nullptr);
    const khy::CatalogPack* p = c.pack(any->pack);
    ASSERT_NE(p, nullptr);
    ASSERT_NE(p->materialList, nullptr) << "the lists one folder down are read";
    auto name = [](const std::string& s) { return fs::path(s).filename().string(); };
    // The plain wall: both slots the white brick (named without ".png").
    const khy::MeshTexture wall = c.meshTexture(*any, "SM_Bld_Base_Wall_01", khy::FoliagePart::Unknown);
    EXPECT_EQ(name(wall.image), "PolygonShops_Building_Brick_White_01.png");
    // A window wall: atlas and brick differ, so the part is left to the atlas; its brick slot still names the image.
    EXPECT_EQ(c.meshTexture(*any, "SM_Bld_Base_Wall_Window_01", khy::FoliagePart::Unknown).image, "");
    const auto* window = khy::findMaterialListMesh(*p->materialList, "SM_Bld_Base_Wall_Window_01");
    ASSERT_NE(window, nullptr);
    EXPECT_EQ(name(khy::materialListImage(*p, (*window)[1], khy::FoliagePart::Unknown)), "PolygonShops_Building_Brick_White_01.png");
    // A Generic-only part: "Generic_Brick (Uses custom shader)" is Generic/Textures/Generic_Brick.png.
    EXPECT_EQ(name(c.meshTexture(*any, "SM_Bld_Base_45_Wall_Half_01", khy::FoliagePart::Unknown).image), "Generic_Brick.png");
    fs::remove_all(root);
}

// 15f: the party kept a person's options and loaded them later, the first
// time someone picked that person; the catalog the callbacks read had gone
// by then (SIGSEGV in AssetCatalog::pack). Options from the shared_ptr
// overload keep their catalog, so a load after it left scope looks the same.
TEST(AssetCatalog, KeptPackOptionsOutliveTheirCatalog) {
    const fs::path root = tempDir("khy_catalog_kept_options");
    const fs::path pack = root / "POLYGON_NatureBiomes_Test";
    fs::create_directories(pack / "FBX");
    fs::create_directories(pack / "Textures" / "Plants");
    std::ofstream(pack / "MaterialList_PNB_Core.txt", std::ios::binary) << kList;
    for (const char* f : { "Textures/Plants/leafPatch_04.tga", "Textures/Plants/Branches_01.tga", "Textures/Nature_Texture_01.png" })
        std::ofstream(pack / f) << "x";
    writeTreeObj(pack / "FBX");
    std::string path;
    khy::ModelLoadOptions kept;
    {
        const auto c = std::make_shared<const khy::AssetCatalog>(khy::AssetCatalog::scan(root.string()));
        const khy::CatalogAsset* tree = c->find("SM_Env_Tree_01");
        ASSERT_NE(tree, nullptr);
        path = tree->path;
        kept = khy::packLoadOptions(c, *tree);
        ASSERT_TRUE(kept.textureForMesh);
    } // the only catalog handle the caller had is gone
    auto name = [](const std::string& s) { return fs::path(s).filename().string(); };
    const khy::ModelData m = khy::loadModel(path, kept);
    std::vector<std::string> textures;
    for (const khy::ModelMesh& mesh : m.meshes)
        if (mesh.name != "Pebble") textures.push_back(name(m.materials[mesh.material].albedoTexture));
    std::sort(textures.begin(), textures.end());
    EXPECT_EQ(textures, (std::vector<std::string>{ "Branches_01.tga", "Nature_Texture_01.png", "leafPatch_04.tga" }));
    fs::remove_all(root);
}

// Task 224 import gap (Kreative Destruction: the wire fence drawn with the pack atlas, the pickup's windows red): a
// mesh the list draws with two images, split by material in the file. The material the file left untextured gets the
// image that isn't the atlas (a cut-out, from both sides); untextured glass looks like glass, not an atlas patch; a
// skinned vehicle (SK_) finds its static name's (SM_) entry.
TEST(AssetCatalog, AFenceWiresUntexturedMaterialGetsItsCutOutImage) {
    const fs::path root = tempDir("khy_catalog_fence");
    const fs::path pack = root / "POLYGON_Construction_Test";
    fs::create_directories(pack / "FBX");
    fs::create_directories(pack / "Textures");
    std::ofstream(pack / "MaterialList_PolygonConstruction.txt", std::ios::binary)
        << "Prefab Name: SM_Prop_Fence_Wire_01\r\n"
           "    Mesh Name: SM_Prop_Fence_Wire_01\r\n"
           "        Slot: PolygonConstruction_Mat_01_A\r\n"
           "            Albedo: PolygonConstruction_Texture_01_A.png (_Albedo_Map)\r\n"
           "        Slot: Fence_Alpha_Mat\r\n"
           "            Albedo: Fence_Alpha.tga (_Albedo_Map)\r\n"
           "\r\n"
           "Prefab Name: SM_Veh_Pickup_01\r\n"
           "    Mesh Name: SM_Veh_Pickup_01\r\n"
           "        Slot: PolygonConstruction_Mat_01_A\r\n"
           "            Albedo: PolygonConstruction_Texture_01_A.png (_Albedo_Map)\r\n";
    for (const char* f : { "Textures/PolygonConstruction_Texture_01_A.png", "Textures/Fence_Alpha.tga" }) std::ofstream(pack / f) << "x";
    // The fence: posts with the atlas (a material naming it), the wire untextured ("lambert2").
    std::ofstream(pack / "FBX" / "SM_Prop_Fence_Wire_01.mtl") << "newmtl PolygonConstruction_Mat_01_A\nKd 1 1 1\nmap_Kd PolygonConstruction_Texture_01_A.png\n"
                                                                  "newmtl lambert2\nKd 0.5 0.5 0.5\n";
    std::ofstream(pack / "FBX" / "SM_Prop_Fence_Wire_01.obj") << "mtllib SM_Prop_Fence_Wire_01.mtl\n"
                                                                  "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nv 1 0 1\nv 0 1 1\nvt 0 0\nvt 1 0\nvt 0 1\n"
                                                                  "o SM_Prop_Fence_Wire_01\nusemtl PolygonConstruction_Mat_01_A\nf 1/1 2/2 3/3\n"
                                                                  "usemtl lambert2\nf 4/1 5/2 6/3\n";
    // The pickup, skinned by name: its body with the atlas, its windows untextured "Glass".
    std::ofstream(pack / "FBX" / "SK_Veh_Pickup_01.mtl") << "newmtl PolygonConstruction_Mat_01_A\nKd 1 1 1\nmap_Kd PolygonConstruction_Texture_01_A.png\n"
                                                             "newmtl Glass\nKd 0.8 0.8 0.8\n";
    std::ofstream(pack / "FBX" / "SK_Veh_Pickup_01.obj") << "mtllib SK_Veh_Pickup_01.mtl\n"
                                                             "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 1\nv 1 0 1\nv 0 1 1\nvt 0 0\nvt 1 0\nvt 0 1\n"
                                                             "o SK_Veh_Pickup_01\nusemtl PolygonConstruction_Mat_01_A\nf 1/1 2/2 3/3\n"
                                                             "usemtl Glass\nf 4/1 5/2 6/3\n";
    const khy::AssetCatalog c = khy::AssetCatalog::scan(root.string());
    auto name = [](const std::string& s) { return fs::path(s).filename().string(); };

    const khy::CatalogAsset* fence = c.find("SM_Prop_Fence_Wire_01");
    ASSERT_NE(fence, nullptr);
    const khy::MeshTexture slots = c.meshTexture(*fence, "SM_Prop_Fence_Wire_01", khy::FoliagePart::Unknown);
    EXPECT_EQ(slots.image, "");
    ASSERT_EQ(slots.slots.size(), 2u);
    EXPECT_TRUE(slots.slots[0].atlas);
    EXPECT_FALSE(slots.slots[1].atlas);
    const khy::ModelData f = khy::loadModel(fence->path, khy::packLoadOptions(c, *fence));
    ASSERT_EQ(f.meshes.size(), 2u);
    int wire = 0, posts = 0;
    for (const khy::ModelMesh& mesh : f.meshes) {
        const khy::ModelMaterial& mat = f.materials[mesh.material];
        if (name(mat.albedoTexture) == "Fence_Alpha.tga") {
            ++wire;
            EXPECT_TRUE(mat.alphaTest);
            EXPECT_EQ(mesh.indices.size(), 6u); // both sides
        } else if (name(mat.albedoTexture) == "PolygonConstruction_Texture_01_A.png") {
            ++posts;
            EXPECT_FALSE(mat.alphaTest);
        }
    }
    EXPECT_EQ(wire, 1);
    EXPECT_EQ(posts, 1);

    const khy::CatalogAsset* pickup = c.find("SK_Veh_Pickup_01");
    ASSERT_NE(pickup, nullptr);
    ASSERT_NE(khy::findMaterialListMesh(*c.pack(pickup->pack)->materialList, "SK_Veh_Pickup_01"), nullptr) << "SK_ finds the SM_ entry";
    const khy::ModelData v = khy::loadModel(pickup->path, khy::packLoadOptions(c, *pickup));
    bool glass = false;
    for (const khy::ModelMaterial& mat : v.materials)
        if (mat.name == "Glass") {
            glass = true;
            EXPECT_EQ(mat.albedoTexture, "") << "not the atlas";
            EXPECT_LT(mat.baseColor.r, 0.3f);
            EXPECT_LT(mat.roughness, 0.2f);
        }
    EXPECT_TRUE(glass);
    fs::remove_all(root);
}
