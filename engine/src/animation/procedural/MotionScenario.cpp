// Headless locomotion scenarios for the verifier (kke/MotionVerifier.h runLocomotionScenario):
// the starter player's layers (CharacterIk, stand tall, the stair gait) over the UAL clips, the
// ground a kerb or a flight of stairs, every frame checked. Credit: original.
#include "kke/AnimPlayer.h"
#include "kke/MotionVerifier.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace kke {

bool runLocomotionScenario(const ModelData& rig, const LocomotionScenario& sc, MotionVerifier::Report& out, const CharacterIk::Settings* settings,
                           const MotionVerifier::Limits* limits) {
    AnimationSet set(rig);
    if (set.find("Idle_Loop") < 0 || set.find("Walk_Loop") < 0 || set.find("Jog_Fwd_Loop") < 0) return false;
    AnimPlayer player(set);
    const float strideWalk = clipStrideSpeed(rig, set, set.find("Walk_Loop"));
    const float strideJog = clipStrideSpeed(rig, set, set.find("Jog_Fwd_Loop"));
    AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f }, { "Jog_Fwd_Loop", 3.6f } });
    AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    CharacterIk ik(rig, &rig);
    if (settings) ik.settings() = *settings;
    else {
        // As the starter player runs it (games/template/animation/PlayerBody.cpp).
        int pelvis = -1;
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (canonicalBoneName(rig.bones[b].name) == "pelvis") pelvis = static_cast<int>(b);
        ik.settings().tall.on = true;
        ik.settings().feet.soleSnap = 0.03f;
        if (pelvis >= 0) ik.settings().tall.height = computeRestPose(rig)[static_cast<size_t>(pelvis)][3].y;
    }
    MotionVerifier verify(rig, &rig);
    if (limits) verify.limits() = *limits;
    const glm::vec3 fwd = modelForward(rig);
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const float dt = 1.0f / 60.0f;
    auto groundY = [&sc](float z) {
        if (z < sc.stepAt) return 0.0f;
        if (sc.stairs <= 0) return sc.stepHeight;
        const int k = std::min(sc.stairs, 1 + static_cast<int>(std::floor((z - sc.stepAt) / std::max(0.05f, sc.tread))));
        return sc.stepHeight * static_cast<float>(k);
    };
    auto query = [&](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, groundY(from.z), from.z);
        normal = glm::vec3(0, 1, 0);
        return hit.y <= from.y;
    };
    glm::vec3 pos(0.0f, 0.0f, sc.standStill > 0.0f ? sc.stepAt - 0.3f : sc.stepAt - 1.0f - 1.5f * sc.speed);
    float speed = 0.0f, drawnY = 0.0f;
    const int still = static_cast<int>(sc.standStill * 60.0f);
    const int frames = still + static_cast<int>(sc.seconds * 60.0f);
    for (int f = 0; f < frames; ++f) {
        speed = f < still ? 0.0f : std::min(sc.speed, speed + sc.accel * dt);
        pos.z += speed * dt;
        drawnY += (groundY(pos.z) - drawnY) * (1.0f - std::exp(-14.0f * dt)); // the body follows the capsule's step
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, drawnY, pos.z)), glm::radians(-modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(speed);
        const float stride = speed > 2.6f ? strideJog : strideWalk;
        const float at = speed > 2.6f ? 3.6f : 1.6f;
        move->speed = stride > 0.3f ? std::clamp(1.0f + (at / stride - 1.0f) * std::min(1.0f, speed / at), 0.5f, 2.0f) : 1.0f;
        ik.setStairWalk(f > 15, [&](const glm::vec3& top, float, glm::vec3& hit) {
            hit = glm::vec3(top.x, groundY(top.z), top.z);
            return true;
        });
        for (int i = 0; i < 2; ++i)
            if (sc.heldKg[i] >= 0.0f) ik.holdSteady(static_cast<CharacterIk::Side>(i), sc.heldKg[i]);
        player.update(dt);
        Pose p = player.pose();
        const Pose clip = p;
        ik.apply(rig, p, toWorld, query, glm::vec3(0, 0, speed), dt);
        MotionVerifier::Frame fr;
        fr.pose = &p;
        fr.clip = &clip;
        fr.toWorld = toWorld;
        fr.dt = dt;
        fr.velocity = glm::vec3(0, 0, speed);
        fr.feetDown = (ik.footDown(CharacterIk::Left) ? 1 : 0) | (ik.footDown(CharacterIk::Right) ? 2 : 0);
        fr.context = f < still ? "standing" : speed < sc.speed ? "speeding up" : "at pace";
        verify.feed(fr);
    }
    out = verify.report();
    return true;
}

} // namespace kke
