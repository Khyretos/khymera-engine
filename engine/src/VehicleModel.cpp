// Credit: original (finding a vehicle's wheels by the part names the art packs use).
#include "khy/VehicleModel.h"

#include "khy/Text.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace khy {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

struct Bounds {
    glm::vec3 lo{1e9f}, hi{-1e9f};
    void add(const glm::vec3& p) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    void add(const ModelMesh& m) {
        for (const ModelVertex& v : m.vertices) add(v.position);
    }
    bool empty() const { return lo.x > hi.x; }
    glm::vec3 middle() const { return (lo + hi) * 0.5f; }
};

// A model with the same materials and none of the meshes yet.
ModelData emptyLike(const ModelData& m) {
    ModelData out;
    out.sourcePath = m.sourcePath;
    out.splitPart = true; // no impostor card of the whole file for it
    out.materials = m.materials;
    return out;
}

// No seat part: the hips this far below a steering wheel's middle and this far behind it (a seated adult's lap to the
// wheel; G670).
constexpr float kSeatBelowWheel = 0.45f;
constexpr float kSeatBehindWheel = 0.40f;

// G668 (the Pickup, KD G671: feet 0.81 m and legs 0.71 m through its shell at every scale): a low cab's feet. The feet
// went to the body's lowest point (its chassis, 0.28 m), which hips 0.90 m up could reach, so the legs went straight
// down through the cab's floor. Now, when the legs can reach that low, the feet stand on the floor under them, this far
// ahead of the hips (a car's hip point to its pedals), and the hips sit at least this far over that floor.
constexpr float kCabFeetAhead = 0.75f;
constexpr float kCabHipsOverFloor = 0.28f;
// m a seated rider's legs reach down from the hips; a body bottom further down than this is out of their reach
constexpr float kCabLegReach = 0.85f;

// The highest face of `meshes` straight under (x, z) between heights lo and hi, into `y`; false when there is none.
bool floorUnder(const std::vector<ModelMesh>& meshes, float x, float z, float lo, float hi, float& y) {
    bool found = false;
    for (const ModelMesh& m : meshes) {
        const size_t n = m.indices.empty() ? m.vertices.size() : m.indices.size();
        auto at = [&m](size_t k) -> const glm::vec3& { return m.vertices[m.indices.empty() ? k : size_t(m.indices[k])].position; };
        for (size_t k = 0; k + 2 < n; k += 3) {
            const glm::vec3 &a = at(k), &b = at(k + 1), &c = at(k + 2);
            const float d = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
            if (std::abs(d) < 1e-8f) continue; // an upright face: nothing to stand on
            const float wa = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / d;
            const float wb = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / d;
            const float wc = 1.0f - wa - wb;
            if (wa < 0.0f || wb < 0.0f || wc < 0.0f) continue;
            const float h = wa * a.y + wb * b.y + wc * c.y;
            if (h < lo || h > hi || (found && h <= y)) continue;
            y = h;
            found = true;
        }
    }
    return found;
}

// G668: the feet on a low cab's floor (see kCabFeetAhead), the hips raised over it; false (nothing changed) when the
// legs can't reach the body's bottom (a truck's high cab: the feet hang as before) or no floor is found under the feet.
// KHY_RIDER_CAB_FLOOR=0 = before.
bool cabFeet(const std::vector<ModelMesh>& meshes, float bottom, glm::vec3& seat, glm::vec3& feet) {
    static const bool on = !(std::getenv("KHY_RIDER_CAB_FLOOR") && std::getenv("KHY_RIDER_CAB_FLOOR")[0] == '0');
    if (!on || seat.y - (bottom + 0.05f) > kCabLegReach) return false;
    const float z = seat.z + kCabFeetAhead;
    float floor = 0.0f;
    bool found = false;
    for (const float x : { seat.x, seat.x + 0.14f, seat.x - 0.14f }) { // between the feet, then each foot
        float y = 0.0f;
        if (floorUnder(meshes, x, z, seat.y - kCabLegReach, seat.y - 0.05f, y) && (!found || y > floor)) { floor = y; found = true; }
    }
    if (!found || floor < bottom + 0.15f) return false; // only the chassis under them: no cab floor
    seat.y = std::max(seat.y, floor + kCabHipsOverFloor);
    feet = glm::vec3(seat.x, floor + 0.03f, z); // the sole just on it (the ankle goes 0.08 over this point)
    return true;
}

// A car's seats are often one part, backrests and all: the driver's cushion is on the left (+X) of the front row
// (the front 0.8 m of it), its top in the front half of that, where there is no backrest.
glm::vec3 driverSeat(const std::vector<const ModelMesh*>& parts, const Bounds& all) {
    Bounds row;
    for (const ModelMesh* m : parts)
        for (const ModelVertex& v : m->vertices)
            if (v.position.x > 0.05f && v.position.z >= all.hi.z - 0.8f) row.add(v.position);
    if (row.empty()) return glm::vec3(all.middle().x, all.lo.y + 0.3f * (all.hi.y - all.lo.y), all.middle().z);
    const float middle = row.middle().z;
    float top = row.lo.y;
    for (const ModelMesh* m : parts)
        for (const ModelVertex& v : m->vertices)
            if (v.position.x > 0.05f && v.position.z >= middle) top = std::max(top, v.position.y);
    return glm::vec3(row.middle().x, top, middle);
}

