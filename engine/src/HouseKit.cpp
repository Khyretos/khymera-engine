#include "khy/HouseKit.h"

#include "khy/Isolation.h"
#include "khy/JsonRead.h"
#include "khy/Random.h"

#include <nlohmann/json.hpp>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <utility>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

// G433: see khy/HouseKit.h and docs/HOUSE_KIT.md. Templates per type in each home's own frame (x from its party wall,
// z from its front), sized from the seed; walls come from where rooms meet; the livable check is khy::walkreach.

namespace khy::housekit {

namespace {

constexpr float kEps = 1e-4f;

// Build-ups, outside (or top) first: material, m. [theory: common Dutch practice, docs/HOUSE_KIT.md]
const std::vector<std::pair<std::string, float>> kOuter = { { "brick", 0.10f }, { "insulation", 0.12f }, { "calcium_silicate", 0.10f }, { "plaster", 0.01f } };
const std::vector<std::pair<std::string, float>> kParty = { { "plaster", 0.01f }, { "calcium_silicate", 0.12f }, { "insulation", 0.06f }, { "calcium_silicate", 0.12f }, { "plaster", 0.01f } };
const std::vector<std::pair<std::string, float>> kInner = { { "plaster", 0.01f }, { "gypsum_block", 0.07f }, { "plaster", 0.01f } };
const std::vector<std::pair<std::string, float>> kRail = { { "timber", 0.05f } };
const std::vector<std::pair<std::string, float>> kFence = { { "timber", 0.04f } };
const std::vector<std::pair<std::string, float>> kHedge = { { "hedge", 0.6f } };
const std::vector<std::pair<std::string, float>> kShed = { { "timber", 0.05f } };
// A garage: brick outside, a block leaf inside, no cavity (not heated).
const std::vector<std::pair<std::string, float>> kGarage = { { "brick", 0.10f }, { "calcium_silicate", 0.10f } };
constexpr float kGarageHeight = 2.6f; // m, a garage's walls (a car and a person under its roof)
const std::vector<std::pair<std::string, float>> kFloor = { { "screed", 0.05f }, { "concrete", 0.20f } };
const std::vector<std::pair<std::string, float>> kRoof = { { "roof_tile", 0.03f }, { "timber", 0.03f }, { "insulation", 0.10f }, { "timber", 0.03f } };
// A flat roof, from the top: the bitumen, insulation, the concrete deck (as thick as a floor's build-up: it sits on the walls).
const std::vector<std::pair<std::string, float>> kFlatRoof = { { "bitumen", 0.01f }, { "insulation", 0.12f }, { "concrete", 0.25f } };
constexpr float kParapet = 0.5f; // m, the parapet over a flat roof's top

float total(const std::vector<std::pair<std::string, float>>& layers) {
    float t = 0.0f;
    for (const auto& l : layers) t += l.second;
    return t;
}

const std::vector<std::pair<std::string, float>>& layersOf(Wall::Kind kind, Type type) {
    switch (kind) {
    case Wall::Kind::Outer: return kOuter;
    case Wall::Kind::Party: return kParty;
    case Wall::Kind::Inner: return kInner;
    case Wall::Kind::Rail: return kRail;
    case Wall::Kind::Fence: return type == Type::Villa ? kHedge : kFence;
    case Wall::Kind::Shed: return kShed;
    case Wall::Kind::Garage: return kGarage;
    }
    return kInner;
}

const char* wallKindName(Wall::Kind kind) {
    switch (kind) {
    case Wall::Kind::Outer: return "outer";
    case Wall::Kind::Party: return "party";
    case Wall::Kind::Inner: return "inner";
    case Wall::Kind::Rail: return "rail";
    case Wall::Kind::Fence: return "fence";
    case Wall::Kind::Shed: return "shed";
    case Wall::Kind::Garage: return "garage";
    }
    return "inner";
}

Rect rectOf(float x0, float z0, float x1, float z1) { return { { std::min(x0, x1), std::min(z0, z1) }, { std::max(x0, x1), std::max(z0, z1) } }; }

Rect inset(const Rect& r, float d) {
    Rect o{ r.min + glm::vec2(d), r.max - glm::vec2(d) };
    if (o.max.x < o.min.x) o.min.x = o.max.x = 0.5f * (r.min.x + r.max.x);
    if (o.max.y < o.min.y) o.min.y = o.max.y = 0.5f * (r.min.y + r.max.y);
    return o;
}

bool overlaps(const Rect& a, const Rect& b, float e = kEps) {
    return a.min.x < b.max.x - e && b.min.x < a.max.x - e && a.min.y < b.max.y - e && b.min.y < a.max.y - e;
}

// --- A home's template, in its own frame: x from the party wall (or the left), z from the front -------------------

struct LRoom {
    std::string name, kind;
    int storey = 0;
    std::vector<Rect> rects;
};
struct LDoor {
    int storey = 0;
    glm::vec2 at{ 0.0f }; // the doorway's middle, on a room edge
    bool alongX = true;   // the wall it is in runs along x (an edge of constant z)
    float width = 0.8f;
    Opening::Kind kind = Opening::Kind::Door;
};
struct LFix {
    std::string room, kind;
    int storey = 0;
    char side = 'b';     // the wall it stands against: l (x min), r (x max), f (z min, the front), b (z max)
    float along = 0.5f;  // where along that wall, 0..1 of the room's free length (from x min or z min)
    glm::vec2 size{ 0.6f, 0.6f }; // along the wall, out from it
    float height = 0.9f;
    walkreach::Side use = walkreach::Side::Front;
    int rect = 0;
};
struct LStair {
    Rect rect;
    glm::vec2 bottom{ 0.0f }, top{ 0.0f };
    int storey = 0; // the storey it goes up from
};
struct Template {
    float w = 5.4f, d = 9.0f;
    int storeys = 2;
    bool attic = false; // an attic storey (index storeys) under the roof
    std::vector<LRoom> rooms;
    std::vector<LDoor> doors;
    std::vector<LFix> fixtures;
    std::vector<LStair> stairs;
    // Room pairs open to each other (no wall): an open kitchen.
    std::vector<std::pair<std::string, std::string>> open;
};

// The rijtjeshuis and, wider, the twee-onder-een-kap home: hall with the stairs along the party wall and the toilet at
// the front, the living room through to an open kitchen at the back; three bedrooms and a bathroom off the landing.
// `attic`: a fixed stair over the main one, in the same direction, goes on up to an attic room under the roof (as Dutch
// row houses have it); its foot is reached from the landing along a corridor beside the stairwell, taken off bedroom 1.
Template rowLike(float W, float D, float H, bool semi, bool attic) {
    Template t;
    t.w = W;
    t.d = D;
    t.attic = attic;
    const float stairW = semi ? 1.0f : 0.95f;
    const float hallW = stairW + (semi ? 1.15f : 1.0f);
    const int risers = std::max(12, static_cast<int>(std::lround(H / 0.19f)));
    const float run = static_cast<float>(risers - 1) * 0.23f; // goings
    const float s0 = 1.2f;                                    // the stairs' foot: from the front, past the door
    const float s1 = s0 + run;                                // its top
    const float wcD = 1.45f; // the toilet faces its door with a walker's width between
    const float kitchenD = semi ? 3.4f : 2.9f;
    const float kz = D - kitchenD;
    // Ground floor.
    t.rooms.push_back({ "hall", "hall", 0, { rectOf(0, 0, hallW, s0), rectOf(stairW, s0, hallW, s1 - wcD) } });
    t.rooms.push_back({ "stair", "stair", 0, { rectOf(0, s0, stairW, s1) } });
    t.rooms.push_back({ "wc", "wc", 0, { rectOf(stairW, s1 - wcD, hallW, s1) } });
    t.rooms.push_back({ "living", "living", 0, { rectOf(hallW, 0, W, s1), rectOf(0, s1, W, kz) } });
    const float utilW = semi ? 2.0f : 0.0f;
    if (semi) {
        t.rooms.push_back({ "kitchen", "kitchen", 0, { rectOf(0, kz, W - utilW, D) } });
        t.rooms.push_back({ "utility", "utility", 0, { rectOf(W - utilW, kz, W, D) } });
    } else {
        t.rooms.push_back({ "kitchen", "kitchen", 0, { rectOf(0, kz, W, D) } });
    }
    t.open.push_back({ "living", "kitchen" });
    t.stairs.push_back({ rectOf(0, s0, stairW, s1), { stairW * 0.5f, s0 }, { stairW * 0.5f, s1 } });
    t.doors.push_back({ 0, { hallW * 0.5f, 0.0f }, true, 0.93f, Opening::Kind::OuterDoor });           // the front door
    t.doors.push_back({ 0, { hallW, std::max(s0 + 0.5f, s1 - wcD - 0.55f) }, false, 0.83f, Opening::Kind::Door }); // hall -> living
    t.doors.push_back({ 0, { 0.5f * (stairW + hallW), s1 - wcD }, true, 0.73f, Opening::Kind::Door });  // hall -> wc
    t.doors.push_back({ 0, { (semi ? W - utilW - 1.3f : W - 1.3f), D }, true, 0.93f, Opening::Kind::OuterDoor }); // back door
    if (semi) {
        t.doors.push_back({ 0, { W - utilW, kz + 0.8f }, false, 0.83f, Opening::Kind::Door });         // kitchen -> utility
        t.doors.push_back({ 0, { W, D - 0.8f }, false, 0.93f, Opening::Kind::OuterDoor });            // utility -> drive
    }
    // Upper floor.
    const float bathW = semi ? 2.4f : 1.6f;
    const float landW = W - bathW;
    const float landD = 1.8f;
    const float bz = s1 + landD;
    t.rooms.push_back({ "stair", "stair", 1, { rectOf(0, s0, stairW, s1) } });
    const float corridor = 0.9f; // to the attic stair's foot, at the front of the stairwell
    if (attic) {
        t.rooms.push_back({ "bedroom1", "bedroom", 1, { rectOf(stairW + corridor, 0, W, s1) } });
        t.rooms.push_back({ "landing", "landing", 1, { rectOf(0, s1, landW, bz), rectOf(stairW, 0, stairW + corridor, s1), rectOf(0, 0, stairW, s0) } });
    } else {
        t.rooms.push_back({ "bedroom1", "bedroom", 1, { rectOf(stairW, 0, W, s1), rectOf(0, 0, stairW, s0) } });
        t.rooms.push_back({ "landing", "landing", 1, { rectOf(0, s1, landW, bz) } });
    }
    t.rooms.push_back({ "bath", "bath", 1, { rectOf(landW, s1, W, bz) } });
    const float split = std::min(W * 0.5f, landW - 0.95f); // leaves bedroom 3 a doorway off the landing
    t.rooms.push_back({ "bedroom2", "bedroom", 1, { rectOf(0, bz, split, D) } });
    t.rooms.push_back({ "bedroom3", "bedroom", 1, { rectOf(split, bz, W, D) } });
    t.doors.push_back({ 1, { stairW + (attic ? corridor : 0.0f) + 0.55f, s1 }, true, 0.78f, Opening::Kind::Door }); // landing -> bedroom 1
    t.doors.push_back({ 1, { landW, s1 + 0.45f }, false, 0.73f, Opening::Kind::Door });                // landing -> bath
    t.doors.push_back({ 1, { std::max(0.6f, split - 0.75f), bz }, true, 0.78f, Opening::Kind::Door }); // landing -> bedroom 2
    t.doors.push_back({ 1, { 0.5f * (split + landW), bz }, true, std::min(0.8f, landW - split - 0.15f), Opening::Kind::Door }); // -> bedroom 3
    // Fixtures (what a person uses: the livable rule's spots).
    t.fixtures.push_back({ "kitchen", "fridge", 0, 'l', 0.05f, { 0.65f, 0.65f }, 1.8f });
    t.fixtures.push_back({ "kitchen", "cooker", 0, 'l', 0.45f, { 0.6f, 0.6f }, 0.9f });
    t.fixtures.push_back({ "kitchen", "sink", 0, 'l', 0.9f, { 0.8f, 0.6f }, 0.9f });
    t.fixtures.push_back({ "wc", "wc", 0, 'b', 0.5f, { 0.4f, 0.65f }, 0.8f });
    t.fixtures.push_back({ "living", "sofa", 0, 'r', 0.4f, { 2.0f, 0.9f }, 0.8f });
    t.fixtures.push_back({ "bedroom1", "bed", 1, 'r', 0.5f, { semi ? 1.8f : 1.6f, 2.05f }, 0.5f, walkreach::Side::Long });
    t.fixtures.push_back({ "bedroom2", "bed", 1, 'b', 0.0f, { 2.05f, 0.95f }, 0.5f, walkreach::Side::Long });
    t.fixtures.push_back({ "bedroom3", "bed", 1, 'b', 1.0f, { 2.05f, 0.95f }, 0.5f, walkreach::Side::Long });
    t.fixtures.push_back({ "bath", "shower", 1, 'b', 0.0f, { 0.8f, 0.8f }, 2.0f }); // by the door: its front is the way in
    t.fixtures.push_back({ "bath", "sink", 1, 'r', 0.0f, { 0.6f, 0.45f }, 0.9f });
    if (semi) {
        t.fixtures.push_back({ "bath", "bath", 1, 'b', 1.0f, { 1.0f, 0.75f }, 0.6f });
        t.fixtures.push_back({ "utility", "washer", 0, 'r', 0.5f, { 0.6f, 0.6f }, 0.85f });
    }
    if (attic) {
        // The attic: one room under the slopes round the stairwell, its bed along the gable (or party) wall, where the
        // ceiling is highest; the stair up from storey 1 in the same column as the main one.
        t.rooms.push_back({ "stair", "stair", 2, { rectOf(0, s0, stairW, s1) } });
        t.rooms.push_back({ "attic", "attic", 2, { rectOf(stairW, 0, W, D), rectOf(0, 0, stairW, s0), rectOf(0, s1, stairW, D) } });
        t.stairs.push_back({ rectOf(0, s0, stairW, s1), { stairW * 0.5f, s0 }, { stairW * 0.5f, s1 }, 1 });
        t.fixtures.push_back({ "attic", "bed", 2, 'r', 0.5f, { 2.05f, 1.4f }, 0.5f, walkreach::Side::Long });
    }
    return t;
}

// The villa: a hall in the middle of the front with the stairs, a study and the toilet on one side, the living room on
// the other; kitchen, utility and dining room behind, open to each other. Upstairs a gallery and landing, the main
// bedroom with its own bathroom, three bedrooms and the bathroom.
Template villa(float W, float D, float H) {
    Template t;
    t.w = W;
    t.d = D;
    const float k = W / 13.0f, m = D / 11.0f; // scaled from the 13 x 11 m plan
    const int risers = std::max(12, static_cast<int>(std::lround(H / 0.19f)));
    const float run = static_cast<float>(risers - 1) * 0.23f;
    const float hx0 = 4.8f * k, hx1 = 8.2f * k, sx0 = hx1 - 1.0f, hd = std::max(4.6f * m, 1.0f + run + 0.4f);
    const float s0 = 1.0f, s1 = s0 + run;
    const float wcx = hx0 - 1.6f, wcz = hd - 1.4f;
    const float kx = 5.0f * k, ux = 2.2f * k, uz = hd + 2.2f * m;
    // Ground floor.
    t.rooms.push_back({ "hall", "hall", 0, { rectOf(hx0, 0, sx0, hd), rectOf(sx0, 0, hx1, s0), rectOf(sx0, s1, hx1, hd) } });
    t.rooms.push_back({ "stair", "stair", 0, { rectOf(sx0, s0, hx1, s1) } });
    t.rooms.push_back({ "study", "study", 0, { rectOf(0, 0, hx0, wcz), rectOf(0, wcz, wcx, hd) } });
    t.rooms.push_back({ "wc", "wc", 0, { rectOf(wcx, wcz, hx0, hd) } });
    t.rooms.push_back({ "living", "living", 0, { rectOf(hx1, 0, W, D) } });
    t.rooms.push_back({ "utility", "utility", 0, { rectOf(0, hd, ux, uz) } });
    t.rooms.push_back({ "kitchen", "kitchen", 0, { rectOf(ux, hd, kx, uz), rectOf(0, uz, kx, D) } });
    t.rooms.push_back({ "dining", "dining", 0, { rectOf(kx, hd, hx1, D) } });
    t.open.push_back({ "kitchen", "dining" });
    t.open.push_back({ "dining", "living" });
    t.stairs.push_back({ rectOf(sx0, s0, hx1, s1), { 0.5f * (sx0 + hx1), s0 }, { 0.5f * (sx0 + hx1), s1 } });
    t.doors.push_back({ 0, { 0.5f * (hx0 + sx0), 0.0f }, true, 1.0f, Opening::Kind::OuterDoor });  // the front door
    t.doors.push_back({ 0, { hx0, 0.5f * wcz }, false, 0.83f, Opening::Kind::Door });              // hall -> study
    t.doors.push_back({ 0, { hx0, wcz + 0.7f }, false, 0.73f, Opening::Kind::Door });              // hall -> wc
    t.doors.push_back({ 0, { hx1, 0.5f * s0 + 0.05f }, false, 0.83f, Opening::Kind::Door });       // hall -> living (front)
    t.doors.push_back({ 0, { 0.5f * (hx0 + sx0), hd }, true, 1.2f, Opening::Kind::Door });        // hall -> dining
    t.doors.push_back({ 0, { ux, hd + 1.1f * m }, false, 0.83f, Opening::Kind::Door });            // kitchen -> utility
    t.doors.push_back({ 0, { 0.0f, hd + 1.1f * m }, false, 0.93f, Opening::Kind::OuterDoor });     // utility -> outside
    t.doors.push_back({ 0, { hx1 + 0.5f * (W - hx1), D }, true, 2.4f, Opening::Kind::OuterDoor }); // living -> terrace (sliding)
    t.doors.push_back({ 0, { kx - 0.6f, D }, true, 0.93f, Opening::Kind::OuterDoor });             // kitchen -> garden
    // Upper floor.
    const float ld = hd + 2.0f * m;  // the landing's back
    const float mz = 5.4f * m;       // the main bedroom's back
    const float ex = 10.4f * k, ez = 8.0f * m;
    const float b2z = std::min(5.0f * m, ld - 1.2f);
    t.rooms.push_back({ "stair", "stair", 1, { rectOf(sx0, s0, hx1, s1) } });
    t.rooms.push_back({ "landing", "landing", 1, { rectOf(hx0, 0, sx0, s1), rectOf(sx0, 0, hx1, s0), rectOf(hx0, s1, hx1, ld) } });
    t.rooms.push_back({ "bedroom1", "bedroom", 1, { rectOf(hx1, 0, W, mz) } });
    t.rooms.push_back({ "ensuite", "ensuite", 1, { rectOf(ex, mz, W, ez) } });
    t.rooms.push_back({ "bedroom4", "bedroom", 1, { rectOf(hx1, mz, ex, ez), rectOf(hx1, ez, W, D) } });
    t.rooms.push_back({ "bedroom2", "bedroom", 1, { rectOf(0, 0, hx0, b2z) } });
    t.rooms.push_back({ "bedroom3", "bedroom", 1, { rectOf(0, b2z, hx0, D) } });
    t.rooms.push_back({ "bath", "bath", 1, { rectOf(hx0, ld, hx1, D) } });
    t.doors.push_back({ 1, { hx1, 0.5f * (s1 + mz) }, false, 0.83f, Opening::Kind::Door });        // landing -> main bedroom
    t.doors.push_back({ 1, { 0.5f * (ex + W), mz }, true, 0.78f, Opening::Kind::Door });          // main bedroom -> ensuite
    t.doors.push_back({ 1, { hx1, 0.5f * (mz + ld) }, false, 0.78f, Opening::Kind::Door });        // landing -> bedroom 4
    t.doors.push_back({ 1, { hx0, 0.5f * b2z }, false, 0.83f, Opening::Kind::Door });              // landing -> bedroom 2
    t.doors.push_back({ 1, { hx0, 0.5f * (b2z + ld) }, false, 0.83f, Opening::Kind::Door });       // landing -> bedroom 3
    t.doors.push_back({ 1, { 0.5f * (hx0 + hx1), ld }, true, 0.83f, Opening::Kind::Door });       // landing -> bath
    // Fixtures.
    t.fixtures.push_back({ "kitchen", "cooker", 0, 'b', 0.1f, { 0.6f, 0.6f }, 0.9f, walkreach::Side::Front, 1 });
    t.fixtures.push_back({ "kitchen", "sink", 0, 'b', 0.45f, { 1.0f, 0.6f }, 0.9f, walkreach::Side::Front, 1 });
    t.fixtures.push_back({ "kitchen", "fridge", 0, 'l', 0.0f, { 0.7f, 0.65f }, 1.8f, walkreach::Side::Front, 1 });
    t.fixtures.push_back({ "wc", "wc", 0, 'l', 0.5f, { 0.4f, 0.65f }, 0.8f });
    t.fixtures.push_back({ "study", "desk", 0, 'f', 0.2f, { 1.6f, 0.7f }, 0.75f });
    t.fixtures.push_back({ "living", "sofa", 0, 'r', 0.3f, { 2.4f, 0.95f }, 0.8f });
    t.fixtures.push_back({ "utility", "washer", 0, 'f', 0.5f, { 0.6f, 0.6f }, 0.85f });
    t.fixtures.push_back({ "bedroom1", "bed", 1, 'r', 0.4f, { 1.8f, 2.1f }, 0.5f, walkreach::Side::Long });
    t.fixtures.push_back({ "ensuite", "shower", 1, 'b', 1.0f, { 0.9f, 0.9f }, 2.0f });
    t.fixtures.push_back({ "ensuite", "sink", 1, 'b', 0.0f, { 0.7f, 0.45f }, 0.9f });
    t.fixtures.push_back({ "bedroom2", "bed", 1, 'l', 0.5f, { 1.6f, 2.05f }, 0.5f, walkreach::Side::Long });
    t.fixtures.push_back({ "bedroom3", "bed", 1, 'l', 0.6f, { 1.6f, 2.05f }, 0.5f, walkreach::Side::Long });
    t.fixtures.push_back({ "bedroom4", "bed", 1, 'b', 0.5f, { 1.6f, 2.05f }, 0.5f, walkreach::Side::Long, 1 });
    t.fixtures.push_back({ "bath", "bath", 1, 'b', 1.0f, { 1.75f, 0.8f }, 0.6f });
    t.fixtures.push_back({ "bath", "sink", 1, 'b', 0.0f, { 0.8f, 0.45f }, 0.9f });
    t.fixtures.push_back({ "bath", "shower", 1, 'l', 0.15f, { 0.9f, 0.9f }, 2.0f });
    return t;
}

// --- Changes by hand (G484), made to the template (a home's own plan) -------------------------------------------------

constexpr float kMinRoomSide = 0.9f; // m: no rectangle of a room gets narrower than this by a moved wall
constexpr float kEditDoor = 0.83f;   // m: a doorway an edit adds

// A stretch of the boundary between two rooms of the template: the line (constant z when alongX, else constant x), its
// span along the line, and whether room a lies on the line's - side.
struct Shared {
    bool alongX = true;
    float c = 0.0f, s0 = 0.0f, s1 = 0.0f;
    bool aBelow = true;
};

int templateRoom(const Template& t, int storey, const std::string& name) {
    for (size_t i = 0; i < t.rooms.size(); ++i)
        if (t.rooms[i].storey == storey && t.rooms[i].name == name) return static_cast<int>(i);
    return -1;
}

std::vector<Shared> sharedEdges(const LRoom& a, const LRoom& b) {
    std::vector<Shared> out;
    for (const Rect& ra : a.rects)
        for (const Rect& rb : b.rects)
            for (int axis = 0; axis < 2; ++axis) {
                const bool alongX = axis == 0; // the line is one of constant z
                const float aLo = alongX ? ra.min.y : ra.min.x, aHi = alongX ? ra.max.y : ra.max.x;
                const float bLo = alongX ? rb.min.y : rb.min.x, bHi = alongX ? rb.max.y : rb.max.x;
                const float s0 = std::max(alongX ? ra.min.x : ra.min.y, alongX ? rb.min.x : rb.min.y);
                const float s1 = std::min(alongX ? ra.max.x : ra.max.y, alongX ? rb.max.x : rb.max.y);
                if (s1 - s0 < 0.05f) continue;
                if (std::abs(aHi - bLo) < kEps) out.push_back({ alongX, aHi, s0, s1, true });
                else if (std::abs(aLo - bHi) < kEps) out.push_back({ alongX, aLo, s0, s1, false });
            }
    return out;
}

const Shared* longest(const std::vector<Shared>& v) {
    const Shared* best = nullptr;
    for (const Shared& s : v)
        if (!best || s.s1 - s.s0 > best->s1 - best->s0) best = &s;
    return best;
}

// A doorway of the template lies in the line `s` (same storey, same direction, on it, within its span).
bool doorOn(const LDoor& d, int storey, const Shared& s, float lo, float hi) {
    if (d.storey != storey || d.alongX != s.alongX) return false;
    const float c = s.alongX ? d.at.y : d.at.x, along = s.alongX ? d.at.x : d.at.y;
    return std::abs(c - s.c) < kEps && along > lo - kEps && along < hi + kEps;
}

// Moves the wall line `s` of `storey` to s.c + delta: every rectangle (of any room) with an edge on that line and joined
// to the stretch along it moves that edge, and the doorways in the line go with it. Empty: done; else why not.
std::string moveWall(Template& t, int storey, const Shared& s, float delta) {
    struct Edge {
        int room = -1;
        size_t rect = 0;
        bool hiEdge = false; // the rect's max on the line (its min otherwise)
    };
    auto lo = [&](const Rect& r) { return s.alongX ? r.min.y : r.min.x; };
    auto hi = [&](const Rect& r) { return s.alongX ? r.max.y : r.max.x; };
    auto a0 = [&](const Rect& r) { return s.alongX ? r.min.x : r.min.y; };
    auto a1 = [&](const Rect& r) { return s.alongX ? r.max.x : r.max.y; };
    float span0 = s.s0, span1 = s.s1;
    std::vector<Edge> edges;
    std::vector<bool> taken;
    std::vector<std::pair<int, size_t>> all;
    for (size_t i = 0; i < t.rooms.size(); ++i)
        if (t.rooms[i].storey == storey)
            for (size_t k = 0; k < t.rooms[i].rects.size(); ++k) all.push_back({ static_cast<int>(i), k });
    taken.assign(all.size(), false);
    for (bool grew = true; grew;) { // the straight wall: every edge on the line joined (end to end) to the stretch
        grew = false;
        for (size_t n = 0; n < all.size(); ++n) {
            if (taken[n]) continue;
            const Rect& r = t.rooms[static_cast<size_t>(all[n].first)].rects[all[n].second];
            const bool onHi = std::abs(hi(r) - s.c) < kEps, onLo = std::abs(lo(r) - s.c) < kEps;
            if (!onHi && !onLo) continue;
            if (a1(r) < span0 + kEps || a0(r) > span1 - kEps) continue;
            taken[n] = true;
            edges.push_back({ all[n].first, all[n].second, onHi });
            span0 = std::min(span0, a0(r));
            span1 = std::max(span1, a1(r));
            grew = true;
        }
    }
    const float c1 = s.c + delta;
    for (const LStair& st : t.stairs)
        if ((st.storey == storey || st.storey + 1 == storey) && (std::abs(lo(st.rect) - s.c) < kEps || std::abs(hi(st.rect) - s.c) < kEps) &&
            a1(st.rect) > span0 + kEps && a0(st.rect) < span1 - kEps)
            return "it is the stairwell's wall (the stairs stay where they are)";
    for (const Edge& e : edges) {
        const LRoom& room = t.rooms[static_cast<size_t>(e.room)];
        if (room.kind == "stair") return "it is the stairwell's wall (the stairs stay where they are)";
        const Rect& r = room.rects[e.rect];
        const float side = e.hiEdge ? c1 - lo(r) : hi(r) - c1;
        if (side < kMinRoomSide) {
            char why[96];
            std::snprintf(why, sizeof why, " would be narrower than %.1f m", static_cast<double>(kMinRoomSide));
            return room.name + why;
        }
    }
    for (const Edge& e : edges) {
        Rect& r = t.rooms[static_cast<size_t>(e.room)].rects[e.rect];
        float& v = e.hiEdge ? (s.alongX ? r.max.y : r.max.x) : (s.alongX ? r.min.y : r.min.x);
        v = c1;
    }
    for (LDoor& d : t.doors) {
        if (doorOn(d, storey, s, span0, span1)) {
            (s.alongX ? d.at.y : d.at.x) = c1;
            continue;
        }
        // A doorway in a wall square to the line, ending on it: kept clear of the line's new place on its own side.
        if (d.storey != storey || d.alongX == s.alongX) continue;
        const float other = s.alongX ? d.at.x : d.at.y;
        if (other < span0 - kEps || other > span1 + kEps) continue;
        float& along = s.alongX ? d.at.y : d.at.x;
        const float sideOf = along - s.c, room = 0.5f * d.width + 0.1f;
        if (std::abs(sideOf) > std::abs(delta) + room + 1.0f) continue; // far from the line: not this wall's end
        if (sideOf > 0.0f && along < c1 + room) along = c1 + room;
        if (sideOf < 0.0f && along > c1 - room) along = c1 - room;
    }
    return {};
}

// Makes one edit to the template; empty when made, else why not.
std::string applyEdit(Template& t, const Edit& e) {
    const int ia = templateRoom(t, e.storey, e.a);
    if (ia < 0) return "no room " + e.a + " on storey " + std::to_string(e.storey);
    if (e.op == Edit::Op::Kind) {
        if (e.kind.empty()) return "no kind given";
        if (t.rooms[static_cast<size_t>(ia)].kind == "stair" || e.kind == "stair") return "a stairwell stays a stairwell";
        t.rooms[static_cast<size_t>(ia)].kind = e.kind;
        return {};
    }
    const int ib = templateRoom(t, e.storey, e.b);
    if (ib < 0) return "no room " + e.b + " on storey " + std::to_string(e.storey);
    const std::vector<Shared> shared = sharedEdges(t.rooms[static_cast<size_t>(ia)], t.rooms[static_cast<size_t>(ib)]);
    const Shared* s = longest(shared);
    if (!s) return e.a + " and " + e.b + " are not next to each other";
    auto isPair = [&](const std::pair<std::string, std::string>& p) { return (p.first == e.a && p.second == e.b) || (p.first == e.b && p.second == e.a); };
    switch (e.op) {
    case Edit::Op::Move: {
        if (std::abs(e.by) < 1e-3f) return "moved by 0";
        return moveWall(t, e.storey, *s, s->aBelow ? e.by : -e.by);
    }
    case Edit::Op::Open:
        if (std::any_of(t.open.begin(), t.open.end(), isPair)) return "already open";
        t.open.push_back({ e.a, e.b });
        return {};
    case Edit::Op::Close: {
        const size_t before = t.open.size();
        t.open.erase(std::remove_if(t.open.begin(), t.open.end(), isPair), t.open.end());
        return t.open.size() == before ? "there is a wall already" : std::string();
    }
    case Edit::Op::Door: {
        if (s->s1 - s->s0 < kEditDoor + 0.2f) return "the wall between them is too short for a door";
        for (const LDoor& d : t.doors)
            for (const Shared& x : shared)
                if (doorOn(d, e.storey, x, x.s0, x.s1)) return "there is a door already";
        const float mid = 0.5f * (s->s0 + s->s1);
        t.doors.push_back({ e.storey, s->alongX ? glm::vec2(mid, s->c) : glm::vec2(s->c, mid), s->alongX, kEditDoor, Opening::Kind::Door });
        return {};
    }
    case Edit::Op::NoDoor: {
        const size_t before = t.doors.size();
        t.doors.erase(std::remove_if(t.doors.begin(), t.doors.end(),
                                     [&](const LDoor& d) {
                                         for (const Shared& x : shared)
                                             if (d.kind == Opening::Kind::Door && doorOn(d, e.storey, x, x.s0, x.s1)) return true;
                                         return false;
                                     }),
                      t.doors.end());
        return t.doors.size() == before ? "no door between them" : std::string();
    }
    case Edit::Op::Kind: break;
    }
    return {};
}

// --- Into the world ---------------------------------------------------------------------------------------------------

struct Place {
    float offset = 0.0f; // x of the home's frame origin in the world
    bool mirror = false; // x runs the other way
    float w = 0.0f;
    glm::vec2 point(glm::vec2 p) const { return { mirror ? offset + (w - p.x) : offset + p.x, p.y }; }
    Rect rect(const Rect& r) const {
        const glm::vec2 a = point(r.min), b = point(r.max);
        return rectOf(a.x, a.y, b.x, b.y);
    }
    char side(char s) const { return mirror ? (s == 'l' ? 'r' : (s == 'r' ? 'l' : s)) : s; }
};

std::string unitTag(int unit) { return "u" + std::to_string(unit + 1); }

// One stretch of a wall line between two room states.
struct Seg {
    bool alongX = true; // runs along x (a line of constant z)
    float c = 0.0f;     // the line's z (alongX) or x
    float s0 = 0.0f, s1 = 0.0f;
    Wall::Kind kind = Wall::Kind::Inner;
    int storey = 0, unit = -1, outside = 0;
    int roomA = -1, roomB = -1; // the rooms on its - and + side
};

int roomAt(const std::vector<Room>& rooms, int storey, glm::vec2 p) {
    for (size_t i = 0; i < rooms.size(); ++i) {
        if (rooms[i].storey != storey) continue;
        for (const Rect& r : rooms[i].rects)
            if (p.x > r.min.x && p.x < r.max.x && p.y > r.min.y && p.y < r.max.y) return static_cast<int>(i);
    }
    return -1;
}

// Rooms a stairwell opens onto (a balustrade, not a wall, between them): an attic is one open room round its stairs.
bool circulation(const std::string& kind) { return kind == "hall" || kind == "landing" || kind == "attic"; }

bool habitable(const std::string& kind) {
    return kind == "living" || kind == "kitchen" || kind == "bedroom" || kind == "study" || kind == "dining" || kind == "bath" || kind == "wc" ||
           kind == "ensuite" || kind == "utility";
}

} // namespace

const char* typeName(Type type) {
    switch (type) {
    case Type::Row: return "row";
    case Type::Semi: return "semi";
    case Type::Villa: return "villa";
    }
    return "row";
}

const char* roofName(Roof roof) {
    switch (roof) {
    case Roof::Loft: return "loft";
    case Roof::Attic: return "attic";
    case Roof::Flat: return "flat";
    }
    return "loft";
}

bool roofFromName(const std::string& name, Roof* roof) {
    if (name == "loft") *roof = Roof::Loft;
    else if (name == "attic" || name == "zolder") *roof = Roof::Attic;
    else if (name == "flat") *roof = Roof::Flat;
    else return false;
    return true;
}

const char* garageName(Garage garage) {
    switch (garage) {
    case Garage::None: return "none";
    case Garage::Parking: return "parking";
    case Garage::Garage: return "garage";
    }
    return "none";
}

bool garageFromName(const std::string& name, Garage* garage) {
    if (name == "none" || name.empty()) *garage = Garage::None;
    else if (name == "parking" || name == "parkeerplaats") *garage = Garage::Parking;
    else if (name == "garage") *garage = Garage::Garage;
    else return false;
    return true;
}

const char* editOpName(Edit::Op op) {
    switch (op) {
    case Edit::Op::Move: return "move";
    case Edit::Op::Open: return "open";
    case Edit::Op::Close: return "close";
    case Edit::Op::Door: return "door";
    case Edit::Op::NoDoor: return "nodoor";
    case Edit::Op::Kind: return "kind";
    }
    return "move";
}

bool editOpFromName(const std::string& name, Edit::Op* op) {
    for (Edit::Op o : { Edit::Op::Move, Edit::Op::Open, Edit::Op::Close, Edit::Op::Door, Edit::Op::NoDoor, Edit::Op::Kind })
        if (name == editOpName(o)) {
            *op = o;
            return true;
        }
    return false;
}

bool typeFromName(const std::string& name, Type* type) {
    if (name == "row" || name == "rijtjeshuis") *type = Type::Row;
    else if (name == "semi" || name == "twee-onder-een-kap") *type = Type::Semi;
    else if (name == "villa") *type = Type::Villa;
    else return false;
    return true;
}

std::string paramsPath(const std::string& folder, const std::string& name) {
    // With '/' on every system (G521: Windows gave back-slashes): the same text in saved files, logs and tests,
    // and Windows opens it all the same.
    const std::filesystem::path p(name);
    if (p.extension() == ".json") return p.is_absolute() || folder.empty() ? name : (std::filesystem::path(folder) / p).generic_string();
    return (std::filesystem::path(folder) / "houses" / (name + ".house.json")).generic_string();
}

std::string paramsToJson(const Params& p) {
    nlohmann::ordered_json j;
    j["format"] = "khymera.house";
    j["version"] = 1;
    j["type"] = typeName(p.type);
    j["units"] = p.units;
    j["seed"] = p.seed;
    j["width"] = p.width;
    j["depth"] = p.depth;
    j["storeyHeight"] = p.storeyHeight;
    j["floorThick"] = p.floorThick;
    j["roofPitch"] = p.roofPitch;
    j["frontGarden"] = p.frontGarden;
    j["backGarden"] = p.backGarden;
    j["brandgang"] = p.brandgang;
    j["walkerRadius"] = p.walkerRadius;
    j["roof"] = roofName(p.roof);
    j["headroom"] = p.headroom;
    j["garage"] = garageName(p.garage);
    j["carLength"] = p.carLength;
    j["carWidth"] = p.carWidth;
    if (!p.edits.empty()) {
        nlohmann::ordered_json edits = nlohmann::ordered_json::array();
        for (const Edit& e : p.edits) {
            nlohmann::ordered_json x;
            x["op"] = editOpName(e.op);
            x["storey"] = e.storey;
            x["a"] = e.a;
            if (e.op == Edit::Op::Kind) x["kind"] = e.kind;
            else x["b"] = e.b;
            if (e.op == Edit::Op::Move) x["by"] = e.by;
            edits.push_back(std::move(x));
        }
        j["edits"] = std::move(edits);
    }
    return j.dump(2) + "\n";
}

bool paramsFromJson(const std::string& text, Params* out, std::string* why) try {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (why) *why = "not JSON";
        return false;
    }
    if (j.value("format", std::string()) != "khymera.house") {
        if (why) *why = "not a house file (format should be \"khymera.house\")";
        return false;
    }
    Params p;
    if (!typeFromName(j.value("type", std::string("row")), &p.type)) {
        if (why) *why = "type should be row, semi or villa";
        return false;
    }
    if (!roofFromName(j.value("roof", std::string("loft")), &p.roof)) {
        if (why) *why = "roof should be loft, attic or flat";
        return false;
    }
    if (!garageFromName(j.value("garage", std::string("none")), &p.garage)) {
        if (why) *why = "garage should be none, parking or garage";
        return false;
    }
    auto num = [&](const char* key, float fallback) {
        const auto it = j.find(key);
        return it != j.end() && it->is_number() ? it->get<float>() : fallback;
    };
    p.units = std::clamp(static_cast<int>(num("units", static_cast<float>(p.units))), 1, 12);
    p.seed = static_cast<uint32_t>(std::max(0.0f, num("seed", static_cast<float>(p.seed))));
    p.width = num("width", p.width);
    p.depth = num("depth", p.depth);
    p.storeyHeight = num("storeyHeight", p.storeyHeight);
    p.floorThick = num("floorThick", p.floorThick);
    p.roofPitch = num("roofPitch", p.roofPitch);
    p.frontGarden = num("frontGarden", p.frontGarden);
    p.backGarden = num("backGarden", p.backGarden);
    p.brandgang = num("brandgang", p.brandgang);
    p.walkerRadius = num("walkerRadius", p.walkerRadius);
    p.headroom = num("headroom", p.headroom);
    p.carLength = num("carLength", p.carLength);
    p.carWidth = num("carWidth", p.carWidth);
    for (float v : { p.width, p.depth, p.storeyHeight, p.floorThick, p.roofPitch, p.frontGarden, p.backGarden, p.brandgang, p.walkerRadius, p.headroom,
                     p.carLength, p.carWidth })
        if (!std::isfinite(v) || v < 0.0f || v > 100.0f) {
            if (why) *why = "sizes should be numbers from 0 to 100";
            return false;
        }
    if (const auto it = j.find("edits"); it != j.end()) {
        if (!it->is_array()) {
            if (why) *why = "edits should be a list";
            return false;
        }
        for (const nlohmann::json& x : *it) {
            Edit e;
            if (!x.is_object() || !editOpFromName(x.value("op", std::string()), &e.op)) {
                if (why) *why = "each edit needs op: move, open, close, door, nodoor or kind";
                return false;
            }
            e.storey = std::clamp(x.value("storey", 0), 0, 8);
            e.a = x.value("a", std::string());
            e.b = x.value("b", std::string());
            e.kind = x.value("kind", std::string());
            e.by = x.value("by", 0.0f);
            if (!std::isfinite(e.by) || std::abs(e.by) > 20.0f) {
                if (why) *why = "an edit's by should be a number from -20 to 20 (m)";
                return false;
            }
            p.edits.push_back(std::move(e));
        }
    }
    *out = std::move(p);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

bool saveParams(const Params& params, const std::string& path, std::string* why) {
    std::error_code ec;
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) khy::isolation::makeFolders(parent, ec);
    if (!khy::isolation::checkWrite(path, why)) return false;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
        if (why) *why = "can't write " + path;
        return false;
    }
    f << paramsToJson(params);
    return static_cast<bool>(f);
}

