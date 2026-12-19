// Paths and roads as curves (khy/Spline.h, G781, docs/PATHS.md).
#include "khy/Spline.h"

#include "khy/ModelAsset.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace khy {

SplineLook splineLookPreset(const std::string& name) {
    SplineLook l;
    if (name == "path") { // a narrow dirt track: brown, thin, lying close
        l.preset = "path";
        l.colour = glm::vec3(0.42f, 0.33f, 0.24f);
        l.thickness = 0.15f;
        l.lift = 0.03f;
        l.uvMetres = 3.0f;
    } else if (name == "pavement") { // light grey slabs, a kerb's height up
        l.preset = "pavement";
        l.colour = glm::vec3(0.55f, 0.55f, 0.53f);
        l.thickness = 0.3f;
        l.lift = 0.12f;
        l.uvMetres = 2.0f;
    }
    return l; // "road": the defaults
}

size_t Spline::segments() const {
    const size_t n = points.size();
    if (n < 2) return 0;
    return closed ? n : n - 1;
}

namespace {

// The splineNeighbours a smooth handle follows: the points before and after i (a loop wraps; an open end has none).
bool splineNeighbours(const Spline& s, size_t i, glm::vec3& prev, glm::vec3& next, bool& hasPrev, bool& hasNext) {
    const size_t n = s.points.size();
    if (n < 2 || i >= n) return false;
    hasPrev = s.closed || i > 0;
    hasNext = s.closed || i + 1 < n;
    prev = s.points[(i + n - 1) % n].at;
    next = s.points[(i + 1) % n].at;
    return true;
}

// The way a smooth curve runs through point i: from the point before to the one after (an end: to its one neighbour).
glm::vec3 splineSmoothDirection(const Spline& s, size_t i) {
    glm::vec3 prev, next;
    bool hasPrev = false, hasNext = false;
    if (!splineNeighbours(s, i, prev, next, hasPrev, hasNext)) return glm::vec3(0.0f);
    const glm::vec3 p = s.points[i].at;
    glm::vec3 d = (hasNext ? next : p) - (hasPrev ? prev : p);
    if (glm::dot(d, d) < 1e-12f) d = hasNext ? next - p : p - prev; // a loop of two: the chord
    const float len = glm::length(d);
    return len > 1e-6f ? d / len : glm::vec3(0.0f);
}

} // namespace

glm::vec3 Spline::handleOut(size_t i) const {
    const size_t n = points.size();
    if (i >= n || n < 2) return glm::vec3(0.0f);
    if (!points[i].smooth) return points[i].handle;
    if (!closed && i + 1 >= n) return glm::vec3(0.0f); // the last point of an open path: nothing goes out
    const glm::vec3 next = points[(i + 1) % n].at;
    return splineSmoothDirection(*this, i) * (glm::length(next - points[i].at) / 3.0f);
}

glm::vec3 Spline::handleIn(size_t i) const {
    const size_t n = points.size();
    if (i >= n || n < 2) return glm::vec3(0.0f);
    if (!points[i].smooth) return -points[i].handle;
    if (!closed && i == 0) return glm::vec3(0.0f); // the first point of an open path: nothing comes in
    const glm::vec3 prev = points[(i + n - 1) % n].at;
    return -splineSmoothDirection(*this, i) * (glm::length(points[i].at - prev) / 3.0f);
}

glm::vec3 Spline::pointOn(size_t segment, float t) const {
    const size_t n = points.size();
    if (n == 0) return glm::vec3(0.0f);
    if (n == 1 || segment >= segments()) return points[std::min(segment, n - 1)].at;
    const size_t j = (segment + 1) % n;
    const glm::vec3 p0 = points[segment].at, p1 = points[j].at;
    const glm::vec3 c0 = p0 + handleOut(segment), c1 = p1 + handleIn(j);
    t = std::clamp(t, 0.0f, 1.0f);
    const float u = 1.0f - t;
    return u * u * u * p0 + 3.0f * u * u * t * c0 + 3.0f * u * t * t * c1 + t * t * t * p1;
}

