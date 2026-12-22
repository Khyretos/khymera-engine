// Items in khy_demo (Kees, 2026-09-28: "an inventory something akin to a
// grid like escape from tarkof or resident evil where you see a
// description of each item weight and etc.; equipment to pickup and
// equip"). Things lie about the world (the supply table by the start for
// now); pickup (X, F) puts the one in front of you in your bag, a
// khy::Inventory grid of 10 x 6 cells (InventoryScreen.cpp shows it).
// What you equip there is drawn on the character with khy::Equipment: an
// axe or a rifle in the right hand or across the back, a pistol or a
// canteen on a hip, a lantern in the left hand, a helmet on the head;
// fingers close round what a hand holds. A heavy bag slows you down
// (khy::loadSpeedFactor).
//
// The kinds of item are data (data/items.json: name, description, size in
// cells, weight, stack, slots); what each looks like is made here from
// boxes, cylinders and spheres, with its grip at the origin.

#include "ShowcaseModule.h"
#include "khy/RuntimeFolder.h"
#include "Geometry.h"

#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/Log.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <iterator>
#include <string_view>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace khy_showcase {

using namespace layout;

namespace {

constexpr float kItemReach = 1.7f; // m, flat, from the chest to the item
constexpr size_t kMaxWorldItems = 200;

glm::mat4 at(float x, float y, float z) { return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)); }
glm::mat4 turn(float degrees, const glm::vec3& axis) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), axis); }
// A cylinder lying along X (appendCylinder stands on Y).
glm::mat4 alongX(const glm::mat4& m) { return m * turn(-90.0f, glm::vec3(0, 0, 1)); }

const glm::vec3 kSteel(0.62f, 0.64f, 0.68f), kGunMetal(0.18f, 0.19f, 0.21f), kWood(0.5f, 0.33f, 0.2f), kDarkWood(0.36f, 0.24f, 0.15f);

} // namespace

// The open project's data/items.json first (the editor's KHY_PROJECT_DIR, where Animation Studio > Items saves: a
// change there is seen while the game runs, reloadItemsIfChanged), else the copy next to the program.
std::string ShowcaseModule::itemsFile() const {
    if (auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr) {
        const std::string folder = scripts->projectFolder();
        std::error_code ec;
        if (!folder.empty() && std::filesystem::is_regular_file(std::filesystem::path(folder) / "data" / "items.json", ec))
            return (std::filesystem::path(folder) / "data" / "items.json").string();
    }
    const char* base = khy::runtimeBasePath();
    return std::string(base ? base : "") + "data/items.json";
}

bool ShowcaseModule::readItems() {
    const std::string path = itemsFile();
    nlohmann::json data;
    std::string error;
    khy::ItemCatalog items;
    std::error_code ec;
    m_itemsPath = path;
    m_itemsTime = std::filesystem::last_write_time(path, ec);
    m_itemsSerial = khy::itemsOverrideSerial();
    // Being tried in the editor and not saved (a game that came with the engine): the editor's text, not the file.
    std::string trying;
    const bool tried = khy::itemsOverride(path, trying);
    if (tried) {
        data = nlohmann::json::parse(trying, nullptr, false, true);
        if (data.is_discarded()) error = "the editor's items are not JSON";
    }
    if ((tried ? data.is_discarded() : !khy::datafile::loadFile(path, data, &error)) || !items.load(data, &error)) {
        khy::log::get(name())->warn("items: {} ({})", error, path);
        return false;
    }
    m_items = std::move(items);
    return true;
}

// Animation Studio > Items saved a change (the hand's turn, where it sits worn): the looks and what is worn again,
// while the game runs, as a script reloads.
void ShowcaseModule::reloadItemsIfChanged(float dt) {
    m_itemsCheck -= dt;
    if (m_itemsCheck > 0.0f || m_itemsPath.empty()) return;
    m_itemsCheck = 0.5f;
    const std::string path = itemsFile();
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(path, ec);
    if (path == m_itemsPath && (ec || t == m_itemsTime) && khy::itemsOverrideSerial() == m_itemsSerial) return;
    if (!readItems()) return;
    buildLooks();
    syncEquipment();
    khy::log::get(name())->info("items: {} read again", m_itemsPath);
}

void ShowcaseModule::loadItems() {
    readItems();
    m_itemBatch = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_equipBatch = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    buildLooks();
    placeItems();
}