bool loadParams(const std::string& path, Params* params, std::string* why) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (why) *why = "no file " + path;
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    if (!paramsFromJson(ss.str(), params, why)) {
        if (why) *why = path + ": " + *why;
        return false;
    }
    return true;
}

float Room::area() const {
    float a = 0.0f;
    for (const Rect& r : rects) a += r.size().x * r.size().y;
    return a;
}

const Room* House::room(const std::string& id) const {
    for (const Room& r : rooms)
        if (r.id == id) return &r;
    return nullptr;
}

namespace {

// The roof's pitch in degrees: the params', else the type's (45 for row and semi, 35 for a villa).
float pitchOf(const Params& p) { return p.roofPitch > 0.0f ? p.roofPitch : (p.type == Type::Villa ? 35.0f : 45.0f); }

} // namespace

bool roomsAt(const House& h, int storey, glm::vec2 p, std::string* a, std::string* b) {
    const int ia = roomAt(h.rooms, storey, p);
    if (ia < 0) return false;
    const Room& ra = h.rooms[static_cast<size_t>(ia)];
    auto nameOf = [](const Room& r) { return r.id.substr(r.id.rfind('.') + 1); };
    // The nearest edge of the room's rect the point is in, and what is just across it.
    float best = 1e9f;
    glm::vec2 across = p;
    for (const Rect& r : ra.rects) {
        if (p.x < r.min.x || p.x > r.max.x || p.y < r.min.y || p.y > r.max.y) continue;
        const float d[4] = { p.x - r.min.x, r.max.x - p.x, p.y - r.min.y, r.max.y - p.y };
        const glm::vec2 to[4] = { { r.min.x - 0.15f, p.y }, { r.max.x + 0.15f, p.y }, { p.x, r.min.y - 0.15f }, { p.x, r.max.y + 0.15f } };
        for (int k = 0; k < 4; ++k) {
            const int ib = roomAt(h.rooms, storey, to[k]);
            if (ib == ia) continue; // an edge between two rects of the room itself
            if (d[k] < best) {
                best = d[k];
                across = to[k];
            }
        }
    }
    const int ib = roomAt(h.rooms, storey, across);
    *a = nameOf(ra);
    *b = ib >= 0 && ib != ia && h.rooms[static_cast<size_t>(ib)].unit == ra.unit ? nameOf(h.rooms[static_cast<size_t>(ib)]) : std::string();
    return true;
}

