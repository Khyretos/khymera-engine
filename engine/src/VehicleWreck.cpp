// A vehicle body that crashes like a car (khy/VehicleWreck.h, task 200 step 2). Credit: original.

#include "khy/VehicleWreck.h"

#include "khy/Log.h"
#include "khy/modules/ModelModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy {

VehicleWreck::VehicleWreck(const ModelData& body, uint32_t bodyModel, float scale, const VehicleShape& shape, const Options& options)
    : m_options(options), m_bodyModel(bodyModel), m_scale(std::max(scale, 1e-4f)) {
    m_made = makeDentedBody(body);
    m_body = m_made;
    if (m_options.cage) {
        m_cage = buildVehicleCage(body, m_scale, m_options.cageOptions);
        m_solver = makeCageSolver(m_cage, m_options.cageOptions, m_options.solver, &m_solverWhy);
        if (m_solver) {
            m_skin = skinOnCage(m_cage, m_body, m_scale);
            m_now = m_cage.tets.vertices;
        }
    }
    if (m_options.parts) {
        m_parts = findVehicleParts(body, m_scale, shape);
        m_partOf = partsOfTriangles(m_parts, m_body, m_scale);
    }
}

void VehicleWreck::hit(const glm::vec3& at, const glm::vec3& push, float depth) {
    if (depth > 0.0f && glm::length(push) > 1e-6f) m_hits.push_back({ at, push, depth });
}

void VehicleWreck::update(float dt, RigidWorld& world, ModelModule& models, RigidWorld::BodyId chassis, uint32_t bodyCopy) {
    const float s = m_scale;
    std::vector<std::pair<size_t, glm::vec3>> changed; // parts whose state a hit changed, and where it landed
    for (const Hit& h : m_hits) {
        const float radius = 0.35f + h.depth * 2.5f; // as step 1's dents (ScriptVehicles.cpp)
        if (m_solver) {
            // The shell cut finer there so a big flat panel can bend, glued to the cage again, then the cage pushed.
            const size_t had = m_body.triangles();
            refineNear(m_body, h.at / s, radius / s, m_options.maxEdge / s);
            if (m_body.triangles() != had) {
                m_topology = true;
                m_skin = skinOnCage(m_cage, m_body, s);
                if (!m_parts.empty()) m_partOf = partsOfTriangles(m_parts, m_body, s);
            }
            m_solver->push(cagePushes(m_cage, m_now, h.at, h.push, h.depth, radius));
            m_moving = true;
        } else {
            const size_t had = m_body.triangles();
            dentMetal(m_body, h.at / s, h.push, h.depth / s, radius / s, 0.25f / s, m_options.maxEdge / s);
            if (m_body.triangles() != had) {
                m_topology = true;
                if (!m_parts.empty()) m_partOf = partsOfTriangles(m_parts, m_body, s);
            }
        }
        m_redraw = true;
        if (m_parts.empty() || chassis == RigidWorld::kNoBody) continue;
        for (const size_t i : harmParts(m_parts, h.at, h.depth, m_options.partOptions)) changed.push_back({ i, h.at });
    }
    m_hits.clear();
    if (m_solver && m_moving) {
        m_moving = m_solver->step(dt, m_now);
        moveSkin(m_cage, m_skin, m_now, m_body);
        m_redraw = true;
    }
    // Parts let go after the cage took the hit, so a hanging door shows the dent that loosened it.
    for (const auto& [i, at] : changed) {
        auto loose = std::find_if(m_loose.begin(), m_loose.end(), [iHere = i](const Loose& l) { return l.part == iHere; });
        if (loose == m_loose.end()) {
            hang(i, world, models, chassis, at, bodyCopy);
            loose = std::find_if(m_loose.begin(), m_loose.end(), [iHere = i](const Loose& l) { return l.part == iHere; });
        }
        if (loose != m_loose.end() && m_parts[i].state == VehiclePart::State::Off) tear(*loose, world, chassis);
    }
    if (m_redraw) {
        draw(models, bodyCopy);
        m_redraw = false;
    }
    const glm::mat4 drawn = glm::scale(glm::mat4(1.0f), glm::vec3(s));
    for (const Loose& l : m_loose)
        if (l.instance && l.body != RigidWorld::kNoBody && world.exists(l.body)) models.setTransform(l.instance, world.transform(l.body) * drawn);
}

void VehicleWreck::draw(ModelModule& models, uint32_t bodyCopy) {
    // The parts that hang or are off are drawn by their own copies: here their triangles shrink to a point.
    std::vector<std::vector<glm::vec3>> positions = m_body.positions;
    for (size_t m = 0; m < positions.size() && m < m_partOf.size(); ++m)
        for (size_t t = 0; t < m_partOf[m].size() && 3 * t + 2 < positions[m].size(); ++t) {
            const int16_t p = m_partOf[m][t];
            if (p < 0 || static_cast<size_t>(p) >= m_parts.size() || m_parts[static_cast<size_t>(p)].state == VehiclePart::State::On) continue;
            positions[m][3 * t + 1] = positions[m][3 * t + 2] = positions[m][3 * t];
        }
    if (m_topology || !models.isDeformed(bodyCopy)) {
        models.setDeformedTopology(bodyCopy, m_body.rest);
        m_topology = false;
    }
    models.setDeformedVertices(bodyCopy, positions, m_body.normals, true);
}

