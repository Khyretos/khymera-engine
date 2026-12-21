#include "TownLayout.h"
#include "TownBlueprint.h"

#include "CityKit.h"
#include "FloorPlan.h"
#include "Interiors.h"
#include "RoomClutter.h"
#include "TownGrammar.h"
#include "TownValidate.h"

#include "khy/Index.h"
#include "khy/Random.h"

#include <algorithm>
#include <numeric>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <glm/gtc/constants.hpp>
#include <utility>

namespace khy_crowd {

namespace {

constexpr int kBlockTiles = 6; // pavement ring + 4 x 4 inside
constexpr int kRoadTiles = 2;
constexpr float kPavementTop = 0.03f; // SM_Env_Sidewalk_01's top
// POLYGON_City's offices (task 156h): the files are in centimetres (scale 100 is life size, a 30 m
// tower); at 60 the four quarters make an 18 m tower that stays inside the planters (5.6 m in from
// the kerb on a 30 m block).
constexpr float kOfficeScale = 60.0f;
constexpr float kRingInset = 2.7f;    // the pavement's walking line, from the kerb
constexpr float kRingWidth = 2.6f;    // walkers spread over this much of it
// Where the street lamp's bulb is in its pole's file (SM_Prop_LightPole_Base_01: 6.48 m high, its arm
// reaching 2.31 m along +z), and the rooms' lights under their ceilings, metres above the floor.
constexpr glm::vec3 kStreetBulb(0.0f, 6.15f, 2.05f);
constexpr float kRoomBulb = 2.55f;
constexpr float kPanelAt = 2.9f; // the ceiling's light panel (POLYGON Office, 3 cm thick) just under the ceiling

enum class Block : uint8_t { Shops, Tower, Hall, Park, Plaza, Suburb };

// Degrees that turn a piece's front (+Z) to face `dir` (one of the four axes).
float facing(const glm::vec2& dir) { return glm::degrees(std::atan2(dir.x, dir.y)); }

struct Builder {
    TownLayout out;
    float T = 5.0f;
    int N = 0;          // tiles per side
    float half = 0.0f;
    khy::Rng rng;

    int nextUnit = 0;        // the kit's units so far (TownKit.h): every block's are numbered on
    bool furnishFlats = true;
    bool dressRooms = true; // TownOptions::dress

    explicit Builder(const TownOptions& o)
        : T(o.tile), rng(o.seed), furnishFlats(o.furnishFlats), lampBudget(static_cast<size_t>(std::max(0, o.rules.city.lampBudget))), interiors(&o.rules.interiors), flatTypes(&o.rules.flats.types), editsFor(o.editsFor), townSeed(o.seed) {
        dressRooms = o.dress;
    }

    // Room for the engine's many lights (khy::Lighting::kMaxManyLights, 1024) with 16 to spare for the
    // cottages and a game's own: flats past it stay dark rather than steal a shop's light.
    size_t lampBudget = 1000; // CityRules::lampBudget
    const InteriorRules* interiors = nullptr;
    const std::vector<FlatType>* flatTypes = nullptr; // task 156m
    static constexpr size_t kNoteLimit = 40;
    // The shell and plan checks (TownValidate.h) on one plan: their problems counted and the first noted.
    void checkKit(const KitPlan& plan, const KitBuilt& built, int firstUnit) {
        ++out.check.buildings;
        for (const TownProblem& p : validateKit(plan, built, firstUnit)) {
            ++out.check.shellProblems;
            if (out.check.notes.size() < kNoteLimit) out.check.notes.push_back("building of town unit " + std::to_string(firstUnit) + ": " + describe(p));
        }
    }
    std::function<std::shared_ptr<const khy::blueprint::Edits>(int)> editsFor; // task 158-9b: hand edits laid over each building's plans
    uint64_t townSeed = 0;
    // planUnit until its plans pass validatePlan (the same seed's next draws), at most `tries` times.
    std::vector<StoreyPlan> checkedPlans(const KitPlan& plan, size_t u, const ShopLot* lot, khy::Rng& planRng, int townUnit) {
        constexpr int kTries = 4;
        std::vector<StoreyPlan> plans, fallback;
        int fallbackPassages = -1, fallbackTight = 0;
        for (int t = 0; t < kTries; ++t) {
            plans = planUnit(plan, u, lot, planRng, flatTypes);
            std::vector<TownProblem> bad = validatePlan(plan, u, plans);
            // Task 156i: and every room and floor reached (stairs, lift, hallways).
            std::vector<TownProblem> way = validateCirculation(plan, u, plans);
            // Task 204: and the building rule book (street to every room, the roof, whole flats, room before the stairs).
            int tight = 0;
            for (TownProblem& extra : validateBuildingRules(plan, u, plans)) {
                if (extra.check == "tight stair front") ++tight;
                else way.push_back(std::move(extra));
            }
            // Task 156m: a bedroom people walk through (two doorways) has no room for its bed when small: tried again, the
            // best kept when every try has one.
            const int passages = (bad.empty() && way.empty()) ? bedroomPassages(plans) : 0;
            if (bad.empty() && way.empty() && passages > 0 && t + 1 < kTries) {
                if (fallbackPassages < 0 || passages < fallbackPassages) {
                    fallback = plans;
                    fallbackPassages = passages;
                    fallbackTight = tight;
                }
                continue;
            }
            if (fallbackPassages >= 0 && (!bad.empty() || !way.empty() || passages > fallbackPassages)) {
                plans = fallback;
                bad.clear();
                way.clear();
                tight = fallbackTight;
            }
            if (bad.empty() && way.empty()) {
                if (t > 0) ++out.check.plansRetried;
                out.check.tightStairFronts += tight;
                // After the checks: a hand edit is not the generator's fault. Each building has its own edits (its cells start at 0, 0).
                TownBuilding b;
                b.unit = townUnit;
                b.origin = plan.origin;
                b.yaw = plan.yaw;
                b.doc = buildingBlueprint(plans, townSeed, kKitModule);
                if (editsFor)
                    if (const auto edits = editsFor(townUnit)) b.handEdits = applyBlueprintEdits(plans, townSeed, kKitModule, *edits);
                out.buildings.push_back(std::move(b));
                countCirculation(plan.units[u], plans);
                return plans;
            }
            if (t + 1 == kTries) {
                out.check.planProblems += static_cast<int>(bad.size());
                out.check.circulationProblems += static_cast<int>(way.size());
                out.check.tightStairFronts += tight;
                for (const std::vector<TownProblem>* list : { static_cast<const std::vector<TownProblem>*>(&bad), static_cast<const std::vector<TownProblem>*>(&way) })
                    for (const TownProblem& p : *list)
                        if (out.check.notes.size() < kNoteLimit) out.check.notes.push_back("plans of town unit " + std::to_string(townUnit) + ": " + describe(p));
                countCirculation(plan.units[u], plans);
            }
        }
        return plans;
    }
    // Task 156i: what the town's buildings have to get round them (TownCheck).
    void countCirculation(const KitUnit& k, const std::vector<StoreyPlan>& plans) {
        if (k.storeys >= 2) ++out.check.multiStorey;
        if (k.stairCell.x >= 0) ++out.check.stairs;
        if (k.elevatorCell.x >= 0) ++out.check.lifts;
        for (const StoreyPlan& sp : plans)
            for (const PlanRoom& r : sp.rooms) {
                if (r.kind == RoomKind::Corridor) ++out.check.corridors;
                if (r.kind == RoomKind::Hall || r.kind == RoomKind::Landing) ++out.check.halls;
            }
    }
    bool lampRoom() const { return out.lamps.size() < lampBudget; }