glm::vec3 Spline::alongOn(size_t segment, float t) const {
    const size_t n = points.size();
    if (n < 2 || segment >= segments()) return glm::vec3(0.0f, 0.0f, 1.0f);
    const size_t j = (segment + 1) % n;
    const glm::vec3 p0 = points[segment].at, p1 = points[j].at;
    const glm::vec3 c0 = p0 + handleOut(segment), c1 = p1 + handleIn(j);
    t = std::clamp(t, 0.0f, 1.0f);
    const float u = 1.0f - t;
    glm::vec3 d = 3.0f * u * u * (c0 - p0) + 6.0f * u * t * (c1 - c0) + 3.0f * t * t * (p1 - c1);
    if (glm::dot(d, d) < 1e-12f) d = p1 - p0; // a handle on its point: the curve stands still there
    const float len = glm::length(d);
    return len > 1e-6f ? d / len : glm::vec3(0.0f, 0.0f, 1.0f);
}

float Spline::widthOn(size_t segment, float t) const {
    const size_t n = points.size();
    if (n == 0) return 0.0f;
    if (n == 1 || segment >= segments()) return points[std::min(segment, n - 1)].width;
    t = std::clamp(t, 0.0f, 1.0f);
    const float s = t * t * (3.0f - 2.0f * t);
    return points[segment].width + (points[(segment + 1) % n].width - points[segment].width) * s;
}

std::vector<SplineSample> Spline::sample(float spacing) const {
    std::vector<SplineSample> out;
    const size_t segs = segments();
    if (segs == 0) return out;
    spacing = std::max(spacing, 0.01f);
    auto make = [&](size_t seg, float t) {
        SplineSample s;
        s.at = pointOn(seg, t);
        s.along = alongOn(seg, t);
        s.width = widthOn(seg, t);
        s.segment = seg;
        s.t = t;
        if (!out.empty()) s.distance = out.back().distance + glm::length(s.at - out.back().at);
        out.push_back(s);
    };
    for (size_t seg = 0; seg < segs; ++seg) {
        float len = 0.0f; // the curve's length, roughly, from 16 chords
        glm::vec3 was = pointOn(seg, 0.0f);
        for (int k = 1; k <= 16; ++k) {
            const glm::vec3 now = pointOn(seg, float(k) / 16.0f);
            len += glm::length(now - was);
            was = now;
        }
        const int steps = std::max(1, int(std::ceil(len / spacing - 1e-3f))); // 10.000001 spans of a metre are 10
        for (int k = 0; k < steps; ++k) make(seg, float(k) / float(steps));
    }
    make(segs - 1, 1.0f); // the last point (a loop: back at the first)
    return out;
}

float Spline::length() const {
    const std::vector<SplineSample> s = sample(0.25f);
    return s.empty() ? 0.0f : s.back().distance;
}

bool Spline::nearest(const glm::vec3& p, SplineSample& out, float spacing) const {
    const std::vector<SplineSample> s = sample(spacing);
    if (s.empty()) return false;
    float best = -1.0f;
    for (const SplineSample& one : s) {
        const glm::vec3 d = one.at - p;
        const float d2 = glm::dot(d, d);
        if (best < 0.0f || d2 < best) {
            best = d2;
            out = one;
        }
    }
    return true;
}

size_t Spline::insert(size_t segment, float t) {
    const size_t n = points.size();
    if (n < 2 || segment >= segments()) { // nothing to split: a point at the end
        SplinePoint p;
        if (!points.empty()) p = points.back();
        p.smooth = true;
        points.push_back(p);
        return points.size() - 1;
    }
    t = std::clamp(t, 0.0f, 1.0f);
    const size_t j = (segment + 1) % n;
    // De Casteljau: the curve split at t into two that draw the same line.
    const glm::vec3 p0 = points[segment].at, p1 = points[j].at;
    const glm::vec3 c0 = p0 + handleOut(segment), c1 = p1 + handleIn(j);
    const glm::vec3 q0 = glm::mix(p0, c0, t), q1 = glm::mix(c0, c1, t), q2 = glm::mix(c1, p1, t);
    const glm::vec3 r0 = glm::mix(q0, q1, t), r1 = glm::mix(q1, q2, t), at = glm::mix(r0, r1, t);
    SplinePoint mid;
    mid.at = at;
    mid.width = widthOn(segment, t);
    mid.smooth = points[segment].smooth && points[j].smooth;
    if (!mid.smooth) {
        mid.handle = r1 - at;
        if (!points[segment].smooth) points[segment].handle = q0 - p0;
        if (!points[j].smooth) points[j].handle = -(q2 - p1);
    }
    const size_t index = segment + 1; // a loop's last curve: the new point goes at the end, before the first comes round
    points.insert(points.begin() + std::ptrdiff_t(index), mid);
    return index;
}

