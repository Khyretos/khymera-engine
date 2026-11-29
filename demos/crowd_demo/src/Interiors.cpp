#include "Interiors.h"

#include <algorithm>
#include <cmath>

namespace khy_crowd {

namespace {

using Use = RoomSpot::Use;
using khy::CrowdAction;

constexpr float kDoubleBedTop = 0.80f; // SM_Prop_Bed_Double_01's mattress, less a little sink
constexpr float kSingleBedTop = 0.62f; // SM_Prop_Bed_Single_01's
constexpr float kSeatForward = 0.12f; // from a chair's middle to where its sitter's spot is (as the park benches)
// Task 133i: the two behind a counter stand side by side, this far between their middles. In a
// 0.25 m spread (the old post) the sunflower put them 0.32 m apart: shoulders inside each other.
// A body is about 0.45 m across the shoulders; 0.85 m leaves a hand's width between their elbows.
constexpr float kStaffApart = 0.85f;

// A chair facing `turn` and the seat on it.
void chair(Interior& r, const char* model, glm::vec2 at, float turn) {
    r.pieces.push_back({ model, at, turn, 0.0f });
    const float a = glm::radians(turn);
    r.spots.push_back({ Use::Seat, at + glm::vec2(std::sin(a), std::cos(a)) * kSeatForward, turn, 0.0f, CrowdAction::Sit, 0.0f, 1, 0.0f });
}

// A couch facing `turn`, three seats along it.
void couch(Interior& r, glm::vec2 at, float turn) {
    r.pieces.push_back({ "SM_Prop_Couch_01", at, turn, 0.0f });
    const float a = glm::radians(turn);
    const glm::vec2 fwd(std::sin(a), std::cos(a)), side(fwd.y, -fwd.x);
    for (float s : { -0.55f, 0.0f, 0.55f }) r.spots.push_back({ Use::Seat, at + side * s + fwd * kSeatForward, turn, 0.0f, CrowdAction::Sit, 0.0f, 1, 0.0f });
}

void bed(Interior& r, const char* model, glm::vec2 at, float turn, float top, std::initializer_list<float> sides) {
    r.pieces.push_back({ model, at, turn, 0.0f });
    const float a = glm::radians(turn);
    const glm::vec2 fwd(std::sin(a), std::cos(a)), side(fwd.y, -fwd.x);
    // The sleeper's middle a little towards the foot: the pillow end has the headboard.
    for (float s : sides) r.spots.push_back({ Use::Bed, at + side * s + fwd * 0.1f, turn, top, CrowdAction::Sleep, 0.0f, 1, 0.0f });
}

} // namespace

Interior cottageInterior() {
    // 7.24 x 4.74 m inside (x -3.62..3.62, z -2.37..2.37), the doorway in the middle of the front
    // (x -1.25..1.25 at z 2.37) and windows either side of it and round the back: the beds on the
    // left, the kitchen along the back on the right, the couch and the table between, the way to the
    // door kept clear.
    Interior r;
    bed(r, "SM_Prop_Bed_Double_01", { -2.55f, -1.15f }, 0.0f, kDoubleBedTop, { -0.45f, 0.45f });
    bed(r, "SM_Prop_Bed_Single_01", { -0.95f, -1.25f }, 0.0f, kSingleBedTop, { 0.0f });
    r.pieces.push_back({ "SM_Prop_Wardrobe_01", { -3.05f, 1.55f }, 90.0f, 0.0f });
    r.pieces.push_back({ "SM_Prop_Kitchen_Counter_02", { 1.0f, -1.95f }, 0.0f, 0.0f });
    r.pieces.push_back({ "SM_Prop_Kitchen_Counter_02", { 2.0f, -1.95f }, 0.0f, 0.0f });
    r.pieces.push_back({ "SM_Prop_Kitchen_Fridge_01", { 2.95f, -1.95f }, 0.0f, 0.0f });
    r.pieces.push_back({ "SM_Prop_Rug_01", { 2.3f, 0.9f }, 0.0f, 0.0f });
    couch(r, { 2.3f, 1.55f }, 180.0f);
    r.pieces.push_back({ "SM_Prop_DiningTable_01", { 1.6f, -0.55f }, 90.0f, 0.0f });
    chair(r, "SM_Prop_DiningChair_01", { 0.75f, -0.55f }, 90.0f);
    chair(r, "SM_Prop_DiningChair_01", { 2.45f, -0.55f }, -90.0f);
    return r;
}

Interior shopInterior(khy::LifePlaceKind kind, glm::vec2 half) {
    // The room's inside, x -half.x..half.x, z -half.y..half.y, the shop window and its door at the front
    // (+z): the counter across the back (0.62 m deep), its staff between it and the back wall, the
    // customers in front; every spot's spread (where people stand round it) inside the walls too.
    // Task 156i: laid out from the room's own back and side walls. 133i's fixed places were for a
    // 4.74 m square; in a deeper shop (7.24 m) the staff stood 1.7 m out from the back wall with an
    // empty dark floor behind them ("a wall missing behind them", Kees 2026-11-15), and in a narrow one
    // (a stair core took a column) the shelves stood in the side walls.
    Interior r;
    const float back = -half.y;
    const float staffZ = back + 0.42f, counterZ = back + 1.17f;
    const bool shelves = half.x >= 1.75f;        // room for a shelf along each side wall and the aisle between
    const float shelfX = half.x - 0.47f;         // a shelf 0.5 m deep, its back against the side wall
    const float shelfZ = std::min(0.3f, half.y - 0.9f);
    // The customers in front of the counter, kept off the shop window in a shallow shop (a corner lot
    // whose stair core took a column: 2.24 m deep).
    const float tillZ = std::min(counterZ + 0.85f, half.y - 0.55f);
    const float queueZ = std::min(counterZ + 1.1f, half.y - 0.75f);
    const bool tables = counterZ + 1.75f + 0.55f <= half.y;
    switch (kind) {
    case khy::LifePlaceKind::Cafe:
    {
        // The counter off to one side for the drinks fridge beside it; in a narrow cafe in the middle.
        const bool fridge = half.x >= 1.6f;
        const float counterX = fridge ? -0.6f : 0.0f;
        r.pieces.push_back({ "SM_Prop_ShopCounter_01", { counterX, counterZ }, 0.0f, 0.0f });
        if (fridge) r.pieces.push_back({ "SM_Prop_FridgeDrinks_01", { std::min(1.65f, half.x - 0.72f), back + 0.42f }, 0.0f, 0.0f });
        r.spots.push_back({ Use::Post, { counterX, staffZ }, 0.0f, 0.0f, CrowdAction::Idle, 0.0f, 2, kStaffApart });
    }
        for (float x : { -1.05f, 1.05f }) {
            if (!tables || std::fabs(x) + 1.0f > half.x) continue; // its two chairs either side must fit
            r.pieces.push_back({ "POLYGON_Coffee_Shop/SM_Prop_Table_01", { x, counterZ + 1.75f }, 0.0f, 0.0f });
            chair(r, "POLYGON_Coffee_Shop/SM_Prop_Chair_01", { x - 0.7f, counterZ + 1.75f }, 90.0f);
            chair(r, "POLYGON_Coffee_Shop/SM_Prop_Chair_01", { x + 0.7f, counterZ + 1.75f }, -90.0f);
        }
        break;
    case khy::LifePlaceKind::Bakery:
        r.pieces.push_back({ "SM_Prop_ShopCounter_01", { 0.0f, counterZ }, 0.0f, 0.0f });
        r.pieces.push_back({ "SM_Prop_Cake_01", { -0.8f, counterZ }, 0.0f, 0.97f });
        r.pieces.push_back({ "SM_Prop_BreadBin_01", { 0.8f, counterZ }, 0.0f, 0.97f });
        r.spots.push_back({ Use::Post, { 0.0f, staffZ }, 0.0f, 0.0f, CrowdAction::Idle, 0.0f, 2, kStaffApart });
        r.spots.push_back({ Use::Seat, { 0.0f, queueZ }, 180.0f, 0.0f, CrowdAction::Idle, 0.6f, 3, 0.0f }); // the queue
        break;
    case khy::LifePlaceKind::Shop:
    case khy::LifePlaceKind::CornerShop:
        if (shelves) {
            r.pieces.push_back({ "SM_Prop_ShopShelf_01", { -shelfX, shelfZ }, 90.0f, 0.0f });
            r.pieces.push_back({ "SM_Prop_ShopShelf_01", { shelfX, shelfZ }, -90.0f, 0.0f });
        }
        r.pieces.push_back({ "SM_Prop_ShopCounter_01", { 0.0f, counterZ }, 0.0f, 0.0f });
        r.spots.push_back({ Use::Post, { 0.0f, staffZ }, 0.0f, 0.0f, CrowdAction::Idle, 0.0f, 2, kStaffApart });
        if (shelves) {
            r.spots.push_back({ Use::Seat, { -shelfX + 0.7f, shelfZ }, -90.0f, 0.0f, CrowdAction::Idle, 0.4f, 2, 0.0f }); // at the shelves
            r.spots.push_back({ Use::Seat, { shelfX - 0.7f, shelfZ }, 90.0f, 0.0f, CrowdAction::Idle, 0.4f, 2, 0.0f });
        }
        r.spots.push_back({ Use::Seat, { 0.0f, tillZ }, 180.0f, 0.0f, CrowdAction::Idle, 0.4f, 2, 0.0f }); // at the till
        break;
    case khy::LifePlaceKind::Office:
        // Task 156i: an office building's lobby (the office district): POLYGON Office's desk as the
        // reception across the back, its receptionist behind it, visitors waiting in front.
        r.pieces.push_back({ "POLYGON_Office/SM_Prop_Desk_02", { 0.0f, counterZ }, 0.0f, 0.0f });
        r.pieces.push_back({ "POLYGON_Office/SM_Prop_Sign_Receptionist_01", { 0.0f, counterZ }, 0.0f, 0.76f });
        r.spots.push_back({ Use::Post, { 0.0f, staffZ }, 0.0f, 0.0f, CrowdAction::Idle, 0.0f, 1, kStaffApart });
        r.spots.push_back({ Use::Seat, { 0.0f, tillZ }, 180.0f, 0.0f, CrowdAction::Idle, 0.4f, 2, 0.0f }); // at the desk
        break;
    default: break;
    }
    return r;
}

Interior flatInterior(uint32_t look) {
    // 4.74 m square, the windows at the front: a living room seen from the street.
    Interior r;
    r.pieces.push_back({ look % 2 == 0 ? "SM_Prop_Rug_01" : "SM_Prop_Rug_02", { 0.0f, 0.2f }, 0.0f, 0.0f });
    r.pieces.push_back({ "SM_Prop_Couch_01", { look % 3 == 0 ? -0.6f : 0.6f, -1.6f }, 0.0f, 0.0f });
    r.pieces.push_back({ "SM_Prop_Table_Round_01", { 1.25f, 1.05f }, 0.0f, 0.0f });
    r.pieces.push_back({ "POLYGON_Coffee_Shop/SM_Prop_Chair_01", { 0.55f, 1.05f }, 90.0f, 0.0f });
    r.pieces.push_back({ "POLYGON_Coffee_Shop/SM_Prop_Chair_01", { 1.95f, 1.05f }, -90.0f, 0.0f });
    if (look % 4 != 3) r.pieces.push_back({ "SM_Prop_Shelf_Wall_01", { -2.05f, -0.2f }, 90.0f, 1.2f });
    return r;
}

glm::vec3 roomToWorld(const glm::vec3& mid, float yaw, glm::vec2 at, float up) {
    const float a = glm::radians(yaw), c = std::cos(a), s = std::sin(a);
    // As glm::rotate about +y: the room's +z goes to (sin yaw, cos yaw).
    return mid + glm::vec3(at.x * c + at.y * s, up, -at.x * s + at.y * c);
}

khy::CrowdSpot roomCrowdSpot(const RoomSpot& s, const glm::vec3& mid, float yaw) {
    khy::CrowdSpot c;
    c.pos = roomToWorld(mid, yaw, s.at, s.height);
    c.yaw = glm::radians(yaw + s.turn);
    c.action = s.action;
    c.spread = s.spread;
    c.capacity = s.capacity;
    c.row = s.row;
    c.minStay = c.maxStay = 1.0f; // claimed spots are kept until released
    c.staffOnly = true;
    c.inside = true;
    return c;
}

} // namespace khy_crowd
