#include "Interiors.h"

#include <cmath>

namespace kke_crowd {

namespace {

using Use = RoomSpot::Use;
using kke::CrowdAction;

constexpr float kDoubleBedTop = 0.80f; // SM_Prop_Bed_Double_01's mattress, less a little sink
constexpr float kSingleBedTop = 0.62f; // SM_Prop_Bed_Single_01's
constexpr float kSeatForward = 0.12f;  // from a chair's middle to where its sitter's spot is (as the park benches)

// A chair facing `turn` and the seat on it.
void chair(Interior& r, const char* model, glm::vec2 at, float turn) {
    r.pieces.push_back({ model, at, turn, 0.0f });
    const float a = glm::radians(turn);
    r.spots.push_back({ Use::Seat, at + glm::vec2(std::sin(a), std::cos(a)) * kSeatForward, turn, 0.0f, CrowdAction::Sit, 0.0f, 1 });
}

// A couch facing `turn`, three seats along it.
void couch(Interior& r, glm::vec2 at, float turn) {
    r.pieces.push_back({ "SM_Prop_Couch_01", at, turn, 0.0f });
    const float a = glm::radians(turn);
    const glm::vec2 fwd(std::sin(a), std::cos(a)), side(fwd.y, -fwd.x);
    for (float s : { -0.55f, 0.0f, 0.55f }) r.spots.push_back({ Use::Seat, at + side * s + fwd * kSeatForward, turn, 0.0f, CrowdAction::Sit, 0.0f, 1 });
}

void bed(Interior& r, const char* model, glm::vec2 at, float turn, float top, std::initializer_list<float> sides) {
    r.pieces.push_back({ model, at, turn, 0.0f });
    const float a = glm::radians(turn);
    const glm::vec2 fwd(std::sin(a), std::cos(a)), side(fwd.y, -fwd.x);
    // The sleeper's middle a little towards the foot: the pillow end has the headboard.
    for (float s : sides) r.spots.push_back({ Use::Bed, at + side * s + fwd * 0.1f, turn, top, CrowdAction::Sleep, 0.0f, 1 });
}

} // namespace

Interior cottageInterior(const std::string& building) {
    Interior r;
    r.floorHeight = 1.04f; // both farmhouses: the floor 0.87 m over the porch step's foot
    if (building == "SM_Bld_Farmhouse_02") {
        // One room, 7.4 x 4.8 m, the door in the middle of the front.
        bed(r, "SM_Prop_Bed_Double_01", { -2.65f, -2.45f }, 0.0f, kDoubleBedTop, { -0.45f, 0.45f });
        bed(r, "SM_Prop_Bed_Single_01", { -2.45f, 0.0f }, 90.0f, kSingleBedTop, { 0.0f });
        r.pieces.push_back({ "SM_Prop_Wardrobe_01", { -0.9f, -3.45f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Kitchen_Fridge_01", { 0.2f, -3.35f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Kitchen_Counter_02", { 1.2f, -3.25f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Kitchen_Counter_02", { 2.2f, -3.25f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Fireplace_01", { 3.27f, -1.3f }, -90.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Rug_01", { 2.6f, -1.3f }, 90.0f, 0.0f });
        couch(r, { 1.75f, -1.3f }, 90.0f);
        r.pieces.push_back({ "SM_Prop_DiningTable_01", { 0.3f, -0.6f }, 90.0f, 0.0f });
        chair(r, "SM_Prop_DiningChair_01", { -0.68f, -1.1f }, 90.0f);
        chair(r, "SM_Prop_DiningChair_01", { -0.68f, 0.0f }, 90.0f);
        chair(r, "SM_Prop_DiningChair_01", { 0.3f, -1.98f }, 0.0f);
        r.floors.push_back({ -3.8f, -3.75f, 3.6f, 1.05f });
    } else if (building == "SM_Bld_Farmhouse_01") {
        // The long room (the chimney in the middle of its back wall) and the front wing with the door.
        bed(r, "SM_Prop_Bed_Double_01", { -4.6f, -3.3f }, 0.0f, kDoubleBedTop, { -0.45f, 0.45f });
        bed(r, "SM_Prop_Bed_Single_01", { -2.3f, -3.25f }, 0.0f, kSingleBedTop, { 0.0f });
        r.pieces.push_back({ "SM_Prop_Wardrobe_01", { -5.5f, -0.9f }, 90.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Rug_01", { -0.2f, -1.6f }, 0.0f, 0.0f });
        couch(r, { -0.2f, -0.5f }, 180.0f);
        r.pieces.push_back({ "SM_Prop_Kitchen_Counter_02", { 1.75f, -4.1f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Kitchen_Counter_02", { 2.75f, -4.1f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Kitchen_Fridge_01", { 3.65f, -4.2f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_DiningTable_01", { 0.9f, 1.4f }, 0.0f, 0.0f });
        chair(r, "SM_Prop_DiningChair_01", { 0.4f, 0.42f }, 0.0f);
        chair(r, "SM_Prop_DiningChair_01", { 1.4f, 0.42f }, 0.0f);
        chair(r, "SM_Prop_DiningChair_01", { 0.4f, 2.38f }, 180.0f);
        r.floors.push_back({ -5.8f, -4.6f, 4.0f, 0.2f });
        r.floors.push_back({ -1.5f, 0.2f, 4.0f, 2.65f });
    }
    return r;
}

Interior shopInterior(kke::LifePlaceKind kind) {
    // The shop's box is 5 x 5 m; the shop window's frame takes the front metre.
    Interior r;
    switch (kind) {
    case kke::LifePlaceKind::Cafe:
        r.pieces.push_back({ "SM_Prop_ShopCounter_01", { -0.7f, -1.6f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_FridgeDrinks_01", { 1.75f, -2.3f }, 0.0f, 0.0f });
        r.spots.push_back({ Use::Post, { -0.7f, -2.25f }, 0.0f, 0.0f, CrowdAction::Idle, 0.8f, 2 });
        for (float x : { -1.2f, 1.2f }) {
            r.pieces.push_back({ "POLYGON_Coffee_Shop/SM_Prop_Table_01", { x, -0.3f }, 0.0f, 0.0f });
            chair(r, "POLYGON_Coffee_Shop/SM_Prop_Chair_01", { x - 0.9f, -0.3f }, 90.0f);
            chair(r, "POLYGON_Coffee_Shop/SM_Prop_Chair_01", { x + 0.9f, -0.3f }, -90.0f);
        }
        break;
    case kke::LifePlaceKind::Bakery:
        r.pieces.push_back({ "SM_Prop_ShopCounter_01", { 0.0f, -1.6f }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Cake_01", { -0.8f, -1.6f }, 0.0f, 0.97f });
        r.pieces.push_back({ "SM_Prop_BreadBin_01", { 0.8f, -1.6f }, 0.0f, 0.97f });
        r.spots.push_back({ Use::Post, { 0.0f, -2.25f }, 0.0f, 0.0f, CrowdAction::Idle, 0.8f, 2 });
        r.spots.push_back({ Use::Seat, { 0.0f, -0.7f }, 180.0f, 0.0f, CrowdAction::Idle, 0.7f, 3 }); // the queue
        break;
    case kke::LifePlaceKind::Shop:
        r.pieces.push_back({ "SM_Prop_ShopShelf_01", { -1.85f, -0.5f }, 90.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_ShopShelf_01", { 1.85f, -0.5f }, -90.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_ShopCounter_01", { 0.0f, -1.95f }, 0.0f, 0.0f });
        r.spots.push_back({ Use::Post, { 0.0f, -2.5f }, 0.0f, 0.0f, CrowdAction::Idle, 0.8f, 2 });
        r.spots.push_back({ Use::Seat, { -1.15f, -0.5f }, -90.0f, 0.0f, CrowdAction::Idle, 0.4f, 2 }); // at the shelves
        r.spots.push_back({ Use::Seat, { 1.15f, -0.5f }, 90.0f, 0.0f, CrowdAction::Idle, 0.4f, 2 });
        r.spots.push_back({ Use::Seat, { 0.0f, -1.0f }, 180.0f, 0.0f, CrowdAction::Idle, 0.5f, 2 }); // at the till
        break;
    default: break;
    }
    return r;
}

glm::vec3 roomToWorld(const glm::vec3& mid, float yaw, glm::vec2 at, float up) {
    const float a = glm::radians(yaw), c = std::cos(a), s = std::sin(a);
    // As glm::rotate about +y: the room's +z goes to (sin yaw, cos yaw).
    return mid + glm::vec3(at.x * c + at.y * s, up, -at.x * s + at.y * c);
}

kke::CrowdSpot roomCrowdSpot(const RoomSpot& s, const glm::vec3& mid, float yaw) {
    kke::CrowdSpot c;
    c.pos = roomToWorld(mid, yaw, s.at, s.height);
    c.yaw = glm::radians(yaw + s.turn);
    c.action = s.action;
    c.spread = s.spread;
    c.capacity = s.capacity;
    c.minStay = c.maxStay = 1.0f; // claimed spots are kept until released
    c.staffOnly = true;
    c.inside = true;
    return c;
}

} // namespace kke_crowd
