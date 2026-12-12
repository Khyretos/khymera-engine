// Megastructures that break (G260): see Megastructures.h.
#include "Megastructures.h"

#include "Combat.h"

#include "khy/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace flying {

namespace {

constexpr float kDensity = 180.0f;   // kg/m^3: a tower's mass over its whole box (floors, columns, air between)
constexpr float kRubbleDensity = 600.0f;
constexpr float kLump = 0.6f;
constexpr float kBlast = 28.0f;      // m/s: how fast a crash throws a blown floor's rubble out of the building        // a rubble lump's size against its share of what broke
constexpr float kGap = 0.02f;        // m: blocks made a little apart, so none starts inside its neighbour
constexpr float kStep = 1.0f / 60.0f;
constexpr float kHold = 0.25f;       // s: a joint lets go when what it carries, averaged over this long, is too much

// The slab method on a box centred on the origin: where a segment from a to b enters it (0..1), -1 when it misses.
float segmentLocalBox(const glm::vec3& a, const glm::vec3& b, const glm::vec3& half) {
    float t0 = 0.0f, t1 = 1.0f;
    const glm::vec3 d = b - a;
    for (int k = 0; k < 3; ++k) {
        if (std::abs(d[k]) < 1e-9f) {
            if (a[k] < -half[k] || a[k] > half[k]) return -1.0f;
            continue;
        }
        float n = (-half[k] - a[k]) / d[k], f = (half[k] - a[k]) / d[k];
        if (n > f) std::swap(n, f);
        t0 = std::max(t0, n);
        t1 = std::min(t1, f);
        if (t0 > t1) return -1.0f;
    }
    return t0;
}

} // namespace

MegaWreck::MegaWreck(float ground) {
    khy::RigidWorld::Settings s;
    s.threads = 1;
    s.maxBodies = 4096;
    m_world = std::make_unique<khy::RigidWorld>(s);
    khy::RigidWorld::BodyDesc floor;
    floor.shape = khy::RigidWorld::Shape::Box;
    floor.motion = khy::RigidWorld::Motion::Static;
    floor.halfExtents = glm::vec3(2500.0f, 5.0f, 2500.0f);
    floor.position = glm::vec3(0.0f, ground - 5.0f, 0.0f);
    floor.friction = 0.8f;
    m_world->add(floor);
}

MegaWreck::~MegaWreck() = default;

khy::RigidWorld::BodyId MegaWreck::addPiece(const glm::vec3& centre, const glm::vec3& half, const glm::vec3& colour, bool windows, float density,
                                            const glm::vec3& velocity) {
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.motion = khy::RigidWorld::Motion::Dynamic;
    d.halfExtents = glm::max(half - glm::vec3(kGap), glm::vec3(0.05f));
    d.position = centre;
    d.velocity = velocity;
    d.density = density;
    d.friction = 0.7f;
    d.restitution = 0.05f;
    const khy::RigidWorld::BodyId id = m_world->add(d);
    if (id == khy::RigidWorld::kNoBody) return id;
    Piece p;
    p.body = id;
    p.half = d.halfExtents;
    p.colour = colour;
    p.windows = windows;
    m_pieces.push_back(p);
    m_added = true;
    return id;
}

