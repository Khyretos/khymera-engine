#include "khy/Fasteners.h"

#include "khy/BulletDamage.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy {

const char* fastenerKindName(FastenerKind kind) {
    switch (kind) {
    case FastenerKind::Screw: return "screw";
    case FastenerKind::Bolt: return "bolt";
    case FastenerKind::Strap: return "strap";
    case FastenerKind::Glue: return "glue";
    case FastenerKind::Nail: break;
    }
    return "nail";
}

bool fastenerKindFromName(const std::string& name, FastenerKind& out) {
    for (FastenerKind k : { FastenerKind::Nail, FastenerKind::Screw, FastenerKind::Bolt, FastenerKind::Strap, FastenerKind::Glue })
        if (name == fastenerKindName(k)) {
            out = k;
            return true;
        }
    return false;
}

FastenerDefaults fastenerDefaults(FastenerKind kind) {
    FastenerDefaults d;
    switch (kind) {
    case FastenerKind::Nail: break; // 600 N out, 900 N across, 5 cm, gradual
    case FastenerKind::Screw: d.strength = 1800.0f; d.shear = 1200.0f; d.length = 0.05f; break;
    case FastenerKind::Bolt: d.strength = 12000.0f; d.shear = 9000.0f; d.length = 0.1f; d.gradual = false; break;
    case FastenerKind::Strap: d.strength = 3000.0f; d.shear = 3000.0f; d.length = 0.03f; d.gradual = false; break;
    case FastenerKind::Glue: d.strength = 1500.0f; d.shear = 1000.0f; d.length = 0.0f; d.gradual = false; break;
    }
    return d;
}

namespace {

// The breakable piece a ray from `from` along `dir` meets first within `reach` (rubble too), pinned where it meets it.
bool pinAlong(const RigidBreakables& rb, const glm::vec3& from, const glm::vec3& dir, float reach, BreakablePin& out) {
    const RigidWorld::RayHit h = rb.world().raycastWithDebris(from, dir, reach);
    return h.hit && pinBreakable(rb, h.body, h.point, h.normal, out);
}

} // namespace

Fasteners::Fasteners(RigidBreakables& breakables) : m_rb(breakables) {}

const Fasteners::PieceBounds& Fasteners::boundsOf(uint32_t object) {
    PieceBounds& pb = m_bounds[object];
    const uint64_t version = m_rb.version(object);
    const RigidFracture* f = m_rb.fracture(object);
    if (pb.version == version && f && pb.box.size() == f->chunks.size()) return pb;
    pb.version = version;
    pb.box.clear();
    if (!f) return pb;
    pb.box.reserve(f->chunks.size());
    for (const RigidFracture::Chunk& c : f->chunks) {
        glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
        for (const glm::vec3& v : c.hull) {
            lo = glm::min(lo, v);
            hi = glm::max(hi, v);
        }
        pb.box.emplace_back(lo, hi);
    }
    return pb;
}

// The piece of `body` whose bounds hold `point` (the smallest such, as a plank on a post), else the nearest one.
bool Fasteners::pieceHolding(RigidWorld::BodyId body, const glm::vec3& point, uint32_t& object, uint32_t& chunk) {
    if (!breakablePieceAt(m_rb, body, point, object, chunk)) return false;
    const PieceBounds& pb = boundsOf(object);
    float smallest = std::numeric_limits<float>::max();
    // The pieces of one body mostly share one transform: the point is taken into it once, not once per piece.
    glm::mat4 lastAt(0.0f);
    glm::vec3 local(0.0f);
    for (uint32_t c = 0; c < uint32_t(pb.box.size()); ++c) {
        if (m_rb.bodyOf(object, c) != body) continue;
        if (const glm::mat4 at = m_rb.chunkTransform(object, c); at != lastAt) {
            lastAt = at;
            local = glm::vec3(glm::inverse(at) * glm::vec4(point, 1.0f));
        }
        const auto& [lo, hi] = pb.box[c];
        if (glm::any(glm::lessThan(local, lo - 0.002f)) || glm::any(glm::greaterThan(local, hi + 0.002f))) continue;
        const glm::vec3 size = hi - lo;
        if (const float v = size.x * size.y * size.z; v < smallest) {
            smallest = v;
            chunk = c;
        }
    }
    return true;
}

Fasteners::~Fasteners() {
    for (auto& [id, f] : m_list) dropJoint(f);
}

