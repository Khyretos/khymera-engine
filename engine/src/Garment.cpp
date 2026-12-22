// Learned from, written anew (nothing copied):
// - Bowyer 1981, "Computing Dirichlet tessellations" (The Computer Journal 24(2)) and Watson 1981, "Computing the n-dimensional
//   Delaunay tessellation with application to Voronoi polytopes" (The Computer Journal 24(2)): the incremental Delaunay triangulation.
#include "khy/DataFile.h"
#include "khy/Garment.h"
#include "khy/AnimRig.h"
#include "khy/JsonRead.h"
#include "khy/Steps.h"

#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"
#include "khy/TriangleBvh.h"

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <unordered_map>
#include <utility>

namespace khy {

namespace {

// The edge's quadratic curve at t (0..1).
glm::vec2 edgeAt(const PatternPanel& p, int edge, float t) {
    const size_t n = p.outline.size();
    const glm::vec2 a = p.outline[size_t(edge) % n], b = p.outline[(size_t(edge) + 1) % n];
    const float bow = size_t(edge) < p.curve.size() ? p.curve[size_t(edge)] : 0.0f;
    if (bow == 0.0f) return glm::mix(a, b, t);
    const glm::vec2 d = b - a;
    const float l = glm::length(d);
    if (l < 1e-9f) return a;
    // Outward, for a counter-clockwise outline: to the right of the way it runs.
    const glm::vec2 out(d.y / l, -d.x / l);
    // A control point twice as far out as the middle should bow.
    const glm::vec2 c = 0.5f * (a + b) + out * (2.0f * bow * l);
    const float u = 1.0f - t;
    return u * u * a + 2.0f * u * t * c + t * t * b;
}

constexpr int kFine = 64; // pieces an edge's curve is measured in

std::vector<float> arcLengths(const PatternPanel& p, int edge) {
    std::vector<float> s(kFine + 1, 0.0f);
    glm::vec2 prev = edgeAt(p, edge, 0.0f);
    for (int i = 1; i <= kFine; ++i) {
        const glm::vec2 q = edgeAt(p, edge, float(i) / kFine);
        s[size_t(i)] = s[size_t(i) - 1] + glm::length(q - prev);
        prev = q;
    }
    return s;
}

bool insidePolygon(const std::vector<glm::dvec2>& poly, const glm::dvec2& p) {
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const glm::dvec2 &a = poly[i], &b = poly[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) in = !in;
    }
    return in;
}

double distanceToPolygon(const std::vector<glm::dvec2>& poly, const glm::dvec2& p) {
    double best = 1e30;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const glm::dvec2 a = poly[j], ab = poly[i] - poly[j];
        const double l2 = glm::dot(ab, ab);
        const double t = l2 > 0.0 ? std::clamp(glm::dot(p - a, ab) / l2, 0.0, 1.0) : 0.0;
        best = std::min(best, glm::length(p - (a + t * ab)));
    }
    return best;
}

// Delaunay triangulation (Bowyer-Watson), counter-clockwise triangles.
// Fine for the few thousand points of a panel.
std::vector<std::array<uint32_t, 3>> delaunay(const std::vector<glm::dvec2>& pts) {
    struct Tri {
        std::array<uint32_t, 3> v;
        glm::dvec2 centre;
        double r2;
    };
    std::vector<glm::dvec2> p = pts;
    glm::dvec2 lo(1e30), hi(-1e30);
    for (const glm::dvec2& q : pts) {
        lo = glm::min(lo, q);
        hi = glm::max(hi, q);
    }
    const double size = std::max(hi.x - lo.x, hi.y - lo.y) + 1.0;
    const glm::dvec2 mid = 0.5 * (lo + hi);
    const uint32_t s0 = uint32_t(p.size());
    p.push_back(mid + glm::dvec2(-20.0 * size, -10.0 * size));
    p.push_back(mid + glm::dvec2(20.0 * size, -10.0 * size));
    p.push_back(mid + glm::dvec2(0.0, 20.0 * size));
    auto make = [&](uint32_t a, uint32_t b, uint32_t c) {
        Tri t{ { a, b, c }, glm::dvec2(0.0), 0.0 };
        const glm::dvec2 A = p[a], B = p[b], C = p[c];
        const double d = 2.0 * (A.x * (B.y - C.y) + B.x * (C.y - A.y) + C.x * (A.y - B.y));
        if (std::fabs(d) < 1e-300) {
            t.r2 = 1e300;
            t.centre = (A + B + C) / 3.0;
            return t;
        }
        const double a2 = glm::dot(A, A), b2 = glm::dot(B, B), c2 = glm::dot(C, C);
        t.centre = glm::dvec2((a2 * (B.y - C.y) + b2 * (C.y - A.y) + c2 * (A.y - B.y)) / d, (a2 * (C.x - B.x) + b2 * (A.x - C.x) + c2 * (B.x - A.x)) / d);
        const glm::dvec2 r = A - t.centre;
        t.r2 = glm::dot(r, r);
        return t;
    };
    std::vector<Tri> tris{ make(s0, s0 + 1, s0 + 2) };
    std::vector<std::pair<uint32_t, uint32_t>> hole;
    std::vector<Tri> keep;
    for (uint32_t i = 0; i < s0; ++i) {
        hole.clear();
        keep.clear();
        for (const Tri& t : tris) {
            const glm::dvec2 d = p[i] - t.centre;
            if (glm::dot(d, d) < t.r2 * (1.0 - 1e-12)) {
                for (int k = 0; k < 3; ++k) hole.push_back({ t.v[size_t(k)], t.v[size_t((k + 1) % 3)] });
            } else {
                keep.push_back(t);
            }
        }
        // The cavity's outline: its edges that only one removed triangle has.
        std::map<std::pair<uint32_t, uint32_t>, int> count;
        for (auto e : hole) ++count[{ std::min(e.first, e.second), std::max(e.first, e.second) }];
        tris.swap(keep);
        for (auto e : hole)
            if (count[{ std::min(e.first, e.second), std::max(e.first, e.second) }] == 1) tris.push_back(make(e.first, e.second, i));
    }
    std::vector<std::array<uint32_t, 3>> out;
    for (const Tri& t : tris) {
        if (t.v[0] >= s0 || t.v[1] >= s0 || t.v[2] >= s0) continue;
        std::array<uint32_t, 3> v = t.v;
        const glm::dvec2 A = p[v[0]], B = p[v[1]], C = p[v[2]];
        const double cross = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
        if (cross < 0.0) std::swap(v[1], v[2]);
        out.push_back(v);
    }
    return out;
}

