// The crowd demo's modular buildings and its lights at night (task 133,
// docs/LIVING_TOWN.md "Buildings" and "Lights at night"): each kit role's
// model, the pieces placed, the walls-off view, and the street lamps, shops
// and flats lit from dusk.

#include "CrowdDemoModule.h"
#include "KitUv.h"

#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/MaterialList.h"
#include "kke/SceneLoader.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace kke_crowd {

namespace {

// Each role's piece in Synty POLYGON Shops (its "Shops" half: real textures; the "Generic" half draws
// with Unity shaders), and how many variants it has. Sizes measured with kke_model_info (2026-11-13):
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

// A street lamp's lens: warm, and bright enough to read as the light's source, but under the tone
// curve's white point at the night's exposure (DayNight: 2.2), so it keeps its colour. At (6, 4.6, 3)
// it came out as a flat white box next to the camera, blooming (task 133e). The panel's "Lamp glow" and
// KKE_TOWN_LAMP_GLOW scale it.
constexpr glm::vec3 kBulbGlow(1.9f, 1.3f, 0.62f);

// POLYGON Shops' walls, floors and ceilings name their surface "A_Wall<N>" (A_Wall22, 26, 34 on the walls,
// 28 on the floor, 40 on the ceiling: soucouyant's kke_model_info, 2026-11-14). The pack's material list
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
std::string wallImageFor(const kke::CatalogPack& pack, const std::string& mesh) {
    if (!pack.materialList) return {};
    const std::vector<kke::MaterialListSlot>* slots = kke::findMaterialListMesh(*pack.materialList, mesh);
    if (!slots) return {};
    // The list's image by file name or bare name, or a custom-shader slot's own name (task 156g).
    for (const kke::MaterialListSlot& slot : *slots) {
        const std::string image = kke::materialListImage(pack, slot, kke::FoliagePart::Unknown);
        if (image.empty() || image == pack.defaultTexture ||
            std::find(pack.textureVariants.begin(), pack.textureVariants.end(), image) != pack.textureVariants.end())
            continue;
        const std::string ext = lower(std::filesystem::path(image).extension().string());
        if (ext == ".png" || ext == ".tga" || ext == ".jpg") return image;
    }
    return {};
}

bool hourBetween(float h, float on, float off) { return on <= off ? (h >= on && h < off) : (h >= on || h < off); }

} // namespace

void CrowdDemoModule::addBox(kke::ModelMesh& m, glm::vec3 lo, glm::vec3 hi) {
    const glm::vec3 c = (lo + hi) * 0.5f, h = (hi - lo) * 0.5f;
    const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& f : n) {
        const glm::vec3 u = std::fabs(f.y) > 0.5f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
        const glm::vec3 v = glm::cross(f, u);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (const glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
            kke::ModelVertex mv;
            mv.position = c + (f + u * k.x + v * k.y) * h;
            mv.normal = f;
            m.vertices.push_back(mv);
        }
        for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) m.indices.push_back(base + k);
    }
}