Fasteners::Id Fasteners::add(const FastenerDesc& desc) {
    const float axisLen = glm::length(desc.axis);
    if (!(axisLen > 1e-6f)) return 0;
    const glm::vec3 axis = desc.axis / axisLen;
    const FastenerDefaults def = fastenerDefaults(desc.kind);
    Fastener f;
    f.kind = desc.kind;
    f.strength = desc.strength > 0.0f ? desc.strength : def.strength;
    f.shear = desc.shear > 0.0f ? desc.shear : def.shear;
    f.length = desc.length > 0.0f ? desc.length : def.length;
    f.gradual = def.gradual;
    f.pullOut = std::clamp(desc.pullOut, 0.0f, 1.0f);
    // The held piece: the one the fastener's head sits on (just inside it, back from where it goes in).
    bool held = false;
    {
        const glm::vec3 q = desc.position + axis * 0.004f;
        std::vector<RigidWorld::BodyBox> at;
        m_rb.world().bodiesInBox(q - glm::vec3(0.004f), q + glm::vec3(0.004f), at, true);
        for (const RigidWorld::BodyBox& b : at) {
            uint32_t object = 0, chunk = 0;
            if (!pieceHolding(b.id, q, object, chunk) || !pinBreakable(m_rb, b.id, q, -axis, f.held)) continue;
            f.held.chunk = chunk;
            held = true;
            break;
        }
    }
    if (!held && !pinAlong(m_rb, desc.position - axis * std::max(desc.reach, 0.01f), axis, 2.0f * std::max(desc.reach, 0.01f), f.held) &&
        !pinBreakableNear(m_rb, desc.position - axis * 0.01f, -axis, desc.reach, f.held))
        return 0;
    // What it goes into: the piece (of any breakable, this one too) its shank reaches past the held one, else the world.
    bool found = false;
    std::vector<RigidWorld::BodyBox> near;
    for (const float depth : { 0.5f, 0.8f, 1.0f }) {
        const glm::vec3 q = desc.position + axis * (std::max(f.length, 0.02f) * depth);
        near.clear();
        m_rb.world().bodiesInBox(q - glm::vec3(0.005f), q + glm::vec3(0.005f), near, true);
        for (const RigidWorld::BodyBox& b : near) {
            uint32_t object = 0, chunk = 0;
            if (!pieceHolding(b.id, q, object, chunk) || (object == f.held.object && chunk == f.held.chunk)) continue;
            BreakablePin other;
            if (!pinBreakable(m_rb, b.id, q, -axis, other)) continue;
            if (other.chunk != chunk) {
                other.chunk = chunk;
                other.local = glm::vec3(glm::inverse(m_rb.chunkTransform(object, chunk)) * glm::vec4(q, 1.0f));
            }
            f.into = other;
            f.into.local = glm::vec3(glm::inverse(m_rb.chunkTransform(other.object, other.chunk)) * glm::vec4(desc.position, 1.0f));
            found = true;
            break;
        }
        if (found) break;
    }
    if (!found) {
        f.intoWorld = true;
        f.worldPoint = desc.position;
    }
    // The point it holds is where it goes in, in the held piece's space (pinBreakable kept the piece's own point).
    const glm::mat4 heldAt = m_rb.chunkTransform(f.held.object, f.held.chunk);
    f.held.local = glm::vec3(glm::inverse(heldAt) * glm::vec4(desc.position, 1.0f));
    f.localAxis = glm::normalize(glm::mat3(glm::inverse(heldAt)) * axis);
    f.position = desc.position;
    f.axis = axis;
    const Id id = m_next++;
    m_list.emplace(id, std::move(f));
    return id;
}

void Fasteners::dropJoint(Fastener& f) {
    if (f.joint && m_rb.world().hasJoint(f.joint)) m_rb.world().removeJoint(f.joint);
    f.joint = 0;
    f.jointA = f.jointB = RigidWorld::kNoBody;
}

void Fasteners::remove(Id id) {
    const auto it = m_list.find(id);
    if (it == m_list.end()) return;
    dropJoint(it->second);
    m_list.erase(it);
}

void Fasteners::letGo(Id id, Fastener& f) {
    if (f.loose) return;
    dropJoint(f);
    f.loose = true;
    f.pullOut = std::max(f.pullOut, f.gradual ? 1.0f : f.pullOut);
    if (onLetGo) onLetGo(id, f);
}

bool Fasteners::pull(Id id, float amount) {
    const auto it = m_list.find(id);
    if (it == m_list.end() || it->second.loose) return false;
    it->second.pullOut = std::clamp(it->second.pullOut + std::max(amount, 0.0f), 0.0f, 1.0f);
    if (it->second.pullOut < 1.0f) return false;
    letGo(id, it->second);
    return true;
}

bool Fasteners::release(Id id) {
    const auto it = m_list.find(id);
    if (it == m_list.end() || it->second.loose) return false;
    letGo(id, it->second);
    return true;
}

const Fastener* Fasteners::get(Id id) const {
    const auto it = m_list.find(id);
    return it == m_list.end() ? nullptr : &it->second;
}

std::vector<Fasteners::Id> Fasteners::near(const glm::vec3& point, float radius) const {
    std::vector<std::pair<float, Id>> found;
    for (const auto& [id, f] : m_list) {
        if (f.loose) continue;
        const float d = glm::length(f.position - point);
        if (d <= radius) found.emplace_back(d, id);
    }
    std::sort(found.begin(), found.end());
    std::vector<Id> out;
    out.reserve(found.size());
    for (const auto& [d, id] : found) out.push_back(id);
    return out;
}

