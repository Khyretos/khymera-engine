// Pieces cut where an object is hit (kke/ImpactFracture.h, task 144).
// Learned from Müller et al. 2013 and Hahn and Wojtan 2016 (see the
// header); written anew.
#include "kke/ImpactFracture.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

namespace kke {

namespace {

constexpr float kOnPlane = 1e-6f; // m: a corner this close to a cutting plane is on it

glm::vec3 newellNormal(const std::vector<glm::vec3>& p) {
    glm::vec3 n(0.0f);
    for (size_t i = 0; i < p.size(); ++i) {
        const glm::vec3& a = p[i];
        const glm::vec3& b = p[(i + 1) % p.size()];
        n += glm::vec3((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y));
    }
    return n;
}

// Corners closer than 1e-6 m to the one before them are one corner.
void dropRepeats(std::vector<glm::vec3>& p) {
    size_t n = 0;
    for (size_t i = 0; i < p.size(); ++i)
        if (n == 0 || glm::dot(p[i] - p[n - 1], p[i] - p[n - 1]) > 1e-12f) p[n++] = p[i];
    while (n > 1 && glm::dot(p[0] - p[n - 1], p[0] - p[n - 1]) <= 1e-12f) --n;
    p.resize(n);
}

struct Rng {
    uint32_t s;
    float next() {
        // xorshift32: the same numbers on every machine.
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return float(s >> 8) * (1.0f / float(1u << 24));
    }
};

glm::vec4 plane(const glm::vec3& n, float d) {
    const float len = glm::length(n);
    return len > 1e-20f ? glm::vec4(n / len, d / len) : glm::vec4(0.0f, 0.0f, 0.0f, 1e30f);
}

} // namespace

float ConvexSolid::volume() const {
    if (faces.empty() || faces[0].corners.empty()) return 0.0f;
    const glm::vec3 o = faces[0].corners[0];
    float v = 0.0f;
    for (const ConvexPolygon& f : faces)
        for (size_t i = 1; i + 1 < f.corners.size(); ++i) v += glm::dot(f.corners[0] - o, glm::cross(f.corners[i] - o, f.corners[i + 1] - o));
    return v / 6.0f;
}

glm::vec3 ConvexSolid::centre() const {
    if (faces.empty() || faces[0].corners.empty()) return glm::vec3(0.0f);
    const glm::vec3 o = faces[0].corners[0];
    glm::vec3 c(0.0f);
    float v = 0.0f;
    for (const ConvexPolygon& f : faces)
        for (size_t i = 1; i + 1 < f.corners.size(); ++i) {
            const float t = glm::dot(f.corners[0] - o, glm::cross(f.corners[i] - o, f.corners[i + 1] - o));
            c += t * (o + f.corners[0] + f.corners[i] + f.corners[i + 1]) * 0.25f;
            v += t;
        }
    return std::fabs(v) > 1e-20f ? c / v : o;
}

std::vector<glm::vec3> ConvexSolid::corners() const {
    std::vector<glm::vec3> out;
    for (const ConvexPolygon& f : faces)
        for (const glm::vec3& p : f.corners)
            if (std::none_of(out.begin(), out.end(), [&](const glm::vec3& q) { return glm::dot(p - q, p - q) < 1e-10f; })) out.push_back(p);
    return out;
}

void ConvexSolid::bounds(glm::vec3& lo, glm::vec3& hi) const {
    lo = glm::vec3(1e30f);
    hi = glm::vec3(-1e30f);
    for (const ConvexPolygon& f : faces)
        for (const glm::vec3& p : f.corners) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
}

std::vector<glm::vec3> clipPolygon(const std::vector<glm::vec3>& poly, const glm::vec3& n, float d) {
    std::vector<glm::vec3> out;
    if (poly.empty()) return out;
    // All of it inside (most clips of most faces): as it is.
    bool outside = false;
    for (const glm::vec3& p : poly)
        if (glm::dot(n, p) - d > kOnPlane) {
            outside = true;
            break;
        }
    if (!outside) return poly;
    out.reserve(poly.size() + 2);
    for (size_t i = 0; i < poly.size(); ++i) {
        const glm::vec3& a = poly[i];
        const glm::vec3& b = poly[(i + 1) % poly.size()];
        const float da = glm::dot(n, a) - d, db = glm::dot(n, b) - d;
        if (da <= kOnPlane) out.push_back(a);
        if ((da < -kOnPlane && db > kOnPlane) || (da > kOnPlane && db < -kOnPlane)) out.push_back(a + (b - a) * (da / (da - db)));
    }
    dropRepeats(out);
    if (out.size() < 3) out.clear();
    return out;
}

ConvexSolid clipSolid(const ConvexSolid& solid, const glm::vec3& n, float d, uint32_t capTag) {
    // Nothing on the far side: unchanged. All of it there: gone.
    bool above = false, below = false;
    for (const ConvexPolygon& f : solid.faces)
        for (const glm::vec3& p : f.corners) {
            const float s = glm::dot(n, p) - d;
            above = above || s > kOnPlane;
            below = below || s < -kOnPlane;
        }
    if (!above) return solid;
    ConvexSolid out;
    if (!below) return out;
    std::vector<glm::vec3> cut;
    for (const ConvexPolygon& f : solid.faces) {
        ConvexPolygon kept;
        kept.tag = f.tag;
        kept.corners = clipPolygon(f.corners, n, d);
        for (const glm::vec3& p : kept.corners)
            if (std::fabs(glm::dot(n, p) - d) <= 2.0f * kOnPlane + 1e-6f * std::fabs(d)) cut.push_back(p);
        if (kept.corners.size() >= 3) out.faces.push_back(std::move(kept));
    }
    if (cut.size() >= 3 && !out.faces.empty()) {
        // The cap: the cut corners in order round their middle, facing along n.
        glm::vec3 mid(0.0f);
        for (const glm::vec3& p : cut) mid += p;
        mid /= float(cut.size());
        const glm::vec3 u = glm::normalize(std::fabs(n.x) < 0.9f ? glm::cross(n, glm::vec3(1, 0, 0)) : glm::cross(n, glm::vec3(0, 1, 0)));
        const glm::vec3 v = glm::cross(n, u);
        std::vector<std::pair<float, glm::vec3>> around;
        around.reserve(cut.size());
        for (const glm::vec3& p : cut) around.emplace_back(std::atan2(glm::dot(p - mid, v), glm::dot(p - mid, u)), p);
        std::sort(around.begin(), around.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        ConvexPolygon cap;
        cap.tag = capTag;
        for (const auto& [angle, p] : around) cap.corners.push_back(p);
        dropRepeats(cap.corners);
        if (cap.corners.size() >= 3 && polygonArea(cap.corners) > 1e-12f) out.faces.push_back(std::move(cap));
    }
    if (out.faces.size() < 4) out.faces.clear();
    return out;
}

float polygonArea(const std::vector<glm::vec3>& poly) { return poly.size() < 3 ? 0.0f : 0.5f * glm::length(newellNormal(poly)); }

glm::vec3 polygonCentre(const std::vector<glm::vec3>& poly) {
    if (poly.empty()) return glm::vec3(0.0f);
    glm::vec3 c(0.0f);
    float a = 0.0f;
    for (size_t i = 1; i + 1 < poly.size(); ++i) {
        const float t = 0.5f * glm::length(glm::cross(poly[i] - poly[0], poly[i + 1] - poly[0]));
        c += t * (poly[0] + poly[i] + poly[i + 1]) / 3.0f;
        a += t;
    }
    if (a > 1e-20f) return c / a;
    for (const glm::vec3& p : poly) c += p;
    return c / float(poly.size());
}

std::vector<glm::vec3> overlapOnTriangle(std::vector<glm::vec3> a, const glm::vec3& t0, const glm::vec3& t1, const glm::vec3& t2) {
    const glm::vec3 t[3] = { t0, t1, t2 };
    const glm::vec3 m = glm::cross(t1 - t0, t2 - t0);
    if (glm::dot(m, m) < 1e-24f) return {};
    for (int i = 0; i < 3 && !a.empty(); ++i) {
        const glm::vec3 e = t[(i + 1) % 3] - t[i];
        const glm::vec3 n = -glm::cross(m, e); // inside: (m x e).(x - t_i) >= 0
        const float len = glm::length(n);
        if (len < 1e-20f) return {};
        a = clipPolygon(a, n / len, glm::dot(n / len, t[i]));
    }
    return a;
}

std::vector<ConvexSolid> voronoiCells(const ConvexSolid& box, const std::vector<glm::vec3>& seeds, std::vector<uint32_t>& cells) {
    std::vector<ConvexSolid> out;
    cells.clear();
    std::vector<std::pair<float, uint32_t>> order;
    for (uint32_t k = 0; k < seeds.size(); ++k) {
        order.clear();
        for (uint32_t j = 0; j < seeds.size(); ++j)
            if (j != k) order.emplace_back(glm::length(seeds[j] - seeds[k]), j);
        std::sort(order.begin(), order.end());
        ConvexSolid s = box;
        for (const auto& [d, j] : order) {
            const glm::vec3 n = seeds[j] - seeds[k];
            const glm::vec4 pl = plane(n, glm::dot(n, (seeds[j] + seeds[k]) * 0.5f));
            s = clipSolid(s, glm::vec3(pl), pl.w, kSiblingTag | j);
            if (s.empty()) break;
        }
        if (s.empty() || s.volume() <= 1e-12f) continue;
        out.push_back(std::move(s));
        cells.push_back(k);
    }
    return out;
}

ConvexSolid boxSolid(const glm::vec3& lo, const glm::vec3& hi, uint32_t tag) {
    const glm::vec3 p[8] = { { lo.x, lo.y, lo.z }, { hi.x, lo.y, lo.z }, { lo.x, hi.y, lo.z }, { hi.x, hi.y, lo.z },
                             { lo.x, lo.y, hi.z }, { hi.x, lo.y, hi.z }, { lo.x, hi.y, hi.z }, { hi.x, hi.y, hi.z } };
    // Counter-clockwise seen from outside.
    static constexpr int kFaces[6][4] = { { 0, 4, 6, 2 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 2, 3, 1 }, { 4, 5, 7, 6 } };
    ConvexSolid s;
    for (const auto& f : kFaces) s.faces.push_back({ { p[f[0]], p[f[1]], p[f[2]], p[f[3]] }, tag });
    return s;
}

ConvexSolid planesSolid(const std::vector<glm::vec4>& planes, const glm::vec3& lo, const glm::vec3& hi, uint32_t tag) {
    ConvexSolid s = boxSolid(lo, hi, tag);
    for (const glm::vec4& p : planes) {
        s = clipSolid(s, glm::vec3(p), p.w, tag);
        if (s.empty()) break;
    }
    return s;
}

ConvexSolid dopSolid(const std::vector<glm::vec3>& points, int directions, uint32_t tag) {
    if (points.size() < 4) return {};
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : points) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    // Müller 2013 equations (2) and (3): the 14-dop and 26-dop directions.
    static const glm::vec3 kDirs[] = { { 1, 1, 1 },  { -1, 1, 1 }, { 1, -1, 1 }, { 1, 1, -1 }, { 0, 1, 1 },  { 0, -1, 1 },
                                       { 1, 0, 1 },  { -1, 0, 1 }, { 1, 1, 0 },  { -1, 1, 0 } };
    const size_t use = directions >= 26 ? 10 : directions >= 14 ? 4 : 0;
    std::vector<glm::vec4> planes;
    for (size_t k = 0; k < use; ++k) {
        const glm::vec3 n = glm::normalize(kDirs[k]);
        float most = -1e30f, least = 1e30f;
        for (const glm::vec3& p : points) {
            most = std::max(most, glm::dot(n, p));
            least = std::min(least, glm::dot(n, p));
        }
        planes.push_back(glm::vec4(n, most));
        planes.push_back(glm::vec4(-n, -least));
    }
    return planesSolid(planes, lo, hi, tag);
}

size_t ImpactPattern::cellCount() const {
    if (kind == ImpactPatternKind::Web) return spokes.empty() ? 0 : spokes.size() * (rings.size() / spokes.size() + 1);
    return seeds.size();
}

ImpactPattern makeImpactPattern(const glm::vec3& origin, const ImpactPatternOptions& o) {
    ImpactPattern p;
    p.kind = o.kind;
    p.origin = origin;
    Rng rng{ o.seed * 2654435761u + 0x9e3779b9u };
    if (rng.s == 0) rng.s = 1;
    for (int i = 0; i < 3; ++i) rng.next();
    // Pattern z along the hit, turned about it at random (no two hits alike).
    const glm::vec3 z = glm::length(o.direction) > 1e-6f ? glm::normalize(o.direction) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 helper = std::fabs(z.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    glm::vec3 x = glm::normalize(glm::cross(helper, z));
    glm::vec3 y = glm::cross(z, x);
    const float spin = rng.next() * 2.0f * std::numbers::pi_v<float>;
    const glm::vec3 xs = x * std::cos(spin) + y * std::sin(spin);
    y = glm::cross(z, xs);
    x = xs;
    // Rows x, y, z: object -> pattern rotation (glm is column-major).
    glm::mat3 rot = glm::transpose(glm::mat3(x, y, z));
    glm::mat3 stretch(1.0f);
    if (o.stretch > 1.0f && glm::length(o.grain) > 1e-6f && o.kind != ImpactPatternKind::Web) {
        // Lengths along the grain shrink in pattern space: cells there are
        // round, so in object space they are `stretch` times longer along it.
        const glm::vec3 g = glm::normalize(o.grain);
        stretch = glm::mat3(1.0f) - (1.0f - 1.0f / o.stretch) * glm::outerProduct(g, g);
    }
    p.toPattern = rot * stretch;
    const float smallest = std::max(o.smallest, 0.005f);
    const float extent = std::max(o.extent, smallest * 2.0f);
    auto size = [&](float r) { return smallest + o.growth * r + (r > o.reach ? 2.0f * o.growth * (r - o.reach) : 0.0f); };
    if (o.kind == ImpactPatternKind::Web) {
        // Spokes about 3 cells apart at the crater's edge, 6 to 16, jittered.
        const int n = std::clamp(int(std::lround(2.0f * std::numbers::pi_v<float> * std::max(o.reach, smallest) / (3.0f * smallest))), 6, 16);
        const float step = 2.0f * std::numbers::pi_v<float> / float(n);
        for (int i = 0; i < n; ++i) p.spokes.push_back((float(i) + 0.35f * (rng.next() - 0.5f)) * step);
        // Rings: the first a cell out, each next one further by its size.
        std::vector<float> radii;
        float ringAt = smallest;
        while (ringAt < extent && radii.size() < 12 && size_t(n) * (radii.size() + 2) <= std::max<size_t>(o.maxCells, 12)) {
            radii.push_back(ringAt);
            ringAt += size(ringAt) * 1.2f;
        }
        for (float r : radii)
            for (int i = 0; i < n; ++i) p.rings.push_back(r * (0.8f + 0.4f * rng.next()));
        return p;
    }
    // Shards / splinters: Voronoi nodes, dense at the hit and fewer away
    // from it (Müller 2013 §3.1), placed by dart throwing from the centre out.
    struct Candidate {
        float r;
        glm::vec3 at;
    };
    std::vector<Candidate> cands;
    const size_t tries = std::max<size_t>(o.maxCells, 4) * 24;
    cands.reserve(tries + 1);
    for (size_t t = 0; t < tries; ++t) {
        // Biased towards the centre (radius ~ u^2), uniform in direction.
        const float u = rng.next();
        const float r = extent * u * u;
        const float cz = 2.0f * rng.next() - 1.0f, a = 2.0f * std::numbers::pi_v<float> * rng.next();
        const float s = std::sqrt(std::max(0.0f, 1.0f - cz * cz));
        cands.push_back({ r, glm::vec3(s * std::cos(a), s * std::sin(a), cz) * r });
    }
    // One node just inside the surface at the hit: the crater's middle.
    cands.push_back({ 0.0f, glm::vec3(0.0f, 0.0f, 0.5f * smallest) });
    std::stable_sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& b) { return a.r < b.r; });
    for (const Candidate& c : cands) {
        if (p.seeds.size() >= o.maxCells) break;
        const float h = size(c.r);
        bool ok = true;
        for (const glm::vec3& s : p.seeds) {
            const float d2 = glm::dot(c.at - s, c.at - s);
            const float need = 0.8f * std::min(h, size(glm::length(s)));
            if (d2 < need * need) {
                ok = false;
                break;
            }
        }
        if (ok) p.seeds.push_back(c.at);
    }
    return p;
}

