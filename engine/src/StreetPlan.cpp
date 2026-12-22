#include "khy/DataFile.h"
#include "khy/StreetPlan.h"
#include "khy/JsonRead.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

namespace khy::streetplan {

namespace {

// The half street each house's plot holds in front of its garden (housekit's streetD).
constexpr float kHalfStreet = 4.0f;
constexpr float kPi = 3.14159265358979f;

uint32_t seedFor(const Params& p, const Building& b, size_t index) {
    if (b.seed != 0) return b.seed;
    uint32_t h = p.seed * 2654435761u + static_cast<uint32_t>(index) * 40503u + 17u;
    h ^= h >> 15;
    return h ? h : 1u;
}

housekit::Params houseParams(const Params& p, const Building& b, size_t index) {
    housekit::Params h;
    h.type = b.type;
    h.units = b.type == housekit::Type::Row ? b.units : (b.type == housekit::Type::Semi ? 2 : 1);
    h.seed = seedFor(p, b, index);
    h.roof = b.roof;
    return h;
}

} // namespace

// A lot's ground in the town: the corners of its local ground rectangle turned by yaw about the vertical and moved to its origin.
void groundCorners(const Placement& p, glm::vec2 out[4]) {
    const float c = std::cos(p.yaw), s = std::sin(p.yaw);
    const glm::vec2 lo = p.groundLocal.min, hi = p.groundLocal.max;
    const glm::vec2 local[4] = { lo, { hi.x, lo.y }, hi, { lo.x, hi.y } };
    for (int i = 0; i < 4; ++i) out[i] = p.origin + glm::vec2(local[i].x * c + local[i].y * s, -local[i].x * s + local[i].y * c);
}

glm::mat4 lotFrame(const glm::vec3& origin, const glm::vec2& pos, float yawDegrees) {
    // (x, z) -> (x cos + z sin, -x sin + z cos): a turn about +y, as groundCorners turns the ground
    const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), yawDegrees * kPi / 180.0f, glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::translate(glm::mat4(1.0f), origin + glm::vec3(pos.x, 0.0f, pos.y)) * turn;
}

void lotFromFrame(const glm::mat4& frame, const glm::vec3& origin, glm::vec2& pos, float& yawDegrees) {
    const glm::vec3 at = glm::vec3(frame[3]) - origin;
    pos = glm::vec2(std::round(at.x * 100.0f) / 100.0f, std::round(at.z * 100.0f) / 100.0f);
    float yaw = std::atan2(frame[2].x, frame[2].z) * 180.0f / kPi; // where its +z (the house's back) points
    yaw = std::round(yaw * 10.0f) / 10.0f;
    if (yaw < 0.0f) yaw += 360.0f;
    if (yaw >= 360.0f) yaw -= 360.0f;
    yawDegrees = yaw;
}

namespace {

// Two ground rectangles (turned any way) overlap: separating axis test, touching edges do not count.
bool overlap(const Placement& a, const Placement& b) {
    glm::vec2 ca[4], cb[4];
    groundCorners(a, ca);
    groundCorners(b, cb);
    for (const glm::vec2* poly : { ca, cb })
        for (int i = 0; i < 2; ++i) { // the two edge directions of this rectangle
            const glm::vec2 e = poly[i + 1] - poly[i];
            const glm::vec2 axis(-e.y, e.x);
            float aMin = 1e30f, aMax = -1e30f, bMin = 1e30f, bMax = -1e30f;
            for (int k = 0; k < 4; ++k) {
                const float da = glm::dot(ca[k], axis), db = glm::dot(cb[k], axis);
                aMin = std::min(aMin, da); aMax = std::max(aMax, da);
                bMin = std::min(bMin, db); bMax = std::max(bMax, db);
            }
            const float eps = 1e-3f * glm::length(axis);
            if (aMax <= bMin + eps || bMax <= aMin + eps) return false;
        }
    return true;
}

} // namespace

Params sampleParams(uint32_t seed) {
    Params p;
    p.seed = seed;
    for (int i = 0; i < 4; ++i) p.buildings.push_back({ housekit::Type::Row, 3, 0, housekit::Roof::Loft });
    for (int i = 0; i < 2; ++i) p.buildings.push_back({ housekit::Type::Semi, 2, 0, housekit::Roof::Loft });
    for (int i = 0; i < 2; ++i) p.buildings.push_back({ housekit::Type::Villa, 1, 0, housekit::Roof::Loft });
    return p;
}

