// Credit: original (finding a vehicle's wheels by the part names the art packs use).
#include "kke/VehicleModel.h"

#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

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

VehicleDesc describeVehicle(const VehicleModelParts& parts, const VehicleModelOptions& options) {
    const bool bike = parts.bike();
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
    if (bike) {
        // The chassis the motorcycle controller is steady with (found by dropping the Synty bike, 2026-11-28: a box a few
        // centimetres lower or higher threw it over): 0.5 m high from just over the wheels' middles, its weight low.
        d.halfExtents.y = 0.25f;
        d.boxOffset.y = wheelY + 0.28f;
        d.centerOfMassOffset.y = -0.2f;
    }
    d.mass = pick(options.mass, bike ? 240.0f : 1300.0f, 40.0f, 40000.0f);
    d.maxTorque = pick(options.torque, bike ? 150.0f : 450.0f, 10.0f, 5000.0f);
    d.maxRpm = pick(options.rpm, bike ? 10000.0f : 6500.0f, 2000.0f, 20000.0f);
    d.shiftUpRpm = d.maxRpm * 0.8f;
    d.shiftDownRpm = d.maxRpm * 0.3f;
    if (bike) {
        d.gearRatios = { 2.27f, 1.63f, 1.3f, 1.09f, 0.96f, 0.88f };
        d.differentialRatio = 4.8f;
        d.maxLeanDegrees = pick(options.lean, 45.0f, 5.0f, 60.0f);
        d.antiRollStiffness = 0.0f;
    }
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
        w.maxSteerDegrees = front ? steer : 0.0f;
        w.maxBrakeTorque = bike ? (front ? 500.0f : 250.0f) : (front ? 2600.0f : 1400.0f);
        w.maxHandBrakeTorque = front ? 0.0f : (bike ? 1000.0f : 4000.0f);
        w.longitudinalGrip = 1.2f * grip;
        w.lateralGrip = 1.0f * grip;
        d.wheels.push_back(w);
    }
    return d;
}

} // namespace kke
