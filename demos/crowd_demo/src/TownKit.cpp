#include "TownKit.h"

#include "khy/Index.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace khy_crowd {

namespace {

constexpr float kFloorLift = 0.02f;   // a floor tile over the ground it stands on (no fight with the pavement)
constexpr float kCeilingDrop = 0.03f; // a ceiling tile under the next floor (one is face up, the other face down)
constexpr float kRoofThickness = 0.2f;
constexpr float kCorniceAt = 0.12f;   // the band's middle under the first floor's line

// The four edge directions of a cell, grid frame (x, z): +z, +x, -z, -x.
constexpr std::array<glm::ivec2, 4> kDirs{ { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } } };

float facingDeg(glm::vec2 n) { return glm::degrees(std::atan2(n.x, n.y)); }

glm::vec2 wallPivot(int i, int j, glm::ivec2 n) { return kitWallPivot({ i, j }, n); }

glm::vec2 rotate(glm::vec2 v, float yawDeg) {
    const float a = glm::radians(yawDeg), c = std::cos(a), s = std::sin(a);
    return { v.x * c + v.y * s, -v.x * s + v.y * c };
}

} // namespace

glm::vec2 kitWallPivot(glm::ivec2 cell, glm::ivec2 n) {
    const float M = kKitModule, x0 = static_cast<float>(cell.x) * M, z0 = static_cast<float>(cell.y) * M;
    if (n.y > 0) return { x0, z0 + M };
    if (n.y < 0) return { x0 + M, z0 };
    if (n.x > 0) return { x0 + M, z0 + M };
    return { x0, z0 };
}

float kitFacing(glm::vec2 n) { return facingDeg(n); }

const char* kitRoleName(KitRole role) {
    switch (role) {
    case KitRole::Wall: return "wall";
    case KitRole::WallWindow: return "window";
    case KitRole::WallWindowWide: return "wide window";
    case KitRole::WallDoor: return "door";
    case KitRole::ShopGlass: return "shop window";
    case KitRole::ShopGlassDoor: return "shop door";
    case KitRole::Floor: return "floor";
    case KitRole::Ceiling: return "ceiling";
    case KitRole::Roof: return "roof";
    case KitRole::RoofEdge: return "roof edge";
    case KitRole::Pillar: return "pillar";
    case KitRole::Cornice: return "cornice";
    case KitRole::Awning: return "awning";
    case KitRole::GableRoof: return "gable roof";
    case KitRole::GableEnd: return "gable end";
    case KitRole::Lawn: return "lawn";
    case KitRole::Fence: return "fence";
    case KitRole::Hedge: return "hedge";
    case KitRole::InnerWall: return "inside wall";
    case KitRole::InnerDoor: return "inside door";
    case KitRole::Stair: return "stair";
    case KitRole::ElevatorDoor: return "lift door";
    case KitRole::ElevatorCar: return "lift car";
    default: return "?";
    }
}

const char* facadeKitName(FacadeKit kit) {
    switch (kit) {
    case FacadeKit::Mall: return "mall";
    case FacadeKit::Office: return "office";
    default: return "shops";
    }
}

glm::vec3 kitToWorld(const KitPlan& plan, glm::vec3 local) {
    const glm::vec2 r = rotate({ local.x, local.z }, plan.yaw);
    return plan.origin + glm::vec3(r.x, local.y, r.y);
}

float roomYaw(const KitRoom& room) { return room.yaw + facingDeg(room.front); }

glm::vec3 roomPoint(const KitRoom& room, glm::vec2 at, float up) {
    const glm::vec2 r = rotate(at, roomYaw(room));
    return room.mid + glm::vec3(r.x, up, r.y);
}

bool insideRoom(const KitRoom& room, const glm::vec3& p, float margin) {
    const glm::vec3 d = p - room.mid;
    const glm::vec2 local = rotate({ d.x, d.z }, -roomYaw(room));
    return std::fabs(local.x) <= room.half.x - margin && std::fabs(local.y) <= room.half.y - margin && d.y >= -0.05f &&
           d.y <= kKitStorey - kFloorLift - kCeilingDrop;
}