glm::mat4 placement(const PatternPanel& p) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), p.position);
    m = glm::rotate(m, glm::radians(p.rotation.z), glm::vec3(0, 0, 1));
    m = glm::rotate(m, glm::radians(p.rotation.y), glm::vec3(0, 1, 0));
    m = glm::rotate(m, glm::radians(p.rotation.x), glm::vec3(1, 0, 0));
    return m;
}

glm::vec3 place(const PatternPanel& p, const glm::mat4& m, const glm::vec2& q) {
    glm::vec3 local(q, 0.0f);
    if (p.wrap > 0.0f) {
        // Rolled round a cylinder behind the panel (its axis vertical, at z = -wrap).
        const float a = q.x / p.wrap;
        local = glm::vec3(p.wrap * std::sin(a), q.y, p.wrap * std::cos(a) - p.wrap);
    }
    return glm::vec3(m * glm::vec4(local, 1.0f));
}

} // namespace

std::vector<glm::vec2> patternEdge(const PatternPanel& panel, int edge, int count) {
    std::vector<glm::vec2> out;
    if (panel.outline.size() < 2 || count < 1) return out;
    // Equal steps along the curve (not along t: a curve's ends would crowd).
    const std::vector<float> s = arcLengths(panel, edge);
    const float total = s.back();
    size_t j = 0;
    for (int k = 0; k <= count; ++k) {
        const float want = total * float(k) / float(count);
        while (j + 1 < s.size() - 1 && s[j + 1] < want) ++j;
        const float span = s[j + 1] - s[j];
        const float f = span > 0.0f ? std::clamp((want - s[j]) / span, 0.0f, 1.0f) : 0.0f;
        out.push_back(edgeAt(panel, edge, (float(j) + f) / kFine));
    }
    out.front() = edgeAt(panel, edge, 0.0f);
    out.back() = edgeAt(panel, edge, 1.0f);
    return out;
}

float patternEdgeLength(const PatternPanel& panel, int edge) {
    if (panel.outline.size() < 2) return 0.0f;
    return arcLengths(panel, edge).back();
}

float patternArea(const PatternPanel& panel, float spacing) {
    const int n = int(panel.outline.size());
    if (n < 3) return 0.0f;
    std::vector<glm::vec2> poly;
    for (int e = 0; e < n; ++e) {
        const int count = std::max(1, int(std::ceil(patternEdgeLength(panel, e) / std::max(1e-4f, spacing))));
        std::vector<glm::vec2> pts = patternEdge(panel, e, count);
        poly.insert(poly.end(), pts.begin(), pts.end() - 1);
    }
    double a = 0.0;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) a += double(poly[j].x) * double(poly[i].y) - double(poly[i].x) * double(poly[j].y);
    return float(0.5 * a);
}

GarmentBuild buildGarment(const GarmentPattern& pattern, float spacing) {
    GarmentBuild g;
    const float h = std::max(0.002f, spacing);
    std::unordered_map<std::string, size_t> byName;
    for (size_t i = 0; i < pattern.panels.size(); ++i) {
        const PatternPanel& p = pattern.panels[i];
        if (p.outline.size() < 3) {
            g.problems.push_back("panel '" + p.name + "' has fewer than 3 corners");
            continue;
        }
        if (patternArea(p) <= 0.0f) {
            g.problems.push_back("panel '" + p.name + "' runs clockwise (or has no area): its outline must go counter-clockwise, seen from outside");
            continue;
        }
        if (!byName.emplace(p.name, i).second) g.problems.push_back("two panels named '" + p.name + "'");
    }
    // How many vertices each edge gets: by its length, and both edges of a
    // seam as many as the longer needs.
    std::vector<std::vector<int>> count(pattern.panels.size());
    for (const auto& [name, i] : byName) {
        const PatternPanel& p = pattern.panels[i];
        for (int e = 0; e < int(p.outline.size()); ++e) count[i].push_back(std::max(1, int(std::lround(patternEdgeLength(p, e) / h))));
    }
    struct Seam {
        size_t a, b;
        int ea, eb;
        bool reversed;
    };
    std::vector<Seam> seams;
    for (const PatternSeam& s : pattern.seams) {
        const auto ia = byName.find(s.panelA), ib = byName.find(s.panelB);
        if (ia == byName.end() || ib == byName.end()) {
            g.problems.push_back("seam " + s.panelA + ":" + std::to_string(s.edgeA) + " - " + s.panelB + ":" + std::to_string(s.edgeB) + " names a missing panel");
            continue;
        }
        if (s.edgeA < 0 || s.edgeA >= int(count[ia->second].size()) || s.edgeB < 0 || s.edgeB >= int(count[ib->second].size())) {
            g.problems.push_back("seam " + s.panelA + ":" + std::to_string(s.edgeA) + " - " + s.panelB + ":" + std::to_string(s.edgeB) + " names a missing edge");
            continue;
        }
        if (ia->second == ib->second && s.edgeA == s.edgeB) {
            g.problems.push_back("seam sews edge " + std::to_string(s.edgeA) + " of '" + s.panelA + "' to itself");
            continue;
        }
        seams.push_back({ ia->second, ib->second, s.edgeA, s.edgeB, s.reversed });
    }
    // (Twice: a seam can raise an edge another seam then has to match.)
    for (int round = 0; round < 3; ++round)
        for (const Seam& s : seams) {
            const int n = std::max(count[s.a][size_t(s.ea)], count[s.b][size_t(s.eb)]);
            count[s.a][size_t(s.ea)] = count[s.b][size_t(s.eb)] = n;
        }
    // Each panel: its outline's vertices, then a triangular lattice inside.
    std::vector<std::vector<std::vector<uint32_t>>> edgeVerts(pattern.panels.size());
    g.panelVertices.assign(pattern.panels.size(), { 0u, 0u });
    for (size_t i = 0; i < pattern.panels.size(); ++i) {
        if (count[i].empty()) continue;
        const PatternPanel& p = pattern.panels[i];
        const glm::mat4 m = placement(p);
        const uint32_t base = uint32_t(g.mesh.positions.size());
        std::vector<glm::dvec2> pts;
        const int n = int(p.outline.size());
        edgeVerts[i].resize(size_t(n));
        for (int e = 0; e < n; ++e) {
            const std::vector<glm::vec2> along = patternEdge(p, e, count[i][size_t(e)]);
            for (size_t k = 0; k + 1 < along.size(); ++k) {
                edgeVerts[i][size_t(e)].push_back(base + uint32_t(pts.size()));
                pts.push_back(glm::dvec2(along[k]));
            }
        }
        for (int e = 0; e < n; ++e) edgeVerts[i][size_t(e)].push_back(edgeVerts[i][size_t((e + 1) % n)].front());
        const std::vector<glm::dvec2> outline = pts;
        glm::dvec2 lo(1e30), hi(-1e30);
        for (const glm::dvec2& q : outline) {
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
        }
        const double rowStep = double(h) * std::sqrt(3.0) * 0.5;
        int row = 0;
        for (const double y : khy::stepsBelow<double>(lo.y + 0.5 * rowStep, hi.y, rowStep)) {
            for (const double x : khy::stepsBelow<double>(lo.x + ((row & 1) ? 0.5 * double(h) : 0.0), hi.x, double(h))) {
                const glm::dvec2 q(x, y);
                if (insidePolygon(outline, q) && distanceToPolygon(outline, q) > 0.55 * double(h)) pts.push_back(q);
            }
            ++row;
        }
        std::vector<std::array<uint32_t, 3>> tris = delaunay(pts);
        // Inside the cut only (a curve bowing in leaves Delaunay triangles across it).
        size_t kept = 0;
        for (const auto& t : tris) {
            const glm::dvec2 c = (pts[t[0]] + pts[t[1]] + pts[t[2]]) / 3.0;
            if (!insidePolygon(outline, c)) continue;
            for (uint32_t v : t) g.mesh.indices.push_back(base + v);
            ++kept;
        }
        if (kept == 0) g.problems.push_back("panel '" + p.name + "' came out with no triangles");
        for (const glm::dvec2& q : pts) {
            g.mesh.positions.push_back(place(p, m, glm::vec2(q)));
            g.mesh.uvs.push_back(glm::vec2(q));
            g.panel.push_back(uint16_t(i));
        }
        g.panelVertices[i] = { base, uint32_t(pts.size()) };
    }
    for (const Seam& s : seams) {
        const std::vector<uint32_t>& a = edgeVerts[s.a][size_t(s.ea)];
        const std::vector<uint32_t>& b = edgeVerts[s.b][size_t(s.eb)];
        if (a.size() != b.size()) continue; // (can't happen: counts matched above)
        for (size_t k = 0; k < a.size(); ++k) {
            const uint32_t va = a[k], vb = b[s.reversed ? b.size() - 1 - k : k];
            if (va == vb) continue;
            const auto pair = std::make_pair(std::min(va, vb), std::max(va, vb));
            if (std::find(g.stitches.begin(), g.stitches.end(), pair) == g.stitches.end()) {
                g.stitches.push_back(pair);
                g.stitchSeam.push_back(uint16_t(g.seamNames.size()));
            }
        }
        g.seamNames.push_back(pattern.panels[s.a].name + ":" + std::to_string(s.ea) + " - " + pattern.panels[s.b].name + ":" + std::to_string(s.eb));
    }
    return g;
}

