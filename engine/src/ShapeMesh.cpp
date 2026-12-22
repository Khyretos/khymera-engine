// Built-in shapes for the editor's "+ Add" menu (khy/ShapeMesh.h). Plain maths, no library: each shape is rings of
// corners round the y axis (or a box's six faces), joined into triangles. The standard constructions, written for
// this engine: a UV sphere (rings of latitude), a capsule (a sphere cut at its equator with a cylinder between)
// and a capped cylinder; see e.g. Paul Bourke, "Sphere generation" (paulbourke.net/geometry/circlesphere).
#include "khy/ShapeMesh.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <cstdio>
#include <sstream>

namespace khy::shapes {

namespace {

constexpr const char* kNames[] = { "cube", "sphere", "capsule", "plane", "cylinder", "triangle", "marker" };
static_assert(std::size(kNames) == size_t(Kind::Count));
constexpr float kPi = 3.14159265358979f;

struct Builder {
    Mesh m;
    uint32_t add(const glm::vec3& p, const glm::vec3& n, const glm::vec2& uv) {
        m.positions.push_back(p);
        m.normals.push_back(n);
        m.uvs.push_back(uv);
        return uint32_t(m.positions.size() - 1);
    }
    void tri(uint32_t a, uint32_t b, uint32_t c) { m.indices.insert(m.indices.end(), { a, b, c }); }
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { // a b c d counter-clockwise seen from outside
        tri(a, b, c);
        tri(a, c, d);
    }
};

// One flat face of a box: its centre, its outward normal and the two half edges along it.
void face(Builder& b, const glm::vec3& centre, const glm::vec3& n, const glm::vec3& u, const glm::vec3& v) {
    const uint32_t i0 = b.add(centre - u - v, n, { 0, 0 });
    const uint32_t i1 = b.add(centre + u - v, n, { 1, 0 });
    const uint32_t i2 = b.add(centre + u + v, n, { 1, 1 });
    const uint32_t i3 = b.add(centre - u + v, n, { 0, 1 });
    if (glm::dot(glm::cross(u, v), n) >= 0.0f) b.quad(i0, i1, i2, i3);
    else b.quad(i0, i3, i2, i1);
}

// Rings round y from the bottom to the top: ring r has its height and radius (x and z) and normal tilt. Each ring
// gets its own corners, so the seam has texture places 0 and 1.
struct Ring {
    float y, rx, rz;     // height and radii
    float ny, nr;        // normal: its up part and its outward part
    float v;             // texture place up the shape
};
void lathe(Builder& b, const std::vector<Ring>& rings, int segments) {
    std::vector<uint32_t> start;
    for (const Ring& r : rings) {
        start.push_back(uint32_t(b.m.positions.size()));
        for (int s = 0; s <= segments; ++s) {
            const float a = 2.0f * kPi * float(s) / float(segments);
            const float c = std::cos(a), sn = std::sin(a);
            glm::vec3 n(c * r.nr, r.ny, sn * r.nr);
            if (glm::dot(n, n) > 1e-12f) n = glm::normalize(n);
            b.add({ c * r.rx, r.y, sn * r.rz }, n, { float(s) / float(segments), r.v });
        }
    }
    for (size_t r = 0; r + 1 < rings.size(); ++r)
        for (int s = 0; s < segments; ++s) {
            const uint32_t a = start[r] + uint32_t(s), c = start[r + 1] + uint32_t(s);
            // Seen from outside, going round +angle runs from +x toward +z: lower ring, then upper, wound outward.
            b.quad(a, c, c + 1, a + 1);
        }
}

// A flat round cap at height y facing up (ny = 1) or down (-1).
void cap(Builder& b, float y, float rx, float rz, float ny, int segments) {
    const glm::vec3 n(0.0f, ny, 0.0f);
    const uint32_t centre = b.add({ 0.0f, y, 0.0f }, n, { 0.5f, 0.5f });
    const uint32_t first = uint32_t(b.m.positions.size());
    for (int s = 0; s <= segments; ++s) {
        const float a = 2.0f * kPi * float(s) / float(segments);
        b.add({ std::cos(a) * rx, y, std::sin(a) * rz }, n, { 0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a) });
    }
    for (int s = 0; s < segments; ++s) {
        if (ny > 0.0f) b.tri(centre, first + uint32_t(s) + 1, first + uint32_t(s));
        else b.tri(centre, first + uint32_t(s), first + uint32_t(s) + 1);
    }
}

// One flat face from its corners in order round it, with its outward normal: wound counter-clockwise seen from
// outside whatever order the corners come in (3 corners: a triangle, 4: a quad).
void flat(Builder& b, std::initializer_list<glm::vec3> corners, const glm::vec3& n) {
    std::vector<glm::vec3> c(corners);
    if (c.size() < 3) return;
    if (glm::dot(glm::cross(c[1] - c[0], c[2] - c[0]), n) < 0.0f) std::reverse(c.begin(), c.end());
    const glm::vec2 uv[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    std::vector<uint32_t> at;
    at.reserve(c.size());
    for (size_t i = 0; i < c.size(); ++i) at.push_back(b.add(c[i], n, c.size() == 3 && i == 2 ? glm::vec2(0.5f, 1.0f) : uv[i % 4]));
    for (size_t i = 1; i + 1 < at.size(); ++i) b.tri(at[0], at[i], at[i + 1]);
}

} // namespace

const char* name(Kind kind) { return kind < Kind::Count ? kNames[size_t(kind)] : "?"; }

bool fromName(const std::string& text, Kind& out) {
    for (size_t i = 0; i < std::size(kNames); ++i)
        if (text == kNames[i]) {
            out = Kind(i);
            return true;
        }
    return false;
}

glm::vec3 defaultSize(Kind kind) {
    switch (kind) {
    case Kind::Capsule: return { 0.6f, 2.0f, 0.6f };
    case Kind::Plane: return { 10.0f, 0.0f, 10.0f };
    case Kind::Marker: return glm::vec3(0.3f);
    default: return glm::vec3(1.0f);
    }
}

const char* sizeMeaning(Kind kind) {
    switch (kind) {
    case Kind::Cube: return "Width (x), height (y) and depth (z) in metres.";
    case Kind::Sphere: return "Its width (x), height (y) and depth (z) in metres: all three the same for a round ball.";
    case Kind::Capsule: return "x and z: how thick (its round ends' width); y: its whole height, ends included, in metres.";
    case Kind::Plane: return "Width (x) and depth (z) in metres; a plane is flat, so its height (y) is not used.";
    case Kind::Cylinder: return "x and z: how thick (its width); y: its height, in metres.";
    case Kind::Triangle: return "x: how wide its bottom is; y: how high its tip is; z: how deep it is (front to back), in metres.";
    case Kind::Marker: return "How big the editor draws its marker, in metres (the game does not draw it).";
    default: return "";
    }
}

const char* sourceFile() { return "engine/src/ShapeMesh.cpp"; }

Mesh make(Kind kind, const glm::vec3& sizeIn, int segments) {
    segments = std::clamp(segments, 8, 96);
    const glm::vec3 size = glm::max(sizeIn, glm::vec3(0.001f));
    const glm::vec3 h = size * 0.5f;
    Builder b;
    switch (kind) {
    case Kind::Cube:
        face(b, { h.x, h.y, 0 }, { 1, 0, 0 }, { 0, 0, -h.z }, { 0, h.y, 0 });
        face(b, { -h.x, h.y, 0 }, { -1, 0, 0 }, { 0, 0, h.z }, { 0, h.y, 0 });
        face(b, { 0, size.y, 0 }, { 0, 1, 0 }, { h.x, 0, 0 }, { 0, 0, -h.z });
        face(b, { 0, 0, 0 }, { 0, -1, 0 }, { h.x, 0, 0 }, { 0, 0, h.z });
        face(b, { 0, h.y, h.z }, { 0, 0, 1 }, { h.x, 0, 0 }, { 0, h.y, 0 });
        face(b, { 0, h.y, -h.z }, { 0, 0, -1 }, { -h.x, 0, 0 }, { 0, h.y, 0 });
        break;
    case Kind::Plane: face(b, { 0, 0, 0 }, { 0, 1, 0 }, { h.x, 0, 0 }, { 0, 0, -h.z }); break;
    case Kind::Sphere: {
        const int stacks = std::max(4, segments / 2);
        std::vector<Ring> rings;
        for (int i = 0; i <= stacks; ++i) {
            const float t = kPi * float(i) / float(stacks) - kPi * 0.5f; // -90 .. 90 degrees
            rings.push_back({ h.y + std::sin(t) * h.y, std::cos(t) * h.x, std::cos(t) * h.z, std::sin(t), std::cos(t), float(i) / float(stacks) });
        }
        lathe(b, rings, segments);
        break;
    }
    case Kind::Capsule: {
        const float r = std::min(h.x, h.z);
        const float height = std::max(size.y, 2.0f * r);
        const int half = std::max(2, segments / 4);
        std::vector<Ring> rings;
        for (int i = 0; i <= half; ++i) { // the bottom half ball
            const float t = kPi * 0.5f * float(i) / float(half) - kPi * 0.5f;
            rings.push_back({ r + std::sin(t) * r, std::cos(t) * h.x, std::cos(t) * h.z, std::sin(t), std::cos(t), 0.0f });
        }
        for (int i = 0; i <= half; ++i) { // the top half ball (its first ring ends the straight middle)
            const float t = kPi * 0.5f * float(i) / float(half);
            rings.push_back({ height - r + std::sin(t) * r, std::cos(t) * h.x, std::cos(t) * h.z, std::sin(t), std::cos(t), 0.0f });
        }
        for (size_t i = 0; i < rings.size(); ++i) rings[i].v = rings[i].y / height;
        lathe(b, rings, segments);
        break;
    }
    case Kind::Marker: { // a diamond: four slanted faces up, four down, each flat
        const glm::vec3 top(0.0f, size.y, 0.0f), bottom(0.0f);
        const glm::vec3 round[4] = { { h.x, h.y, 0.0f }, { 0.0f, h.y, h.z }, { -h.x, h.y, 0.0f }, { 0.0f, h.y, -h.z } };
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 a = round[i], c = round[(i + 1) % 4];
            // Up: a, top, c is counter-clockwise from outside (a to c turns from +x toward +z); down: a, c, bottom.
            const glm::vec3 nu = glm::normalize(glm::cross(top - a, c - a));
            b.tri(b.add(a, nu, { 0, 0 }), b.add(top, nu, { 0.5f, 1 }), b.add(c, nu, { 1, 0 }));
            const glm::vec3 nd = glm::normalize(glm::cross(c - a, bottom - a));
            b.tri(b.add(a, nd, { 0, 1 }), b.add(c, nd, { 1, 1 }), b.add(bottom, nd, { 0.5f, 0 }));
        }
        break;
    }
    case Kind::Triangle: { // a triangle seen from the front, pushed back into a block (a triangular prism: a tent, a ramp)
        const glm::vec3 fl(-h.x, 0, h.z), fr(h.x, 0, h.z), ft(0, size.y, h.z); // the front triangle
        const glm::vec3 bl(-h.x, 0, -h.z), br(h.x, 0, -h.z), bt(0, size.y, -h.z); // the same at the back
        flat(b, { fl, fr, ft }, { 0, 0, 1 });
        flat(b, { br, bl, bt }, { 0, 0, -1 });
        flat(b, { fl, bl, br, fr }, { 0, -1, 0 });
        flat(b, { fr, br, bt, ft }, glm::normalize(glm::vec3(size.y, h.x, 0))); // the right slope
        flat(b, { bl, fl, ft, bt }, glm::normalize(glm::vec3(-size.y, h.x, 0))); // the left slope
        break;
    }
    case Kind::Cylinder:
        lathe(b, { { 0.0f, h.x, h.z, 0.0f, 1.0f, 0.0f }, { size.y, h.x, h.z, 0.0f, 1.0f, 1.0f } }, segments);
        cap(b, size.y, h.x, h.z, 1.0f, segments);
        cap(b, 0.0f, h.x, h.z, -1.0f, segments);
        break;
    default: break;
    }
    return std::move(b.m);
}

