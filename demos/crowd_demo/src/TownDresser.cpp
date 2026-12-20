// The town kit's models (TownDresser.h): moved from CrowdDemoTown.cpp (task 165b) so the crowd
// demo and the worlds demo's city scene dress the town from the same code.

#include "TownDresser.h"
#include "KitUv.h"

#include "khy/Log.h"
#include "khy/MaterialList.h"
#include "khy/ModelAsset.h"
#include "khy/SceneLoader.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy_crowd {

namespace {

// Each role's piece in Synty POLYGON Shops (its "Shops" half: real textures; the "Generic" half draws
// with Unity shaders), and how many variants it has. Sizes measured with khy_model_info (2026-11-13):
// walls 2.5 x 3.01 m running along +x from the pivot, centred on z, the outside at +z (the awnings
// hang there); floors and ceilings 2.5 m squares from the pivot along +x and +z.
struct KitSource {
    const char* name;  // the first variant's ("..._01"); the others end _02, _03...
    const char* where; // the folder it is in, inside the pack (two halves share names)
    int variants;
    const char* pack = "POLYGON_Shops";
    const char* second = nullptr; // variant 1's own name, when it isn't "..._02" (the wooden fence)
};
const std::array<KitSource, static_cast<size_t>(KitRole::Count)>& kitSources() {
    static const std::array<KitSource, static_cast<size_t>(KitRole::Count)> s{ {
        { "SM_Bld_Base_Wall_01", "/Shops/", 1 },
        { "SM_Bld_Base_Wall_Window_01", "/Shops/", 1 },
        { "SM_Bld_Base_Wall_Window_Double_01", "/Shops/", 1 },
        { "SM_Bld_Base_Wall_Door_01", "/Shops/", 1 },
        { "SM_Bld_Base_Wall_Glass_01", "/Shops/", 1 },
        { "SM_Bld_Base_Wall_Glass_Door_01", "/Shops/", 1 },
        { "SM_Bld_Base_Floor_01", "/Shops/", 1 },
        { "SM_Bld_Base_Ceiling_01", "/Shops/", 1 },
        { "", "", 1 }, // the roof: a plain slab (the kit's roofs are pitched)
        { "SM_Bld_Roof_Edge_01", "/Shops/", 1 },
        { "SM_Bld_Base_Pillar_01", "/Shops/", 1 },
        { "SM_Bld_Base_Wall_Trim_01", "/Generic/", 1 },
        { "SM_Bld_Awning_01", "/Shops/", 5 },
        { "", "", 1 }, // a house's pitched roof: made to its size (kitGable)
        { "", "", 1 }, // its gable ends
        { "", "", 2 }, // a garden's lawn and its path: plain slabs
        { "SM_Env_Fence_White_Straight_01", "/FBX/", 2, "POLYGON_Town", "SM_Env_Fence_Wood_Straight_01" },
        { "SM_Env_Hedge_01", "/FBX/", 3, "POLYGON_Town" },
        // Task 156c: POLYGON Town's house kit, the walls between rooms (three plasters) and the one with a doorway.
        { "SM_Bld_House_InteriorWall_01", "/FBX/", 3, "POLYGON_Town" },
        { "SM_Bld_House_InteriorWall_Door_01", "/FBX/", 1, "POLYGON_Town" },
        { "", "", 4 }, // a stair flight: made to the storey (kitStair)
        // Task 156i: a lift's landing door, POLYGON Office's wall with the lift doors (the shopping
        // district's: POLYGON Shopping Plaza's, kitSet 6), and its car: made to the cell (kitLiftCar).
        { "SM_Bld_Wall_Blank_Elevator_01", "/FBX/", 1, "POLYGON_Office" },
        { "", "", 4 },
    } };
    return s;
}

bool isWall(KitRole r) { return r <= KitRole::ShopGlassDoor; }

// Task 156i: kitModel's sets past POLYGON Office's three wall sets (1 plaster, 2 trim, 3 brick).
constexpr uint8_t kSetMallGlass = 4;   // POLYGON Shopping Plaza's shop fronts
constexpr uint8_t kSetOfficeGlass = 5; // POLYGON Office's tall glass, for an office lobby
constexpr uint8_t kSetMallLift = 6;    // POLYGON Shopping Plaza's lift wall

// Task 156b: each facade style's tint over the pack's brick (KitPiece::style, TownGrammar.h): the pack's
// own, a warm red, a grey, a sand, a dark brown, a pale green-grey. Under 1.1 so no wall glows.
constexpr std::array<glm::vec3, 6> kStyleTints{ { { 1.0f, 1.0f, 1.0f },
                                                  { 1.0f, 0.80f, 0.72f },
                                                  { 0.84f, 0.85f, 0.90f },
                                                  { 1.06f, 0.98f, 0.82f },
                                                  { 0.76f, 0.64f, 0.56f },
                                                  { 0.88f, 0.97f, 0.92f } } };
// Task 156j: each district its own paints (KHY_TOWN_DISTRICT_KITS=1), so it reads as one from above (PC
// batch 22: the overview with and without the district kits looked the same): the office row cool,
// pale stone and steel; the shopping streets warm, cream and terracotta. The centre keeps kStyleTints.
constexpr std::array<glm::vec3, 6> kOfficeTints{ { { 0.92f, 0.95f, 1.0f },
                                                   { 0.78f, 0.82f, 0.88f },
                                                   { 1.0f, 1.0f, 1.0f },
                                                   { 0.70f, 0.74f, 0.80f },
                                                   { 0.86f, 0.90f, 0.95f },
                                                   { 0.95f, 0.95f, 0.93f } } };
constexpr std::array<glm::vec3, 6> kMallTints{ { { 1.06f, 1.0f, 0.88f },
                                                 { 1.0f, 0.86f, 0.74f },
                                                 { 1.08f, 1.04f, 0.94f },
                                                 { 0.98f, 0.78f, 0.66f },
                                                 { 1.05f, 0.95f, 0.80f },
                                                 { 1.08f, 1.02f, 0.86f } } };
bool tintedByStyle(KitRole r) {
    return r == KitRole::Wall || r == KitRole::WallWindow || r == KitRole::WallWindowWide || r == KitRole::WallDoor || r == KitRole::Pillar ||
           r == KitRole::GableEnd;
}
// The houses' roof tiles: red clay, slate, brown.
constexpr std::array<glm::vec3, 3> kRoofTiles{ { { 0.52f, 0.20f, 0.15f }, { 0.27f, 0.29f, 0.33f }, { 0.40f, 0.28f, 0.20f } } };
constexpr float kEaves = 0.35f; // a house roof's overhang past its walls

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The kit's colours for the stand-ins (and the roof): brick, window frames, glass-less openings.
constexpr glm::vec3 kBrick(0.58f, 0.36f, 0.30f);
constexpr glm::vec3 kFrame(0.20f, 0.22f, 0.25f);
constexpr glm::vec3 kWood(0.55f, 0.40f, 0.26f);
constexpr glm::vec3 kPlaster(0.86f, 0.84f, 0.80f);
constexpr glm::vec3 kRoofGrey(0.42f, 0.42f, 0.44f);
constexpr std::array<glm::vec3, 5> kAwnings{ { { 0.70f, 0.18f, 0.16f }, { 0.16f, 0.42f, 0.30f }, { 0.18f, 0.32f, 0.60f }, { 0.80f, 0.60f, 0.20f }, { 0.45f, 0.25f, 0.50f } } };


// POLYGON Shops' walls, floors and ceilings name their surface "A_Wall<N>" (A_Wall22, 26, 34 on the walls,
// 28 on the floor, 40 on the ceiling: soucouyant's khy_model_info, 2026-11-14). The pack's material list
// (Shops_MaterialList_PolygonShops.txt) gives those parts their own tiling images, the walls'
// PolygonShops_Building_Brick_White_01; but a wall with a window or a door is one part of several slots
// (its frame on the atlas), which the catalog leaves to the shared atlas (AssetCatalog::meshTexture), and
// the brick's UVs on the atlas drew dark with colour bands (Kees 2026-11-14 23:36). So the A_Wall surfaces
// get the piece's own non-atlas image from its list (wallImageFor), and a plain colour that the styles
// tint when the pack has no readable copy of it (some ship only a .psd).
bool isWallMaterial(const std::string& material) {
    const std::string m = lower(material);
    if (m.rfind("a_wall", 0) != 0 || m.size() == 6) return false;
    return std::all_of(m.begin() + 6, m.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
}
// The image a piece's material list names for its building surface (a slot not on the pack's atlas, the
// first such), if the pack has it as a file the loader reads; "" if not.
std::string wallImageFor(const khy::CatalogPack& pack, const std::string& mesh) {
    if (!pack.materialList) return {};
    const std::vector<khy::MaterialListSlot>* slots = khy::findMaterialListMesh(*pack.materialList, mesh);
    if (!slots) return {};
    // The list's image by file name or bare name, or a custom-shader slot's own name (task 156g).
    for (const khy::MaterialListSlot& slot : *slots) {
        const std::string image = khy::materialListImage(pack, slot, khy::FoliagePart::Unknown);
        if (image.empty() || image == pack.defaultTexture ||
            std::find(pack.textureVariants.begin(), pack.textureVariants.end(), image) != pack.textureVariants.end())
            continue;
        const std::string ext = lower(std::filesystem::path(image).extension().string());
        if (ext == ".png" || ext == ".tga" || ext == ".jpg") return image;
    }
    return {};
}

} // namespace

void TownDresser::attach(khy::ModelModule* models, const khy::AssetCatalog* catalog, std::string logName, bool logMissing) {
    if (models != m_models || catalog != m_catalog) {
        m_modelIds.clear();
        m_kitModels.clear();
        m_kitFix.clear();
    }
    m_models = models;
    m_catalog = catalog;
    m_logName = std::move(logName);
    m_logMissing = logMissing;
}

void TownDresser::addBox(khy::ModelMesh& m, glm::vec3 lo, glm::vec3 hi) {
    const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& f : n) {
        const glm::vec3 u = std::fabs(f.y) > 0.5f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
        const glm::vec3 v = glm::cross(f, u);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (const glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
            khy::ModelVertex mv;
            mv.position = c + (f + u * k.x + v * k.y) * h;
            mv.normal = f;
            m.vertices.push_back(mv);
        }
        for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) m.indices.push_back(base + k);
    }
}

