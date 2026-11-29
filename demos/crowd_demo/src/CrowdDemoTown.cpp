// The crowd demo's modular buildings and its lights at night (task 133,
// docs/LIVING_TOWN.md "Buildings" and "Lights at night"): each kit role's
// model, the pieces placed, the walls-off view, and the street lamps, shops
// and flats lit from dusk.

#include "CrowdDemoModule.h"
#include "khy/Parse.h"
#include "KitUv.h"
#include "TownWalk.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/MaterialList.h"
#include "khy/SceneLoader.h"
#include "khy/SphereImpostors.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace khy_crowd {

namespace {

// A street lamp's lens: warm, and bright enough to read as the light's source, but under the tone
// curve's white point at the night's exposure (DayNight: 2.2), so it keeps its colour. At (6, 4.6, 3)
// it came out as a flat white box next to the camera, blooming (task 133e). The panel's "Lamp glow" and
// KHY_TOWN_LAMP_GLOW scale it.
constexpr glm::vec3 kBulbGlow(1.9f, 1.3f, 0.62f);

bool hourBetween(float h, float on, float off) { return on <= off ? (h >= on && h < off) : (h >= on || h < off); }

} // namespace

void CrowdDemoModule::addBox(khy::ModelMesh& m, glm::vec3 lo, glm::vec3 hi) { TownDresser::addBox(m, lo, hi); }

void CrowdDemoModule::spawnKit(const std::vector<KitPiece>& pieces) { spawnKit(pieces, 0, pieces.size()); }

void CrowdDemoModule::spawnKit(const std::vector<KitPiece>& pieces, size_t begin, size_t end) {
    m_dresser.attach(m_models, &m_catalog, name(), m_city);
    TownDresser::Piece d;
    // The glass of every kit spawned since the scene was made (the town, then each cottage) as one mesh.
    std::vector<khy::Vertex>& glassVertices = m_glassVertices;
    std::vector<uint32_t>& glassIndices = m_glassIndices;
    const size_t glassBefore = glassIndices.size();
    for (size_t i = begin; i < std::min(end, pieces.size()); ++i) {
        const KitPiece& p = pieces[i];
        if (!m_dresser.piece(p, d)) continue;
        if (m_glassOn) m_dresser.glassOf(p, glassVertices, glassIndices);
        m_instances.push_back(m_models->spawn(d.model, d.transform));
        if (d.tinted) m_models->setTint(m_instances.back(), d.tint);
        ++m_kitPieces;
        // Walls off: everything but the ground floors and the gardens, so the rooms show from above; the
        // ground floor's inside walls and stairs stay, so its floor plan shows (task 156c).
        const bool inside = p.role == KitRole::InnerWall || p.role == KitRole::InnerDoor || p.role == KitRole::Stair || p.role == KitRole::ElevatorDoor ||
                            p.role == KitRole::ElevatorCar;
        const bool ground = p.role == KitRole::Floor || p.role == KitRole::Lawn || p.role == KitRole::Fence || p.role == KitRole::Hedge || inside;
        if (p.storey > 0 || !ground) m_wallsHide.push_back(m_instances.back());
        if (inside)
            m_interior.push_back({ m_instances.back(), glm::vec2(p.pos.x, p.pos.z), p.storey > 0, true });
        // Task 156j: a lift's doors (they slide, updateLifts) and its car (it rides).
        TownDresser::Piece left, right;
        if (m_dresser.liftDoors(p, 0.0f, left, right)) {
            LiftDoor door;
            door.piece = p;
            door.left = m_models->spawn(left.model, left.transform);
            door.right = m_models->spawn(right.model, right.transform);
            for (const khy::ModelModule::InstanceId leaf : { door.left, door.right }) {
                m_instances.push_back(leaf);
                if (p.storey > 0) m_wallsHide.push_back(leaf);
                m_interior.push_back({ leaf, glm::vec2(p.pos.x, p.pos.z), p.storey > 0, true });
            }
            m_liftDoors.push_back(door);
        }
        if (p.role == KitRole::ElevatorCar) {
            LiftCar car;
            car.piece = p;
            car.id = m_instances.back();
            car.at = d.transform;
            m_liftCars.push_back(car);
        }
    }
    m_glassTriangles = glassIndices.size() / 3;
    if (glassIndices.size() > glassBefore) {
        if (!m_glass) m_glass = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        m_glass->upload(glassVertices, glassIndices);
    }
    if (glassIndices.size() > glassBefore) khy::log::get(name())->info("town glass: {} triangles, see-through", m_glassTriangles);
    // Each storey's doors to their shaft's car (same building, same cell).
    for (LiftDoor& door : m_liftDoors)
        for (size_t c = 0; c < m_liftCars.size(); ++c) {
            LiftCar& car = m_liftCars[c];
            if (car.piece.unit != door.piece.unit) continue;
            door.car = static_cast<int>(c);
            car.top = std::max(car.top, static_cast<float>(door.piece.storey) * kKitStorey);
            break;
        }
}

