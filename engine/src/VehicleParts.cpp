// A car's doors and bumpers (khy/VehicleParts.h, task 200 step 2). Credit: original.

#include "khy/VehicleParts.h"

#include "khy/VehicleFlex.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

namespace khy {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool inBox(const glm::vec3& p, const glm::vec3& lo, const glm::vec3& hi) {
    return p.x >= lo.x && p.x <= hi.x && p.y >= lo.y && p.y <= hi.y && p.z >= lo.z && p.z <= hi.z;
}

// How far `p` is outside the box (0 inside).
float outside(const glm::vec3& p, const glm::vec3& lo, const glm::vec3& hi) {
    return glm::length(glm::max(glm::max(lo - p, p - hi), glm::vec3(0.0f)));
}

std::string doorName(bool front, int side) { return std::string("door_") + (front ? "front_" : "rear_") + (side > 0 ? "left" : "right"); }

} // namespace

std::vector<VehiclePart> findVehicleParts(const ModelData& body, float scale, const VehicleShape& shape) {
    std::vector<VehiclePart> parts;
    const float s = std::max(scale, 1e-4f);
    const glm::vec3 mid = 0.5f * (shape.min + shape.max);
    bool namedDoors = false, namedBumpers = false;
    // Parts of their own, by name.
    for (size_t m = 0; m < body.meshes.size(); ++m) {
        const ModelMesh& mesh = body.meshes[m];
        if (mesh.skinned || mesh.vertices.empty()) continue;
        const std::string n = lower(mesh.name);
        const bool door = n.find("door") != std::string::npos && n.find("handle") == std::string::npos;
        const bool bumper = n.find("bumper") != std::string::npos;
        if (!door && !bumper) continue;
        VehiclePart p;
        p.mesh = static_cast<int>(m);
        p.min = glm::vec3(std::numeric_limits<float>::max());
        p.max = glm::vec3(-std::numeric_limits<float>::max());
        for (const ModelVertex& v : mesh.vertices) {
            p.min = glm::min(p.min, v.position * s);
            p.max = glm::max(p.max, v.position * s);
        }
        const glm::vec3 c = 0.5f * (p.min + p.max);
        if (door) {
            p.kind = VehiclePart::Kind::Door;
            p.side = c.x >= mid.x ? 1 : -1;
            p.name = doorName(c.z >= mid.z, p.side);
            p.mass = 25.0f;
            namedDoors = true;
        } else {
            p.kind = VehiclePart::Kind::Bumper;
            p.side = c.z >= mid.z ? 1 : -1;
            p.name = p.side > 0 ? "bumper_front" : "bumper_back";
            p.mass = 10.0f;
            namedBumpers = true;
        }
        parts.push_back(p);
    }
    // Found on the shell by where they sit: needs the wheels to say where the arches are.
    if (shape.wheels.size() < 4) return parts;
    float zf = -std::numeric_limits<float>::max(), zr = std::numeric_limits<float>::max(), wy = 0.0f, r = 0.0f;
    for (size_t i = 0; i < shape.wheels.size(); ++i) {
        zf = std::max(zf, shape.wheels[i].z);
        zr = std::min(zr, shape.wheels[i].z);
        wy += shape.wheels[i].y;
        r += i < shape.radius.size() ? shape.radius[i] : 0.35f;
    }
    wy /= static_cast<float>(shape.wheels.size());
    r /= static_cast<float>(shape.wheels.size());
    const float height = shape.max.y - shape.min.y;
    const float halfWidth = 0.5f * (shape.max.x - shape.min.x);
    if (!namedDoors && height > 0.3f && halfWidth > 0.3f) {
        // Between the arches (behind the front one, ahead of the rear one or the bed), sill to window line.
        const float front = zf - 1.1f * r;
        const float back = std::max(zr + 1.1f * r, shape.bedLength > 0.0f ? shape.min.z + shape.bedLength : -std::numeric_limits<float>::max());
        const float span = front - back;
        const float y0 = shape.min.y - 0.02f, y1 = shape.min.y + 0.6f * height;
        auto door = [&](float z0, float z1, bool isFront, int side) {
            VehiclePart p;
            p.kind = VehiclePart::Kind::Door;
            p.side = side;
            p.name = doorName(isFront, side);
            p.mass = 25.0f;
            p.min = glm::vec3(side > 0 ? mid.x + 0.3f * halfWidth : shape.min.x - 0.02f, y0, z0);
            p.max = glm::vec3(side > 0 ? shape.max.x + 0.02f : mid.x - 0.3f * halfWidth, y1, z1);
            parts.push_back(p);
        };
        if (span >= 0.6f) {
            const float frontLength = std::min(span, 1.15f);
            const float rest = span - frontLength;
            for (const int side : { 1, -1 }) {
                door(front - frontLength, front, true, side);
                if (rest >= 0.75f) door(front - frontLength - std::min(rest, 1.0f), front - frontLength, false, side);
            }
        }
    }
    if (!namedBumpers) {
        // The low faces of the nose and the tail, past the wheels.
        const float top = wy + 0.55f * r;
        auto bumper = [&](float z0, float z1, int side) {
            if (z1 - z0 < 0.05f) return;
            VehiclePart p;
            p.kind = VehiclePart::Kind::Bumper;
            p.side = side;
            p.name = side > 0 ? "bumper_front" : "bumper_back";
            p.mass = 10.0f;
            p.min = glm::vec3(shape.min.x - 0.02f, shape.min.y - 0.05f, z0);
            p.max = glm::vec3(shape.max.x + 0.02f, top, z1);
            parts.push_back(p);
        };
        bumper(std::max(zf + 0.75f * r, shape.max.z - 0.35f), shape.max.z + 0.05f, 1);
        bumper(shape.min.z - 0.05f, std::min(zr - 0.75f * r, shape.min.z + 0.35f), -1);
    }
    return parts;
}