    glm::vec3 tileCentre(int i, int j) const { return { -half + (static_cast<float>(i) + 0.5f) * T, 0.0f, -half + (static_cast<float>(j) + 0.5f) * T }; }
    int add(const std::string& model, glm::vec3 pos, float yaw = 0.0f, float scale = 1.0f) {
        TownPiece p;
        p.model = model;
        p.pos = pos;
        p.yaw = yaw;
        p.scale = scale;
        out.pieces.push_back(p);
        return static_cast<int>(out.pieces.size() - 1);
    }
    int tile(const std::string& model, int i, int j, float yaw = 0.0f) {
        const int k = add(model, tileCentre(i, j), yaw);
        out.pieces[static_cast<size_t>(k)].stretch = true;
        return k;
    }
    void spot(glm::vec3 pos, khy::CrowdAction action, float spread, int capacity, float minStay, float maxStay, float yaw = 0.0f,
              glm::vec3 lookAt = glm::vec3(0.0f), bool faceCentre = false) {
        khy::CrowdSpot s;
        s.pos = pos;
        s.pos.y = kPavementTop;
        s.action = action;
        s.spread = spread;
        s.capacity = capacity;
        s.minStay = minStay;
        s.maxStay = maxStay;
        s.yaw = yaw;
        s.lookAt = lookAt;
        s.faceCentre = faceCentre;
        out.spots.push_back(s);
    }
    // A bench at `pos` facing `dir`, and its two seats (the first's spot index is returned).
    int bench(glm::vec3 pos, glm::vec2 dir) {
        const float yaw = facing(dir);
        add(cityPiece(CityThing::ParkBench), pos, yaw);
        const glm::vec2 side(dir.y, -dir.x);
        for (float s : { -0.5f, 0.5f }) {
            const glm::vec3 seat = pos + glm::vec3(side.x * s + dir.x * 0.12f, 0.0f, side.y * s + dir.y * 0.12f);
            spot(seat, khy::CrowdAction::Sit, 0.0f, 1, 12.0f, 40.0f, glm::radians(yaw));
        }
        return static_cast<int>(out.spots.size()) - 2;
    }
    int lastSpot() const { return static_cast<int>(out.spots.size()) - 1; }
    // Furniture in room `room` (TownLayout::rooms), and its spots: the counter, tables and shelves
    // as `place`'s post and seats (no place: furniture only, a flat's).
    void furnish(TownPlace* place, const Interior& inside, int room) {
        const KitRoom& r = out.rooms[static_cast<size_t>(room)];
        const float yaw = roomYaw(r);
        for (const RoomPiece& rp : inside.pieces) {
            const int k = add(rp.model, roomPoint(r, rp.at, rp.lift), yaw + rp.turn);
            out.pieces[static_cast<size_t>(k)].room = room;
        }
        if (!place) return;
        for (const RoomSpot& rs : inside.spots) {
            out.spots.push_back(roomCrowdSpot(rs, r.mid, yaw));
            const int id = lastSpot();
            if (rs.use == RoomSpot::Use::Post) place->post = id;
            else place->seats.push_back(id);
        }
        place->interior = !inside.spots.empty();
        place->room = room;
    }
    // A unit's floor plans (planUnit) into the town: the walls between its rooms, with their doorways,
    // on each storey, and each room's furniture (upper storeys only when the flats are furnished).
    // `firstRoom`: the unit's ground floor in out.rooms, its storeys after it.
    // `local`: the unit's index in `plan`. Each piece of furniture is kept only when the storey still
    // passes validateFurniture with it (TownValidate.h); one that doesn't is left out and counted.
    void placePlans(const KitPlan& plan, size_t local, int unit, int firstRoom, const std::vector<StoreyPlan>& plans, uint32_t look, bool upper) {
        for (size_t s = 0; s < plans.size(); ++s) {
            const StoreyPlan& sp = plans[s];
            std::vector<PlanFurniture> kept;
            const int room = firstRoom + static_cast<int>(s);
            if (sp.rooms.empty() || room >= static_cast<int>(out.rooms.size())) continue;
            const float y = static_cast<float>(s) * kKitStorey;
            for (const PlanWall& w : sp.walls) {
                if (w.open) continue; // a stair's open side
                KitPiece p;
                p.role = w.lift ? KitRole::ElevatorDoor : w.door ? KitRole::InnerDoor : KitRole::InnerWall;
                // Task 156k: a lift wall always faces its landing (+z away from the shaft): POLYGON Office's
                // carries the shaft's walls behind it, which stood in the landing when the plan's edge
                // was seen from the landing's cell.
                glm::ivec2 cell = w.cell, dir = w.dir;
                if (w.lift && cell != plan.units[local].elevatorCell && cell + dir == plan.units[local].elevatorCell) {
                    cell = w.cell + w.dir;
                    dir = -w.dir;
                }
                const glm::vec2 pivot = kitWallPivot(cell, dir);
                p.pos = kitToWorld(plan, { pivot.x, y, pivot.y });
                p.yaw = plan.yaw + kitFacing(glm::vec2(dir));
                p.unit = unit;
                p.storey = static_cast<int>(s);
                p.variant = w.lift ? 0 : static_cast<uint8_t>(look % 3);
                p.kit = static_cast<uint8_t>(plan.units[local].kit);
                out.kit.push_back(p);
            }
            TownStoreyWalk walkRecord;
            walkRecord.unit = unit;
            walkRecord.storey = static_cast<int>(s);
            walkRecord.origin = plan.origin;
            walkRecord.yaw = plan.yaw;
            walkRecord.floorY = y;
            walkRecord.plan = sp;
            if (s > 0 && !upper) {
                out.walks.push_back(std::move(walkRecord));
                continue;
            }
            const KitRoom& kr = out.rooms[static_cast<size_t>(room)];
            // One piece into the town if the storey passes the furniture checks with it; its index.
            // Task 156m: what can't be walked to on the empty storey (the plan's own problems: none expected), and after
            // each piece: one that leaves more is left out (Kees 2026-12-06: "this is exactly what you need to do every
            // time you place something").
            const InteriorRules::Reach reach = interiors->reach;
            const bool walkCheck = reach != InteriorRules::Reach::None, spots = reach == InteriorRules::Reach::EverySpot;
            const size_t shellWalk = walkCheck ? validateWalk(local, static_cast<int>(s), sp, {}, nullptr, false, spots).size() : 0;
            size_t walkNow = shellWalk;
            out.check.walkShellProblems += static_cast<int>(shellWalk);
            if (shellWalk > 0 && out.check.notes.size() < kNoteLimit)
                for (const TownProblem& p : validateWalk(local, static_cast<int>(s), sp, {}, nullptr, true, spots))
                    out.check.notes.push_back("town " + std::to_string(unit) + " storey " + std::to_string(s) + ": " + describe(p));
            ++out.check.walkStoreys;
            auto keep = [&](const PlanFurniture& f) -> int {
                kept.push_back(f);
                const std::vector<TownProblem> bad = validateFurniture(plan, local, static_cast<int>(s), sp, kept, *interiors);
                if (!bad.empty()) {
                    kept.pop_back();
                    ++out.check.furnitureDropped;
                    if (out.check.notes.size() < kNoteLimit) out.check.notes.push_back("town " + std::to_string(unit) + ": left out " + describe(bad.back()));
                    return -1;
                }
                if (walkCheck && f.lift <= 0.05f) {
                    const size_t walk = validateWalk(local, static_cast<int>(s), sp, kept, nullptr, false, spots).size();
                    if (walk > walkNow) {
                        if (out.check.notes.size() < kNoteLimit) {
                            const std::vector<TownProblem> why = validateWalk(local, static_cast<int>(s), sp, kept, nullptr, true, spots);
                            out.check.notes.push_back("town " + std::to_string(unit) + ": left out " + f.model + ": " + (why.empty() ? std::string("walk") : describe(why.back())));
                        }
                        kept.pop_back();
                        ++out.check.walkDropped;
                        return -1;
                    }
                }
                glm::vec3 at = kitToWorld(plan, { f.at.x, 0.0f, f.at.y });
                at.y = kr.mid.y + f.lift;
                // Only in the storey's lit room (a core's hall beside a shop is not the shop's).
                if (!insideRoom(kr, at, 0.15f)) return -1;
                // A model bigger than the real thing, or turned, is put right by its rule (ModelFit, task 156g).
                const ModelFit* fit = interiors->fitFor(f.model);
                const float turn = fit ? fit->turn : 0.0f, fitScale = fit ? fit->scale : 1.0f;
                const int k = add(f.model, at, plan.yaw + kitFacing(f.facing) + turn, f.scale * fitScale);
                TownPiece& piece = out.pieces[static_cast<size_t>(k)];
                piece.room = room;
                piece.planSize = f.size / std::max(f.scale, 0.01f);
                piece.interior = true;
                piece.preferPack = interiors->pack;
                piece.fitTurn = turn;
                piece.fitScale = fitScale;
                if (fit && fit->stretch) piece.stretchTo = f.size;
                return k;
            };
            const uint32_t storeyLook = look + static_cast<uint32_t>(s) * 13u;
            // Task 156m: the essentials first, room by room in the rules' order (the bed, then the living room, then the
            // bathroom...), then the small things and pictures of every room.
            std::vector<size_t> byOrder(sp.rooms.size());
            std::iota(byOrder.begin(), byOrder.end(), size_t{ 0 });
            std::stable_sort(byOrder.begin(), byOrder.end(), [&](size_t a, size_t b) {
                const RoomRule* ra = interiors->ruleFor(sp.rooms[a].kind);
                const RoomRule* rb = interiors->ruleFor(sp.rooms[b].kind);
                return (ra ? ra->order : 99) < (rb ? rb->order : 99);
            });
            std::vector<std::vector<PlanFurniture>> inRooms(sp.rooms.size());
            for (const size_t r : byOrder) {
                const RoomRule* rule = interiors->ruleFor(sp.rooms[r].kind);
                // Each spot tried with the storey's pieces so far: one that would leave a room or a piece out of reach is
                // passed over for the next best (a bed turned so a long side is free).
                const FurnitureAccept walkable = [&](const std::vector<PlanFurniture>& before, const PlanFurniture& c) {
                    if (!walkCheck || c.lift > 0.05f) return true;
                    std::vector<PlanFurniture> trial = kept;
                    trial.insert(trial.end(), before.begin(), before.end());
                    trial.push_back(c);
                    return validateWalk(local, static_cast<int>(s), sp, trial, nullptr, false, spots).size() <= walkNow;
                };
                for (const PlanFurniture& f : furnishPlan(sp, static_cast<int>(r), storeyLook, *interiors, walkable)) {
                    const int k = keep(f);
                    if (k < 0) continue;
                    inRooms[r].push_back(f);
                    if (rule) placeTops(*rule, f, k, plan, storeyLook + static_cast<uint32_t>(r) * 7u);
                }
            }
            for (size_t r = 0; r < sp.rooms.size(); ++r) {
                if (sp.rooms[r].kind != RoomKind::Bedroom) continue;
                ++out.check.bedrooms;
                if (std::none_of(inRooms[r].begin(), inRooms[r].end(), [](const PlanFurniture& f) { return f.model.find("_Bed_") != std::string::npos; })) {
                    ++out.check.bedroomsWithoutBed;
                    if (out.check.notes.size() < kNoteLimit)
                        out.check.notes.push_back("town " + std::to_string(unit) + " storey " + std::to_string(s) + ": a bedroom of " + std::to_string(sp.rooms[r].cells.size()) + " cells without a bed (" + std::to_string(bedroomPassages({ sp })) + " passage bedrooms on it, rooms" + [&] {
                                                         std::string k;
                                                         for (const PlanRoom& pr : sp.rooms) k += std::string(" ") + roomKindName(pr.kind) + std::to_string(pr.cells.size());
                                                         return k;
                                                     }() + ")");
                }
            }
            for (const size_t r : byOrder) {
                const RoomRule* rule = interiors->ruleFor(sp.rooms[r].kind);
                const std::vector<PlanFurniture>& inRoom = inRooms[r];
                if (!rule || !dressRooms) continue;
                // Task 156d: the small things (RoomClutter.h, by WFC), then pictures on its blank walls.
                const uint64_t seed = static_cast<uint64_t>(storeyLook) * 2654435761ull + r * 977u + static_cast<uint64_t>(unit) * 131u + 7u;
                std::string failure;
                for (const PlanFurniture& f : clutterRoom(sp, static_cast<int>(r), inRoom, *interiors, seed, &failure))
                    if (keep(f) >= 0) ++out.check.clutterPlaced;
                if (!failure.empty()) {
                    ++out.check.clutterFailed;
                    if (out.check.notes.size() < kNoteLimit) out.check.notes.push_back("town " + std::to_string(unit) + ": no clutter in a room: " + failure);
                }
                hangArt(*rule, sp, static_cast<int>(r), kept, plan, kr, room, seed);
            }
            walkNow = walkCheck ? validateWalk(local, static_cast<int>(s), sp, kept, nullptr, false, spots).size() : 0;
            out.check.walkProblems += static_cast<int>(walkNow);
            walkRecord.items = kept;
            out.walks.push_back(std::move(walkRecord));
        }
    }
    // Task 156d: a house's garden things (TownRules.h GardenRules), scattered by WFC (RoomClutter.h) on a
    // 1 m grid over its lot: along the fences and hedges or on the lawn, never on the house, the front
    // garden with its path and gate, the tree or the planter.
    void dressGarden(const GardenRules& rules, const HouseLot& h, glm::vec3 origin, glm::vec2 tree, uint64_t seed) {
        if (rules.items.empty() || rules.maxItems <= 0) return;
        const float M = kKitModule;
        const glm::vec2 lotLo = glm::vec2(h.lotCell) * M, lotHi = glm::vec2(h.lotCell + h.lotSize) * M;
        const glm::vec2 houseLo = glm::vec2(h.cell) * M - glm::vec2(0.7f), houseHi = glm::vec2(h.cell + h.size) * M + glm::vec2(0.7f);
        ScatterGrid g;
        g.cell = 1.0f;
        g.origin = lotLo + glm::vec2(0.2f);
        g.width = static_cast<int>((lotHi.x - lotLo.x - 0.4f) / g.cell);
        g.height = static_cast<int>((lotHi.y - lotLo.y - 0.4f) / g.cell);
        const size_t n = static_cast<size_t>(std::max(0, g.width * g.height));
        g.usable.assign(n, 0);
        g.wall.assign(n, 0);
        g.corner.assign(n, 0);
        g.inward.assign(n, glm::vec2(0.0f, 1.0f));
        g.away.assign(n, glm::vec2(0.0f));
        const glm::vec2 face(h.face);
        for (int y = 0; y < g.height; ++y)
            for (int x = 0; x < g.width; ++x) {
                const size_t i = khy::toIndex(x + y * g.width);
                const glm::vec2 c = g.centre(static_cast<int>(i));
                const bool inHouse = c.x > houseLo.x && c.x < houseHi.x && c.y > houseLo.y && c.y < houseHi.y;
                // The front garden: past the house's front towards its street (the path, the gate, the mailbox).
                const glm::vec2 houseMid = (houseLo + houseHi) * 0.5f, houseHalf = (houseHi - houseLo) * 0.5f;
                const float front = glm::dot(c - houseMid, face) - std::fabs(glm::dot(houseHalf, face));
                if (inHouse || front > -0.2f || glm::length(c - tree) < 2.0f) continue;
                g.usable[i] = 1;
                glm::vec2 in(0.0f);
                if (x == 0) in.x += 1.0f;
                if (x == g.width - 1) in.x -= 1.0f;
                if (y == 0) in.y += 1.0f;
                if (y == g.height - 1) in.y -= 1.0f;
                if (in != glm::vec2(0.0f)) {
                    g.wall[i] = 1;
                    g.corner[i] = in.x != 0.0f && in.y != 0.0f ? 1 : 0;
                    g.inward[i] = in.x != 0.0f ? glm::vec2(in.x, 0.0f) : glm::vec2(0.0f, in.y);
                } else {
                    // On the lawn: facing the house (a deckchair to the sun is a later rule).
                    const glm::vec2 d = houseMid - c;
                    g.inward[i] = std::fabs(d.x) > std::fabs(d.y) ? glm::vec2(glm::sign(d.x), 0.0f) : glm::vec2(0.0f, glm::sign(d.y));
                }
            }
        std::string failure;
        for (const Scattered& s : wfcScatter(g, rules.items, rules.emptyWeight, rules.maxItems, seed, &failure)) {
            const ClutterRule& c = rules.items[static_cast<size_t>(s.item)];
            const int k = add(c.model, origin + glm::vec3(s.at.x, kPavementTop, s.at.y), facing(s.facing));
            out.pieces[static_cast<size_t>(k)].preferPack = interiors ? interiors->pack : std::string();
            ++out.check.gardenItems;
        }
        if (!failure.empty()) ++out.check.clutterFailed;
    }
    // Task 156d: what stands on a piece of furniture's top (TownRules.h TopRule), on that piece (stackOn:
    // at its model's own height), spread along its width.
    void placeTops(const RoomRule& rule, const PlanFurniture& f, int piece, const KitPlan& plan, uint32_t look) {
        if (!dressRooms) return;
        for (const TopRule& t : rule.tops) {
            if (t.on != f.model || t.items.empty() || t.count <= 0) continue;
            const glm::vec2 along(f.facing.y, -f.facing.x);
            const glm::vec3 a3 = kitToWorld(plan, { along.x, 0.0f, along.y }) - kitToWorld(plan, glm::vec3(0.0f));
            const glm::vec3 b3 = kitToWorld(plan, { f.facing.x, 0.0f, f.facing.y }) - kitToWorld(plan, glm::vec3(0.0f));
            const int n = std::min(t.count, 3);
            for (int i = 0; i < n; ++i) {
                const std::string& model = t.items[(look + static_cast<uint32_t>(i)) % t.items.size()];
                const float u = n == 1 ? 0.0f : (static_cast<float>(i) / static_cast<float>(n - 1) - 0.5f) * 0.55f;
                const int k = add(model, glm::vec3(0.0f), plan.yaw + kitFacing(f.facing));
                TownPiece& p = out.pieces[static_cast<size_t>(k)];
                p.stackOn = piece;
                p.pos = out.pieces[static_cast<size_t>(piece)].pos;
                p.nudge = a3 * (u * f.size.x) - b3 * (0.08f * f.size.y);
                p.room = out.pieces[static_cast<size_t>(piece)].room;
                p.interior = true;
                p.preferPack = out.pieces[static_cast<size_t>(piece)].preferPack;
                ++out.check.topsPlaced;
            }
        }
    }
    // Task 156d: pictures (a clock, a mirror) on the room's blank inside walls, the middle of a wall
    // with nothing standing in front of it, at eye height.
    void hangArt(const RoomRule& rule, const StoreyPlan& sp, int r, const std::vector<PlanFurniture>& placed, const KitPlan& plan, const KitRoom& kr, int room,
                 uint64_t seed) {
        if (rule.art.empty() || rule.artCount <= 0) return;
        const PlanRoom& pr = sp.rooms[static_cast<size_t>(r)];
        int hung = 0;
        khy::Rng rngHere(seed ^ 0x9e3779b97f4a7c15ull);
        for (const PlanWall& w : sp.walls) {
            if (hung >= rule.artCount) break;
            if (w.door || w.open) continue;
            // The side of this wall that is the room's.
            glm::ivec2 c = w.cell, n = w.dir;
            if (std::find(pr.cells.begin(), pr.cells.end(), c) == pr.cells.end()) {
                c = w.cell + w.dir;
                n = -w.dir;
                if (std::find(pr.cells.begin(), pr.cells.end(), c) == pr.cells.end()) continue;
            }
            const glm::vec2 mid = (glm::vec2(c) + glm::vec2(0.5f)) * kKitModule + glm::vec2(n) * (0.5f * kKitModule);
            const glm::vec2 inward = -glm::vec2(n);
            const glm::vec2 front = mid + inward * 0.6f;
            bool clear = true;
            for (const PlanFurniture& f : placed) {
                if (f.model.find("Rug") != std::string::npos) continue;
                const glm::vec2 halfHere = std::fabs(f.facing.y) > 0.5f ? f.size * 0.5f : glm::vec2(f.size.y, f.size.x) * 0.5f;
                if (std::fabs(front.x - f.at.x) < halfHere.x + 0.55f && std::fabs(front.y - f.at.y) < halfHere.y + 0.55f) clear = false;
            }
            if (!clear || rngHere.chance(0.25f)) continue;
            const std::string& model = rule.art[rngHere.below(static_cast<uint32_t>(rule.art.size()))];
            const bool clock = model.find("Clock") != std::string::npos;
            glm::vec3 at = kitToWorld(plan, { mid.x + inward.x * 0.1f, 0.0f, mid.y + inward.y * 0.1f });
            at.y = kr.mid.y + (clock ? 1.9f : 1.35f);
            if (!insideRoom(kr, at, 0.05f)) continue;
            const int k = add(model, at, plan.yaw + kitFacing(inward));
            out.pieces[static_cast<size_t>(k)].room = room;
            out.pieces[static_cast<size_t>(k)].interior = true;
            out.pieces[static_cast<size_t>(k)].preferPack = interiors ? interiors->pack : std::string();
            ++hung;
            ++out.check.artHung;
        }
    }
    TownPlace& place(khy::LifePlaceKind kind, glm::vec3 door, int block) {
        TownPlace p;
        p.kind = kind;
        p.door = door;
        p.door.y = kPavementTop;
        p.block = block;
        out.places.push_back(p);
        return out.places.back();
    }
};

} // namespace

bool hidesWithWallsOff(const TownLayout& town, const TownPiece& piece) {
    if (piece.room < 0 || static_cast<size_t>(piece.room) >= town.rooms.size()) return false;
    return town.rooms[static_cast<size_t>(piece.room)].storey > 0 || piece.model.find("Ceiling") != std::string::npos;
}

TownLayout buildTown(const TownOptions& o) {
    Builder b(o);
    const int blocks = std::max(1, o.blocks);
    b.N = blocks * kBlockTiles + (blocks + 1) * kRoadTiles;
    b.out.extent = static_cast<float>(b.N) * b.T;
    b.half = b.out.extent * 0.5f;
    b.out.pavementY = kPavementTop;
    const float T = b.T;
    const int pitch = kBlockTiles + kRoadTiles;

    // Which block is what: the plaza in the middle, the hall and towers at the corners, parks between.
    std::vector<Block> kind(static_cast<size_t>(blocks * blocks), Block::Shops);
    auto kindAt = [&](int bx, int bz) -> Block& { return kind[khy::toIndex(bz * blocks + bx)]; };
    if (blocks >= 3) {
        kindAt(blocks / 2, blocks / 2) = Block::Plaza;
        kindAt(blocks - 1, blocks - 1) = Block::Tower;
        kindAt(0, blocks - 1) = Block::Tower;
        kindAt(blocks / 2 - 1, blocks / 2 + 1) = Block::Park;
        kindAt(blocks / 2 + 1, blocks / 2 - 1) = Block::Park;
        if (o.suburb) {
            // Task 156b: the south edge is the suburb (the town thins out towards the farm and the
            // cottages), and the blocks at its two ends; the hall moves up beside the plaza.
            for (int bx = 0; bx < blocks; ++bx) kindAt(bx, 0) = Block::Suburb;
            kindAt(0, 1) = Block::Suburb;
            kindAt(blocks - 1, 1) = Block::Suburb;
            kindAt(blocks - 1, blocks / 2) = Block::Hall;
            kindAt(blocks / 2, blocks - 1) = Block::Tower; // the third tower: a skyline of three along the north
        } else {
            kindAt(0, 0) = Block::Tower;
            kindAt(blocks - 1, 0) = Block::Hall;
        }
    }
    // How built-up each block is (TownGrammar.h, Parish and Müller's density map): the plaza's middle 1.
    const glm::vec2 densityCentre(static_cast<float>(blocks / 2), static_cast<float>(blocks / 2));
    const float densityRadius = o.rules.city.densityRadius * static_cast<float>(blocks);

    // ---- the ground: roads and pavements, tile by tile
    auto roadPos = [&](int i) { return i < kRoadTiles || (i - kRoadTiles) % pitch >= kBlockTiles; };
    auto local = [&](int i) { return (i - kRoadTiles) % pitch; }; // inside a block: 0..5
    // A crossing's road tiles: beside a block's first or last row (a corner of the block), between two blocks.
    auto crossingRow = [&](int j) { return !roadPos(j) && (local(j) == 0 || local(j) == kBlockTiles - 1); };
    auto innerRoad = [&](int i) { return roadPos(i) && i >= kRoadTiles && i < b.N - kRoadTiles; };
    for (int j = 0; j < b.N; ++j)
        for (int i = 0; i < b.N; ++i) {
            const bool ri = roadPos(i), rj = roadPos(j);
            if (!ri && !rj) {
                b.tile(cityPiece(CityThing::Sidewalk), i, j);
                continue;
            }
            if (ri && rj) {
                b.tile(cityPiece(CityThing::RoadBare), i, j);
                continue;
            }
            // A road running along Z (ri) or along X (rj); zebra crossings where the pavements meet across it.
            if (ri && innerRoad(i) && crossingRow(j)) b.tile(cityPiece(CityThing::Crossing), i, j, 0.0f);
            else if (rj && innerRoad(j) && crossingRow(i)) b.tile(cityPiece(CityThing::Crossing), i, j, 90.0f);
            else b.tile(cityPiece(CityThing::Road), i, j, ri ? 0.0f : 90.0f);
        }

    // ---- each block: its pavement ring's walking line, its buildings, its props and spots
    // Block-local position (metres from the block's corner) to the world.
    std::vector<std::array<uint32_t, 20>> rings(static_cast<size_t>(blocks * blocks));
    auto corner = [&](int bx, int bz) {
        const glm::vec3 c = b.tileCentre(kRoadTiles + bx * pitch, kRoadTiles + bz * pitch);
        return glm::vec3(c.x - T * 0.5f, 0.0f, c.z - T * 0.5f);
    };
    const float side = static_cast<float>(kBlockTiles) * T; // 30 m
    auto ringCoord = [&](int k) { return std::clamp(T * 0.5f + T * static_cast<float>(k), kRingInset, side - kRingInset); };
    auto at = [&](int bx, int bz, float lx, float lz) {
        const glm::vec3 c = corner(bx, bz);
        return glm::vec3(c.x + lx, kPavementTop, c.z + lz);
    };
    khy::CrowdWalkMap& map = b.out.map;
    for (int bz = 0; bz < blocks; ++bz)
        for (int bx = 0; bx < blocks; ++bx) {
            // The ring: 20 nodes, tile by tile round the block (south side west to east, then up the east...).
            std::array<uint32_t, 20>& ring = rings[khy::toIndex(bz * blocks + bx)];
            int n = 0;
            for (int k = 0; k < 6; ++k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, ringCoord(k), kRingInset), kRingWidth);
            for (int k = 1; k < 6; ++k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, side - kRingInset, ringCoord(k)), kRingWidth);
            for (int k = 4; k >= 0; --k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, ringCoord(k), side - kRingInset), kRingWidth);
            for (int k = 4; k >= 1; --k) ring[static_cast<size_t>(n++)] = map.addNode(at(bx, bz, kRingInset, ringCoord(k)), kRingWidth);
            for (int k = 0; k < 20; ++k) map.link(ring[static_cast<size_t>(k)], ring[static_cast<size_t>((k + 1) % 20)]);
        }
    // Ring node at block-local tile (lx, lz) on the ring.
    auto ringNode = [&](int bx, int bz, int lx, int lz) -> uint32_t {
        const std::array<uint32_t, 20>& ring = rings[khy::toIndex(bz * blocks + bx)];
        if (lz == 0) return ring[static_cast<size_t>(lx)];
        if (lx == 5) return ring[khy::toIndex(5 + lz)];
        if (lz == 5) return ring[khy::toIndex(10 + (5 - lx))];
        return ring[khy::toIndex(15 + (5 - lz))];
    };
    // Crossings at every corner, to the next block east (walking along X: light group 0) and north (group 1).
    for (int bz = 0; bz < blocks; ++bz)
        for (int bx = 0; bx < blocks; ++bx) {
            if (bx + 1 < blocks)
                for (int lz : { 0, 5 }) map.link(ringNode(bx, bz, 5, lz), ringNode(bx + 1, bz, 0, lz), 0);
            if (bz + 1 < blocks)
                for (int lx : { 0, 5 }) map.link(ringNode(bx, bz, lx, 5), ringNode(bx, bz + 1, lx, 0), 1);
        }

    const std::array<std::string, 3> trees{ cityPiece(CityThing::Tree1), cityPiece(CityThing::Tree2), cityPiece(CityThing::Tree3) };
    for (int bz = 0; bz < blocks; ++bz)
        for (int bx = 0; bx < blocks; ++bx) {
            const Block k = kindAt(bx, bz);
            const glm::vec3 mid = at(bx, bz, side * 0.5f, side * 0.5f);
            // The four sides: outward direction, and block-local point on the kerb line at distance d along it.
            struct Side {
                glm::vec2 out;
                std::function<glm::vec3(float along, float in)> p;
            };
            const std::array<Side, 4> sides{ {
                { { 0, -1 }, [&, bx, bz](float a, float in) { return at(bx, bz, a, in); } },
                { { 1, 0 }, [&, bx, bz](float a, float in) { return at(bx, bz, side - in, a); } },
                { { 0, 1 }, [&, bx, bz](float a, float in) { return at(bx, bz, side - a, side - in); } },
                { { -1, 0 }, [&, bx, bz](float a, float in) { return at(bx, bz, in, side - a); } },
            } };
            // Kerb-side props along the ring: lamps, trees, bins, a hydrant; benches facing the walkway.
            for (int s = 0; s < 4; ++s) {
                const Side& sd = sides[static_cast<size_t>(s)];
                const glm::vec2 in(-sd.out.x, -sd.out.y);
                for (float along : { 7.5f, 22.5f }) {
                    TownLamp lamp;
                    lamp.kind = TownLamp::Kind::Street;
                    lamp.piece = b.add(cityPiece(CityThing::StreetLamp), sd.p(along, 0.45f), facing(sd.out) + 90.0f);
                    lamp.pos = kStreetBulb;
                    b.out.lamps.push_back(lamp);
                }
                if (k != Block::Plaza) b.add(trees[b.rng.below(3)], sd.p(15.0f, 0.8f), b.rng.range(0.0f, 360.0f));
                b.add(b.rng.chance(0.5f) ? cityPiece(CityThing::Bin1) : cityPiece(CityThing::Bin2), sd.p(10.6f, 0.5f), facing(in));
                if (s == 0 || s == 2) b.add(cityPiece(CityThing::Hydrant), sd.p(19.5f, 0.45f), facing(in));
                if (s == 1) b.add(cityPiece(CityThing::Mailbox), sd.p(12.0f, 0.5f), facing(in));
                if (k != Block::Suburb) b.bench(sd.p(18.0f, 0.62f), in);
                else b.add(trees[b.rng.below(3)], sd.p(25.5f, 0.8f), b.rng.range(0.0f, 360.0f)); // a quieter street: trees, no benches
                // Crossing lights at the corners where people cross.
                // Crossing lights at the corners: a pole, its walk-light box and the lens that turns red or green.
                // Sides 0 and 2 face roads along X (crossed walking along Z: group 1), sides 1 and 3 the others.
                {
                    const glm::vec3 pole = sd.p(2.0f, 0.35f);
                    const float yaw = facing(sd.out);
                    b.add(cityPiece(CityThing::PostLamp), pole, yaw);
                    const int box = b.add(cityPiece(CityThing::CrossLights), pole + glm::vec3(0.0f, kPavementTop, 0.0f), yaw);
                    b.out.pieces[static_cast<size_t>(box)].keepPivot = true;
                    // From its pivot the box's face (0.46 x 0.40) is at x 0.24, y 2.65, facing +z at
                    // z 0.28 (its clamp round the pole at z 0): the lens sits on that face.
                    const float r = glm::radians(yaw);
                    const glm::vec2 faceAt(0.24f, 0.292f); // x, z
                    const glm::vec3 lens(faceAt.x * std::cos(r) + faceAt.y * std::sin(r), 2.65f + kPavementTop, -faceAt.x * std::sin(r) + faceAt.y * std::cos(r));
                    b.out.signals.push_back({ pole + lens, yaw, (s == 0 || s == 2) ? 1 : 0 });
                }
                // A chat on the pavement now and then.
                if (k != Block::Suburb) b.spot(sd.p(5.0f, kRingInset), khy::CrowdAction::Talk, 0.7f, 3, 10.0f, 30.0f, 0.0f, glm::vec3(0.0f), true);
                if (s == 0 && (bx + bz) % 2 == 0 && (k != Block::Suburb || bx == blocks / 2)) {
                    b.add(cityPiece(CityThing::BusStop), sd.p(25.0f, 0.75f), facing(in));
                    b.spot(sd.p(25.0f, 2.3f), khy::CrowdAction::Idle, 1.4f, 5, 15.0f, 45.0f, 0.0f, sd.p(25.0f, -3.0f));
                    b.place(khy::LifePlaceKind::BusStop, sd.p(25.0f, kRingInset), bz * blocks + bx);
                }
            }
            // Task 206: a regional pack with bike paths: one beside the road along each side of the block, on the road's half of the
            // kerb (the pavement and its walking line stay as they were), drawn as a flat strip and kept as data.
            if (const RegionalPack* regional = findRegionalPack(o.region); regional && regional->name != "none") {
                const float w = regional->bikePathWidth;
                khy::Rng unused(1);
                for (const RegionalBikePath& rp : regionalBlock(*regional, unused, side).bikePaths) {
                    const glm::vec3 a = at(bx, bz, rp.from.x, rp.from.y), c = at(bx, bz, rp.to.x, rp.to.y);
                    TownBikePath path;
                    path.from = a;
                    path.to = c;
                    path.width = w;
                    b.out.bikePaths.push_back(path);
                    ++b.out.check.bikePaths;
                    KitPiece strip;
                    strip.role = KitRole::Lawn;
                    strip.variant = 1; // the path's colour
                    const glm::vec2 lo(std::min(rp.from.x, rp.to.x), std::min(rp.from.y, rp.to.y)), hi(std::max(rp.from.x, rp.to.x), std::max(rp.from.y, rp.to.y));
                    const bool alongX = hi.x - lo.x > hi.y - lo.y;
                    const glm::vec2 corner0 = alongX ? glm::vec2(lo.x, lo.y - 0.5f * w) : glm::vec2(lo.x - 0.5f * w, lo.y);
                    strip.pos = at(bx, bz, corner0.x, corner0.y);
                    strip.pos.y = -0.004f;
                    strip.size = alongX ? glm::vec3(hi.x - lo.x, 0.016f, w) : glm::vec3(w, 0.016f, hi.y - lo.y);
                    b.out.kit.push_back(strip);
                }
            }
            switch (k) {
            case Block::Shops: {
                // Lots round a courtyard (TownGrammar.h, task 156b): corners 2 or 3 cells a side and taller,
                // the sides between them split into lots 2 to 4 cells wide, heights from how built-up the
                // block is, the top floor stepped back on the tallest. Each lot is a shop with flats over it,
                // built from the modular kit (TownKit.h): glass and a door to the street, plain walls at the
                // back, windows round the flats in the building's own pattern, its own wall colour.
                // KHY_TOWN_VARIED=0: task 133's ring of twelve 2 x 2 shops, one roofline a block.
                const int floors = b.rng.range(1, 4);
                const float density = blockDensity(glm::vec2(static_cast<float>(bx), static_cast<float>(bz)), densityCentre, densityRadius);
                // Task 156i, the districts (Kees 2026-11-15: "a suburban area, a city area, a shopping district"):
                // the blocks beside the plaza are the shopping streets, low, their shop fronts from POLYGON
                // Shopping Plaza; the north row, between the towers, the office district, tall, in
                // POLYGON Office with a lobby and a lift; the rest the centre's shops with flats over them.
                FacadeKit district = FacadeKit::Shops;
                if (o.rules.city.districts && o.varied && blocks >= 3) {
                    auto beside = [&](Block want) {
                        for (const glm::ivec2 d : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                            const int nx = bx + d.x, nz = bz + d.y;
                            if (nx >= 0 && nz >= 0 && nx < blocks && nz < blocks && kindAt(nx, nz) == want) return true;
                        }
                        return false;
                    };
                    if (beside(Block::Plaza)) district = FacadeKit::Mall;
                    else if (bz == blocks - 1) district = FacadeKit::Office;
                }
                const bool offices = district == FacadeKit::Office;
                const ShopRules& lotRules = district == FacadeKit::Mall ? o.rules.shopping : offices ? o.rules.offices : o.rules.shops;
                std::vector<ShopLot> lots = shopsBlockLots(b.rng, density, o.varied, floors, lotRules);
                for (ShopLot& lot : lots) {
                    lot.unit.kit = district;
                    if (offices) lot.unit.use = KitUse::Office;
                    if (offices && lotRules.flatsOnTop > 0 && lot.unit.storeys >= lotRules.flatsOnTopFrom)
                        lot.unit.flatsFrom = std::max(2, lot.unit.storeys - lotRules.flatsOnTop);
                }
                ++b.out.check.districtBlocks[static_cast<size_t>(district)];
                if (o.plans && o.varied) { // stair cores (task 156c), from their own generator
                    khy::Rng cores(o.seed * 6364136223846793005ull + static_cast<uint64_t>(bz * blocks + bx) * 1442695040888963407ull + 1u);
                    addStairCores(lots, cores, o.rules.flats);
                }
                // What each shop sells: its own generator, so the town's buildings stay as they were.
                khy::Rng trade(o.seed * 7919u + static_cast<uint64_t>(bz * blocks + bx));
                KitPlan plan;
                plan.origin = at(bx, bz, 0.0f, 0.0f);
                plan.origin.y = kPavementTop;
                plan.cells = glm::ivec2(kBlockCells);
                plan.inside = glm::vec2(side * 0.5f);
                struct Unit {
                    khy::LifePlaceKind sells;
                    glm::vec3 front; // its street side's middle on the pavement's walking line
                    glm::vec2 out;
                };
                std::vector<Unit> units;
                for (const ShopLot& lot : lots) {
                    plan.units.push_back(lot.unit);
                    // Its first street side (south, east, north, west) and the middle of that frontage.
                    const glm::vec2 lo = glm::vec2(lot.unit.cell) * kKitModule, hi = glm::vec2(lot.unit.cell + lot.unit.size) * kKitModule;
                    glm::vec2 outDir(0.0f, -1.0f), midHere((lo.x + hi.x) * 0.5f, kRingInset), wall((lo.x + hi.x) * 0.5f, lo.y);
                    if (lot.streetSides & kSideMinusZ) {
                    } else if (lot.streetSides & kSidePlusX) {
                        outDir = { 1.0f, 0.0f };
                        midHere = { side - kRingInset, (lo.y + hi.y) * 0.5f };
                        wall = { hi.x, midHere.y };
                    } else if (lot.streetSides & kSidePlusZ) {
                        outDir = { 0.0f, 1.0f };
                        midHere = { (lo.x + hi.x) * 0.5f, side - kRingInset };
                        wall = { midHere.x, hi.y };
                    } else {
                        outDir = { -1.0f, 0.0f };
                        midHere = { kRingInset, (lo.y + hi.y) * 0.5f };
                        wall = { lo.x, midHere.y };
                    }
                    const uint32_t roll = trade.below(100);
                    const khy::LifePlaceKind sells = offices      ? khy::LifePlaceKind::Office
                                                     : lot.corner ? khy::LifePlaceKind::CornerShop
                                                     : roll < 55 ? khy::LifePlaceKind::Shop
                                                     : roll < 72 ? khy::LifePlaceKind::Bakery
                                                                 : khy::LifePlaceKind::Cafe;
                    units.push_back({ sells, at(bx, bz, midHere.x, midHere.y), outDir });
                    // People stop to look in the window.
                    if (!lot.corner && b.rng.chance(0.6f) && !offices) {
                        const glm::vec3 stand = at(bx, bz, midHere.x - outDir.x * 1.0f, midHere.y - outDir.y * 1.0f);
                        const glm::vec3 window = at(bx, bz, wall.x - outDir.x * 0.3f, wall.y - outDir.y * 0.3f) + glm::vec3(0, 1.4f, 0);
                        b.spot(stand, khy::CrowdAction::Idle, 0.6f, 2, 5.0f, 18.0f, 0.0f, window);
                    }
                }
                const int firstUnit = b.nextUnit;
                b.nextUnit += static_cast<int>(plan.units.size());
                KitBuilt built = buildKit(plan, firstUnit);
                b.checkKit(plan, built, firstUnit);
                const int firstRoom = static_cast<int>(b.out.rooms.size());
                b.out.kit.insert(b.out.kit.end(), built.pieces.begin(), built.pieces.end());
                b.out.rooms.insert(b.out.rooms.end(), built.rooms.begin(), built.rooms.end());
                int roomAt = firstRoom; // each unit's rooms follow the last's, a storey each
                for (size_t u = 0; u < units.size(); ++u) {
                    const KitUnit& ku = plan.units[u];
                    // The shop's door: on the pavement's walking line in front of its door's wall.
                    glm::vec3 door = units[u].front;
                    for (const KitPiece& kp : built.pieces)
                        if (kp.unit == firstUnit + static_cast<int>(u) && kp.role == KitRole::ShopGlassDoor) {
                            const float a = glm::radians(kp.yaw);
                            const glm::vec3 wallMid = kp.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (kKitModule * 0.5f);
                            const glm::vec3 n(std::sin(a), 0.0f, std::cos(a));
                            door = wallMid + n * (T - kRingInset);
                            break;
                        }
                    const int shopRoom = roomAt;
                    roomAt += ku.storeys;
                    // Its floor plans (task 156c); a core takes its column off the shop's room.
                    std::vector<StoreyPlan> plans;
                    if (o.plans) {
                        khy::Rng planRng(o.seed * 104729u + static_cast<uint64_t>(firstUnit + static_cast<int>(u)) * 7919u + 3u);
                        plans = b.checkedPlans(plan, u, &lots[u], planRng, firstUnit + static_cast<int>(u));
                        if (lots[u].coreLo.x >= 0) {
                            glm::ivec2 c0 = ku.cell, c1 = ku.cell + ku.size;
                            const bool alongX = (lots[u].streetSides & (kSideMinusZ | kSidePlusZ)) != 0;
                            // Task 156i: and the lift's column beside it (the shop's box is the part that is
                            // a whole rectangle; the cells round the lift stay its floor).
                            const int frontage = alongX ? ku.size.x : ku.size.y;
                            const bool lift = ku.elevatorCell.x >= 0;
                            // A 2-cell front with a lift (an office): the core's column, and the lift's row at
                            // the back of the other.
                            const bool liftRow = lift && frontage < 3;
                            const int take = lift && !liftRow ? 2 : 1;
                            if (alongX && lots[u].coreLo.x == c0.x) c0.x += take;
                            else if (alongX) c1.x -= take;
                            else if (lots[u].coreLo.y == c0.y) c0.y += take;
                            else c1.y -= take;
                            if (liftRow) {
                                const glm::ivec2 toStreet = lotStreetDir(lots[u].streetSides);
                                if (toStreet.y > 0) c0.y += 1;
                                else if (toStreet.y < 0) c1.y -= 1;
                                else if (toStreet.x > 0) c0.x += 1;
                                else c1.x -= 1;
                            }
                            KitRoom& shop = b.out.rooms[static_cast<size_t>(shopRoom)];
                            // Facing the street the core is cut along (lotStreetDir): a corner shop's other
                            // street would have been a front only one or two cells deep.
                            shop = kitRoomOver(plan, c0, c1, 0, shop.unit, glm::vec2(lotStreetDir(lots[u].streetSides)));
                        }
                    }
                    const uint32_t placeIndex = static_cast<uint32_t>(b.out.places.size());
                    {
                        TownPlace& sold = b.place(units[u].sells, door, bz * blocks + bx);
                        // An office's lobby: its reception desk (shopInterior), and the plan's hall furniture.
                        b.furnish(&sold, shopInterior(units[u].sells, b.out.rooms[static_cast<size_t>(shopRoom)].half), shopRoom);
                        const int officeStoreys = ku.flatsFrom > 0 ? ku.flatsFrom : ku.storeys;
                        if (offices) sold.desks = std::max(4, (officeStoreys - 1) * ku.size.x * ku.size.y / 3); // TownLife's office workers
                    }
                    TownLamp shopLight;
                    shopLight.kind = TownLamp::Kind::Shop;
                    shopLight.room = shopRoom;
                    shopLight.place = static_cast<int>(placeIndex);
                    shopLight.pos = roomPoint(b.out.rooms[static_cast<size_t>(shopRoom)], { 0.0f, 0.0f }, kRoomBulb);
                    b.out.lamps.push_back(shopLight);
                    b.add("SM_Bld_Ceiling_Panel_Light_01", roomPoint(b.out.rooms[static_cast<size_t>(shopRoom)], { 0.0f, 0.0f }, kPanelAt), roomYaw(b.out.rooms[static_cast<size_t>(shopRoom)]));
                    b.out.pieces.back().room = shopRoom;
                    // The flats over it: households by the floor's size (three on a 5 x 5 m floor), lit in the evening.
                    TownPlace& home = b.place(khy::LifePlaceKind::Home, units[u].front + glm::vec3(units[u].out.y, 0.0f, -units[u].out.x) * 1.2f, bz * blocks + bx);
                    home.homes = 0;
                    for (int f = 1; f < ku.storeys; ++f) {
                        const int room = shopRoom + f;
                        const KitRoom& kr = b.out.rooms[static_cast<size_t>(room)];
                        const float area = 4.0f * (kr.half.x + kKitWallHalf) * (kr.half.y + kKitWallHalf);
                        if (!offices || (ku.flatsFrom > 0 && f >= ku.flatsFrom)) home.homes += std::max(1, static_cast<int>(std::lround(area * 3.0f / 25.0f)));
                        const uint32_t look = b.furnishFlats ? b.rng.below(1000) : 0u; // drawn as before, so the town stays the same
                        if (b.furnishFlats && !o.plans) b.furnish(nullptr, flatInterior(look), room);
                        if (!b.lampRoom()) continue;
                        TownLamp flat;
                        flat.kind = TownLamp::Kind::Flat;
                        flat.room = room;
                        flat.pos = roomPoint(kr, { 0.0f, 0.0f }, kRoomBulb);
                        flat.on = b.rng.range(16.5f, 19.5f);
                        flat.off = std::fmod(b.rng.range(21.5f, 25.5f), 24.0f);
                        b.out.lamps.push_back(flat);
                    }
                    // Offices over the lobby: nobody lives there (their lights are the offices'), but in the
                    // flats on a tower's top storeys (task 156j, ShopRules::flatsOnTop).
                    if (!plans.empty()) {
                        b.placePlans(plan, u, firstUnit + static_cast<int>(u), shopRoom, plans, static_cast<uint32_t>(ku.look) * 31u + static_cast<uint32_t>(u), b.furnishFlats);
                        // The flats' own street door, when they have a core: their household comes and goes by it.
                        for (const KitPiece& kp : built.pieces)
                            if (kp.unit == firstUnit + static_cast<int>(u) && kp.role == KitRole::WallDoor && kp.storey == 0) {
                                const float a = glm::radians(kp.yaw);
                                const glm::vec3 wallMid = kp.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (kKitModule * 0.5f);
                                home.door = wallMid + glm::vec3(std::sin(a), 0.0f, std::cos(a)) * (T - kRingInset);
                                home.door.y = kPavementTop;
                                break;
                            }
                    }
                }
                // The courtyard: a tree in its middle (the lots leave at least 2 x 2 cells there), out of the
                // walkers' way (nobody goes in). The old ring's courtyard has room for two, in its corners.
                if (o.varied) {
                    // Drawn either way, so turning the tree off leaves the rest of the town as it was.
                    const std::string& tree = trees[b.rng.below(3)];
                    const float turn = b.rng.range(0.0f, 360.0f);
                    if (o.rules.city.courtyardTree) b.add(tree, at(bx, bz, side * 0.5f, side * 0.5f), turn);
                }
                else
                    for (const glm::vec2& c : { glm::vec2(12.0f, 12.0f), glm::vec2(18.0f, 18.0f) }) b.add(trees[b.rng.below(3)], at(bx, bz, c.x, c.y), b.rng.range(0.0f, 360.0f));
                break;
            }
            case Block::Suburb: {
                // Four detached houses (TownGrammar.h, task 156b), one in each quarter, each facing one of
                // its two streets: a front garden with a fence, its gate and a path to the door, a lawn
                // round the house, hedges between the gardens, a tree at the back. Built from the kit
                // (TownKit.h) like the shops: every room whole, a pitched roof over the top floor.
                const glm::vec3 origin = at(bx, bz, 0.0f, 0.0f);
                // Task 206: a regional pack lays the block out its own way (rows of joined houses, yards, bike paths); without one
                // the four detached houses of task 156b, drawn exactly as before.
                std::vector<HouseLot> blockLots;
                std::vector<uint8_t> parking;
                const RegionalPack* pack = findRegionalPack(o.region);
                if (pack && pack->name != "none") {
                    khy::Rng regionRng(o.seed * 2862933555777941757ull + static_cast<uint64_t>(bz * blocks + bx) * 3037000493ull + 5u);
                    const RegionalBlock rb = regionalBlock(*pack, regionRng, side);
                    ++b.out.check.regionalBlocks;
                    for (const TownProblem& p : validateRegionalBlock(*pack, rb, side)) {
                        ++b.out.check.regionalProblems;
                        if (b.out.check.notes.size() < 40) b.out.check.notes.push_back("regional block " + std::to_string(bz * blocks + bx) + ": " + describe(p));
                    }
                    for (const RegionalHouse& rh : rb.houses) {
                        blockLots.push_back(rh.lot);
                        parking.push_back(rh.parking ? 1 : 0);
                        ++b.out.check.rowHouses;
                    }
                } else {
                    blockLots = suburbBlockLots(b.rng, o.rules.houses);
                    parking.assign(blockLots.size(), 0);
                }
                for (size_t houseNo = 0; houseNo < blockLots.size(); ++houseNo) {
                    const HouseLot& h = blockLots[houseNo];
                    KitPlan plan = housePlan(h, origin, o.rules.houses);
                    if (!o.plans) plan.units[0].stairCell = glm::ivec2(-1); // task 156b's houses: no stair
                    const int unit = b.nextUnit++;
                    const KitBuilt built = buildKit(plan, unit);
                    b.checkKit(plan, built, unit);
                    const int firstRoom = static_cast<int>(b.out.rooms.size());
                    b.out.kit.insert(b.out.kit.end(), built.pieces.begin(), built.pieces.end());
                    b.out.rooms.insert(b.out.rooms.end(), built.rooms.begin(), built.rooms.end());
                    // The door's wall: where the path and the gate go.
                    glm::vec3 doorMid = kitToWorld(plan, { (static_cast<float>(h.doorCell) + 0.5f) * kKitModule, 0.0f, static_cast<float>(plan.cells.y) * kKitModule });
                    for (const KitPiece& kp : built.pieces)
                        if (kp.role == KitRole::WallDoor) {
                            const float a = glm::radians(kp.yaw);
                            doorMid = kp.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (kKitModule * 0.5f);
                        }
                    const glm::vec2 face(h.face);
                    const glm::vec2 lotLo = glm::vec2(h.lotCell) * kKitModule, lotHi = glm::vec2(h.lotCell + h.lotSize) * kKitModule;
                    auto garden = [&](KitRole role, glm::vec3 pos, float yaw, glm::vec3 size, uint8_t variant) {
                        KitPiece g;
                        g.role = role;
                        g.pos = pos;
                        g.yaw = yaw;
                        g.unit = unit;
                        g.size = size;
                        g.variant = variant;
                        b.out.kit.push_back(g);
                    };
                    // The lawn over the whole lot (the house's floor stands on it), and the path on it.
                    // Kees's standing rule (task 162b, khy/Ground.h): a base plane sits a little under what is
                    // placed on it, about 2 cm at street distances, or the two fight. The lawn's top at
                    // 0.004 m: 2.4 cm over the town's ground (-0.02), 2 cm under the path and the floors.
                    garden(KitRole::Lawn, origin + glm::vec3(lotLo.x, -0.006f, lotLo.y), 0.0f, glm::vec3(lotHi.x - lotLo.x, 0.01f, lotHi.y - lotLo.y), 0);
                    if (parking[houseNo]) {
                        // Task 206: a paved front yard (a parking spot) instead of a lawn: the strip between the lot's street edge and the house.
                        const float houseLo = static_cast<float>(h.cell.y) * kKitModule, houseHi = static_cast<float>(h.cell.y + h.size.y) * kKitModule;
                        const float z0 = h.face.y < 0 ? lotLo.y : houseHi, z1 = h.face.y < 0 ? houseLo : lotHi.y;
                        garden(KitRole::Lawn, origin + glm::vec3(lotLo.x, -0.002f, z0), 0.0f, glm::vec3(lotHi.x - lotLo.x, 0.02f, z1 - z0), 1);
                    }
                    {
                        const float yaw = glm::degrees(std::atan2(face.x, face.y));
                        const glm::vec3 across(std::cos(glm::radians(yaw)), 0.0f, -std::sin(glm::radians(yaw)));
                        garden(KitRole::Lawn, doorMid - across * 0.6f + glm::vec3(0.0f, -0.002f, 0.0f), yaw, glm::vec3(1.2f, 0.026f, kKitModule + 0.2f), 1); // top 0.024
                    }
                    // The lot's edges, module by module (block-local cells): the fence along the street it
                    // faces with a gap for the gate, a hedge along its other street, and the hedges
                    // between gardens (each once: on the edges looking +x or +z from the lot).
                    auto edgeRow = [&](glm::ivec2 n, KitRole role, bool gate) {
                        const glm::ivec2 c0 = h.lotCell, c1 = h.lotCell + h.lotSize;
                        for (int kHere = 0; kHere < (n.y != 0 ? h.lotSize.x : h.lotSize.y); ++kHere) {
                            const int i = n.y != 0 ? c0.x + kHere : (n.x < 0 ? c0.x : c1.x - 1);
                            const int j = n.x != 0 ? c0.y + kHere : (n.y < 0 ? c0.y : c1.y - 1);
                            const float M = kKitModule, x0 = static_cast<float>(i) * M, z0 = static_cast<float>(j) * M;
                            glm::vec2 pivot = n.y > 0 ? glm::vec2(x0, z0 + M) : n.y < 0 ? glm::vec2(x0 + M, z0) : n.x > 0 ? glm::vec2(x0 + M, z0 + M) : glm::vec2(x0, z0);
                            const glm::vec2 modMid = glm::vec2(x0 + 0.5f * M, z0 + 0.5f * M);
                            const glm::vec3 doorLocal = doorMid - origin;
                            // Where the house's own wall stands on the lot's edge, it is the edge (no hedge through it).
                            if (i >= h.cell.x && i < h.cell.x + h.size.x && j >= h.cell.y && j < h.cell.y + h.size.y) continue;
                            if (gate && glm::length(glm::vec2(n.x != 0 ? 0.0f : modMid.x - doorLocal.x, n.y != 0 ? 0.0f : modMid.y - doorLocal.z)) < 0.5f * M) continue;
                            garden(role, origin + glm::vec3(pivot.x, 0.0f, pivot.y), facing(glm::vec2(n)), glm::vec3(0.0f), static_cast<uint8_t>(h.look % 2));
                        }
                    };
                    const bool southOrNorth = h.face.y != 0;
                    const glm::ivec2 otherStreet = southOrNorth ? glm::ivec2(h.lotCell.x == kBuildFirst ? -1 : 1, 0) : glm::ivec2(0, h.lotCell.y == kBuildFirst ? -1 : 1);
                    edgeRow(h.face, KitRole::Fence, true);
                    edgeRow(otherStreet, KitRole::Hedge, false);
                    for (const glm::ivec2 n : { glm::ivec2(1, 0), glm::ivec2(0, 1) }) {
                        const bool inner = (n.x > 0 && h.lotCell.x == kBuildFirst) || (n.y > 0 && h.lotCell.y == kBuildFirst);
                        if (inner) edgeRow(n, KitRole::Hedge, false);
                    }
                    // A tree in the back garden's inner corner (always clear of the house), a planter by
                    // the house, a mailbox at the gate.
                    const glm::vec2 innerCorner(h.lotCell.x == kBuildFirst ? lotHi.x - 1.4f : lotLo.x + 1.4f, h.lotCell.y == kBuildFirst ? lotHi.y - 1.4f : lotLo.y + 1.4f);
                    b.add(trees[b.rng.below(3)], origin + glm::vec3(innerCorner.x, kPavementTop, innerCorner.y), b.rng.range(0.0f, 360.0f));
                    if (b.rng.chance(0.6f)) {
                        const glm::vec2 boxAt(h.lotCell.x == kBuildFirst ? lotLo.x + 1.25f : lotHi.x - 1.25f, innerCorner.y);
                        b.add("SM_Env_Gardenbox_Single_01", origin + glm::vec3(boxAt.x, kPavementTop, boxAt.y), facing(-face));
                    }
                    const glm::vec2 gateLocal = glm::vec2(doorMid.x - origin.x, doorMid.z - origin.z) + face * (kKitModule - 0.1f);
                    const glm::vec3 across(face.y, 0.0f, -face.x);
                    b.add(cityPiece(CityThing::Mailbox), origin + glm::vec3(gateLocal.x, kPavementTop, gateLocal.y) + across * 1.0f + glm::vec3(face.x, 0.0f, face.y) * 0.35f, facing(face));
                    if (o.dress) b.dressGarden(o.rules.gardens, h, origin, innerCorner, o.seed * 6364136223846793005ull + static_cast<uint64_t>(unit) * 1442695040888963407ull);
                    // The household: its door on the pavement's walking line in front of the gate.
                    const glm::vec2 onLine = gateLocal + face * (T - kRingInset + 0.1f); // the lot's edge is a tile (5 m) in from the kerb
                    TownPlace& home = b.place(khy::LifePlaceKind::Home, origin + glm::vec3(onLine.x, 0.0f, onLine.y), bz * blocks + bx);
                    home.homes = 1;
                    // Inside: the ground floor's living room (a cottage's for a 7.5 m front, a flat's for 5 m),
                    // a flat's room upstairs; each lit in the evening.
                    if (o.plans) {
                        khy::Rng planRng(o.seed * 104729u + static_cast<uint64_t>(unit) * 7919u + 3u);
                        b.placePlans(plan, 0, unit, firstRoom, b.checkedPlans(plan, 0, nullptr, planRng, unit), h.look, b.furnishFlats);
                    }
                    for (int f = 0; f < h.storeys; ++f) {
                        const int room = firstRoom + f;
                        const Interior inside = f == 0 && h.size.x + h.size.y >= 5 ? cottageInterior() : flatInterior(h.look + static_cast<uint32_t>(f) * 7u);
                        if (!o.plans && (b.furnishFlats || f == 0)) b.furnish(nullptr, inside, room);
                        if (!b.lampRoom()) continue;
                        TownLamp lamp;
                        lamp.kind = TownLamp::Kind::Flat;
                        lamp.room = room;
                        lamp.pos = roomPoint(b.out.rooms[static_cast<size_t>(room)], { 0.0f, 0.0f }, kRoomBulb);
                        lamp.on = b.rng.range(16.5f, 19.5f);
                        lamp.off = std::fmod(b.rng.range(21.5f, 25.5f), 24.0f);
                        b.out.lamps.push_back(lamp);
                    }
                }
                break;
            }
            case Block::Tower: {
                glm::vec3 pos = mid;
                pos.y = kPavementTop;
                // POLYGON_City's office files are a quarter of the tower each (task 156h, soucouyant's
                // khy_model_info: SM_Bld_OfficeSquare_01 spans x 0..15, z -15..0 m at scale 100, two walls
                // meeting at the corner, pivot at the tower's middle): four copies turned round the pivot
                // make it, its roof quarters on top. One alone stood as two loose glass walls.
                const bool square = b.rng.chance(0.5f);
                const std::string& wall = square ? cityPiece(CityThing::OfficeSquare) : cityPiece(CityThing::OfficeOld);
                // Task 156i: the old office's own roof file draws a pyramid in each quarter (four peaks, a
                // pinwheel: PC batch 17); both towers take the square office's flat roof quarter, the old
                // one's a little larger (its walls reach 0.16 of the file's units, the roof 0.15).
                const std::string& roof = cityPiece(CityThing::OfficeSquareRoof);
                const float roofScale = square ? kOfficeScale : kOfficeScale * (0.16f / 0.15f);
                const float turn = 90.0f * static_cast<float>(b.rng.below(4));
                for (int q = 0; q < 4; ++q) {
                    const float yaw = turn + 90.0f * static_cast<float>(q);
                    const int w = b.add(wall, pos, yaw, kOfficeScale);
                    b.out.pieces[static_cast<size_t>(w)].keepPivot = true;
                    const int r = b.add(roof, pos, yaw, roofScale);
                    b.out.pieces[static_cast<size_t>(r)].keepPivot = true;
                    b.out.pieces[static_cast<size_t>(r)].stackOn = w;
                }
                b.place(khy::LifePlaceKind::Office, sides[0].p(15.0f, kRingInset), bz * blocks + bx);
                for (int s = 0; s < 4; ++s) {
                    const Side& sd = sides[static_cast<size_t>(s)];
                    b.add(cityPiece(CityThing::Planter1), sd.p(10.0f, 5.6f), facing(sd.out));
                    b.add(cityPiece(CityThing::Planter1), sd.p(20.0f, 5.6f), facing(sd.out));
                    b.spot(sd.p(15.0f, 4.2f), khy::CrowdAction::Talk, 0.9f, 4, 10.0f, 30.0f, 0.0f, glm::vec3(0.0f), true);
                }
                break;
            }
            case Block::Hall: {
                glm::vec3 pos = mid;
                pos.y = kPavementTop;
                b.add(cityPiece(CityThing::CityHall), pos, 0.0f, 100.0f);
                b.place(khy::LifePlaceKind::CityHall, sides[0].p(15.0f, kRingInset), bz * blocks + bx);
                b.spot(sides[0].p(15.0f, 4.0f), khy::CrowdAction::Cheer, 2.0f, 10, 10.0f, 30.0f, 0.0f, mid + glm::vec3(0, 3.0f, 0));
                break;
            }
            case Block::Park:
            case Block::Plaza: {
                // Paths: a 4 x 4 grid of nodes inside, joined to the ring.
                std::array<std::array<uint32_t, 4>, 4> inner{};
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i)
                        inner[static_cast<size_t>(j)][static_cast<size_t>(i)] =
                            map.addNode(at(bx, bz, T * (static_cast<float>(i) + 1.5f), T * (static_cast<float>(j) + 1.5f)), 3.0f);
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i) {
                        const uint32_t n = inner[static_cast<size_t>(j)][static_cast<size_t>(i)];
                        if (i + 1 < 4) map.link(n, inner[static_cast<size_t>(j)][khy::toIndex(i + 1)]);
                        if (j + 1 < 4) map.link(n, inner[khy::toIndex(j + 1)][static_cast<size_t>(i)]);
                    }
                for (int t = 0; t < 4; ++t) {
                    map.link(inner[0][static_cast<size_t>(t)], ringNode(bx, bz, t + 1, 0));
                    map.link(inner[3][static_cast<size_t>(t)], ringNode(bx, bz, t + 1, 5));
                    map.link(inner[static_cast<size_t>(t)][0], ringNode(bx, bz, 0, t + 1));
                    map.link(inner[static_cast<size_t>(t)][3], ringNode(bx, bz, 5, t + 1));
                }
                if (k == Block::Park) {
                    // Trees between the paths, benches facing them, a few groups chatting on the grass.
                    for (float tx : { 10.0f, 20.0f })
                        for (float tz : { 10.0f, 20.0f }) b.add(trees[b.rng.below(3)], at(bx, bz, tx, tz), b.rng.range(0.0f, 360.0f));
                    // (The paths run along 7.5, 12.5, 17.5 and 22.5 m: everything else stands between them.)
                    const int b1 = b.bench(at(bx, bz, 10.0f, 15.0f), { 1, 0 });
                    const int b2 = b.bench(at(bx, bz, 20.0f, 15.0f), { -1, 0 });
                    b.add(cityPiece(CityThing::PotPlant2), at(bx, bz, 15.0f, 15.0f), 0.0f);
                    b.spot(at(bx, bz, 15.0f, 10.0f), khy::CrowdAction::Talk, 1.0f, 4, 10.0f, 35.0f, 0.0f, glm::vec3(0.0f), true);
                    const int chat = b.lastSpot();
                    b.spot(at(bx, bz, 15.0f, 20.0f), khy::CrowdAction::Dance, 1.6f, 6, 10.0f, 30.0f);
                    TownPlace& park = b.place(khy::LifePlaceKind::Park, at(bx, bz, 7.5f, 7.5f), bz * blocks + bx);
                    park.seats = { b1, b1 + 1, b2, b2 + 1, chat, b.lastSpot() };
                } else {
                    // The plaza: a busker and an audience, a hot dog stand, tables under umbrellas, benches.
                    b.out.plaza = mid;
                    const glm::vec3 busker = at(bx, bz, 15.0f, 15.0f);
                    // The busker's pitch is the busker's (khy::LifeSim sends them at noon); the audience gathers while they play.
                    b.spot(busker, khy::CrowdAction::Dance, 0.0f, 1, 30.0f, 90.0f, 0.0f);
                    const int pitchSpot = b.lastSpot();
                    b.out.spots.back().staffOnly = true;
                    b.spot(busker + glm::vec3(0, 0, -4.5f), khy::CrowdAction::Cheer, 2.6f, 16, 10.0f, 40.0f, 0.0f, busker + glm::vec3(0, 1.2f, 0));
                    b.out.spots.back().needs = pitchSpot;
                    const int audience = b.lastSpot();
                    b.add(cityPiece(CityThing::HotdogStand), at(bx, bz, 8.0f, 22.0f), 180.0f);
                    // Behind the stand, its vendor; in front, the queue (only while someone is serving).
                    b.spot(at(bx, bz, 8.0f, 23.4f), khy::CrowdAction::Idle, 0.0f, 1, 30.0f, 90.0f, 0.0f, at(bx, bz, 8.0f, 19.0f) + glm::vec3(0, 1.6f, 0));
                    const int vendor = b.lastSpot();
                    b.out.spots.back().staffOnly = true;
                    b.spot(at(bx, bz, 8.0f, 19.0f), khy::CrowdAction::Idle, 1.0f, 4, 6.0f, 20.0f, 0.0f, at(bx, bz, 8.0f, 22.0f) + glm::vec3(0, 1.2f, 0));
                    b.out.spots.back().needs = vendor;
                    TownPlace& stand = b.place(khy::LifePlaceKind::Plaza, at(bx, bz, 7.5f, 17.5f), bz * blocks + bx);
                    stand.post = vendor;
                    stand.seats = { b.lastSpot() };
                    TownPlace& plaza = b.place(khy::LifePlaceKind::Plaza, at(bx, bz, 15.0f, 12.5f), bz * blocks + bx);
                    plaza.post = pitchSpot;
                    plaza.seats = { audience };
                    for (const glm::vec2& p : { glm::vec2(20.5f, 21.0f), glm::vec2(23.0f, 9.0f) }) {
                        const glm::vec3 c = at(bx, bz, p.x, p.y);
                        b.add(cityPiece(CityThing::PicnicTable), c, 0.0f);
                        // A café parasol (POLYGON Shops) through the table, 2.6 m tall. Without that pack,
                        // City's walking umbrella (1.6 m across, its crook at the bottom), open and upright
                        // at 1.8x: a 2.9 m parasol whose stick stands on the table, its rim about 2.8 m up.
                        const int parasol = b.add("SM_Prop_Cafe_Parasol_01", c, 0.0f);
                        TownPiece& pp = b.out.pieces[static_cast<size_t>(parasol)];
                        pp.fitHeight = 2.6f;
                        pp.fallback = "SM_Prop_Umbrella_01";
                        pp.fallbackScale = 1.8f;
                        pp.fallbackLift = 1.01f;
                        // People out for lunch or a coffee sit here (the plaza's seats, khy::LifeSim).
                        for (float sx : { -0.55f, 0.55f })
                            for (float sz : { -0.62f, 0.62f }) {
                                b.spot(c + glm::vec3(sx, 0.0f, sz), khy::CrowdAction::SitTalk, 0.0f, 1, 15.0f, 45.0f, sz > 0.0f ? glm::pi<float>() : 0.0f);
                                b.out.places.back().seats.push_back(b.lastSpot());
                            }
                    }
                    for (const int seat : { b.bench(at(bx, bz, 7.5f, 9.0f), { 0, 1 }), b.bench(at(bx, bz, 22.5f, 15.5f), { -1, 0 }) })
                        for (int half = 0; half < 2; ++half) b.out.places.back().seats.push_back(seat + half);
                    for (float t : { 6.5f, 23.5f }) b.add(cityPiece(CityThing::Planter2), at(bx, bz, t, 6.5f), 0.0f);
                    b.add(cityPiece(CityThing::PotPlant1), at(bx, bz, 6.5f, 23.5f), 0.0f);
                    b.add(cityPiece(CityThing::PotPlant1), at(bx, bz, 23.5f, 23.5f), 0.0f);
                }
                break;
            }
            }
        }

    // The street-level camera: along the pavement of the road north of the second row, west to east, and back along the next.
    const int row = std::min(1, blocks - 1);
    // In the first lane (3.5 m from the kerb): clear of the lamps' arms and the corner poles.
    const float zA = corner(0, row).z + side + 3.5f;
    const float zB = corner(0, std::min(row + 1, blocks - 1)).z + side + 3.5f;
    b.out.streetPath = { glm::vec3(-b.half + 14.0f, kPavementTop + 1.7f, zA), glm::vec3(b.half - 14.0f, kPavementTop + 1.7f, zA),
                         glm::vec3(b.half - 14.0f, kPavementTop + 1.7f, zB), glm::vec3(-b.half + 14.0f, kPavementTop + 1.7f, zB) };
    if (o.suburb && blocks >= 3) {
        const float zN = corner(0, 0).z + side + 3.5f, zS = corner(0, 0).z - 3.5f;
        b.out.suburbPath = { glm::vec3(-b.half + 14.0f, kPavementTop + 1.7f, zN), glm::vec3(b.half - 14.0f, kPavementTop + 1.7f, zN),
                             glm::vec3(b.half - 14.0f, kPavementTop + 1.7f, zS), glm::vec3(-b.half + 14.0f, kPavementTop + 1.7f, zS) };
    }
    if (o.suburb && blocks >= 3) {
        const glm::vec3 c = corner(blocks / 2, 0);
        b.out.suburbBlock = glm::vec3(c.x + side * 0.5f, kPavementTop, c.z + side * 0.5f);
        b.out.suburbBlockSide = side;
    }
    if (blocks < 3) b.out.plaza = glm::vec3(0.0f, kPavementTop, 0.0f);
    return std::move(b.out);
}

} // namespace khy_crowd
