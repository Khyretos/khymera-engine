// Object animations on a model's parts (khy/ObjectPose.h).
#include "khy/ObjectPose.h"

#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cctype>
#include <string>

namespace khy::interact {

namespace {
std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool has(const std::string& name, std::initializer_list<const char*> words) {
    for (const char* w : words)
        if (name.find(w) != std::string::npos) return true;
    return false;
}

glm::mat4 turnOf(const glm::vec3& degrees) {
    glm::mat4 m(1.0f);
    m = glm::rotate(m, glm::radians(degrees.y), glm::vec3(0, 1, 0));
    m = glm::rotate(m, glm::radians(degrees.x), glm::vec3(1, 0, 0));
    m = glm::rotate(m, glm::radians(degrees.z), glm::vec3(0, 0, 1));
    return m;
}
} // namespace

bool partBounds(const ModelMesh& mesh, glm::vec3& lo, glm::vec3& hi) {
    if (mesh.vertices.empty()) return false;
    lo = glm::vec3(1e30f);
    hi = glm::vec3(-1e30f);
    for (const ModelVertex& v : mesh.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    return true;
}

bool partBounds(const ModelData& model, const std::string& name, glm::vec3& lo, glm::vec3& hi) {
    bool any = false;
    for (const ModelMesh& mesh : model.meshes) {
        glm::vec3 a, b;
        if (mesh.skinned || mesh.name != name || !partBounds(mesh, a, b)) continue;
        lo = any ? glm::min(lo, a) : a;
        hi = any ? glm::max(hi, b) : b;
        any = true;
    }
    return any;
}

std::vector<std::string> partNames(const ModelData& model) {
    std::vector<std::string> out;
    for (const ModelMesh& mesh : model.meshes)
        if (std::find(out.begin(), out.end(), mesh.name) == out.end()) out.push_back(mesh.name);
    return out;
}

// Longest side of a handle Suggest parts still marks as turning (metres); a longer one is a carrying shaft.
constexpr float kTurningHandleLength = 0.5f;

std::vector<Part> suggestParts(const ModelData& model) {
    std::vector<Part> out;
    for (const std::string& name : partNames(model)) {
        Part p;
        p.mesh = name;
        glm::vec3 lo(0.0f), hi(0.0f);
        const bool box = partBounds(model, name, lo, hi);
        const std::string n = lower(name);
        const glm::vec3 size = hi - lo, mid = (lo + hi) * 0.5f;
        if (box && has(n, { "wheel", "tyre", "tire" }) && !has(n, { "steering" })) {
            p.kind = PartKind::Physical;
            p.pivot = mid;
            // The axle runs along the wheel's thinnest side.
            const int thin = size.x <= size.y && size.x <= size.z ? 0 : (size.y <= size.z ? 1 : 2);
            p.axis = glm::vec3(0.0f);
            p.axis[thin] = 1.0f;
        } else if (box && has(n, { "door", "gate" })) {
            p.kind = PartKind::Animated;
            // Hinged up the side at one end of its wider way.
            p.axis = glm::vec3(0, 1, 0);
            p.pivot = size.x >= size.z ? glm::vec3(lo.x, mid.y, mid.z) : glm::vec3(mid.x, mid.y, lo.z);
        } else if (box && has(n, { "lid", "hatch", "bonnet", "hood", "trunk", "boot" })) {
            p.kind = PartKind::Animated;
            // Hinged along its back edge.
            p.axis = glm::vec3(1, 0, 0);
            p.pivot = glm::vec3(mid.x, hi.y, lo.z);
        } else if (box && has(n, { "handlebar", "steering", "fork" })) {
            p.kind = PartKind::Animated;
            // Steers about the up axis through its middle.
            p.pivot = mid;
            p.axis = glm::vec3(0, 1, 0);
        } else if (box && (has(n, { "lever", "pedal", "kickstand", "stand", "switch" }) ||
                           // A handle turns when it is small (a door's, a crank's); a long one is a shaft held to carry
                           // the thing (a wheelbarrow's, a cart's: G157 proof 2026-12-09) and stays fixed.
                           (has(n, { "handle" }) && std::max({ size.x, size.y, size.z }) < kTurningHandleLength))) {
            p.kind = PartKind::Animated;
            // Turns about its top (where it is fixed to the rest), across its longer side.
            p.pivot = glm::vec3(mid.x, hi.y, mid.z);
            p.axis = size.x >= size.z ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);
        }
        out.push_back(std::move(p));
    }
    return out;
}

glm::mat4 wholeOf(const ObjectKey& key, const glm::vec3& pivot) {
    return glm::translate(glm::mat4(1.0f), pivot + key.move) * turnOf(key.turnDegrees) * glm::translate(glm::mat4(1.0f), -pivot);
}

// A part's own move in model space (its turn and slide about its pivot), after the parts it hangs from (Part::parent: an
// excavator's stick rides on its boom, the bucket on the stick); at most 16 deep, so a loop in the marks ends.
glm::mat4 chainOf(const Entry& entry, const ObjectKey& key, const Part* part, int depth = 0) {
    if (!part || depth > 16) return glm::mat4(1.0f);
    glm::mat4 xf = part->parent.empty() || part->parent == part->mesh ? glm::mat4(1.0f) : chainOf(entry, key, entry.part(part->parent), depth + 1);
    if (part->kind == PartKind::Fixed && part->motion == PartMotion::None) return xf;
    const glm::vec3 axis = glm::normalize(part->axis);
    if (const auto it = key.parts.find(part->mesh); it != key.parts.end() && it->second != 0.0f)
        xf = xf * glm::translate(glm::mat4(1.0f), part->pivot) * glm::rotate(glm::mat4(1.0f), glm::radians(it->second), axis) *
             glm::translate(glm::mat4(1.0f), -part->pivot);
    if (const auto it = key.slides.find(part->mesh); it != key.slides.end() && it->second != 0.0f) xf = xf * glm::translate(glm::mat4(1.0f), axis * it->second);
    return xf;
}

glm::mat4 partOf(const Entry& entry, const ObjectKey& key, const glm::vec3& pivot, const std::string& mesh) {
    return wholeOf(key, pivot) * chainOf(entry, key, mesh.empty() ? nullptr : entry.part(mesh));
}

void addMotors(const Entry& entry, const std::vector<std::string>& running, float seconds, ObjectKey& key) {
    constexpr float kTau = 6.28318530718f;
    for (const std::string& name : running) {
        const Part* part = entry.part(name);
        if (!part || part->motion == PartMotion::None || part->rate <= 0.0f) continue;
        if (part->motion == PartMotion::Spin) {
            key.parts[part->mesh] = std::fmod(key.parts[part->mesh] + 360.0f * part->rate * seconds, 360.0f);
        } else {
            key.slides[part->mesh] += part->travel * 0.5f * (1.0f - std::cos(kTau * part->rate * seconds));
        }
    }
}

bool poseObject(const ModelData& model, const Entry& entry, const ObjectKey& key, const glm::vec3& pivot,
                std::vector<std::vector<glm::vec3>>& positions, std::vector<std::vector<glm::vec3>>& normals) {
    positions.assign(model.meshes.size(), {});
    normals.assign(model.meshes.size(), {});
    const glm::mat4 whole = wholeOf(key, pivot);
    bool any = false;
    for (size_t m = 0; m < model.meshes.size(); ++m) {
        const ModelMesh& mesh = model.meshes[m];
        auto& pos = positions[m];
        auto& nrm = normals[m];
        pos.reserve(mesh.vertices.size());
        nrm.reserve(mesh.vertices.size());
        glm::mat4 xf = whole;
        if (!mesh.skinned) {
            any = true;
            if (const Part* part = entry.part(mesh.name)) xf = whole * chainOf(entry, key, part);
        } else {
            xf = glm::mat4(1.0f);
        }
        const glm::mat3 turn(xf);
        for (const ModelVertex& v : mesh.vertices) {
            pos.push_back(glm::vec3(xf * glm::vec4(v.position, 1.0f)));
            nrm.push_back(glm::normalize(turn * v.normal));
        }
    }
    return any;
}

} // namespace khy::interact
