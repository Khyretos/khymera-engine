#include "khy/CarryFit.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy {

namespace {

struct P2 {
    float x = 0.0f, y = 0.0f;
};
float cross(const P2& o, const P2& a, const P2& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }
float toSegment(const P2& p, const P2& a, const P2& b) {
    const float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    const float t = l2 > 0.0f ? std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / l2, 0.0f, 1.0f) : 0.0f;
    return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}
// How far p lies outside the convex outline of pts (0 inside or on it).
float outside(const P2& p, std::vector<P2> pts) {
    if (pts.empty()) return 0.0f;
    std::sort(pts.begin(), pts.end(), [](const P2& a, const P2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    std::vector<P2> hull;
    for (int pass = 0; pass < 2; ++pass) { // Andrew's monotone chain, lower then upper
        const size_t start = hull.size();
        for (size_t k = 0; k < pts.size(); ++k) {
            const P2& q = pass == 0 ? pts[k] : pts[pts.size() - 1 - k];
            while (hull.size() >= start + 2 && cross(hull[hull.size() - 2], hull.back(), q) <= 0.0f) hull.pop_back();
            hull.push_back(q);
        }
        hull.pop_back();
    }
    if (hull.empty()) hull.push_back(pts[0]); // every point the same
    if (hull.size() == 1) return std::hypot(p.x - hull[0].x, p.y - hull[0].y);
    bool in = hull.size() >= 3;
    float nearest = std::numeric_limits<float>::max();
    for (size_t i = 0; i < hull.size(); ++i) {
        const P2& a = hull[i];
        const P2& b = hull[(i + 1) % hull.size()];
        if (cross(a, b, p) < 0.0f) in = false;
        nearest = std::min(nearest, toSegment(p, a, b));
    }
    return in ? 0.0f : nearest;
}

// look(q, d, out): the distance of q (in the carried thing's space) to its surface, below 0 inside, and the way out
// there; false when q is far from it.
template <class Look>
CarryFit fitWith(const Look& look, const glm::vec3& boxLo, const glm::vec3& boxHi, const glm::mat4& thingPlace, std::span<const CarryPart> parts,
                 const CarryFitOptions& options, std::span<const float> through = {}) {
    CarryFit fit;
    const glm::mat4 toThing = glm::inverse(thingPlace);
    const glm::mat3 thingTurn(thingPlace);
    const glm::vec3 up = glm::normalize(options.up);
    for (uint32_t i = 0; i < parts.size(); ++i) {
        const CarryPart& part = parts[i];
        const glm::mat4 partInThing = toThing * part.place;
        float deepestHere = 0.0f;
        std::vector<glm::vec3> touching; // world
        for (const glm::vec3& p : part.points) {
            const glm::vec3 q = glm::vec3(partInThing * glm::vec4(p, 1.0f));
            float d = 0.0f;
            glm::vec3 wayOut(0.0f);
            if (!look(q, d, wayOut)) continue;
            if (-d > deepestHere) deepestHere = -d;
            if (-d > options.tolerance) fit.clipSum += -d - options.tolerance;
            if (!part.mayCarry || d > options.band || -d > options.tolerance) continue;
            // Touching. It rests here when the thing's surface faces down at this spot: the part is under it.
            const glm::vec3 out = thingTurn * wayOut;
            const float l = glm::length(out);
            if (l < 1e-6f || glm::dot(out / l, up) > -0.5f) continue;
            touching.push_back(glm::vec3(part.place * glm::vec4(p, 1.0f)));
        }
        // A thin thing is never deep by its nearest face (a 40 mm plank: 20 mm at most); `through` says how far the
        // part must really move to be out of it.
        if (deepestHere > 0.0f && i < through.size()) deepestHere = std::max(deepestHere, through[i]);
        // A part that cuts into the thing does not carry it, however many of its points touch the underside.
        bool carries = false;
        if (deepestHere <= options.tolerance)
            for (const glm::vec3& at : touching) {
                bool fresh = true;
                for (const CarryFit::Rest& r : fit.rests)
                    if (glm::length(r.at - at) < options.apart) fresh = false;
                if (fresh) fit.rests.push_back({at, i});
                carries = true;
            }
        if (deepestHere > fit.deepest) {
            fit.deepest = deepestHere;
            fit.worstPart = part.name;
        }
        if (deepestHere > options.tolerance) ++fit.clippedParts;
        if (carries) ++fit.restParts;
    }
    // Is its weight over what it rests on? Seen from above: the centre against the outline of the resting spots.
    const glm::vec3 centreLocal = options.centreGiven ? options.centre : (boxLo + boxHi) * 0.5f;
    const glm::vec3 centre = glm::vec3(thingPlace * glm::vec4(centreLocal, 1.0f));
    glm::vec3 side = glm::cross(up, glm::vec3(1.0f, 0.0f, 0.0f));
    if (glm::length(side) < 0.1f) side = glm::cross(up, glm::vec3(0.0f, 0.0f, 1.0f));
    side = glm::normalize(side);
    const glm::vec3 fore = glm::cross(side, up);
    auto flat = [&](const glm::vec3& v) { return P2{glm::dot(v, side), glm::dot(v, fore)}; };
    if (fit.rests.empty()) {
        fit.overhang = glm::length(boxHi - boxLo);
    } else {
        std::vector<P2> spots;
        spots.reserve(fit.rests.size());
        for (const CarryFit::Rest& r : fit.rests) spots.push_back(flat(r.at));
        fit.overhang = outside(flat(centre), std::move(spots));
    }
    const float missing = fit.restParts < options.carriersWanted ? float(options.carriersWanted - fit.restParts) : 0.0f;
    fit.score = options.perClipMm * fit.deepest * 1000.0f + options.perClippedPart * float(fit.clippedParts) + options.perMissingCarrier * missing +
                options.perOverhangCm * std::min(fit.overhang, options.overhangCounted) * 100.0f;
    return fit;
}

} // namespace

CarryFit carryFit(const DistanceMap& thing, const glm::mat4& thingPlace, std::span<const CarryPart> parts, const CarryFitOptions& options) {
    if (thing.empty()) return {};
    auto look = [&](const glm::vec3& q, float& d, glm::vec3& out) {
        if (!thing.sample(q, d)) return false; // outside the map's box
        if (d <= options.band) out = thing.wayOut(q);
        return true;
    };
    return fitWith(look, thing.boxMin(), thing.boxMax(), thingPlace, parts, options);
}

CarryFit carryFit(std::span<const CarryHull> thing, const glm::mat4& thingPlace, std::span<const CarryPart> parts, const CarryFitOptions& options) {
    if (thing.empty()) return {};
    glm::vec3 lo = thing[0].lo, hi = thing[0].hi;
    for (const CarryHull& h : thing) { lo = glm::min(lo, h.lo); hi = glm::max(hi, h.hi); }
    auto look = [&](const glm::vec3& q, float& d, glm::vec3& out) {
        d = std::numeric_limits<float>::max();
        for (const CarryHull& h : thing) {
            if (h.faces.empty()) continue;
            float worst = -std::numeric_limits<float>::max();
            glm::vec3 n(0.0f);
            for (const glm::vec4& f : h.faces) {
                const float s = glm::dot(glm::vec3(f), q) + f.w;
                if (s > worst) { worst = s; n = glm::vec3(f); }
            }
            if (worst < d) { d = worst; out = n; }
        }
        return d < 1.0f;
    };
    // How far each part must move to be out of the piece it is deepest in: of the part's points inside the piece,
    // over the piece's faces, the smallest of "how far the deepest of them lies behind this face".
    std::vector<float> through(parts.size(), 0.0f);
    const glm::mat4 toThing = glm::inverse(thingPlace);
    std::vector<glm::vec3> inside;
    for (size_t i = 0; i < parts.size(); ++i) {
        const glm::mat4 partInThing = toThing * parts[i].place;
        for (const CarryHull& h : thing) {
            if (h.faces.empty()) continue;
            inside.clear();
            for (const glm::vec3& p : parts[i].points) {
                const glm::vec3 q = glm::vec3(partInThing * glm::vec4(p, 1.0f));
                bool in = true;
                for (const glm::vec4& f : h.faces)
                    if (glm::dot(glm::vec3(f), q) + f.w > 0.0f) {
                        in = false;
                        break;
                    }
                if (in) inside.push_back(q);
            }
            if (inside.empty()) continue;
            float least = std::numeric_limits<float>::max();
            for (const glm::vec4& f : h.faces) {
                float behind = 0.0f;
                for (const glm::vec3& q : inside) behind = std::max(behind, -(glm::dot(glm::vec3(f), q) + f.w));
                least = std::min(least, behind);
            }
            through[i] = std::max(through[i], least);
        }
    }
    return fitWith(look, lo, hi, thingPlace, parts, options, through);
}

CarryHull carryHull(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices) {
    CarryHull h;
    if (points.empty()) return h;
    h.lo = h.hi = points[0];
    for (const glm::vec3& p : points) { h.lo = glm::min(h.lo, p); h.hi = glm::max(h.hi, p); }
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const glm::vec3 &a = points[indices[i]], &b = points[indices[i + 1]], &c = points[indices[i + 2]];
        const glm::vec3 n = glm::cross(b - a, c - a);
        const float l = glm::length(n);
        if (l < 1e-12f) continue;
        const glm::vec4 f(n / l, -glm::dot(n / l, a));
        bool have = false; // the two triangles of a flat face are one face
        for (const glm::vec4& g : h.faces)
            if (glm::dot(glm::vec3(g), glm::vec3(f)) > 0.9999f && std::abs(g.w - f.w) < 1e-5f) have = true;
        if (!have) h.faces.push_back(f);
    }
    return h;
}