Params massParams(int count, uint32_t seed) {
    Params p;
    p.seed = seed;
    for (int i = 0; i < count; ++i) {
        const int k = i % 6; // 4 rows, 1 semi, 1 villa in every six
        if (k < 4) p.buildings.push_back({ housekit::Type::Row, 3, 0, housekit::Roof::Loft });
        else if (k == 4) p.buildings.push_back({ housekit::Type::Semi, 2, 0, housekit::Roof::Loft });
        else p.buildings.push_back({ housekit::Type::Villa, 1, 0, housekit::Roof::Loft });
    }
    return p;
}

Town layout(const Params& params) {
    Town t;
    t.params = params;
    const size_t n = params.buildings.size();
    // Each building's plot, to know the sizes before anything is placed (generation is cheap beside the walk check, but the
    // plot is all we need here, so the check is the part of generate() that runs again in build()).
    std::vector<housekit::Rect> plots(n);
    float deepest = 0.0f;
    for (size_t i = 0; i < n; ++i) {
        const housekit::House h = housekit::generate(houseParams(params, params.buildings[i], i));
        plots[i] = h.plot;
        deepest = std::max(deepest, h.plot.max.y - h.plot.min.y); // from the street's middle line to the back fence
    }
    const float pitch = 2.0f * deepest; // two sides back to back
    // The sides take lots in turn until they are streetLength long.
    float cursor[2] = { 0.0f, 0.0f };
    int street = 0;
    bool south = false;
    for (size_t i = 0; i < n; ++i) {
        const housekit::Rect& pl = plots[i];
        const float w = pl.max.x - pl.min.x;
        auto full = [&](bool side) { return cursor[side ? 1 : 0] > 0.0f && cursor[side ? 1 : 0] + w > params.streetLength; };
        if (full(south)) south = !south;          // this side is full: the other one
        if (full(south)) {                        // both: the next street
            ++street;
            cursor[0] = cursor[1] = 0.0f;
            south = false;
        }
        const float zc = float(street) * pitch;
        const float x = cursor[south ? 1 : 0];
        Placement p;
        p.building = params.buildings[i];
        p.street = street;
        p.south = south;
        p.groundLocal = { { pl.min.x, pl.min.y + kHalfStreet }, pl.max };
        if (!south) {
            p.yaw = 0.0f;
            p.origin = { x - pl.min.x, zc - pl.min.y };
            p.plot = { { x, zc }, { x + w, zc + (pl.max.y - pl.min.y) } };
            p.ground = { { x, zc + kHalfStreet }, p.plot.max };
        } else {
            p.yaw = kPi;
            p.origin = { x + pl.max.x, zc + pl.min.y };
            p.plot = { { x, zc - (pl.max.y - pl.min.y) }, { x + w, zc } };
            p.ground = { p.plot.min, { x + w, zc - kHalfStreet } };
        }
        cursor[south ? 1 : 0] = x + w;
        t.lots.push_back(p);
        // After a lot the sides alternate, so a street fills evenly.
        south = !south;
    }
    int streets = t.lots.empty() ? 0 : 1;
    for (const Placement& p : t.lots) streets = std::max(streets, p.street + 1);
    for (int s = 0; s < streets; ++s) {
        Street st;
        st.z = float(s) * pitch;
        st.x0 = 0.0f;
        st.x1 = 0.0f;
        for (const Placement& p : t.lots)
            if (p.street == s) st.x1 = std::max(st.x1, p.plot.max.x);
        st.width = 2.0f * kHalfStreet;
        t.streets.push_back(st);
    }
    bool first = true;
    for (const Placement& p : t.lots) {
        t.bounds = first ? p.plot : housekit::Rect{ glm::min(t.bounds.min, p.plot.min), glm::max(t.bounds.max, p.plot.max) };
        first = false;
        t.homes += p.building.type == housekit::Type::Row ? p.building.units : (p.building.type == housekit::Type::Semi ? 2 : 1);
    }
    return t;
}

Town sampleTown(uint32_t seed) { return layout(sampleParams(seed)); }