namespace {

nlohmann::ordered_json splineVec(const glm::vec3& v) {
    auto tidy = [](float f) { return std::round(double(f) * 10000.0) / 10000.0; }; // a tenth of a millimetre: steady text
    return nlohmann::ordered_json::array({ tidy(v.x), tidy(v.y), tidy(v.z) });
}

bool splineReadVec(const nlohmann::json& j, glm::vec3& out) {
    if (!j.is_array() || j.size() != 3) return false;
    for (size_t i = 0; i < 3; ++i) {
        if (!j[i].is_number()) return false;
        out[int(i)] = j[i].get<float>();
    }
    return true;
}

// The spline's keys, `name` first when given (the paths file names each one).
nlohmann::ordered_json splineToOrderedJson(const Spline& s, const std::string* name = nullptr) {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    if (name) j["name"] = *name;
    j["closed"] = s.closed;
    nlohmann::ordered_json look = nlohmann::ordered_json::object();
    look["preset"] = s.look.preset;
    look["colour"] = splineVec(s.look.colour);
    if (!s.look.texture.empty()) look["texture"] = s.look.texture;
    look["thickness"] = s.look.thickness;
    look["lift"] = s.look.lift;
    look["uvMetres"] = s.look.uvMetres;
    look["followGround"] = s.look.followGround;
    j["look"] = look;
    nlohmann::ordered_json pts = nlohmann::ordered_json::array();
    for (const SplinePoint& p : s.points) {
        nlohmann::ordered_json one = nlohmann::ordered_json::object();
        one["at"] = splineVec(p.at);
        one["width"] = p.width;
        if (!p.smooth) one["handle"] = splineVec(p.handle);
        pts.push_back(one);
    }
    j["points"] = pts;
    if (!s.baked.empty()) j["baked"] = s.baked;
    return j;
}

bool splineRead(const nlohmann::json& j, Spline& out, std::string* why) {
    auto fail = [why](const std::string& w) {
        if (why) *why = w;
        return false;
    };
    if (!j.is_object()) return fail("a path is not an object");
    Spline s;
    s.closed = j.value("closed", false);
    if (const auto l = j.find("look"); l != j.end()) {
        if (!l->is_object()) return fail("\"look\" is not an object");
        s.look = splineLookPreset(l->value("preset", std::string("road")));
        if (l->contains("colour") && !splineReadVec((*l)["colour"], s.look.colour)) return fail("look.colour is not [r, g, b]");
        s.look.texture = l->value("texture", std::string());
        s.look.thickness = std::clamp(l->value("thickness", s.look.thickness), 0.0f, 10.0f);
        s.look.lift = std::clamp(l->value("lift", s.look.lift), -1.0f, 5.0f);
        s.look.uvMetres = std::clamp(l->value("uvMetres", s.look.uvMetres), 0.05f, 1000.0f);
        s.look.followGround = l->value("followGround", s.look.followGround);
    }
    const auto pts = j.find("points");
    if (pts == j.end() || !pts->is_array()) return fail("a path has no \"points\" list");
    for (const auto& p : *pts) {
        SplinePoint sp;
        if (!p.is_object() || !p.contains("at") || !splineReadVec(p["at"], sp.at)) return fail("a point has no \"at\": [x, y, z]");
        sp.width = std::clamp(p.value("width", sp.width), 0.05f, 500.0f);
        if (p.contains("handle")) {
            if (!splineReadVec(p["handle"], sp.handle)) return fail("a point's \"handle\" is not [x, y, z]");
            sp.smooth = false;
        }
        s.points.push_back(sp);
    }
    s.baked = j.value("baked", std::string());
    out = std::move(s);
    return true;
}

} // namespace

std::string Spline::toJson() const { return splineToOrderedJson(*this).dump(); }

bool Spline::fromJson(const std::string& text, std::string* why) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        if (why) *why = "not JSON";
        return false;
    }
    return splineRead(j, *this, why);
}

std::string splinesToJson(const std::vector<NamedSpline>& paths) {
    nlohmann::ordered_json all = nlohmann::ordered_json::array();
    for (const NamedSpline& p : paths) all.push_back(splineToOrderedJson(p.spline, &p.name));
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    j["format"] = "khy-paths-1";
    j["paths"] = all;
    return j.dump(2) + "\n";
}