// A plain box of the piece's size and colour: walls with their opening, floors, the roof slab.
khy::ModelModule::ModelId TownDresser::kitBox(KitRole role, uint8_t variant) {
    const std::string key = std::string("crowd_kit_box_") + kitRoleName(role) + "_" + std::to_string(variant);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    khy::ModelData d;
    d.materials.resize(2);
    d.meshes.resize(2);
    d.meshes[0].material = 0;
    d.meshes[1].material = 1;
    d.materials[0].roughness = d.materials[1].roughness = 0.9f;
    d.materials[0].baseColor = kBrick;
    d.materials[1].baseColor = kFrame;
    const float M = kKitModule, H = kKitStorey + 0.01f, t = 0.11f;
    khy::ModelMesh& a = d.meshes[0];
    khy::ModelMesh& b = d.meshes[1];
    // A wall with an opening x0..x1, y0..y1: the brick round it, a thin frame in it.
    auto wallWithHole = [&](float x0, float x1, float y0, float y1) {
        if (y0 > 0.0f) addBox(a, { 0, 0, -t }, { M, y0, t });
        addBox(a, { 0, y1, -t }, { M, H, t });
        addBox(a, { 0, y0, -t }, { x0, y1, t });
        addBox(a, { x1, y0, -t }, { M, y1, t });
        addBox(b, { x0, y0 > 0.0f ? y0 - 0.02f : 0.0f, -t - 0.01f }, { x1, (y0 > 0.0f ? y0 : 0.0f) + 0.04f, t + 0.01f }); // the sill
        addBox(b, { x0, y1 - 0.04f, -t - 0.01f }, { x1, y1, t + 0.01f });
    };
    switch (role) {
    case KitRole::Wall: addBox(a, { 0, 0, -t }, { M, H, t }); break;
    case KitRole::WallWindow: wallWithHole(0.6f, 1.9f, 1.0f, 2.3f); break;
    case KitRole::WallWindowWide: wallWithHole(0.3f, 2.2f, 1.0f, 2.3f); break;
    case KitRole::WallDoor: wallWithHole(0.75f, 1.75f, 0.0f, 2.3f); break;
    case KitRole::ShopGlass:
    case KitRole::ShopGlassDoor:
        d.materials[0].baseColor = kFrame;
        wallWithHole(0.12f, M - 0.12f, role == KitRole::ShopGlass ? 0.45f : 0.0f, 2.75f);
        break;
    case KitRole::Floor:
        d.materials[0].baseColor = kWood;
        addBox(a, { 0, -0.02f, 0 }, { M, 0.0f, M });
        break;
    case KitRole::Ceiling:
        d.materials[0].baseColor = kPlaster;
        addBox(a, { 0, 0.0f, 0 }, { M, 0.02f, M });
        break;
    case KitRole::Roof:
        d.materials[0].baseColor = kRoofGrey;
        addBox(a, { 0, 0, 0 }, { M, 0.2f, M });
        break;
    case KitRole::RoofEdge:
        d.materials[0].baseColor = kRoofGrey * 0.8f;
        addBox(a, { 0, 0, -0.15f }, { M, 0.25f, 0.15f });
        break;
    case KitRole::Pillar: addBox(a, { -0.2f, 0, -0.2f }, { 0.2f, H, 0.2f }); break;
    case KitRole::Cornice:
        d.materials[0].baseColor = kPlaster;
        addBox(a, { 0, 0, t }, { M, 0.23f, t + 0.08f });
        break;
    case KitRole::Awning:
        d.materials[0].baseColor = kAwnings[variant % kAwnings.size()];
        addBox(a, { 0.05f, 2.30f, t }, { M - 0.05f, 2.40f, 0.9f });
        break;
    case KitRole::Lawn: // a unit slab, scaled to the garden (KitPiece::size): grass, or the path's paving
        d.materials[0].baseColor = variant == 0 ? glm::vec3(0.30f, 0.46f, 0.20f) : glm::vec3(0.62f, 0.58f, 0.52f);
        addBox(a, { 0, 0, 0 }, { 1, 1, 1 });
        break;
    case KitRole::Fence: // a picket fence: two rails and the pickets, white or wood
        d.materials[0].baseColor = variant == 0 ? glm::vec3(0.88f, 0.88f, 0.85f) : kWood;
        addBox(a, { 0, 0.25f, -0.03f }, { M, 0.33f, 0.03f });
        addBox(a, { 0, 0.70f, -0.03f }, { M, 0.78f, 0.03f });
        for (int k = 0; k < 10; ++k) {
            const float x = 0.06f + static_cast<float>(k) * (M - 0.12f) / 9.0f;
            addBox(a, { x - 0.035f, 0.0f, -0.02f }, { x + 0.035f, 0.95f, 0.02f });
        }
        break;
    case KitRole::InnerWall: // a thin plastered wall, under the ceiling
        d.materials[0].baseColor = kPlaster;
        addBox(a, { 0, 0, -0.05f }, { M, kKitStorey - 0.05f, 0.05f });
        break;
    case KitRole::InnerDoor: // and with a doorway in its middle, a frame round it
        d.materials[0].baseColor = kPlaster;
        addBox(a, { 0, 0, -0.05f }, { 0.8f, kKitStorey - 0.05f, 0.05f });
        addBox(a, { 1.7f, 0, -0.05f }, { M, kKitStorey - 0.05f, 0.05f });
        addBox(a, { 0.8f, 2.2f, -0.05f }, { 1.7f, kKitStorey - 0.05f, 0.05f });
        addBox(b, { 0.76f, 0.0f, -0.06f }, { 0.8f, 2.2f, 0.06f });
        addBox(b, { 1.7f, 0.0f, -0.06f }, { 1.74f, 2.2f, 0.06f });
        addBox(b, { 0.76f, 2.2f, -0.06f }, { 1.74f, 2.24f, 0.06f });
        break;
    case KitRole::ElevatorDoor: // task 156i: a plastered wall round a lift's doorway (its doors: liftLeaves)
        d.materials[0].baseColor = kPlaster;
        d.materials[1].baseColor = glm::vec3(0.62f, 0.64f, 0.66f);
        d.materials[1].metallic = 0.8f;
        d.materials[1].roughness = 0.35f;
        addBox(a, { 0, 0, -0.05f }, { 0.7f, kKitStorey - 0.05f, 0.05f });
        addBox(a, { 1.8f, 0, -0.05f }, { M, kKitStorey - 0.05f, 0.05f });
        addBox(a, { 0.7f, 2.2f, -0.05f }, { 1.8f, kKitStorey - 0.05f, 0.05f });
        // Its two doors are models of their own (liftLeaves, task 156j), so they slide open.
        addBox(b, { 1.9f, 1.05f, 0.05f }, { 2.0f, 1.25f, 0.07f }); // the call button
        break;
    case KitRole::Hedge:
        d.materials[0].baseColor = glm::vec3(0.18f, 0.34f, 0.14f);
        d.materials[0].roughness = 1.0f;
        addBox(a, { 0, 0, -0.35f }, { M, 1.15f, 0.35f });
        break;
    default: break;
    }
    if (b.vertices.empty()) d.meshes.pop_back();
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const khy::ModelMesh& m : d.meshes)
        for (const khy::ModelVertex& v : m.vertices) {
            d.boundsMin = glm::min(d.boundsMin, v.position);
            d.boundsMax = glm::max(d.boundsMax, v.position);
        }
    const khy::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