void GarmentSewing::begin(RigidWorld& world, const GarmentBuild& build, const SewOptions& options) {
    end(world);
    m_options = options;
    ClothDesc d;
    d.mesh = build.mesh;
    for (const auto& [a, b] : build.stitches) {
        d.mesh.seams.push_back(a);
        d.mesh.seams.push_back(b);
    }
    d.fabric = options.fabric;
    // Heavily damped (a tailor moves the pieces, nothing swings): with the
    // fabric's own damping and no gravity, every pull of a seam sets the
    // panels drifting and spinning, and they crumple.
    d.fabric.damping = std::max(d.fabric.damping, 20.0f);
    // Basic: the panels meet edge to edge at every seam, which Full's
    // cloth-against-cloth pass would hold a thickness apart. The body's
    // colliders still keep the cloth out of it.
    d.protection = ClothProtection::Basic;
    d.gravity = 0.0f;
    d.wind = 0.0f;
    m_desc = d;
    m_cloth = world.addCloth(d);
    m_active = true;
    m_time = 0.0f;
    // From the top down: the shoulders first, so the garment hangs on them
    // while the sides and sleeves close underneath (sewn all at once, the
    // seams under an arm drag the cloth round it and the shoulder slips
    // under). Each stitch closes over `seconds`, the lowest starting
    // `seconds` after the highest.
    float top = -1e30f, bottom = 1e30f;
    m_start.clear();
    for (const auto& [a, b] : build.stitches) {
        m_start.push_back(0.5f * (build.mesh.positions[a].y + build.mesh.positions[b].y));
        top = std::max(top, m_start.back());
        bottom = std::min(bottom, m_start.back());
    }
    const float span = std::max(1e-4f, top - bottom);
    const float stagger = options.topDown ? options.seconds : 0.0f;
    for (float& h : m_start) h = stagger * (top - h) / span;
    // Then a moment fully shut, still weightless, so every seam has closed
    // before gravity comes on (without it, where the last stitches end up
    // depends on the exact step they finished on).
    m_length = options.seconds + stagger + 0.2f;
    m_steps = 0;
    m_share.assign(m_start.size(), 1.0f);
}

bool GarmentSewing::update(RigidWorld& world, float dt) {
    if (!m_active) return false;
    m_time = float(++m_steps) * dt;
    for (size_t k = 0; k < m_start.size(); ++k) {
        // Smoothly: slow at the start (no yank) and at the end (no snap).
        const float t = std::clamp((m_time - m_start[k]) / std::max(dt, m_options.seconds), 0.0f, 1.0f);
        m_share[k] = 1.0f - t * t * (3.0f - 2.0f * t);
    }
    world.setClothSewing(m_cloth, m_share);
    return m_time - dt < m_length - 1e-6f; // (this step still had sewing in it)
}

float GarmentSewing::progress() const { return m_length > 0.0f ? std::clamp(m_time / m_length, 0.0f, 1.0f) : 1.0f; }

void GarmentSewing::end(RigidWorld& world) {
    if (m_active) world.removeCloth(m_cloth);
    m_active = false;
}