bool splinesFromJson(const std::string& text, std::vector<NamedSpline>& out, std::string* why) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (why) *why = "not a paths file (a JSON object)";
        return false;
    }
    const auto paths = j.find("paths");
    if (paths == j.end() || !paths->is_array()) {
        if (why) *why = "no \"paths\" list";
        return false;
    }
    std::vector<NamedSpline> read;
    std::set<std::string> names;
    for (const auto& p : *paths) {
        NamedSpline ns;
        std::string w;
        if (!splineRead(p, ns.spline, &w)) {
            if (why) *why = "path " + std::to_string(read.size() + 1) + ": " + w;
            return false;
        }
        std::string name = p.is_object() ? p.value("name", std::string()) : std::string();
        if (name.empty()) name = "Path";
        const std::string base = name;
        for (int k = 2; names.count(name); ++k) name = base + " " + std::to_string(k);
        names.insert(name);
        ns.name = name;
        read.push_back(std::move(ns));
    }
    out = std::move(read);
    return true;
}

std::filesystem::path scenePathsFile(const std::filesystem::path& game, const std::string& scene) {
    return game / "paths" / ((scene.empty() ? std::string("_world") : scene) + ".paths.json");
}

bool loadScenePaths(const std::filesystem::path& file, std::vector<NamedSpline>& out, std::string* why) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        out.clear();
        return true;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (why) *why = file.string() + ": can't read";
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string w;
    if (!splinesFromJson(text, out, &w)) {
        if (why) *why = file.string() + ": " + w;
        return false;
    }
    return true;
}

namespace {

// Two triangles a b c, a c d, wound so `normal` is their front.
void roadQuadFacing(ModelMesh& m, uint32_t a, uint32_t b, uint32_t c, uint32_t d, const glm::vec3& normal) {
    const glm::vec3 pa = m.vertices[a].position, pb = m.vertices[b].position, pc = m.vertices[c].position;
    if (glm::dot(glm::cross(pb - pa, pc - pa), normal) >= 0.0f) m.indices.insert(m.indices.end(), { a, b, c, a, c, d });
    else m.indices.insert(m.indices.end(), { a, c, b, a, d, c });
}

} // namespace

