// A model instance gone limp, and pulled along by one of its bodies (khy/ModelRagdoll.h, row 30).
#include "khy/ModelRagdoll.h"

#include "khy/Capabilities.h"
#include "khy/ModelAsset.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy {

glm::vec3 ragdollPullChange(const glm::vec3& pos, const glm::vec3& velocity, const glm::vec3& target, float dt, const RagdollPull& pull) {
    if (dt <= 0.0f) return glm::vec3(0.0f);
    // The speed it should have: the gap closed in `response` seconds, at most maxSpeed.
    glm::vec3 want = (target - pos) / std::max(pull.response, 1e-3f);
    const float speed = glm::length(want);
    if (speed > pull.maxSpeed) want *= pull.maxSpeed / speed;
    // That much of the way there this step (all of it at most: never past the wanted speed).
    return (want - velocity) * std::min(1.0f, pull.gain * dt);
}

ModelRagdoll::~ModelRagdoll() { stop(); }

ModelRagdoll::ModelRagdoll(ModelRagdoll&& other) noexcept { *this = std::move(other); }

ModelRagdoll& ModelRagdoll::operator=(ModelRagdoll&& other) noexcept {
    if (this == &other) return *this;
    stop();
    m_models = other.m_models;
    m_physics = other.m_physics;
    m_instance = other.m_instance;
    m_handle = other.m_handle;
    m_desc = std::move(other.m_desc);
    m_binding = std::move(other.m_binding);
    m_pulled = other.m_pulled;
    m_target = other.m_target;
    m_last = other.m_last;
    m_lastSet = other.m_lastSet;
    m_pull = other.m_pull;
    m_bones = std::move(other.m_bones);
    other.m_handle = 0;
    other.m_instance = 0;
    other.m_pulled = -1;
    return *this;
}

bool ModelRagdoll::start(ModelModule& models, IRagdollPhysics& physics, ModelModule::InstanceId instance, float mass, Kind kind,
                         const glm::vec3& velocity, std::string* why) {
    stop();
    const ModelData* d = models.model(models.instanceModel(instance));
    if (!d || d->bones.empty()) {
        if (why) *why = "the model has no skeleton";
        return false;
    }
    const glm::mat4 place = models.transform(instance);
    std::vector<glm::mat4> world = models.boneWorld(instance);
    for (glm::mat4& w : world) w = place * w;
    std::string missing;
    if (kind != Kind::Humanoid) m_desc = buildQuadrupedRagdoll(*d, world, mass, &missing, m_bones);
    if (m_desc.bodies.empty() && kind != Kind::Quadruped) {
        std::string missingPerson;
        m_desc = buildHumanoidRagdoll(*d, world, mass, &missingPerson);
        if (m_desc.bodies.empty()) missing += (missing.empty() ? "" : "; as a person: ") + missingPerson;
    }
    if (m_desc.bodies.empty()) {
        if (why) *why = "no '" + missing + "' bone";
        return false;
    }
    m_binding = bindSkeletonToRagdoll(*d, world, m_desc);
    m_handle = physics.createRagdoll(m_desc, velocity);
    if (!m_handle) {
        if (why) *why = "the physics made no ragdoll";
        m_desc = {};
        return false;
    }
    m_models = &models;
    m_physics = &physics;
    m_instance = instance;
    m_pulled = -1;
    m_lastSet = false;
    return true;
}

void ModelRagdoll::update(float dt) {
    if (!m_handle || !m_models || !m_physics) return;
    std::vector<glm::mat4> bodies;
    if (!m_physics->ragdollBodyTransforms(m_handle, bodies) || bodies.size() != m_desc.bodies.size()) return;
    if (const ModelData* d = m_models->model(m_models->instanceModel(m_instance)))
        m_models->setBoneWorldOverride(m_instance, poseFromRagdoll(*d, m_binding, bodies, glm::inverse(m_models->transform(m_instance))));
    if (m_pulled < 0 || static_cast<size_t>(m_pulled) >= bodies.size() || dt <= 0.0f) {
        m_lastSet = false;
        return;
    }
    const glm::vec3 at(bodies[static_cast<size_t>(m_pulled)][3]);
    const glm::vec3 velocity = m_lastSet ? (at - m_last) / dt : glm::vec3(0.0f);
    m_last = at;
    m_lastSet = true;
    const glm::vec3 change = ragdollPullChange(at, velocity, m_target, dt, m_pull);
    m_physics->pushRagdollBody(m_handle, m_pulled, change);
    // The rest a share of it: one light body pulled alone stretches the joints and leaves a heavy carcass behind.
    if (m_pull.others > 0.0f)
        for (size_t b = 0; b < bodies.size(); ++b)
            if (static_cast<int>(b) != m_pulled) m_physics->pushRagdollBody(m_handle, static_cast<int>(b), change * m_pull.others);
}

bool ModelRagdoll::pull(const std::string& body, const glm::vec3& target, const RagdollPull& settings) {
    const int b = m_desc.findBody(body);
    if (b < 0) return false;
    if (b != m_pulled) m_lastSet = false;
    m_pulled = b;
    m_target = target;
    m_pull = settings;
    return true;
}

void ModelRagdoll::stop() {
    if (m_handle && m_physics) m_physics->destroyRagdoll(m_handle);
    if (m_instance && m_models) m_models->setBoneWorldOverride(m_instance, {});
    m_handle = 0;
    m_instance = 0;
    m_pulled = -1;
    m_lastSet = false;
}

bool ModelRagdoll::bodyPosition(const std::string& name, glm::vec3& out) const {
    if (!m_handle || !m_physics) return false;
    const int b = m_desc.findBody(name);
    std::vector<glm::mat4> bodies;
    if (b < 0 || !m_physics->ragdollBodyTransforms(m_handle, bodies) || static_cast<size_t>(b) >= bodies.size()) return false;
    out = glm::vec3(bodies[static_cast<size_t>(b)][3]);
    return true;
}

} // namespace khy