// A handlebar part reaches down to its clamp, so its middle is below the grips: the hands go where its outer ends
// are (the outermost fifth each side).
void gripsOf(const std::vector<const ModelMesh*>& parts, float middle, float half, glm::vec3& handle, float& reach) {
    glm::vec3 sum(0.0f);
    float out = 0.0f;
    size_t n = 0;
    for (const ModelMesh* m : parts)
        for (const ModelVertex& v : m->vertices)
            if (std::abs(v.position.x - middle) >= 0.8f * half) {
                sum += v.position;
                out += std::abs(v.position.x - middle);
                ++n;
            }
    if (!n) return;
    handle = glm::vec3(middle, sum.y / float(n), sum.z / float(n));
    reach = std::max(0.15f, out / float(n) - 0.01f);
}

// No seat part and no steering wheel (G670, BUILD be78b53e6: the mini loader's, cherry picker's and excavators' riders
// sat on the body outside the cab): the cab is where the glass is. Its windows' middle, the hips this far under their
// lowest edge (a seated adult's sill is at the chest). False when the model has no glass.
constexpr float kSeatBelowGlass = 0.55f;
bool glassSeat(const std::vector<ModelMesh>& meshes, const std::vector<ModelMaterial>& materials, float floorY, glm::vec3& seat) {
    std::vector<bool> isGlass(materials.size(), false);
    for (int m : vehicleGlassMaterials(materials)) isGlass[static_cast<size_t>(m)] = true;
    Bounds glass;
    // (a glass material, or a part named so: POLYGON_Construction's SK_Veh_*_Glass parts use the pack's atlas, not a
    // glass material, so 90c59844e6 found none; BUILD dfa439c21 seat lines)
    for (const ModelMesh& m : meshes) {
        const std::string name = lower(m.name);
        if ((m.material < isGlass.size() && isGlass[m.material]) || name.find("glass") != std::string::npos ||
            name.find("window") != std::string::npos)
            glass.add(m);
    }
    if (glass.empty()) return false;
    seat = glm::vec3(glass.middle().x, std::max(floorY + 0.3f, glass.lo.y - kSeatBelowGlass), glass.middle().z);
    return true;
}

// No seat part and no steering wheel, but joysticks (G670, BUILD dfa439c21: Synty's mini loader, bulldozer and cherry
// picker have "Joystick" parts and no seat): the operator's hands are on them, so the hips are this far under the
// lowest one's foot and this far behind their middle. Only the joysticks within kJoystickGroup of the lowest count (a
// cherry picker has more up in its cage).
constexpr float kSeatBelowJoystick = 0.20f;
constexpr float kSeatBehindJoystick = 0.25f;
constexpr float kJoystickGroup = 1.2f;
bool joystickSeat(const std::vector<ModelMesh>& meshes, float floorY, glm::vec3& seat) {
    std::vector<Bounds> sticks;
    for (const ModelMesh& m : meshes)
        if (lower(m.name).find("joystick") != std::string::npos) {
            Bounds b;
            b.add(m);
            if (!b.empty()) sticks.push_back(b);
        }
    if (sticks.empty()) return false;
    const auto low = std::min_element(sticks.begin(), sticks.end(), [](const Bounds& a, const Bounds& b) { return a.lo.y < b.lo.y; });
    const glm::vec3 at = low->middle();
    Bounds group;
    for (const Bounds& b : sticks)
        if (glm::length(b.middle() - at) <= kJoystickGroup) group.add(b.lo), group.add(b.hi);
    seat = glm::vec3(group.middle().x, std::max(floorY + 0.3f, group.lo.y - kSeatBelowJoystick), group.middle().z - kSeatBehindJoystick);
    return true;
}

// A digger with no seat, wheel, joystick or glass part, only its turning upper body ("Top", G670: Synty's excavators):
// the cab is the left (+X) front of it; the hips this far over its foot, a quarter of its width in from its left side
// and a quarter of its length back from its front.
constexpr float kSeatOverTop = 0.45f;
bool topSeat(const std::vector<ModelMesh>& meshes, glm::vec3& seat) {
    Bounds top;
    for (const ModelMesh& m : meshes)
        if (lower(m.name).find("top") != std::string::npos) top.add(m);
    if (top.empty()) return false;
    const glm::vec3 size = top.hi - top.lo;
    seat = glm::vec3(top.hi.x - 0.25f * size.x, top.lo.y + kSeatOverTop, top.hi.z - 0.25f * size.z);
    return true;
}

} // namespace