CarryHull carryBox(const glm::vec3& half, const glm::vec3& centre) {
    CarryHull h;
    h.lo = centre - half; h.hi = centre + half;
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            glm::vec3 n(0.0f);
            n[axis] = float(side);
            h.faces.push_back(glm::vec4(n, -(float(side) * centre[axis] + half[axis])));
        }
    return h;
}

std::vector<CarryPart> carryParts(std::span<const CarryCapsule> capsules, float spacing) {
    std::vector<CarryPart> parts;
    parts.reserve(capsules.size());
    for (const CarryCapsule& c : capsules) {
        CarryPart p;
        p.name = c.name;
        p.mayCarry = c.mayCarry;
        const glm::vec3 axis = c.b - c.a;
        const float len = glm::length(axis);
        p.points = capsulePoints(c.r, len * 0.5f, spacing);
        // The capsule's own y axis onto a..b.
        const glm::vec3 y = len > 1e-6f ? axis / len : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 x = glm::normalize(glm::cross(y, std::abs(y.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f)));
        const glm::vec3 z = glm::cross(x, y);
        p.place = glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4((c.a + c.b) * 0.5f, 1.0f));
        parts.push_back(std::move(p));
    }
    return parts;
}

CarryFit fitGrip(const DistanceMap& thing, const glm::mat4& thingPlace, std::span<const CarryCapsule> body, const CarryFitOptions& options) {
    const std::vector<CarryPart> parts = carryParts(body);
    return carryFit(thing, thingPlace, parts, options);
}
CarryFit fitGrip(std::span<const CarryHull> thing, const glm::mat4& thingPlace, std::span<const CarryCapsule> body, const CarryFitOptions& options) {
    const std::vector<CarryPart> parts = carryParts(body);
    return carryFit(thing, thingPlace, parts, options);
}

