#include "kke/RigidBreakables.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace kke {

RigidBreakables::RigidBreakables(RigidWorld& world) : m_world(world) {}

RigidBreakables::~RigidBreakables() { clear(); }

RigidBreakables::BodyId RigidBreakables::makeBody(const Object& o, const std::vector<uint32_t>& chunks, const glm::vec3& position,
                                                  const glm::quat& rotation, const glm::vec3& velocity, const glm::vec3& spin) {
    RigidWorld::BodyDesc d;
    d.motion = RigidWorld::Motion::Dynamic;
    d.position = position;
    d.rotation = rotation;
    d.velocity = velocity;
    d.angularVelocity = spin;
    d.density = o.options.density;
    d.friction = o.options.friction;
    d.restitution = o.options.restitution;
    d.material = o.options.material;
    d.hullRadius = 0.005f;
    if (chunks.size() == 1) {
        d.shape = RigidWorld::Shape::ConvexHull;
        d.points = o.fracture.chunks[chunks[0]].hull;
        d.debris = o.options.singlesAreDebris;
    } else {
        d.shape = RigidWorld::Shape::Compound;
        for (uint32_t c : chunks) d.parts.push_back(o.fracture.chunks[c].hull);
    }
    return m_world.add(d);
}

void RigidBreakables::reindex(Object& o) {
    o.bodyOfChunk.assign(o.fracture.chunks.size(), -1);
    for (size_t b = 0; b < o.bodies.size(); ++b)
        for (uint32_t c : o.bodies[b].chunks) o.bodyOfChunk[c] = int(b);
}

RigidBreakables::ObjectId RigidBreakables::add(RigidFracture fracture, const glm::vec3& position, const glm::quat& rotation,
                                               const Options& options, const glm::vec3& velocity) {
    if (fracture.chunks.empty()) return 0;
    Object o;
    o.fracture = std::move(fracture);
    o.options = options;
    o.fracture.setStrength(options.strength);
    float vol = 0.0f;
    for (const RigidFracture::Chunk& c : o.fracture.chunks) vol += c.volume;
    const float piece = std::cbrt(std::max(vol / float(o.fracture.chunks.size()), 1e-6f));
    o.radius = options.radius > 0.0f ? options.radius : 3.0f * piece;
    // Groups that hold together from the start (a fracture may come in several).
    std::vector<uint32_t> all(o.fracture.chunks.size());
    for (uint32_t i = 0; i < all.size(); ++i) all[i] = i;
    const ObjectId id = m_next++;
    for (std::vector<uint32_t>& group : o.fracture.islands(all)) {
        const BodyId b = makeBody(o, group, position, rotation, velocity, glm::vec3(0.0f));
        if (b == RigidWorld::kNoBody) {
            for (const Piece& p : o.bodies) m_world.remove(p.body);
            return 0;
        }
        if (group.size() == 1) ++m_debris;
        o.bodies.push_back({ b, std::move(group), m_time });
        m_owner[b] = id;
    }
    reindex(o);
    m_objects.emplace(id, std::move(o));
    return id;
}

void RigidBreakables::remove(ObjectId id) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return;
    for (const Piece& p : it->second.bodies) {
        if (p.chunks.size() == 1 && m_debris) --m_debris;
        m_owner.erase(p.body);
        m_world.remove(p.body);
    }
    m_objects.erase(it);
}

void RigidBreakables::clear() {
    while (!m_objects.empty()) remove(m_objects.begin()->first);
}