// A vehicle built along X: its body is longer along X than along Z, or (a truck whose cab hangs over) its wheels lie
// further apart along X. A trailer with two axles close together has its wheels wider apart than long, so the body
// decides. The front is the steering wheel's end; without one, the end away from the wheels when they sit well off the
// middle (a trailer's wheels are at its back, its drawbar in front); else +X. Gives the degrees to turn it about Y so it
// faces +Z (+90: +X to +Z, -90: -X to +Z), or 0.
static float sidewaysTurn(const ModelData& model) {
    Bounds wheels, steering, all;
    for (const ModelMesh& m : model.meshes) {
        if (m.vertices.empty()) continue;
        all.add(m);
        const std::string name = lower(m.name);
        if (name.find("wheel") != std::string::npos && name.find("steering") == std::string::npos) wheels.add(m);
        else if (name.find("steering") != std::string::npos) steering.add(m);
    }
    if (wheels.empty()) return 0.0f;
    const glm::vec3 size = wheels.hi - wheels.lo, body = all.hi - all.lo;
    // (the wheels only count when the body is not clearly longer along Z: once turned, a tandem trailer's wheels are
    // still wider apart than long, and it must not be turned again)
    const bool alongX = body.x > body.z * 1.2f || (size.x > size.z * 1.2f && body.x >= body.z);
    if (!alongX) return 0.0f;
    float frontX = 1.0f;
    if (!steering.empty()) frontX = steering.middle().x >= wheels.middle().x ? 1.0f : -1.0f;
    else if (std::abs(wheels.middle().x - all.middle().x) > 0.15f * body.x) frontX = wheels.middle().x < all.middle().x ? 1.0f : -1.0f;
    return frontX > 0.0f ? 90.0f : -90.0f;
}