bool MegaWreck::hit(Town& town, int index, const glm::vec3& point, const glm::vec3& velocity) {
    const std::vector<Building>& all = town.buildings();
    if (index < 0 || index >= static_cast<int>(all.size())) return false;
    if (std::find(m_done.begin(), m_done.end(), index) != m_done.end()) return false;
    const Building b = all[static_cast<size_t>(index)];
    if (!b.mega || b.gone) return false;
    m_done.push_back(index);
    const float height = b.hi.y - b.lo.y;
    const int blocks = std::max(3, static_cast<int>(std::lround(height / b.segment)));
    const float sh = height / static_cast<float>(blocks);
    const int k = std::clamp(static_cast<int>((point.y - b.lo.y) / sh), 0, blocks - 1);
    const float cutY = b.lo.y + sh * static_cast<float>(k);
    town.cut(index, cutY);
    if (cutY > b.lo.y + 0.5f) { // the stump, for the pieces to stand and land on
        khy::RigidWorld::BodyDesc stump;
        stump.shape = khy::RigidWorld::Shape::Box;
        stump.motion = khy::RigidWorld::Motion::Static;
        stump.halfExtents = glm::vec3(b.hi.x - b.lo.x, cutY - b.lo.y, b.hi.z - b.lo.z) * 0.5f;
        stump.position = glm::vec3((b.lo.x + b.hi.x) * 0.5f, (b.lo.y + cutY) * 0.5f, (b.lo.z + b.hi.z) * 0.5f);
        stump.friction = 0.8f;
        m_world->add(stump);
    }
    const glm::vec3 size = b.hi - b.lo;
    const glm::vec2 mid((b.lo.x + b.hi.x) * 0.5f, (b.lo.z + b.hi.z) * 0.5f);
    const float g = 9.81f;

    // What stands on the hit block: every whole block above it.
    std::vector<khy::RigidWorld::BodyId> above;
    float aboveKg = 0.0f;
    for (int j = k + 1; j < blocks; ++j) {
        const glm::vec3 c(mid.x, b.lo.y + sh * (static_cast<float>(j) + 0.5f), mid.y);
        const khy::RigidWorld::BodyId id = addPiece(c, glm::vec3(size.x, sh, size.z) * 0.5f, b.colour, !b.plain, kDensity, glm::vec3(0.0f));
        if (id == khy::RigidWorld::kNoBody) return true;
        above.push_back(id);
        aboveKg += size.x * sh * size.z * kDensity;
    }
    // The hit block as 3 x 3 columns; the ones near the hit are blown out as rubble the plane's way.
    const glm::vec2 hitXZ(point.x, point.z);
    const float holeR = b.hole * std::max(size.x, size.z);
    const glm::vec3 colHalf(size.x / 6.0f, sh * 0.5f, size.z / 6.0f);
    std::vector<size_t> columns; // pieces
    auto rand01 = [this] {
        m_rng = m_rng * 1664525u + 1013904223u;
        return static_cast<float>(m_rng >> 8) / static_cast<float>(1u << 24);
    };
    const glm::vec3 push = velocity * 0.35f;
    for (int cz = 0; cz < 3; ++cz)
        for (int cx = 0; cx < 3; ++cx) {
            const glm::vec3 c(b.lo.x + colHalf.x * (2.0f * static_cast<float>(cx) + 1.0f), cutY + colHalf.y, b.lo.z + colHalf.z * (2.0f * static_cast<float>(cz) + 1.0f));
            if (glm::length(glm::vec2(c.x, c.z) - hitXZ) < holeR) {
                // Blown out: 2 x 2 x 2 lumps thrown on, spread a little. Lumps are smaller than their share of the column
                // (kLump): most of a blown floor is dust and air, and the rubble must not stand in for the columns.
                const glm::vec3 lump = colHalf * 0.5f * kLump;
                // Out of the building, away from its middle (the blast), and on the plane's way.
                glm::vec3 out(c.x - mid.x, 0.0f, c.z - mid.y);
                out = glm::length(out) > 1e-3f ? glm::normalize(out) : glm::normalize(glm::vec3(velocity.x, 0.0f, velocity.z) + glm::vec3(1e-3f));
                for (int q = 0; q < 8; ++q) {
                    const glm::vec3 o((q & 1) ? 1.0f : -1.0f, (q & 2) ? 1.0f : -1.0f, (q & 4) ? 1.0f : -1.0f);
                    const glm::vec3 spread(rand01() - 0.5f, rand01() * 0.5f, rand01() - 0.5f);
                    addPiece(c + o * colHalf * 0.5f, lump, b.colour * 0.7f, false, kRubbleDensity, push + out * kBlast + spread * 12.0f + glm::vec3(0.0f, 6.0f, 0.0f));
                }
                continue;
            }
            if (addPiece(c, colHalf, b.colour * 0.85f, false, kDensity, glm::vec3(0.0f)) != khy::RigidWorld::kNoBody) columns.push_back(m_pieces.size() - 1);
        }
    // Each column was built for its share of the whole block's load (one of 9), times strength. More than that held
    // at its foot and it is crushed; more than that pulling at its top and the weld there lets go.
    const float columnKg = colHalf.x * colHalf.y * colHalf.z * 8.0f * kDensity;
    const float columnLimit = b.strength * g * (aboveKg / 9.0f + columnKg);
    for (size_t piece : columns) {
        const khy::RigidWorld::BodyId c = m_pieces[piece].body;
        const glm::vec3 at = m_world->position(c);
        khy::RigidWorld::JointDesc foot;
        foot.type = khy::RigidWorld::JointType::Fixed;
        foot.a = c;
        foot.b = khy::RigidWorld::kNoBody; // the stump
        foot.anchor = glm::vec3(at.x, cutY, at.z);
        if (const khy::RigidWorld::JointId j = m_world->addJoint(foot)) m_links.push_back({ j, static_cast<int>(piece), columnLimit });
        if (!above.empty()) {
            // A pin on top (a ball joint): one row of columns left can't stop the tower turning over it.
            khy::RigidWorld::JointDesc top = foot;
            top.type = khy::RigidWorld::JointType::Ball;
            top.b = above.front();
            top.anchor = glm::vec3(at.x, cutY + sh, at.z);
            top.collide = false;
            if (const khy::RigidWorld::JointId j = m_world->addJoint(top)) m_links.push_back({ j, -1, columnLimit });
        }
    }
    // The blocks above, hinged to each other across the plane's way: the tower bends that way a few degrees a joint.
    glm::vec3 across = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(velocity.x, 0.0f, velocity.z));
    across = glm::length(across) > 1e-3f ? glm::normalize(across) : glm::vec3(1.0f, 0.0f, 0.0f);
    float carried = aboveKg;
    for (size_t j = 0; j + 1 < above.size(); ++j) {
        carried -= size.x * sh * size.z * kDensity;
        khy::RigidWorld::JointDesc h;
        h.type = khy::RigidWorld::JointType::Hinge;
        h.a = above[j];
        h.b = above[j + 1];
        h.anchor = glm::vec3(mid.x, cutY + sh * (static_cast<float>(j) + 2.0f), mid.y);
        h.axis = across;
        h.limited = true;
        h.min = -b.bend;
        h.max = b.bend;
        h.friction = carried * g * size.x * 0.05f; // stiff: it bends under real weight, not under a breeze
        h.collide = false;
        // A hinge holds what hangs off it: its weight, and a sideways pull as big again.
        if (const khy::RigidWorld::JointId id = m_world->addJoint(h)) {
            Link l{ id, -1, b.strength * g * carried * 2.0f };
            l.bend = b.bend;
            m_links.push_back(l);
        }
    }
    khy::log::get("Flying")->info("megastructure {} broken at block {} of {} ({:.0f} m up): {} blocks above, {} of 9 columns left, {} joints",
                                  index, k, blocks, cutY - b.lo.y, above.size(), columns.size(), m_links.size());
    return true;
}