// Each kind's mesh in item space: the main grip at the origin, +Y along
// the handle toward the working end (an axe's head), +Z the way the palm
// faces through the handle; a gun's barrel points along +X. Worn frames
// (Equippable::worn) place it in the socket's frame: the back's has Y
// up and Z out of the back, a hip's Y up and Z out to the side, the
// head's Y forward and Z up.
void ShowcaseModule::buildLooks() {
    for (const khy::ItemDef& def : m_items.all()) {
        ItemLook& l = m_looks[def.id];
        l = ItemLook{};
        std::vector<khy::Vertex>& v = l.v;
        std::vector<uint32_t>& i = l.idx;
        khy::ItemGrip grip;
        grip.name = "main";
        bool gun = false; // long along X (a barrel) rather than along Y (a handle)
        const std::string& id = def.id;
        if (id == "axe") {
            appendCylinder(at(0.0f, 0.24f, 0.0f), 0.017f, 0.36f, kWood, v, i);
            appendBox(at(0.045f, 0.56f, 0.0f), glm::vec3(0.07f, 0.045f, 0.014f), kSteel, v, i);
            appendBox(at(0.12f, 0.56f, 0.0f), glm::vec3(0.012f, 0.062f, 0.007f), glm::vec3(0.85f, 0.87f, 0.9f), v, i);
            appendBox(at(-0.04f, 0.56f, 0.0f), glm::vec3(0.022f, 0.03f, 0.018f), kSteel * 0.8f, v, i);
            grip.radius = 0.017f;
            l.metallic = 0.3f;
        } else if (id == "rifle") {
            gun = true;
            appendBox(turn(-12.0f, glm::vec3(0, 0, 1)), glm::vec3(0.016f, 0.055f, 0.014f), kDarkWood, v, i);
            appendBox(at(0.08f, 0.07f, 0.0f), glm::vec3(0.15f, 0.03f, 0.018f), kGunMetal, v, i);
            appendBox(at(-0.26f, 0.04f, 0.0f) * turn(-6.0f, glm::vec3(0, 0, 1)), glm::vec3(0.19f, 0.045f, 0.018f), kWood, v, i);
            appendBox(at(0.36f, 0.058f, 0.0f), glm::vec3(0.13f, 0.022f, 0.02f), kWood, v, i);
            appendCylinder(alongX(at(0.56f, 0.085f, 0.0f)), 0.011f, 0.24f, kGunMetal, v, i);
            appendCylinder(alongX(at(0.08f, 0.125f, 0.0f)), 0.018f, 0.12f, kGunMetal * 0.7f, v, i);
            grip.radius = 0.016f;
            l.metallic = 0.4f;
        } else if (id == "pistol") {
            gun = true;
            appendBox(turn(-12.0f, glm::vec3(0, 0, 1)), glm::vec3(0.014f, 0.05f, 0.013f), kGunMetal * 0.8f, v, i);
            appendBox(at(0.05f, 0.062f, 0.0f), glm::vec3(0.09f, 0.022f, 0.013f), kGunMetal, v, i);
            appendBox(at(0.035f, 0.02f, 0.0f), glm::vec3(0.025f, 0.004f, 0.006f), kGunMetal, v, i);
            grip.radius = 0.014f;
            l.metallic = 0.6f;
        } else if (id == "grenade") {
            // Held round its body: the lever along +Y, the ring on top.
            appendSphere(at(0.0f, 0.0f, 0.0f) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.2f, 1.0f)), 0.042f, def.color, v, i);
            appendCylinder(at(0.0f, 0.058f, 0.0f), 0.014f, 0.012f, kGunMetal, v, i);
            appendBox(at(0.02f, 0.03f, 0.0f) * turn(-15.0f, glm::vec3(0, 0, 1)), glm::vec3(0.004f, 0.04f, 0.008f), kSteel, v, i);
            appendCylinder(at(-0.02f, 0.075f, 0.0f) * turn(90.0f, glm::vec3(1, 0, 0)), 0.012f, 0.002f, kSteel, v, i);
            grip.radius = 0.042f;
            l.metallic = 0.3f;
        } else if (id == "medkit") {
            appendBox(glm::mat4(1.0f), glm::vec3(0.11f, 0.08f, 0.05f), def.color, v, i);
            for (int s = -1; s <= 1; s += 2) {
                appendBox(at(0.0f, 0.0f, 0.051f * static_cast<float>(s)), glm::vec3(0.045f, 0.012f, 0.002f), glm::vec3(0.95f), v, i);
                appendBox(at(0.0f, 0.0f, 0.051f * static_cast<float>(s)), glm::vec3(0.012f, 0.045f, 0.002f), glm::vec3(0.95f), v, i);
            }
        } else if (id == "canteen") {
            appendCylinder(glm::mat4(1.0f), 0.07f, 0.11f, def.color, v, i);
            appendCylinder(at(0.0f, 0.125f, 0.0f), 0.02f, 0.018f, glm::vec3(0.12f), v, i);
            grip.radius = 0.07f;
        } else if (id == "helmet") {
            // The crown of the shell 3 cm over the item's origin (the top of the head).
            appendSphere(at(0.0f, -0.08f, 0.0f) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 0.8f, 1.12f)), 0.14f, def.color, v, i);
            appendBox(at(0.0f, -0.1f, -0.16f), glm::vec3(0.11f, 0.008f, 0.035f), def.color * 0.8f, v, i); // the brim, in front (-Z)
            l.metallic = 0.3f;
        } else if (id == "lantern") {
            // Hangs from its handle: the handle at the origin.
            appendBox(at(0.0f, -0.25f, 0.0f), glm::vec3(0.06f, 0.012f, 0.06f), glm::vec3(0.15f), v, i);
            appendBox(at(0.0f, -0.09f, 0.0f), glm::vec3(0.05f, 0.012f, 0.05f), glm::vec3(0.15f), v, i);
            appendSphere(at(0.0f, -0.17f, 0.0f), 0.05f, glm::vec3(1.0f, 0.88f, 0.45f), v, i);
            for (int k = 0; k < 4; ++k) {
                const float x = (k & 1) ? 0.05f : -0.05f, z = (k & 2) ? 0.05f : -0.05f;
                appendBox(at(x, -0.17f, z), glm::vec3(0.005f, 0.075f, 0.005f), glm::vec3(0.15f), v, i);
            }
            appendBox(at(0.0f, -0.04f, 0.0f), glm::vec3(0.004f, 0.04f, 0.035f), glm::vec3(0.2f), v, i);
            grip.radius = 0.006f;
            l.metallic = 0.5f;
        } else if (id == "firewood") {
            appendCylinder(alongX(at(0.0f, 0.0f, 0.055f)), 0.06f, 0.2f, kWood, v, i);
            appendCylinder(alongX(at(0.02f, 0.0f, -0.055f)), 0.055f, 0.19f, kDarkWood, v, i);
            appendCylinder(alongX(at(-0.01f, 0.09f, 0.0f)), 0.05f, 0.2f, kWood * 1.1f, v, i);
        } else if (id == "apple") {
            appendSphere(glm::mat4(1.0f), 0.04f, def.color, v, i);
            appendCylinder(at(0.0f, 0.045f, 0.0f), 0.004f, 0.012f, kDarkWood, v, i);
        } else if (id.rfind("flower_", 0) == 0) {
            const glm::vec3 green(0.25f, 0.55f, 0.2f);
            appendCylinder(at(0.0f, 0.1f, 0.0f), 0.004f, 0.1f, green, v, i);
            appendBox(at(0.022f, 0.07f, 0.0f) * turn(20.0f, glm::vec3(0, 0, 1)), glm::vec3(0.022f, 0.003f, 0.009f), green, v, i);
            appendSphere(at(0.0f, 0.2f, 0.0f) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 0.55f, 1.0f)), 0.03f, def.color, v, i);
            appendSphere(at(0.0f, 0.212f, 0.0f), 0.01f, glm::vec3(0.2f, 0.15f, 0.05f), v, i);
            grip.radius = 0.004f;
        } else if (id.rfind("ammo_", 0) == 0) {
            appendBox(glm::mat4(1.0f), glm::vec3(0.045f, 0.025f, 0.03f), glm::vec3(0.25f, 0.3f, 0.22f), v, i);
            for (int k = 0; k < 4; ++k)
                appendCylinder(at(-0.03f + 0.02f * static_cast<float>(k), 0.035f, 0.0f), 0.005f, 0.012f, def.color, v, i);
            l.metallic = 0.3f;
        } else {
            // Unknown to this file: a box of its colour, a hand span per cell.
            appendBox(glm::mat4(1.0f), glm::vec3(0.05f * static_cast<float>(def.width), 0.05f * static_cast<float>(def.height), 0.03f), def.color, v, i);
        }
        l.lo = glm::vec3(1e9f);
        l.hi = glm::vec3(-1e9f);
        for (const khy::Vertex& p : v) {
            l.lo = glm::min(l.lo, p.position);
            l.hi = glm::max(l.hi, p.position);
        }
        // Equipping: what Equipment needs (the slots, the grip, the worn frames).
        khy::Equippable& e = l.equip;
        e.name = def.name;
        e.slots = def.equipSlots;
        // items.json "hold" says how a hand holds it (the Items panel of the editor writes it); else the origin, +Y forward.
        if (def.hold.set) {
            grip.frame = def.hold.frame();
            if (def.hold.hasRadius) grip.radius = def.hold.radius; // else this file's own (a lantern's thin handle)
            if (def.hold.hasLength) grip.halfLength = def.hold.length;
            if (def.hold.hasKind) grip.kind = def.hold.kind;
            grip.boxes = def.hold.boxes;
        }
        e.grips = { grip };
        const glm::vec3 centre = (l.lo + l.hi) * 0.5f;
        // Long things across the back, the working end up and to the right;
        // the thickness out of the back.
        const glm::mat4 toY = gun ? turn(90.0f, glm::vec3(0, 0, 1)) : glm::mat4(1.0f); // the long axis up
        const float depth = gun ? (l.hi.z - l.lo.z) * 0.5f : (l.hi.x - l.lo.x) * 0.5f;
        e.worn[static_cast<size_t>(khy::EquipSlot::Back)] =
            glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.03f + std::min(depth, 0.06f))) * turn(-35.0f, glm::vec3(0, 0, 1)) * toY *
            glm::translate(glm::mat4(1.0f), -centre);
        // On a hip: guns muzzle down, the rest upright, out from the side.
        const glm::mat4 hip = gun ? turn(-90.0f, glm::vec3(0, 0, 1)) : glm::mat4(1.0f);
        const float out = gun ? (l.hi.z - l.lo.z) * 0.5f : (l.hi.x - l.lo.x) * 0.5f;
        for (khy::EquipSlot s : { khy::EquipSlot::HipLeft, khy::EquipSlot::HipRight })
            e.worn[static_cast<size_t>(s)] = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.08f, out + 0.02f)) * hip * glm::translate(glm::mat4(1.0f), -centre);
        // On the head: item Y (up) along the socket's Z (up), item -Z (the front) along its Y (forward).
        e.worn[static_cast<size_t>(khy::EquipSlot::Head)] = turn(90.0f, glm::vec3(1, 0, 0));
        // Where the editor moved and turned it in each slot (items.json "worn", Animation Studio > Items).
        l.ownWorn = e.worn;
        for (size_t s = 0; s < khy::kEquipSlots; ++s) e.worn[s] = def.wornFrame(static_cast<khy::EquipSlot>(s), e.worn[s]);
    }
}