std::vector<uint32_t> garmentTopBand(const std::vector<glm::vec3>& positions, float band) {
    float top = -1e30f;
    for (const glm::vec3& v : positions) top = std::max(top, v.y);
    std::vector<uint32_t> out;
    for (size_t i = 0; i < positions.size(); ++i)
        if (positions[i].y >= top - band) out.push_back(uint32_t(i));
    return out;
}

float widestStitch(const GarmentBuild& build, const std::vector<glm::vec3>& positions) {
    float widest = 0.0f;
    for (const auto& [a, b] : build.stitches)
        if (a < positions.size() && b < positions.size()) widest = std::max(widest, glm::distance(positions[a], positions[b]));
    return widest;
}

std::vector<glm::vec3> sewGarment(RigidWorld& world, const GarmentBuild& build, const SewOptions& options) {
    const float dt = 1.0f / 60.0f;
    GarmentSewing sewing;
    sewing.begin(world, build, options);
    while (sewing.update(world, dt)) world.step(dt);
    std::vector<glm::vec3> p;
    world.clothPositions(sewing.cloth(), p);
    bool allAtOnce = !options.topDown;
    // G717: a top-down sewing that left a seam open (a sleeve caught under a thin arm) is sewn again with every seam at
    // once, from the same flat panels; the tighter of the two is kept.
    if (options.topDown && options.retryAllAtOnce) {
        const float first = widestStitch(build, p);
        if (first > options.maxOpenGap) {
            sewing.end(world);
            SewOptions again = options;
            again.topDown = false;
            sewing.begin(world, build, again);
            while (sewing.update(world, dt)) world.step(dt);
            std::vector<glm::vec3> q;
            world.clothPositions(sewing.cloth(), q);
            if (widestStitch(build, q) < first) {
                p = std::move(q);
                allAtOnce = true;
            }
        }
    }
    if (options.sewnAllAtOnce) *options.sewnAllAtOnce = allAtOnce;
    if (options.problems)
        for (std::string& line : openStitches(build, p, options.maxOpenGap)) options.problems->push_back(std::move(line));
    if (options.settle > 0.0f) {
        // Gravity on, sewn for good: the seams welded (one vertex each side,
        // as weldGarment() gives the game), so the weight hanging off them
        // can't pull them open again.
        ClothDesc d = sewing.desc();
        sewing.end(world);
        std::vector<uint32_t> remap;
        d.mesh = weldGarment(build, p, &remap);
        d.gravity = 1.0f;
        d.fabric.damping = options.fabric.damping;
        const int settle = int(std::ceil(options.settle / dt));
        auto settled = [&](const ClothDesc& desc) {
            const RigidWorld::ClothId id = world.addCloth(desc);
            for (int i = 0; i < settle; ++i) world.step(dt);
            std::vector<glm::vec3> q;
            world.clothPositions(id, q);
            world.removeCloth(id);
            return q;
        };
        std::vector<glm::vec3> q = settled(d);
        // G714: nothing held it up (shorts): settled again with the waistband pinned where it was sewn.
        bool held = false;
        if (options.holdIfFalls && options.holdTopBand > 0.0f) {
            const std::vector<uint32_t> band = garmentTopBand(d.mesh.positions, options.holdTopBand);
            float drop = 0.0f;
            for (uint32_t v : band)
                if (v < q.size()) drop += d.mesh.positions[v].y - q[v].y;
            if (!band.empty() && drop / float(band.size()) > 0.02f) {
                ClothDesc pinned = d;
                pinned.pinned.insert(pinned.pinned.end(), band.begin(), band.end());
                q = settled(pinned);
                held = true;
            }
        }
        if (options.heldTop) *options.heldTop = held;
        for (size_t i = 0; i < p.size(); ++i) p[i] = q[remap[i]];
    }
    sewing.end(world);
    return p;
}

std::vector<std::string> openStitches(const GarmentBuild& build, const std::vector<glm::vec3>& positions, float maxGap) {
    std::vector<int> open(build.seamNames.size(), 0), total(build.seamNames.size(), 0);
    std::vector<float> widest(build.seamNames.size(), 0.0f);
    for (size_t i = 0; i < build.stitches.size() && i < build.stitchSeam.size(); ++i) {
        const auto [a, b] = build.stitches[i];
        if (a >= positions.size() || b >= positions.size()) continue;
        const size_t seam = build.stitchSeam[i];
        if (seam >= total.size()) continue;
        const float gap = glm::distance(positions[a], positions[b]);
        ++total[seam];
        if (gap > maxGap) {
            ++open[seam];
            widest[seam] = std::max(widest[seam], gap);
        }
    }
    std::vector<std::string> out;
    for (size_t s = 0; s < open.size(); ++s)
        if (open[s] > 0)
            out.push_back("seam " + build.seamNames[s] + " is open: " + std::to_string(open[s]) + " of " + std::to_string(total[s]) +
                          " stitches wider than " + std::to_string(int(std::lround(maxGap * 1000.0f))) + " mm, widest " +
                          std::to_string(int(std::lround(widest[s] * 1000.0f))) + " mm");
    return out;
}