float roofClearance(const House& h, float z) {
    if (h.params.roof == Roof::Flat) return 0.0f;
    // The slopes' undersides pass through the top of the walls (and of the attic floor) over the eaves' wall lines
    // (buildPieces: each slope's line is its underside), rising at the pitch to the ridge over the middle.
    const float d = std::min(z - h.footprint.min.y, h.footprint.max.y - z);
    return std::max(0.0f, d) * std::tan(glm::radians(pitchOf(h.params)));
}

namespace {

// The walls of one storey: every room edge, cut where the rooms on its two sides change, then joined.
// An attic storey (index storeys) has no walls of its own outside or between homes: its roof's slopes and gables are them.
void wallsOf(House& h, int storey, const std::vector<std::pair<std::string, std::string>>& open, const std::vector<Stair>& stairs) {
    const bool atticStorey = storey >= h.storeys;
    std::vector<Seg> segs;
    for (int axis = 0; axis < 2; ++axis) {
        const bool alongX = axis == 0; // lines of constant z
        std::set<float> lines;
        for (const Room& r : h.rooms)
            if (r.storey == storey)
                for (const Rect& q : r.rects) {
                    lines.insert(alongX ? q.min.y : q.min.x);
                    lines.insert(alongX ? q.max.y : q.max.x);
                }
        for (float c : lines) {
            std::set<float> cuts;
            for (const Room& r : h.rooms)
                if (r.storey == storey)
                    for (const Rect& q : r.rects) {
                        const float lo = alongX ? q.min.y : q.min.x, hi = alongX ? q.max.y : q.max.x;
                        if (std::abs(lo - c) > kEps && std::abs(hi - c) > kEps) continue;
                        cuts.insert(alongX ? q.min.x : q.min.y);
                        cuts.insert(alongX ? q.max.x : q.max.y);
                    }
            std::vector<float> cs(cuts.begin(), cuts.end());
            for (size_t i = 0; i + 1 < cs.size(); ++i) {
                const float s0 = cs[i], s1 = cs[i + 1];
                if (s1 - s0 < 0.01f) continue;
                const float mid = 0.5f * (s0 + s1);
                const glm::vec2 pm = alongX ? glm::vec2(mid, c - 0.01f) : glm::vec2(c - 0.01f, mid);
                const glm::vec2 pp = alongX ? glm::vec2(mid, c + 0.01f) : glm::vec2(c + 0.01f, mid);
                const int a = roomAt(h.rooms, storey, pm), b = roomAt(h.rooms, storey, pp);
                if (a == b || (a < 0 && b < 0)) continue;
                Seg s;
                s.alongX = alongX;
                s.c = c;
                s.s0 = s0;
                s.s1 = s1;
                s.storey = storey;
                s.roomA = a;
                s.roomB = b;
                if (a < 0 || b < 0) {
                    if (atticStorey) continue;
                    s.kind = Wall::Kind::Outer;
                    s.unit = h.rooms[static_cast<size_t>(a < 0 ? b : a)].unit;
                    // outside: +1 = the + side of the line (z+ for a line along x, x+ for one along z) is outside.
                    s.outside = b < 0 ? 1 : -1;
                } else {
                    const Room& ra = h.rooms[static_cast<size_t>(a)];
                    const Room& rb = h.rooms[static_cast<size_t>(b)];
                    if (ra.unit != rb.unit) {
                        if (atticStorey) continue;
                        s.kind = Wall::Kind::Party;
                    } else {
                        s.unit = ra.unit;
                        bool isOpen = false;
                        for (const auto& [x, y] : open) {
                            const std::string na = ra.id.substr(ra.id.rfind('.') + 1), nb = rb.id.substr(rb.id.rfind('.') + 1);
                            if ((na == x && nb == y) || (na == y && nb == x)) isOpen = true;
                        }
                        if (isOpen) continue;
                        const bool stairA = ra.kind == "stair", stairB = rb.kind == "stair";
                        if (stairA || stairB) {
                            const Room& other = stairA ? rb : ra;
                            if (circulation(other.kind)) {
                                if (storey == 0) continue; // the flight's open side, in the hall
                                // Upstairs: the top end of the flight up to here is open onto the landing, and so is the
                                // foot of a flight going on up from here (an attic's); the rest has a balustrade.
                                bool topEnd = false;
                                for (const Stair& st : stairs) {
                                    if (st.unit != ra.unit) continue;
                                    const bool runsZ = std::abs(st.top.x - st.bottom.x) < kEps;
                                    for (const auto& [from, end] : { std::pair<int, glm::vec2>{ storey - 1, st.top }, std::pair<int, glm::vec2>{ storey, st.bottom } }) {
                                        if (st.fromStorey != from) continue;
                                        if (runsZ && alongX && std::abs(c - end.y) < 0.02f) topEnd = true;
                                        if (!runsZ && !alongX && std::abs(c - end.x) < 0.02f) topEnd = true;
                                    }
                                }
                                if (topEnd) continue;
                                s.kind = Wall::Kind::Rail;
                            }
                        }
                        if (s.kind != Wall::Kind::Rail) s.kind = Wall::Kind::Inner;
                    }
                }
                segs.push_back(s);
            }
        }
    }
    // Join stretches of one line with the same kind, unit and outside.
    std::sort(segs.begin(), segs.end(), [](const Seg& x, const Seg& y) {
        if (x.alongX != y.alongX) return x.alongX;
        if (std::abs(x.c - y.c) > kEps) return x.c < y.c;
        return x.s0 < y.s0;
    });
    const float H = h.params.storeyHeight;
    for (size_t i = 0; i < segs.size();) {
        Seg s = segs[i];
        size_t j = i + 1;
        while (j < segs.size() && segs[j].alongX == s.alongX && std::abs(segs[j].c - s.c) < kEps && std::abs(segs[j].s0 - s.s1) < kEps &&
               segs[j].kind == s.kind && segs[j].unit == s.unit && segs[j].outside == s.outside)
            s.s1 = segs[j++].s1;
        i = j;
        Wall w;
        w.kind = s.kind;
        w.storey = storey;
        w.unit = s.unit;
        w.a = s.alongX ? glm::vec2(s.s0, s.c) : glm::vec2(s.c, s.s0);
        w.b = s.alongX ? glm::vec2(s.s1, s.c) : glm::vec2(s.c, s.s1);
        w.y = static_cast<float>(storey) * H;
        w.height = H - h.params.floorThick;
        if (w.kind == Wall::Kind::Rail) w.height = 1.0f;
        // Under an attic's slopes a balustrade stops 5 cm under the roof where the roof is lower than it.
        if (atticStorey) w.height = std::max(0.1f, std::min(w.height, std::min(roofClearance(h, w.a.y), roofClearance(h, w.b.y)) - 0.05f));
        w.thickness = total(layersOf(w.kind, h.params.type));
        // a->b runs +x or +z. Its left normal (-dz, dx): for +x that is +z... (0, 1)? (-0, 1): +z; for +z it is (-1, 0): -x.
        if (w.kind == Wall::Kind::Outer) w.outside = s.alongX ? s.outside : -s.outside;
        w.id = std::string(wallKindName(w.kind)) + "-" + std::to_string(storey) + "-" + std::to_string(h.walls.size());
        h.walls.push_back(std::move(w));
    }
}

// The wall of `storey` whose centre line holds `p` (running along x or z); -1 when there is none.
int wallAt(const House& h, int storey, glm::vec2 p, bool alongX) {
    for (size_t i = 0; i < h.walls.size(); ++i) {
        const Wall& w = h.walls[i];
        if (w.storey != storey) continue;
        const bool wx = std::abs(w.a.y - w.b.y) < kEps;
        if (wx != alongX) continue;
        if (wx && std::abs(w.a.y - p.y) < 0.02f && p.x > std::min(w.a.x, w.b.x) - kEps && p.x < std::max(w.a.x, w.b.x) + kEps) return static_cast<int>(i);
        if (!wx && std::abs(w.a.x - p.x) < 0.02f && p.y > std::min(w.a.y, w.b.y) - kEps && p.y < std::max(w.a.y, w.b.y) + kEps) return static_cast<int>(i);
    }
    return -1;
}

void addOpening(Wall& w, glm::vec2 p, Opening o) {
    const glm::vec2 d = glm::normalize(w.b - w.a);
    o.at = glm::dot(p - w.a, d);
    const float L = w.length();
    const float half = 0.5f * o.width;
    o.at = std::clamp(o.at, half + 0.05f, std::max(half + 0.05f, L - half - 0.05f));
    for (const Opening& e : w.openings)
        if (std::abs(e.at - o.at) < 0.5f * (e.width + o.width) + 0.1f) return; // never two in one place
    w.openings.push_back(o);
}

// Windows in the outside walls of the rooms people live in, centred on each room's stretch of wall.
void windowsOf(House& h) {
    for (Wall& w : h.walls) {
        if (w.kind != Wall::Kind::Outer) continue;
        const bool wx = std::abs(w.a.y - w.b.y) < kEps;
        // End walls of a row (gable ends) keep few windows; a row's sides have none (the next row's gardens may be close).
        if (h.params.type == Type::Row && !wx) continue;
        const glm::vec2 d = glm::normalize(w.b - w.a);
        const float L = w.length();
        // Stretches by room: walk along the wall in 0.1 m steps, read the room inside.
        const glm::vec2 inward = (wx ? glm::vec2(0.0f, 1.0f) : glm::vec2(-1.0f, 0.0f)) * static_cast<float>(-w.outside) * 0.05f;
        float start = 0.0f;
        int cur = -2;
        auto close = [&](float end, int room) {
            if (room < 0) return;
            const Room& r = h.rooms[static_cast<size_t>(room)];
            if (!habitable(r.kind)) return;
            const float len = end - start;
            if (len < 1.1f) return;
            Opening o;
            o.kind = Opening::Kind::Window;
            const bool small = r.kind == "wc" || r.kind == "bath" || r.kind == "ensuite" || r.kind == "utility";
            o.width = std::min(len - 0.8f, small ? 0.6f : (r.kind == "living" || r.kind == "dining" ? 3.0f : 1.8f));
            if (o.width < 0.5f) return;
            o.sill = small ? 1.4f : (r.kind == "living" && w.storey == 0 ? 0.5f : 0.9f);
            o.top = std::min(w.height - 0.25f, 2.3f);
            if (o.top - o.sill < 0.4f) return;
            const float at = 0.5f * (start + end);
            // Clear of the doors already in this wall.
            for (const Opening& e : w.openings)
                if (std::abs(e.at - at) < 0.5f * (e.width + o.width) + 0.3f) return;
            o.at = at;
            w.openings.push_back(o);
        };
        // Added up, not i * 0.1: rooms often end exactly on a step, and there the last bit decides which room a step is
        // in. Counted the other way the same seed gave other windows in 3 of 4 houses.
        float s = 0.05f;
        while (s <= L) {
            const glm::vec2 p = w.a + d * s + inward;
            const int r = roomAt(h.rooms, w.storey, p);
            if (r != cur) {
                close(s - 0.05f, cur);
                start = s - 0.05f;
                cur = r;
            }
            s += 0.1f;
        }
        close(L, cur);
    }
}

void plotWall(House& h, Wall::Kind kind, glm::vec2 a, glm::vec2 b, float height, int unit, std::vector<Opening> openings = {}) {
    Wall w;
    w.kind = kind;
    w.a = a;
    w.b = b;
    if (w.b.x < w.a.x || w.b.y < w.a.y) std::swap(w.a, w.b);
    w.height = height;
    w.thickness = total(layersOf(kind, h.params.type));
    w.unit = unit;
    w.openings = std::move(openings);
    w.id = std::string(wallKindName(kind)) + "-p-" + std::to_string(h.walls.size());
    h.walls.push_back(std::move(w));
}

// A shed: four timber walls, a door in the side facing `doorSide` (f/b/l/r), the floor a plot area.
void shed(House& h, const Rect& r, char doorSide, int unit) {
    const float H = 2.2f;
    const glm::vec2 a = r.min, b = r.max;
    auto door = [&](char side, float len) {
        std::vector<Opening> o;
        if (side == doorSide) o.push_back({ Opening::Kind::OuterDoor, 0.5f * len, 0.9f, 0.0f, 2.0f });
        return o;
    };
    plotWall(h, Wall::Kind::Shed, { a.x, a.y }, { b.x, a.y }, H, unit, door('f', b.x - a.x));
    plotWall(h, Wall::Kind::Shed, { a.x, b.y }, { b.x, b.y }, H, unit, door('b', b.x - a.x));
    plotWall(h, Wall::Kind::Shed, { a.x, a.y }, { a.x, b.y }, H, unit, door('l', b.y - a.y));
    plotWall(h, Wall::Kind::Shed, { b.x, a.y }, { b.x, b.y }, H, unit, door('r', b.y - a.y));
    h.plotAreas.push_back({ unitTag(unit) + ".shed", "shed", unit, r });
}

// The room a car's doors need beside it, the walk past its nose to a garage's back door, the garage door's room each side
// of the car (m). [theory: Dutch practice, a single garage about 3 x 6 m inside, a parking bay 2.5 x 5 m]
constexpr float kCarDoorRoom = 0.5f, kGarageWalkBehind = 0.6f, kGarageDoorRoom = 0.2f, kGarageInFront = 0.4f;
constexpr float kGarageWidth = 3.4f, kGarageDepth = 6.8f; // m between its walls' centre lines
constexpr float kParkingWidth = 3.2f, kParkingDepth = 5.6f;

// A place for a car on `r`: a garage (its walls' centre lines on r; the garage door in the street side, -z, a door to
// the garden at the back) or a parking spot (r is its paving). The car stands in the middle, its nose to the street.
void bay(House& h, const Rect& r, bool covered, int unit) {
    const Params& p = h.params;
    Bay b;
    b.unit = unit;
    b.covered = covered;
    if (covered) {
        const float t = total(kGarage);
        b.id = unitTag(unit) + ".garage";
        b.rect = inset(r, 0.5f * t);
        b.doorWidth = std::min(r.size().x - 0.8f, p.carWidth + 2.0f * kGarageDoorRoom + 0.3f);
        const float W = r.size().x;
        plotWall(h, Wall::Kind::Garage, { r.min.x, r.min.y }, { r.max.x, r.min.y }, kGarageHeight, unit,
                 { { Opening::Kind::OuterDoor, 0.5f * W, b.doorWidth, 0.0f, 2.2f } });
        plotWall(h, Wall::Kind::Garage, { r.min.x, r.max.y }, { r.max.x, r.max.y }, kGarageHeight, unit,
                 { { Opening::Kind::OuterDoor, 0.5f * W, 0.9f, 0.0f, 2.1f } });
        plotWall(h, Wall::Kind::Garage, { r.min.x, r.min.y }, { r.min.x, r.max.y }, kGarageHeight, unit);
        plotWall(h, Wall::Kind::Garage, { r.max.x, r.min.y }, { r.max.x, r.max.y }, kGarageHeight, unit);
    } else {
        b.id = unitTag(unit) + ".parking";
        b.rect = r;
    }
    const float cx = 0.5f * (b.rect.min.x + b.rect.max.x), z0 = b.rect.min.y + (covered ? kGarageInFront : 0.1f);
    b.car = rectOf(cx - 0.5f * p.carWidth, z0, cx + 0.5f * p.carWidth, z0 + p.carLength);
    b.beside = 0.5f * (b.rect.size().x - p.carWidth);
    const float behind = b.rect.max.y - b.car.max.y;
    b.fits = b.beside >= kCarDoorRoom && behind >= (covered ? kGarageWalkBehind : 0.0f) && b.car.min.y >= b.rect.min.y &&
             (!covered || b.doorWidth >= p.carWidth + 2.0f * kGarageDoorRoom);
    h.plotAreas.push_back({ b.id, covered ? "garage" : "parking", unit, b.rect });
    h.bays.push_back(std::move(b));
}

void plotOf(House& h, const std::vector<Place>& places) {
    const Params& p = h.params;
    const float W = h.width, D = h.depth;
    const float fg = p.frontGarden > 0.0f ? p.frontGarden : (p.type == Type::Row ? 3.5f : (p.type == Type::Semi ? 6.0f : 8.0f));
    const float bg = p.backGarden > 0.0f ? p.backGarden : (p.type == Type::Row ? 10.0f : (p.type == Type::Semi ? 12.0f : 18.0f));
    const Rect& f = h.footprint;
    const float streetD = 4.0f;
    const float hw = 0.5f * total(kOuter); // half an outer wall: a garage stands against the face
    if (p.type == Type::Row) {
        const float b = std::max(0.0f, p.brandgang);
        const float back = D + bg;
        // The end houses' places for a car (G483): beside each end, the side path moved out past it; the end garden
        // widened to the garage's (or the spot's) far side behind it. One home: its left side only.
        const bool cars = p.garage != Garage::None && !places.empty();
        const bool covered = p.garage == Garage::Garage;
        const float out = covered ? kGarageWidth + 0.1f : kParkingWidth; // from the house's face to the garden's new edge
        const float L = cars ? f.min.x - hw - out : f.min.x;
        const float R = cars && places.size() > 1 ? f.max.x + hw + out : f.max.x;
        if (cars) {
            size_t left = 0, right = 0;
            for (size_t u = 0; u < h.unitRects.size(); ++u) {
                if (h.unitRects[u].min.x < h.unitRects[left].min.x) left = u;
                if (h.unitRects[u].max.x > h.unitRects[right].max.x) right = u;
            }
            auto place = [&](float x0, float x1, int unit) {
                const float z0 = D - (covered ? kGarageDepth : kParkingDepth);
                bay(h, rectOf(x0, z0, x1, D), covered, unit);
                h.plotAreas.push_back({ unitTag(unit) + ".drive", "drive", unit, rectOf(x0, -fg, x1, z0) });
                if (!covered) plotWall(h, Wall::Kind::Fence, { x0, D }, { x1, D }, 1.8f, -1); // the spot's back: the garden's fence
            };
            const float gin = covered ? hw + 0.1f : hw; // the garage's wall (centre) or the spot, from the house's wall line
            place(f.min.x - gin - (covered ? kGarageWidth : kParkingWidth), f.min.x - gin, static_cast<int>(left));
            if (places.size() > 1) place(f.max.x + gin, f.max.x + gin + (covered ? kGarageWidth : kParkingWidth), static_cast<int>(right));
        }
        h.plot = rectOf(L - b - 0.5f, -fg - streetD, R + b + 0.5f, back + b + 0.3f);
        for (size_t u = 0; u < places.size(); ++u) {
            const int unit = static_cast<int>(u);
            const Rect ur = h.unitRects[u];
            h.plotAreas.push_back({ unitTag(unit) + ".front_garden", "front_garden", unit, rectOf(ur.min.x, -fg, ur.max.x, 0) });
            const float gx0 = std::abs(ur.min.x - f.min.x) < kEps ? L : ur.min.x, gx1 = std::abs(ur.max.x - f.max.x) < kEps ? R : ur.max.x;
            h.plotAreas.push_back({ unitTag(unit) + ".garden", "garden", unit, rectOf(gx0, D, gx1, back) });
            // The shed at the garden's back on the party-wall side (the side of the home's x = 0), the gate on the other.
            const Place& pl = places[u];
            const glm::vec2 s0 = pl.point({ 0.25f, back - 2.25f }), s1 = pl.point({ 2.65f, back - 0.25f });
            shed(h, rectOf(s0.x, s0.y, s1.x, s1.y), 'f', unit);
            const glm::vec2 gate = pl.point({ W - 0.9f, back });
            (void)gate;
        }
        // Fences: between the gardens, at the row's ends, and at the back with a gate for each garden.
        for (size_t u = 1; u < places.size(); ++u) plotWall(h, Wall::Kind::Fence, { h.unitRects[u].min.x, D }, { h.unitRects[u].min.x, back }, 1.8f, -1);
        plotWall(h, Wall::Kind::Fence, { L, D }, { L, back }, 1.8f, -1);
        plotWall(h, Wall::Kind::Fence, { R, D }, { R, back }, 1.8f, -1);
        std::vector<Opening> gates;
        for (size_t u = 0; u < places.size(); ++u) {
            const glm::vec2 g = places[u].point({ W - 0.9f, back });
            gates.push_back({ Opening::Kind::Gate, g.x - L, 0.9f, 0.0f, 1.8f });
        }
        if (b > 0.0f) {
            plotWall(h, Wall::Kind::Fence, { L, back }, { R, back }, 1.8f, -1, gates);
            h.plotAreas.push_back({ "brandgang", "brandgang", -1, rectOf(L - b, back, R + b, back + b) });
            h.plotAreas.push_back({ "path-left", "path", -1, rectOf(L - b, -fg, L, back) });
            h.plotAreas.push_back({ "path-right", "path", -1, rectOf(R, -fg, R + b, back) });
            // The brandgang's far side: the next row's fence (a wall of the plot's edge).
            plotWall(h, Wall::Kind::Fence, { L - b, back + b }, { R + b, back + b }, 1.8f, -1);
        } else {
            plotWall(h, Wall::Kind::Fence, { L, back }, { R, back }, 1.8f, -1);
        }
    } else if (p.type == Type::Semi) {
        const float dw = 3.2f;
        const float back = D + bg;
        h.plot = rectOf(f.min.x - dw - 0.5f, -fg - streetD, f.max.x + dw + 0.5f, back + 0.3f);
        for (size_t u = 0; u < places.size(); ++u) {
            const int unit = static_cast<int>(u);
            const Place& pl = places[u];
            const Rect ur = h.unitRects[u];
            h.plotAreas.push_back({ unitTag(unit) + ".front_garden", "front_garden", unit, rectOf(ur.min.x, -fg, ur.max.x, 0) });
            const glm::vec2 d0 = pl.point({ W, -fg }), d1 = pl.point({ W + dw, D + 5.0f });
            h.plotAreas.push_back({ unitTag(unit) + ".drive", "drive", unit, rectOf(d0.x, d0.y, d1.x, d1.y) });
            const glm::vec2 s0 = pl.point({ W + 0.2f, D + 1.0f }), s1 = pl.point({ W + dw - 0.2f, D + 5.0f });
            shed(h, rectOf(s0.x, s0.y, s1.x, s1.y), 'f', unit);
            const glm::vec2 g0 = pl.point({ 0.0f, D }), g1 = pl.point({ W + dw, back });
            h.plotAreas.push_back({ unitTag(unit) + ".garden", "garden", unit, rectOf(g0.x, g0.y, g1.x, g1.y) });
            // The fence between drive and garden, with a gate by the house.
            const glm::vec2 fa = pl.point({ W, D }), fb = pl.point({ W, D + 5.0f });
            plotWall(h, Wall::Kind::Fence, fa, fb, 1.8f, unit, { { Opening::Kind::Gate, 0.6f, 0.9f, 0.0f, 1.8f } });
        }
        plotWall(h, Wall::Kind::Fence, { 0.0f, D }, { 0.0f, back }, 1.8f, -1);                       // between the gardens
        plotWall(h, Wall::Kind::Fence, { f.min.x - dw, back }, { f.max.x + dw, back }, 1.8f, -1);   // the back
        plotWall(h, Wall::Kind::Fence, { f.min.x - dw, D + 5.0f }, { f.min.x - dw, back }, 1.8f, -1); // the sides behind the sheds
        plotWall(h, Wall::Kind::Fence, { f.max.x + dw, D + 5.0f }, { f.max.x + dw, back }, 1.8f, -1);
    } else {
        const float pw = std::max(6.0f, 0.5f * (30.0f - W));
        const float back = D + bg;
        h.plot = rectOf(-pw - 0.6f, -fg - streetD, W + pw + 0.6f, back + 0.6f);
        h.plotAreas.push_back({ "u1.front_garden", "front_garden", 0, rectOf(-pw, -fg, W + pw, 0) });
        h.plotAreas.push_back({ "u1.garden", "garden", 0, rectOf(-pw, D, W + pw, back) });
        h.plotAreas.push_back({ "u1.terrace", "terrace", 0, rectOf(0, D, W, D + 3.0f) });
        h.plotAreas.push_back({ "u1.pool", "pool", 0, rectOf(0.5f * W - 4.0f, D + 6.0f, 0.5f * W + 4.0f, D + 10.0f) });
        shed(h, rectOf(W + pw - 3.6f, back - 3.6f, W + pw - 0.6f, back - 0.6f), 'l', 0);
        // A hedge round the plot, open at the front for the path and the drive.
        const float door = h.frontDoors.empty() ? 0.5f * W : h.frontDoors[0].x;
        plotWall(h, Wall::Kind::Fence, { -pw, -fg }, { W + pw, -fg }, 1.2f, -1,
                 { { Opening::Kind::Gate, door + pw, 1.4f, 0.0f, 1.2f }, { Opening::Kind::Gate, W + 2.1f + pw, 3.2f, 0.0f, 1.2f } }); // the path, the drive
        plotWall(h, Wall::Kind::Fence, { -pw, -fg }, { -pw, back }, 1.6f, -1);
        plotWall(h, Wall::Kind::Fence, { W + pw, -fg }, { W + pw, back }, 1.6f, -1);
        plotWall(h, Wall::Kind::Fence, { -pw, back }, { W + pw, back }, 1.6f, -1);
        // The drive: from the street to beside the house (the utility door's side is x = 0; the drive on the far side),
        // ending in a parking spot or a garage against the house when there is one (G483).
        float driveEnd = D;
        if (p.garage == Garage::Garage) {
            driveEnd = D - kGarageDepth;
            bay(h, rectOf(W + hw + 0.1f, driveEnd, W + hw + 0.1f + kGarageWidth, D), true, 0);
        } else if (p.garage == Garage::Parking) {
            driveEnd = D - kParkingDepth;
            bay(h, rectOf(W + 0.5f, driveEnd, W + 0.5f + kParkingWidth, D), false, 0);
        }
        h.plotAreas.push_back({ "u1.drive", "drive", 0, rectOf(W + 0.5f, -fg, W + 3.7f, driveEnd) });
    }
    h.plotAreas.push_back({ "street", "street", -1, rectOf(h.plot.min.x, h.plot.min.y, h.plot.max.x, -fg) });
}

// A fixture against a wall of its room, in from the wall faces.
void placeFixture(House& h, const Place& pl, int unit, const LFix& f) {
    const std::string roomId = unitTag(unit) + "." + std::to_string(f.storey) + "." + f.room;
    const Room* room = h.room(roomId);
    if (!room || room->rects.empty()) return;
    const Rect full = room->rects[static_cast<size_t>(std::min<int>(f.rect, static_cast<int>(room->rects.size()) - 1))];
    const char side = pl.side(f.side);
    // Against the wall's face: in from the room's edge (the wall's centre line) by half the wall, then 2 cm.
    Rect r = inset(full, 0.18f);
    {
        const glm::vec2 mid = 0.5f * (full.min + full.max);
        const bool alongX = side == 'f' || side == 'b';
        const glm::vec2 edge = side == 'f' ? glm::vec2(mid.x, full.min.y) : side == 'b' ? glm::vec2(mid.x, full.max.y) : side == 'l' ? glm::vec2(full.min.x, mid.y) : glm::vec2(full.max.x, mid.y);
        const int wi = wallAt(h, f.storey, edge, alongX);
        const float in = (wi >= 0 ? 0.5f * h.walls[static_cast<size_t>(wi)].thickness : 0.05f) + 0.02f;
        if (side == 'f') r.min.y = full.min.y + in;
        if (side == 'b') r.max.y = full.max.y - in;
        if (side == 'l') r.min.x = full.min.x + in;
        if (side == 'r') r.max.x = full.max.x - in;
    }
    float along = f.along;
    if (pl.mirror && (side == 'f' || side == 'b')) along = 1.0f - along;
    Fixture x;
    x.id = roomId + "." + f.kind + "-" + std::to_string(h.fixtures.size());
    x.kind = f.kind;
    x.unit = unit;
    x.storey = f.storey;
    x.room = roomId;
    x.height = f.height;
    x.side = f.use;
    const float w = f.size.x, d = f.size.y;
    if (side == 'f' || side == 'b') {
        const float x0 = r.min.x + along * std::max(0.0f, r.size().x - w);
        const float z0 = side == 'f' ? r.min.y : r.max.y - d;
        x.box = rectOf(x0, z0, x0 + w, z0 + d);
        x.front = { 0.0f, side == 'f' ? 1.0f : -1.0f };
    } else {
        const float z0 = r.min.y + along * std::max(0.0f, r.size().y - w);
        const float x0 = side == 'l' ? r.min.x : r.max.x - d;
        x.box = rectOf(x0, z0, x0 + d, z0 + w);
        x.front = { side == 'l' ? 1.0f : -1.0f, 0.0f };
    }
    h.fixtures.push_back(std::move(x));
}

// The walls of one storey (and unit, -1 = all) as solids with their doorways open.
void wallSolids(const House& h, int storey, bool plot, std::vector<walkreach::Solid>& out) {
    for (const Wall& w : h.walls) {
        const bool plotWallKind = w.kind == Wall::Kind::Fence || w.kind == Wall::Kind::Shed || w.kind == Wall::Kind::Garage;
        if (plotWallKind ? !plot : w.storey != storey) continue;
        const bool wx = std::abs(w.a.y - w.b.y) < kEps;
        const float L = w.length();
        std::vector<std::pair<float, float>> gaps;
        for (const Opening& o : w.openings)
            if (o.kind != Opening::Kind::Window && o.sill < 0.3f) gaps.push_back({ o.at - 0.5f * o.width, o.at + 0.5f * o.width });
        std::sort(gaps.begin(), gaps.end());
        float s = 0.0f;
        auto add = [&](float a, float b) {
            if (b - a < 0.01f) return;
            const float t = 0.5f * w.thickness;
            const glm::vec2 p0 = w.a + (w.b - w.a) * (a / L), p1 = w.a + (w.b - w.a) * (b / L);
            Rect r = wx ? rectOf(p0.x, p0.y - t, p1.x, p1.y + t) : rectOf(p0.x - t, p0.y, p1.x + t, p1.y);
            out.push_back({ w.id, r, true });
        };
        for (const auto& g : gaps) {
            add(s, g.first);
            s = std::max(s, g.second);
        }
        add(s, L);
    }
}

// The foot of a flight: the floor just before its first step.
Rect footOf(const Stair& s) {
    const bool runsZ = std::abs(s.top.x - s.bottom.x) < kEps;
    const float dir = runsZ ? (s.top.y > s.bottom.y ? 1.0f : -1.0f) : (s.top.x > s.bottom.x ? 1.0f : -1.0f);
    return runsZ ? rectOf(s.rect.min.x, s.bottom.y - dir * 0.7f, s.rect.max.x, s.bottom.y) : rectOf(s.bottom.x - dir * 0.7f, s.rect.min.y, s.bottom.x, s.rect.max.y);
}

} // namespace