void ShowcaseModule::clearWorldItems() {
    khy::RigidWorld& w = m_rigid->world();
    for (const WorldItem& it : m_worldItems) w.remove(it.body);
    m_worldItems.clear();
}

void ShowcaseModule::dropItem(const std::string& id, int count, const glm::vec3& p) {
    const ItemLook* look = nullptr;
    if (auto f = m_looks.find(id); f != m_looks.end()) look = &f->second;
    const khy::ItemDef* def = m_items.find(id);
    if (!look || !def || count <= 0) return;
    if (m_worldItems.size() >= kMaxWorldItems) { // the oldest goes
        m_rigid->world().remove(m_worldItems.front().body);
        m_worldItems.erase(m_worldItems.begin());
    }
    // A box round its mesh (Jolt boxes want some thickness).
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::max((look->hi - look->lo) * 0.5f, glm::vec3(0.025f));
    d.rotation = glm::angleAxis(glm::radians(static_cast<float>(m_worldItems.size() % 5) * 37.0f), glm::vec3(0, 1, 0));
    // Long things lie down.
    const glm::vec3 size = look->hi - look->lo;
    if (size.y > std::max(size.x, size.z) * 1.5f) d.rotation = d.rotation * glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1));
    d.position = p + glm::vec3(0.0f, glm::length(d.halfExtents) + 0.02f, 0.0f);
    d.mass = std::max(0.05f, def->weight * static_cast<float>(count));
    d.friction = 0.8f;
    d.debris = true; // underfoot it's walked through, not stood on (pickup finds it by position)
    d.material = 2; // wood: what a knock sounds like
    const khy::RigidWorld::BodyId body = m_rigid->world().add(d);
    if (body == khy::RigidWorld::kNoBody) return;
    m_worldItems.push_back({ id, count, body });
}