// The pack's piece for a role, its glass left out (the engine draws no see-through glass on models,
// and the rooms behind should show), fitted to the kit's frame: a wall or floor whose file is a little
// off 2.5 m is stretched to it, and a ceiling that faces up is turned over. The stand-in without the pack.
khy::ModelModule::ModelId TownDresser::kitModel(KitRole role, uint8_t variant, uint8_t officeSet) {
    const int key = (static_cast<int>(officeSet) * 32 + static_cast<int>(role)) * 16 + variant;
    if (auto it = m_kitModels.find(key); it != m_kitModels.end()) return it->second;
    KitSource src = kitSources()[static_cast<size_t>(role)];
    // POLYGON Office's walls (measured 2.50 x 3.00 m, task 133's probe): the same module in plaster, trim or brick.
    std::string officeName;
    const bool shopGlass = role == KitRole::ShopGlass || role == KitRole::ShopGlassDoor;
    if (officeSet == kSetMallGlass && shopGlass) {
        // Task 156i, the shopping district: POLYGON Shopping Plaza's shop fronts (the same 2.5 m module).
        src = { role == KitRole::ShopGlass ? "SM_Bld_Base_Wall_Glass_01" : "SM_Bld_Base_Wall_Door_Glass_01", "/ShoppingPlaza/", 1, "POLYGON_Shopping_Plaza_Map" };
    } else if (officeSet == kSetOfficeGlass && shopGlass) {
        // The office district's lobbies: POLYGON Office's tall glass, its door in one.
        src = { role == KitRole::ShopGlass ? "SM_Bld_Wall_Glass_Large_01" : "SM_Bld_Wall_Glass_Large_Door_01", "/FBX/", 1, "POLYGON_Office" };
    } else if (officeSet == kSetMallLift && role == KitRole::ElevatorDoor) {
        src = { "SM_Bld_Wall_Elevator_01", "/ShoppingPlaza/", 1, "POLYGON_Shopping_Plaza_Map" };
    } else if (officeSet > 0 && officeSet <= 3 && tintedByStyle(role) && role != KitRole::Pillar && role != KitRole::GableEnd) {
        static constexpr std::array<const char*, 3> kSet{ { "Blank", "Trim", "Brick" } };
        const char* kind = role == KitRole::Wall ? "" : role == KitRole::WallDoor ? "_Door" : "_Window";
        const int which = role == KitRole::WallWindowWide ? 3 : 1;
        officeName = std::string("SM_Bld_Wall_") + kSet[officeSet - 1u] + kind + "_0" + std::to_string(which);
        src = { officeName.c_str(), "/FBX/", 1, "POLYGON_Office" };
    } else if (officeSet > 0) {
        return kitModel(role, variant, 0);
    }
    khy::ModelModule::ModelId id = 0;
    if (src.name[0] != '\0' && m_catalog && m_models) {
        std::string file = src.name;
        const int v = static_cast<int>(variant % std::max(1, src.variants)) + 1;
        if (v == 2 && src.second) file = src.second;
        else file.replace(file.size() - 2, 2, (v < 10 ? "0" : "") + std::to_string(v));
        const khy::CatalogAsset* found = nullptr;
        for (const khy::CatalogAsset& a : m_catalog->assets) {
            if (a.name != file || a.pack.find(src.pack) == std::string::npos) continue;
            if (a.path.find(src.where) != std::string::npos) {
                found = &a;
                break;
            }
            if (!found) found = &a;
        }
        if (found) {
            khy::ModelLoadOptions options = khy::packLoadOptions(*m_catalog, *found);
            // The A_Wall surfaces: the pack's walls image if readable, else a plain colour (isWallMaterial).
            const khy::CatalogPack* pack = m_catalog->pack(found->pack);
            const std::string wallImage = pack ? wallImageFor(*pack, file) : std::string();
            if (pack) {
                options.textureOverride = [wallImage](const std::string& material) { return isWallMaterial(material) ? wallImage : std::string(); };
            }
            int* plainCount = &stats.plainWalls;
            int* imageCount = &stats.wallImages;
            const glm::vec3 plain = role == KitRole::Floor ? kWood : role == KitRole::Ceiling ? kPlaster : kBrick;
            // Task 156f (KitUv.h): the tiling surfaces' UVs from where they are in the piece, so walls,
            // pillars and floors continue each other's pattern over the joints (no seams).
            std::vector<std::string> atlas;
            if (pack) {
                atlas = pack->textureVariants;
                atlas.push_back(pack->defaultTexture);
            }
            const bool seamlessHere = seamless && (isWall(role) || role == KitRole::Pillar || role == KitRole::Floor || role == KitRole::Ceiling);
            const float run = role == KitRole::Pillar ? 0.0f : kKitModule;
            int* seamlessCount = &stats.seamlessSurfaces;
            // Task 156j: a lift wall's door parts (POLYGON Office's "..._Door_L" and "_Door_R") are kept
            // aside for liftLeaves, so they can slide; the wall keeps only its frame.
            auto doors = role == KitRole::ElevatorDoor ? std::make_shared<khy::ModelData>() : std::shared_ptr<khy::ModelData>();
            // Task 156j: its glass kept aside too, for the town's one see-through glass mesh (glassOf).
            auto panes = std::make_shared<khy::ModelData>();
            // Row 156 fix 4 (BUILD 94e57b298, the inside walk at 25-29 s: the top floor's landing a lone window frame over
            // the town): the kit's wall pieces are one-sided sheets facing out, so from inside a building they were culled
            // and only the frames stood. Walls get their backs, as CrowdDemoModule::wallsBothSides gives pack walls (218-13).
            const bool backs = isWall(role) || role == KitRole::InnerWall || role == KitRole::InnerDoor || role == KitRole::ElevatorDoor;
            options.edit = [plainCount, imageCount, plain, wallImage, atlas, seamlessHere, run, seamlessCount, doors, panes, backs](khy::ModelData& d) {
                if (backs)
                    for (khy::ModelMesh& m : d.meshes)
                        if (!m.skinned && m.morphs.empty()) khy::makeTwoSided(m);
                for (khy::ModelMaterial& mat : d.materials) {
                    if (!isWallMaterial(mat.name)) continue;
                    if (!mat.albedoTexture.empty() && mat.albedoTexture == wallImage) {
                        ++*imageCount;
                        continue;
                    }
                    mat.albedoTexture.clear();
                    mat.albedoTextureOriginal.clear(); // plain on purpose: the artist's file it names (a .psd) is not a texture that is missing
                    mat.baseColor = plain;
                    ++*plainCount;
                }
                std::vector<khy::ModelMesh> keep;
                for (khy::ModelMesh& m : d.meshes) {
                    const std::string mat = m.material < d.materials.size() ? lower(d.materials[m.material].name) : std::string();
                    const std::string mesh = lower(m.name);
                    const bool glass = mat.find("glass") != std::string::npos || (mesh.size() > 6 && mesh.rfind("_glass") == mesh.size() - 6);
                    const bool door = doors && (mesh.find("_door_l") != std::string::npos || mesh.find("_door_r") != std::string::npos);
                    if (door) doors->meshes.push_back(std::move(m));
                    else if (glass) panes->meshes.push_back(std::move(m));
                    else keep.push_back(std::move(m));
                }
                d.meshes = std::move(keep);
                if (doors && !doors->meshes.empty()) doors->materials = d.materials;
                if (seamlessHere) {
                    const auto tiles = [&atlas](const khy::ModelMaterial& m) {
                        if (m.albedoTexture.empty() || lower(m.name).find("glass") != std::string::npos) return false;
                        return std::find(atlas.begin(), atlas.end(), m.albedoTexture) == atlas.end();
                    };
                    *seamlessCount += continuousUvs(d, tiles, run, kKitStorey).surfaces;
                }
            };
            try {
                id = m_models->load(found->path, options);
            } catch (const std::exception& e) {
                khy::log::get(m_logName)->warn("{}: {}", file, e.what());
            }
            if (id && doors && !doors->meshes.empty()) m_liftDoorParts[key] = std::move(*doors);
            // By file: a second role or set drawn from the same file loads it from the cache (no edit then).
            if (id) m_fileOf[key] = found->path;
            if (id && !panes->meshes.empty()) m_glassParts[found->path] = std::move(panes->meshes);
        }
    }
    if (officeSet > 0 && !id) { // not installed: the Shops piece (tinted as before)
        id = kitModel(role, variant, 0);
        m_kitModels[key] = id;
        m_kitFix[key] = m_kitFix[(static_cast<int>(role)) * 16 + variant];
        return id;
    }
    glm::mat4 fix(1.0f);
    const khy::ModelData* d = id ? m_models->model(id) : nullptr;
    // Task 156k: a wall piece two modules wide (POLYGON Office's Window_03 and Glass_Large_*: 5.00 m,
    // khy_model_info on soucouyant) was placed unfitted, so each one ran 2.5 m past its module: on the
    // office towers' upper floors the wide windows lay over their neighbours and stuck out past the
    // corners, frames floating in the air (PC run 2026-11-15 21:20). A window wall takes the set's
    // one-module window instead; plain glass is fitted to the module (its mullions stay at its ends);
    // a glass door, whose doorway would be squeezed, takes the centre's Shops door.
    if (d && !d->meshes.empty() && isWall(role) && officeSet > 0 && d->boundsMax.x - d->boundsMin.x > 3.5f) {
        const float width = d->boundsMax.x - d->boundsMin.x;
        khy::ModelModule::ModelId one = 0;
        if (role == KitRole::WallWindowWide) one = kitModel(KitRole::WallWindow, variant, officeSet);
        else if (role != KitRole::ShopGlass) one = kitModel(role, variant, 0);
        if (one) {
            const int oneKey = role == KitRole::WallWindowWide ? (static_cast<int>(officeSet) * 32 + static_cast<int>(KitRole::WallWindow)) * 16 + variant
                                                               : static_cast<int>(role) * 16 + variant;
            m_kitModels[key] = one;
            m_kitFix[key] = m_kitFix[oneKey];
            if (auto f = m_fileOf.find(oneKey); f != m_fileOf.end()) m_fileOf[key] = f->second;
            ++stats.twoModuleSwaps;
            khy::log::get(m_logName)->info("kit: {} in set {} is {:.2f} m wide (two modules): its one-module piece instead", kitRoleName(role), officeSet, width);
            return one;
        }
        fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / width, 1.0f, 1.0f)) *
              glm::translate(glm::mat4(1.0f), glm::vec3(-d->boundsMin.x, -d->boundsMin.y, -(d->boundsMin.z + d->boundsMax.z) * 0.5f));
        if (officeFlip) fix = glm::translate(glm::mat4(1.0f), glm::vec3(kKitModule, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0)) * fix;
        ++stats.twoModuleFits;
        khy::log::get(m_logName)->info("kit: {} in set {} is {:.2f} m wide (two modules): fitted to one", kitRoleName(role), officeSet, width);
        m_kitModels[key] = id;
        m_kitFix[key] = fix;
        return id;
    }
    if (d && !d->meshes.empty()) {
        const glm::vec3 lo = d->boundsMin, hi = d->boundsMax, size = hi - lo;
        if ((role == KitRole::Fence || role == KitRole::Hedge || role == KitRole::InnerWall || role == KitRole::InnerDoor || role == KitRole::ElevatorDoor) && size.x > 0.2f &&
            size.z > 0.0f) {
            // A garden's run (POLYGON Town): its long side along +x from the pivot, stretched to one module,
            // its thickness's middle on the line, its foot on the ground. Turned first if it runs along z.
            // A lift wall never runs along z: POLYGON Office's carries its shaft 2.5 m deep behind it.
            const bool alongZ = size.z > size.x && role != KitRole::ElevatorDoor;
            const glm::mat4 turn = alongZ ? glm::rotate(glm::mat4(1.0f), glm::half_pi<float>(), glm::vec3(0, 1, 0)) : glm::mat4(1.0f);
            const glm::vec3 tlo = alongZ ? glm::vec3(lo.z, lo.y, -hi.x) : lo, thi = alongZ ? glm::vec3(hi.z, hi.y, -lo.x) : hi;
            const float run = thi.x - tlo.x;
            // An inside wall (task 156c) also stands floor to just under the ceiling, whatever its file's height.
            const bool inner = role == KitRole::InnerWall || role == KitRole::InnerDoor || role == KitRole::ElevatorDoor;
            const float tall = inner && thi.y - tlo.y > 0.5f ? (kKitStorey - 0.06f) / (thi.y - tlo.y) : 1.0f;
            // On the line: its thickness's middle; a lift wall's doorway (its door parts), not the middle of
            // wall and shaft together. Task 156k: POLYGON Office's lift wall is (-0.15, 0, -2.50)..(2.65, 3, 0.23)
            // with its doors at z 0.04..0.08, so the middle stood its whole doorway 1.1 m out in the landing.
            float line = (tlo.z + thi.z) * 0.5f;
            if (role == KitRole::ElevatorDoor && size.z > 0.5f) {
                line = thi.z - 0.12f; // no door parts: the front face, a wall's half thickness in
                if (const auto parts = m_liftDoorParts.find(key); parts != m_liftDoorParts.end()) {
                    float zlo = 1e9f, zhi = -1e9f;
                    for (const khy::ModelMesh& m : parts->second.meshes)
                        for (const khy::ModelVertex& v : m.vertices) {
                            zlo = std::min(zlo, v.position.z);
                            zhi = std::max(zhi, v.position.z);
                        }
                    if (zlo <= zhi) line = 0.5f * (zlo + zhi);
                }
                ++stats.liftWallsOnLine;
            }
            fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / std::max(run, 0.01f), tall, 1.0f)) *
                  glm::translate(glm::mat4(1.0f), glm::vec3(-tlo.x, -tlo.y, -line)) * turn;
        } else if (isWall(role) && size.x > 2.0f && size.x < 3.0f) {
            // Along +x from the pivot, exactly a module; its thickness's middle on the wall line.
            fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / size.x, 1.0f, 1.0f)) * glm::translate(glm::mat4(1.0f), glm::vec3(-lo.x, -lo.y, -(lo.z + hi.z) * 0.5f));
            // An Office wall whose outside is its -z face (KHY_TOWN_OFFICE_FLIP=1): turned about the run's middle.
            if (officeSet > 0 && officeFlip)
                fix = glm::translate(glm::mat4(1.0f), glm::vec3(kKitModule, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0)) * fix;
            if (officeSet > 0) ++stats.office;
        } else if ((role == KitRole::Floor || role == KitRole::Ceiling) && size.x > 2.0f && size.z > 2.0f) {
            // Which way does it face? A ceiling must face down, a floor up.
            float ny = 0.0f;
            for (const khy::ModelMesh& m : d->meshes)
                for (const khy::ModelVertex& v : m.vertices) ny += v.normal.y;
            const bool flip = role == KitRole::Ceiling ? ny > 0.0f : ny < 0.0f;
            fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / size.x, 1.0f, kKitModule / size.z)) * glm::translate(glm::mat4(1.0f), glm::vec3(-lo.x, -lo.y, -lo.z));
            if (flip) // turned over about its own x middle line: z runs back to front, so the tile stays on its square
                fix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, kKitModule)) * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(1, 0, 0)) * fix;
        }
        ++stats.fromPack;
    } else {
        if (src.name[0] != '\0' && m_logMissing)
            khy::log::get(m_logName)->info("kit: {} not in {} (a plain stand-in is drawn)", kitRoleName(role), src.pack);
        id = kitBox(role, variant);
        ++stats.boxes;
    }
    m_kitModels[key] = id;
    m_kitFix[key] = fix;
    return id;
}