bool RigidBreakables::split(ObjectId id, Object& o, size_t index, const glm::vec3& hitWorld, const glm::vec3& kick, float hitSpeed) {
    const Piece old = o.bodies[index];
    std::vector<std::vector<uint32_t>> groups = o.fracture.islands(old.chunks);
    if (groups.size() < 2) return false;
    // Each group starts where its part of the body was, moving as that part moved.
    const glm::vec3 pos = m_world.position(old.body);
    const glm::quat rot = m_world.rotation(old.body);
    const glm::vec3 spin = m_world.angularVelocity(old.body);
    const glm::mat4 toWorld = m_world.transform(old.body);
    std::vector<glm::vec3> vel(groups.size());
    for (size_t g = 0; g < groups.size(); ++g)
        vel[g] = m_world.pointVelocity(old.body, glm::vec3(toWorld * glm::vec4(o.fracture.centreOf(groups[g]), 1.0f)));
    m_owner.erase(old.body);
    m_world.remove(old.body);
    if (old.chunks.size() == 1 && m_debris) --m_debris;
    o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(index));
    // The group whose centre is nearest the hit took it: give it its share.
    size_t struck = 0;
    float best = 1e30f;
    for (size_t g = 0; g < groups.size(); ++g) {
        const float d = glm::length(glm::vec3(toWorld * glm::vec4(o.fracture.centreOf(groups[g]), 1.0f)) - hitWorld);
        if (d < best) {
            best = d;
            struck = g;
        }
    }
    for (size_t g = 0; g < groups.size(); ++g) {
        const BodyId b = makeBody(o, groups[g], pos, rot, vel[g], spin);
        if (b == RigidWorld::kNoBody) continue; // the world is full: those pieces are gone
        if (g == struck && glm::length(kick) > 0.0f) {
            // No faster than what hit it: the pieces are pushed along, not shot off.
            const float most = m_world.mass(b) * hitSpeed;
            const float k = glm::length(kick);
            m_world.addImpulse(b, k > most ? kick * (most / k) : kick, hitWorld);
        }
        if (groups[g].size() == 1) ++m_debris;
        o.bodies.push_back({ b, std::move(groups[g]), m_time });
        m_owner[b] = id;
    }
    reindex(o);
    ++o.version;
    ++m_splitsLastStep;
    return true;
}

void RigidBreakables::step(float dt, const std::vector<RigidWorld::Contact>& contacts) {
    m_time += double(dt);
    m_splitsLastStep = 0;
    for (auto& [id, o] : m_objects) o.age += dt;
    // Hits: each contact damages the bonds near it, on whichever side is ours.
    struct Hit {
        ObjectId object;
        BodyId body;
        glm::vec3 point, push;
        float speed;
    };
    std::vector<Hit> hits;
    for (const RigidWorld::Contact& c : contacts) {
        for (int side = 0; side < 2; ++side) {
            const BodyId mine = side == 0 ? c.a : c.b, other = side == 0 ? c.b : c.a;
            auto own = m_owner.find(mine);
            if (own == m_owner.end()) continue;
            Object& o = m_objects.at(own->second);
            if (o.age < o.options.armAfterSeconds || o.follower) continue;
            const float m1 = m_world.mass(mine);
            const float m2 = other == RigidWorld::kNoBody ? 0.0f : m_world.mass(other);
            // The impulse it took: approach speed times the reduced mass (static = immovable).
            const float reduced = m2 > 0.0f ? m1 * m2 / std::max(m1 + m2, 1e-6f) : m1;
            const float impulse = c.speed * reduced;
            if (impulse < o.options.minImpulse) continue;
            const glm::vec3 local = glm::vec3(glm::inverse(m_world.transform(mine)) * glm::vec4(c.point, 1.0f));
            int index = -1;
            for (size_t b = 0; b < o.bodies.size(); ++b)
                if (o.bodies[b].body == mine) index = int(b);
            if (index < 0) continue;
            if (o.fracture.damage(local, impulse, o.radius, o.bodies[size_t(index)].chunks) == 0) continue;
            // Jolt's normal points from a to b: b was pushed along it, a against it.
            // Only something moving into it (not the ground it lands on) kicks the pieces it struck.
            const glm::vec3 dir = side == 0 ? -c.normal : c.normal;
            hits.push_back({ own->second, mine, c.point, m2 > 0.0f ? dir * impulse * o.options.kick : glm::vec3(0.0f), c.speed });
        }
    }
    for (const Hit& h : hits) {
        auto it = m_objects.find(h.object);
        if (it == m_objects.end()) continue;
        Object& o = it->second;
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == h.body) {
                split(h.object, o, b, h.point, h.push, h.speed);
                break;
            }
    }
    trimDebris();
}