// The supply table by the start: one of everything.
void ShowcaseModule::placeItems() {
    clearWorldItems();
    const float top = kSupplyTableHalf.y * 2.0f;
    struct Spot { const char* id; int count; float x, z; };
    static const Spot kTable[] = {
        { "axe", 1, -1.0f, 0.0f },     { "rifle", 1, -0.4f, -0.15f }, { "pistol", 1, 0.25f, 0.2f }, { "ammo_rifle", 30, 0.55f, -0.2f },
        { "ammo_pistol", 50, 0.75f, 0.15f }, { "medkit", 1, 1.0f, -0.15f }, { "lantern", 1, 0.0f, 0.2f },
    };
    for (const Spot& s : kTable) dropItem(s.id, s.count, kSupply + glm::vec3(s.x, top, s.z));
    // On the ground in front of it.
    static const Spot kGround[] = {
        { "helmet", 1, -0.9f, 1.0f }, { "canteen", 1, -0.2f, 1.1f }, { "firewood", 3, 0.7f, 1.2f }, { "apple", 4, 1.5f, 0.9f },
        { "flower_red", 1, -1.8f, 1.4f }, { "flower_yellow", 1, -1.5f, 1.8f }, { "flower_blue", 1, -2.1f, 1.9f },
    };
    for (const Spot& s : kGround) dropItem(s.id, s.count, kSupply + glm::vec3(s.x, 0.0f, s.z));
    // The firing range's bench: guns, plenty of rounds and grenades (x across it, z along it).
    static const Spot kBench[] = {
        { "rifle", 1, 0.0f, -3.0f },      { "ammo_rifle", 30, 0.1f, -2.2f }, { "ammo_rifle", 30, -0.1f, -1.8f }, { "ammo_rifle", 30, 0.1f, -1.4f },
        { "pistol", 1, 0.0f, 0.0f },      { "ammo_pistol", 50, 0.1f, 0.6f }, { "grenade", 4, 0.0f, 2.5f },     { "grenade", 4, 0.1f, 3.1f },
    };
    for (const Spot& s : kBench) dropItem(s.id, s.count, kRangeBench + glm::vec3(s.x, kRangeBenchHalf.y * 2.0f, s.z));
    // An axe on the chopping block at the nature park's gate (Nature.cpp).
    dropItem("axe", 1, glm::vec3(-146.0f, groundHeight(-146.0f, 17.0f) + 0.62f, 17.0f));
}