Report check(House& h) {
    h.checks.clear();
    Report rep;
    const float radius = h.params.walkerRadius;
    // The ground: the plot and every home's ground floor in one plan, walked in from the street.
    {
        Check c;
        c.name = "plot";
        c.storey = 0;
        c.plan.bounds = h.plot;
        c.plan.radius = radius;
        c.plan.cell = 0.1f;
        for (const glm::vec2& d : h.frontDoors) c.plan.entrances.push_back({ d.x, h.plot.min.y + 1.5f });
        wallSolids(h, 0, true, c.plan.solids);
        for (const Stair& s : h.stairs)
            if (s.fromStorey == 0) c.plan.solids.push_back({ "stair-" + std::to_string(s.unit), s.rect, true });
        for (const Fixture& f : h.fixtures)
            if (f.storey == 0) c.plan.solids.push_back({ f.id, f.box, false });
        for (const PlotArea& a : h.plotAreas)
            if (a.kind == "pool") c.plan.solids.push_back({ a.id, a.rect, true });
        // A car in each place for one (G483): the walker gets to its side (to get in), round it in a garage.
        for (const Bay& b : h.bays) c.plan.solids.push_back({ b.id + ".car", b.car, false });
        for (const Room& r : h.rooms) {
            if (r.storey != 0 || r.kind == "stair") continue;
            for (size_t i = 0; i < r.rects.size(); ++i) {
                if (std::min(r.rects[i].size().x, r.rects[i].size().y) < 0.6f) continue; // a sliver (behind a stair's top): its room's other parts count
                walkreach::Target t = walkreach::roomTarget(r.id + "#" + std::to_string(i), inset(r.rects[i], 0.2f));
                t.kind = r.kind;
                t.group = r.id;
                c.targets.push_back(t);
            }
        }
        for (const Stair& s : h.stairs)
            if (s.fromStorey == 0) c.targets.push_back({ unitTag(s.unit) + ".stair-foot", "stair", footOf(s), {}, {} });
        for (const Fixture& f : h.fixtures)
            if (f.storey == 0) c.targets.push_back(walkreach::useSpot(f.id, f.kind, f.box, f.side, f.front));
        for (const PlotArea& a : h.plotAreas) {
            if (a.kind == "street" || a.kind == "drive" || a.kind == "path" || a.kind == "front_garden" || a.kind == "parking" || a.kind == "garage") continue;
            if (a.kind == "pool") {
                c.targets.push_back(walkreach::useSpot(a.id, "pool", a.rect, walkreach::Side::Any));
                continue;
            }
            walkreach::Target t = walkreach::roomTarget(a.id, inset(a.rect, 0.15f));
            t.kind = a.kind;
            c.targets.push_back(t);
        }
        for (const Bay& b : h.bays) c.targets.push_back(walkreach::useSpot(b.id + ".car", "car", b.car, walkreach::Side::Any));
        c.result = walkreach::check(c.plan, c.targets);
        h.checks.push_back(std::move(c));
    }
    // Each upper storey of each home (and its attic), entered at the top of its stairs.
    for (int s = 1; s < h.levels(); ++s)
        for (size_t u = 0; u < h.unitRects.size(); ++u) {
            const int unit = static_cast<int>(u);
            const bool attic = s >= h.storeys;
            Check c;
            c.name = unitTag(unit) + (attic ? " attic" : " storey " + std::to_string(s));
            c.unit = unit;
            c.storey = s;
            c.plan.bounds = Rect{ h.unitRects[u].min - glm::vec2(0.5f), h.unitRects[u].max + glm::vec2(0.5f) };
            c.plan.radius = radius;
            c.plan.cell = 0.1f;
            wallSolids(h, s, false, c.plan.solids);
            for (const Stair& st : h.stairs)
                if (st.unit == unit && st.fromStorey == s - 1) {
                    c.plan.solids.push_back({ "stairwell", st.rect, true });
                    const glm::vec2 dir = glm::normalize(st.top - st.bottom);
                    c.plan.entrances.push_back(st.top + dir * 0.45f);
                }
            for (const Fixture& f : h.fixtures)
                if (f.storey == s && f.unit == unit) c.plan.solids.push_back({ f.id, f.box, false });
            // Under an attic's slopes a person stands where the clear height is at least the headroom: the strips along the
            // eaves are solid (less the walker's radius: its middle, its head, may stand at the line).
            Rect band{ c.plan.bounds.min, c.plan.bounds.max };
            if (attic) {
                const float t = std::tan(glm::radians(pitchOf(h.params)));
                const float in = t > 1e-3f ? h.params.headroom / t : 1e3f;
                band.min.y = h.footprint.min.y + in;
                band.max.y = h.footprint.max.y - in;
                const Rect& b = c.plan.bounds;
                c.plan.solids.push_back({ "low roof front", rectOf(b.min.x, b.min.y, b.max.x, std::max(b.min.y, band.min.y - radius)), true });
                c.plan.solids.push_back({ "low roof back", rectOf(b.min.x, std::min(b.max.y, band.max.y + radius), b.max.x, b.max.y), true });
            }
            for (const Stair& st : h.stairs)
                if (st.unit == unit && st.fromStorey == s) c.targets.push_back({ unitTag(unit) + ".stair-foot-" + std::to_string(s), "stair", footOf(st), {}, {} });
            for (const Room& r : h.rooms) {
                if (r.storey != s || r.unit != unit || r.kind == "stair") continue;
                for (size_t i = 0; i < r.rects.size(); ++i) {
                    Rect q = r.rects[i];
                    q.min.y = std::max(q.min.y, band.min.y);
                    q.max.y = std::min(q.max.y, band.max.y);
                    if (std::min(q.size().x, q.size().y) < 0.6f) continue;
                    walkreach::Target t = walkreach::roomTarget(r.id + "#" + std::to_string(i), inset(q, 0.2f));
                    t.kind = r.kind;
                    t.group = r.id;
                    c.targets.push_back(t);
                }
            }
            for (const Fixture& f : h.fixtures)
                if (f.storey == s && f.unit == unit) c.targets.push_back(walkreach::useSpot(f.id, f.kind, f.box, f.side, f.front));
            c.result = walkreach::check(c.plan, c.targets);
            h.checks.push_back(std::move(c));
        }
    for (const Check& c : h.checks) {
        std::set<std::string> groups;
        int n = 0;
        for (const walkreach::Target& t : c.targets)
            if (t.group.empty() || groups.insert(t.group).second) ++n;
        rep.targets += n;
        rep.unreached += c.result.unreached;
        rep.lines.push_back(c.name + ": " + std::to_string(n - c.result.unreached) + " of " + std::to_string(n) + " reached");
        for (const walkreach::TargetResult& t : c.result.targets)
            if (!t.covered) rep.lines.push_back("  not reached: " + t.kind + " " + t.id + " (" + t.blockedBy + ")");
    }
    // Each place for a car: does the car fit (its doors' room, the garage door, the walk past it)?
    for (const Bay& b : h.bays) {
        char line[200], door[40] = "";
        if (b.covered) std::snprintf(door, sizeof door, ", door %.2f m", double(b.doorWidth));
        std::snprintf(line, sizeof line, "%s: car %.1f x %.1f m %s (%.2f m beside it%s)", b.id.c_str(), double(h.params.carLength), double(h.params.carWidth),
                      b.fits ? "fits" : "does not fit", double(b.beside), door);
        rep.lines.push_back(line);
        ++rep.targets;
        if (!b.fits) ++rep.unreached;
    }
    h.report = rep;
    return rep;
}