size_t Fasteners::holding() const {
    size_t n = 0;
    for (const auto& [id, f] : m_list) n += f.loose ? 0 : 1;
    return n;
}

void Fasteners::update(float dt) {
    RigidWorld& w = m_rb.world();
    std::vector<Id> gave;
    for (auto& [id, f] : m_list) {
        if (f.loose) continue;
        // Nothing changed since the last look: the same pieces in one body (or both held by the world), not moving.
        // A house of screwed sheets that stands costs this check per screw, not a pin follow and a transform.
        const uint64_t heldVersion = m_rb.version(f.held.object), intoVersion = f.intoWorld ? 0ull : m_rb.version(f.into.object);
        if (!f.joint && heldVersion == f.heldVersion && intoVersion == f.intoVersion) {
            const RigidWorld::BodyId a = m_rb.bodyOf(f.held.object, f.held.chunk);
            if (a != RigidWorld::kNoBody && (w.mass(a) <= 0.0f || !w.isActive(a))) continue;
        }
        f.heldVersion = heldVersion;
        f.intoVersion = intoVersion;
        const PinPose held = followPin(m_rb, f.held);
        PinPose into;
        if (!f.intoWorld) into = followPin(m_rb, f.into);
        if (held.gone || (!f.intoWorld && into.gone)) {
            gave.push_back(id);
            continue;
        }
        const glm::mat4 heldAt = m_rb.chunkTransform(f.held.object, f.held.chunk);
        f.position = glm::vec3(heldAt * glm::vec4(f.held.local, 1.0f));
        f.axis = glm::normalize(glm::mat3(heldAt) * f.localAxis);
        const RigidWorld::BodyId a = m_rb.bodyOf(f.held.object, f.held.chunk);
        const RigidWorld::BodyId b = f.intoWorld ? RigidWorld::kNoBody : m_rb.bodyOf(f.into.object, f.into.chunk);
        if (a == RigidWorld::kNoBody || (!f.intoWorld && b == RigidWorld::kNoBody)) {
            gave.push_back(id);
            continue;
        }
        // One body (the object still whole) or nothing that moves (a held piece on the world): its bonds hold it, not the fastener.
        const bool oneBody = a == b || (w.mass(a) <= 0.0f && (f.intoWorld || w.mass(b) <= 0.0f));
        if (oneBody) {
            dropJoint(f);
            f.load = 0.0f;
            continue;
        }
        if (f.joint && (f.jointA != a || f.jointB != b || !w.hasJoint(f.joint))) dropJoint(f); // a side was cut again
        if (!f.joint) {
            RigidWorld::JointDesc d;
            d.a = a;
            d.b = b;
            // A nail or screw is a pivot (one alone lets a plank swing), a strap a short band, a bolt and glue fixed.
            const glm::vec3 at = f.intoWorld ? f.worldPoint : f.position;
            switch (f.kind) {
            case FastenerKind::Nail:
            case FastenerKind::Screw:
                d.type = RigidWorld::JointType::Ball;
                d.anchor = at;
                break;
            case FastenerKind::Strap:
                d.type = RigidWorld::JointType::Spring;
                // A band with a little slack (a rope from the piece to where it is tied, never pushing).
                d.anchor = f.position;
                d.anchorB = at + f.axis * 0.005f;
                d.limited = true;
                d.min = 0.0f;
                d.max = std::max(f.length, 0.01f) + 0.005f;
                break;
            case FastenerKind::Bolt:
            case FastenerKind::Glue:
                d.type = RigidWorld::JointType::Fixed;
                d.anchor = at;
                break;
            }
            d.collide = false; // the two faces it holds together touch
            f.joint = w.addJoint(d);
            f.jointA = a;
            f.jointB = b;
            f.load = 0.0f;
            if (!f.joint) continue;
        }
        // The pull on it: along its axis it pulls out, across it shears.
        const glm::vec3 force = w.jointForce(f.joint);
        const float along = std::abs(glm::dot(force, f.axis));
        const float across = glm::length(force - glm::dot(force, f.axis) * f.axis);
        // Pulled part way out it holds that much less (what is left in the wood holds).
        const float left = std::max(1.0f - f.pullOut, 0.05f);
        f.load = std::max(along / (f.strength * left), across / (f.shear * (f.gradual ? std::sqrt(left) : 1.0f)));
        if (!(f.load > 1.0f)) continue;
        if (!f.gradual || across > f.shear * std::sqrt(left)) {
            gave.push_back(id);
            continue;
        }
        f.pullOut = std::min(1.0f, f.pullOut + creep * (f.load - 1.0f) * dt);
        if (f.pullOut >= 1.0f) gave.push_back(id);
    }
    for (Id id : gave)
        if (auto it = m_list.find(id); it != m_list.end()) letGo(id, it->second);
}

} // namespace khy