int ShowcaseModule::itemInReach() const {
    if (m_worldItems.empty() || !m_loco) return -1;
    const khy::RigidWorld& w = m_rigid->world();
    const glm::vec3 chest = w.characterPosition(m_player) + glm::vec3(0, 0.9f, 0);
    glm::vec3 f = m_loco->facing();
    f.y = 0.0f;
    f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, -1);
    int best = -1;
    float bestScore = 1e9f;
    for (size_t k = 0; k < m_worldItems.size(); ++k) {
        const glm::vec3 p = w.position(m_worldItems[k].body);
        glm::vec3 to = p - chest;
        if (to.y < -1.3f || to.y > 0.8f) continue; // on the floor to over the head
        to.y = 0.0f;
        const float d = glm::length(to);
        if (d > kItemReach) continue;
        const float facing = d > 0.3f ? glm::dot(to / d, f) : 1.0f;
        if (facing < 0.25f) continue;
        const float score = d - facing * 0.6f;
        if (score < bestScore) {
            bestScore = score;
            best = static_cast<int>(k);
        }
    }
    return best;
}

void ShowcaseModule::takeItem(int index) {
    if (index < 0 || static_cast<size_t>(index) >= m_worldItems.size()) return;
    WorldItem& it = m_worldItems[static_cast<size_t>(index)];
    const khy::ItemDef* def = m_items.find(it.id);
    if (!def) return;
    const int left = m_inv.add(m_items, it.id, it.count);
    const int taken = it.count - left;
    const std::string what = taken > 1 ? std::to_string(taken) + " x " + def->name : def->name;
    khy::log::get(name())->info("items: picked up {} {} ({:.1f} kg in the bag)", taken, def->id, m_inv.weight(m_items));
    if (taken == 0) {
        toast("No room in your bag for the " + def->name);
        return;
    }
    if (left > 0) {
        it.count = left;
        toast("Picked up " + what + ": no room for the rest");
    } else {
        m_rigid->world().remove(it.body);
        m_worldItems.erase(m_worldItems.begin() + index);
        toast("Picked up " + what);
    }
    // A gun, a tool or a grenade with the right hand empty goes straight into it.
    if (taken > 0 && !m_inv.equipped(khy::EquipSlot::RightHand) && (def->category == "Weapon" || def->category == "Tool") &&
        (def->equipSlots & khy::slotBit(khy::EquipSlot::RightHand)))
        for (const khy::InventoryItem& in : m_inv.items())
            if (in.id == def->id && in.slot < 0 && m_inv.equip(m_items, in.uid, khy::EquipSlot::RightHand)) {
                toast(def->name + " in your right hand");
                break;
            }
    m_invDirty = true;
    syncEquipment();
}