bool splitVehicleModel(const ModelData& model, VehicleModelParts& out, std::string* why) {
    if (!model.isSkinned()) {
        if (const float turn = sidewaysTurn(model); turn != 0.0f) {
            // +90: (x, z) -> (-z, x), the +X end to +Z; -90: (x, z) -> (z, -x)
            ModelData turnedModel = model;
            const float s = turn > 0.0f ? 1.0f : -1.0f;
            auto spin = [s](const glm::vec3& v) { return glm::vec3(-s * v.z, v.y, s * v.x); };
            for (ModelMesh& m : turnedModel.meshes)
                for (ModelVertex& v : m.vertices) { v.position = spin(v.position); v.normal = spin(v.normal); }
            const bool ok = splitVehicleModel(turnedModel, out, why);
            out.turned = turn;
            return ok;
        }
    }
    out = VehicleModelParts{};
    auto fail = [why](const std::string& text) {
        if (why) *why = text;
        return false;
    };
    if (model.isSkinned()) return fail("a vehicle model with a skeleton is not taken apart: use one with its wheels as separate parts");
    out.body = emptyLike(model);
    // Wheel parts, grouped by where they sit: a wheel made of several parts (tyre, rim) stays one wheel.
    struct Wheel {
        Bounds box;
        std::vector<const ModelMesh*> parts;
    };
    std::vector<Wheel> found;
    Bounds body, seat, handle;
    std::vector<const ModelMesh*> seatParts, handleParts;
    for (const ModelMesh& m : model.meshes) {
        if (m.vertices.empty()) continue;
        const std::string name = lower(m.name);
        if (name.find("wheel") != std::string::npos && name.find("steering") == std::string::npos) {
            Bounds b;
            b.add(m);
            auto same = std::find_if(found.begin(), found.end(), [&](const Wheel& w) {
                const glm::vec3 d = w.box.middle() - b.middle();
                return std::abs(d.x) < 0.15f && std::abs(d.z) < 0.25f;
            });
            if (same == found.end()) same = found.insert(found.end(), Wheel{});
            same->parts.push_back(&m);
            same->box.add(m);
            continue;
        }
        if (name.find("kickstand") != std::string::npos) continue; // up while you ride
        out.body.meshes.push_back(m);
        body.add(m);
        if (name.find("seat") != std::string::npos) seat.add(m), seatParts.push_back(&m);
        // "Handlebar", "SteeringWheel", Synty's "SteeringW"
        if (name.find("handlebar") != std::string::npos || name.find("steering") != std::string::npos) handle.add(m), handleParts.push_back(&m);
    }
    // (6: a three-axle truck, POLYGON_Construction's SK_Veh_Truck_01: Wheel_fl/fr, ml/mr, rl/rr; G673)
    if (found.size() != 2 && found.size() != 4 && found.size() != 6)
        return fail("found " + std::to_string(found.size()) + " wheel parts (names with \"wheel\"): a bike needs 2, a car 4, a truck 6");
    if (body.empty()) return fail("the model is all wheels: it has no body");
    // Front first (+Z); in a car, left (+X) before right.
    std::sort(found.begin(), found.end(), [&](const Wheel& a, const Wheel& b) {
        const glm::vec3 pa = a.box.middle(), pb = b.box.middle();
        if (std::abs(pa.z - pb.z) < 0.3f) return pa.x > pb.x; // one axle (a car's, a trailer's): left first
        return pa.z > pb.z;
    });
    for (const Wheel& w : found) {
        const glm::vec3 centre = w.box.middle(), size = w.box.hi - w.box.lo;
        ModelData wheel = emptyLike(model);
        for (const ModelMesh* m : w.parts) {
            ModelMesh moved = *m;
            for (ModelVertex& v : moved.vertices) v.position -= centre;
            wheel.meshes.push_back(std::move(moved));
        }
        wheel.boundsMin = w.box.lo - centre;
        wheel.boundsMax = w.box.hi - centre;
        out.wheels.push_back(std::move(wheel));
        out.centres.push_back(centre);
        out.radius.push_back(std::max(0.05f, 0.5f * std::max(size.y, size.z)));
        out.width.push_back(std::max(0.02f, size.x));
    }
    out.boundsMin = out.body.boundsMin = body.lo;
    out.boundsMax = out.body.boundsMax = body.hi;
    {
        // A trailer's drawbar eye: the body's front 15 cm, the middle of what is there.
        Bounds tip;
        for (const ModelMesh& m : out.body.meshes)
            for (const ModelVertex& v : m.vertices)
                if (v.position.z >= body.hi.z - 0.15f) tip.add(v.position);
        float wheelY = 0.0f;
        for (const glm::vec3& c : out.centres) wheelY += c.y / float(out.centres.size());
        out.drawbar = tip.empty() ? glm::vec3(body.middle().x, wheelY, body.hi.z) : glm::vec3(tip.middle().x, tip.middle().y, body.hi.z);
        out.hitch = glm::vec3(body.middle().x, wheelY + 0.1f, body.lo.z - 0.05f); // a tow ball under the back bumper
    }
    if (!seat.empty() && out.bike())
        out.seat = glm::vec3(seat.middle().x, seat.hi.y, seat.middle().z); // a saddle: on top of it
    else if (!seat.empty())
        out.seat = driverSeat(seatParts, seat);
    else if (out.bike())
        out.seat = glm::vec3(0.0f, body.lo.y + 0.8f * (body.hi.y - body.lo.y), body.middle().z - 0.1f * (body.hi.z - body.lo.z));
    else if (!handle.empty()) // G670: no seat part, a steering wheel: the driver sits behind it (a truck's cab is at its
        // front, so the body's middle put the rider behind the cab, outside it; BUILD 15ad44dee)
    {
        out.seat = glm::vec3(handle.middle().x, std::max(body.lo.y, handle.middle().y - kSeatBelowWheel),
                             handle.middle().z - kSeatBehindWheel);
        out.hasFeet = cabFeet(out.body.meshes, body.lo.y, out.seat, out.feet);
    }
    else if (joystickSeat(out.body.meshes, body.lo.y, out.seat)) {
        // (no wheel: behind its joysticks)
    } else if (glassSeat(out.body.meshes, model.materials, body.lo.y, out.seat)) {
        // (a cab with levers, not a wheel: under its windows)
    } else // the driver, left of the middle
        out.seat = glm::vec3(0.25f * (body.hi.x - body.lo.x), body.lo.y + 0.4f * (body.hi.y - body.lo.y), body.middle().z);
    if (!handle.empty()) {
        out.hasHandle = true;
        out.handle = handle.middle();
        const float half = 0.5f * (handle.hi.x - handle.lo.x);
        out.handleReach = out.bike() ? std::max(0.15f, half - 0.06f) : std::max(0.1f, half * 0.9f);
        if (out.bike()) gripsOf(handleParts, handle.middle().x, half, out.handle, out.handleReach);
    }
    return true;
}