// A house's pitched roof (KitRole::GableRoof) or its two gable ends (GableEnd), at its real size
// (`size`: the footprint along x and z, the ridge's height over the walls' top), in the house plan's
// frame from its corner: the ridge along x, the eaves `kEaves` past the walls all round. Both faces of
// the roof are drawn, so it closes seen from under the eaves too.
khy::ModelModule::ModelId TownDresser::kitGable(KitRole role, glm::vec3 size, uint8_t variant) {
    const std::string key = std::string("crowd_kit_") + kitRoleName(role) + "_" + std::to_string(std::lround(size.x * 100.0f)) + "x" +
                            std::to_string(std::lround(size.z * 100.0f)) + "x" + std::to_string(std::lround(size.y * 100.0f)) + "_" + std::to_string(variant);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    khy::ModelData d;
    d.materials.resize(1);
    d.meshes.resize(1);
    d.meshes[0].material = 0;
    d.materials[0].roughness = 0.85f;
    khy::ModelMesh& m = d.meshes[0];
    // A quad a b c e, wound so it faces `out` (the engine's front faces: (b - a) x (c - a) points out).
    auto quad = [&m](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 e, glm::vec3 out) {
        glm::vec3 n = glm::cross(b - a, c - a);
        if (glm::dot(n, out) < 0.0f) {
            std::swap(b, e);
            n = -n;
        }
        n = glm::normalize(n);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (const glm::vec3& p : { a, b, c, e }) {
            khy::ModelVertex v;
            v.position = p;
            v.normal = n;
            m.vertices.push_back(v);
        }
        for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) m.indices.push_back(base + k);
    };
    const float W = size.x, D = size.z, R = size.y;
    if (role == KitRole::GableRoof) {
        d.materials[0].baseColor = kRoofTiles[variant % kRoofTiles.size()];
        // Each slope from its eave to the ridge, run on past the walls by kEaves (down at the pitch), a
        // slab `t` thick: its top, its underside and the eave's edge.
        const float drop = kEaves * (2.0f * R / std::max(D, 0.01f));
        const float x0 = -kEaves, x1 = W + kEaves, zr = D * 0.5f, t = 0.12f;
        const glm::vec3 up(0.0f, t, 0.0f);
        for (int side = 0; side < 2; ++side) {
            const float ze = side == 0 ? -kEaves : D + kEaves;
            const float away = side == 0 ? -1.0f : 1.0f; // the slope looks this way along z (and up)
            const glm::vec3 e0(x0, -drop, ze), e1(x1, -drop, ze), r0(x0, R, zr), r1(x1, R, zr);
            const glm::vec3 slopeOut(0.0f, 0.5f * D, away * R);
            quad(e0 + up, e1 + up, r1 + up, r0 + up, slopeOut);
            quad(e0, e1, r1, r0, -slopeOut);
            quad(e0, e1, e1 + up, e0 + up, glm::vec3(0.0f, 0.0f, away));
        }
        // The slab's ends under the gables' line, at either side.
        for (int end = 0; end < 2; ++end) {
            const float x = end == 0 ? x0 : x1;
            const glm::vec3 outX(end == 0 ? -1.0f : 1.0f, 0.0f, 0.0f);
            quad({ x, -drop, -kEaves }, { x, R, zr }, glm::vec3(x, R, zr) + up, glm::vec3(x, -drop, -kEaves) + up, outX);
            quad({ x, -drop, D + kEaves }, { x, R, zr }, glm::vec3(x, R, zr) + up, glm::vec3(x, -drop, D + kEaves) + up, outX);
        }
    } else {
        // The two triangles over the end walls, on the walls' outside faces (kKitWallHalf out), facing out.
        d.materials[0].baseColor = kBrick;
        for (int end = 0; end < 2; ++end) {
            const float x = end == 0 ? -kKitWallHalf : W + kKitWallHalf;
            const glm::vec3 a(x, 0.0f, -kKitWallHalf), b(x, 0.0f, D + kKitWallHalf), apex(x, R, D * 0.5f);
            const uint32_t base = static_cast<uint32_t>(m.vertices.size());
            const glm::vec3 n(end == 0 ? -1.0f : 1.0f, 0.0f, 0.0f);
            for (const glm::vec3& p : { a, b, apex }) {
                khy::ModelVertex v;
                v.position = p;
                v.normal = n;
                m.vertices.push_back(v);
            }
            // Wound to face n: (b - a) x (apex - a) points -x, so the -x end takes it as is.
            if (end == 0) m.indices.insert(m.indices.end(), { base, base + 1, base + 2 });
            else m.indices.insert(m.indices.end(), { base, base + 2, base + 1 });
        }
    }
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const khy::ModelVertex& v : m.vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    const khy::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