void ShowcaseModule::syncEquipment() {
    if (!m_equipmentBuilt) return;
    for (size_t s = 0; s < khy::kEquipSlots; ++s) {
        const khy::EquipSlot slot = static_cast<khy::EquipSlot>(s);
        const khy::InventoryItem* in = m_inv.equipped(slot);
        const auto look = in ? m_looks.find(in->id) : m_looks.end();
        if (look == m_looks.end() || !m_equipment.equip(slot, look->second.equip, 0)) m_equipment.unequip(slot);
    }
}

float ShowcaseModule::loadFactor() const { return khy::loadSpeedFactor(m_inv.weight(m_items), m_inv.maxWeight()); }

// After the IK: what's equipped, where the posed sockets put it, as one
// mesh in world space; the hands close round what they hold.
void ShowcaseModule::drawEquipped(khy::Pose& pose, const glm::mat4& toWorld) {
    static std::vector<khy::Vertex> v;
    static std::vector<uint32_t> idx;
    v.clear();
    idx.clear();
    if (!m_equipmentBuilt && m_charModel) {
        if (const khy::ModelData* d = m_models->model(m_charModel)) {
            m_equipment = khy::Equipment(*d);
            m_equipmentBuilt = true;
            syncEquipment();
        }
    }
    const bool carrying = m_held.body != khy::RigidWorld::kNoBody; // both hands on a crate: hand items stowed
    const bool shown = m_rig.mode != khy::CameraRig::Mode::FirstPerson;
    m_muzzleValid = false;
    if (m_equipmentBuilt && m_equipment.valid() && shown) {
        const std::vector<glm::mat4> bones = khy::poseToModel(m_rigData, pose);
        for (size_t s = 0; s < khy::kEquipSlots; ++s) {
            const khy::EquipSlot slot = static_cast<khy::EquipSlot>(s);
            const khy::Equippable* item = m_equipment.item(slot);
            if (!item) continue;
            const bool hand = slot == khy::EquipSlot::LeftHand || slot == khy::EquipSlot::RightHand;
            if (hand && carrying) continue;
            const khy::InventoryItem* in = m_inv.equipped(slot);
            const auto look = in ? m_looks.find(in->id) : m_looks.end();
            if (!in || look == m_looks.end()) continue;
            glm::mat4 m = toWorld * m_equipment.itemTransform(slot, bones);
            // Where it is for the editor's gizmo on it (Animation Studio > Holding): the frame its items.json values are in.
            {
                khy::ShownEquip shownHere;
                shownHere.item = in->id;
                shownHere.slot = slot;
                if (hand) {
                    shownHere.parent = item->grips.empty() ? m : m * item->grips.front().frame;
                } else {
                    shownHere.parent = toWorld * m_equipment.socket(slot).world(bones);
                    shownHere.own = look->second.ownWorn[s];
                }
                khy::reportShownEquip(shownHere);
            }
            if (slot == khy::EquipSlot::RightHand && m_aimWanted) m = aimedGun(m); // pointed along the crosshair
            if (slot == khy::EquipSlot::RightHand) {
                const GunDef* gun = gunInHand();
                m_muzzle = glm::vec3(m * glm::vec4(gun ? gun->muzzle : glm::vec3(0.0f), 1.0f)); // a grenade leaves from the hand
                m_muzzleValid = true;
                m_gunWorld = m; // where its barrel points (the shot waits for it to be on the crosshair)
            }
            const glm::mat3 nm = glm::mat3(m);
            const uint32_t base = static_cast<uint32_t>(v.size());
            for (const khy::Vertex& p : look->second.v) {
                khy::Vertex q = p;
                q.position = glm::vec3(m * glm::vec4(p.position, 1.0f));
                q.normal = glm::normalize(nm * p.normal);
                v.push_back(q);
            }
            for (uint32_t k : look->second.idx) idx.push_back(base + k);
            if (hand) m_equipment.closeHand(m_rigData, pose, slot == khy::EquipSlot::LeftHand ? 0 : 1);
        }
    }
    m_equipBatchIndices = idx.size();
    if (!idx.empty()) m_equipBatch->upload(v, idx);
}

