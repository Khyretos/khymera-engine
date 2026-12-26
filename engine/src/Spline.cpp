// Paths and roads as curves (khy/Spline.h, G781, docs/PATHS.md).
#include "khy/Spline.h"

#include "khy/JsonRead.h"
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
    } else if (name == "street") { // the road with a pavement and a kerb each side (a town's street)
        l.preset = "street";
        l.pavement = 2.0f;
        l.kerb = 0.12f;
    } else if (name == "stream") { // water along the path: its bed dug under the points, the water a little below them
        l.preset = "stream";
        l.colour = glm::vec3(0.16f, 0.27f, 0.30f);
        l.lift = -0.25f;
        l.depth = 0.8f;
        l.thickness = 0.0f;
        l.followGround = false;
    } else if (name == "wall") { // a stone retaining wall, 2 m above the curve, its footing 0.4 m under the ground
        l.preset = "wall";
        l.colour = glm::vec3(0.46f, 0.44f, 0.40f);
        l.thickness = 0.4f;
        l.lift = 0.0f;
        l.height = 2.0f;
        l.uvMetres = 2.0f;
        l.followGround = false;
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

bool Spline::hasTag(const std::string& tag) const { return std::find(tags.begin(), tags.end(), tag) != tags.end(); }

std::vector<std::string> splineTagsFromText(const std::string& text) {
    std::vector<std::string> out;
    std::string word;
    auto flush = [&] {
        if (!word.empty() && std::find(out.begin(), out.end(), word) == out.end()) out.push_back(word);
        word.clear();
    };
    for (const char c : text) {
        if (c == ',' || c == ' ' || c == '\t' || c == ';') flush();
        else word += c;
    }
    flush();
    return out;
}

std::string splineTagsText(const std::vector<std::string>& tags) {
    std::string out;
    for (const std::string& t : tags) out += (out.empty() ? "" : ", ") + t;
    return out;
}

float Spline::widest() const {
    float w = 0.0f;
    for (const SplinePoint& p : points) w = std::max(w, p.width);
    return w;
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
    if (s.look.pavement > 0.0f || splineLookPreset(s.look.preset).pavement > 0.0f) { // a street with none says so
        look["pavement"] = s.look.pavement;
        look["kerb"] = s.look.kerb;
        look["pavementColour"] = splineVec(s.look.pavementColour);
    }
    if (s.look.preset == "wall" || s.look.height != splineLookPreset(s.look.preset).height) look["height"] = s.look.height;
    if (s.look.depth != splineLookPreset(s.look.preset).depth) look["depth"] = s.look.depth;
    j["look"] = look;
    if (!s.tags.empty()) j["tags"] = s.tags;
    nlohmann::ordered_json pts = nlohmann::ordered_json::array();
    for (const SplinePoint& p : s.points) {
        nlohmann::ordered_json one = nlohmann::ordered_json::object();
        one["at"] = splineVec(p.at);
        one["width"] = p.width;
        if (!p.smooth) one["handle"] = splineVec(p.handle);
        pts.push_back(one);
    }
    j["points"] = pts;
    if (!s.props.empty()) {
        nlohmann::ordered_json rows = nlohmann::ordered_json::array();
        for (const SplineProps& r : s.props) {
            nlohmann::ordered_json one = nlohmann::ordered_json::object();
            one["asset"] = r.asset;
            one["spacing"] = r.spacing;
            one["offset"] = r.offset;
            one["startAt"] = r.startAt;
            one["side"] = r.side;
            one["turn"] = r.turn;
            one["randomTurn"] = r.randomTurn;
            one["seed"] = r.seed;
            if (!r.placed.empty()) one["placed"] = r.placed;
            rows.push_back(one);
        }
        j["props"] = rows;
    }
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
        s.look.pavement = std::clamp(l->value("pavement", s.look.pavement), 0.0f, 50.0f);
        s.look.kerb = std::clamp(l->value("kerb", s.look.kerb), 0.0f, 2.0f);
        if (l->contains("pavementColour") && !splineReadVec((*l)["pavementColour"], s.look.pavementColour))
            return fail("look.pavementColour is not [r, g, b]");
        s.look.height = std::clamp(l->value("height", s.look.height), 0.05f, 100.0f);
        s.look.depth = std::clamp(l->value("depth", s.look.depth), 0.0f, 50.0f);
    }
    if (const auto tags = j.find("tags"); tags != j.end()) {
        if (!tags->is_array()) return fail("\"tags\" is not a list of words");
        for (const auto& t : *tags) {
            if (!t.is_string()) return fail("a tag is not a word");
            const std::string word = t.get<std::string>();
            if (!word.empty() && std::find(s.tags.begin(), s.tags.end(), word) == s.tags.end()) s.tags.push_back(word);
        }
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
    if (const auto rows = j.find("props"); rows != j.end()) {
        if (!rows->is_array()) return fail("\"props\" is not a list");
        for (const auto& r : *rows) {
            if (!r.is_object()) return fail("a row of props is not an object");
            SplineProps one;
            one.asset = r.value("asset", std::string());
            one.spacing = std::clamp(r.value("spacing", one.spacing), 0.25f, 10000.0f);
            one.offset = std::clamp(r.value("offset", one.offset), -500.0f, 500.0f);
            one.startAt = std::max(0.0f, r.value("startAt", one.startAt));
            one.side = r.value("side", one.side);
            if (one.side != "left" && one.side != "right") one.side = "both";
            one.turn = r.value("turn", one.turn);
            one.randomTurn = std::clamp(r.value("randomTurn", one.randomTurn), 0.0f, 180.0f);
            one.seed = r.value("seed", one.seed);
            if (const auto placed = r.find("placed"); placed != r.end() && placed->is_array())
                for (const auto& k : *placed)
                    if (k.is_string()) one.placed.push_back(k.get<std::string>());
            s.props.push_back(std::move(one));
        }
    }
    s.baked = j.value("baked", std::string());
    out = std::move(s);
    return true;
}

} // namespace

