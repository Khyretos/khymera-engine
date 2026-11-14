// The crowd demo's modular buildings and its lights at night (task 133,
// docs/LIVING_TOWN.md "Buildings" and "Lights at night"): each kit role's
// model, the pieces placed, the walls-off view, and the street lamps, shops
// and flats lit from dusk.

#include "CrowdDemoModule.h"

#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/SceneLoader.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string>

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
    } };
    return s;
}

bool isWall(KitRole r) { return r <= KitRole::ShopGlassDoor; }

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
kke::ModelModule::ModelId CrowdDemoModule::kitModel(KitRole role, uint8_t variant) {
    const int key = static_cast<int>(role) * 16 + variant;
    if (auto it = m_kitModels.find(key); it != m_kitModels.end()) return it->second;
    const KitSource& src = kitSources()[static_cast<size_t>(role)];
    kke::ModelModule::ModelId id = 0;
    if (src.name[0] != '\0') {
        std::string file = src.name;
        const int v = static_cast<int>(variant % std::max(1, src.variants)) + 1;
        file.replace(file.size() - 2, 2, (v < 10 ? "0" : "") + std::to_string(v));
        const kke::CatalogAsset* found = nullptr;
        for (const kke::CatalogAsset& a : m_catalog.assets) {
            if (a.name != file || a.pack.find("POLYGON_Shops") == std::string::npos) continue;
            if (a.path.find(src.where) != std::string::npos) {
                found = &a;
                break;
            }
            if (!found) found = &a;
        }
        if (found) {
            kke::ModelLoadOptions options = kke::packLoadOptions(m_catalog, *found);
            options.edit = [](kke::ModelData& d) {
                std::vector<kke::ModelMesh> keep;
                for (kke::ModelMesh& m : d.meshes) {
                    const std::string mat = m.material < d.materials.size() ? lower(d.materials[m.material].name) : std::string();
                    const std::string mesh = lower(m.name);
                    const bool glass = mat.find("glass") != std::string::npos || (mesh.size() > 6 && mesh.rfind("_glass") == mesh.size() - 6);
                    if (!glass) keep.push_back(std::move(m));
                }
                d.meshes = std::move(keep);
            };
            try {
                id = m_models->load(found->path, options);
            } catch (const std::exception& e) {
                kke::log::get(name())->warn("{}: {}", file, e.what());
            }
        }
    }
    glm::mat4 fix(1.0f);
    const kke::ModelData* d = id ? m_models->model(id) : nullptr;
    if (d && !d->meshes.empty()) {
        const glm::vec3 lo = d->boundsMin, hi = d->boundsMax, size = hi - lo;
        if (isWall(role) && size.x > 2.0f && size.x < 3.0f) {
            // Along +x from the pivot, exactly a module; its thickness's middle on the wall line.
            fix = glm::scale(glm::mat4(1.0f), glm::vec3(kKitModule / size.x, 1.0f, 1.0f)) * glm::translate(glm::mat4(1.0f), glm::vec3(-lo.x, -lo.y, -(lo.z + hi.z) * 0.5f));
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
            kke::log::get(name())->info("kit: {} not in POLYGON Shops (a plain stand-in is drawn)", kitRoleName(role));
        id = kitBox(role, variant);
        ++m_kitBoxes;
    }
    m_kitModels[key] = id;
    m_kitFix[key] = fix;
    return id;
}

void CrowdDemoModule::spawnKit(const std::vector<KitPiece>& pieces) {
    for (const KitPiece& p : pieces) {
        const kke::ModelModule::ModelId id = kitModel(p.role, p.variant);
        if (!id) continue;
        const int key = static_cast<int>(p.role) * 16 + p.variant;
        glm::mat4 t = glm::translate(glm::mat4(1.0f), p.pos);
        t = glm::rotate(t, glm::radians(p.yaw), glm::vec3(0, 1, 0));
        t = t * m_kitFix[key];
        m_instances.push_back(m_models->spawn(id, t));
        ++m_kitPieces;
        // Walls off: everything but the ground floors, so the rooms show from above.
        if (p.storey > 0 || p.role != KitRole::Floor) m_wallsHide.push_back(m_instances.back());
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