ImpactCut cutWithPattern(const ConvexSolid& piece, const ImpactPattern& pattern) {
    ImpactCut out;
    if (piece.empty()) return out;
    const glm::mat3& T = pattern.toPattern;
    const glm::mat3 Tt = glm::transpose(T);
    // A plane n'.x' <= d' in pattern space, in object space.
    auto toObject = [&](const glm::vec3& n, float d) {
        const glm::vec3 no = Tt * n;
        return plane(no, d + glm::dot(no, pattern.origin));
    };
    std::vector<glm::vec3> corners = piece.corners();
    std::vector<glm::vec3> pc(corners.size());
    glm::vec3 c(0.0f);
    for (size_t i = 0; i < corners.size(); ++i) {
        pc[i] = T * (corners[i] - pattern.origin);
        c += pc[i];
    }
    c /= float(std::max<size_t>(pc.size(), 1));
    float r = 0.0f;
    for (const glm::vec3& q : pc) r = std::max(r, glm::length(q - c));

    auto keep = [&](ConvexSolid&& s, uint32_t cell, std::vector<glm::vec4>&& planes) {
        if (s.empty() || s.volume() <= 1e-12f) return;
        out.pieces.push_back(std::move(s));
        out.cell.push_back(cell);
        out.planes.push_back(std::move(planes));
    };

    if (pattern.kind == ImpactPatternKind::Web) {
        const size_t n = pattern.spokes.size();
        if (n < 3) return out;
        const size_t rings = pattern.rings.size() / n;
        auto dirOf = [&](size_t i) { return glm::vec3(std::cos(pattern.spokes[i % n]), std::sin(pattern.spokes[i % n]), 0.0f); };
        auto ringAt = [&](size_t ring, size_t i) { return pattern.rings[ring * n + (i % n)] * dirOf(i); };
        // Cell (ring k, sector i): k = 0 inside the first ring, k = rings outside the last.
        for (size_t k = 0; k <= rings; ++k)
            for (size_t i = 0; i < n; ++i) {
                std::vector<glm::vec4> planes;
                std::vector<uint32_t> other;
                const glm::vec3 a = dirOf(i), b = dirOf(i + 1);
                // Between spoke i and i + 1.
                planes.push_back(toObject(-glm::vec3(-a.y, a.x, 0.0f), 0.0f));
                other.push_back(uint32_t(k * n + (i + n - 1) % n));
                planes.push_back(toObject(glm::vec3(-b.y, b.x, 0.0f), 0.0f));
                other.push_back(uint32_t(k * n + (i + 1) % n));
                auto chord = [&](size_t ring) {
                    const glm::vec3 P = ringAt(ring, i), Q = ringAt(ring, i + 1);
                    glm::vec3 m(Q.y - P.y, P.x - Q.x, 0.0f); // out of the ring
                    if (glm::dot(m, P) < 0.0f) m = -m;
                    return std::make_pair(m, glm::dot(m, P));
                };
                if (k < rings) {
                    const auto [m, d] = chord(k);
                    planes.push_back(toObject(m, d));
                    other.push_back(uint32_t((k + 1) * n + i));
                }
                if (k > 0) {
                    const auto [m, d] = chord(k - 1);
                    planes.push_back(toObject(-m, -d));
                    other.push_back(uint32_t((k - 1) * n + i));
                }
                ConvexSolid s = piece;
                for (size_t q = 0; q < planes.size() && !s.empty(); ++q) s = clipSolid(s, glm::vec3(planes[q]), planes[q].w, kSiblingTag | other[q]);
                keep(std::move(s), uint32_t(k * n + i), std::move(planes));
            }
        if (out.pieces.size() < 2) {
            out = {};
            out.pieces.push_back(piece);
            out.cell.push_back(0);
            out.planes.emplace_back();
        }
        return out;
    }

    const std::vector<glm::vec3>& seeds = pattern.seeds;
    if (seeds.size() < 2) {
        out.pieces.push_back(piece);
        out.cell.push_back(0);
        out.planes.emplace_back();
        return out;
    }
    // Which cells can reach the piece: a point of it (within r of c) is no
    // further than |c - q| + r from the node q nearest c, so a node more than
    // |c - q| + 2r from c owns none of it.
    float nearest = 1e30f;
    for (const glm::vec3& s : seeds) nearest = std::min(nearest, glm::length(s - c));
    std::vector<std::pair<float, uint32_t>> order;
    for (uint32_t k = 0; k < seeds.size(); ++k) {
        const float dk = glm::length(seeds[k] - c);
        if (dk > nearest + 2.0f * r + 1e-6f) continue;
        // Planes towards nodes further than twice its reach can't touch the piece.
        const float reach = dk + r;
        order.clear();
        for (uint32_t j = 0; j < seeds.size(); ++j) {
            if (j == k) continue;
            const float dj = glm::length(seeds[j] - seeds[k]);
            if (dj * 0.5f <= reach + 1e-6f) order.emplace_back(dj, j);
        }
        std::sort(order.begin(), order.end());
        ConvexSolid s = piece;
        std::vector<glm::vec4> planes;
        // How far the cell's part of the piece reaches from its node, in
        // pattern space: a node more than twice that away can't cut it, and
        // nodes come nearest first, so the rest can't either.
        auto reachOf = [&](const ConvexSolid& solid) {
            float most = 0.0f;
            for (const ConvexPolygon& f : solid.faces)
                for (const glm::vec3& x : f.corners) most = std::max(most, glm::length(T * (x - pattern.origin) - seeds[k]));
            return most;
        };
        float reachNow = reachOf(s);
        for (const auto& [dist, j] : order) {
            if (dist * 0.5f > reachNow + 1e-6f) break;
            const glm::vec3 n = seeds[j] - seeds[k];
            const glm::vec4 pl = toObject(n, glm::dot(n, (seeds[j] + seeds[k]) * 0.5f));
            // Only planes that cut it change it (and are needed to clip the parent's drawn faces).
            bool above = false;
            for (const ConvexPolygon& f : s.faces) {
                for (const glm::vec3& x : f.corners)
                    if (glm::dot(glm::vec3(pl), x) - pl.w > 1e-6f) {
                        above = true;
                        break;
                    }
                if (above) break;
            }
            if (!above) continue;
            s = clipSolid(s, glm::vec3(pl), pl.w, kSiblingTag | j);
            if (s.empty()) break;
            planes.push_back(pl);
            reachNow = reachOf(s);
        }
        keep(std::move(s), k, std::move(planes));
    }
    if (out.pieces.size() < 2) { // welded: inside one cell, it isn't cut
        out = {};
        out.pieces.push_back(piece);
        out.cell.push_back(0);
        out.planes.emplace_back();
    }
    return out;
}