void ShowcaseModule::batchItems() {
    static std::vector<khy::Vertex> v;
    static std::vector<uint32_t> idx;
    const khy::RigidWorld& w = m_rigid->world();
    // Nothing on the table or the ground moved since the last frame (the
    // usual case): the mesh is still right.
    m_itemInputs.begin();
    for (const WorldItem& it : m_worldItems) {
        const auto look = m_looks.find(it.id);
        if (look == m_looks.end()) continue;
        m_itemInputs.add(reinterpret_cast<std::uintptr_t>(&look->second)); // which mesh (m_looks never moves an entry)
        m_itemInputs.add(look->second.v.size());
        m_itemInputs.add(w.transform(it.body));
    }
    if (m_itemInputs.unchanged()) return;
    v.clear();
    idx.clear();
    for (const WorldItem& it : m_worldItems) {
        const auto look = m_looks.find(it.id);
        if (look == m_looks.end()) continue;
        // The body's box sits round the mesh's bounds.
        const glm::mat4 m = w.transform(it.body) * glm::translate(glm::mat4(1.0f), -(look->second.lo + look->second.hi) * 0.5f);
        const glm::mat3 nm = glm::mat3(m);
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (const khy::Vertex& p : look->second.v) {
            khy::Vertex q = p;
            q.position = glm::vec3(m * glm::vec4(p.position, 1.0f));
            q.normal = glm::normalize(nm * p.normal);
            v.push_back(q);
        }
        for (uint32_t k : look->second.idx) idx.push_back(base + k);
    }
    m_itemBatchIndices = idx.size();
    if (!idx.empty()) m_itemBatch->upload(v, idx);
}