bool kitInsidePiece(KitRole role) {
    return role == KitRole::InnerWall || role == KitRole::InnerDoor || role == KitRole::Stair || role == KitRole::ElevatorDoor ||
           role == KitRole::ElevatorCar;
}

bool kitHidesWithWallsOff(const KitPiece& piece) {
    const KitRole r = piece.role;
    const bool ground = r == KitRole::Floor || r == KitRole::Lawn || r == KitRole::Fence || r == KitRole::Hedge || kitInsidePiece(r);
    return piece.storey > 0 || !ground;
}

RoomLightBox roomLightBox(const KitRoom& room, float spillFront, float spillDown) {
    constexpr float kFaces = 0.04f; // the walls' and the ceiling's inner faces, a little past the room's size
    const float height = kKitStorey - kFloorLift - kCeilingDrop;
    const float lo = -0.05f - spillDown, hi = height + kFaces; // under the floor's top (the pavement), to the ceiling
    RoomLightBox b;
    b.yaw = glm::radians(roomYaw(room));
    b.half = glm::vec3(room.half.x + kFaces, 0.5f * (hi - lo), room.half.y + kFaces + 0.5f * spillFront);
    // The room's own +z is its street side (roomPoint): the spill pushes the box's middle that way.
    b.centre = roomPoint(room, { 0.0f, 0.5f * spillFront }, 0.5f * (hi + lo));
    return b;
}

bool insideLightBox(const RoomLightBox& box, const glm::vec3& p) {
    if (box.half.x <= 0.0f) return false;
    const glm::vec3 d = p - box.centre;
    const float c = std::cos(box.yaw), s = std::sin(box.yaw);
    return std::fabs(d.x * c - d.z * s) <= box.half.x && std::fabs(d.y) <= box.half.y && std::fabs(d.x * s + d.z * c) <= box.half.z;
}

KitRole kitWindowFor(uint8_t rhythm, int bay, bool street) {
    if (!street) return KitRole::WallWindow;
    switch (rhythm % kKitRhythms) {
    case 1: return bay % 2 == 0 ? KitRole::WallWindowWide : KitRole::WallWindow;
    case 2: return KitRole::WallWindowWide;
    case 3: return bay % 3 == 2 ? KitRole::Wall : KitRole::WallWindow;
    default: return KitRole::WallWindow;
    }
}

std::vector<glm::ivec2> kitStoreyCells(const KitUnit& k, int storey) {
    std::vector<glm::ivec2> out;
    if (storey < 0 || storey >= k.storeys) return out;
    glm::ivec2 c0 = k.cell, c1 = k.cell + k.size;
    if (k.setbackFrom > 0 && storey >= k.setbackFrom) {
        if (k.setbackSides & kSideMinusX) ++c0.x;
        if (k.setbackSides & kSideMinusZ) ++c0.y;
        if (k.setbackSides & kSidePlusX) --c1.x;
        if (k.setbackSides & kSidePlusZ) --c1.y;
    }
    for (int j = c0.y; j < c1.y; ++j)
        for (int i = c0.x; i < c1.x; ++i) out.push_back({ i, j });
    return out;
}

KitRoom kitRoomOver(const KitPlan& plan, glm::ivec2 c0, glm::ivec2 c1, int storey, int unit, glm::vec2 front) {
    const float M = kKitModule;
    const glm::vec2 lo(static_cast<float>(c0.x) * M, static_cast<float>(c0.y) * M);
    const glm::vec2 size(static_cast<float>(c1.x - c0.x) * M, static_cast<float>(c1.y - c0.y) * M);
    const glm::vec2 mid = lo + size * 0.5f;
    // Half sizes across the front (x) and front to back (z) in the room's own frame.
    const bool frontAlongZ = std::fabs(front.y) > 0.5f;
    KitRoom r;
    r.half = (frontAlongZ ? size : glm::vec2(size.y, size.x)) * 0.5f - glm::vec2(kKitWallHalf);
    r.mid = kitToWorld(plan, { mid.x, static_cast<float>(storey) * kKitStorey + kFloorLift, mid.y });
    r.yaw = plan.yaw;
    r.unit = unit;
    r.storey = storey;
    r.front = front;
    return r;
}