// A stair flight in its kit cell (KitRole::Stair, task 156c), in the plan's frame from the cell's corner:
// the flight climbs one half of the cell from the side it opens to (`open`: +z, +x, -z, -x) to the far
// side, a storey up, and lands on a slab over the other half, from which the floor above is reached
// through the same side. Each step is a slab, not a solid block, so the flight over it keeps its
// headroom (the flights of a stairwell are a storey apart all along).
khy::ModelModule::ModelId TownDresser::kitStair(uint8_t open) {
    const std::string key = std::string("crowd_kit_stair_") + std::to_string(open % 8);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    khy::ModelData d;
    d.materials.resize(1);
    d.meshes.resize(1);
    d.meshes[0].material = 0;
    d.materials[0].baseColor = kWood;
    d.materials[0].roughness = 0.8f;
    const float M = kKitModule, H = kKitStorey, inset = kKitWallHalf + 0.02f;
    // Task 156e: two flights with a half landing between, in the one cell (a "U" stair). One straight
    // flight of 12 steps rose 3 m in 2.4 m (51 degrees) and its top ran into the back wall (soucouyant's
    // look at the 156c build, frame 1650). Now: up the near half away from the open side, round on the
    // landing along the back wall, up the far half towards the open side again, so one steps off the top
    // into the room the stair opens to, on every storey. 8 + 8 steps of 0.19 m over 0.18 m.
    // Built for opening to +z, then turned about the cell's middle.
    constexpr int kSteps = 8;
    constexpr float kLanding = 0.9f, kSpine = 0.03f;
    std::vector<std::pair<glm::vec3, glm::vec3>> boxes;
    const float rise = 0.5f * H / static_cast<float>(kSteps), back = inset + kLanding, run = (M - back) / static_cast<float>(kSteps);
    const float mid = 0.5f * M;
    for (int k = 0; k < kSteps; ++k) {
        // The first flight, on the x < M/2 half: from the open side (z = M) towards the landing.
        const float z1 = M - static_cast<float>(k) * run, z0 = z1 - run - 0.02f;
        const float top = static_cast<float>(k + 1) * rise;
        boxes.push_back({ { inset, std::max(0.0f, top - 0.28f), std::max(z0, back) }, { mid - kSpine, top, z1 } });
        // The second, on the other half: from the landing back to the open side.
        const float w0 = back + static_cast<float>(k) * run, w1 = w0 + run + 0.02f;
        const float top2 = 0.5f * H + static_cast<float>(k + 1) * rise;
        boxes.push_back({ { mid + kSpine, top2 - 0.28f, w0 }, { M - inset, top2, std::min(w1, M) } });
    }
    boxes.push_back({ { inset, 0.5f * H - 0.16f, inset }, { M - inset, 0.5f * H, back + 0.02f } }); // the half landing
    boxes.push_back({ { mid - kSpine, 0.0f, back }, { mid + kSpine, 0.5f * H, M } });             // the wall between the flights
    if (open & 4u) {
        // The last flight: on the storey above the drop to the first flight is railed off, along the
        // open side's near half and between the flights.
        boxes.push_back({ { inset, H, M - 0.05f }, { mid + kSpine, H + 0.95f, M } });
        boxes.push_back({ { mid - kSpine, H, back }, { mid + kSpine, H + 0.95f, M } });
        boxes.push_back({ { inset, H, back - 0.05f }, { mid - kSpine, H + 0.95f, back } });
    }
    const float turn = static_cast<float>(open % 4) * 90.0f; // +z, +x, -z, -x: as kitFacing turns +z
    const float a = glm::radians(turn), c = std::cos(a), sn = std::sin(a);
    auto turned = [&](glm::vec3 p) {
        const glm::vec2 q(p.x - 0.5f * M, p.z - 0.5f * M);
        return glm::vec3(q.x * c + q.y * sn + 0.5f * M, p.y, -q.x * sn + q.y * c + 0.5f * M);
    };
    khy::ModelMesh& m = d.meshes[0];
    for (const auto& [lo, hi] : boxes) {
        khy::ModelMesh box;
        addBox(box, lo, hi);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (khy::ModelVertex v : box.vertices) {
            v.position = turned(v.position);
            const glm::vec3 n = v.normal;
            v.normal = glm::vec3(n.x * c + n.z * sn, n.y, -n.x * sn + n.z * c);
            m.vertices.push_back(v);
        }
        for (uint32_t i : box.indices) m.indices.push_back(base + i);
    }
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const khy::ModelVertex& v : m.vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    const khy::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

// Task 156i: a lift's car at the foot of its shaft (KitRole::ElevatorCar), made to the cell: a steel box
// 1.9 m wide and deep, 2.3 m high, open on its door's side (`open`: +z, +x, -z, -x as kitStair's), a
// handrail round the inside. The shaft's other storeys show its doors closed (KitRole::ElevatorDoor).
khy::ModelModule::ModelId TownDresser::kitLiftCar(uint8_t open) {
    const std::string key = std::string("crowd_kit_liftcar_") + std::to_string(open % 4);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    khy::ModelData d;
    d.materials.resize(1);
    d.meshes.resize(1);
    d.meshes[0].material = 0;
    // Row 156 fix 2 (BUILD f6cf67b52, 13 and 18 s of the inside walk): all of the car was one bare metal (0.7 metallic):
    // shut in, it mirrored only the dark sky light, so the ride was a flat dark-blue box with its lamp. The walls are
    // now a satin panel (they take the lamp's light), the floor dark and rough, the handrail bright steel; the doors stay
    // brushed steel, so they stand out from the walls.
    d.materials[0].baseColor = glm::vec3(0.66f, 0.63f, 0.57f);
    d.materials[0].metallic = 0.1f;
    d.materials[0].roughness = 0.55f;
    // Fix 4 (BUILD 94e57b298: the log had the eye inside the car, its material the satin one, and the picture still one
    // flat dark wall): nothing lights a shut car in its shaft (the ceiling panel glows but casts no light). The walls are
    // lit panels: they give off a little light of their own, so the car reads; the doors stay unlit steel.
    d.materials[0].emissive = glm::vec3(0.32f, 0.30f, 0.27f);
    const float M = kKitModule, w = 1.9f, h = 2.3f, t = 0.04f, lo = 0.5f * (M - w), hi = lo + w;
    // In the frame where the door side is +z (turned below).
    std::vector<std::pair<glm::vec3, glm::vec3>> boxes{
        { { lo, 0.0f, lo }, { hi, 0.05f, hi } },          // floor
        { { lo, h - t, lo }, { hi, h, hi } },             // ceiling
        { { lo, 0.0f, lo }, { hi, h, lo + t } },          // back
        { { lo, 0.0f, lo }, { lo + t, h, hi } },          // sides
        { { hi - t, 0.0f, lo }, { hi, h, hi } },
        { { lo + t, 0.9f, lo + t }, { hi - t, 0.94f, lo + 0.08f } }, // the handrail
        // Task 156k: its front, a fixed panel either side of the doorway and a header over it; the doors
        // (carDoors) slide behind the panels.
        { { lo, 0.0f, hi - t }, { kCarDoorLo, h, hi } },
        { { kCarDoorHi, 0.0f, hi - t }, { hi, h, hi } },
        { { kCarDoorLo, kCarDoorHigh, hi - t }, { kCarDoorHi, h, hi } },
    };
    const float turn = static_cast<float>(open % 4) * 90.0f;
    const float a = glm::radians(turn), c = std::cos(a), sn = std::sin(a);
    auto turned = [&](glm::vec3 p) {
        const glm::vec2 q(p.x - 0.5f * M, p.z - 0.5f * M);
        return glm::vec3(q.x * c + q.y * sn + 0.5f * M, p.y, -q.x * sn + q.y * c + 0.5f * M);
    };
    khy::ModelMesh carWalls, carFloor, carRail;
    for (size_t b = 0; b < boxes.size(); ++b) {
        const auto& [blo, bhi] = boxes[b];
        khy::ModelMesh& m = b == 0 ? carFloor : b == 5 ? carRail : carWalls; // boxes[0] the floor, [5] the handrail
        khy::ModelMesh box;
        addBox(box, blo, bhi);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (khy::ModelVertex v : box.vertices) {
            v.position = turned(v.position);
            const glm::vec3 n = v.normal;
            v.normal = glm::vec3(n.x * c + n.z * sn, n.y, -n.x * sn + n.z * c);
            m.vertices.push_back(v);
        }
        for (uint32_t i : box.indices) m.indices.push_back(base + i);
    }
    d.meshes[0] = std::move(carWalls);
    d.meshes[0].material = 0;
    // Task 156j: a lit panel under its ceiling, so the car reads from the landing and from inside
    // (the shaft was 8 s of dark close-up in PC batch 22's walk). In the cell's middle: no turn.
    d.materials.push_back({});
    d.materials[1].baseColor = glm::vec3(0.95f, 0.93f, 0.88f);
    d.materials[1].emissive = glm::vec3(2.2f, 2.1f, 1.9f);
    d.meshes.push_back({});
    d.meshes[1].material = 1;
    addBox(d.meshes[1], { 0.5f * M - 0.6f, h - t - 0.02f, 0.5f * M - 0.6f }, { 0.5f * M + 0.6f, h - t, 0.5f * M + 0.6f });
    d.materials.push_back({}); // 2: the floor, dark and rough
    d.materials[2].baseColor = glm::vec3(0.13f, 0.12f, 0.11f);
    d.materials[2].roughness = 0.9f;
    d.materials.push_back({}); // 3: the handrail, bright steel
    d.materials[3].baseColor = glm::vec3(0.9f, 0.9f, 0.92f);
    d.materials[3].metallic = 1.0f;
    d.materials[3].roughness = 0.25f;
    carFloor.material = 2;
    carRail.material = 3;
    d.meshes.push_back(std::move(carFloor));
    d.meshes.push_back(std::move(carRail));
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const khy::ModelMesh& mesh : d.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            d.boundsMin = glm::min(d.boundsMin, v.position);
            d.boundsMax = glm::max(d.boundsMax, v.position);
        }
    const khy::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

// Task 156j: a lift's two doors, apart from its wall (kitModel(ElevatorDoor)) so they slide open: the
// pack's own door parts when its lift wall has them (POLYGON Office), else two brushed-steel leaves in
// the stand-in's doorway (0.70..1.80 m along the wall, 2.2 m high, inside the wall's thickness).
TownDresser::LiftLeaves TownDresser::liftLeaves(uint8_t officeSet) {
    if (auto it = m_liftLeaves.find(officeSet); it != m_liftLeaves.end()) return it->second;
    LiftLeaves out;
    const int key = (static_cast<int>(officeSet) * 32 + static_cast<int>(KitRole::ElevatorDoor)) * 16;
    if (m_models) kitModel(KitRole::ElevatorDoor, 0, officeSet);
    const auto parts = m_liftDoorParts.find(key);
    if (m_models && parts != m_liftDoorParts.end()) {
        out.fix = m_kitFix[key];
        for (int side = 0; side < 2; ++side) {
            khy::ModelData d;
            d.materials = parts->second.materials;
            for (const khy::ModelMesh& m : parts->second.meshes)
                if ((lower(m.name).find(side == 0 ? "_door_l" : "_door_r") != std::string::npos)) d.meshes.push_back(m);
            if (d.meshes.empty()) continue;
            d.boundsMin = glm::vec3(1e9f);
            d.boundsMax = glm::vec3(-1e9f);
            for (const khy::ModelMesh& m : d.meshes)
                for (const khy::ModelVertex& v : m.vertices) {
                    d.boundsMin = glm::min(d.boundsMin, v.position);
                    d.boundsMax = glm::max(d.boundsMax, v.position);
                }
            // Its width along the kit's wall (+x) once fitted: as far as it slides.
            float lo = 1e9f, hi = -1e9f;
            for (int c = 0; c < 8; ++c) {
                const glm::vec3 corner((c & 1) ? d.boundsMax.x : d.boundsMin.x, (c & 2) ? d.boundsMax.y : d.boundsMin.y, (c & 4) ? d.boundsMax.z : d.boundsMin.z);
                const float x = (out.fix * glm::vec4(corner, 1.0f)).x;
                lo = std::min(lo, x);
                hi = std::max(hi, x);
            }
            const std::string name = "crowd_kit_lift_leaf_" + std::to_string(officeSet) + (side == 0 ? "_l" : "_r");
            const khy::ModelModule::ModelId id = m_models->add(std::move(d), name);
            (side == 0 ? out.left : out.right) = id;
            out.slide = std::max(out.slide, hi - lo);
            out.fromPack = true;
        }
    }
    if (m_models && (!out.left || !out.right)) {
        // The stand-in's leaves, in the kit's frame (no fix).
        out = LiftLeaves{};
        for (int side = 0; side < 2; ++side) {
            const std::string name = std::string("crowd_kit_lift_leaf_box") + (side == 0 ? "_l" : "_r");
            khy::ModelModule::ModelId id = m_models->find(name);
            if (!id) {
                khy::ModelData d;
                d.materials.resize(1);
                d.materials[0].baseColor = glm::vec3(0.62f, 0.64f, 0.66f);
                d.materials[0].metallic = 0.8f;
                d.materials[0].roughness = 0.35f;
                d.meshes.resize(1);
                if (side == 0) addBox(d.meshes[0], { 0.70f, 0.0f, -0.03f }, { 1.25f, 2.2f, 0.03f });
                else addBox(d.meshes[0], { 1.25f, 0.0f, -0.03f }, { 1.80f, 2.2f, 0.03f });
                d.boundsMin = side == 0 ? glm::vec3(0.70f, 0.0f, -0.03f) : glm::vec3(1.25f, 0.0f, -0.03f);
                d.boundsMax = side == 0 ? glm::vec3(1.25f, 2.2f, 0.03f) : glm::vec3(1.80f, 2.2f, 0.03f);
                id = m_models->add(std::move(d), name);
            }
            (side == 0 ? out.left : out.right) = id;
        }
        out.slide = 0.55f;
        if (m_logMissing && parts == m_liftDoorParts.end() && officeSet != 0)
            khy::log::get(m_logName)->info("kit: lift wall set {} has no door parts of its own; plain steel doors in its doorway", officeSet);
    }
    m_liftLeaves[officeSet] = out;
    return out;
}

// Task 156j: a piece's glass in the town's frame, both faces (its panes are single quads or thin
// boxes, seen from the street and from inside), for one see-through mesh drawn after everything
// opaque (DynamicMeshRenderer::drawTranslucent). PC batch 22: without it the open glass sides of the
// top floors read as empty air with frames floating in it.
int TownDresser::glassOf(const KitPiece& p, std::vector<khy::Vertex>& vertices, std::vector<uint32_t>& indices, glm::vec3 tint) {
    if (!m_models || p.role == KitRole::GableRoof || p.role == KitRole::GableEnd || p.role == KitRole::Stair || p.role == KitRole::ElevatorCar) return 0;
    const uint8_t set = setFor(p);
    const int key = (static_cast<int>(set) * 32 + static_cast<int>(p.role)) * 16 + p.variant;
    if (!m_kitModels.count(key)) kitModel(p.role, p.variant, set);
    // A set not installed draws the Shops piece (kitModel's fallback): its file's glass then.
    auto file = m_fileOf.find(key);
    if (file == m_fileOf.end()) file = m_fileOf.find(static_cast<int>(p.role) * 16 + p.variant);
    if (file == m_fileOf.end()) return 0;
    const auto it = m_glassParts.find(file->second);
    if (it == m_glassParts.end()) return 0;
    glm::mat4 t = glm::translate(glm::mat4(1.0f), p.pos);
    t = glm::rotate(t, glm::radians(p.yaw), glm::vec3(0, 1, 0));
    t = t * m_kitFix[key];
    const glm::mat3 n = glm::transpose(glm::inverse(glm::mat3(t)));
    int triangles = 0;
    for (const khy::ModelMesh& m : it->second) {
        for (int side = 0; side < 2; ++side) {
            const uint32_t base = static_cast<uint32_t>(vertices.size());
            for (const khy::ModelVertex& v : m.vertices) {
                khy::Vertex out{};
                out.position = glm::vec3(t * glm::vec4(v.position, 1.0f));
                glm::vec3 normal = n * v.normal;
                const float len = glm::length(normal);
                normal = len > 1e-6f ? normal / len : glm::vec3(0.0f, 1.0f, 0.0f);
                out.normal = side == 0 ? normal : -normal;
                out.color = tint;
                out.uv = glm::vec2(0.25f, 0.02f); // drawTranslucent: a light filter, clear
                vertices.push_back(out);
            }
            for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
                const uint32_t a = base + m.indices[i], b = base + m.indices[i + 1], c = base + m.indices[i + 2];
                if (side == 0) indices.insert(indices.end(), { a, b, c });
                else indices.insert(indices.end(), { a, c, b });
                ++triangles;
            }
        }
    }
    return triangles;
}