ClothMesh weldGarment(const GarmentBuild& build, const std::vector<glm::vec3>& positions, std::vector<uint32_t>* remap) {
    const size_t n = build.mesh.positions.size();
    std::vector<uint32_t> root(n);
    for (size_t i = 0; i < n; ++i) root[i] = uint32_t(i);
    auto find = [&](uint32_t v) {
        while (root[v] != v) v = root[v] = root[root[v]];
        return v;
    };
    for (const auto& [a, b] : build.stitches)
        if (a < n && b < n) {
            const uint32_t ra = find(a), rb = find(b);
            if (ra != rb) root[std::max(ra, rb)] = std::min(ra, rb);
        }
    std::vector<uint32_t> to(n, UINT32_MAX);
    std::vector<glm::vec3> sum;
    std::vector<int> count;
    ClothMesh m;
    for (size_t i = 0; i < n; ++i) {
        const uint32_t r = find(uint32_t(i));
        if (to[r] == UINT32_MAX) {
            to[r] = uint32_t(m.positions.size());
            m.positions.push_back(glm::vec3(0.0f));
            m.uvs.push_back(i < build.mesh.uvs.size() ? build.mesh.uvs[i] : glm::vec2(0.0f));
            sum.push_back(glm::vec3(0.0f));
            count.push_back(0);
        }
        to[i] = to[r];
        sum[to[i]] += i < positions.size() ? positions[i] : build.mesh.positions[i];
        ++count[to[i]];
    }
    for (size_t v = 0; v < m.positions.size(); ++v) m.positions[v] = sum[v] / float(count[v]);
    for (size_t t = 0; t + 2 < build.mesh.indices.size(); t += 3) {
        const uint32_t a = to[build.mesh.indices[t]], b = to[build.mesh.indices[t + 1]], c = to[build.mesh.indices[t + 2]];
        if (a == b || b == c || a == c) continue;
        m.indices.insert(m.indices.end(), { a, b, c });
        // Drawn as the panels were cut: their own uvs on either side of a seam.
        m.drawIndices.insert(m.drawIndices.end(), { build.mesh.indices[t], build.mesh.indices[t + 1], build.mesh.indices[t + 2] });
    }
    if (build.mesh.uvs.size() == n) {
        m.drawFrom = to;
        m.drawUvs = build.mesh.uvs;
    } else {
        m.drawIndices.clear();
    }
    // Round the seams off. Sewn, the two panels meet at a crease; as the
    // rest pose that crease is what the fabric's bending keeps, so a shirt
    // wears a ridge along every seam (the shoulders' stood up like a roof).
    // A few rounds of smoothing (Taubin's, which doesn't shrink) on the
    // seams and two rings round them make it the soft fold a sewn seam is.
    const size_t nv = m.positions.size();
    std::vector<std::vector<uint32_t>> ring(nv);
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = m.indices[t + size_t(k)], b = m.indices[t + size_t((k + 1) % 3)];
            ring[a].push_back(b);
            ring[b].push_back(a);
        }
    std::vector<uint8_t> near(nv, 0);
    for (size_t v = 0; v < nv; ++v) near[v] = count[v] > 1 ? 1 : 0;
    for (int grow = 0; grow < 2; ++grow) {
        const std::vector<uint8_t> was = near;
        for (size_t v = 0; v < nv; ++v)
            if (was[v])
                for (uint32_t u : ring[v]) near[u] = 1;
    }
    std::vector<glm::vec3> next = m.positions;
    for (int round = 0; round < 8; ++round) {
        const float k = round % 2 == 0 ? 0.5f : -0.53f;
        for (size_t v = 0; v < nv; ++v) {
            if (!near[v] || ring[v].empty()) continue;
            glm::vec3 mid(0.0f);
            for (uint32_t u : ring[v]) mid += m.positions[u];
            mid /= float(ring[v].size());
            next[v] = m.positions[v] + k * (mid - m.positions[v]);
        }
        m.positions = next;
    }
    if (remap) *remap = std::move(to);
    return m;
}

namespace {

PatternPanel panel(std::string name, std::vector<glm::vec2> outline, std::vector<float> curve, glm::vec3 position, glm::vec3 rotation, float wrap) {
    PatternPanel p;
    p.name = std::move(name);
    p.outline = std::move(outline);
    p.curve = std::move(curve);
    p.position = position;
    p.rotation = rotation;
    p.wrap = wrap;
    return p;
}

// G712: a body bone by its canonical name (canonicalBoneName: MakeHuman's upperarm01.L and UAL/UBC's upperarm_l are
// both "upperarm_l", wrist.L and hand_l "hand_l", neck01 and neck_01 "neck_01", upperleg01.L and thigh_l "thigh_l").
int dressBone(const ModelData& model, const char* canonical) {
    for (size_t i = 0; i < model.bones.size(); ++i)
        if (canonicalBoneName(model.bones[i].name) == canonical) return static_cast<int>(i);
    return -1;
}

// The body's own left in model space (MakeHuman faces +Z: +X; UAL/UBC face -Z: -X).
glm::vec3 bodyLeft(const ModelData& model) {
    const glm::vec3 f = modelForward(model);
    return glm::normalize(glm::cross(glm::vec3(0, 1, 0), f));
}

} // namespace

std::vector<glm::mat4> dressingPose(const ModelData& model) {
    std::vector<glm::mat4> local;
    local.reserve(model.bones.size());
    for (const ModelBone& b : model.bones) local.push_back(b.localRest);
    auto worlds = [&] {
        std::vector<glm::mat4> w(local.size());
        for (size_t i = 0; i < local.size(); ++i) w[i] = model.bones[i].parent >= 0 ? w[size_t(model.bones[i].parent)] * local[i] : local[i];
        return w;
    };
    const glm::vec3 left = bodyLeft(model);
    for (const char side : { 'l', 'r' }) {
        const int arm = dressBone(model, side == 'l' ? "upperarm_l" : "upperarm_r");
        const int wrist = dressBone(model, side == 'l' ? "hand_l" : "hand_r");
        if (arm < 0 || wrist < 0) continue;
        const std::vector<glm::mat4> w = worlds();
        const glm::vec3 joint(w[size_t(arm)][3]), hand(w[size_t(wrist)][3]);
        const glm::vec3 now = glm::normalize(hand - joint);
        const glm::vec3 want = side == 'l' ? left : -left;
        const float c = std::clamp(glm::dot(now, want), -1.0f, 1.0f);
        if (c > 0.9999f) continue;
        const glm::vec3 axis = glm::normalize(glm::cross(now, want));
        // Turned about the shoulder joint, in world space, then back into the parent's.
        const glm::mat4 turn = glm::translate(glm::mat4(1.0f), joint) * glm::rotate(glm::mat4(1.0f), std::acos(c), axis) * glm::translate(glm::mat4(1.0f), -joint);
        const int parent = model.bones[size_t(arm)].parent;
        const glm::mat4 parentWorld = parent >= 0 ? w[size_t(parent)] : glm::mat4(1.0f);
        local[size_t(arm)] = glm::inverse(parentWorld) * turn * w[size_t(arm)];
    }
    return local;
}