void CrowdDemoModule::renderTranslucent(const khy::RenderContext& ctx) {
    if (!m_glass || m_glassTriangles == 0 || m_wallsOff || m_scene != Scene::Town) return;
    // Task 156k: window glass as thin panes (DynamicMeshRenderer::drawGlass), clear from both sides with
    // the sky reflected. The body model (drawTranslucent, 1 m thick) read frosted from outside up close
    // (PC run 2026-11-15 21:20). KHY_TOWN_GLASS_THIN=0 draws it as before, for an A/B.
    static const bool thin = [] {
        const char* v = std::getenv("KHY_TOWN_GLASS_THIN");
        return !(v && *v) || khy::toInt(v) != 0;
    }();
    if (thin) m_glass->drawGlass(ctx, glm::mat4(1.0f), 0.04f);
    else m_glass->drawTranslucent(ctx, glm::mat4(1.0f), 0.05f, 1.5f);
}

// Task 156j: the lifts at work (see LiftDoor in CrowdDemoModule.h). The one who rides is the camera:
// the free camera, the interior walk (KHY_CROWD_VIEW=inside) or a fly-through.
void CrowdDemoModule::updateLifts(float dt) {
    if (m_liftCars.empty()) return;
    m_liftClock += dt;
    // Where this frame was seen from: the camera director's eye (the app's camera can stay put while a
    // director moves the view, as in the interior walk).
    const glm::vec3 eye = m_shotEyeSet ? m_shotEye : m_app->camera().position;
    constexpr float kEye = 1.6f, kCarHigh = 2.3f, kOpenSpeed = 1.25f, kDwell = 2.0f, kArrived = 4.0f, kNear = 3.0f, kRest = 0.5f;
    // The cars: where the rider is, and whether they want to go elsewhere.
    std::vector<float> want(m_liftCars.size(), 0.0f);
    for (size_t c = 0; c < m_liftCars.size(); ++c) {
        LiftCar& car = m_liftCars[c];
        const glm::vec3 local = glm::vec3(glm::inverse(car.at) * glm::vec4(eye, 1.0f));
        const bool column = local.x > 0.0f && local.x < kKitModule && local.z > 0.0f && local.z < kKitModule;
        const bool inside = column && local.x > 0.3f && local.x < kKitModule - 0.3f && local.z > 0.3f && local.z < kKitModule - 0.3f && local.y > car.y &&
                            local.y < car.y + kCarHigh;
        if (inside && !car.inside) car.enteredAt = m_liftClock;
        car.inside = inside;
        want[c] = column ? std::clamp(local.y - kEye, 0.0f, car.top) : car.y;
        // Close to a storey is at it: the car stops level with the landing, so its doors open there.
        if (const float level = std::round(want[c] / kKitStorey) * kKitStorey; std::fabs(level - want[c]) < 0.08f) want[c] = level;
        car.waiting = std::fabs(want[c] - car.y) > 0.02f;
    }
    // The doors: open while the car stands at their storey and someone is in front, or just after it
    // came or someone stepped in; shut while it is called away.
    std::vector<uint8_t> shut(m_liftCars.size(), 1);
    for (LiftDoor& door : m_liftDoors) {
        bool open = false;
        if (door.car >= 0) {
            const LiftCar& car = m_liftCars[static_cast<size_t>(door.car)];
            const float storeyY = static_cast<float>(door.piece.storey) * kKitStorey;
            const bool here = std::fabs(car.y - storeyY) < 0.02f;
            const float a = glm::radians(door.piece.yaw);
            const glm::vec3 along(std::cos(a), 0.0f, -std::sin(a));
            const glm::vec3 mid = door.piece.pos + along * (0.5f * kKitModule);
            // Its landing side: away from the car's cell (a plan's wall may face either way).
            const glm::vec3 shaft = glm::vec3(car.at * glm::vec4(0.5f * kKitModule, 0.0f, 0.5f * kKitModule, 1.0f));
            glm::vec3 out(std::sin(a), 0.0f, std::cos(a));
            if (glm::dot(mid - shaft, out) < 0.0f) out = -out;
            const glm::vec3 d = eye - mid;
            const bool inFront = glm::dot(d, out) > 0.0f && glm::length(glm::vec2(d.x, d.z)) < kNear && std::fabs(d.y - kEye) < 1.5f;
            // Only once the car has stood still a moment: riding past a storey opens nothing.
            const bool atRest = m_liftClock - car.stoppedAt > kRest;
            // Open a while after it came (time to step out), shorter after someone stepped in (they ride soon).
            const bool justCame = m_liftClock - car.stoppedAt < kArrived;
            const bool justIn = car.inside && m_liftClock - car.enteredAt < kDwell;
            open = here && !car.waiting && atRest && (inFront || justCame || justIn);
        }
        const float before = door.open;
        door.open = std::clamp(door.open + (open ? 1.0f : -1.0f) * kOpenSpeed * dt, 0.0f, 1.0f);
        if ((before == 0.0f && door.open > 0.0f) || (before > 0.0f && door.open == 0.0f))
            khy::log::get(name())->info("lift: unit {} storey {} doors {} at {:.1f} s", door.piece.unit, door.piece.storey, door.open > 0.0f ? "opening" : "shut", m_liftClock);
        if (door.open > 0.0f && door.car >= 0) shut[static_cast<size_t>(door.car)] = 0;
        if (door.open == before) continue;
        TownDresser::Piece left, right;
        if (!m_dresser.liftDoors(door.piece, door.open, left, right)) continue;
        m_models->setTransform(door.left, left.transform);
        m_models->setTransform(door.right, right.transform);
    }
    // Task 156k: each car's own doors, as open as its landing's (made here the first time: the town's
    // pieces are all spawned by then), riding with it.
    std::vector<float> carOpen(m_liftCars.size(), 0.0f);
    for (const LiftDoor& door : m_liftDoors)
        if (door.car >= 0) carOpen[static_cast<size_t>(door.car)] = std::max(carOpen[static_cast<size_t>(door.car)], door.open);
    // A car called away goes once its doors are shut, with its rider.
    for (size_t c = 0; c < m_liftCars.size(); ++c) {
        LiftCar& car = m_liftCars[c];
        placeCarDoors(car, carOpen[c]);
        if (!car.waiting || !shut[c]) continue;
        const bool starts = car.stoppedAt < m_liftClock - 2.0f * dt;
        if (starts) khy::log::get(name())->info("lift: unit {} car leaves {:.1f} m at {:.1f} s (rider {})", car.piece.unit, car.y, m_liftClock, car.inside ? "in it" : "outside");
        car.y = want[c];
        car.stoppedAt = m_liftClock;
        m_models->setTransform(car.id, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, car.y, 0.0f)) * car.at);
        car.doorsOpen = -1.0f; // moved: its doors follow
        placeCarDoors(car, carOpen[c]);
    }
}

