// Solids joined and cut with BSP trees (kke/Csg.h): Thibault and Naylor 1987, in the compact form of Evan Wallace's
// csg.js (MIT). Every operation is built from two steps: clip one solid's faces to the inside or outside of the other,
// and turn a solid inside out.
#include "kke/Csg.h"

#include <cmath>
#include <memory>
#include <utility>

namespace kke::csg {

namespace {

// How close to a plane counts as on it, in metres: blockout sizes are centimetres and up.
constexpr float kEps = 1e-4f;

void flip(Polygon& p) {
    for (size_t i = 0, j = p.points.size(); i + 1 < j; ++i, --j) std::swap(p.points[i], p.points[j - 1]);
    p.normal = -p.normal;
    p.offset = -p.offset;
}

struct Plane {
    glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
    float offset = 0.0f;
};

enum Side { Coplanar = 0, Front = 1, Back = 2, Spanning = 3 };

// Puts `p` (or its pieces when the plane cuts it) on the list for its side of `plane`. Polygons in the plane go to the
// front list when they face the same way, else to the back list.
void split(const Plane& plane, const Polygon& p, std::vector<Polygon>& coFront, std::vector<Polygon>& coBack, std::vector<Polygon>& front, std::vector<Polygon>& back) {
    int all = 0;
    std::vector<int> sides(p.points.size());
    std::vector<float> dist(p.points.size());
    for (size_t i = 0; i < p.points.size(); ++i) {
        dist[i] = glm::dot(plane.normal, p.points[i]) - plane.offset;
        sides[i] = dist[i] < -kEps ? Back : dist[i] > kEps ? Front : Coplanar;
        all |= sides[i];
    }
    switch (all) {
    case Coplanar: (glm::dot(plane.normal, p.normal) > 0.0f ? coFront : coBack).push_back(p); break;
    case Front: front.push_back(p); break;
    case Back: back.push_back(p); break;
    default: {
        Polygon f, b;
        f.normal = b.normal = p.normal;
        f.offset = b.offset = p.offset;
        f.tag = b.tag = p.tag;
        const size_t n = p.points.size();
        for (size_t i = 0; i < n; ++i) {
            const size_t j = (i + 1) % n;
            const int si = sides[i], sj = sides[j];
            const glm::vec3& vi = p.points[i];
            if (si != Back) f.points.push_back(vi);
            if (si != Front) b.points.push_back(vi);
            if ((si | sj) == Spanning) {
                const float t = dist[i] / (dist[i] - dist[j]);
                const glm::vec3 v = vi + (p.points[j] - vi) * t;
                f.points.push_back(v);
                b.points.push_back(v);
            }
        }
        if (f.points.size() >= 3) front.push_back(std::move(f));
        if (b.points.size() >= 3) back.push_back(std::move(b));
    }
    }
}

// A BSP tree: each node keeps the faces in its plane, the space in front and behind goes to the children.
struct Node {
    bool hasPlane = false;
    Plane plane;
    std::vector<Polygon> polygons;
    std::unique_ptr<Node> front, back;

    // Turns the solid inside out.
    void invert() {
        for (Polygon& p : polygons) flip(p);
        plane.normal = -plane.normal;
        plane.offset = -plane.offset;
        if (front) front->invert();
        if (back) back->invert();
        std::swap(front, back);
    }
    // The parts of `list` that lie outside this solid.
    std::vector<Polygon> clip(std::vector<Polygon> list) const {
        if (!hasPlane) return list;
        std::vector<Polygon> f, b;
        for (const Polygon& p : list) split(plane, p, f, b, f, b);
        if (front) f = front->clip(std::move(f));
        if (back) b = back->clip(std::move(b));
        else b.clear(); // behind a leaf is inside: gone
        for (Polygon& p : b) f.push_back(std::move(p));
        return f;
    }
    // Keeps only the parts of this tree's faces outside `other`.
    void clipTo(const Node& other) {
        polygons = other.clip(std::move(polygons));
        if (front) front->clipTo(other);
        if (back) back->clipTo(other);
    }
    void collect(std::vector<Polygon>& out) const {
        out.insert(out.end(), polygons.begin(), polygons.end());
        if (front) front->collect(out);
        if (back) back->collect(out);
    }
    void build(std::vector<Polygon> list) {
        if (list.empty()) return;
        if (!hasPlane) {
            hasPlane = true;
            plane = { list.front().normal, list.front().offset };
        }
        std::vector<Polygon> f, b;
        for (const Polygon& p : list) split(plane, p, polygons, polygons, f, b);
        if (!f.empty()) {
            if (!front) front = std::make_unique<Node>();
            front->build(std::move(f));
        }
        if (!b.empty()) {
            if (!back) back = std::make_unique<Node>();
            back->build(std::move(b));
        }
    }
};

std::unique_ptr<Node> tree(const Solid& s) {
    auto n = std::make_unique<Node>();
    Solid usable;
    usable.reserve(s.size());
    for (const Polygon& p : s)
        if (p.points.size() >= 3) usable.push_back(p);
    n->build(std::move(usable));
    return n;
}

Solid all(const Node& n) {
    Solid out;
    n.collect(out);
    return out;
}

} // namespace

Polygon polygon(std::vector<glm::vec3> points, int tag) {
    Polygon p;
    p.tag = tag;
    // Newell's normal: steady for any number of corners, and its length is twice the area.
    glm::vec3 n(0.0f);
    for (size_t i = 0; i < points.size(); ++i) {
        const glm::vec3& a = points[i];
        const glm::vec3& b = points[(i + 1) % points.size()];
        n += glm::vec3((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y));
    }
    const float len = glm::length(n);
    if (points.size() < 3 || len < 1e-9f) return p;
    p.normal = n / len;
    p.offset = glm::dot(p.normal, points[0]);
    p.points = std::move(points);
    return p;
}

Solid unite(const Solid& as, const Solid& bs) {
    auto a = tree(as), b = tree(bs);
    a->clipTo(*b);
    b->clipTo(*a);
    b->invert();
    b->clipTo(*a);
    b->invert();
    a->build(all(*b));
    return all(*a);
}

Solid subtract(const Solid& as, const Solid& bs) {
    auto a = tree(as), b = tree(bs);
    a->invert();
    a->clipTo(*b);
    b->clipTo(*a);
    b->invert();
    b->clipTo(*a);
    b->invert();
    a->build(all(*b));
    a->invert();
    return all(*a);
}

Solid intersect(const Solid& as, const Solid& bs) {
    auto a = tree(as), b = tree(bs);
    a->invert();
    b->clipTo(*a);
    b->invert();
    a->clipTo(*b);
    b->clipTo(*a);
    a->build(all(*b));
    a->invert();
    return all(*a);
}

double volume(const Solid& s) {
    // The divergence theorem: the sum over faces of (a point on it . normal) * its area, over three.
    double v = 0.0;
    for (const Polygon& p : s)
        for (size_t i = 1; i + 1 < p.points.size(); ++i) {
            const glm::dvec3 a(p.points[0]), b(p.points[i]), c(p.points[i + 1]);
            v += glm::dot(a, glm::cross(b, c));
        }
    return v / 6.0;
}

double area(const Solid& s) {
    double out = 0.0;
    for (const Polygon& p : s)
        for (size_t i = 1; i + 1 < p.points.size(); ++i) out += 0.5 * glm::length(glm::cross(glm::dvec3(p.points[i]) - glm::dvec3(p.points[0]), glm::dvec3(p.points[i + 1]) - glm::dvec3(p.points[0])));
    return out;
}

} // namespace kke::csg