ModelData splineRoadMesh(const Spline& spline, const GroundHeight& ground) {
    ModelData model;
    if (spline.segments() == 0) return model;
    const SplineLook& look = spline.look;
    float narrow = spline.points.front().width;
    for (const SplinePoint& p : spline.points) narrow = std::min(narrow, p.width);
    const std::vector<SplineSample> samples = spline.sample(std::clamp(narrow * 0.5f, 0.5f, 2.0f));
    const size_t n = samples.size();
    if (n < 2) return model;
    // The middle line, on the ground (or on the curve), lifted.
    std::vector<glm::vec3> mid(n);
    for (size_t k = 0; k < n; ++k) {
        mid[k] = samples[k].at;
        float y = mid[k].y;
        if (ground && look.followGround && ground(mid[k].x, mid[k].z, y)) mid[k].y = y;
        mid[k].y += look.lift;
    }
    if (spline.closed) mid[n - 1] = mid[0]; // the loop shuts with no step
    // Across: flat, square to the way it runs (a path straight up keeps the last good one).
    std::vector<glm::vec3> across(n, glm::vec3(1.0f, 0.0f, 0.0f));
    glm::vec3 last(1.0f, 0.0f, 0.0f);
    for (size_t k = 0; k < n; ++k) {
        const glm::vec3 a = samples[k].along;
        glm::vec3 s(a.z, 0.0f, -a.x);
        const float len = glm::length(s);
        if (len > 1e-4f) last = s / len;
        across[k] = last;
    }
    ModelMesh mesh;
    mesh.name = "road";
    mesh.material = 0;
    auto vertex = [&](const glm::vec3& p, const glm::vec3& normal, const glm::vec2& uv) {
        ModelVertex v;
        v.position = p;
        v.normal = normal;
        v.uv = uv;
        mesh.vertices.push_back(v);
        return uint32_t(mesh.vertices.size() - 1);
    };
    const float uvM = std::max(look.uvMetres, 0.05f);
    std::vector<uint32_t> leftTop(n), rightTop(n), leftEdgeTop(n), leftEdgeLow(n), rightEdgeTop(n), rightEdgeLow(n);
    std::vector<glm::vec3> up(n);
    for (size_t k = 0; k < n; ++k) {
        // Its slope from the splineNeighbours (after the ground moved them), so a road up a hill faces the sky the right way.
        const glm::vec3 fwd = mid[std::min(k + 1, n - 1)] - mid[k > 0 ? k - 1 : 0];
        glm::vec3 nrm = glm::cross(fwd, across[k]);
        if (nrm.y < 0.0f) nrm = -nrm;
        const float len = glm::length(nrm);
        up[k] = len > 1e-6f ? nrm / len : glm::vec3(0.0f, 1.0f, 0.0f);
        const float half = samples[k].width * 0.5f, v = samples[k].distance / uvM;
        const glm::vec3 l = mid[k] - across[k] * half, r = mid[k] + across[k] * half, down(0.0f, look.thickness, 0.0f);
        leftTop[k] = vertex(l, up[k], glm::vec2(0.0f, v));
        rightTop[k] = vertex(r, up[k], glm::vec2(1.0f, v));
        if (look.thickness > 0.0f) {
            leftEdgeTop[k] = vertex(l, -across[k], glm::vec2(0.0f, v));
            leftEdgeLow[k] = vertex(l - down, -across[k], glm::vec2(look.thickness / uvM, v));
            rightEdgeTop[k] = vertex(r, across[k], glm::vec2(0.0f, v));
            rightEdgeLow[k] = vertex(r - down, across[k], glm::vec2(look.thickness / uvM, v));
        }
    }
    for (size_t k = 0; k + 1 < n; ++k) {
        roadQuadFacing(mesh, leftTop[k], rightTop[k], rightTop[k + 1], leftTop[k + 1], up[k]);
        if (look.thickness > 0.0f) {
            roadQuadFacing(mesh, leftEdgeTop[k], leftEdgeTop[k + 1], leftEdgeLow[k + 1], leftEdgeLow[k], -across[k]);
            roadQuadFacing(mesh, rightEdgeTop[k], rightEdgeLow[k], rightEdgeLow[k + 1], rightEdgeTop[k + 1], across[k]);
        }
    }
    ModelMaterial mat;
    mat.name = look.preset.empty() ? std::string("road") : look.preset;
    mat.baseColor = look.colour;
    mat.roughness = 0.9f;
    mat.albedoTexture = look.texture;
    model.materials.push_back(mat);
    glm::vec3 lo(mesh.vertices.front().position), hi(lo);
    for (const ModelVertex& v : mesh.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    model.boundsMin = lo;
    model.boundsMax = hi;
    model.meshes.push_back(std::move(mesh));
    return model;
}

std::vector<glm::vec3> catmullRomThrough(const std::vector<glm::vec3>& pts, bool closed, float spacing, const glm::vec3& measure) {
    const size_t n = pts.size();
    if (n < 2) return pts;
    std::vector<glm::vec3> out;
    auto span = [&](const glm::vec3& a, const glm::vec3& b) { return glm::length((b - a) * measure); };
    auto knot = [&](const glm::vec3& a, const glm::vec3& b) { return std::sqrt(std::max(span(a, b), 1e-3f)); };
    auto at = [&](long i) { return pts[static_cast<size_t>(std::clamp(i, 0L, static_cast<long>(n) - 1))]; };
    const size_t spans = closed ? n : n - 1;
    for (size_t i = 0; i < spans; ++i) {
        glm::vec3 p0, p1, p2, p3;
        if (closed) {
            p0 = pts[(i + n - 1) % n];
            p1 = pts[i];
            p2 = pts[(i + 1) % n];
            p3 = pts[(i + 2) % n];
        } else {
            const long k = static_cast<long>(i);
            p0 = at(k - 1);
            p1 = at(k);
            p2 = at(k + 1);
            p3 = at(k + 2);
            if (i == 0) p0 = p1 * 2.0f - p2;     // a straight start
            if (i + 2 >= n) p3 = p2 * 2.0f - p1; // and end
        }
        const float t0 = 0.0f, t1 = t0 + knot(p0, p1), t2 = t1 + knot(p1, p2), t3 = t2 + knot(p2, p3);
        const int steps = std::max(4, static_cast<int>(span(p1, p2) / spacing));
        for (int s = 0; s < steps; ++s) {
            const float t = t1 + (t2 - t1) * static_cast<float>(s) / static_cast<float>(steps);
            const glm::vec3 a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1;
            const glm::vec3 a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2;
            const glm::vec3 a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3;
            const glm::vec3 b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2;
            const glm::vec3 b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3;
            out.push_back((t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2);
        }
    }
    if (!closed) out.push_back(pts.back());
    return out;
}

} // namespace khy