bool TownDresser::liftDoors(const KitPiece& p, float open, Piece& left, Piece& right) {
    if (p.role != KitRole::ElevatorDoor || !m_models) return false;
    const LiftLeaves l = liftLeaves(setFor(p));
    if (!l.left || !l.right) return false;
    glm::mat4 t = glm::translate(glm::mat4(1.0f), p.pos);
    t = glm::rotate(t, glm::radians(p.yaw), glm::vec3(0, 1, 0));
    const float d = std::clamp(open, 0.0f, 1.0f) * l.slide;
    left = Piece{ l.left, t * glm::translate(glm::mat4(1.0f), glm::vec3(-d, 0.0f, 0.0f)) * l.fix, false, glm::vec3(1.0f) };
    right = Piece{ l.right, t * glm::translate(glm::mat4(1.0f), glm::vec3(d, 0.0f, 0.0f)) * l.fix, false, glm::vec3(1.0f) };
    return true;
}

bool TownDresser::carDoors(const KitPiece& car, float y, float open, Piece& left, Piece& right) {
    if (car.role != KitRole::ElevatorCar || !m_models) return false;
    constexpr float M = kKitModule, w = 1.9f, t = 0.04f, hi = 0.5f * (M - w) + w, half = 0.5f * (kCarDoorHi - kCarDoorLo);
    // The leaves in the door frame (the doorway on +z, as kitLiftCar before its turn), just inside the front.
    khy::ModelModule::ModelId ids[2]{};
    for (int side = 0; side < 2; ++side) {
        const std::string name = std::string("crowd_kit_car_leaf") + (side == 0 ? "_l" : "_r");
        ids[side] = m_models->find(name);
        if (ids[side]) continue;
        khy::ModelData d;
        d.materials.resize(1);
        d.materials[0].baseColor = glm::vec3(0.66f, 0.68f, 0.70f);
        d.materials[0].metallic = 0.8f;
        d.materials[0].roughness = 0.3f;
        d.meshes.resize(1);
        const float x0 = side == 0 ? kCarDoorLo : kCarDoorLo + half;
        addBox(d.meshes[0], { x0, 0.05f, hi - t - 0.035f }, { x0 + half, kCarDoorHigh, hi - t - 0.005f });
        d.boundsMin = glm::vec3(x0, 0.05f, hi - t - 0.035f);
        d.boundsMax = glm::vec3(x0 + half, kCarDoorHigh, hi - t - 0.005f);
        ids[side] = m_models->add(std::move(d), name);
    }
    // The car's turn (its variant: the doorway's side), about the cell's middle, as kitLiftCar.
    const float a = glm::radians(static_cast<float>(car.variant % 4) * 90.0f);
    const glm::mat4 turn = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f * M, 0.0f, 0.5f * M)) * glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0)) *
                           glm::translate(glm::mat4(1.0f), glm::vec3(-0.5f * M, 0.0f, -0.5f * M));
    glm::mat4 at = glm::translate(glm::mat4(1.0f), car.pos + glm::vec3(0.0f, y, 0.0f));
    at = glm::rotate(at, glm::radians(car.yaw), glm::vec3(0, 1, 0)) * turn;
    const float d = std::clamp(open, 0.0f, 1.0f) * (half - 0.02f); // behind the fixed panels, a lip left showing
    left = Piece{ ids[0], at * glm::translate(glm::mat4(1.0f), glm::vec3(-d, 0.0f, 0.0f)), false, glm::vec3(1.0f) };
    right = Piece{ ids[1], at * glm::translate(glm::mat4(1.0f), glm::vec3(d, 0.0f, 0.0f)), false, glm::vec3(1.0f) };
    return true;
}