namespace {
bool readLayout(const std::string& text, Town* town, std::string* why) try {
    auto fail = [&](const std::string& m) { if (why) *why = m; return false; };
    nlohmann::json j = khy::datafile::parseJsonSafe(text);
    if (j.is_discarded() || !j.is_object()) return fail("the layout is not a JSON object");
    Town t;
    if (j.contains("streets")) {
        if (!j["streets"].is_array()) return fail("streets is a list of {id, width, points}");
        for (const auto& js : j["streets"]) {
            Street st;
            st.id = js.value("id", std::string());
            st.width = js.value("width", 8.0f);
            if (js.contains("points") && js["points"].is_array())
                for (const auto& pt : js["points"]) {
                    if (!pt.is_array() || pt.size() < 2) return fail("a street point is [x, z]");
                    st.points.push_back({ pt[0].get<float>(), pt[1].get<float>() });
                }
            t.streets.push_back(std::move(st));
        }
    }
    if (!j.contains("lots") || !j["lots"].is_array()) return fail("lots is a list of {building, units, seed, pos, yaw}");
    size_t n = 0;
    for (const auto& jl : j["lots"]) {
        Placement p;
        const std::string kind = jl.value("building", std::string());
        if (!housekit::typeFromName(kind, &p.building.type)) return fail("lot " + std::to_string(n + 1) + ": building is \"row\", \"semi\" or \"villa\"");
        p.building.units = jl.value("units", p.building.type == housekit::Type::Row ? 3 : (p.building.type == housekit::Type::Semi ? 2 : 1));
        p.building.seed = jl.value("seed", 0u);
        if (jl.contains("roof") && !housekit::roofFromName(jl["roof"].get<std::string>(), &p.building.roof))
            return fail("lot " + std::to_string(n + 1) + ": roof is \"loft\", \"attic\" or \"flat\"");
        if (!jl.contains("pos") || !jl["pos"].is_array() || jl["pos"].size() < 2) return fail("lot " + std::to_string(n + 1) + ": pos is [x, z]");
        p.origin = { jl["pos"][0].get<float>(), jl["pos"][1].get<float>() };
        p.yaw = jl.value("yaw", 0.0f) * kPi / 180.0f;
        p.streetId = jl.value("street", std::string());
        t.params.buildings.push_back(p.building);
        t.lots.push_back(std::move(p));
        ++n;
    }
    // The plots, from the generated houses.
    bool first = true;
    for (size_t i = 0; i < t.lots.size(); ++i) {
        Placement& p = t.lots[i];
        const housekit::House h = housekit::generate(houseParams(t.params, p.building, i));
        p.groundLocal = { { h.plot.min.x, h.plot.min.y + kHalfStreet }, h.plot.max };
        const float c = std::cos(p.yaw), s = std::sin(p.yaw);
        auto bounds = [&](const housekit::Rect& r) {
            const glm::vec2 q[4] = { r.min, { r.max.x, r.min.y }, r.max, { r.min.x, r.max.y } };
            housekit::Rect o{ { 1e30f, 1e30f }, { -1e30f, -1e30f } };
            for (const glm::vec2& v : q) {
                const glm::vec2 w = p.origin + glm::vec2(v.x * c + v.y * s, -v.x * s + v.y * c);
                o.min = glm::min(o.min, w);
                o.max = glm::max(o.max, w);
            }
            return o;
        };
        p.plot = bounds(h.plot);
        p.ground = bounds(p.groundLocal);
        t.bounds = first ? p.plot : housekit::Rect{ glm::min(t.bounds.min, p.plot.min), glm::max(t.bounds.max, p.plot.max) };
        first = false;
        t.homes += static_cast<int>(h.unitRects.size());
    }
    *town = std::move(t);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}
} // namespace

bool parseLayout(const std::string& text, Town* town, std::string* why) {
    try {
        return readLayout(text, town, why);
    } catch (const nlohmann::json::exception& e) { // "yaw": "north", a street that is a number...
        if (why) *why = std::string("a value of the wrong kind: ") + e.what();
        return false;
    }
}

std::string toLayoutJson(const Town& town) {
    nlohmann::json j;
    j["streets"] = nlohmann::json::array();
    std::vector<std::string> ids(town.streets.size());
    for (size_t k = 0; k < town.streets.size(); ++k) {
        const Street& st = town.streets[k];
        ids[k] = st.id.empty() ? "s" + std::to_string(k + 1) : st.id;
        nlohmann::json pts = nlohmann::json::array();
        if (!st.points.empty())
            for (const glm::vec2& q : st.points) pts.push_back({ q.x, q.y });
        else {
            pts.push_back({ st.x0, st.z });
            pts.push_back({ st.x1, st.z });
        }
        j["streets"].push_back({ { "id", ids[k] }, { "width", st.width }, { "points", pts } });
    }
    j["lots"] = nlohmann::json::array();
    for (size_t i = 0; i < town.lots.size(); ++i) {
        const Placement& p = town.lots[i];
        nlohmann::json l;
        l["building"] = housekit::typeName(p.building.type);
        l["units"] = p.building.type == housekit::Type::Row ? p.building.units : (p.building.type == housekit::Type::Semi ? 2 : 1);
        l["seed"] = seedFor(town.params, p.building, i); // the one its house is made from: the file gives the same house
        if (p.building.roof != housekit::Roof::Loft) l["roof"] = housekit::roofName(p.building.roof);
        l["pos"] = { p.origin.x, p.origin.y };
        l["yaw"] = std::round(p.yaw * 180.0f / kPi * 1000.0f) / 1000.0f;
        const std::string street = !p.streetId.empty() ? p.streetId
                                   : (p.street >= 0 && static_cast<size_t>(p.street) < ids.size() ? ids[static_cast<size_t>(p.street)] : std::string());
        if (!street.empty()) l["street"] = street;
        j["lots"].push_back(std::move(l));
    }
    return j.dump(1);
}