bool splitTrackedModel(const ModelData& model, const VehicleTracks& tracks, VehicleModelParts& out, std::string* why) {
    out = VehicleModelParts{};
    auto fail = [why](const std::string& text) {
        if (why) *why = text;
        return false;
    };
    if (model.isSkinned()) return fail("a vehicle model with a skeleton is not taken apart: use one with its parts separate");
    Bounds all;
    for (const ModelMesh& m : model.meshes)
        if (!m.vertices.empty()) all.add(m);
    if (all.empty()) return fail("the model has no parts");
    // Facing +Z: the turn asked, else a body longer along X faces its +X end (Synty's SK_Veh_Excavator_02: its arm along +X)
    float turn = tracks.turn > 0.0f ? 90.0f : (tracks.turn < 0.0f ? -90.0f : 0.0f); // (a quarter turn either way only)
    if (turn == 0.0f) {
        const glm::vec3 size = all.hi - all.lo;
        if (size.x > size.z * 1.2f) turn = 90.0f;
    }
    out.body = emptyLike(model);
    const float s = turn > 0.0f ? 1.0f : -1.0f;
    auto spin = [s](const glm::vec3& v) { return glm::vec3(-s * v.z, v.y, s * v.x); };
    Bounds body, seat;
    std::vector<const ModelMesh*> seatParts;
    for (const ModelMesh& m : model.meshes) {
        if (m.vertices.empty()) continue;
        ModelMesh part = m;
        if (turn != 0.0f)
            for (ModelVertex& v : part.vertices) { v.position = spin(v.position); v.normal = spin(v.normal); }
        out.body.meshes.push_back(std::move(part));
        body.add(out.body.meshes.back());
    }
    Bounds wheel; // (a roller has a steering wheel and tracks: G670, BUILD dfa439c21)
    for (const ModelMesh& m : out.body.meshes) {
        const std::string name = lower(m.name);
        if (name.find("seat") != std::string::npos) seat.add(m), seatParts.push_back(&m);
        if (name.find("steering") != std::string::npos) wheel.add(m);
    }
    out.turned = turn;
    out.tracked = true;
    out.body.boundsMin = body.lo;
    out.body.boundsMax = body.hi;
    const glm::vec3 size = body.hi - body.lo;
    const float back = tracks.back != 0.0f ? tracks.back : body.lo.z;
    const float front = tracks.front != 0.0f ? tracks.front : body.lo.z + 0.45f * size.z;
    if (front - back < 0.4f) return fail("its tracks are under 0.4 m long (back " + khy::floatText(double(back)) + ", front " + khy::floatText(double(front)) + ")");
    const float gauge = tracks.gauge > 0.0f ? tracks.gauge : 0.85f * size.x;
    const float radius = std::clamp(tracks.radius > 0.0f ? tracks.radius : 0.3f, 0.05f, 0.25f * (front - back) + 0.05f);
    // In VehicleDesc order: front-left (+X), front-right, rear-left, rear-right; each an empty model (nothing drawn)
    for (const float z : { front - radius, back + radius })
        for (const float x : { 0.5f * gauge, -0.5f * gauge }) {
            out.wheels.push_back(emptyLike(model));
            out.centres.push_back(glm::vec3(x, body.lo.y + radius, z));
            out.radius.push_back(radius);
            out.width.push_back(0.25f);
        }
    // The chassis (describeVehicle sizes its box from these): the body over the tracks' length only
    out.boundsMin = glm::vec3(body.lo.x, body.lo.y, back);
    out.boundsMax = glm::vec3(body.hi.x, body.hi.y, front);
    out.hitch = glm::vec3(body.middle().x, body.lo.y + radius + 0.1f, back - 0.05f);
    out.drawbar = glm::vec3(body.middle().x, body.lo.y + radius, front);
    if (!seat.empty()) out.seat = driverSeat(seatParts, seat);
    else if (!wheel.empty()) // behind its steering wheel, as a car's
        out.seat = glm::vec3(wheel.middle().x, std::max(body.lo.y, wheel.middle().y - kSeatBelowWheel), wheel.middle().z - kSeatBehindWheel);
    else if (joystickSeat(out.body.meshes, body.lo.y, out.seat)) {
        // (behind its joysticks)
    } else if (glassSeat(out.body.meshes, model.materials, body.lo.y, out.seat)) {
        // (G670: under the cab's windows)
    } else if (!topSeat(out.body.meshes, out.seat))
        out.seat = glm::vec3(0.0f, body.lo.y + 0.4f * size.y, 0.5f * (back + front)); // a digger's seat: in the cab's middle
    return true;
}

std::vector<interact::Shape> vehicleRiderShapes(const VehicleModelParts& parts, bool trailer) {
    std::vector<interact::Shape> out;
    auto add = [&](const char* name, interact::ShapeKind kind, const glm::vec3& at, const glm::vec3& half) {
        interact::Shape s;
        s.name = name;
        s.kind = kind;
        s.position = at;
        s.halfSize = half;
        out.push_back(s);
    };
    const bool bike = parts.bike();
    const glm::vec3 seat = parts.seat;
    add("seat", interact::ShapeKind::Sit, seat, { 0.15f, 0.0f, 0.2f });
    // Left is +X. Without a handlebar part, in front of the shoulders.
    const glm::vec3 hold = parts.hasHandle ? parts.handle : seat + glm::vec3(0.0f, 0.25f, bike ? 0.5f : 0.45f);
    const float reach = parts.hasHandle ? parts.handleReach : (bike ? 0.28f : 0.17f);
    const glm::vec3 middle = bike ? hold : glm::vec3(seat.x, hold.y, hold.z); // a driver's wheel is in front of them
    add("hand_l", interact::ShapeKind::Grab, middle + glm::vec3(reach, 0.0f, 0.0f), { 0.02f, 0.06f, 0.02f });
    add("hand_r", interact::ShapeKind::Grab, middle - glm::vec3(reach, 0.0f, 0.0f), { 0.02f, 0.06f, 0.02f });
    // The grips run across (y along X) and the palms come from above and behind (+z up and back), so the hands lie on them.
    for (size_t k = out.size() - 2; k < out.size(); ++k) out[k].rotationDegrees = { -135.0f, 0.0f, 90.0f };
    float low = parts.boundsMin.y;
    for (const glm::vec3& c : parts.centres) low = std::max(low, c.y);
    const glm::vec3 feet = bike ? glm::vec3(0.0f, low, seat.z + 0.2f)
                                : parts.hasFeet ? parts.feet // G668: on a low cab's floor
                                                : glm::vec3(seat.x, parts.boundsMin.y + 0.05f, seat.z + 0.55f);
    const float apart = bike ? 0.22f : 0.14f;
    add("foot_l", interact::ShapeKind::Use, feet + glm::vec3(apart, 0.0f, 0.0f), { 0.06f, 0.0f, 0.1f });
    add("foot_r", interact::ShapeKind::Use, feet - glm::vec3(apart, 0.0f, 0.0f), { 0.06f, 0.0f, 0.1f });
    // Where it hitches (vehicle.hitch): drag it onto the tow ball or the drawbar's eye in the editor.
    add("hitch", interact::ShapeKind::Use, trailer || parts.oneAxle() ? parts.drawbar : parts.hitch, { 0.04f, 0.04f, 0.04f });
    return out;
}