uint8_t TownDresser::setFor(const KitPiece& p) const {
    static constexpr std::array<uint8_t, 6> kOfficeSet{ { 0, 1, 2, 1, 0, 1 } };
    const bool plainWall = p.role == KitRole::Wall || p.role == KitRole::WallWindow || p.role == KitRole::WallWindowWide || p.role == KitRole::WallDoor;
    const bool shopGlass = p.role == KitRole::ShopGlass || p.role == KitRole::ShopGlassDoor;
    const FacadeKit facade = districtKits ? static_cast<FacadeKit>(p.kit) : FacadeKit::Shops;
    uint8_t set = officeWalls && plainWall ? kOfficeSet[p.style % kOfficeSet.size()] : 0;
    if (facade == FacadeKit::Office && plainWall) set = static_cast<uint8_t>(1 + p.style % 3);
    if (facade == FacadeKit::Office && shopGlass) set = kSetOfficeGlass;
    if (facade == FacadeKit::Mall && shopGlass) set = kSetMallGlass;
    if (facade == FacadeKit::Mall && p.role == KitRole::ElevatorDoor) set = kSetMallLift;
    return set;
}

bool TownDresser::piece(const KitPiece& p, Piece& out) {
    if (!m_models) return false;
    const bool gable = p.role == KitRole::GableRoof || p.role == KitRole::GableEnd;
    // Task 156b, KHY_TOWN_OFFICE_WALLS=1: styles 1, 3 and 5 in POLYGON Office's plaster (tinted to their
    // paint), 2 in its trim; 0 and 4 stay the Shops brick. Task 156i, the districts (FacadeKit): the
    // shopping district's shop fronts from POLYGON Shopping Plaza; the office district all in POLYGON
    // Office (plaster, trim and brick by style, tall glass lobbies). KHY_TOWN_DISTRICT_KITS=0: every
    // building in the centre's kit, as 156h. (setFor)
    const uint8_t set = setFor(p);
    const khy::ModelModule::ModelId id = gable                               ? kitGable(p.role, p.size, p.variant)
                                         : p.role == KitRole::Stair        ? kitStair(p.variant)
                                         : p.role == KitRole::ElevatorCar  ? kitLiftCar(p.variant)
                                                                           : kitModel(p.role, p.variant, set);
    if (!id) return false;
    const int key = (static_cast<int>(set) * 32 + static_cast<int>(p.role)) * 16 + p.variant;
    glm::mat4 t = glm::translate(glm::mat4(1.0f), p.pos);
    t = glm::rotate(t, glm::radians(p.yaw), glm::vec3(0, 1, 0));
    if (p.role == KitRole::Lawn) t = glm::scale(t, glm::max(p.size, glm::vec3(0.001f)));
    else if (!gable && p.role != KitRole::Stair && p.role != KitRole::ElevatorCar) t = t * m_kitFix[key];
    out.model = id;
    out.transform = t;
    const FacadeKit facade = districtKits ? static_cast<FacadeKit>(p.kit) : FacadeKit::Shops;
    const bool district = facade == FacadeKit::Office || facade == FacadeKit::Mall;
    out.tinted = tintedByStyle(p.role) && (district || p.style != 0) && set != 2;
    const std::array<glm::vec3, 6>& tints = facade == FacadeKit::Office ? kOfficeTints : facade == FacadeKit::Mall ? kMallTints : kStyleTints;
    out.tint = out.tinted ? tints[p.style % tints.size()] : glm::vec3(1.0f);
    // Task 156k: the districts' roofs in their own colour, since from above a town is mostly its roofs
    // (PC run 2026-11-15 21:20: the overview with and without the district kits still barely differed,
    // the wall paints show only from the street): the office row slate blue, the shopping streets
    // terracotta; the centre keeps the grey. KHY_TOWN_DISTRICT_KITS=0: grey everywhere, as before.
    if (district && p.role == KitRole::Roof) { // the plain slab (the parapet keeps its pack's look)
        out.tinted = true;
        out.tint = facade == FacadeKit::Office ? glm::vec3(0.66f, 0.82f, 1.10f) : glm::vec3(1.10f, 0.68f, 0.48f); // under 1.1: nothing glows
    }
    ++stats.pieces;
    return true;
}

} // namespace khy_crowd