std::vector<glm::vec3> capsulePoints(float radius, float halfHeight, float spacing) {
    std::vector<glm::vec3> out;
    spacing = std::max(spacing, 0.002f);
    const int around = std::max(6, int(std::ceil(6.2831853f * radius / spacing)));
    const int along = std::max(1, int(std::ceil(2.0f * halfHeight / spacing)));
    for (int j = 0; j <= along; ++j)
        for (int i = 0; i < around; ++i) {
            const float a = 6.2831853f * float(i) / float(around);
            out.push_back({radius * std::cos(a), -halfHeight + 2.0f * halfHeight * float(j) / float(along), radius * std::sin(a)});
        }
    const int rings = std::max(2, int(std::ceil(1.5707963f * radius / spacing)));
    for (int end = -1; end <= 1; end += 2)
        for (int r = 1; r <= rings; ++r) {
            const float lat = 1.5707963f * float(r) / float(rings), rr = radius * std::cos(lat);
            const int n = r == rings ? 1 : std::max(4, int(std::ceil(6.2831853f * rr / spacing)));
            for (int i = 0; i < n; ++i) {
                const float a = 6.2831853f * float(i) / float(n);
                out.push_back({rr * std::cos(a), float(end) * (halfHeight + radius * std::sin(lat)), rr * std::sin(a)});
            }
        }
    return out;
}

std::vector<glm::vec3> boxPoints(const glm::vec3& h, float spacing) {
    std::vector<glm::vec3> out;
    spacing = std::max(spacing, 0.002f);
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        const int nu = std::max(1, int(std::ceil(2.0f * h[u] / spacing))), nv = std::max(1, int(std::ceil(2.0f * h[v] / spacing)));
        for (int side = -1; side <= 1; side += 2)
            for (int i = 0; i <= nu; ++i)
                for (int j = 0; j <= nv; ++j) {
                    glm::vec3 p(0.0f);
                    p[axis] = float(side) * h[axis];
                    p[u] = -h[u] + 2.0f * h[u] * float(i) / float(nu);
                    p[v] = -h[v] + 2.0f * h[v] * float(j) / float(nv);
                    out.push_back(p);
                }
    }
    return out;
}

} // namespace khy