VehicleDesc describeVehicle(const VehicleModelParts& parts, const VehicleModelOptions& options) {
    const bool bike = parts.bike();
    const bool towed = options.trailer || parts.oneAxle();
    auto pick = [](float asked, float own, float lo, float hi) { return asked > 0.0f ? std::clamp(asked, lo, hi) : own; };
    VehicleDesc d;
    const glm::vec3 lo = parts.boundsMin, hi = parts.boundsMax, size = hi - lo;
    float wheelY = 0.0f;
    for (const glm::vec3& c : parts.centres) wheelY += c.y / float(parts.centres.size());
    // The chassis box sits above the wheels' middles, inside the body.
    const float bottom = std::max(wheelY, lo.y), top = std::max(bottom + 0.2f, hi.y - (bike ? 0.2f : 0.1f));
    d.boxOffset = glm::vec3(0.0f, 0.5f * (bottom + top), 0.5f * (lo.z + hi.z));
    d.halfExtents = glm::vec3(bike ? 0.18f : 0.48f * size.x, 0.5f * (top - bottom), (bike ? 0.25f : 0.47f) * size.z);
    d.centerOfMassOffset = glm::vec3(0.0f, -(bike ? 0.8f : 0.6f) * d.halfExtents.y, 0.0f);
    if (towed && options.bed > 0.0f) {
        // A trailer's open bed from its back, then only a low drawbar to the hitch (no cab).
        const float bedLen = std::clamp(options.bed, 0.3f, size.z);
        const float floorTop = std::clamp(options.bedFloor > 0.0f ? options.bedFloor : bottom + 0.1f, bottom + 0.05f, hi.y); // a flat deck is the top
        const float wall = std::clamp(options.bedWall > 0.0f ? options.bedWall : 0.35f, 0.05f, 1.5f);
        const float halfW = options.bedWidth > 0.0f ? std::min(0.5f * options.bedWidth + 0.04f, d.halfExtents.x) : d.halfExtents.x;
        const float thick = 0.04f, rear = lo.z, split = std::min(hi.z, lo.z + bedLen);
        const float floorThick = std::min(0.1f, floorTop - bottom);
        d.boxes.push_back({ glm::vec3(0.0f, floorTop - 0.5f * floorThick, 0.5f * (rear + split)), glm::vec3(halfW, 0.5f * floorThick, 0.5f * (split - rear)) });
        const float wallMid = floorTop + 0.5f * wall;
        for (const float side : { -1.0f, 1.0f })
            d.boxes.push_back({ glm::vec3(side * (halfW - thick), wallMid, 0.5f * (rear + split)), glm::vec3(thick, 0.5f * wall, 0.5f * (split - rear)), true });
        d.boxes.push_back({ glm::vec3(0.0f, wallMid, rear + thick), glm::vec3(halfW, 0.5f * wall, thick), true });
        d.boxes.push_back({ glm::vec3(0.0f, wallMid, split - thick), glm::vec3(halfW, 0.5f * wall, thick), true });
        if (parts.drawbar.z > split + 0.1f) { // the drawbar: from the bed's front to its tip, at the tip's height
            const float barY = std::clamp(parts.drawbar.y, bottom, floorTop);
            d.boxes.push_back({ glm::vec3(parts.drawbar.x, barY, 0.5f * (split + parts.drawbar.z)), glm::vec3(0.05f, 0.04f, 0.5f * (parts.drawbar.z - split)) });
        }
        // Its weight a little ahead of its wheels, toward the drawbar (a trailer's nose weight, a quarter of the way to the
        // tip), low at the deck: unhitched it leans onto its drawbar and keeps its load, never tips onto its tail. The
        // boxes' own middle (all one density, as the physics weighs them) is moved there.
        float vol = 0.0f;
        glm::vec3 mid(0.0f);
        for (const VehicleDesc::Box& b : d.boxes) {
            const float v = 8.0f * b.halfExtents.x * b.halfExtents.y * b.halfExtents.z;
            vol += v;
            mid += v * b.center;
        }
        float wheelZ = 0.0f;
        for (const glm::vec3& c : parts.centres) wheelZ += c.z / float(parts.centres.size());
        const float nose = parts.drawbar.z > wheelZ ? 0.25f * (parts.drawbar.z - wheelZ) : 0.0f;
        d.centerOfMassOffset = vol > 0.0f ? glm::vec3(0.0f, floorTop - 0.1f, wheelZ + nose) - mid / vol : glm::vec3(0.0f);
    } else if (!bike && options.bed > 0.0f) {
        // The cab and bonnet: the closed box in front of the bed. The bed: its floor, two sides and the tailgate, open
        // above, so a load lies in it (and the box's weight stays low).
        const float bedLen = std::clamp(options.bed, 0.3f, 0.8f * size.z);
        const float floorTop = std::clamp(options.bedFloor > 0.0f ? options.bedFloor : bottom + 0.1f, bottom + 0.05f, top - 0.1f);
        const float wall = std::clamp(options.bedWall > 0.0f ? options.bedWall : 0.45f, 0.1f, 1.5f);
        const float halfW = options.bedWidth > 0.0f ? std::min(0.5f * options.bedWidth + 0.05f, d.halfExtents.x) : d.halfExtents.x;
        const float thick = 0.05f, rear = lo.z + 0.03f * size.z, split = lo.z + bedLen;
        const float front = d.boxOffset.z + d.halfExtents.z;
        d.boxes.push_back({ glm::vec3(0.0f, d.boxOffset.y, 0.5f * (split + front)), glm::vec3(d.halfExtents.x, d.halfExtents.y, 0.5f * (front - split)) });
        d.boxes.push_back({ glm::vec3(0.0f, 0.5f * (bottom + floorTop), 0.5f * (rear + split)), glm::vec3(halfW, 0.5f * (floorTop - bottom), 0.5f * (split - rear)) });
        const float wallMid = floorTop + 0.5f * wall;
        for (const float side : { -1.0f, 1.0f })
            d.boxes.push_back({ glm::vec3(side * (halfW - thick), wallMid, 0.5f * (rear + split)), glm::vec3(thick, 0.5f * wall, 0.5f * (split - rear)), true });
        d.boxes.push_back({ glm::vec3(0.0f, wallMid, rear + thick), glm::vec3(halfW, 0.5f * wall, thick), true });
    }
    if (bike) {
        // The chassis the motorcycle controller is steady with (found by dropping the Synty bike, 2026-11-28: a box a few
        // centimetres lower or higher threw it over): 0.5 m high from just over the wheels' middles, its weight low.
        d.halfExtents.y = 0.25f;
        d.boxOffset.y = wheelY + 0.28f;
        d.centerOfMassOffset.y = -0.2f;
    }
    d.towed = towed;
    d.wheelRays = parts.tracked; // a track's ends step onto a kerb (vehicle.spawn tracks.rays = false: cylinders)
    d.mass = pick(options.mass, bike ? 240.0f : (towed ? 350.0f : 1300.0f), 40.0f, 40000.0f);
    d.maxTorque = pick(options.torque, bike ? 150.0f : 450.0f, 10.0f, 5000.0f);
    d.maxRpm = pick(options.rpm, bike ? 10000.0f : 6500.0f, 2000.0f, 20000.0f);
    d.shiftUpRpm = d.maxRpm * 0.8f;
    d.shiftDownRpm = d.maxRpm * 0.3f;
    d.gearSwitchSeconds = pick(options.shift, d.gearSwitchSeconds, 0.02f, 1.0f);
    // one gear (Kees 15 Dec 23:36: "it's still stuttering a lot when trying to accelerate ... re-instancing the
    // acceleration": the automatic box's every change cut the drive): it pulls evenly up to its top speed
    if (options.gear > 0.0f) d.gearRatios = { std::clamp(options.gear, 0.3f, 8.0f) };
    d.arcadeGrip = std::clamp(options.arcadeGrip, 0.0f, 60.0f);
    if (bike) {
        d.gearRatios = { 2.27f, 1.63f, 1.3f, 1.09f, 0.96f, 0.88f };
        d.differentialRatio = 4.8f;
        d.maxLeanDegrees = pick(options.lean, 45.0f, 5.0f, 60.0f);
        d.antiRollStiffness = 0.0f;
    }
    // A three-axle truck: the front axle steers, the middle and rear axles drive (one differential each).
    if (!bike && !towed && parts.wheels.size() == 6) d.drivenAxles = { 1, 2 };
    const float steer = pick(options.steer, bike ? 30.0f : 35.0f, 5.0f, 60.0f);
    const float grip = pick(options.grip, 1.0f, 0.1f, 3.0f);
    for (size_t i = 0; i < parts.wheels.size(); ++i) {
        const bool front = bike ? i == 0 : i < 2;
        VehicleWheelDesc w;
        w.radius = parts.radius[i];
        w.width = parts.width[i];
        w.suspensionMin = bike ? 0.12f : 0.06f;
        w.suspensionMax = bike ? 0.34f : 0.3f;
        w.suspensionFrequency = bike ? (front ? 1.5f : 2.0f) : 2.0f;
        w.suspensionDamping = 0.55f;
        w.casterDegrees = bike && front ? 28.0f : 0.0f;
        // Settled on its springs, the wheel is where the art has it (the spring squeezed by the weight).
        const float rest = bike ? 0.18f : 0.24f;
        const glm::vec3 down = glm::normalize(glm::vec3(0.0f, -1.0f, std::tan(glm::radians(w.casterDegrees))));
        w.position = parts.centres[i] - down * rest;
        w.maxSteerDegrees = front && !towed ? steer : 0.0f;
        w.maxBrakeTorque = bike ? (front ? 500.0f : 250.0f) : (front ? 2600.0f : 1400.0f);
        w.maxHandBrakeTorque = front ? 0.0f : (bike ? 1000.0f : 4000.0f);
        w.longitudinalGrip = 1.2f * grip;
        w.lateralGrip = 1.0f * grip;
        d.wheels.push_back(w);
    }
    return d;
}

