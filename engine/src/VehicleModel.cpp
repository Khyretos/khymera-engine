// Credit: original (finding a vehicle's wheels by the part names the art packs use).
#include "kke/VehicleModel.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace kke {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

struct Bounds {
    glm::vec3 lo{1e9f}, hi{-1e9f};
    void add(const ModelMesh& m) {
        for (const ModelVertex& v : m.vertices) {
            lo = glm::min(lo, v.position);
            hi = glm::max(hi, v.position);
        }
    }
    bool empty() const { return lo.x > hi.x; }
    glm::vec3 middle() const { return (lo + hi) * 0.5f; }
};

// A model with the same materials and none of the meshes yet.
ModelData emptyLike(const ModelData& m) {
    ModelData out;
    out.sourcePath = m.sourcePath;
    out.materials = m.materials;
    return out;
}

} // namespace

bool splitVehicleModel(const ModelData& model, VehicleModelParts& out, std::string* why) {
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
    Bounds body, seat;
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
        if (name.find("seat") != std::string::npos) seat.add(m);
    }
    if (found.size() != 2 && found.size() != 4)
        return fail("found " + std::to_string(found.size()) + " wheel parts (names with \"wheel\"): a bike needs 2, a car 4");
    if (body.empty()) return fail("the model is all wheels: it has no body");
    // Front first (+Z); in a car, left (+X) before right.
    std::sort(found.begin(), found.end(), [&](const Wheel& a, const Wheel& b) {
        const glm::vec3 pa = a.box.middle(), pb = b.box.middle();
        if (found.size() == 4 && std::abs(pa.z - pb.z) < 0.3f) return pa.x > pb.x;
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
    if (!seat.empty())
        out.seat = glm::vec3(seat.middle().x, seat.hi.y, seat.middle().z);
    else if (out.bike())
        out.seat = glm::vec3(0.0f, body.lo.y + 0.8f * (body.hi.y - body.lo.y), body.middle().z - 0.1f * (body.hi.z - body.lo.z));
    else // the driver, left of the middle
        out.seat = glm::vec3(0.25f * (body.hi.x - body.lo.x), body.lo.y + 0.4f * (body.hi.y - body.lo.y), body.middle().z);
    return true;
}

} // namespace kke