BodyMeasures measureBody(const ModelData& model, const std::vector<glm::mat4>& skin) {
    BodyMeasures m;
    const int arm = dressBone(model, "upperarm_l"), wrist = dressBone(model, "hand_l"), neck = dressBone(model, "neck_01");
    const int hipL = dressBone(model, "thigh_l"), hipR = dressBone(model, "thigh_r");
    if (arm < 0 || wrist < 0 || neck < 0 || hipL < 0 || hipR < 0 || skin.size() != model.bones.size()) return m;
    // G712: measured in the body's own frame (it faces +Z, its left is +X), whichever way the model faces: UAL/UBC
    // bodies face -Z. A turn about y only; MakeHuman (+Z) is unchanged.
    const glm::vec3 left = bodyLeft(model);
    const glm::mat3 toBody(glm::vec3(left.x, 0.0f, -left.z), glm::vec3(0, 1, 0), glm::vec3(left.z, 0.0f, left.x));
    // Joints: where each bone's own origin is skinned to (inverse bind back to the mesh, then posed).
    auto joint = [&](int b) { return toBody * glm::vec3(skin[size_t(b)] * glm::inverse(model.bones[size_t(b)].inverseBind) * glm::vec4(0, 0, 0, 1)); };
    m.shoulder = joint(arm);
    m.neckY = joint(neck).y;
    m.hipY = 0.5f * (joint(hipL).y + joint(hipR).y);
    m.armLength = glm::length(joint(wrist) - m.shoulder);
    // The torso's skin: what the spine, chest and collarbones move.
    // By the lower-case name (MakeHuman's spine05, breast.L; UAL/UBC's spine_01, clavicle_l, pelvis, upperarm_twist_01_l).
    auto torso = [&](const std::string& n) {
        return n == "root" || n.rfind("spine", 0) == 0 || n.rfind("breast", 0) == 0 || n.rfind("clavicle", 0) == 0 || n.rfind("pelvis", 0) == 0;
    };
    std::vector<bool> isTorso(model.bones.size()), isArm(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b) {
        std::string n = model.bones[b].name;
        for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        isTorso[b] = torso(n);
        isArm[b] = n.rfind("upperarm", 0) == 0;
    }
    float lo = 1e9f, hi = -1e9f, width = 0.0f, front = -1e9f, back = 1e9f, top = -1e9f;
    std::vector<float> armDist;
    const glm::vec3 armDir = glm::normalize(joint(wrist) - m.shoulder);
    for (const ModelMesh& mesh : model.meshes) {
        if (!mesh.skinned) continue;
        for (const ModelVertex& v : mesh.vertices) {
            int best = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[best]) best = k;
            const uint32_t b = v.joints[best];
            if (b >= model.bones.size()) continue;
            glm::vec3 p, nrm;
            skinVertex(v, skin, p, nrm);
            p = toBody * p;
            lo = std::min(lo, p.y);
            hi = std::max(hi, p.y);
            if (isTorso[b]) {
                top = std::max(top, p.y);
                // The chest, a hand's width under the armpits.
                if (p.y > m.shoulder.y - 0.25f && p.y < m.shoulder.y - 0.08f) width = std::max(width, std::fabs(p.x));
                if (p.y > m.hipY && p.y < m.shoulder.y) {
                    front = std::max(front, p.z);
                    back = std::min(back, p.z);
                }
            }
            if (isArm[b] && v.weights[best] > 0.6f) {
                const glm::vec3 d = p - m.shoulder;
                armDist.push_back(glm::length(d - glm::dot(d, armDir) * armDir));
            }
        }
    }
    if (hi > lo) m.height = hi - lo;
    if (width > 0.0f) m.chestHalfWidth = width;
    if (front > back) {
        m.chestFront = front;
        m.chestBack = back;
    }
    if (!armDist.empty()) {
        std::sort(armDist.begin(), armDist.end());
        m.armRadius = armDist[armDist.size() * 9 / 10];
    }
    return m;
}

void skinGarment(ClothDesc& d, const ModelData& model, const std::vector<glm::mat4>& dressingLocals, float looseness) {
    if (dressingLocals.size() != model.bones.size()) return;
    const std::vector<glm::mat4> skin = computeSkinMatrices(model, dressingLocals);
    d.bindPose.resize(model.bones.size());
    for (size_t i = 0; i < model.bones.size(); ++i)
        d.bindPose[i] = model.bones[i].parent >= 0 ? d.bindPose[size_t(model.bones[i].parent)] * dressingLocals[i] : dressingLocals[i];
    // The body's skin in the dressing pose, in cells for the nearest search.
    struct Point {
        glm::vec3 p;
        const ModelVertex* v;
    };
    std::vector<Point> body;
    for (const ModelMesh& mesh : model.meshes) {
        if (!mesh.skinned) continue;
        for (const ModelVertex& v : mesh.vertices) {
            glm::vec3 p, n;
            skinVertex(v, skin, p, n);
            body.push_back({ p, &v });
        }
    }
    if (body.empty()) return;
    const float cell = 0.05f;
    auto key = [&](const glm::vec3& p) {
        const glm::ivec3 c = glm::ivec3(glm::floor(p / cell));
        return (uint64_t(uint32_t(c.x) & 0x1FFFFF) << 42) | (uint64_t(uint32_t(c.y) & 0x1FFFFF) << 21) | uint64_t(uint32_t(c.z) & 0x1FFFFF);
    };
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells;
    for (uint32_t i = 0; i < body.size(); ++i) cells[key(body[i].p)].push_back(i);
    d.skin.assign(d.mesh.positions.size(), ClothDesc::SkinVertex{});
    for (size_t i = 0; i < d.mesh.positions.size(); ++i) {
        const glm::vec3 q = d.mesh.positions[i];
        float best = 1e30f;
        const Point* near = nullptr;
        // Rings of cells outwards until one has a point (and one ring more:
        // the nearest can be in the next).
        for (int r = 0, found = -1; r < 40 && (found < 0 || r <= found + 1); ++r)
            for (int x = -r; x <= r; ++x)
                for (int y = -r; y <= r; ++y)
                    for (int z = -r; z <= r; ++z) {
                        if (std::max(std::abs(x), std::max(std::abs(y), std::abs(z))) != r) continue;
                        auto it = cells.find(key(q + cell * glm::vec3(x, y, z)));
                        if (it == cells.end()) continue;
                        for (uint32_t k : it->second) {
                            const float d2 = glm::dot(body[k].p - q, body[k].p - q);
                            if (d2 < best) {
                                best = d2;
                                near = &body[k];
                                if (found < 0) found = r;
                            }
                        }
                    }
        if (!near) continue;
        ClothDesc::SkinVertex& s = d.skin[i];
        s.joints = near->v->joints;
        s.weights = near->v->weights;
        s.maxDistance = std::sqrt(best) + std::max(0.0f, looseness);
    }
}