bool makeVehicleTray(VehicleDesc& d, VehicleTray& out, float floorThick) {
    // The bed's floor is the box just before its first wall (describeVehicle: a truck's cab, floor, walls; a trailer's
    // deck, walls, drawbar).
    int firstWall = -1;
    for (size_t i = 0; i < d.boxes.size(); ++i)
        if (d.boxes[i].wall) {
            firstWall = static_cast<int>(i);
            break;
        }
    if (firstWall < 1) return false;
    const int floor = firstWall - 1;
    VehicleDesc::Box& f = d.boxes[static_cast<size_t>(floor)];
    const float top = f.center.y + f.halfExtents.y, bottom = f.center.y - f.halfExtents.y;
    const float thick = std::max(0.02f, floorThick);
    if (top - bottom > thick + 0.02f) { // a block down to the chassis: the part under the turning floor stays
        VehicleDesc::Box under = f;
        under.center.y = 0.5f * (bottom + top - thick);
        under.halfExtents.y = 0.5f * (top - thick - bottom);
        f.center.y = top - 0.5f * thick;
        f.halfExtents.y = 0.5f * thick;
        d.boxes.push_back(under); // after the rest: the indices found so far stay
    }
    VehicleDesc::Box& fl = d.boxes[static_cast<size_t>(floor)];
    out = VehicleTray{};
    out.hinge = glm::vec3(0.0f, fl.center.y - fl.halfExtents.y, fl.center.z - fl.halfExtents.z);
    out.boxes.push_back(floor);
    float gateZ = 1e9f;
    for (size_t i = 0; i < d.boxes.size(); ++i) {
        if (!d.boxes[i].wall) continue;
        out.boxes.push_back(static_cast<int>(i));
        if (d.boxes[i].center.z < gateZ) { gateZ = d.boxes[i].center.z; out.gate = static_cast<int>(i); }
    }
    return true;
}