bool partHasTriangle(const VehiclePart& part, int mesh, const glm::vec3& middle, const glm::vec3& normal) {
    if (part.mesh >= 0) return mesh == part.mesh;
    if (!inBox(middle, part.min, part.max)) return false;
    if (part.kind == VehiclePart::Kind::Door) return normal.x * static_cast<float>(part.side) >= 0.5f; // the door's outside
    return normal.z * static_cast<float>(part.side) >= -0.3f; // the bumper's front (or back) and ends, not the face behind it
}

std::vector<std::vector<int16_t>> partsOfTriangles(const std::vector<VehiclePart>& parts, const DentedBody& body, float scale) {
    std::vector<std::vector<int16_t>> out(body.rest.size());
    const float s = std::max(scale, 1e-4f);
    std::vector<uint8_t> named(body.rest.size(), 0); // mesh parts a named part has whole: no guessed part takes from them
    for (const VehiclePart& p : parts)
        if (p.mesh >= 0 && static_cast<size_t>(p.mesh) < named.size()) named[static_cast<size_t>(p.mesh)] = 1;
    for (size_t m = 0; m < body.rest.size(); ++m) {
        const std::vector<ModelVertex>& soup = body.rest[m];
        out[m].assign(soup.size() / 3, -1);
        if (m < body.skinned.size() && body.skinned[m]) continue;
        for (size_t t = 0; t + 2 < soup.size(); t += 3) {
            const glm::vec3 a = soup[t].position * s, b = soup[t + 1].position * s, c = soup[t + 2].position * s;
            const glm::vec3 middle = (a + b + c) / 3.0f;
            glm::vec3 n = glm::cross(b - a, c - a);
            const float len = glm::length(n);
            n = len > 1e-12f ? n / len : soup[t].normal;
            for (size_t p = 0; p < parts.size() && p < 32767; ++p) {
                if (parts[p].mesh < 0 && named[m]) continue;
                if (partHasTriangle(parts[p], static_cast<int>(m), middle, n)) {
                    out[m][t / 3] = static_cast<int16_t>(p);
                    break;
                }
            }
        }
    }
    return out;
}

std::vector<size_t> harmParts(std::vector<VehiclePart>& parts, const glm::vec3& at, float depth, const VehiclePartsOptions& options) {
    std::vector<size_t> changed;
    if (depth <= 0.0f) return changed;
    const float reach = std::max(options.reach, 1e-3f);
    for (size_t i = 0; i < parts.size(); ++i) {
        VehiclePart& p = parts[i];
        if (p.state == VehiclePart::State::Off) continue;
        const float w = 1.0f - outside(at, p.min, p.max) / reach;
        if (w <= 0.0f) continue;
        p.harm += depth * w;
        const bool door = p.kind == VehiclePart::Kind::Door;
        const float hang = door ? options.doorHang : options.bumperHang;
        const float off = door ? options.doorOff : options.bumperOff;
        const VehiclePart::State was = p.state;
        if (p.harm >= off) p.state = VehiclePart::State::Off;
        else if (p.harm >= hang) p.state = VehiclePart::State::Hanging;
        if (p.state != was) changed.push_back(i);
    }
    return changed;
}

PartHinge partHinge(const VehiclePart& part, const glm::vec3& hitAt) {
    PartHinge h;
    const glm::vec3 c = 0.5f * (part.min + part.max);
    if (part.kind == VehiclePart::Kind::Door) {
        // Up its front edge, on its outer skin. Turned about +Y by a, a point behind the hinge goes out to +X for a < 0:
        // a left door (+X) opens through negative degrees, a right one through positive.
        h.anchor = glm::vec3(part.side > 0 ? part.max.x - 0.02f : part.min.x + 0.02f, c.y, part.max.z);
        h.axis = glm::vec3(0.0f, 1.0f, 0.0f);
        h.minDeg = part.side > 0 ? -80.0f : -2.0f;
        h.maxDeg = part.side > 0 ? 2.0f : 80.0f;
        return h;
    }
    // A bumper hangs from the end the hit was not, about the way forward: turned about +Z by a, its free end at +X
    // drops for a < 0, at -X for a > 0.
    const bool holdLeft = hitAt.x < c.x; // the hit was on the right (-X): the left end (+X) holds
    h.anchor = glm::vec3(holdLeft ? part.max.x - 0.02f : part.min.x + 0.02f, c.y, c.z);
    h.axis = glm::vec3(0.0f, 0.0f, 1.0f);
    h.minDeg = holdLeft ? -2.0f : -70.0f;
    h.maxDeg = holdLeft ? 70.0f : 2.0f;
    return h;
}

const char* partStateName(VehiclePart::State state) {
    switch (state) {
    case VehiclePart::State::On: return "on";
    case VehiclePart::State::Hanging: return "hanging";
    case VehiclePart::State::Off: return "off";
    }
    return "on";
}

} // namespace khy