float hertzContactTime(float e1, float nu1, float e2, float nu2, float mass, float radius, float speed) {
    // Hahn and Wojtan 2016 §5.1 (after Johnson, "Contact Mechanics"):
    // E* = [(1 - nu1^2) / E1 + (1 - nu2^2) / E2]^-1, t = 2.87 (m^2 / (E*^2 R v))^(1/5).
    const float inv = (1.0f - nu1 * nu1) / std::max(e1, 1.0f) + (1.0f - nu2 * nu2) / std::max(e2, 1.0f);
    const double estar = 1.0 / double(std::max(inv, 1e-20f));
    const double m = std::max(double(mass), 1e-6), r = std::max(double(radius), 1e-4), v = std::max(double(speed), 1e-3);
    return float(2.87 * std::pow(m * m / (estar * estar * r * v), 0.2));
}

float impactReach(float impulse, float contactTime, float tensileStrength, float energy, float crushEnergy) {
    if (!(impulse > 0.0f)) return 0.0f;
    // A half-sine pulse: its peak is pi/2 x the mean force J / t. The stress
    // under a point load falls as F / (2 pi r^2); past where it drops under
    // the tensile strength nothing cracks.
    const float force = 0.5f * std::numbers::pi_v<float> * impulse / std::max(contactTime, 1e-7f);
    const float byStress = std::sqrt(force / (2.0f * std::numbers::pi_v<float> * std::max(tensileStrength, 1.0f)));
    if (!(energy > 0.0f) || !(crushEnergy > 0.0f)) return byStress;
    // And no bigger than the half ball the hit's energy can break up.
    const float byEnergy = std::cbrt(energy * 1.5f / (std::numbers::pi_v<float> * crushEnergy));
    return std::min(byStress, byEnergy);
}

