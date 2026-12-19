#include "khy/Projectiles.h"

#include "khy/MaterialLibrary.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace khy {

Projectiles::Projectiles(RigidWorld& world) : m_world(world) {}

uint32_t Projectiles::fire(const glm::vec3& origin, const glm::vec3& velocity, const Type& type, RigidWorld::BodyId ignore) {
    Shot s;
    s.id = m_nextId++;
    s.position = s.previous = origin;
    s.velocity = velocity;
    s.type = type;
    s.ignore = ignore;
    m_shots.push_back(s);
    return s.id;
}

void Projectiles::step(float dt) {
    if (dt <= 0.0f) return;
    const glm::vec3 g = m_world.gravity();
    auto material = [this](uint32_t id) { return materialOf ? materialOf(id) : brick(); };
    auto cast = [this](const glm::vec3& from, const glm::vec3& dir, float reach, const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)>& accept) {
        return hitsDebris ? m_world.raycastWithDebris(from, dir, reach, accept) : m_world.raycast(from, dir, reach, accept);
    };
    auto push = [this](RigidWorld::BodyId body, const glm::vec3& impulse, const glm::vec3& at) {
        if (m_world.mass(body) > 0.0f) m_world.addImpulse(body, impulse * pushScale, at);
    };
    // onHit may fire new shots (a ricochet's spall, a shotgun behind a
    // door): they go into m_shots and fly from the next step.
    std::vector<Shot> current;
    current.swap(m_shots);
    std::vector<Shot> kept;
    kept.reserve(current.size());
    for (size_t i = 0; i < current.size(); ++i) {
        Shot& s = current[i];
        s.previous = s.position;
        s.age += dt;
        // Gravity and air drag over the step.
        s.velocity += g * dt;
        const float sp = glm::length(s.velocity);
        s.velocity *= 1.0f / (1.0f + s.type.drag * sp * dt);
        bool alive = s.age < s.type.life;
        float left = glm::length(s.velocity) * dt;
        int guard = 0;
        while (alive && left > 1e-6f && guard++ < 8) {
            const float speed = glm::length(s.velocity);
            if (speed < s.type.minSpeed) {
                alive = false;
                break;
            }
            const glm::vec3 dir = s.velocity / speed;
            const RigidWorld::BodyId ignore = s.ignore;
            const RigidWorld::RayHit hit =
                cast(s.position, dir, left, [this, ignore](RigidWorld::BodyId b, RigidWorld::Motion) { return b != ignore && !(passes && passes(b)); });
            // The other world, nearer than the rigid hit: the bullet stops in it there.
            if (otherCast) {
                const IPhysicsWorld::Hit o = otherCast(s.position, dir, hit.hit ? hit.distance : left);
                if (o.hit && (!hit.hit || o.distance < hit.distance)) {
                    Hit h;
                    h.shot = s.id;
                    h.other = true;
                    h.otherBody = o.body;
                    h.point = o.point;
                    h.normal = o.normal;
                    h.velocity = s.velocity;
                    h.from = s.position;
                    h.energy = 0.5f * s.type.mass * speed * speed;
                    h.mass = s.type.mass;
                    h.stopped = true;
                    if (otherPush) otherPush(o, s.velocity * (s.type.mass * pushScale));
                    if (onHit) onHit(h);
                    s.position = o.point;
                    alive = false;
                    break;
                }
            }
            if (!hit.hit) {
                s.position += dir * left;
                break;
            }
            Hit h;
            h.shot = s.id;
            h.body = hit.body;
            h.material = hit.material;
            h.point = hit.point;
            h.normal = hit.normal;
            h.velocity = s.velocity;
            h.from = s.position;
            h.energy = 0.5f * s.type.mass * speed * speed;
            h.mass = s.type.mass;
            left -= hit.distance;
            ++s.hits;
            const ProjectileMaterial m = materialAt ? materialAt(hit) : material(hit.material);
            const float cosIn = std::clamp(-glm::dot(dir, hit.normal), 0.0f, 1.0f);
            const float offSurface = 90.0f - glm::degrees(std::acos(cosIn));
            // Bounces off, slower.
            auto bounceOff = [&] {
                const glm::vec3 out = glm::reflect(s.velocity, hit.normal) * m.bounce;
                h.ricochet = true;
                push(hit.body, s.type.mass * (s.velocity - out), hit.point);
                if (onHit) onHit(h);
                s.velocity = out;
                s.position = hit.point + hit.normal * 1e-3f;
                left *= m.bounce;
                if (s.hits >= s.type.maxHits) alive = false;
            };
            if (m.ricochetBelow > 0.0f && offSurface < m.ricochetBelow) {
                bounceOff();
                continue;
            }
            // How thick it is here: a ray back from beyond, against this body only.
            float thick = m.maxThickness;
            glm::vec3 exitPoint(0.0f), exitNormal(0.0f);
            bool exits = false;
            {
                const RigidWorld::BodyId body = hit.body;
                const glm::vec3 beyond = hit.point + dir * m.maxThickness;
                const RigidWorld::RayHit back =
                    cast(beyond, -dir, m.maxThickness, [body](RigidWorld::BodyId b, RigidWorld::Motion) { return b == body; });
                // A far side found short of the entry itself (a single-sided
                // surface, the ground, an open mesh: the ray back meets the face
                // it went in by, and there is no other side: solid).
                if (back.hit && back.distance > 1e-4f && back.distance < m.maxThickness - 1e-3f) {
                    // A sheet is as thick as it really is, though its collision plate may be thicker (a physics box
                    // is 2 cm at least, plates of a few cm collide steadily).
                    thick = m.sheet > 0.0f ? m.sheet / std::max(cosIn, 0.05f) : std::max(m.maxThickness - back.distance, 1e-4f);
                    exitPoint = back.point;
                    exitNormal = back.normal;
                    exits = true;
                } else if (m.sheet > 0.0f) {
                    // One-sided art: a sheet of that thickness, crossed on the slant.
                    thick = m.sheet / std::max(cosIn, 0.05f);
                    exitPoint = hit.point + dir * thick;
                    exitNormal = -hit.normal;
                    exits = true;
                }
            }
            // What is left of its speed coming out (0: it stays in).
            float out = 0.0f;
            float spend = m.resistance * s.type.resistanceScale * thick;
            if (s.type.arrow) {
                // Task 187: an arrow's head has to cut in across the surface. What it brings across it (the energy of its
                // speed into the surface, (v cos)^2) against what the material takes to cut through here (the path is
                // longer on the slant) decides: through with what is left; off a hard surface it can't cut (one that
                // ricochets, steel, stone) it glances away, a slow arrow off a helmet; into a soft one (wood, flesh) it
                // sticks, as deep as its energy goes.
                const float across = 0.5f * s.type.mass * speed * speed * cosIn * cosIn;
                if (exits && across > spend) {
                    out = std::sqrt(2.0f * std::max(h.energy - spend, 0.0f) / s.type.mass);
                } else if (m.ricochetBelow > 0.0f) {
                    bounceOff();
                    continue;
                } else {
                    h.depth = std::min(h.energy / std::max(m.resistance * s.type.resistanceScale, 1.0f), exits ? thick : m.maxThickness);
                }
            } else if (exits && m.limitSpeed > 0.0f) {
                // Recht-Ipson: through only above the limit speed; the plug it punches out takes its share.
                const float limit = m.limitSpeed * thick / std::max(s.type.diameter, 1e-4f);
                const float r = 0.5f * s.type.diameter;
                const float plug = m.density * 3.14159265f * r * r * thick;
                const float p = std::max(m.exponent, 1.0f);
                if (speed > limit)
                    out = s.type.mass / (s.type.mass + plug) * std::pow(std::pow(speed, p) - std::pow(limit, p), 1.0f / p);
                spend = h.energy - 0.5f * s.type.mass * out * out;
            } else if (exits && h.energy > spend) {
                out = std::sqrt(2.0f * (h.energy - spend) / s.type.mass);
            }
            if (exits && out > 0.0f) {
                const float e = 0.5f * s.type.mass * out * out;
                // A little off line coming out (the same way for the same shot).
                const uint32_t k = s.id * 2654435761u + uint32_t(s.hits) * 40503u;
                const glm::vec3 wobble(float(k & 255u) / 255.0f - 0.5f, float((k >> 8) & 255u) / 255.0f - 0.5f, float((k >> 16) & 255u) / 255.0f - 0.5f);
                const glm::vec3 outDir = glm::normalize(dir + wobble * (0.15f * spend / std::max(h.energy, 1e-3f)));
                h.through = true;
                push(hit.body, s.type.mass * (s.velocity - outDir * out), hit.point);
                if (onHit) onHit(h);
                Hit x = h;
                x.exit = true;
                x.through = true;
                x.point = exitPoint;
                x.normal = exitNormal;
                x.velocity = outDir * out;
                x.energy = e;
                if (onHit) onHit(x);
                s.velocity = outDir * out;
                s.position = exitPoint + outDir * 1e-3f;
                left = std::max(0.0f, left - thick);
                if (s.hits >= s.type.maxHits) alive = false;
                continue;
            }
            // Stuck in it.
            h.stopped = true;
            push(hit.body, s.type.mass * s.velocity, hit.point);
            if (onHit) onHit(h);
            s.position = hit.point;
            alive = false;
        }
        if (alive) kept.push_back(s);
    }
    kept.insert(kept.end(), m_shots.begin(), m_shots.end());
    m_shots.swap(kept);
}

ProjectileMaterial Projectiles::fromMaterial(const std::string& id) {
    const MaterialInfo* m = MaterialLibrary::shared().find(id);
    return m ? fromMaterial(*m) : brick();
}

ProjectileMaterial Projectiles::fromMaterial(const MaterialInfo& material) {
    const MaterialInfo* m = &material;
    ProjectileMaterial p;
    p.resistance = m->bulletResistance;
    p.ricochetBelow = m->ricochet;
    p.bounce = m->ricochet > 0.0f ? 0.5f : 0.3f;
    p.sheet = m->shell;
    p.limitSpeed = m->bulletLimit;
    p.density = m->density;
    // A sheet or a thin pane: its far side is near; a solid: up to half a metre of it.
    p.maxThickness = m->shell > 0.0f || m->bulletLimit > 0.0f ? 0.1f : m->breaks == BreakStyle::Shatter ? 0.05f : 0.5f;
    if (m->bulletLimit > 0.0f && p.sheet <= 0.0f) p.sheet = 0.002f; // a plate (steel, aluminium): 2 mm when the art has one side
    return p;
}

} // namespace khy
