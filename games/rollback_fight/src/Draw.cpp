// The fighters as boxes posed from the fight's state, the stage, the hit
// sparks and the side-on camera. Nothing here feeds back into the fight.

#include "RollbackFightModule.h"

#include "khy/Application.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace rbf {

namespace {

// A unit cube (-0.5..0.5), white: every part is one, scaled and tinted.
khy::ModelData cube() {
    khy::ModelData d;
    khy::ModelMaterial m;
    m.name = "rollback_fight box";
    m.baseColor = glm::vec3(1.0f);
    m.roughness = 0.7f;
    d.materials.push_back(m);
    khy::ModelMesh mesh;
    mesh.name = "box";
    const glm::vec3 normals[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& n : normals) {
        const glm::vec3 u = std::fabs(n.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 v = glm::cross(n, u);
        const auto base = static_cast<uint32_t>(mesh.vertices.size());
        const glm::vec2 corners[4] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
        for (const glm::vec2& c : corners) {
            khy::ModelVertex vert;
            vert.position = (n + u * c.x + v * c.y) * 0.5f;
            vert.normal = n;
            vert.uv = c * 0.5f + 0.5f;
            mesh.vertices.push_back(vert);
        }
        for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) mesh.indices.push_back(base + i);
    }
    d.meshes.push_back(std::move(mesh));
    d.boundsMin = glm::vec3(-0.5f);
    d.boundsMax = glm::vec3(0.5f);
    return d;
}

glm::mat4 boxAt(const glm::vec3& centre, float angleZ, const glm::vec3& size) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), centre);
    m = glm::rotate(m, angleZ, glm::vec3(0, 0, 1));
    return glm::scale(m, size);
}

// Angles in radians: limbs from straight down, positive towards where the fighter faces;
// knees bend backwards, elbows forwards.
struct Pose {
    float hip = 0.92f;   // hip height, m
    float lean = 0.05f;  // torso from upright, positive forward
    float thigh[2] = { 0.25f, -0.2f }, knee[2] = { 0.3f, 0.25f }; // [0] front leg, [1] back leg
    float shoulder[2] = { 0.9f, 0.6f }, elbow[2] = { 1.9f, 2.1f }; // [0] front arm
    float roll = 0.0f;   // the whole body, about the feet (knocked down)
};

float progress(const Fighter& f, const AttackInfo& a) {
    // 0 at the start, 1 when the attack is fully out, back to 0 by the end of the recovery
    const float t = static_cast<float>(f.actionFrame);
    if (t < static_cast<float>(a.startup)) return t / static_cast<float>(a.startup);
    if (t < static_cast<float>(a.startup + a.active)) return 1.0f;
    return std::max(0.0f, 1.0f - (t - static_cast<float>(a.startup + a.active)) / static_cast<float>(a.recovery));
}

Pose poseOf(const Fighter& f, int32_t frame) {
    Pose p;
    const float bob = 0.015f * std::sin(static_cast<float>(frame) * 0.12f);
    p.hip += bob;
    const AttackInfo* at = attackOf(f.action);
    const float k = at ? progress(f, *at) : 0.0f;
    switch (f.action) {
    case Action::Idle: break;
    case Action::Walk: {
        const float s = std::sin(static_cast<float>(f.actionFrame) * 0.28f);
        p.thigh[0] = 0.15f + 0.35f * s;
        p.thigh[1] = 0.15f - 0.35f * s;
        p.knee[0] = 0.3f + 0.25f * std::max(0.0f, -s);
        p.knee[1] = 0.3f + 0.25f * std::max(0.0f, s);
        break;
    }
    case Action::Crouch:
        p.hip = 0.55f;
        p.lean = 0.35f;
        p.thigh[0] = 1.35f;
        p.thigh[1] = 0.7f;
        p.knee[0] = 2.2f;
        p.knee[1] = 2.0f;
        break;
    case Action::Jump:
        p.thigh[0] = 1.1f;
        p.thigh[1] = 0.5f;
        p.knee[0] = 1.8f;
        p.knee[1] = 1.6f;
        p.shoulder[0] = p.shoulder[1] = 1.3f;
        break;
    case Action::Punch:
        p.lean = 0.05f + 0.2f * k;
        p.shoulder[0] = 0.9f + 0.68f * k;
        p.elbow[0] = 1.9f * (1.0f - k);
        p.thigh[0] = 0.35f;
        p.thigh[1] = -0.35f;
        break;
    case Action::Kick:
        p.lean = -0.25f * k;
        p.thigh[0] = 0.25f + 1.3f * k;
        p.knee[0] = 1.2f * (1.0f - k) + 0.05f;
        p.thigh[1] = -0.1f;
        p.knee[1] = 0.1f;
        break;
    case Action::Sweep:
        p.hip = 0.48f;
        p.lean = 0.5f;
        p.thigh[0] = 0.9f + 0.65f * k;
        p.knee[0] = 1.2f * (1.0f - k);
        p.thigh[1] = 1.0f;
        p.knee[1] = 2.3f;
        break;
    case Action::AirKick:
        p.lean = -0.3f;
        p.thigh[0] = 0.9f + 0.5f * k;
        p.knee[0] = 1.4f * (1.0f - k) + 0.05f;
        p.thigh[1] = 0.6f;
        p.knee[1] = 1.8f;
        break;
    case Action::Block:
    case Action::Blockstun:
        p.lean = -0.05f;
        p.shoulder[0] = p.shoulder[1] = 1.15f;
        p.elbow[0] = p.elbow[1] = 2.55f;
        if (crouching(f)) {
            p.hip = 0.6f;
            p.thigh[0] = 1.3f;
            p.thigh[1] = 0.7f;
            p.knee[0] = 2.1f;
            p.knee[1] = 1.9f;
            p.lean = 0.25f;
        }
        if (f.action == Action::Blockstun) p.lean -= 0.12f;
        break;
    case Action::Hitstun:
        p.lean = -0.45f;
        p.shoulder[0] = -0.4f;
        p.shoulder[1] = -0.2f;
        p.elbow[0] = p.elbow[1] = 0.4f;
        p.thigh[0] = 0.4f;
        break;
    case Action::Down:
        p.hip = 0.2f;
        p.roll = 1.35f; // backwards
        p.thigh[0] = p.thigh[1] = 0.2f;
        p.knee[0] = p.knee[1] = 0.3f;
        p.shoulder[0] = p.shoulder[1] = 2.6f;
        p.elbow[0] = p.elbow[1] = 0.2f;
        break;
    }
    return p;
}