glm::vec3 largestPrincipal(const glm::mat3& m, float* value) {
    // Cyclic Jacobi rotations on a copy (row/col index as a[i][j], symmetric).
    float a[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) a[i][j] = 0.5f * (m[j][i] + m[i][j]);
    float v[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    for (int sweep = 0; sweep < 12; ++sweep) {
        const float off = a[0][1] * a[0][1] + a[0][2] * a[0][2] + a[1][2] * a[1][2];
        if (off < 1e-20f * (a[0][0] * a[0][0] + a[1][1] * a[1][1] + a[2][2] * a[2][2]) + 1e-30f) break;
        for (int p = 0; p < 2; ++p)
            for (int q = p + 1; q < 3; ++q) {
                if (std::fabs(a[p][q]) < 1e-30f) continue;
                const float theta = 0.5f * (a[q][q] - a[p][p]) / a[p][q];
                const float t = (theta >= 0.0f ? 1.0f : -1.0f) / (std::fabs(theta) + std::sqrt(theta * theta + 1.0f));
                const float cs = 1.0f / std::sqrt(t * t + 1.0f), sn = t * cs;
                for (int k = 0; k < 3; ++k) { // a = J^T a J
                    const float akp = a[k][p], akq = a[k][q];
                    a[k][p] = cs * akp - sn * akq;
                    a[k][q] = sn * akp + cs * akq;
                }
                for (int k = 0; k < 3; ++k) {
                    const float apk = a[p][k], aqk = a[q][k];
                    a[p][k] = cs * apk - sn * aqk;
                    a[q][k] = sn * apk + cs * aqk;
                }
                for (int k = 0; k < 3; ++k) {
                    const float vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = cs * vkp - sn * vkq;
                    v[k][q] = sn * vkp + cs * vkq;
                }
            }
    }
    int best = 0;
    for (int i = 1; i < 3; ++i)
        if (a[i][i] > a[best][best]) best = i;
    if (value) *value = a[best][best];
    return glm::normalize(glm::vec3(v[0][best], v[1][best], v[2][best]));
}

} // namespace kke