std::string Spline::toJson() const { return splineToOrderedJson(*this).dump(); }

bool Spline::fromJson(const std::string& text, std::string* why) try {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        if (why) *why = "not JSON";
        return false;
    }
    return splineRead(j, *this, why);
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

std::string splinesToJson(const std::vector<NamedSpline>& paths) {
    nlohmann::ordered_json all = nlohmann::ordered_json::array();
    for (const NamedSpline& p : paths) all.push_back(splineToOrderedJson(p.spline, &p.name));
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    j["format"] = "khy-paths-1";
    j["paths"] = all;
    return j.dump(2) + "\n";
}

bool splinesFromJson(const std::string& text, std::vector<NamedSpline>& out, std::string* why) try {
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
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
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

namespace {

// Another road as its middle line and half widths, flat (x, z): what the junction tests look at.
struct SplineRoadLine {
    std::vector<glm::vec2> at;
    std::vector<float> half;
    float pavement = 0.0f;
};

SplineRoadLine splineRoadLineOf(const Spline& s) {
    SplineRoadLine r;
    r.pavement = s.look.pavement;
    for (const SplineSample& one : s.sample(0.5f)) {
        r.at.emplace_back(one.at.x, one.at.z);
        r.half.push_back(one.width * 0.5f);
    }
    return r;
}

// True when `p` lies on the road: within its half width (plus `extra`) of its middle line.
bool splineOnRoadLine(const SplineRoadLine& r, const glm::vec2& p, float extra) {
    for (size_t k = 0; k + 1 < r.at.size(); ++k) {
        const glm::vec2 a = r.at[k], ab = r.at[k + 1] - a;
        const float len2 = glm::dot(ab, ab);
        const float t = len2 > 1e-9f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
        const float reach = r.half[k] + (r.half[k + 1] - r.half[k]) * t + extra;
        if (glm::length(p - (a + ab * t)) < reach) return true;
    }
    return false;
}

glm::vec2 splineFlat(const glm::vec3& v) { return glm::vec2(v.x, v.z); }

} // namespace

ModelData splineRoadMesh(const Spline& spline, const GroundHeight& ground, const std::vector<SplineCrossing>& crossings) {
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
    // The roads it meets: where it gives way, its middle lies on the other road (that bit of it is left out).
    std::vector<SplineRoadLine> others;
    std::vector<bool> givesWay;
    for (const SplineCrossing& c : crossings)
        if (c.other && c.other != &spline && c.other->segments() > 0) {
            others.push_back(splineRoadLineOf(*c.other));
            givesWay.push_back(c.giveWay);
        }
    std::vector<uint8_t> under(n, 0);
    bool lowered = false;
    for (size_t k = 0; k < n; ++k)
        for (size_t o = 0; o < others.size() && !under[k]; ++o)
            if (givesWay[o] && splineOnRoadLine(others[o], splineFlat(mid[k]), 0.0f)) under[k] = 1;
    for (size_t k = 0; k < n && !lowered; ++k) lowered = under[k] != 0;
    if (lowered)
        for (glm::vec3& m : mid) m.y -= 0.015f; // under the other road's edge, never level with it
    ModelMesh mesh;
    mesh.name = "road";
    mesh.material = 0;
    auto vertex = [](ModelMesh& into, const glm::vec3& p, const glm::vec3& normal, const glm::vec2& uv) {
        ModelVertex v;
        v.position = p;
        v.normal = normal;
        v.uv = uv;
        into.vertices.push_back(v);
        return uint32_t(into.vertices.size() - 1);
    };
    const float uvM = std::max(look.uvMetres, 0.05f);
    std::vector<uint32_t> leftTop(n), rightTop(n), leftEdgeTop(n), leftEdgeLow(n), rightEdgeTop(n), rightEdgeLow(n);
    std::vector<glm::vec3> up(n);
    for (size_t k = 0; k < n; ++k) {
        // Its slope from the neighbours (after the ground moved them), so a road up a hill faces the sky the right way.
        const glm::vec3 fwd = mid[std::min(k + 1, n - 1)] - mid[k > 0 ? k - 1 : 0];
        glm::vec3 nrm = glm::cross(fwd, across[k]);
        if (nrm.y < 0.0f) nrm = -nrm;
        const float len = glm::length(nrm);
        up[k] = len > 1e-6f ? nrm / len : glm::vec3(0.0f, 1.0f, 0.0f);
        const float half = samples[k].width * 0.5f, v = samples[k].distance / uvM;
        const glm::vec3 l = mid[k] - across[k] * half, r = mid[k] + across[k] * half, down(0.0f, look.thickness, 0.0f);
        leftTop[k] = vertex(mesh, l, up[k], glm::vec2(0.0f, v));
        rightTop[k] = vertex(mesh, r, up[k], glm::vec2(1.0f, v));
        if (look.thickness > 0.0f) {
            leftEdgeTop[k] = vertex(mesh, l, -across[k], glm::vec2(0.0f, v));
            leftEdgeLow[k] = vertex(mesh, l - down, -across[k], glm::vec2(look.thickness / uvM, v));
            rightEdgeTop[k] = vertex(mesh, r, across[k], glm::vec2(0.0f, v));
            rightEdgeLow[k] = vertex(mesh, r - down, across[k], glm::vec2(look.thickness / uvM, v));
        }
    }
    for (size_t k = 0; k + 1 < n; ++k) {
        if (under[k] && under[k + 1]) continue; // on the road it gives way to: that one's surface is there
        roadQuadFacing(mesh, leftTop[k], rightTop[k], rightTop[k + 1], leftTop[k + 1], up[k]);
        if (look.thickness > 0.0f) {
            roadQuadFacing(mesh, leftEdgeTop[k], leftEdgeTop[k + 1], leftEdgeLow[k + 1], leftEdgeLow[k], -across[k]);
            roadQuadFacing(mesh, rightEdgeTop[k], rightEdgeLow[k], rightEdgeLow[k + 1], rightEdgeTop[k + 1], across[k]);
        }
    }
    // The pavements: a kerb face up from the road's edge, a flat top out to the pavement's width, a face down outside.
    ModelMesh walk;
    walk.name = "pavement";
    walk.material = 1;
    if (look.pavement > 0.0f) {
        const float pw = look.pavement;
        const glm::vec3 lift(0.0f, look.kerb, 0.0f), drop(0.0f, look.kerb + look.thickness, 0.0f);
        for (const float side : { -1.0f, 1.0f }) {
            std::vector<uint8_t> blocked(n, 0); // this bit of pavement would lie on a road (or on the pavement of one it gives way to)
            for (size_t k = 0; k < n; ++k) {
                const glm::vec2 centre = splineFlat(mid[k] + across[k] * side * (samples[k].width * 0.5f + pw * 0.5f));
                for (size_t o = 0; o < others.size() && !blocked[k]; ++o)
                    if (splineOnRoadLine(others[o], centre, givesWay[o] ? others[o].pavement : 0.0f)) blocked[k] = 1;
            }
            std::vector<uint32_t> in(n), out(n), kerbLow(n), kerbTop(n), outTop(n), outLow(n);
            for (size_t k = 0; k < n; ++k) {
                const glm::vec3 dir = across[k] * side;
                const glm::vec3 edge = mid[k] + dir * (samples[k].width * 0.5f), rim = edge + dir * pw;
                const float v = samples[k].distance / uvM;
                in[k] = vertex(walk, edge + lift, up[k], glm::vec2(0.0f, v));
                out[k] = vertex(walk, rim + lift, up[k], glm::vec2(pw / uvM, v));
                kerbLow[k] = vertex(walk, edge, -dir, glm::vec2(0.0f, v));
                kerbTop[k] = vertex(walk, edge + lift, -dir, glm::vec2(look.kerb / uvM, v));
                outTop[k] = vertex(walk, rim + lift, dir, glm::vec2(0.0f, v));
                outLow[k] = vertex(walk, rim + lift - drop, dir, glm::vec2((look.kerb + look.thickness) / uvM, v));
            }
            for (size_t k = 0; k + 1 < n; ++k) {
                if (blocked[k] || blocked[k + 1]) continue; // a junction: the other road goes through here
                const glm::vec3 dir = across[k] * side;
                roadQuadFacing(walk, in[k], out[k], out[k + 1], in[k + 1], up[k]);
                roadQuadFacing(walk, kerbLow[k], kerbTop[k], kerbTop[k + 1], kerbLow[k + 1], -dir);
                roadQuadFacing(walk, outTop[k], outLow[k], outLow[k + 1], outTop[k + 1], dir);
            }
        }
    }
    ModelMaterial mat;
    mat.name = look.preset.empty() ? std::string("road") : look.preset;
    mat.baseColor = look.colour;
    mat.roughness = 0.9f;
    mat.albedoTexture = look.texture;
    model.materials.push_back(mat);
    bool first = true;
    glm::vec3 lo(0.0f), hi(0.0f);
    for (const ModelMesh* m : { &mesh, &walk })
        for (const uint32_t i : m->indices) {
            const glm::vec3 p = m->vertices[i].position;
            lo = first ? p : glm::min(lo, p);
            hi = first ? p : glm::max(hi, p);
            first = false;
        }
    model.boundsMin = lo;
    model.boundsMax = hi;
    model.meshes.push_back(std::move(mesh));
    if (!walk.indices.empty()) {
        ModelMaterial slabs;
        slabs.name = "pavement";
        slabs.baseColor = look.pavementColour;
        slabs.roughness = 0.85f;
        model.materials.push_back(slabs);
        model.meshes.push_back(std::move(walk));
    }
    return model;
}

ModelData splineWallMesh(const Spline& spline, const GroundHeight& ground) {
    ModelData model;
    if (spline.segments() == 0) return model;
    const SplineLook& look = spline.look;
    const std::vector<SplineSample> samples = spline.sample(1.0f);
    const size_t n = samples.size();
    if (n < 2) return model;
    ModelMesh mesh;
    mesh.name = "wall";
    mesh.material = 0;
    std::vector<glm::vec3> across(n), top(n), bottom(n);
    glm::vec3 last(1.0f, 0.0f, 0.0f);
    for (size_t k = 0; k < n; ++k) {
        const glm::vec3 a = samples[k].along;
        glm::vec3 side(a.z, 0.0f, -a.x);
        if (glm::length(side) > 1e-4f) last = glm::normalize(side);
        across[k] = last;
        float y = samples[k].at.y, groundY = y;
        const bool onGround = ground && ground(samples[k].at.x, samples[k].at.z, groundY);
        const float base = onGround && look.followGround ? groundY : y;
        top[k] = glm::vec3(samples[k].at.x, base + look.lift + look.height, samples[k].at.z);
        bottom[k] = glm::vec3(samples[k].at.x, std::min(onGround ? groundY : y, y) - std::max(look.thickness, 0.0f), samples[k].at.z);
    }
    if (spline.closed) {
        top[n - 1] = top[0];
        bottom[n - 1] = bottom[0];
        across[n - 1] = across[0];
    }
    const float uvM = std::max(look.uvMetres, 0.05f);
    auto vertex = [&](const glm::vec3& p, const glm::vec3& normal, const glm::vec2& uv) {
        ModelVertex v;
        v.position = p;
        v.normal = normal;
        v.uv = uv;
        mesh.vertices.push_back(v);
        return uint32_t(mesh.vertices.size() - 1);
    };
    // Each face its own vertices (hard edges): the top, then each side face, then the two ends.
    for (const float side : { 0.0f, -1.0f, 1.0f }) {
        std::vector<uint32_t> a(n), b(n);
        for (size_t k = 0; k < n; ++k) {
            const float half = samples[k].width * 0.5f, v = samples[k].distance / uvM;
            const glm::vec3 l = across[k] * -half, r = across[k] * half;
            if (side == 0.0f) { // the top: left to right at the top
                a[k] = vertex(top[k] + l, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec2(0.0f, v));
                b[k] = vertex(top[k] + r, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec2(samples[k].width / uvM, v));
            } else { // a face: bottom to top on that side
                const glm::vec3 off = side < 0.0f ? l : r, normal = across[k] * side;
                a[k] = vertex(bottom[k] + off, normal, glm::vec2(v, 0.0f));
                b[k] = vertex(top[k] + off, normal, glm::vec2(v, (top[k].y - bottom[k].y) / uvM));
            }
        }
        for (size_t k = 0; k + 1 < n; ++k) {
            const glm::vec3 facing = side == 0.0f ? glm::vec3(0.0f, 1.0f, 0.0f) : across[k] * side;
            roadQuadFacing(mesh, a[k], b[k], b[k + 1], a[k + 1], facing);
        }
    }
    if (!spline.closed) // the two ends, closed
        for (const size_t k : { size_t(0), n - 1 }) {
            const glm::vec3 out = samples[k].along * (k == 0 ? -1.0f : 1.0f);
            const glm::vec3 half = across[k] * (samples[k].width * 0.5f);
            const uint32_t a = vertex(bottom[k] - half, out, glm::vec2(0.0f, 0.0f)), b = vertex(bottom[k] + half, out, glm::vec2(1.0f, 0.0f)),
                           c = vertex(top[k] + half, out, glm::vec2(1.0f, 1.0f)), d = vertex(top[k] - half, out, glm::vec2(0.0f, 1.0f));
            roadQuadFacing(mesh, a, b, c, d, out);
        }
    ModelMaterial mat;
    mat.name = "wall";
    mat.baseColor = look.colour;
    mat.roughness = 0.95f;
    mat.albedoTexture = look.texture;
    model.materials.push_back(mat);
    glm::vec3 lo = mesh.vertices.front().position, hi = lo;
    for (const ModelVertex& v : mesh.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    model.boundsMin = lo;
    model.boundsMax = hi;
    model.meshes.push_back(std::move(mesh));
    return model;
}

std::vector<glm::vec3> splineWaterLine(const Spline& spline) {
    std::vector<glm::vec3> out;
    for (const SplineSample& one : spline.sample(1.0f)) out.push_back(one.at + glm::vec3(0.0f, spline.look.lift, 0.0f));
    return out;
}

std::vector<SplinePlace> splinePropPlaces(const Spline& spline, const SplineProps& props, const GroundHeight& ground) {
    std::vector<SplinePlace> out;
    if (spline.segments() == 0 || !(props.spacing >= 0.25f)) return out;
    const std::vector<SplineSample> samples = spline.sample(0.25f);
    if (samples.size() < 2) return out;
    const float total = samples.back().distance;
    std::vector<int> sides;
    if (props.side != "right") sides.push_back(-1);
    if (props.side != "left") sides.push_back(1);
    size_t k = 0;
    const float start = std::max(0.0f, props.startAt);
    for (size_t index = 0; start + float(index) * props.spacing <= total + 1e-3f; ++index) {
        const float d = start + float(index) * props.spacing;
        while (k + 2 < samples.size() && samples[k + 1].distance < d) ++k;
        const SplineSample &a = samples[k], &b = samples[k + 1];
        const float span = std::max(b.distance - a.distance, 1e-6f), t = std::clamp((d - a.distance) / span, 0.0f, 1.0f);
        const glm::vec3 at = glm::mix(a.at, b.at, t);
        glm::vec3 along = glm::mix(a.along, b.along, t);
        along.y = 0.0f;
        if (glm::length(along) < 1e-5f) along = glm::vec3(0.0f, 0.0f, 1.0f);
        along = glm::normalize(along);
        const glm::vec3 left(along.z, 0.0f, -along.x); // on your left walking along it
        const float reach = (a.width + (b.width - a.width) * t) * 0.5f + spline.look.pavement + props.offset;
        const float facing = glm::degrees(std::atan2(-along.x, -along.z)); // yaw 0 faces -z
        for (const int side : sides) {
            SplinePlace p;
            p.side = side;
            p.at = at + (side < 0 ? left : -left) * reach;
            float y = p.at.y;
            if (ground && ground(p.at.x, p.at.z, y)) p.at.y = y;
            // The same random turn every time for the same seed, copy and side.
            uint32_t h = props.seed * 2654435761u ^ uint32_t(index) * 40503u ^ uint32_t(side + 2) * 97u;
            h ^= h >> 15;
            h *= 2246822519u;
            h ^= h >> 13;
            const float random = (float(h & 0xffffu) / 65535.0f * 2.0f - 1.0f) * props.randomTurn;
            p.yawDegrees = facing + (side < 0 ? -props.turn : props.turn) + random;
            out.push_back(p);
        }
    }
    return out;
}

std::vector<glm::vec3> catmullRomThrough(const std::vector<glm::vec3>& pts, bool closed, float spacing, const glm::vec3& measure) {
    const size_t n = pts.size();
    std::vector<glm::vec3> out;
    if (n < 2) { // nothing to join: the point as it is (one by one: GCC 13 took a whole copy for an out-of-bounds memmove)
        if (n == 1) out.push_back(pts.front());
        return out;
    }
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