constexpr float kThigh = 0.46f, kShin = 0.46f, kTorso = 0.58f, kUpperArm = 0.31f, kForearm = 0.31f;

} // namespace

void RollbackFightModule::buildStage() {
    m_cube = m_models->add(cube(), "rollback_fight/box");
    auto box = [&](const glm::vec3& c, const glm::vec3& size, const glm::vec3& tint) {
        const auto id = m_models->spawn(m_cube, boxAt(c, 0.0f, size));
        m_models->setTint(id, tint);
    };
    const float half = static_cast<float>(kStageHalf) / 1000.0f;
    box({ 0.0f, -0.15f, 0.0f }, { 2.0f * half + 1.2f, 0.3f, 3.2f }, { 0.20f, 0.21f, 0.25f });     // the floor
    box({ 0.0f, 0.004f, 0.0f }, { 2.0f * half, 0.01f, 0.06f }, { 0.85f, 0.75f, 0.35f });            // the fighting line
    box({ 0.0f, 2.2f, -2.2f }, { 2.0f * half + 4.0f, 4.4f, 0.3f }, { 0.13f, 0.15f, 0.22f });         // the back wall
    for (float s : { -1.0f, 1.0f }) {
        box({ s * (half + 0.15f), 1.1f, 0.0f }, { 0.3f, 2.2f, 0.3f }, { 0.55f, 0.18f, 0.16f });     // the corners
        box({ s * (half + 0.15f), 2.3f, 0.0f }, { 0.5f, 0.2f, 0.5f }, { 0.95f, 0.85f, 0.5f });
    }
    for (int i = -6; i <= 6; ++i) // banners on the wall, so the camera's movement shows
        box({ static_cast<float>(i) * 1.6f, 3.0f, -2.0f }, { 0.9f, 1.4f, 0.05f }, i % 2 ? glm::vec3(0.25f, 0.4f, 0.75f) : glm::vec3(0.7f, 0.28f, 0.22f));
}

void RollbackFightModule::buildFighters() {
    for (auto& body : m_bodies) {
        body.parts.clear();
        for (int i = 0; i < 11; ++i) body.parts.push_back(m_models->spawn(m_cube, glm::mat4(1.0f)));
    }
    m_spark = m_models->spawn(m_cube, glm::mat4(1.0f));
    m_models->setVisible(m_spark, false);
}