// A plain box of the piece's size and colour: walls with their opening, floors, the roof slab.
kke::ModelModule::ModelId CrowdDemoModule::kitBox(KitRole role, uint8_t variant) {
    const std::string key = std::string("crowd_kit_box_") + kitRoleName(role) + "_" + std::to_string(variant);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    kke::ModelData d;
    d.materials.resize(2);
    d.meshes.resize(2);
    d.meshes[0].material = 0;
    d.meshes[1].material = 1;
    d.materials[0].roughness = d.materials[1].roughness = 0.9f;
    d.materials[0].baseColor = kBrick;
    d.materials[1].baseColor = kFrame;
    const float M = kKitModule, H = kKitStorey + 0.01f, t = 0.11f;
    kke::ModelMesh& a = d.meshes[0];
    kke::ModelMesh& b = d.meshes[1];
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
    case KitRole::ElevatorDoor: // task 156i: a plastered wall round a lift's two closed steel doors
        d.materials[0].baseColor = kPlaster;
        d.materials[1].baseColor = glm::vec3(0.62f, 0.64f, 0.66f);
        d.materials[1].metallic = 0.8f;
        d.materials[1].roughness = 0.35f;
        addBox(a, { 0, 0, -0.05f }, { 0.7f, kKitStorey - 0.05f, 0.05f });
        addBox(a, { 1.8f, 0, -0.05f }, { M, kKitStorey - 0.05f, 0.05f });
        addBox(a, { 0.7f, 2.2f, -0.05f }, { 1.8f, kKitStorey - 0.05f, 0.05f });
        addBox(b, { 0.7f, 0.0f, -0.03f }, { 1.24f, 2.2f, 0.03f });
        addBox(b, { 1.26f, 0.0f, -0.03f }, { 1.8f, 2.2f, 0.03f });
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
    for (const kke::ModelMesh& m : d.meshes)
        for (const kke::ModelVertex& v : m.vertices) {
            d.boundsMin = glm::min(d.boundsMin, v.position);
            d.boundsMax = glm::max(d.boundsMax, v.position);
        }
    const kke::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

// The pack's piece for a role, its glass left out (the engine draws no see-through glass on models,
// and the rooms behind should show), fitted to the kit's frame: a wall or floor whose file is a little
// off 2.5 m is stretched to it, and a ceiling that faces up is turned over. The stand-in without the pack.
kke::ModelModule::ModelId CrowdDemoModule::kitModel(KitRole role, uint8_t variant, uint8_t officeSet) {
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
    kke::ModelModule::ModelId id = 0;
    if (src.name[0] != '\0') {
        std::string file = src.name;
        const int v = static_cast<int>(variant % std::max(1, src.variants)) + 1;
        if (v == 2 && src.second) file = src.second;
        else file.replace(file.size() - 2, 2, (v < 10 ? "0" : "") + std::to_string(v));
        const kke::CatalogAsset* found = nullptr;
        for (const kke::CatalogAsset& a : m_catalog.assets) {
            if (a.name != file || a.pack.find(src.pack) == std::string::npos) continue;
            if (a.path.find(src.where) != std::string::npos) {
                found = &a;
                break;
            }
            if (!found) found = &a;
        }
        if (found) {
            kke::ModelLoadOptions options = kke::packLoadOptions(m_catalog, *found);
            // The A_Wall surfaces: the pack's walls image if readable, else a plain colour (isWallMaterial).
            const kke::CatalogPack* pack = m_catalog.pack(found->pack);
            const std::string wallImage = pack ? wallImageFor(*pack, file) : std::string();
            if (pack) {
                options.textureOverride = [wallImage](const std::string& material) { return isWallMaterial(material) ? wallImage : std::string(); };
            }
            int* plainWalls = &m_kitPlainWalls;
            int* wallImages = &m_kitWallImages;
            const glm::vec3 plain = role == KitRole::Floor ? kWood : role == KitRole::Ceiling ? kPlaster : kBrick;
            // Task 156f (KitUv.h): the tiling surfaces' UVs from where they are in the piece, so walls,
            // pillars and floors continue each other's pattern over the joints (no seams).
            std::vector<std::string> atlas;
            if (pack) {
                atlas = pack->textureVariants;
                atlas.push_back(pack->defaultTexture);
            }
            const bool seamless = m_kitSeamless && (isWall(role) || role == KitRole::Pillar || role == KitRole::Floor || role == KitRole::Ceiling);
            const float run = role == KitRole::Pillar ? 0.0f : kKitModule;
            int* seamlessCount = &m_kitSeamlessSurfaces;
            options.edit = [plainWalls, wallImages, plain, wallImage, atlas, seamless, run, seamlessCount](kke::ModelData& d) {
                for (kke::ModelMaterial& mat : d.materials) {
                    if (!isWallMaterial(mat.name)) continue;
                    if (!mat.albedoTexture.empty() && mat.albedoTexture == wallImage) {
                        ++*wallImages;
                        continue;
                    }
                    mat.albedoTexture.clear();
                    mat.baseColor = plain;
                    ++*plainWalls;
                }
                std::vector<kke::ModelMesh> keep;
                for (kke::ModelMesh& m : d.meshes) {
                    const std::string mat = m.material < d.materials.size() ? lower(d.materials[m.material].name) : std::string();
                    const std::string mesh = lower(m.name);
                    const bool glass = mat.find("glass") != std::string::npos || (mesh.size() > 6 && mesh.rfind("_glass") == mesh.size() - 6);
                    if (!glass) keep.push_back(std::move(m));
                }
                d.meshes = std::move(keep);
                if (seamless) {
                    const auto tiles = [&atlas](const kke::ModelMaterial& m) {
                        if (m.albedoTexture.empty() || lower(m.name).find("glass") != std::string::npos) return false;
                        return std::find(atlas.begin(), atlas.end(), m.albedoTexture) == atlas.end();
                    };
                    *seamlessCount += continuousUvs(d, tiles, run, kKitStorey).surfaces;
                }
            };
            try {
                id = m_models->load(found->path, options);
            } catch (const std::exception& e) {
                kke::log::get(name())->warn("{}: {}", file, e.what());
            }
        }
    }
    if (officeSet > 0 && !id) { // not installed: the Shops piece (tinted as before)
        id = kitModel(role, variant, 0);
        m_kitModels[key] = id;
        m_kitFix[key] = m_kitFix[(static_cast<int>(role)) * 16 + variant];
        return id;
    }
    glm::mat4 fix(1.0f);
    const kke::ModelData* d = id ? m_models->model(id) : nullptr;
    if (d && !d->meshes.empty()) {
        const glm::vec3 lo = d->boundsMin, hi = d->boundsMax, size = hi - lo;
        if ((role == KitRole::Fence || role == KitRole::Hedge || role == KitRole::InnerWall || role == KitRole::InnerDoor || role == KitRole::ElevatorDoor) && size.x > 0.2f &&
            size.z > 0.0f) {
            // A garden's run (POLYGON Town): its long side along +x from the pivot, stretched to one module,
            // its thickness's middle on the line, its foot on the ground. Turned first if it runs along z.
            const bool alongZ = size.z > size.x;
            const glm::mat4 turn = alongZ ? glm::rotate(glm::mat4(1.0f), glm::half_pi<float>(), glm::vec3(0, 1, 0)) : glm::mat4(1.0f);
            const glm::vec3 tlo = alongZ ? glm::vec3(lo.z, lo.y, -hi.x) : lo, thi = alongZ ? glm::vec3(hi.z, hi.y, -lo.x) : hi;
            const float run = thi.x - tlo.x;
            // An inside wall (task 156c) also stands floor to just under the ceiling, whatever its file's height.
            const bool inner = role == KitRole::InnerWall || role == KitRole::InnerDoor || role == KitRole::ElevatorDoor;
            const float tall = inner && thi.y - tlo.y > 0.5f ? (kKitStorey - 0.06f) / (thi.y - tlo.y) : 1.0f;
            fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / std::max(run, 0.01f), tall, 1.0f)) *
                  glm::translate(glm::mat4(1.0f), glm::vec3(-tlo.x, -tlo.y, -(tlo.z + thi.z) * 0.5f)) * turn;
        } else if (isWall(role) && size.x > 2.0f && size.x < 3.0f) {
            // Along +x from the pivot, exactly a module; its thickness's middle on the wall line.
            fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / size.x, 1.0f, 1.0f)) * glm::translate(glm::mat4(1.0f), glm::vec3(-lo.x, -lo.y, -(lo.z + hi.z) * 0.5f));
            // An Office wall whose outside is its -z face (KKE_TOWN_OFFICE_FLIP=1): turned about the run's middle.
            if (officeSet > 0 && m_officeFlip)
                fix = glm::translate(glm::mat4(1.0f), glm::vec3(kKitModule, 0.0f, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0)) * fix;
            if (officeSet > 0) ++m_kitOffice;
        } else if ((role == KitRole::Floor || role == KitRole::Ceiling) && size.x > 2.0f && size.z > 2.0f) {
            // Which way does it face? A ceiling must face down, a floor up.
            float ny = 0.0f;
            for (const kke::ModelMesh& m : d->meshes)
                for (const kke::ModelVertex& v : m.vertices) ny += v.normal.y;
            const bool flip = role == KitRole::Ceiling ? ny > 0.0f : ny < 0.0f;
            fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / size.x, 1.0f, kKitModule / size.z)) * glm::translate(glm::mat4(1.0f), glm::vec3(-lo.x, -lo.y, -lo.z));
            if (flip) // turned over about its own x middle line: z runs back to front, so the tile stays on its square
                fix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, kKitModule)) * glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(1, 0, 0)) * fix;
        }
        ++m_kitFromPack;
    } else {
        if (src.name[0] != '\0' && m_city)
            kke::log::get(name())->info("kit: {} not in {} (a plain stand-in is drawn)", kitRoleName(role), src.pack);
        id = kitBox(role, variant);
        ++m_kitBoxes;
    }
    m_kitModels[key] = id;
    m_kitFix[key] = fix;
    return id;
}