glm::vec3 defaultColour(Kind kind) {
    switch (kind) {
    case Kind::Cube: return { 0.90f, 0.42f, 0.16f };
    case Kind::Sphere: return { 0.20f, 0.50f, 0.90f };
    case Kind::Capsule: return { 0.35f, 0.75f, 0.30f };
    case Kind::Cylinder: return { 0.90f, 0.72f, 0.18f };
    case Kind::Triangle: return { 0.85f, 0.25f, 0.35f };
    case Kind::Plane: return { 0.42f, 0.46f, 0.52f };
    case Kind::Marker: return { 0.85f, 0.30f, 0.85f };
    default: return glm::vec3(0.7f);
    }
}

std::string mtlText(const glm::vec3& c, const std::string& header) {
    std::ostringstream out;
    std::istringstream lines(header);
    for (std::string line; std::getline(lines, line);) out << "# " << line << "\n";
    char buf[160];
    std::snprintf(buf, sizeof buf, "newmtl shape\nKd %.3f %.3f %.3f\nKs 0.1 0.1 0.1\nNs 32\n", double(c.x), double(c.y), double(c.z));
    out << buf;
    return out.str();
}

std::string toObj(const Mesh& mesh, const std::string& header, const std::string& mtlFile) {
    std::ostringstream out;
    std::istringstream lines(header);
    for (std::string line; std::getline(lines, line);) out << "# " << line << "\n";
    if (!mtlFile.empty()) out << "mtllib " << mtlFile << "\nusemtl shape\n";
    char buf[128];
    for (const glm::vec3& p : mesh.positions) {
        std::snprintf(buf, sizeof buf, "v %.5f %.5f %.5f\n", double(p.x), double(p.y), double(p.z));
        out << buf;
    }
    for (const glm::vec2& t : mesh.uvs) {
        std::snprintf(buf, sizeof buf, "vt %.5f %.5f\n", double(t.x), double(t.y));
        out << buf;
    }
    for (const glm::vec3& n : mesh.normals) {
        std::snprintf(buf, sizeof buf, "vn %.5f %.5f %.5f\n", double(n.x), double(n.y), double(n.z));
        out << buf;
    }
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        out << "f";
        for (int k = 0; k < 3; ++k) {
            const uint32_t v = mesh.indices[i + size_t(k)] + 1;
            out << ' ' << v << '/' << v << '/' << v;
        }
        out << "\n";
    }
    return out.str();
}

} // namespace khy::shapes