namespace {

void addBox(std::vector<Piece>& out, float* mass, const std::map<std::string, Material>& mats, Piece p) {
    if (p.size.x < 0.005f || p.size.y < 0.005f || p.size.z < 0.005f) return;
    if (mass) {
        auto it = mats.find(p.material);
        *mass += p.size.x * p.size.y * p.size.z * (it == mats.end() ? 1000.0f : it->second.density);
    }
    p.id = p.owner + ":" + std::to_string(out.size());
    out.push_back(std::move(p));
}

// A wall in its layers, cut round its openings; windows get a frame and a pane, outer doors a leaf.
void wallPieces(const House& h, const Wall& w, std::vector<Piece>& out, float* mass) {
    const auto& layers = layersOf(w.kind, h.params.type);
    const float T = total(layers);
    const glm::vec2 d = glm::normalize(w.b - w.a);
    const float L = w.length();
    const float yaw = std::atan2(-d.y, d.x);
    const glm::quat rot = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
    const glm::vec2 n(-d.y, d.x); // the wall's own +z on the floor
    const bool fromPlus = w.outside >= 0; // layers listed from the + z face
    const std::string role = w.kind == Wall::Kind::Outer ? "wall" : wallKindName(w.kind);
    const bool masonry = w.kind == Wall::Kind::Outer || w.kind == Wall::Kind::Party || w.kind == Wall::Kind::Inner;
    // Parts along the wall: [s0, s1] x [y0, y1] (over the wall's foot).
    struct Part {
        float s0, s1, y0, y1;
        bool lintel;
    };
    std::vector<Part> parts;
    std::vector<Opening> ops = w.openings;
    std::sort(ops.begin(), ops.end(), [](const Opening& a, const Opening& b) { return a.at < b.at; });
    float s = 0.0f;
    for (const Opening& o : ops) {
        const float o0 = std::max(s, o.at - 0.5f * o.width), o1 = std::min(L, o.at + 0.5f * o.width);
        if (o1 <= o0) continue;
        parts.push_back({ s, o0, 0.0f, w.height, false });
        if (o.sill > 0.0f) parts.push_back({ o0, o1, 0.0f, o.sill, false });
        if (o.top < w.height) {
            const float lt = masonry ? std::min(0.12f, w.height - o.top) : 0.0f;
            if (lt > 0.0f) parts.push_back({ o0, o1, o.top, o.top + lt, true });
            parts.push_back({ o0, o1, o.top + lt, w.height, false });
        }
        s = o1;
    }
    parts.push_back({ s, L, 0.0f, w.height, false });
    for (const Part& p : parts) {
        if (p.s1 - p.s0 < 0.005f || p.y1 - p.y0 < 0.005f) continue;
        float z = fromPlus ? 0.5f * T : -0.5f * T;
        for (const auto& [mat, t] : layers) {
            const float zc = fromPlus ? z - 0.5f * t : z + 0.5f * t;
            z += fromPlus ? -t : t;
            Piece q;
            q.material = p.lintel && mat != "plaster" && mat != "insulation" ? "concrete" : mat;
            q.role = p.lintel ? "lintel" : role;
            q.owner = w.id;
            q.unit = w.unit;
            q.storey = w.storey;
            const glm::vec2 c = w.a + d * (0.5f * (p.s0 + p.s1)) + n * zc;
            q.pos = { c.x, w.y + 0.5f * (p.y0 + p.y1), c.y };
            q.size = { p.s1 - p.s0, p.y1 - p.y0, t };
            q.rot = rot;
            addBox(out, mass, h.materials, q);
        }
    }
    // Inserts.
    for (const Opening& o : ops) {
        if (w.kind != Wall::Kind::Outer && o.kind != Opening::Kind::Gate) continue;
        // In the cavity's plane for an outer wall (between the brick and the inner leaf).
        const float zc = w.kind == Wall::Kind::Outer ? (fromPlus ? 0.5f * T - 0.16f : -0.5f * T + 0.16f) : 0.0f;
        const glm::vec2 c = w.a + d * o.at + n * zc;
        if (o.kind == Opening::Kind::Window) {
            const float fw = 0.06f, ht = o.top - o.sill;
            auto bar = [&](float ds, float dy, float sx, float sy) {
                Piece q;
                q.material = "frame";
                q.role = "frame";
                q.owner = w.id;
                q.unit = w.unit;
                q.storey = w.storey;
                const glm::vec2 cc = c + d * ds;
                q.pos = { cc.x, w.y + o.sill + dy, cc.y };
                q.size = { sx, sy, 0.07f };
                q.rot = rot;
                addBox(out, mass, h.materials, q);
            };
            bar(0.0f, fw * 0.5f, o.width, fw);
            bar(0.0f, ht - fw * 0.5f, o.width, fw);
            bar(-0.5f * o.width + fw * 0.5f, 0.5f * ht, fw, ht - 2.0f * fw);
            bar(0.5f * o.width - fw * 0.5f, 0.5f * ht, fw, ht - 2.0f * fw);
            Piece g;
            g.material = "glass";
            g.role = "pane";
            g.owner = w.id;
            g.unit = w.unit;
            g.storey = w.storey;
            g.pos = { c.x, w.y + o.sill + 0.5f * ht, c.y };
            g.size = { o.width - 2.0f * fw, ht - 2.0f * fw, 0.02f };
            g.rot = rot;
            addBox(out, mass, h.materials, g);
        } else if (o.kind == Opening::Kind::OuterDoor) {
            Piece q;
            q.material = "timber";
            q.role = "door"; // a game decides: shut (breakable), open, or left out
            q.owner = w.id;
            q.unit = w.unit;
            q.storey = w.storey;
            q.pos = { c.x, w.y + 0.5f * o.top, c.y };
            q.size = { o.width - 0.02f, o.top - 0.01f, 0.05f };
            q.rot = rot;
            addBox(out, mass, h.materials, q);
        }
    }
}

// The rectangles of `r` not covered by `hole`.
std::vector<Rect> minus(const Rect& r, const Rect& hole) {
    if (!overlaps(r, hole)) return { r };
    std::vector<Rect> o;
    if (hole.min.y > r.min.y) o.push_back(rectOf(r.min.x, r.min.y, r.max.x, hole.min.y));
    if (hole.max.y < r.max.y) o.push_back(rectOf(r.min.x, hole.max.y, r.max.x, r.max.y));
    const float z0 = std::max(r.min.y, hole.min.y), z1 = std::min(r.max.y, hole.max.y);
    if (hole.min.x > r.min.x) o.push_back(rectOf(r.min.x, z0, hole.min.x, z1));
    if (hole.max.x < r.max.x) o.push_back(rectOf(hole.max.x, z0, r.max.x, z1));
    return o;
}

void slab(const House& h, const Rect& r, float top, int unit, int storey, const std::string& owner, std::vector<Piece>& out, float* mass,
          const std::vector<std::pair<std::string, float>>& layers = kFloor, const char* role = "floor") {
    float y = top;
    for (const auto& [mat, t] : layers) {
        Piece q;
        q.material = mat;
        q.role = role;
        q.owner = owner;
        q.unit = unit;
        q.storey = storey;
        q.pos = { 0.5f * (r.min.x + r.max.x), y - 0.5f * t, 0.5f * (r.min.y + r.max.y) };
        q.size = { r.size().x, t, r.size().y };
        addBox(out, mass, h.materials, q);
        y -= t;
    }
}

} // namespace