// KHY_DEMO_ITEMS=1: at the supply table, pick up everything in reach,
// open the bag, equip the axe, the rifle, the helmet and the canteen,
// close it and turn the camera to see them worn (screenshots, checks).
// KHY_DEMO_ITEMS=2 leaves the bag open (to drive it with keys).
void ShowcaseModule::updateItemsDemo(float dt, glm::vec3& move) {
    const float before = m_demoItems;
    m_demoItems += dt;
    const float t = m_demoItems;
    auto at = [&](float mark) { return before < mark && t >= mark; };
    auto log = khy::log::get(name());
    if (at(0.3f)) {
        m_loco->teleport(kSupply + glm::vec3(-1.4f, 0.05f, 1.0f));
        m_loco->setFacing(glm::vec3(0, 0, -1));
        m_rig.yaw = 0.0f;
    }
    // Step by step along the table, picking up what's in reach (four
    // times a second: thirteen things, and which is nearest at each step
    // depends on the frame rate, so at 0.4 s the rifle was sometimes
    // still on the table at the end).
    if (t > 1.0f && t < 5.0f) {
        if (std::fmod(t, 0.25f) < dt) {
            m_loco->setFacing(glm::vec3(0, 0, -1)); // to the table (walking along turns you)
            togglePickUp();
        }
        move = glm::vec3(0.3f, 0.0f, 0.0f);
    }
    if (at(5.2f)) {
        std::string list;
        for (const khy::InventoryItem& it : m_inv.items()) list += fmt::format("{}{} x{} at {},{}{}", list.empty() ? "" : ", ", it.id, it.count, it.x, it.y, it.rotated ? " turned" : "");
        log->info("items demo: bag {:.1f} kg: {}", m_inv.weight(m_items), list);
        if (!m_demoHold) openInventory(true);
    }
    if (m_demoHold) {
        // One held item at a time, a close picture of each (KHY_DEMO_ITEMS=hold, KHY_DEMO_HOLD_DIR for the PNG files).
        static const std::pair<const char*, khy::EquipSlot> kHeld[] = {
            { "axe", khy::EquipSlot::RightHand }, { "rifle", khy::EquipSlot::RightHand }, { "pistol", khy::EquipSlot::RightHand },
            { "grenade", khy::EquipSlot::RightHand }, { "lantern", khy::EquipSlot::LeftHand }
        };
        if (at(5.5f)) m_inv.add(m_items, "grenade", 1);
        constexpr float kStart = 6.0f, kEach = 4.0f;
        for (size_t k = 0; k < std::size(kHeld); ++k) {
            const float t0 = kStart + kEach * static_cast<float>(k);
            if (at(t0)) {
                for (const auto& h : kHeld) m_inv.unequip(m_items, h.second);
                uint32_t uid = 0;
                for (const khy::InventoryItem& it : m_inv.items())
                    if (it.id == kHeld[k].first) uid = it.uid;
                const bool ok = uid && m_inv.equip(m_items, uid, kHeld[k].second);
                log->info("items demo: hold {} in {}: {}", kHeld[k].first, khy::equipSlotName(kHeld[k].second), ok ? "yes" : "no");
                syncEquipment();
                openInventory(false);
                { const char* hz = std::getenv("KHY_DEMO_HOLD_ZOOM"); m_rig.settings.armLength = hz && *hz ? std::strtof(hz, nullptr) : 1.7f; }
                m_showPanels = false; for (khy::Module* p : m_panels) p->setUiVisible(false);
                const char* hp = std::getenv("KHY_DEMO_HOLD_PITCH");
                m_rig.pitch = hp && *hp ? std::strtof(hp, nullptr) : 12.0f;
                m_rig.yaw = m_demoHoldYaw;
                m_shoulder = 0.0f;
            }
            if (at(t0 + 2.5f)) {
                const char* dir = std::getenv("KHY_DEMO_HOLD_DIR");
                if (dir && *dir) {
                    const std::string path = std::string(dir) + "/hold_" + kHeld[k].first + ".png";
                    m_app->saveScreenshot(path, [path, log](bool ok, const std::string& why) {
                        if (ok) log->info("items demo: picture {}", path);
                        else log->warn("items demo: picture {} not saved: {}", path, why);
                    });
                }
            }
        }
        if (t > kStart + kEach * static_cast<float>(std::size(kHeld)) + 1.0f) m_app->window().requestClose();
        return;
    }
    if (at(6.0f)) {
        for (const auto& [id, slot] : { std::pair<const char*, khy::EquipSlot>{ "axe", khy::EquipSlot::RightHand }, { "rifle", khy::EquipSlot::Back },
                                        { "helmet", khy::EquipSlot::Head }, { "canteen", khy::EquipSlot::HipLeft }, { "lantern", khy::EquipSlot::LeftHand } }) {
            uint32_t uid = 0;
            for (const khy::InventoryItem& it : m_inv.items())
                if (it.id == id) uid = it.uid;
            const bool ok = uid && m_inv.equip(m_items, uid, slot);
            log->info("items demo: equip {} to {}: {}", id, khy::equipSlotName(slot), ok ? "yes" : "no");
        }
        syncEquipment();
        // The cursor on the first thing left in the grid: its details show.
        for (const khy::InventoryItem& it : m_inv.items())
            if (it.slot < 0) {
                m_invX = it.x;
                m_invY = it.y;
                break;
            }
        m_invDirty = true;
    }
    if (at(10.0f) && !m_demoItemsKeepOpen) {
        openInventory(false);
        m_rig.yaw = 200.0f; // in front and beside, to see what's worn
    }
    if (at(11.0f)) {
        // Where the right-hand item is against the hand bone.
        const std::vector<glm::mat4> world = m_models->boneWorld(m_charInstance);
        const khy::HandRig& hand = m_equipment.hand(1);
        if (hand.valid() && static_cast<size_t>(hand.hand) < world.size()) {
            const glm::vec3 h = glm::vec3(m_models->transform(m_charInstance) * world[static_cast<size_t>(hand.hand)][3]);
            const glm::vec3 me = m_rigid->world().characterPosition(m_player);
            log->info("items demo: right hand at {:.2f} {:.2f} {:.2f} ({:.2f} m up), {} things worn, {} indices drawn", h.x, h.y, h.z, h.y - me.y,
                      [&] {
                          int n = 0;
                          for (size_t s = 0; s < khy::kEquipSlots; ++s) n += m_equipment.item(static_cast<khy::EquipSlot>(s)) != nullptr;
                          return n;
                      }(),
                      m_equipBatchIndices);
        }
        log->info("items demo: speed factor {:.2f} with {:.1f} kg", loadFactor(), m_inv.weight(m_items));
    }
    if (t > 13.0f && t < 15.0f) move = glm::vec3(0, 0, 1) * 0.6f; // walk off with it all
}

void ShowcaseModule::toast(std::string text) {
    m_toastTime = 2.5f;
    if (m_hudPage) m_hudPage->set("toast", std::move(text));
}

} // namespace khy_showcase