GarmentPattern garmentTemplate(const std::string& name, const BodyMeasures& b, const GarmentStyle& style) {
    GarmentPattern g;
    g.name = name;
    if (name == "tshirt") {
        // A T-shirt with its sleeves cut in one with the body (a "kimono"
        // tee): two panels and six seams, the simplest shirt there is.
        // Edges: 0 hem, 1 side, 2 under the sleeve, 3 cuff, 4 shoulder and
        // sleeve top, 5 neckline, 6 shoulder (other side), 7 cuff, 8 under
        // the sleeve, 9 side. Cut to the body in the dressing pose, with
        // room to move (ease) everywhere.
        const float w = b.chestHalfWidth + std::max(0.0f, style.ease); // the body's half width at the chest
        const float hem = b.hipY - style.length;
        const float sleeve = b.armRadius + std::max(0.01f, 0.05f + 0.66f * (style.ease - 0.06f)); // half the sleeve's depth round the arm
        const float under = b.shoulder.y - sleeve;               // the sleeve's underside
        const float armpit = std::min(under - 0.04f, b.shoulder.y - 0.13f);
        const float cuff = b.shoulder.x + std::max(0.02f, style.sleeve);
        const float topAtCuff = b.shoulder.y + sleeve;
        const float neckHalf = 0.075f;
        const float neckTop = std::max(b.neckY, topAtCuff + 0.02f);
        const std::vector<glm::vec2> t = { { -w, hem },       { w, hem },        { w, armpit },  { cuff, under }, { cuff, topAtCuff },
                                           { neckHalf, neckTop }, { -neckHalf, neckTop }, { -cuff, topAtCuff }, { -cuff, under }, { -w, armpit } };
        const float mid = 0.5f * (b.chestFront + b.chestBack), half = 0.5f * (b.chestFront - b.chestBack);
        g.panels.push_back(panel("front", t, { 0, 0, 0, 0, 0, -std::clamp(style.neckline, 0.0f, 0.6f), 0, 0, 0, 0 }, glm::vec3(0.0f, 0.0f, mid + half + 0.04f), glm::vec3(0.0f), 0.0f));
        g.panels.push_back(panel("back", t, { 0, 0, 0, 0, 0, -0.1f, 0, 0, 0, 0 }, glm::vec3(0.0f, 0.0f, mid - half - std::max(0.0f, style.backDepth)), glm::vec3(0.0f, 180.0f, 0.0f), 0.0f));
        for (auto [front, back] : { std::pair{ 1, 9 }, { 2, 8 }, { 4, 6 }, { 6, 4 }, { 8, 2 }, { 9, 1 } }) g.seams.push_back({ "front", front, "back", back, true });
    } else if (name == "skirt") {
        // An A-line skirt: front and back, sewn up both sides. Edges: 0 hem,
        // 1 side, 2 waist, 3 side.
        const std::vector<glm::vec2> t = { { -0.30f, 0.55f }, { 0.30f, 0.55f }, { 0.19f, 1.00f }, { -0.19f, 1.00f } };
        g.panels.push_back(panel("front", t, { 0.03f, 0, 0.02f, 0 }, glm::vec3(0.0f, 0.0f, 0.06f), glm::vec3(0.0f), 0.2f));
        g.panels.push_back(panel("back", t, { 0.03f, 0, 0.02f, 0 }, glm::vec3(0.0f, 0.0f, -0.02f - std::max(0.0f, style.backDepth)), glm::vec3(0.0f, 180.0f, 0.0f), 0.2f));
        g.seams.push_back({ "front", 1, "back", 3, true });
        g.seams.push_back({ "front", 3, "back", 1, true });
    } else if (name == "tube") {
        // A plain tube, 60 cm round and 50 cm long: one panel rolled up and
        // sewn to itself. Edges: 0 bottom, 1 side, 2 top, 3 side.
        const float round = 0.6f;
        const std::vector<glm::vec2> t = { { -0.5f * round, 0.0f }, { 0.5f * round, 0.0f }, { 0.5f * round, 0.5f }, { -0.5f * round, 0.5f } };
        g.panels.push_back(panel("tube", t, {}, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f), round / (2.0f * 3.14159265f)));
        g.seams.push_back({ "tube", 1, "tube", 3, true });
    } else {
        g.name.clear();
    }
    g.wear.layer = std::clamp(style.layer, 0, 3);
    g.wear.ease = style.ease;
    g.wear.backDepth = style.backDepth;
    return g;
}

GarmentWear garmentWearForLayer(int layer) {
    static constexpr float kEase[4] = { 0.01f, 0.06f, 0.10f, 0.14f }, kBack[4] = { 0.02f, 0.04f, 0.07f, 0.10f };
    GarmentWear w;
    w.layer = std::clamp(layer, 0, 3);
    w.ease = kEase[w.layer];
    w.backDepth = kBack[w.layer];
    return w;
}

GarmentStyle garmentStyleForLayer(int layer) {
    const GarmentWear w = garmentWearForLayer(layer);
    GarmentStyle s;
    s.layer = w.layer;
    s.ease = w.ease;
    s.backDepth = w.backDepth;
    return s;
}

std::vector<size_t> dressingOrder(const std::vector<GarmentPattern>& outfit) {
    std::vector<size_t> order(outfit.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return outfit[a].wear.layer < outfit[b].wear.layer; });
    return order;
}

std::vector<std::string> garmentTemplateNames() { return { "tshirt", "skirt", "tube" }; }

std::string garmentPatternToJson(const GarmentPattern& pattern) {
    nlohmann::json j;
    j["name"] = pattern.name;
    j["fabric"] = pattern.fabric;
    j["panels"] = nlohmann::json::array();
    for (const PatternPanel& p : pattern.panels) {
        nlohmann::json q;
        q["name"] = p.name;
        q["outline"] = nlohmann::json::array();
        for (const glm::vec2& v : p.outline) q["outline"].push_back({ v.x, v.y });
        if (!p.curve.empty()) q["curve"] = p.curve;
        q["position"] = { p.position.x, p.position.y, p.position.z };
        q["rotation"] = { p.rotation.x, p.rotation.y, p.rotation.z };
        if (p.wrap > 0.0f) q["wrap"] = p.wrap;
        j["panels"].push_back(q);
    }
    j["seams"] = nlohmann::json::array();
    for (const PatternSeam& s : pattern.seams) j["seams"].push_back({ { "a", s.panelA }, { "edgeA", s.edgeA }, { "b", s.panelB }, { "edgeB", s.edgeB }, { "reversed", s.reversed } });
    j["wear"] = { { "layer", pattern.wear.layer }, { "ease", pattern.wear.ease }, { "backDepth", pattern.wear.backDepth } };
    return j.dump(2);
}