std::vector<Piece> buildPieces(const House& h, float* mass) {
    std::vector<Piece> out;
    float m = 0.0f;
    const float H = h.params.storeyHeight;
    for (const Wall& w : h.walls) wallPieces(h, w, out, &m);
    // Floors: the ground slab, each upper floor (with its stairwell cut out) and, for row and semi, the attic floor; under a
    // flat roof the top one is the roof's deck, the bitumen and insulation on it.
    const float outerHalf = 0.5f * total(kOuter);
    const bool flat = h.params.roof == Roof::Flat;
    const int floors = h.storeys + (h.params.type == Type::Villa && !flat ? 0 : 1);
    for (size_t u = 0; u < h.unitRects.size(); ++u) {
        const int unit = static_cast<int>(u);
        Rect r = h.unitRects[u];
        // Out to the outer walls' faces where the home has an outer wall; to the party wall's middle where it has one.
        const bool leftParty = r.min.x > h.footprint.min.x + kEps, rightParty = r.max.x < h.footprint.max.x - kEps;
        r.min.x -= leftParty ? 0.0f : outerHalf;
        r.max.x += rightParty ? 0.0f : outerHalf;
        r.min.y -= outerHalf;
        r.max.y += outerHalf;
        for (int f = 0; f < floors; ++f) {
            const float top = static_cast<float>(f) * H;
            std::vector<Rect> parts{ r };
            for (const Stair& s : h.stairs)
                if (s.unit == unit && s.fromStorey == f - 1) {
                    std::vector<Rect> next;
                    for (const Rect& p : parts)
                        for (const Rect& q : minus(p, s.rect)) next.push_back(q);
                    parts = next;
                }
            for (const Rect& p : parts) {
                if (flat && f == h.storeys) slab(h, p, top + total(kFlatRoof) - total(kFloor), unit, f, "roof-" + unitTag(unit), out, &m, kFlatRoof, "roof");
                else slab(h, p, top, unit, f, "floor-" + std::to_string(f) + "-" + unitTag(unit), out, &m);
            }
        }
        // The stairs: one block per step (timber), from the floor up.
        for (const Stair& s : h.stairs) {
            if (s.unit != unit) continue;
            const glm::vec2 dir = glm::normalize(s.top - s.bottom);
            const float run = glm::length(s.top - s.bottom);
            const bool runsZ = std::abs(dir.y) > 0.5f;
            const float width = runsZ ? s.rect.size().x : s.rect.size().y;
            const float rise = H / static_cast<float>(s.risers);
            const int steps = s.risers - 1;
            const float going = run / static_cast<float>(steps);
            for (int k = 0; k < steps; ++k) {
                Piece q;
                q.material = "timber";
                q.role = "stair";
                q.owner = "stair-" + unitTag(unit);
                q.unit = unit;
                q.storey = s.fromStorey;
                const glm::vec2 c = s.bottom + dir * (going * (static_cast<float>(k) + 0.5f));
                const float top = static_cast<float>(s.fromStorey) * H + rise * static_cast<float>(k + 1);
                const float bottom = std::max(static_cast<float>(s.fromStorey) * H, top - 0.25f);
                q.pos = { c.x, 0.5f * (top + bottom), c.y };
                q.size = runsZ ? glm::vec3(width, top - bottom, going) : glm::vec3(going, top - bottom, width);
                addBox(out, &m, h.materials, q);
            }
        }
    }
    // A flat roof's parapet: brick on the deck's edge, over the outer walls' brick, all round the building.
    if (flat) {
        const Rect f = h.footprint;
        const float y0 = static_cast<float>(h.storeys) * H + total(kFlatRoof) - total(kFloor);
        const float t = kOuter.front().second, o = outerHalf - 0.5f * t; // the brick's middle, out from the wall's centre line
        const float lx = f.size().x + 2.0f * outerHalf, lz = f.size().y + 2.0f * outerHalf - 2.0f * t;
        const glm::vec2 c = 0.5f * (f.min + f.max);
        const std::pair<glm::vec3, glm::vec3> sides[] = { { { c.x, 0, f.min.y - o }, { lx, 0, t } }, { { c.x, 0, f.max.y + o }, { lx, 0, t } },
                                                           { { f.min.x - o, 0, c.y }, { t, 0, lz } }, { { f.max.x + o, 0, c.y }, { t, 0, lz } } };
        for (const auto& [pos, size] : sides) {
            Piece q;
            q.material = "brick";
            q.role = "parapet";
            q.owner = "parapet";
            q.storey = h.storeys;
            q.pos = { pos.x, y0 + 0.5f * kParapet, pos.z };
            q.size = { size.x, kParapet, size.z };
            addBox(out, &m, h.materials, q);
        }
    }
    // The roof: a gable roof, its ridge along x over the whole building, eaves 0.4 m past the walls.
    if (!flat) {
        const Rect f = h.footprint;
        const float p = glm::radians(pitchOf(h.params));
        const float top = static_cast<float>(h.storeys) * H; // the walls' (and attic floor's) top
        const float span = f.size().y, half = 0.5f * span;
        const float over = 0.4f;
        const float slope = (half + over) / std::cos(p);
        const float len = f.size().x + 2.0f * 0.3f;
        const float T = total(kRoof);
        for (int side = 0; side < 2; ++side) {
            // side 0: the front slope (rising to +z), 1: the back (rising to -z).
            const float sgn = side == 0 ? 1.0f : -1.0f;
            const glm::quat rot = glm::angleAxis(side == 0 ? 0.0f : glm::pi<float>(), glm::vec3(0, 1, 0)) * glm::angleAxis(-p, glm::vec3(1, 0, 0));
            // The slope's line: from the eave (past the wall by `over`, dropped by over*tan) to the ridge.
            const float zEave = side == 0 ? f.min.y - over : f.max.y + over;
            const float yEave = top - over * std::tan(p);
            const float zMid = zEave + sgn * 0.5f * (half + over);
            const float yMid = yEave + 0.5f * (half + over) * std::tan(p);
            const glm::vec3 up = rot * glm::vec3(0, 1, 0);
            float off = T; // layers from the outside (the top) in
            for (const auto& [mat, t] : kRoof) {
                const float c = off - 0.5f * t;
                off -= t;
                Piece q;
                q.material = mat;
                q.role = "roof";
                q.owner = side == 0 ? "roof-front" : "roof-back";
                q.storey = h.storeys;
                q.pos = glm::vec3(0.5f * (f.min.x + f.max.x), yMid, zMid) + up * c;
                q.size = { len, t, slope };
                q.rot = rot;
                addBox(out, &m, h.materials, q);
            }
        }
        // Gables: stepped, in the layers of the wall under them (outer at the ends, party between homes).
        const float step = 0.3f;
        const float ridge = half * std::tan(p);
        std::vector<std::pair<float, Wall::Kind>> gables{ { f.min.x, Wall::Kind::Outer }, { f.max.x, Wall::Kind::Outer } };
        for (size_t u = 1; u < h.unitRects.size(); ++u)
            if (h.params.type != Type::Villa) gables.push_back({ h.unitRects[u].min.x, Wall::Kind::Party });
        if (h.params.type == Type::Semi) {
            gables.clear();
            gables = { { f.min.x, Wall::Kind::Outer }, { f.max.x, Wall::Kind::Outer }, { 0.0f, Wall::Kind::Party } };
        }
        for (const auto& [x, kind] : gables) {
            const auto& layers = layersOf(kind, h.params.type);
            const float T2 = total(layers);
            const int outsideSign = kind == Wall::Kind::Outer ? (std::abs(x - f.min.x) < kEps ? -1 : 1) : 0;
            float y0 = 0.0f; // added up as in windowsOf: the same seed keeps the same pieces
            while (y0 < ridge - 0.05f) {
                const float y1 = std::min(ridge, y0 + step);
                const float wz = span - 2.0f * (0.5f * (y0 + y1)) / std::tan(p);
                if (wz < 0.2f) break;
                float z = outsideSign >= 0 ? 0.5f * T2 : -0.5f * T2;
                for (const auto& [mat, t] : layers) {
                    const float c = outsideSign >= 0 ? z - 0.5f * t : z + 0.5f * t;
                    z += outsideSign >= 0 ? -t : t;
                    Piece q;
                    q.material = mat;
                    q.role = "gable";
                    q.owner = "gable-" + std::to_string(static_cast<int>(std::lround(x * 100.0f)));
                    q.storey = h.storeys;
                    q.pos = { x + c, top + 0.5f * (y0 + y1), 0.5f * (f.min.y + f.max.y) };
                    q.size = { t, y1 - y0, wz };
                    addBox(out, &m, h.materials, q);
                }
                y0 += step;
            }
        }
    }
    // Sheds' and garages' flat roofs, the pool's rim.
    for (const PlotArea& a : h.plotAreas) {
        if (a.kind == "garage") {
            const float t = total(kGarage);
            Piece q;
            q.material = "concrete";
            q.role = "garage_roof";
            q.owner = a.id;
            q.unit = a.unit;
            q.pos = { 0.5f * (a.rect.min.x + a.rect.max.x), kGarageHeight + 0.08f, 0.5f * (a.rect.min.y + a.rect.max.y) };
            q.size = { a.rect.size().x + 2.0f * t + 0.1f, 0.16f, a.rect.size().y + 2.0f * t + 0.1f };
            addBox(out, &m, h.materials, q);
        } else if (a.kind == "shed") {
            Piece q;
            q.material = "timber";
            q.role = "shed_roof";
            q.owner = a.id;
            q.unit = a.unit;
            q.pos = { 0.5f * (a.rect.min.x + a.rect.max.x), 2.2f + 0.04f, 0.5f * (a.rect.min.y + a.rect.max.y) };
            q.size = { a.rect.size().x + 0.3f, 0.08f, a.rect.size().y + 0.3f };
            addBox(out, &m, h.materials, q);
        } else if (a.kind == "pool") {
            const Rect r = a.rect;
            const float rim = 0.3f;
            auto edge = [&](Rect e) {
                Piece q;
                q.material = "concrete";
                q.role = "pool";
                q.owner = a.id;
                q.unit = a.unit;
                q.pos = { 0.5f * (e.min.x + e.max.x), 0.05f, 0.5f * (e.min.y + e.max.y) };
                q.size = { e.size().x, 0.1f, e.size().y };
                addBox(out, &m, h.materials, q);
            };
            edge(rectOf(r.min.x - rim, r.min.y - rim, r.max.x + rim, r.min.y));
            edge(rectOf(r.min.x - rim, r.max.y, r.max.x + rim, r.max.y + rim));
            edge(rectOf(r.min.x - rim, r.min.y, r.min.x, r.max.y));
            edge(rectOf(r.max.x, r.min.y, r.max.x + rim, r.max.y));
            Piece wtr;
            wtr.material = "water";
            wtr.role = "water";
            wtr.owner = a.id;
            wtr.unit = a.unit;
            wtr.pos = { 0.5f * (r.min.x + r.max.x), -0.05f, 0.5f * (r.min.y + r.max.y) };
            wtr.size = { r.size().x, 0.02f, r.size().y };
            out.push_back(wtr);
            out.back().id = a.id + ":water";
        }
    }
    if (mass) *mass = m;
    return out;
}