void CrowdDemoModule::placeCarDoors(LiftCar& car, float open) {
    if (car.doorsOpen == open && car.leftLeaf) return;
    TownDresser::Piece left, right;
    if (!m_dresser.carDoors(car.piece, car.y, open, left, right)) return;
    if (!car.leftLeaf) {
        car.leftLeaf = m_models->spawn(left.model, left.transform);
        car.rightLeaf = m_models->spawn(right.model, right.transform);
        for (const khy::ModelModule::InstanceId leaf : { car.leftLeaf, car.rightLeaf }) {
            m_instances.push_back(leaf);
            m_interior.push_back({ leaf, glm::vec2(car.piece.pos.x, car.piece.pos.z), false, true });
        }
    } else {
        m_models->setTransform(car.leftLeaf, left.transform);
        m_models->setTransform(car.rightLeaf, right.transform);
    }
    car.doorsOpen = open;
}

// A street lamp of plain shapes, for towns without POLYGON City's pole (SM_Prop_LightPole_Base_01): the
// same height and reach, in the pole's own frame (its foot at the origin, the arm along +z), so the
// light and the bulb (TownLayout's kStreetBulb, 6.15 m up and 2.05 m out) hang under its head.
khy::ModelModule::ModelId CrowdDemoModule::lampPoleModel() {
    const std::string key = "crowd_lamp_pole";
    if (auto it = m_modelIds.find(key); it != m_modelIds.end()) return it->second;
    khy::ModelData d;
    d.materials.resize(1);
    d.materials[0].baseColor = glm::vec3(0.16f, 0.17f, 0.18f); // painted iron
    d.materials[0].roughness = 0.55f;
    d.materials[0].metallic = 0.6f;
    d.meshes.resize(1);
    khy::ModelMesh& m = d.meshes[0];
    addBox(m, { -0.17f, 0.0f, -0.17f }, { 0.17f, 0.55f, 0.17f });  // the foot
    addBox(m, { -0.07f, 0.55f, -0.07f }, { 0.07f, 6.40f, 0.07f }); // the post
    addBox(m, { -0.045f, 6.30f, 0.0f }, { 0.045f, 6.39f, 1.90f }); // the arm
    addBox(m, { -0.20f, 6.28f, 1.78f }, { 0.20f, 6.40f, 2.32f });  // the head; the bulb glows under it
    d.boundsMin = glm::vec3(-0.20f, 0.0f, -0.17f);
    d.boundsMax = glm::vec3(0.20f, 6.40f, 2.32f);
    const khy::ModelModule::ModelId id = m_models->add(std::move(d), key);
    m_modelIds[key] = id;
    return id;
}