bool garmentPatternFromJson(const std::string& text, GarmentPattern& out, std::string* error) try {
    const nlohmann::json j = khy::datafile::parseJsonSafe(text);
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (j.is_discarded() || !j.is_object()) return fail("not JSON, or not an object");
    if (!j.contains("panels") || !j["panels"].is_array()) return fail("no \"panels\" list");
    GarmentPattern g;
    g.name = j.value("name", std::string());
    g.fabric = j.value("fabric", std::string("cotton"));
    auto vec = [](const nlohmann::json& v, size_t n, glm::vec3& o) {
        if (!v.is_array() || v.size() != n) return false;
        for (size_t k = 0; k < n; ++k) {
            if (!v[k].is_number()) return false;
            o[int(k)] = v[k].get<float>();
        }
        return true;
    };
    for (const nlohmann::json& q : j["panels"]) {
        if (!q.is_object()) return fail("a panel isn't an object");
        PatternPanel p;
        p.name = q.value("name", std::string());
        if (!q.contains("outline") || !q["outline"].is_array()) return fail("panel '" + p.name + "' has no \"outline\"");
        for (const nlohmann::json& v : q["outline"]) {
            glm::vec3 c(0.0f);
            if (!vec(v, 2, c)) return fail("panel '" + p.name + "': a corner isn't [x, y]");
            p.outline.push_back(glm::vec2(c));
        }
        if (q.contains("curve")) {
            if (!q["curve"].is_array()) return fail("panel '" + p.name + "': \"curve\" isn't a list");
            for (const nlohmann::json& c : q["curve"]) {
                if (!c.is_number()) return fail("panel '" + p.name + "': a curve isn't a number");
                p.curve.push_back(c.get<float>());
            }
        }
        if (q.contains("position") && !vec(q["position"], 3, p.position)) return fail("panel '" + p.name + "': \"position\" isn't [x, y, z]");
        if (q.contains("rotation") && !vec(q["rotation"], 3, p.rotation)) return fail("panel '" + p.name + "': \"rotation\" isn't [x, y, z]");
        p.wrap = q.value("wrap", 0.0f);
        g.panels.push_back(std::move(p));
    }
    if (j.contains("seams")) {
        if (!j["seams"].is_array()) return fail("\"seams\" isn't a list");
        for (const nlohmann::json& s : j["seams"]) {
            if (!s.is_object()) return fail("a seam isn't an object");
            PatternSeam e;
            e.panelA = s.value("a", std::string());
            e.edgeA = s.value("edgeA", 0);
            e.panelB = s.value("b", std::string());
            e.edgeB = s.value("edgeB", 0);
            e.reversed = s.value("reversed", true);
            g.seams.push_back(e);
        }
    }
    // G715: a file without "wear" (older ones) is worn as its layer's usual (a shirt's, layer 1).
    if (j.contains("wear")) {
        const nlohmann::json& w = j["wear"];
        if (!w.is_object()) return fail("\"wear\" isn't an object");
        g.wear = garmentWearForLayer(w.value("layer", 1));
        g.wear.ease = w.value("ease", g.wear.ease);
        g.wear.backDepth = w.value("backDepth", g.wear.backDepth);
    }
    out = std::move(g);
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
}

std::vector<uint8_t> coveredTriangles(const std::vector<glm::vec3>& underPositions, const std::vector<uint32_t>& underIndices,
                                      const std::vector<glm::vec3>& outerPositions, const std::vector<uint32_t>& outerIndices, float reach) {
    const size_t triangles = underIndices.size() / 3;
    std::vector<uint8_t> hidden(triangles, 0);
    std::vector<glm::vec3> corners;
    corners.reserve(outerIndices.size());
    for (size_t i = 0; i + 2 < outerIndices.size(); i += 3) {
        if (outerIndices[i] >= outerPositions.size() || outerIndices[i + 1] >= outerPositions.size() || outerIndices[i + 2] >= outerPositions.size())
            continue;
        for (int k = 0; k < 3; ++k) corners.push_back(outerPositions[outerIndices[i + size_t(k)]]);
    }
    if (corners.empty() || reach <= 0.0f) return hidden;
    TriangleBvh outer;
    outer.build(std::move(corners));
    for (size_t t = 0; t < triangles; ++t) {
        const uint32_t ia = underIndices[t * 3], ib = underIndices[t * 3 + 1], ic = underIndices[t * 3 + 2];
        if (ia >= underPositions.size() || ib >= underPositions.size() || ic >= underPositions.size()) continue;
        const glm::vec3 a = underPositions[ia], b = underPositions[ib], c = underPositions[ic];
        const glm::vec3 n = glm::cross(b - a, c - a);
        const float area = glm::length(n);
        if (area <= 1e-12f) continue; // no front to look out of
        const glm::vec3 out = n / area;
        // The corners pulled a little towards the middle (a corner shared with an uncovered neighbour still counts
        // as this triangle's), and the middle itself; started a hair off the surface so a touching layer is met.
        const glm::vec3 mid = (a + b + c) / 3.0f;
        const glm::vec3 probes[4] = { glm::mix(a, mid, 0.1f), glm::mix(b, mid, 0.1f), glm::mix(c, mid, 0.1f), mid };
        bool all = true;
        for (const glm::vec3& p : probes)
            if (!outer.intersect(p - out * 0.0005f, out, reach + 0.0005f).hit) {
                all = false;
                break;
            }
        hidden[t] = all ? 1 : 0;
    }
    return hidden;
}

std::vector<uint32_t> withoutTriangles(const std::vector<uint32_t>& indices, const std::vector<uint8_t>& hidden) {
    std::vector<uint32_t> out;
    out.reserve(indices.size());
    for (size_t t = 0; t * 3 + 2 < indices.size(); ++t) {
        if (t < hidden.size() && hidden[t]) continue;
        out.insert(out.end(), { indices[t * 3], indices[t * 3 + 1], indices[t * 3 + 2] });
    }
    return out;
}

} // namespace khy