void RollbackFightModule::draw(float dt) {
    const State& s = m_state;
    const bool shown = m_mode != Mode::None;
    for (int i = 0; i < 2; ++i) {
        const Fighter& f = s.f[i];
        Body& body = m_bodies[i];
        for (auto id : body.parts) m_models->setVisible(id, shown);
        if (!shown) continue;
        const Pose p = poseOf(f, s.frame);
        const float face = static_cast<float>(f.facing);
        const glm::vec3 feet(static_cast<float>(f.x) / 1000.0f, static_cast<float>(f.y) / 1000.0f, 0.0f);
        // the whole body turns about the feet when it is knocked down
        const glm::mat4 root = glm::rotate(glm::translate(glm::mat4(1.0f), feet), p.roll * face, glm::vec3(0, 0, 1));
        auto at = [&](const glm::vec3& local) { return glm::vec3(root * glm::vec4(local, 1.0f)); };
        const float rootAngle = p.roll * face;
        // a direction `a` from straight down, towards the facing side
        auto down = [face](float a) { return glm::vec3(face * std::sin(a), -std::cos(a), 0.0f); };
        auto part = [&](size_t index, const glm::vec3& from, float angle, float length, const glm::vec2& thick, float z) {
            const glm::vec3 dir = down(angle);
            const glm::vec3 c = from + dir * (length * 0.5f) + glm::vec3(0, 0, z);
            m_models->setTransform(body.parts[index], boxAt(at(c), rootAngle + face * angle, { thick.x, length, thick.y }));
            return from + dir * length;
        };
        const glm::vec3 hip(0.0f, p.hip, 0.0f);
        // torso, up from the hips
        const glm::vec3 up(face * std::sin(p.lean), std::cos(p.lean), 0.0f);
        const glm::vec3 chest = hip + up * kTorso;
        m_models->setTransform(body.parts[0], boxAt(at(hip), rootAngle - face * p.lean, { 0.36f, 0.16f, 0.30f }));
        m_models->setTransform(body.parts[1], boxAt(at(hip + up * (kTorso * 0.5f)), rootAngle - face * p.lean, { 0.36f, kTorso, 0.26f }));
        m_models->setTransform(body.parts[2], boxAt(at(chest + up * 0.2f), rootAngle - face * p.lean, { 0.24f, 0.26f, 0.24f }));
        // back limbs first (behind the body), then the front ones
        const float zArm[2] = { 0.2f, -0.2f }, zLeg[2] = { 0.1f, -0.1f };
        for (int side = 1; side >= 0; --side) {
            const size_t base = side == 0 ? 7 : 3;
            const glm::vec3 shoulder = chest - up * 0.06f;
            const glm::vec3 elbowAt = part(base, shoulder, p.shoulder[side], kUpperArm, { 0.12f, 0.12f }, zArm[side]);
            part(base + 1, elbowAt - glm::vec3(0, 0, 0), p.shoulder[side] + p.elbow[side], kForearm, { 0.11f, 0.11f }, zArm[side]);
            const glm::vec3 kneeAt = part(base + 2, hip, p.thigh[side], kThigh, { 0.16f, 0.16f }, zLeg[side]);
            part(base + 3, kneeAt, p.thigh[side] - p.knee[side], kShin, { 0.14f, 0.14f }, zLeg[side]);
        }
        // colours: blue corner and red corner; a white flash when hit, grey when blocking a hit
        const glm::vec3 shirt = i == 0 ? glm::vec3(0.22f, 0.48f, 0.95f) : glm::vec3(0.92f, 0.3f, 0.22f);
        const glm::vec3 legs = shirt * 0.45f;
        const glm::vec3 skin(0.86f, 0.68f, 0.55f);
        const bool flash = f.action == Action::Hitstun && f.actionFrame < 4;
        const bool guard = f.action == Action::Blockstun && f.actionFrame < 3;
        for (size_t k = 0; k < body.parts.size(); ++k) {
            glm::vec3 c = k == 2 ? skin : (k == 0 || k == 5 || k == 6 || k == 9 || k == 10) ? legs : (k == 4 || k == 8) ? skin : shirt;
            if (flash) c = glm::vec3(1.6f);
            else if (guard) c = glm::mix(c, glm::vec3(0.8f, 0.9f, 1.2f), 0.6f);
            m_models->setTint(body.parts[k], c);
        }
    }
    // a spark where the last hit landed
    if (s.hits != m_sparkHits) {
        m_sparkHits = s.hits;
        m_sparkTime = 0.0f;
    }
    m_sparkTime += dt;
    const bool spark = shown && m_sparkTime < 0.15f && s.hits > 0;
    m_models->setVisible(m_spark, spark);
    if (spark) {
        const float size = 0.35f * (1.0f - m_sparkTime / 0.15f) + 0.05f;
        const glm::vec3 c(static_cast<float>(s.lastHitX) / 1000.0f, static_cast<float>(s.lastHitY) / 1000.0f, 0.25f);
        m_models->setTransform(m_spark, boxAt(c, m_sparkTime * 9.0f, glm::vec3(size)));
        m_models->setTint(m_spark, s.lastHitBlocked ? glm::vec3(1.0f, 1.4f, 2.0f) : glm::vec3(2.2f, 1.8f, 0.6f));
    }
}

void RollbackFightModule::placeCamera(float dt) {
    const State& s = m_state;
    const float ax = static_cast<float>(s.f[0].x) / 1000.0f, bx = static_cast<float>(s.f[1].x) / 1000.0f;
    const float top = static_cast<float>(std::max(s.f[0].y, s.f[1].y)) / 1000.0f;
    const glm::vec3 mid((ax + bx) * 0.5f, 1.05f + top * 0.4f, 0.0f);
    const float dist = std::clamp(std::fabs(bx - ax) * 1.15f + 3.6f, 4.6f, 10.0f);
    const float k = m_camInit ? 1.0f - std::exp(-5.0f * dt) : 1.0f;
    m_camInit = true;
    m_camMid += (mid - m_camMid) * k;
    m_camDist += (dist - m_camDist) * k;
    khy::Camera& cam = m_app->camera();
    cam.position = m_camMid + glm::vec3(0.0f, 0.55f, m_camDist);
    cam.target = m_camMid;
}

} // namespace rbf