void VehicleWreck::hang(size_t part, RigidWorld& world, ModelModule& models, RigidWorld::BodyId chassis, const glm::vec3& hitAt, uint32_t bodyCopy) {
    const float s = m_scale;
    // Its triangles as they are now (dented), in the body model's space, and the hull of them in metres.
    std::vector<std::vector<ModelVertex>> soup(m_body.rest.size());
    std::vector<std::vector<glm::vec3>> positions(m_body.rest.size()), normals(m_body.rest.size());
    std::vector<glm::vec3> points;
    for (size_t m = 0; m < m_body.rest.size() && m < m_partOf.size(); ++m)
        for (size_t t = 0; t < m_partOf[m].size(); ++t) {
            if (m_partOf[m][t] != static_cast<int16_t>(part)) continue;
            for (size_t k = 3 * t; k < 3 * t + 3 && k < m_body.rest[m].size(); ++k) {
                ModelVertex v = m_body.rest[m][k];
                if (k < m_body.positions[m].size()) v.position = m_body.positions[m][k];
                if (k < m_body.normals[m].size()) v.normal = m_body.normals[m][k];
                soup[m].push_back(v);
                positions[m].push_back(v.position);
                normals[m].push_back(v.normal);
                points.push_back(v.position * s);
            }
        }
    if (points.size() > 96) { // a hull of at most ~96 points: every k-th
        const size_t step = (points.size() + 95) / 96;
        std::vector<glm::vec3> few;
        for (size_t i = 0; i < points.size(); i += step) few.push_back(points[i]);
        points.swap(few);
    }
    VehiclePart& p = m_parts[part];
    if (points.size() < 4) { // nothing of it on this body (a part found by place with no faces there)
        log::get("Scripts")->info("vehicle wreck: {} has no faces of its own, nothing hangs", p.name);
        return;
    }
    const glm::mat4 at = world.transform(chassis);
    const glm::quat turn = world.rotation(chassis);
    Loose l;
    l.part = part;
    RigidWorld::BodyDesc b;
    b.shape = RigidWorld::Shape::ConvexHull;
    b.motion = RigidWorld::Motion::Dynamic;
    b.points = std::move(points);
    b.position = glm::vec3(at[3]);
    b.rotation = turn;
    b.mass = p.mass;
    b.friction = 0.6f;
    b.debris = true; // characters pass through a torn-off door; cars and the ground do not
    l.body = world.add(b);
    if (l.body == RigidWorld::kNoBody) return;
    world.setVelocity(l.body, world.velocity(chassis));
    l.instance = models.spawn(m_bodyModel, at * glm::scale(glm::mat4(1.0f), glm::vec3(s)));
    if (l.instance) {
        models.copyLook(bodyCopy, l.instance); // its paint
        models.setDeformedTopology(l.instance, soup);
        models.setDeformedVertices(l.instance, positions, normals, true);
    }
    const PartHinge h = partHinge(p, hitAt);
    RigidWorld::JointDesc j;
    j.type = RigidWorld::JointType::Hinge;
    j.a = chassis;
    j.b = l.body;
    j.anchor = glm::vec3(at * glm::vec4(h.anchor, 1.0f));
    j.axis = turn * h.axis;
    j.limited = true;
    j.min = h.minDeg;
    j.max = h.maxDeg;
    j.friction = p.mass * 0.2f; // N*m: it swings and comes to rest, not for ever
    j.collide = false;          // it lies in the chassis box where it was made
    l.hinge = world.addJoint(j);
    m_loose.push_back(l);
    m_redraw = true;
    log::get("Scripts")->info("vehicle wreck: {} hangs (harm {:.2f} m of dent)", p.name, p.harm);
}

void VehicleWreck::tear(Loose& l, RigidWorld& world, RigidWorld::BodyId chassis) {
    if (l.hinge && world.hasJoint(l.hinge)) world.removeJoint(l.hinge);
    l.hinge = 0;
    if (l.body == RigidWorld::kNoBody || !world.exists(l.body)) return;
    // A little shove away from the car: off the chassis box it was made in.
    const VehiclePart& p = m_parts[l.part];
    const glm::vec3 away = p.kind == VehiclePart::Kind::Door ? glm::vec3(static_cast<float>(p.side), 0.2f, 0.0f)
                                                             : glm::vec3(0.0f, 0.1f, static_cast<float>(p.side));
    world.setVelocity(l.body, world.velocity(chassis) + world.rotation(chassis) * (glm::normalize(away) * 1.5f));
    m_redraw = true;
    log::get("Scripts")->info("vehicle wreck: {} came off (harm {:.2f} m of dent)", p.name, p.harm);
}

void VehicleWreck::release(RigidWorld* world, ModelModule* models) {
    for (const Loose& l : m_loose) {
        if (world && l.hinge && world->hasJoint(l.hinge)) world->removeJoint(l.hinge);
        if (world && l.body != RigidWorld::kNoBody && world->exists(l.body)) world->remove(l.body);
        if (models && l.instance) models->remove(l.instance);
    }
    m_loose.clear();
}

void VehicleWreck::repair(RigidWorld* world, ModelModule* models, uint32_t bodyCopy) {
    release(world, models);
    for (VehiclePart& p : m_parts) {
        p.harm = 0.0f;
        p.state = VehiclePart::State::On;
    }
    m_body = m_made;
    if (m_solver) {
        m_solver->reset();
        m_now = m_cage.tets.vertices;
        m_skin = skinOnCage(m_cage, m_body, m_scale);
    }
    if (!m_parts.empty()) m_partOf = partsOfTriangles(m_parts, m_body, m_scale);
    m_hits.clear();
    m_moving = false;
    m_redraw = false;
    m_topology = true;
    if (models) models->setDeformedVertices(bodyCopy, {}, {}); // the new body again
}

} // namespace khy
