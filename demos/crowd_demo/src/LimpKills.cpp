// Kills without a death clip go limp and are dragged as one (LimpKills.h, row 30).
#include "LimpKills.h"

#include "khy/AnimRig.h"
#include "khy/Capabilities.h"
#include "khy/Log.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

namespace khy_crowd {

namespace {
constexpr float kPi = 3.14159265358979f;
}

LimpKills::Mode LimpKills::modeFromEnv() {
    const char* v = std::getenv("KHY_OPTION_CROWD_RAGDOLL_KILLS");
    if (!v || !*v) return Mode::NoDeathClip;
    const std::string s(v);
    if (s == "off" || s == "0") return Mode::Off;
    if (s == "all") return Mode::All;
    return Mode::NoDeathClip;
}

void LimpKills::setModel(size_t kind, khy::ModelModule::ModelId model, const khy::ModelData& data, float height) {
    if (m_species.size() <= kind) m_species.resize(kind + 1);
    Species& s = m_species[kind];
    s.model = model;
    if (!model) return;
    // The crowd's bake (khy::bakeCrowdBody): turned to face +Z, feet on y = 0, scaled to its height. The rest pose's
    // bounds stand in for the idle's first frame there [theory: close for an animal standing].
    const glm::vec3 fwd = khy::modelForward(data);
    s.turn = -std::atan2(fwd.x, fwd.z);
    s.lowY = data.boundsMin.y;
    const float tall = std::max(1e-4f, data.boundsMax.y - data.boundsMin.y);
    s.scale = height > 0.0f ? height / tall : 1.0f;
    // Roughly what it weighs, from its size (the sandbox's rule: a sheep 60 kg, a horse 500).
    const glm::vec3 size = (data.boundsMax - data.boundsMin) * s.scale;
    s.mass = std::clamp(110.0f * size.x * size.y * size.z, 2.0f, 600.0f);
}

bool LimpKills::wants(size_t kind, const Wildlife::Kind& k) const {
    if (mode == Mode::Off || kind >= m_species.size() || !m_species[kind].model) return false;
    if (mode == Mode::All) return true;
    return k.clips[static_cast<size_t>(khy::CrowdAction::Cheer)].frames == 0; // "die" is baked into Cheer (Wildlife.cpp)
}

bool LimpKills::start(Wildlife& wild, size_t i, khy::ModelModule& models, khy::IRagdollPhysics& physics) {
    const Wildlife::Animal& a = wild.animals()[i];
    const size_t kind = static_cast<size_t>(a.kind);
    const Species& s = m_species[kind];
    const khy::ai::Agent* ag = wild.ai().agent(a.id);
    if (!ag) return false;
    // Where the crowd drew it: its feet, its yaw (0 = +Z), its size (a young one smaller).
    const float yaw = ag->yaw * kPi / 180.0f;
    const glm::mat4 place = glm::translate(glm::mat4(1.0f), ag->position) * glm::rotate(glm::mat4(1.0f), yaw, glm::vec3(0, 1, 0)) *
                            glm::scale(glm::mat4(1.0f), glm::vec3(s.scale * a.scale())) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -s.lowY, 0.0f)) *
                            glm::rotate(glm::mat4(1.0f), s.turn, glm::vec3(0, 1, 0));
    const khy::ModelModule::InstanceId instance = models.spawn(s.model, place);
    if (!instance) return false;
    Body body;
    body.instance = instance;
    if (const WildSpeciesDef* d = wild.def(kind)) body.ragdoll.setQuadrupedBones(d->ragdollBones);
    // It falls the way it was going (the hunt's last step), no faster than a run.
    glm::vec3 v = ag->velocity;
    if (glm::length(v) > 4.0f) v *= 4.0f / glm::length(v);
    std::string why;
    const float age = a.scale();
    if (!body.ragdoll.start(models, physics, instance, s.mass * age * age * age, khy::ModelRagdoll::Kind::Quadruped, v, &why)) {
        models.remove(instance);
        if (m_warned.insert(kind).second) {
            std::string bones;
            if (const khy::ModelData* d = models.model(s.model))
                for (const khy::ModelBone& b : d->bones) bones += (bones.empty() ? "" : ", ") + b.name;
            khy::log::get("CrowdDemo")->warn("wildlife: a {} kill keeps its death pose, it can't go limp ({}); its bones: {} "
                                             "(data/wildlife.json \"ragdoll\" names them)",
                                             wild.kinds()[kind].id, why, bones);
        }
        return false;
    }
    m_bodies.emplace(a.id, std::move(body));
    wild.setLimp(i, true);
    khy::log::get("CrowdDemo")->info("wildlife: a {} kill went limp ({:.0f} kg, {} limp now)", wild.kinds()[kind].id, s.mass * age * age * age,
                                     m_bodies.size());
    return true;
}

void LimpKills::update(Wildlife& wild, khy::ModelModule& models, khy::IRagdollPhysics* physics, float dt) {
    m_models = &models;
    const std::vector<Wildlife::Animal>& all = wild.animals();
    // Gone from the wild (eaten, cleared): gone here.
    std::unordered_map<uint32_t, size_t> deadAt;
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].dead) deadAt.emplace(all[i].id, i);
    for (auto it = m_bodies.begin(); it != m_bodies.end();) {
        if (deadAt.count(it->first)) {
            ++it;
            continue;
        }
        it->second.ragdoll.stop();
        models.remove(it->second.instance);
        it = m_bodies.erase(it);
    }
    for (auto it = m_failed.begin(); it != m_failed.end();) it = deadAt.count(*it) ? std::next(it) : m_failed.erase(it);
    if (mode == Mode::Off || !physics) return;

    for (size_t i = 0; i < all.size(); ++i) {
        const Wildlife::Animal& a = all[i];
        if (!a.dead) continue;
        const uint32_t id = a.id;
        auto found = m_bodies.find(id);
        if (found == m_bodies.end()) {
            if (m_failed.count(id) || static_cast<int>(m_bodies.size()) >= maxBodies) continue;
            const size_t kind = static_cast<size_t>(a.kind);
            // Only a fresh kill: one already lying in its death pose stays as it is.
            if (a.deadFor > 0.5f || !wants(kind, wild.kinds()[kind]) || !start(wild, i, models, *physics)) {
                m_failed.insert(id);
                continue;
            }
            found = m_bodies.find(id);
        }
        Body& b = found->second;
        // Dragged: by the neck (a person's ragdoll has no neck: the head) to the hunter's mouth. Else it lies.
        const khy::ai::Agent* hunter = a.draggedBy ? wild.ai().agent(a.draggedBy) : nullptr;
        if (hunter) {
            float tall = 1.0f;
            for (const Wildlife::Animal& h : all)
                if (h.id == a.draggedBy) {
                    if (const WildSpeciesDef* d = wild.def(static_cast<size_t>(h.kind))) tall = d->height * h.scale();
                    break;
                }
            const float yaw = hunter->yaw * kPi / 180.0f;
            const glm::vec3 mouth = hunter->position + glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * (0.5f * tall) + glm::vec3(0.0f, 0.55f * tall, 0.0f);
            if (!b.ragdoll.pull("neck", mouth)) b.ragdoll.pull("head", mouth);
        } else {
            b.ragdoll.letGo();
        }
        b.ragdoll.update(dt);
    }
}

void LimpKills::clear() {
    for (auto& [id, b] : m_bodies) {
        b.ragdoll.stop();
        if (m_models) m_models->remove(b.instance);
    }
    m_bodies.clear();
    m_failed.clear();
}

} // namespace khy_crowd