KitBuilt buildKit(const KitPlan& plan, int firstUnit) {
    KitBuilt out;
    const float M = kKitModule, H = kKitStorey;
    const int W = plan.cells.x, D = plan.cells.y;
    // Who owns each cell (on the ground; the storeys over it are the unit's, less its setback).
    std::vector<int> owner(static_cast<size_t>(std::max(0, W * D)), -1);
    for (size_t u = 0; u < plan.units.size(); ++u) {
        const KitUnit& k = plan.units[u];
        for (int j = k.cell.y; j < k.cell.y + k.size.y; ++j)
            for (int i = k.cell.x; i < k.cell.x + k.size.x; ++i)
                if (i >= 0 && j >= 0 && i < W && j < D) owner[khy::toIndex(j * W + i)] = static_cast<int>(u);
    }
    // Is cell (i, j) of unit k still built at storey s? Its setback leaves out the row along each named
    // street side from setbackFrom up (the mass model of Müller et al. 2006, on the kit's grid).
    auto inSetback = [](const KitUnit& k, int i, int j, int s) {
        if (k.setbackFrom <= 0 || s < k.setbackFrom) return false;
        return ((k.setbackSides & kSidePlusZ) && j == k.cell.y + k.size.y - 1) || ((k.setbackSides & kSideMinusZ) && j == k.cell.y) ||
               ((k.setbackSides & kSidePlusX) && i == k.cell.x + k.size.x - 1) || ((k.setbackSides & kSideMinusX) && i == k.cell.x);
    };
    auto ownerAt = [&](int i, int j, int storey) {
        if (i < 0 || j < 0 || i >= W || j >= D) return -1;
        const int u = owner[khy::toIndex(j * W + i)];
        if (u < 0) return -1;
        const KitUnit& k = plan.units[static_cast<size_t>(u)];
        return k.storeys > storey && !inSetback(k, i, j, storey) ? u : -1;
    };
    auto add = [&](KitRole role, glm::vec2 local, float y, float localYaw, int unit, int storey, uint8_t variant = 0) {
        KitPiece p;
        p.role = role;
        p.pos = kitToWorld(plan, { local.x, y, local.y });
        p.yaw = plan.yaw + localYaw;
        p.unit = unit < 0 ? -1 : unit + firstUnit;
        p.storey = storey;
        p.variant = variant;
        if (unit >= 0) {
            p.style = plan.units[static_cast<size_t>(unit)].style;
            p.kit = static_cast<uint8_t>(plan.units[static_cast<size_t>(unit)].kit);
        }
        out.pieces.push_back(p);
    };
    auto isStreet = [&](int i, int j, glm::ivec2 n) {
        if (plan.frontOnly != glm::ivec2(0)) return n == plan.frontOnly;
        const glm::vec2 mid((static_cast<float>(i) + 0.5f) * M, (static_cast<float>(j) + 0.5f) * M);
        return glm::dot(glm::vec2(n), mid - plan.inside) > 0.0f;
    };
    auto pitched = [&](int u) { return plan.units[static_cast<size_t>(u)].use == KitUse::House; };

    // Each unit's street edges at the ground, in order round it (the door goes on the doorCell-th).
    std::vector<int> streetSeen(plan.units.size(), 0);
    std::vector<glm::vec2> unitFront(plan.units.size(), glm::vec2(0.0f));

    int maxStoreys = 0;
    for (const KitUnit& k : plan.units) maxStoreys = std::max(maxStoreys, k.storeys);
    for (int s = 0; s < maxStoreys; ++s) {
        const float y = static_cast<float>(s) * H;
        for (int j = 0; j < D; ++j)
            for (int i = 0; i < W; ++i) {
                const int u = ownerAt(i, j, s);
                if (u < 0) continue;
                const KitUnit& k = plan.units[static_cast<size_t>(u)];
                // The unit's top here: nothing of it over this cell (its last storey, or a setback's terrace).
                const bool top = ownerAt(i, j, s + 1) != u;
                const glm::vec2 corner(static_cast<float>(i) * M, static_cast<float>(j) * M);
                // A stair's cell: its flight from each storey to the next, no floor over a flight, no ceiling under one.
                // Task 156i: a lift's shaft likewise: its floor at the foot (the car stands there), its ceiling at the top.
                const bool lift = k.elevatorCell == glm::ivec2(i, j);
                const bool stair = k.stairCell == glm::ivec2(i, j) || lift;
                if (!stair || s == 0) add(KitRole::Floor, corner, y + kFloorLift, 0.0f, u, s);
                if (!stair || top) add(KitRole::Ceiling, corner, y + H - kCeilingDrop, 0.0f, u, s);
                if (lift && s == 0) {
                    int open = 0;
                    for (size_t d = 0; d < kDirs.size(); ++d)
                        if (kDirs[d] == k.elevatorOpen) open = static_cast<int>(d);
                    add(KitRole::ElevatorCar, corner, y + kFloorLift, 0.0f, u, s, static_cast<uint8_t>(open));
                }
                if (stair && !lift && !top) {
                    int open = 0;
                    for (size_t d = 0; d < kDirs.size(); ++d)
                        if (kDirs[d] == k.stairOpen) open = static_cast<int>(d);
                    // +4: the last flight (the storey above is the stair's top), railed off up there.
                    const bool last = ownerAt(i, j, s + 2) != u;
                    add(KitRole::Stair, corner, y + kFloorLift, 0.0f, u, s, static_cast<uint8_t>(open + (last ? 4 : 0)));
                }
                for (const glm::ivec2 n : kDirs) {
                    const int v = ownerAt(i + n.x, j + n.y, s);
                    if (v == u) continue;
                    const glm::vec2 pivot = wallPivot(i, j, n);
                    const float yaw = facingDeg(glm::vec2(n));
                    if (v >= 0) {
                        // Between two units: one plain wall, once (seen from the first of the two).
                        if (u < v) add(KitRole::Wall, pivot, y, yaw, u, s);
                        continue;
                    }
                    const bool street = isStreet(i, j, n);
                    const int bay = n.y != 0 ? i : j; // the module's place along its run: windows line up floor over floor
                    KitRole role = KitRole::WallWindow;
                    const bool shopFront = k.use == KitUse::Shop || k.use == KitUse::Office; // a lobby's glass like a shop's
                    if (s == 0 && shopFront) {
                        // Task 156i: on a corner cell only its edge to the street the stair opens to (addStairCores).
                        if (street && k.entryCell == glm::ivec2(i, j) && n == k.stairOpen) {
                            role = KitRole::WallDoor; // the flats' door (task 156c), not one of the shop's
                        } else if (street) {
                            const int at = streetSeen[static_cast<size_t>(u)]++;
                            if (unitFront[static_cast<size_t>(u)] == glm::vec2(0.0f)) unitFront[static_cast<size_t>(u)] = glm::vec2(n);
                            role = at == std::max(0, k.doorCell) ? KitRole::ShopGlassDoor : KitRole::ShopGlass;
                            if (k.use == KitUse::Shop) add(KitRole::Awning, pivot, y, yaw, u, s, static_cast<uint8_t>(k.look % 5));
                        } else {
                            role = KitRole::Wall; // the shop's back room side
                        }
                    } else if (s == 0 && (k.use == KitUse::Cottage || k.use == KitUse::House)) {
                        if (street) {
                            const int at = streetSeen[static_cast<size_t>(u)]++;
                            if (unitFront[static_cast<size_t>(u)] == glm::vec2(0.0f)) unitFront[static_cast<size_t>(u)] = glm::vec2(n);
                            role = at == std::max(0, k.doorCell) ? KitRole::WallDoor : kitWindowFor(k.rhythm, bay, true);
                        } else {
                            role = (i + j) % 2 == 0 ? KitRole::WallWindow : KitRole::Wall;
                        }
                    } else {
                        // Upper floors: the building's window pattern on its street sides, plain windows at the back.
                        role = k.rhythm == 0 && k.use != KitUse::House ? (((k.look + i + j) % 4 == 0) ? KitRole::WallWindowWide : KitRole::WallWindow)
                                                                        : kitWindowFor(k.rhythm, bay, street);
                        if (k.use == KitUse::House && !street && (i + j) % 2 != 0) role = KitRole::Wall;
                        if (street && unitFront[static_cast<size_t>(u)] == glm::vec2(0.0f)) unitFront[static_cast<size_t>(u)] = glm::vec2(n);
                    }
                    // A stair's cell: plain walls round it (no window behind or beside a flight), but its street door.
                    if (stair && role != KitRole::WallDoor && role != KitRole::ShopGlassDoor) role = KitRole::Wall;
                    add(role, pivot, y, yaw, u, s);
                    if (s == 1 && street && shopFront) add(KitRole::Cornice, pivot, y - kCorniceAt, yaw, u, s);
                    if (top && !pitched(u)) add(KitRole::RoofEdge, pivot, y + H + kRoofThickness, yaw, u, s);
                }
                if (top && !pitched(u)) add(KitRole::Roof, corner, y + H, 0.0f, u, s);
            }
        // Pillars on the outside corners (one of the four cells round a grid point built), where the two
        // walls' ends leave a notch; an inside corner (three built) has none.
        for (int b = 0; b <= D; ++b)
            for (int a = 0; a <= W; ++a) {
                int n = 0, any = -1;
                for (const glm::ivec2 c : { glm::ivec2(a - 1, b - 1), glm::ivec2(a, b - 1), glm::ivec2(a - 1, b), glm::ivec2(a, b) }) {
                    const int u = ownerAt(c.x, c.y, s);
                    if (u < 0) continue;
                    ++n;
                    if (any < 0) any = u;
                }
                if (n == 1) add(KitRole::Pillar, { static_cast<float>(a) * M, static_cast<float>(b) * M }, y, 0.0f, any, s);
            }
    }

    // A house's pitched roof: over its whole footprint at its top, the ridge along the plan's x (eaves to
    // the front and back, the gables at the sides), and the two gable ends that close it.
    for (size_t u = 0; u < plan.units.size(); ++u) {
        const KitUnit& k = plan.units[u];
        if (k.use != KitUse::House) continue;
        const float y = static_cast<float>(k.storeys) * H;
        const glm::vec2 lo(static_cast<float>(k.cell.x) * M, static_cast<float>(k.cell.y) * M);
        const glm::vec2 size(static_cast<float>(k.size.x) * M, static_cast<float>(k.size.y) * M);
        const float ridge = 0.5f * size.y * kKitRoofPitch;
        KitPiece roof;
        roof.role = KitRole::GableRoof;
        roof.pos = kitToWorld(plan, { lo.x, y, lo.y });
        roof.yaw = plan.yaw;
        roof.unit = static_cast<int>(u) + firstUnit;
        roof.storey = k.storeys - 1;
        roof.style = k.style;
        roof.variant = static_cast<uint8_t>(k.look % 3);
        roof.size = glm::vec3(size.x, ridge, size.y);
        out.pieces.push_back(roof);
        roof.role = KitRole::GableEnd;
        roof.variant = 0;
        out.pieces.push_back(roof);
    }

    // The rooms: each unit's storeys, inside the walls, facing the unit's street (a setback's storeys
    // are smaller: the row it leaves out isn't in them).
    for (size_t u = 0; u < plan.units.size(); ++u) {
        const KitUnit& k = plan.units[u];
        glm::vec2 front = unitFront[u];
        if (front == glm::vec2(0.0f)) front = plan.frontOnly != glm::ivec2(0) ? glm::vec2(plan.frontOnly) : glm::vec2(0.0f, 1.0f);
        for (int s = 0; s < k.storeys; ++s) {
            glm::ivec2 c0 = k.cell, c1 = k.cell + k.size; // the storey's cells, [c0, c1)
            if (k.setbackFrom > 0 && s >= k.setbackFrom) {
                if (k.setbackSides & kSideMinusX) ++c0.x;
                if (k.setbackSides & kSideMinusZ) ++c0.y;
                if (k.setbackSides & kSidePlusX) --c1.x;
                if (k.setbackSides & kSidePlusZ) --c1.y;
            }
            if (c1.x <= c0.x || c1.y <= c0.y) continue;
            const KitRoom r = kitRoomOver(plan, c0, c1, s, static_cast<int>(u) + firstUnit, front);
            out.rooms.push_back(r);
        }
    }
    return out;
}

} // namespace khy_crowd