glm::mat4 vehicleTrayTurn(const VehicleTray& tray, float degrees) {
    // About +x by minus the angle: a point ahead of the hinge (z > 0 from it) goes up.
    return glm::translate(glm::mat4(1.0f), tray.hinge) * glm::rotate(glm::mat4(1.0f), -glm::radians(degrees), glm::vec3(1.0f, 0.0f, 0.0f)) *
           glm::translate(glm::mat4(1.0f), -tray.hinge);
}

std::vector<VehicleDesc::Box> tiltedVehicleBoxes(const std::vector<VehicleDesc::Box>& boxes, const VehicleTray& tray, float degrees) {
    std::vector<VehicleDesc::Box> out;
    out.reserve(boxes.size());
    const glm::quat turn = glm::angleAxis(-glm::radians(degrees), glm::vec3(1.0f, 0.0f, 0.0f));
    for (size_t i = 0; i < boxes.size(); ++i) {
        const bool onTray = std::find(tray.boxes.begin(), tray.boxes.end(), static_cast<int>(i)) != tray.boxes.end();
        if (onTray && static_cast<int>(i) == tray.gate && degrees >= 1.0f) continue; // the tailgate swings open
        VehicleDesc::Box b = boxes[i];
        if (onTray) {
            b.center = tray.hinge + turn * (b.center - tray.hinge);
            b.rotation = turn * b.rotation;
        }
        out.push_back(b);
    }
    return out;
}

std::vector<int> vehicleGlassMaterials(const std::vector<ModelMaterial>& materials) {
    std::vector<int> out;
    for (size_t i = 0; i < materials.size(); ++i) {
        std::string n = materials[i].name;
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (n.find("glass") != std::string::npos || n.find("window") != std::string::npos) out.push_back(static_cast<int>(i));
    }
    return out;
}

} // namespace khy