void MegaWreck::step(float dt) {
    if (m_pieces.empty()) return;
    m_time += std::min(dt, 0.1f);
    while (m_time >= kStep) {
        m_time -= kStep;
        m_world->step(kStep);
        // Joints that carried more than they were built for let go; a column whose foot did is crushed.
        std::vector<size_t> crushed;
        for (size_t i = 0; i < m_links.size();) {
            Link& l = m_links[i];
            if (!m_world->hasJoint(l.joint)) { // went with a crushed column
                m_links[i] = m_links.back();
                m_links.pop_back();
                continue;
            }
            const float f = glm::length(m_world->jointForce(l.joint));
            l.load += (f - l.load) * (kStep / kHold);
            // A hinge bent to its stop carries the bend as a moment the force above does not show: bent that far
            // for kHold, it snaps (the tower has given all it can).
            if (l.bend >= 0.0f) l.stopped = std::abs(m_world->jointValue(l.joint)) >= l.bend - 0.25f ? l.stopped + kStep : 0.0f;
            if (l.load > l.limit || l.stopped > kHold) {
                if (l.crush >= 0) crushed.push_back(static_cast<size_t>(l.crush));
                m_world->removeJoint(l.joint);
                m_links[i] = m_links.back();
                m_links.pop_back();
                ++m_broken;
                continue;
            }
            ++i;
        }
        for (size_t piece : crushed) crush(piece);
    }
}