Town generate(const GenerateParams& g) {
    Params p;
    p.seed = g.seed;
    p.streetLength = std::max(20.0f, g.streetLength);
    // The mix as a sequence spread evenly (a low-discrepancy pick): every kind turns up in its share along each street.
    const float weights[3] = { std::max(0.0f, g.rowWeight), std::max(0.0f, g.semiWeight), std::max(0.0f, g.villaWeight) };
    const float total = weights[0] + weights[1] + weights[2];
    float owed[3] = { 0.0f, 0.0f, 0.0f };
    for (int i = 0; i < std::max(0, g.count); ++i) {
        int pick = 0;
        if (total > 0.0f) {
            for (int k = 0; k < 3; ++k) owed[k] += weights[k] / total;
            pick = static_cast<int>(std::max_element(owed, owed + 3) - owed);
            owed[pick] -= 1.0f;
        }
        const housekit::Type type = pick == 0 ? housekit::Type::Row : (pick == 1 ? housekit::Type::Semi : housekit::Type::Villa);
        p.buildings.push_back({ type, type == housekit::Type::Row ? std::clamp(g.rowUnits, 1, 12) : (type == housekit::Type::Semi ? 2 : 1), 0, g.roof });
    }
    Town t = layout(p);
    // The cross streets at both ends of the streets: blocks closed all round. They run along z from the first street to the last,
    // a half street past each end lot (the lots start at x = 0), so no lot stands on one.
    if (!t.streets.empty()) {
        float x1 = 0.0f;
        for (const Street& st : t.streets) x1 = std::max(x1, st.x1);
        const float z0 = t.streets.front().z, z1 = t.streets.back().z;
        for (const float x : { -kHalfStreet, x1 + kHalfStreet }) {
            Street c;
            c.width = 2.0f * kHalfStreet;
            c.id = x < 0.0f ? "cross_west" : "cross_east";
            c.points = { { x, z0 - kHalfStreet }, { x, z1 + kHalfStreet } };
            t.streets.push_back(c);
        }
        for (Street& st : t.streets)
            if (st.points.empty()) { st.x0 = -kHalfStreet; st.x1 = x1 + kHalfStreet; } // the long streets meet the cross streets
        t.bounds.min.x = std::min(t.bounds.min.x, -2.0f * kHalfStreet);
        t.bounds.max.x = std::max(t.bounds.max.x, x1 + 2.0f * kHalfStreet);
    }
    return t;
}

housekit::House houseFor(const Town& town, size_t lot) {
    return housekit::generate(houseParams(town.params, town.lots[lot].building, lot));
}

Summary build(const Town& town) {
    using Clock = std::chrono::steady_clock;
    Summary s;
    for (size_t i = 0; i < town.lots.size(); ++i) {
        const auto t0 = Clock::now();
        const housekit::House h = houseFor(town, i);
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        s.buildMs += ms;
        s.slowestMs = std::max(s.slowestMs, ms);
        ++s.houses;
        s.homes += static_cast<int>(h.unitRects.size());
        s.pieces += static_cast<int>(h.pieces.size());
        s.joints += static_cast<int>(h.joints.size());
        s.groundM2 += static_cast<double>(town.lots[i].ground.max.x - town.lots[i].ground.min.x) *
                      (double(town.lots[i].ground.max.y - town.lots[i].ground.min.y));
        if (h.report.ok()) ++s.livable;
        else s.notLivable.push_back(std::string(housekit::typeName(h.params.type)) + " seed " + std::to_string(h.params.seed) + ": " +
                                    (h.report.lines.empty() ? std::string("not livable") : h.report.lines.back()));
    }
    for (size_t i = 0; i < town.lots.size(); ++i)
        for (size_t j = i + 1; j < town.lots.size(); ++j)
            if (overlap(town.lots[i], town.lots[j])) ++s.overlaps;
    return s;
}

} // namespace khy::streetplan