// A house's pitched roof (KitRole::GableRoof) or its two gable ends (GableEnd), at its real size
// (`size`: the footprint along x and z, the ridge's height over the walls' top), in the house plan's
// frame from its corner: the ridge along x, the eaves `kEaves` past the walls all round. Both faces of
// the roof are drawn, so it closes seen from under the eaves too.
kke::ModelModule::ModelId CrowdDemoModule::kitGable(KitRole role, glm::vec3 size, uint8_t variant) {
    const std::string key = std::string("crowd_kit_") + kitRoleName(role) + "_" + std::to_string(std::lround(size.x * 100.0f)) + "x" +
                            std::to_string(std::lround(size.z * 100.0f)) + "x" + std::to_string(std::lround(size.y * 100.0f)) + "_" + std::to_string(variant);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    kke::ModelData d;
    d.materials.resize(1);
    d.meshes.resize(1);
    d.meshes[0].material = 0;
    d.materials[0].roughness = 0.85f;
    kke::ModelMesh& m = d.meshes[0];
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
            kke::ModelVertex v;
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
                kke::ModelVertex v;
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
    for (const kke::ModelVertex& v : m.vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    const kke::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

// A stair flight in its kit cell (KitRole::Stair, task 156c), in the plan's frame from the cell's corner:
// the flight climbs one half of the cell from the side it opens to (`open`: +z, +x, -z, -x) to the far
// side, a storey up, and lands on a slab over the other half, from which the floor above is reached
// through the same side. Each step is a slab, not a solid block, so the flight over it keeps its
// headroom (the flights of a stairwell are a storey apart all along).
kke::ModelModule::ModelId CrowdDemoModule::kitStair(uint8_t open) {
    const std::string key = std::string("crowd_kit_stair_") + std::to_string(open % 8);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    kke::ModelData d;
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
    kke::ModelMesh& m = d.meshes[0];
    for (const auto& [lo, hi] : boxes) {
        kke::ModelMesh box;
        addBox(box, lo, hi);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (kke::ModelVertex v : box.vertices) {
            v.position = turned(v.position);
            const glm::vec3 n = v.normal;
            v.normal = glm::vec3(n.x * c + n.z * sn, n.y, -n.x * sn + n.z * c);
            m.vertices.push_back(v);
        }
        for (uint32_t i : box.indices) m.indices.push_back(base + i);
    }
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const kke::ModelVertex& v : m.vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    const kke::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

// Task 156i: a lift's car at the foot of its shaft (KitRole::ElevatorCar), made to the cell: a steel box
// 1.9 m wide and deep, 2.3 m high, open on its door's side (`open`: +z, +x, -z, -x as kitStair's), a
// handrail round the inside. The shaft's other storeys show its doors closed (KitRole::ElevatorDoor).
kke::ModelModule::ModelId CrowdDemoModule::kitLiftCar(uint8_t open) {
    const std::string key = std::string("crowd_kit_liftcar_") + std::to_string(open % 4);
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    kke::ModelData d;
    d.materials.resize(1);
    d.meshes.resize(1);
    d.meshes[0].material = 0;
    d.materials[0].baseColor = glm::vec3(0.58f, 0.60f, 0.62f);
    d.materials[0].metallic = 0.7f;
    d.materials[0].roughness = 0.4f;
    const float M = kKitModule, w = 1.9f, h = 2.3f, t = 0.04f, lo = 0.5f * (M - w), hi = lo + w;
    // In the frame where the door side is +z (turned below).
    std::vector<std::pair<glm::vec3, glm::vec3>> boxes{
        { { lo, 0.0f, lo }, { hi, 0.05f, hi } },          // floor
        { { lo, h - t, lo }, { hi, h, hi } },             // ceiling
        { { lo, 0.0f, lo }, { hi, h, lo + t } },          // back
        { { lo, 0.0f, lo }, { lo + t, h, hi } },          // sides
        { { hi - t, 0.0f, lo }, { hi, h, hi } },
        { { lo + t, 0.9f, lo + t }, { hi - t, 0.94f, lo + 0.08f } }, // the handrail
    };
    const float turn = static_cast<float>(open % 4) * 90.0f;
    const float a = glm::radians(turn), c = std::cos(a), sn = std::sin(a);
    auto turned = [&](glm::vec3 p) {
        const glm::vec2 q(p.x - 0.5f * M, p.z - 0.5f * M);
        return glm::vec3(q.x * c + q.y * sn + 0.5f * M, p.y, -q.x * sn + q.y * c + 0.5f * M);
    };
    kke::ModelMesh& m = d.meshes[0];
    for (const auto& [blo, bhi] : boxes) {
        kke::ModelMesh box;
        addBox(box, blo, bhi);
        const uint32_t base = static_cast<uint32_t>(m.vertices.size());
        for (kke::ModelVertex v : box.vertices) {
            v.position = turned(v.position);
            const glm::vec3 n = v.normal;
            v.normal = glm::vec3(n.x * c + n.z * sn, n.y, -n.x * sn + n.z * c);
            m.vertices.push_back(v);
        }
        for (uint32_t i : box.indices) m.indices.push_back(base + i);
    }
    d.boundsMin = glm::vec3(1e9f);
    d.boundsMax = glm::vec3(-1e9f);
    for (const kke::ModelVertex& v : m.vertices) {
        d.boundsMin = glm::min(d.boundsMin, v.position);
        d.boundsMax = glm::max(d.boundsMax, v.position);
    }
    const kke::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

void CrowdDemoModule::spawnKit(const std::vector<KitPiece>& pieces) {
    for (const KitPiece& p : pieces) {
        const bool gable = p.role == KitRole::GableRoof || p.role == KitRole::GableEnd;
        // Task 156b, KKE_TOWN_OFFICE_WALLS=1: styles 1, 3 and 5 in POLYGON Office's plaster (tinted to their
        // paint), 2 in its trim; 0 and 4 stay the Shops brick.
        static constexpr std::array<uint8_t, 6> kOfficeSet{ { 0, 1, 2, 1, 0, 1 } };
        const bool plainWall = p.role == KitRole::Wall || p.role == KitRole::WallWindow || p.role == KitRole::WallWindowWide || p.role == KitRole::WallDoor;
        const bool shopGlass = p.role == KitRole::ShopGlass || p.role == KitRole::ShopGlassDoor;
        // Task 156i, the districts (FacadeKit): the shopping district's shop fronts from POLYGON Shopping
        // Plaza; the office district all in POLYGON Office (plaster, trim and brick by style, tall glass
        // lobbies). KKE_TOWN_DISTRICT_KITS=0: every building in the centre's kit, as 156h.
        const FacadeKit facade = m_districtKits ? static_cast<FacadeKit>(p.kit) : FacadeKit::Shops;
        uint8_t office = m_officeWalls && plainWall ? kOfficeSet[p.style % kOfficeSet.size()] : 0;
        if (facade == FacadeKit::Office && plainWall) office = static_cast<uint8_t>(1 + p.style % 3);
        if (facade == FacadeKit::Office && shopGlass) office = kSetOfficeGlass;
        if (facade == FacadeKit::Mall && shopGlass) office = kSetMallGlass;
        if (facade == FacadeKit::Mall && p.role == KitRole::ElevatorDoor) office = kSetMallLift;
        const kke::ModelModule::ModelId id = gable                               ? kitGable(p.role, p.size, p.variant)
                                             : p.role == KitRole::Stair        ? kitStair(p.variant)
                                             : p.role == KitRole::ElevatorCar  ? kitLiftCar(p.variant)
                                                                               : kitModel(p.role, p.variant, office);
        if (!id) continue;
        const int key = (static_cast<int>(office) * 32 + static_cast<int>(p.role)) * 16 + p.variant;
        glm::mat4 t = glm::translate(glm::mat4(1.0f), p.pos);
        t = glm::rotate(t, glm::radians(p.yaw), glm::vec3(0, 1, 0));
        if (p.role == KitRole::Lawn) t = glm::scale(t, glm::max(p.size, glm::vec3(0.001f)));
        else if (!gable && p.role != KitRole::Stair && p.role != KitRole::ElevatorCar) t = t * m_kitFix[key];
        m_instances.push_back(m_models->spawn(id, t));
        if (tintedByStyle(p.role) && p.style != 0 && !(office == 2)) m_models->setTint(m_instances.back(), kStyleTints[p.style % kStyleTints.size()]);
        ++m_kitPieces;
        // Walls off: everything but the ground floors and the gardens, so the rooms show from above; the
        // ground floor's inside walls and stairs stay, so its floor plan shows (task 156c).
        const bool inside = p.role == KitRole::InnerWall || p.role == KitRole::InnerDoor || p.role == KitRole::Stair || p.role == KitRole::ElevatorDoor ||
                            p.role == KitRole::ElevatorCar;
        const bool ground = p.role == KitRole::Floor || p.role == KitRole::Lawn || p.role == KitRole::Fence || p.role == KitRole::Hedge || inside;
        if (p.storey > 0 || !ground) m_wallsHide.push_back(m_instances.back());
        if (inside)
            m_interior.push_back({ m_instances.back(), glm::vec2(p.pos.x, p.pos.z), p.storey > 0, true });
    }
}

// A street lamp of plain shapes, for towns without POLYGON City's pole (SM_Prop_LightPole_Base_01): the
// same height and reach, in the pole's own frame (its foot at the origin, the arm along +z), so the
// light and the bulb (TownLayout's kStreetBulb, 6.15 m up and 2.05 m out) hang under its head.
kke::ModelModule::ModelId CrowdDemoModule::lampPoleModel() {
    const std::string key = "crowd_lamp_pole";
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    kke::ModelData d;
    d.materials.resize(1);
    d.materials[0].baseColor = glm::vec3(0.16f, 0.17f, 0.18f); // painted iron
    d.materials[0].roughness = 0.55f;
    d.materials[0].metallic = 0.6f;
    d.meshes.resize(1);
    kke::ModelMesh& m = d.meshes[0];
    addBox(m, { -0.17f, 0.0f, -0.17f }, { 0.17f, 0.55f, 0.17f });  // the foot
    addBox(m, { -0.07f, 0.55f, -0.07f }, { 0.07f, 6.40f, 0.07f }); // the post
    addBox(m, { -0.045f, 6.30f, 0.0f }, { 0.045f, 6.39f, 1.90f }); // the arm
    addBox(m, { -0.20f, 6.28f, 1.78f }, { 0.20f, 6.40f, 2.32f });  // the head; the bulb glows under it
    d.boundsMin = glm::vec3(-0.20f, 0.0f, -0.17f);
    d.boundsMax = glm::vec3(0.20f, 6.40f, 2.32f);
    const kke::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

void CrowdDemoModule::makeLamps(const std::vector<glm::mat4>& pieceAt) {
    dropLamps();
    kke::Lighting& lighting = m_app->lighting();
    // A street lamp's bulb: a small warm glow under the arm's end, shown while it is lit.
    kke::ModelModule::ModelId bulbModel = 0;
    {
        const std::string key = "crowd_lamp_bulb";
        if (auto it = m_modelIds.find(key); it != m_modelIds.end()) bulbModel = it->second;
        else {
            kke::ModelData d;
            d.materials.resize(1);
            d.materials[0].baseColor = glm::vec3(1.0f, 0.9f, 0.7f);
            d.materials[0].emissive = kBulbGlow * m_lampGlow;
            d.meshes.resize(1);
            addBox(d.meshes[0], glm::vec3(-0.17f, -0.09f, -0.22f), glm::vec3(0.17f, 0.0f, 0.22f)); // the lens under the head
            d.boundsMin = glm::vec3(-0.17f, -0.09f, -0.22f);
            d.boundsMax = glm::vec3(0.17f, 0.0f, 0.22f);
            bulbModel = m_models->add(std::move(d), key);
            m_modelIds[key] = bulbModel;
        }
    }
    m_lampFirst = lighting.manyLights.size();
    m_lampPoles = 0;
    for (const TownLamp& tl : m_layout.lamps) {
        if (lighting.manyLights.size() >= kke::Lighting::kMaxManyLights) {
            kke::log::get(name())->warn("lights: {} of {} placed (the engine's many-lights limit)", m_lamps.size(), m_layout.lamps.size());
            break;
        }
        Lamp l;
        l.kind = tl.kind;
        l.place = tl.place;
        l.on = tl.on;
        l.off = tl.off;
        if (tl.kind == TownLamp::Kind::Street && tl.piece >= 0 && static_cast<size_t>(tl.piece) < pieceAt.size()) {
            l.pos = glm::vec3(pieceAt[static_cast<size_t>(tl.piece)] * glm::vec4(tl.pos, 1.0f));
            const float yaw = glm::radians(m_layout.pieces[static_cast<size_t>(tl.piece)].yaw);
            const bool fromPack = static_cast<size_t>(tl.piece) < m_pieceSpawned.size() && m_pieceSpawned[static_cast<size_t>(tl.piece)] != 0;
            if (!fromPack) { // no pole from the pack: one of plain shapes, so the light hangs from something
                if (const kke::ModelModule::ModelId pole = lampPoleModel()) {
                    m_instances.push_back(m_models->spawn(pole, pieceAt[static_cast<size_t>(tl.piece)]));
                    ++m_lampPoles;
                }
            }
            if (bulbModel) {
                l.bulb = m_models->spawn(bulbModel, glm::rotate(glm::translate(glm::mat4(1.0f), l.pos + glm::vec3(0.0f, 0.12f, 0.0f)), yaw, glm::vec3(0, 1, 0)));
                m_instances.push_back(l.bulb);
            }
        } else {
            l.pos = tl.pos;
            if (tl.room >= 0 && static_cast<size_t>(tl.room) < m_layout.rooms.size()) {
                const KitRoom& room = m_layout.rooms[static_cast<size_t>(tl.room)];
                // A shop's window lights the pavement in front of it (kShopSpill); a flat's stays in.
                const bool shop = tl.kind == TownLamp::Kind::Shop;
                l.box = roomLightBox(room, shop ? kShopSpill : 0.0f, shop ? kShopSpillDown : 0.0f);
                l.front = glm::normalize(roomPoint(room, { 0.0f, 1.0f }, 0.0f) - room.mid);
            }
        }
        kke::Light light;
        light.isDirectional = false;
        light.enabled = false;
        light.position = l.pos;
        const LampLook look = lampLook(tl.kind, m_lampFade);
        light.color = look.colour;
        light.intensity = look.intensity * m_lampBright;
        light.range = look.range;
        light.inverseSquare = look.inverseSquare;
        clipLamp(light, l);
        lighting.manyLights.push_back(light);
        m_lamps.push_back(l);
    }
    m_lampsDirty = true;
    kke::log::get(name())->info("lights: {} street lamps, shops and flats ({} lights in the scene, {} poles of plain shapes)", m_lamps.size(),
                                lighting.manyLights.size(), m_lampPoles);
}

void CrowdDemoModule::addCottageLamps(const KitRoom& room) {
    kke::Lighting& lighting = m_app->lighting();
    if (lighting.manyLights.size() >= kke::Lighting::kMaxManyLights || lighting.manyLights.size() != m_lampFirst + m_lamps.size()) return;
    Lamp l;
    l.kind = TownLamp::Kind::Flat;
    l.pos = roomPoint(room, { 0.0f, 0.0f }, 2.4f);
    l.on = 17.0f;
    l.off = 22.5f;
    l.box = roomLightBox(room);
    l.front = glm::normalize(roomPoint(room, { 0.0f, 1.0f }, 0.0f) - room.mid);
    kke::Light light;
    light.isDirectional = false;
    light.enabled = false;
    light.position = l.pos;
    const LampLook look = lampLook(l.kind, m_lampFade);
    light.color = look.colour;
    light.intensity = look.intensity * m_lampBright;
    light.range = look.range + 1.0f; // the cottage's one room is wider than a flat
    clipLamp(light, l);
    lighting.manyLights.push_back(light);
    m_lamps.push_back(l);
    m_lampsDirty = true;
}

void CrowdDemoModule::dropLamps() {
    kke::Lighting& lighting = m_app->lighting();
    for (int slot : m_shadowSlots) lighting.lights[static_cast<size_t>(slot)].enabled = false;
    m_shadowSlots.clear();
    if (!m_lamps.empty() && lighting.manyLights.size() >= m_lampFirst + m_lamps.size())
        lighting.manyLights.erase(lighting.manyLights.begin() + static_cast<std::ptrdiff_t>(m_lampFirst),
                                  lighting.manyLights.begin() + static_cast<std::ptrdiff_t>(m_lampFirst + m_lamps.size()));
    m_lamps.clear();
    m_lampsLit = 0;
}

// Four times a second (or when a setting changed): which lights are on. Street lamps when the sun is
// low (by the scene's sun, so the Light row's sunset lights them too), shops while they are open (and
// at night only then), flats in their household's evening.
void CrowdDemoModule::updateLamps(float dt) {
    if (m_lamps.empty()) return;
    m_lampClock -= dt;
    if (m_lampClock > 0.0f && !m_lampsDirty) return;
    m_lampClock = 0.25f;
    m_lampsDirty = false;
    kke::Lighting& lighting = m_app->lighting();
    if (lighting.manyLights.size() < m_lampFirst + m_lamps.size()) return; // someone else's lights went: ours are gone
    // Dark: the sun low, or the moon as the key light (it rides high, so its height says nothing).
    const bool dusk = townIsDark(lighting.lights[0], lighting.night.keyIsMoon);
    const float hour = clockHour();
    const bool life = m_lifeOn && m_life.size() > 0;
    int lit = 0;
    for (size_t i = 0; i < m_lamps.size(); ++i) {
        const Lamp& l = m_lamps[i];
        bool on = false;
        float level = 1.0f;
        switch (l.kind) {
        case TownLamp::Kind::Street: on = dusk; break;
        case TownLamp::Kind::Shop: {
            on = true;
            // Open: full light with the staff in. Closed: the window display in the evening, then dark.
            if (life && l.place >= 0 && static_cast<size_t>(l.place) < m_life.places().size()) {
                level = shopLight(m_life.places()[static_cast<size_t>(l.place)], hour);
                on = level > 0.0f;
            }
            break;
        }
        case TownLamp::Kind::Flat: on = dusk && hourBetween(hour, l.on, l.off); break;
        }
        if (m_lampMode == 1) on = true;
        if (m_lampMode == 2) on = false;
        kke::Light& light = lighting.manyLights[m_lampFirst + i];
        light.enabled = on;
        m_lamps[i].lit = on;
        const LampLook look = lampLook(l.kind, m_lampFade);
        light.intensity = look.intensity * m_lampBright * (m_lampMode == 1 ? 1.0f : level);
        if (l.kind == TownLamp::Kind::Street) { // the panel's fade switch (rooms keep their own reach: a cottage's is wider)
            light.range = look.range;
            light.inverseSquare = look.inverseSquare;
        }
        clipLamp(light, l); // the panel's "Room lights stay in their rooms" 
        if (l.bulb) m_models->setVisible(l.bulb, on);
        lit += on ? 1 : 0;
    }
    m_lampsLit = lit;
    // The lenses' glow follows the panel (one material for every lamp).
    if (m_bulbGlowSet != m_lampGlow) {
        if (auto it = m_modelIds.find("crowd_lamp_bulb"); it != m_modelIds.end()) m_models->setGlow(it->second, "", kBulbGlow * m_lampGlow);
        m_bulbGlowSet = m_lampGlow;
    }
}

void CrowdDemoModule::clipLamp(kke::Light& light, const Lamp& lamp) const {
    if (m_roomClip && lamp.box.half.x > 0.0f) {
        light.clipCentre = lamp.box.centre;
        light.clipHalf = lamp.box.half;
        light.clipYaw = lamp.box.yaw;
    } else {
        light.clipHalf = glm::vec3(0.0f);
    }
}

// Every frame: the nearest lit street lamps (up to m_lampShadows, within 45 m) and the nearest lit shops
// the camera can see into (up to m_shopShadows, within 25 m) light the scene from a key light slot with
// point shadows instead of their many-light: people, poles and trees near the camera throw shadows on the
// pavement, and in a shop the counter, the shelves and the staff throw theirs, its walls keep its light in
// and its window's opening shapes the light on the pavement (task 133i). The engine draws four point
// shadows (ShadowMap::kMaxPointShadows): when more want one, the nearest win. The rest stay shadowless
// many-lights (clustered, cheap; a room's kept to its room). Each shadowed light costs six shadow passes,
// only over what is within its reach (Light::shadowRange; a shop's: its room and the pavement).
void CrowdDemoModule::updateLampShadows() {
    kke::Lighting& lighting = m_app->lighting();
    for (int slot : m_shadowSlots) lighting.lights[static_cast<size_t>(slot)].enabled = false;
    m_shadowSlots.clear();
    if (lighting.manyLights.size() < m_lampFirst + m_lamps.size()) return;
    for (size_t i = 0; i < m_lamps.size(); ++i)
        if (m_lamps[i].shadowed) {
            m_lamps[i].shadowed = false;
            lighting.manyLights[m_lampFirst + i].enabled = m_lamps[i].lit;
        }
    if ((m_lampShadows <= 0 && m_shopShadows <= 0) || !lighting.shadowsEnabled) return;
    const glm::vec3 eye = m_shotEyeSet ? m_shotEye : m_app->camera().position;
    constexpr float kNear = 45.0f, kShopNear = 25.0f;
    constexpr size_t kMax = kke::ShadowMap::kMaxPointShadows;
    // Keep the `want` nearest of a kind, sorted (an insertion into a list of four).
    struct Nearest {
        std::array<std::pair<float, size_t>, kMax> best{};
        size_t found = 0, want = 0;
        void offer(float d2, size_t i) {
            size_t at = std::min(found, want);
            while (at > 0 && best[at - 1].first > d2) {
                if (at < want) best[at] = best[at - 1];
                --at;
            }
            if (at < want) {
                best[at] = { d2, i };
                found = std::min(found + 1, want);
            }
        }
    };
    Nearest street, shops;
    street.want = static_cast<size_t>(std::clamp(m_lampShadows, 0, static_cast<int>(kMax)));
    shops.want = static_cast<size_t>(std::clamp(m_shopShadows, 0, static_cast<int>(kMax)));
    for (size_t i = 0; i < m_lamps.size(); ++i) {
        const Lamp& l = m_lamps[i];
        if (!l.lit) continue;
        const glm::vec3 d = l.pos - eye;
        const float d2 = glm::dot(d, d);
        if (l.kind == TownLamp::Kind::Street) {
            if (d2 <= kNear * kNear) street.offer(d2, i);
        } else if (l.kind == TownLamp::Kind::Shop && d2 <= kShopNear * kShopNear) {
            // Only a shop whose inside shows: the camera on its street side (or in it), not behind it.
            const glm::vec3 fromRoom = eye - l.box.centre;
            const bool inside = insideLightBox(l.box, eye);
            if (inside || glm::dot(fromRoom, l.front) > 0.0f) shops.offer(d2, i);
        }
    }
    // Both lists, nearest first, four at most.
    std::array<size_t, kMax> pick{};
    size_t picked = 0, a = 0, b = 0;
    while (picked < kMax && (a < street.found || b < shops.found)) {
        const bool takeStreet = b >= shops.found || (a < street.found && street.best[a].first <= shops.best[b].first);
        pick[picked++] = takeStreet ? street.best[a++].second : shops.best[b++].second;
    }
    int slot = kke::Lighting::kMaxLights - 1; // from the top down: scripts take the free ones from 2 up
    for (size_t k = 0; k < picked; ++k) {
        while (slot >= 2 && lighting.lights[static_cast<size_t>(slot)].enabled) --slot;
        if (slot < 2) break;
        const size_t i = pick[k];
        kke::Light& many = lighting.manyLights[m_lampFirst + i];
        kke::Light& key = lighting.lights[static_cast<size_t>(slot)];
        key = many;
        key.enabled = true;
        key.castsShadows = true;
        // A shop's: as far as its room and the pavement in front reach (fewer casters, finer depth).
        key.shadowRange = many.clipped() ? many.clippedReach() : many.range;
        key.clipHalf = glm::vec3(0.0f); // its walls keep it in now (the key lights have no box)
        many.enabled = false;
        m_lamps[i].shadowed = true;
        m_shadowSlots.push_back(slot);
        --slot;
    }
}

} // namespace kke_crowd

namespace kke_crowd {

// Two furnished shops of different kinds nearest the plaza, open ones first (by night the cafes and
// corner shops: lit, their staff behind the counter): for each, from the pavement a few metres along,
// up to its door, in to stand before the counter (a look round), and back out to the pavement.
void CrowdDemoModule::makeTour() {
    m_tour.clear();
    std::vector<int>& picked = m_tourPlaces;
    picked.clear();
    const float hour = clockHour();
    const bool life = m_lifeOn && m_life.places().size() >= m_layout.places.size();
    m_tourStamp = life ? static_cast<int>(hour * 2.0f) : -1; // no life yet: look again on the first frame
    for (int round = 0; round < 2; ++round) {
        int best = -1;
        float bestD = 1e30f;
        for (size_t i = 0; i < m_layout.places.size(); ++i) {
            const TownPlace& p = m_layout.places[i];
            if (p.room < 0 || p.post < 0) continue;
            if (!picked.empty() && m_layout.places[static_cast<size_t>(picked[0])].kind == p.kind) continue;
            float d = glm::length(glm::vec2(p.door.x - m_layout.plaza.x, p.door.z - m_layout.plaza.z));
            if (life && !placeOpen(m_life.places()[i], hour)) d += 1e6f; // closed: only when nothing else is open
            if (d < bestD) {
                bestD = d;
                best = static_cast<int>(i);
            }
        }
        if (best < 0) break;
        picked.push_back(best);
    }
    constexpr float kEye = 1.65f;
    for (int i : picked) {
        const TownPlace& p = m_layout.places[static_cast<size_t>(i)];
        const KitRoom& r = m_layout.rooms[static_cast<size_t>(p.room)];
        const float ry = glm::radians(roomYaw(r));
        const glm::vec3 out(std::sin(ry), 0.0f, std::cos(ry)), along(std::cos(ry), 0.0f, -std::sin(ry));
        const glm::vec3 up(0.0f, kEye, 0.0f);
        const glm::vec3 toDoor = p.door - r.mid;
        const float x = std::clamp(glm::dot(toDoor, along), -1.5f, 1.5f); // the door's place across the front
        // The threshold: on the shop's front wall, straight in from where its door place is.
        glm::vec3 threshold = p.door - out * (glm::dot(toDoor, out) - (r.half.y + kKitWallHalf));
        threshold.y = r.mid.y;
        const glm::vec3 counter = roomPoint(r, { 0.0f, -1.2f }, 1.0f);
        m_tour.push_back({ p.door + along * 6.0f + up, p.door + up * 0.9f, 4.0f });          // along the pavement, the shop in view
        m_tour.push_back({ p.door + up, threshold + up * 0.9f, 3.0f });                      // in front of its door
        m_tour.push_back({ threshold + out * 0.4f + up, counter, 2.5f });                    // on the threshold
        const glm::vec3 inside = roomPoint(r, { x * 0.5f, 0.9f }, kEye);
        m_tour.push_back({ inside, counter, 2.5f });                                                // inside, before the counter
        m_tour.push_back({ inside, roomPoint(r, { -1.8f, -0.3f }, 1.2f), 2.5f });                  // a look round
        m_tour.push_back({ inside, roomPoint(r, { 1.8f, -0.3f }, 1.2f), 3.0f });
        m_tour.push_back({ threshold + out * 0.4f + up, p.door + out * 4.0f + up * 0.8f, 2.5f }); // and out
        m_tour.push_back({ p.door + up, p.door + out * 4.0f - along * 4.0f + up * 0.8f, 2.0f });
    }
}

bool CrowdDemoModule::tourCamera(kke::Camera& camera) {
    // The clock moved on and one of the shops closed (or the town's life came up after the tour was
    // made): pick again, once a half hour at most.
    if (m_lifeOn && m_life.places().size() >= m_layout.places.size() && static_cast<int>(clockHour() * 2.0f) != m_tourStamp) {
        const float hour = clockHour();
        bool closed = m_tourPlaces.empty();
        for (int i : m_tourPlaces) closed = closed || !placeOpen(m_life.places()[static_cast<size_t>(i)], hour);
        if (closed) makeTour();
        m_tourStamp = static_cast<int>(hour * 2.0f);
    }
    if (m_tour.size() < 2) return false;
    float total = 0.0f;
    for (const TourStop& s : m_tour) total += s.seconds;
    float t = std::fmod(m_viewTime, total);
    size_t i = 0;
    while (t > m_tour[(i + 1) % m_tour.size()].seconds) {
        t -= m_tour[(i + 1) % m_tour.size()].seconds;
        i = (i + 1) % m_tour.size();
    }
    const TourStop& a = m_tour[i];
    const TourStop& b = m_tour[(i + 1) % m_tour.size()];
    const float u = std::clamp(t / std::max(b.seconds, 0.01f), 0.0f, 1.0f);
    const float e = u * u * (3.0f - 2.0f * u); // ease in and out: a walker's start and stop
    camera.position = glm::mix(a.eye, b.eye, e);
    camera.target = glm::mix(a.look, b.look, e);
    return true;
}

} // namespace kke_crowd