SizeRange sizeRange(Type type) {
    switch (type) {
    // The least depths are the shallowest every width still builds livable (a grid of sizes x seeds, G433 n128): a row
    // home 6.4 m or wider under 8.1 m deep and a villa under 10.0 m left beds and the master bedroom upstairs unreached.
    case Type::Row: return { 4.8f, 7.0f, 8.2f, 12.0f };
    case Type::Semi: return { 6.6f, 9.0f, 9.0f, 12.0f };
    default: return { 11.0f, 16.0f, 10.2f, 14.0f };
    }
}

float sizeField(float typed, float lo, float hi) {
    if (!(typed > 0.0f)) return 0.0f;
    if (typed < lo) return typed < lo * 0.5f ? 0.0f : lo;
    return std::min(typed, hi);
}

House generate(const Params& params) {
    House h;
    h.params = params;
    if (h.params.storeyHeight < 2.3f) h.params.storeyHeight = 2.3f;
    Rng rng(params.seed * 2654435761u + 17u, 0x48b0u + static_cast<uint32_t>(params.type));
    const Type type = params.type;
    int units = type == Type::Row ? std::clamp(params.units, 1, 12) : (type == Type::Semi ? 2 : 1);
    float W = params.width, D = params.depth;
    if (type == Type::Row) {
        if (W <= 0.0f) W = std::round(rng.range(5.1f, 5.7f) * 20.0f) / 20.0f;
        if (D <= 0.0f) D = std::round(rng.range(8.5f, 10.0f) * 20.0f) / 20.0f;
    } else if (type == Type::Semi) {
        if (W <= 0.0f) W = std::round(rng.range(7.0f, 8.0f) * 20.0f) / 20.0f;
        if (D <= 0.0f) D = std::round(rng.range(9.0f, 11.0f) * 20.0f) / 20.0f;
    } else {
        if (W <= 0.0f) W = std::round(rng.range(12.0f, 15.0f) * 20.0f) / 20.0f;
        if (D <= 0.0f) D = std::round(W * rng.range(0.8f, 0.92f) * 20.0f) / 20.0f;
    }
    const SizeRange range = sizeRange(type);
    W = std::clamp(W, range.widthLo, range.widthHi);
    D = std::clamp(D, range.depthLo, range.depthHi);
    h.width = W;
    h.depth = D;
    h.params.width = W;
    h.params.depth = D;
    h.params.units = units;
    const float H = h.params.storeyHeight;
    if (type == Type::Villa && h.params.roof == Roof::Attic) h.params.roof = Roof::Loft; // its plan has no stair up to one
    Template t = type == Type::Villa ? villa(W, D, H) : rowLike(W, D, H, type == Type::Semi, h.params.roof == Roof::Attic);
    for (size_t i = 0; i < h.params.edits.size(); ++i) {
        const Edit& e = h.params.edits[i];
        const std::string why = applyEdit(t, e);
        if (why.empty()) continue;
        h.editNotes.push_back("edit " + std::to_string(i + 1) + " (" + editOpName(e.op) + " " + e.a + (e.op == Edit::Op::Kind ? " -> " + e.kind : "|" + e.b) +
                              "): " + why);
    }
    h.storeys = t.storeys;
    h.attic = t.attic;
    // Where each home goes: a row side by side (every other one mirrored, so two halls share a party wall), a semi's two
    // homes mirrored about x = 0, a villa as it is.
    std::vector<Place> places;
    const bool firstMirrored = (rng.next() & 1u) != 0u;
    for (int u = 0; u < units; ++u) {
        Place p;
        p.w = W;
        if (type == Type::Row) {
            p.offset = static_cast<float>(u) * W;
            p.mirror = ((u & 1) != 0) != firstMirrored;
        } else if (type == Type::Semi) {
            p.offset = u == 0 ? -W : 0.0f;
            p.mirror = u == 0; // the party wall (the template's x = 0) at x = 0
        }
        places.push_back(p);
        h.unitRects.push_back(p.rect(rectOf(0, 0, W, D)));
    }
    h.footprint = h.unitRects.front();
    for (const Rect& r : h.unitRects) {
        h.footprint.min = glm::min(h.footprint.min, r.min);
        h.footprint.max = glm::max(h.footprint.max, r.max);
    }
    // Rooms and stairs.
    for (int u = 0; u < units; ++u) {
        const Place& pl = places[static_cast<size_t>(u)];
        for (const LRoom& r : t.rooms) {
            Room room;
            room.id = unitTag(u) + "." + std::to_string(r.storey) + "." + r.name;
            room.kind = r.kind;
            room.unit = u;
            room.storey = r.storey;
            for (const Rect& q : r.rects) room.rects.push_back(pl.rect(q));
            h.rooms.push_back(std::move(room));
        }
        for (const LStair& s : t.stairs) {
            Stair st;
            st.unit = u;
            st.fromStorey = s.storey;
            st.rect = pl.rect(s.rect);
            st.bottom = pl.point(s.bottom);
            st.top = pl.point(s.top);
            st.risers = std::max(12, static_cast<int>(std::lround(H / 0.19f)));
            h.stairs.push_back(st);
        }
    }
    for (int s = 0; s < h.levels(); ++s) wallsOf(h, s, t.open, h.stairs);
    // Doors.
    for (int u = 0; u < units; ++u) {
        const Place& pl = places[static_cast<size_t>(u)];
        for (const LDoor& d : t.doors) {
            const glm::vec2 p = pl.point(d.at);
            const int wi = wallAt(h, d.storey, p, d.alongX);
            if (wi < 0) continue;
            Opening o;
            o.kind = d.kind;
            o.width = d.width;
            o.sill = 0.0f;
            o.top = d.kind == Opening::Kind::OuterDoor && d.width > 2.0f ? 2.3f : 2.1f;
            addOpening(h.walls[static_cast<size_t>(wi)], p, o);
            if (d.kind == Opening::Kind::OuterDoor && d.storey == 0 && std::abs(d.at.y) < kEps) h.frontDoors.push_back({ p.x, p.y - 0.6f });
        }
    }
    windowsOf(h);
    // Fixtures.
    for (int u = 0; u < units; ++u)
        for (const LFix& f : t.fixtures) placeFixture(h, places[static_cast<size_t>(u)], u, f);
    plotOf(h, places);
    // Materials (kg/m^3) and the joints between them (the joint library's types, khy/JointLibrary.h).
    h.materials = { { "brick", { 1900.0f, "brick" } },          { "calcium_silicate", { 1800.0f, "brick" } }, { "insulation", { 30.0f, "soft" } },
                    { "plaster", { 1200.0f, "concrete" } },     { "gypsum_block", { 1000.0f, "concrete" } },  { "concrete", { 2400.0f, "concrete" } },
                    { "screed", { 2000.0f, "concrete" } },      { "timber", { 450.0f, "wood" } },             { "roof_tile", { 1900.0f, "brick" } },
                    { "frame", { 600.0f, "wood" } },            { "glass", { 2500.0f, "glass" } },            { "hedge", { 150.0f, "soft" } },
                    { "water", { 1000.0f, "soft" } },           { "bitumen", { 1100.0f, "soft" } } };
    h.joints = {
        { "brick|brick", { "mortar" } },
        { "calcium_silicate|calcium_silicate", { "glue" } },  // thin-bed glue mortar
        { "brick|calcium_silicate", { "bracket" } },          // cavity wall ties
        { "brick|insulation", { "glue" } },
        { "calcium_silicate|insulation", { "glue" } },
        { "insulation|insulation", { "glue" } },
        { "calcium_silicate|plaster", { "plaster" } },
        { "gypsum_block|plaster", { "plaster" } },
        { "gypsum_block|gypsum_block", { "glue" } },
        { "plaster|plaster", { "plaster" } },
        { "calcium_silicate|concrete", { "mortar", "rebar" } }, // floors on the inner leaves, lintels
        { "brick|concrete", { "mortar" } },
        { "concrete|gypsum_block", { "mortar" } },
        { "concrete|concrete", { "rebar" } },
        { "concrete|screed", { "mortar" } },
        { "concrete|plaster", { "plaster" } },
        { "plaster|screed", { "plaster" } },
        { "timber|timber", { "nail" } },
        { "roof_tile|timber", { "nail" } },
        { "roof_tile|roof_tile", { "nail" } },
        { "insulation|timber", { "screw" } },
        { "calcium_silicate|timber", { "bracket" } },   // the roof's wall plate, the stairs
        { "brick|timber", { "bracket" } },
        { "concrete|timber", { "bracket" } },
        { "screed|timber", { "screw" } },
        { "brick|frame", { "screw" } },
        { "calcium_silicate|frame", { "screw" } },
        { "frame|insulation", { "glue" } },
        { "frame|frame", { "screw" } },
        { "frame|glass", { "glue" } },
        { "frame|timber", { "screw" } },
        { "bitumen|insulation", { "glue" } },    // a flat roof's bitumen, torched onto its insulation
        { "bitumen|brick", { "glue" } },         // turned up against the parapet
        { "concrete|insulation", { "glue" } },
        { "*", { "screw" } },
    };
    h.layers = { { "outer", kOuter }, { "party", kParty }, { "inner", kInner }, { "rail", kRail }, { "fence", type == Type::Villa ? kHedge : kFence },
                 { "shed", kShed }, { "garage", kGarage }, { "floor", kFloor }, { "roof", h.params.roof == Roof::Flat ? kFlatRoof : kRoof } };
    check(h);
    for (const std::string& n : h.editNotes) h.report.lines.push_back(n);
    h.pieces = buildPieces(h, &h.mass);
    return h;
}

} // namespace khy::housekit