size_t RigidBreakables::blast(const glm::vec3& worldPoint, float impulse, float radius) {
    size_t broke = 0;
    for (auto& [id, o] : m_objects) {
        if (o.follower) continue; // breaks only where its host says
        // Each body's bonds, in its own space; bodies that broke are split afterwards.
        std::vector<BodyId> toSplit;
        for (const Piece& p : o.bodies) {
            const glm::vec3 local = glm::vec3(glm::inverse(m_world.transform(p.body)) * glm::vec4(worldPoint, 1.0f));
            const size_t n = o.fracture.damage(local, impulse, radius, p.chunks);
            if (n) toSplit.push_back(p.body);
            broke += n;
        }
        for (BodyId body : toSplit)
            for (size_t b = 0; b < o.bodies.size(); ++b)
                if (o.bodies[b].body == body) {
                    split(id, o, b, worldPoint, glm::vec3(0.0f), 0.0f);
                    break;
                }
    }
    trimDebris();
    return broke;
}

size_t RigidBreakables::strike(ObjectId id, const glm::vec3& worldPoint, const glm::vec3& push, float radius) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    Object& o = it->second;
    // The body whose piece is nearest the point.
    size_t index = 0;
    float best = 1e30f;
    for (size_t b = 0; b < o.bodies.size(); ++b) {
        const glm::mat4 m = m_world.transform(o.bodies[b].body);
        for (uint32_t c : o.bodies[b].chunks) {
            const float d = glm::length(glm::vec3(m * glm::vec4(o.fracture.chunks[c].centre, 1.0f)) - worldPoint);
            if (d < best) {
                best = d;
                index = b;
            }
        }
    }
    if (o.bodies.empty()) return 0;
    const BodyId body = o.bodies[index].body;
    if (o.follower) { // pushed, not broken: the host says what breaks
        m_world.addImpulse(body, push, worldPoint);
        return 0;
    }
    const glm::vec3 local = glm::vec3(glm::inverse(m_world.transform(body)) * glm::vec4(worldPoint, 1.0f));
    const size_t broke = o.fracture.damage(local, glm::length(push), radius > 0.0f ? radius : o.radius, o.bodies[index].chunks);
    // Split: the piece it landed on takes the push; cracked or untouched: the whole body does.
    if (!broke || !split(id, o, index, worldPoint, push, std::numeric_limits<float>::max())) m_world.addImpulse(body, push, worldPoint);
    trimDebris();
    return broke;
}

void RigidBreakables::trimDebris() {
    while (m_debris > maxDebris) {
        // The oldest single piece at rest; the oldest of all if none rests.
        ObjectId bestObject = 0;
        size_t bestBody = 0;
        double bestBorn = 1e300;
        bool bestResting = false;
        for (auto& [id, o] : m_objects)
            for (size_t b = 0; b < o.bodies.size(); ++b) {
                const Piece& p = o.bodies[b];
                if (p.chunks.size() != 1) continue;
                const bool resting = !m_world.isActive(p.body);
                if ((resting && !bestResting) || (resting == bestResting && p.born < bestBorn)) {
                    bestObject = id;
                    bestBody = b;
                    bestBorn = p.born;
                    bestResting = resting;
                }
            }
        if (!bestObject) return;
        Object& o = m_objects.at(bestObject);
        m_owner.erase(o.bodies[bestBody].body);
        m_world.remove(o.bodies[bestBody].body);
        o.bodies.erase(o.bodies.begin() + std::ptrdiff_t(bestBody));
        --m_debris;
        reindex(o);
        ++o.version;
    }
}