// A column crushed under what it carried: out of the world, and in its place lumps half its height, a little apart.
void MegaWreck::crush(size_t piece) {
    if (piece >= m_pieces.size() || m_pieces[piece].gone) return;
    Piece& p = m_pieces[piece];
    const glm::vec3 at = m_world->position(p.body), half = p.half, colour = p.colour * 0.8f;
    m_world->remove(p.body); // its welds go with it
    p.gone = true;
    const glm::vec3 lump = glm::vec3(half.x * 0.5f, half.y * 0.25f, half.z * 0.5f) * kLump;
    for (int q = 0; q < 4; ++q) {
        const glm::vec3 o((q & 1) ? 1.0f : -1.0f, -0.5f, (q & 2) ? 1.0f : -1.0f);
        const float r = static_cast<float>((m_rng = m_rng * 1664525u + 1013904223u) >> 8) / static_cast<float>(1u << 24);
        addPiece(at + glm::vec3(o.x * lump.x, -half.y + lump.y, o.z * lump.z), lump, colour, false, kRubbleDensity,
                 glm::vec3(o.x, 0.0f, o.z) * (2.0f + 3.0f * r));
    }
    ++m_crushed;
}

glm::mat4 MegaWreck::transform(size_t i) const {
    const Piece& p = m_pieces[i];
    return glm::translate(glm::mat4(1.0f), m_world->position(p.body)) * glm::mat4_cast(m_world->rotation(p.body));
}

bool MegaWreck::takeAdded() {
    const bool was = m_added;
    m_added = false;
    return was;
}

size_t MegaWreck::awake() const {
    size_t n = 0;
    for (const Piece& p : m_pieces) n += !p.gone && m_world->isActive(p.body) ? 1u : 0u;
    return n;
}

glm::vec4 MegaWreck::top() const {
    glm::vec4 out(0.0f, -1e9f, 0.0f, 0.0f);
    for (const Piece& p : m_pieces) {
        const glm::vec3 at = m_world->position(p.body);
        if (p.gone || !p.windows || at.y <= out.y) continue;
        const glm::vec3 up = m_world->rotation(p.body) * glm::vec3(0.0f, 1.0f, 0.0f);
        out = glm::vec4(at, glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f))));
    }
    return out;
}

bool MegaWreck::touches(const glm::vec3& center, float radius, glm::vec3& normal, float& depth) const {
    bool hit = false;
    depth = 0.0f;
    for (const Piece& p : m_pieces) {
        if (p.gone) continue;
        const glm::vec3 at = m_world->position(p.body);
        if (glm::length(center - at) > radius + glm::length(p.half)) continue;
        const glm::quat r = m_world->rotation(p.body);
        const glm::vec3 local = glm::conjugate(r) * (center - at);
        const glm::vec3 closest = glm::clamp(local, -p.half, p.half);
        const glm::vec3 d = local - closest;
        const float dist = glm::length(d);
        if (dist >= radius) continue;
        glm::vec3 n;
        float pen;
        if (dist > 1e-4f) {
            n = d / dist;
            pen = radius - dist;
        } else { // inside: out through the nearest face
            pen = 1e9f;
            n = glm::vec3(0.0f, 1.0f, 0.0f);
            for (int a = 0; a < 3; ++a) {
                const float out = p.half[a] - std::abs(local[a]);
                if (out < pen) {
                    pen = out;
                    n = glm::vec3(0.0f);
                    n[a] = local[a] < 0.0f ? -1.0f : 1.0f;
                }
            }
            pen += radius;
        }
        if (pen > depth) {
            depth = pen;
            normal = r * n;
            hit = true;
        }
    }
    return hit;
}

bool MegaWreck::blocks(const glm::vec3& from, const glm::vec3& to, float& t) const {
    float best = 2.0f;
    for (const Piece& p : m_pieces) {
        if (p.gone) continue;
        const glm::vec3 at = m_world->position(p.body);
        const glm::quat inv = glm::conjugate(m_world->rotation(p.body));
        const float k = segmentLocalBox(inv * (from - at), inv * (to - at), p.half);
        if (k >= 0.0f && k < best) best = k;
    }
    if (best > 1.0f) return false;
    t = best;
    return true;
}

} // namespace flying
