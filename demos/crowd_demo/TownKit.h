#pragma once

// Buildings made from a modular kit (docs/LIVING_TOWN.md "Buildings"): the
// crowd demo's shops, flats and cottages, put together wall by wall, floor by
// floor, from Synty POLYGON Shops' building pieces (2.5 m wide, 3 m high)
// instead of whole prefab buildings. A prefab is a facade on a box: some have
// no windows, some no floors, and nothing inside lines up with them. Built
// from pieces, every room has a floor, a ceiling, four walls and windows, and
// what stands in it is inside by construction.
//
// Pure data, no GPU: a building is a grid of 2.5 m cells, each owned by a
// unit (a shop and the flats over it, or a cottage); the walls go on the cell
// edges, so the kit says nothing about where a building stands. The demo
// (CrowdDemoModule::placeKit) gives each role a model, or a plain box when
// the pack isn't installed.

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace kke_crowd {

// The kit's measures (POLYGON Shops, measured with kke_model_info on the packs).
inline constexpr float kKitModule = 2.5f;  // a wall's width, a floor tile's side
inline constexpr float kKitStorey = 3.0f;  // floor to floor (the walls are 3.01 m: a centimetre of overlap)
inline constexpr float kKitWallHalf = 0.13f; // half a wall's thickness (0.22-0.28 m)
inline constexpr float kKitRoofPitch = 0.75f; // a house roof's rise over its half depth (about 37 degrees)

// What a piece is. Walls: pivot at the start of the wall's 2.5 m, running
// along the piece's +x, its outside facing +z, bottom at pos.y. Floors and
// ceilings: pivot at a corner, covering +x and +z. Pillars: pivot in the
// middle. The others as walls (they hang on one).
enum class KitRole : uint8_t {
    Wall,          // plain brick
    WallWindow,    // brick with a window (its glass left out: the room shows)
    WallWindowWide,
    WallDoor,      // brick with a doorway
    ShopGlass,     // a shop window, floor to ceiling
    ShopGlassDoor, // a shop window with the shop's door
    Floor,
    Ceiling,
    Roof,          // the flat roof over a top storey's cell
    RoofEdge,      // the parapet trim round a roof
    Pillar,        // a building's outside corner
    Cornice,       // the band between the shop and the flats
    Awning,        // over a shop window
    // Task 156b (the suburb's houses): a pitched roof over a unit's top storey and its two gable ends,
    // scaled to the unit by KitPiece::size; a garden's lawn (a slab of KitPiece::size); and the fence and
    // hedge round a garden, one 2.5 m module each, laid like walls (pivot at the start, along +x).
    GableRoof,
    GableEnd,
    Lawn,
    Fence,
    Hedge,
    Count
};
const char* kitRoleName(KitRole role);

struct KitPiece {
    KitRole role = KitRole::Wall;
    glm::vec3 pos{ 0.0f };
    float yaw = 0.0f;     // degrees, as TownPiece: +z turned to (sin yaw, cos yaw)
    int unit = -1;        // the unit it belongs to (party walls: the first of the two)
    int storey = 0;
    uint8_t variant = 0;  // which of the role's models (awning colours, window kinds)
    // Task 156b: the facade style of its building (kitStyleTint: the paint or brick colour it is tinted
    // with; KKE_TOWN_OFFICE_WALLS: POLYGON Office's wall sets), and the size of a scaled piece
    // (GableRoof, GableEnd: the footprint along x and z and the ridge's height; Lawn: x, thickness, z).
    uint8_t style = 0;
    glm::vec3 size{ 0.0f };
};

// One room: a unit's storey, inside its walls.
struct KitRoom {
    glm::vec3 mid{ 0.0f }; // the floor's middle
    glm::vec2 half{ 0.0f }; // half its inside size along the building's x and z
    float yaw = 0.0f;       // the building's
    int unit = -1;
    int storey = 0;
    glm::vec2 front{ 0.0f, 1.0f }; // its street side (room frame, unit length): where its door and windows are
};

// House (task 156b): a suburb's detached house, one household, a door and windows to the street,
// a pitched roof (GableRoof) instead of the flat one.
enum class KitUse : uint8_t { Shop, Flats, Cottage, House };

// The street sides of a unit, as a mask of the cell edge directions (+z, +x, -z, -x: bits 0..3).
inline constexpr uint8_t kSidePlusZ = 1, kSidePlusX = 2, kSideMinusZ = 4, kSideMinusX = 8;

struct KitUnit {
    glm::ivec2 cell{ 0 };     // its first cell (smallest i, j)
    glm::ivec2 size{ 2, 2 };  // cells
    int storeys = 1;
    KitUse use = KitUse::Shop;
    uint8_t look = 0;         // picks awnings and windows
    int doorCell = -1;        // the shop door's / cottage door's module along its front, from the front's start (-1: the first)
    // Task 156b, the building grammar (TownGrammar.h):
    uint8_t style = 0;        // facade style (KitPiece::style)
    uint8_t rhythm = 0;       // the upper floors' window pattern (kitWindowFor): the same on every floor
    // A setback: from storey `setbackFrom` up (0: none) the row of cells along each street side in
    // `setbackSides` is left out, so the top floors step back from the street over a terrace.
    int setbackFrom = 0;
    uint8_t setbackSides = 0;
};

// The window an upper floor's outside wall gets in bay `bay` (counted along the wall's run) for a
// building of window pattern `rhythm` (Wonka et al. 2003's split grammar: one rule a building, so the
// windows line up floor over floor): plain windows, alternating wide and plain, wide ones, or a blank
// bay between pairs. Street sides use the pattern, the back plain windows.
KitRole kitWindowFor(uint8_t rhythm, int bay, bool street);
inline constexpr int kKitRhythms = 4;

// A building's ground plan: units on a grid, in a frame turned `yaw` degrees
// about `origin` (cell (0, 0)'s corner).
struct KitPlan {
    glm::vec3 origin{ 0.0f };
    float yaw = 0.0f;
    glm::ivec2 cells{ 0 };   // the grid's size
    std::vector<KitUnit> units;
    // A cell edge faces the street when it looks away from this point (grid
    // frame, metres): a block's middle, so the ring's inside edges face the
    // courtyard. A cottage: its back.
    glm::vec2 inside{ 0.0f };
    // Faces looking this way (grid frame) are fronts, whatever `inside` says: the cottages' door side.
    glm::ivec2 frontOnly{ 0 };
};

struct KitBuilt {
    std::vector<KitPiece> pieces;
    std::vector<KitRoom> rooms;
};

// Every piece of the plan's units, and their rooms.
KitBuilt buildKit(const KitPlan& plan, int firstUnit = 0);

// The plan frame's point (metres, y up) in the world.
glm::vec3 kitToWorld(const KitPlan& plan, glm::vec3 local);

// A point is inside a room (its walls' inner faces), `margin` metres clear of them, floor to ceiling.
bool insideRoom(const KitRoom& room, const glm::vec3& p, float margin = 0.0f);

// The box a room's light stays in (kke::Light::clipCentre, clipHalf, clipYaw; task 133i): the room's
// inside, its walls' and ceiling's faces just in, and `spillFront` metres out of its street side
// (the shop window's light on the pavement), down `spillDown` under its floor there. Without it a
// shop's or a flat's light, which has no shadows, lights the rooms beside, over and under it through
// the walls.
struct RoomLightBox {
    glm::vec3 centre{ 0.0f };
    glm::vec3 half{ 0.0f };
    float yaw = 0.0f; // radians, as glm::rotate about +y
};
RoomLightBox roomLightBox(const KitRoom& room, float spillFront = 0.0f, float spillDown = 0.0f);
// Is `p` in it (as kke::Light::insideClip)? An empty box holds nothing.
bool insideLightBox(const RoomLightBox& box, const glm::vec3& p);
// The room frame (x across, +z to its street side) to the world, as Interiors' roomToWorld.
glm::vec3 roomPoint(const KitRoom& room, glm::vec2 at, float up = 0.0f);
// Degrees the room's +z (its street side) faces in the world.
float roomYaw(const KitRoom& room);

} // namespace kke_crowd