const RigidFracture* RigidBreakables::fracture(ObjectId id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? nullptr : &it->second.fracture;
}

glm::mat4 RigidBreakables::chunkTransform(ObjectId id, uint32_t chunk) const {
    const BodyId b = bodyOf(id, chunk);
    return b == RigidWorld::kNoBody ? glm::mat4(1.0f) : m_world.transform(b);
}

bool RigidBreakables::chunkPresent(ObjectId id, uint32_t chunk) const { return bodyOf(id, chunk) != RigidWorld::kNoBody; }

RigidBreakables::BodyId RigidBreakables::bodyOf(ObjectId id, uint32_t chunk) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end() || chunk >= it->second.bodyOfChunk.size()) return RigidWorld::kNoBody;
    const int b = it->second.bodyOfChunk[chunk];
    return b < 0 ? RigidWorld::kNoBody : it->second.bodies[size_t(b)].body;
}

size_t RigidBreakables::bodyCount(ObjectId id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? 0 : it->second.bodies.size();
}

uint64_t RigidBreakables::version(ObjectId id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? 0 : it->second.version;
}

bool RigidBreakables::asleep(ObjectId id) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return true;
    for (const Piece& p : it->second.bodies)
        if (m_world.isActive(p.body)) return false;
    return true;
}

uint32_t RigidBreakables::breakableSeed(uint32_t id) const {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    // FNV-1a over the pieces and their bonds: the same only for the same cut.
    const RigidFracture& f = it->second.fracture;
    uint32_t h = 2166136261u;
    auto mix = [&h](uint32_t v) {
        for (int i = 0; i < 4; ++i) {
            h ^= (v >> (i * 8)) & 0xFFu;
            h *= 16777619u;
        }
    };
    mix(uint32_t(f.chunks.size()));
    mix(uint32_t(f.bonds.size()));
    for (const RigidFracture::Bond& b : f.bonds) {
        mix(b.a);
        mix(b.b);
    }
    return h ? h : 1u;
}

size_t RigidBreakables::brokenBorderCount(uint32_t id) const {
    auto it = m_objects.find(id);
    return it == m_objects.end() ? 0 : it->second.fracture.brokenCount();
}

std::vector<std::pair<uint32_t, uint32_t>> RigidBreakables::brokenBorders(uint32_t id) const {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return out;
    for (const RigidFracture::Bond& b : it->second.fracture.bonds)
        if (b.broken()) out.emplace_back(b.a, b.b);
    return out;
}

void RigidBreakables::setBreakableFollower(uint32_t id, bool follow) {
    auto it = m_objects.find(id);
    if (it != m_objects.end()) it->second.follower = follow;
}

bool RigidBreakables::follower(ObjectId id) const {
    auto it = m_objects.find(id);
    return it != m_objects.end() && it->second.follower;
}

size_t RigidBreakables::applyBrokenBorders(uint32_t id, const std::vector<std::pair<uint32_t, uint32_t>>& borders) {
    auto it = m_objects.find(id);
    if (it == m_objects.end()) return 0;
    Object& o = it->second;
    size_t broke = 0;
    for (const auto& [a, b] : borders) broke += o.fracture.breakBond(a, b);
    if (!broke) return 0;
    // Every body that came apart splits where it is; split() appends the
    // new bodies, so walk the old ones by their body id.
    std::vector<BodyId> old;
    for (const Piece& p : o.bodies) old.push_back(p.body);
    for (BodyId body : old)
        for (size_t b = 0; b < o.bodies.size(); ++b)
            if (o.bodies[b].body == body) {
                split(id, o, b, m_world.position(body), glm::vec3(0.0f), 0.0f);
                break;
            }
    trimDebris();
    return broke;
}

RigidBreakables::ObjectId RigidBreakables::ownerOf(BodyId body) const {
    auto it = m_owner.find(body);
    return it == m_owner.end() ? 0 : it->second;
}

} // namespace kke