void CrowdDemoModule::makeLamps(const std::vector<glm::mat4>& pieceAt) {
    dropLamps();
    khy::Lighting& lighting = m_app->lighting();
    // A street lamp's bulb: a small warm glow under the arm's end, shown while it is lit.
    khy::ModelModule::ModelId bulbModel = 0;
    {
        const std::string key = "crowd_lamp_bulb";
        if (auto it = m_modelIds.find(key); it != m_modelIds.end()) bulbModel = it->second;
        else {
            khy::ModelData d;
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
        if (lighting.manyLights.size() >= khy::Lighting::kMaxManyLights) {
            khy::log::get(name())->warn("lights: {} of {} placed (the engine's many-lights limit)", m_lamps.size(), m_layout.lamps.size());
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
                if (const khy::ModelModule::ModelId pole = lampPoleModel()) {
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
        khy::Light light;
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
    khy::log::get(name())->info("lights: {} street lamps, shops and flats ({} lights in the scene, {} poles of plain shapes)", m_lamps.size(),
                                lighting.manyLights.size(), m_lampPoles);
}

void CrowdDemoModule::addCottageLamps(const KitRoom& room) {
    khy::Lighting& lighting = m_app->lighting();
    if (lighting.manyLights.size() >= khy::Lighting::kMaxManyLights || lighting.manyLights.size() != m_lampFirst + m_lamps.size()) return;
    Lamp l;
    l.kind = TownLamp::Kind::Flat;
    l.pos = roomPoint(room, { 0.0f, 0.0f }, 2.4f);
    l.on = 17.0f;
    l.off = 22.5f;
    l.box = roomLightBox(room);
    l.front = glm::normalize(roomPoint(room, { 0.0f, 1.0f }, 0.0f) - room.mid);
    khy::Light light;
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
    khy::Lighting& lighting = m_app->lighting();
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
    khy::Lighting& lighting = m_app->lighting();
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
        khy::Light& light = lighting.manyLights[m_lampFirst + i];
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

void CrowdDemoModule::clipLamp(khy::Light& light, const Lamp& lamp) const {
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
    khy::Lighting& lighting = m_app->lighting();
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
    constexpr size_t kMax = khy::ShadowMap::kMaxPointShadows;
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
    int slot = khy::Lighting::kMaxLights - 1; // from the top down: scripts take the free ones from 2 up
    for (size_t k = 0; k < picked; ++k) {
        while (slot >= 2 && lighting.lights[static_cast<size_t>(slot)].enabled) --slot;
        if (slot < 2) break;
        const size_t i = pick[k];
        khy::Light& many = lighting.manyLights[m_lampFirst + i];
        khy::Light& key = lighting.lights[static_cast<size_t>(slot)];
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

} // namespace khy_crowd

namespace khy_crowd {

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
        // Task 156j: at the clerks (the place's post behind the counter, which 156i moved to the room's real
        // back wall), not a fixed 1.2 m in: PC batch 22's still looked past them at the middle of a deep shop.
        glm::vec3 counter = roomPoint(r, { 0.0f, -1.2f }, 1.0f);
        if (p.post >= 0 && static_cast<size_t>(p.post) < m_layout.spots.size()) {
            counter = m_layout.spots[static_cast<size_t>(p.post)].pos;
            counter.y = r.mid.y + 1.2f;
        }
        m_tour.push_back({ p.door + along * 6.0f + up, p.door + up * 0.9f, 4.0f });          // along the pavement, the shop in view
        m_tour.push_back({ p.door + up, threshold + up * 0.9f, 3.0f });                      // in front of its door
        m_tour.push_back({ threshold + out * 0.4f + up, counter, 2.5f });                    // on the threshold
        // Before the counter: 2.4 m from the clerks, or 0.9 m in from the front in a shallow shop.
        glm::vec3 inside = roomPoint(r, { x * 0.5f, 0.9f }, kEye);
        if (p.post >= 0 && static_cast<size_t>(p.post) < m_layout.spots.size()) {
            const float frontToPost = glm::dot(threshold - glm::vec3(counter.x, threshold.y, counter.z), out);
            if (frontToPost > 3.3f) inside = threshold - out * (frontToPost - 2.4f) + along * (x * 0.5f) + up;
        }
        // Task 156k: across the counter from the clerks' post (the way they face), in their room with a clear
        // line to them, reached by the doorways (TownWalk.h): from the front, the clerks could be behind
        // a wall of the shop's floor plan (the cloud still at frame 600 faced a plain wall).
        if (p.post >= 0 && static_cast<size_t>(p.post) < m_layout.spots.size()) {
            const khy::CrowdSpot& post = m_layout.spots[static_cast<size_t>(p.post)];
            const glm::vec2 at(post.pos.x, post.pos.z);
            const WalkPlan walls = walkPlan(m_layout.kit, r.storey, at, 14.0f);
            bool placed = false;
            for (float dist : { 2.4f, 2.0f, 1.6f })
                for (float sign : { 1.0f, -1.0f }) {
                    if (placed) break;
                    const glm::vec2 face = glm::vec2(std::sin(post.yaw), std::cos(post.yaw)) * sign;
                    const glm::vec2 c = at + face * dist;
                    if (!insideRoom(r, glm::vec3(c.x, r.mid.y + 0.5f, c.y), 0.3f) || !walkClear(walls, c, at + face * 0.6f, 0.2f) ||
                        glm::length(walkKeepClear(walls, c, 0.4f) - c) > 1e-3f)
                        continue;
                    inside = glm::vec3(c.x, r.mid.y + kEye, c.y);
                    placed = true;
                }
            khy::log::get(name())->info("shop tour: place {} unit {} storey {}: before the counter {} (post yaw {:.0f}, {} walls)", i, r.unit, r.storey,
                                        placed ? "across from the clerks" : "from the front (no clear spot)", glm::degrees(post.yaw), walls.walls.size());
            // From just inside the door to there, by the doorways.
            const glm::vec3 in = threshold - out * 0.6f;
            const std::vector<glm::vec2> route = walkRoute(walls, glm::vec2(in.x, in.z), glm::vec2(inside.x, inside.z), 0.3f);
            glm::vec3 from = threshold + out * 0.4f;
            for (size_t k = 0; k + 1 < route.size(); ++k) {
                const glm::vec3 step(route[k].x, r.mid.y + kEye, route[k].y);
                m_tour.push_back({ step, glm::vec3(route[k + 1].x, r.mid.y + 1.2f, route[k + 1].y), std::max(0.8f, glm::length(step - from) / 1.2f) });
                from = step;
            }
        }
        m_tour.push_back({ inside, counter, 2.5f });                                                // inside, before the counter
        // Task 156k: held on the clerks 3 s (8 to 11 s into the tour: the shop-clerk still at frame 600 is
        // in it), before the look round; at 10 s it had already turned to a side wall (PC run 2026-11-15 21:20).
        m_tour.push_back({ inside, counter, 3.0f });
        m_tour.push_back({ inside, roomPoint(r, { -1.8f, -0.3f }, 1.2f), 2.5f });                  // a look round
        m_tour.push_back({ inside, roomPoint(r, { 1.8f, -0.3f }, 1.2f), 3.0f });
        m_tour.push_back({ threshold + out * 0.4f + up, p.door + out * 4.0f + up * 0.8f, 2.5f }); // and out
        m_tour.push_back({ p.door + up, p.door + out * 4.0f - along * 4.0f + up * 0.8f, 2.0f });
    }
}

bool CrowdDemoModule::tourCamera(khy::Camera& camera) {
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

} // namespace khy_crowd
