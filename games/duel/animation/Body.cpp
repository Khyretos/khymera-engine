// The fighters' bodies: Quaternius' Universal Animation Library mannequin
// (CC0, assets/animations/UAL1_Standard.fbx), with UAL 2's melee clips
// (hook, uppercut, knee, knockback, getting up) added when UAL2.fbx is
// found, on the shared player's body (games/template/animation): khy::Combatant's
// state picks the move it plays, its stance and hands are the guard (higher
// when blocking); a knockdown hands the skeleton to a Jolt ragdoll and blends
// back out of it.

#include <array>
#include "DuelModule.h"
#include "khy/AssetWarnings.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Mannequin.h"
#include "khy/Log.h"
#include "khy/modules/RigidBodyModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <array>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

namespace duel {

void DuelModule::loadCharacter() {
    if (!m_models) return;
    const char* base = khy::runtimeBasePath();
    const khy::MannequinFiles files = khy::findMannequinFiles(base ? base : "");
    const std::string& ual1 = files.standard;
    if (ual1.empty()) {
        khy::log::get(name())->warn("animation library not found (assets/animations/UAL1_Standard.fbx): the fighters are blocks");
        return;
    }
    const khy::ModelModule::ModelId loaded = m_models->load(ual1);
    const khy::ModelData* d = loaded ? m_models->model(loaded) : nullptr;
    if (!d || d->bones.empty()) return;
    // The mannequin is orange; a light grey copy takes the corners' colours
    // (the tint multiplies), with its joints kept dark.
    khy::ModelData grey = *d;
    for (khy::ModelMaterial& m : grey.materials) m.baseColor = m.name.find("Joint") != std::string::npos ? glm::vec3(0.12f) : glm::vec3(0.75f);
    m_charModel = m_models->add(std::move(grey), "duel/fighter");
    d = m_models->model(m_charModel);
    m_rigData = khy::ModelData{};
    m_rigData.bones = d->bones;
    m_rigData.animations = d->animations;

    // More clips, by bone name onto the same skeleton: UAL 2 (the hook,
    // uppercut, knee, knockback, getting up) next to UAL 1 or in the asset
    // folder, and the whole UAL 1 (a kick, dodges, body hits) when it's
    // there. Clips the rig already has are skipped.
    m_meleeClips = khy::appendMissingClips(m_rigData, files.ual2, name());
    if (!m_meleeClips)
        khy::assetwarn::report("ual2", "UAL2.fbx not found (assets/animations, or the 'Universal Animation Library 2' pack in the asset folder): "
                                       "UAL 1's punches stand in for the hook, uppercut and knee (stand-in poses)");
    m_fullUal1 = khy::appendMissingClips(m_rigData, files.ual1Full, name());
    m_animSet = std::make_unique<khy::AnimationSet>(m_rigData);
    // The skin for hits (G1013): once, from the fighter's own mesh.
    m_skinPieces = khy::cutBonePieces(*d);
    size_t skinTris = 0;
    for (const khy::BonePiece& p : m_skinPieces) skinTris += p.indices.size() / 3;
    khy::log::get(name())->info("skin hits: {} bone pieces, {} triangles (KHY_SKIN_HITS=0: the hurt capsules alone)", m_skinPieces.size(), skinTris);
    const glm::vec3 fwd = khy::modelForward(m_rigData);
    m_modelYaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
}

bool DuelModule::play(Fighter& f, std::initializer_list<const char*> clips, float seconds, bool wholeBody, float fade) {
    if (!f.shared || !m_animSet) return false;
    for (const char* n : clips) {
        const int c = m_animSet->find(std::string("|") + n) >= 0 ? m_animSet->find(std::string("|") + n) : m_animSet->find(n);
        const float rate = c >= 0 && seconds > 0.0f ? m_animSet->duration(c) / seconds : 1.0f;
        // Upper body: from the spine up, the legs keep the footwork under it. Whole: the hips and legs too (a knee, a
        // kick, a knockback, a dodge, getting up).
        if (f.shared->strike(n, rate, false, fade, 0.0f, { wholeBody ? "pelvis" : "spine_01" })) return true;
    }
    return false;
}

void DuelModule::setupBody(Fighter& f) {
    if (!m_charModel || !m_animSet) return;
    f.shared = std::make_unique<starter::PlayerBody>();
    // The melee clips: UAL 2's hook, uppercut, knee and knockback, and the whole UAL 1 (a kick, dodges, the hits).
    f.shared->setExtraClips({ { "Melee_", "Hit_Knockback", "LayToIdle", "KipUp" }, true });
    if (!f.shared->load(*m_models)) {
        f.shared.reset();
        return;
    }
    f.shared->setModel(m_charModel); // the grey mannequin the tint colours
    // Facing the other fighter, stepping any way; without UAL1.fbx's side and back walks the fighter turns its forward walk.
    if (!f.shared->setStrafe(true))
        khy::log::get(name())->info("no side or back walk clips (Walk_L/R/Bwd_Loop, UAL1.fbx): the fighters step with the forward walk");
    f.model = f.shared->instance();
    m_models->setOverlayEnabled(f.model, false);
    m_models->setTint(f.model, f.tint);
    f.loco = std::make_unique<khy::Locomotion>(m_rigid->world(), f.body);
    m_hasKick = m_animSet->find("|Kick") >= 0;
    // When each strike's clip actually lands: where the fists (the knees for the knee, the feet for the kick) are
    // furthest out. The attack's active window goes there (attackNamed), its length stays the rules'.
    // Plain arrays: an initializer_list kept inside a pair would point at a temporary that is gone after this line.
    struct Strike {
        const char* attack;
        std::array<const char*, 3> clips; // the first one found plays; unused slots are null
    };
    static constexpr Strike strikes[] = {
        { "jab", { "|Punch_Jab" } }, { "cross", { "|Punch_Cross", "|Punch_Jab" } }, { "hook", { "|Melee_Hook", "|Punch_Cross" } },
        { "uppercut", { "|Melee_Uppercut", "|Punch_Cross" } }, { "knee", { "|Melee_Knee", "|Kick", "|Punch_Cross" } }, { "kick", { "|Kick" } }
    };
    for (const auto& [attack, clips] : strikes) {
        if (m_strikeTiming.count(attack)) continue;
        int clip = -1;
        for (const char* n : clips)
            if (n && clip < 0) clip = m_animSet->find(n);
        if (clip < 0) continue;
        const std::string n = attack;
        const char* limb = n == "knee" ? "calf" : n == "kick" ? "foot" : "hand";
        const std::vector<int> bones = { khy::findRagdollBone(m_rigData, std::string(limb) + "_l"), khy::findRagdollBone(m_rigData, std::string(limb) + "_r") };
        // An uppercut comes up under the chin: measured forward and up, or the wind-up's dip and lean would read as the punch.
        glm::vec3 along = khy::modelForward(m_rigData);
        if (n == "uppercut") along = glm::normalize(along * 0.5f + glm::vec3(0.0f, 1.0f, 0.0f));
        const khy::AttackDesc fixed = attackNamed(attack);
        const khy::StrikeTiming t = khy::strikeTiming(*m_animSet, clip, m_rigData, bones, along);
        if (t.found) {
            m_strikeTiming[attack] = t;
            const khy::AttackDesc timed = attackNamed(attack);
            khy::log::get(name())->info("{}: lands at {:.0f}-{:.0f}% of its clip ({:.2f}-{:.2f} s; the fixed rules said {:.2f}-{:.2f} s)", attack, t.from * 100.0f,
                                        t.to * 100.0f, timed.windup, timed.windup + timed.active, fixed.windup, fixed.windup + fixed.active);
        }
    }
}

void DuelModule::animateBody(Fighter& f, const Fighter& other, float dt) {
    if (!f.model || !f.shared) return;
    khy::RigidWorld& w = m_rigid->world();
    const khy::Combatant& c = m_combat.get(f.id);

    // A ragdoll has the skeleton: skin from its bodies.
    if (f.ragdoll) {
        std::vector<glm::mat4> bodies;
        if (m_ragdolls->ragdollBodyTransforms(f.ragdoll, bodies))
            m_models->setBoneWorldOverride(f.model, khy::poseFromRagdoll(m_rigData, f.binding, bodies, glm::inverse(m_models->transform(f.model))));
        return;
    }

    const glm::vec3 feet = w.characterDrawPosition(f.body, m_app->fixedAlpha()); // between physics steps: no 60 Hz shake
    const glm::vec3 velocity = dt > 0.0f ? (feet - f.lastFeet) / dt : glm::vec3(0.0f);
    f.lastFeet = feet;

    // What the body is doing, for the shared body's clips: on the canvas, facing the other fighter, at this pace.
    khy::Locomotion::Shown shown;
    shown.state = khy::Locomotion::State::Ground;
    shown.stateTime = 1.0f;
    shown.groundSpeed = glm::length(glm::vec2(velocity.x, velocity.z));
    shown.facing = f.facing;
    f.loco->show(shown);

    // The moves: khy::Combatant's state picks the clip, timed to the rules.
    using S = khy::Combatant::State;
    const int state = static_cast<int>(c.state());
    const bool entered = state != f.lastState;
    f.lastState = state;
    const bool gettingUp = f.getUpAge >= 0.0f;
    const khy::AttackDesc& atk = c.currentAttack();
    const float moveTime = atk.windup + atk.active + atk.recovery;
    switch (c.state()) {
    case S::Windup:
        if (entered) {
            const std::string& n = atk.name;
            if (n == "cross") play(f, { "Punch_Cross", "Punch_Jab" }, moveTime, false);
            else if (n == "hook") play(f, { "Melee_Hook", "Punch_Cross" }, moveTime, false);
            else if (n == "uppercut") play(f, { "Melee_Uppercut", "Punch_Cross" }, moveTime, false);
            else if (n == "knee") play(f, { "Melee_Knee", "Kick", "Punch_Cross" }, moveTime, true);
            else if (n == "kick") play(f, { "Kick", "Melee_Knee" }, moveTime, true);
            else play(f, { "Punch_Jab" }, moveTime, false);
        }
        break;
    case S::Stunned:
        if (entered) {
            // The reaction fits the blow: the head snaps back from a punch, a knee folds the body, an uppercut throws it.
            const float stun = c.stateLength();
            if (stun > 0.5f || f.lastHit == "uppercut") play(f, { "Hit_Knockback", "Hit_Chest" }, stun, true, 0.05f);
            else if (f.lastHit == "knee" || f.lastHit == "kick") play(f, { "Hit_Stomach", "Hit_Chest" }, stun, false, 0.05f);
            else if (f.lastHit == "jab" || f.lastHit == "cross" || f.lastHit == "hook" || f.leftHand) play(f, { "Hit_Head", "Hit_Chest" }, stun, false, 0.05f);
            else play(f, { "Hit_Chest" }, stun, false, 0.05f);
            f.leftHand = !f.leftHand;
        }
        break;
    case S::Dodging:
        if (entered) {
            const float t = c.stateLength() + 0.2f;
            if (f.dodgeSide < 0.0f) play(f, { "Dodge_Left", "Walk_L_Loop" }, t, true, 0.05f);
            else if (f.dodgeSide > 0.0f) play(f, { "Dodge_Right", "Walk_R_Loop" }, t, true, 0.05f);
            // Back: the footwork steps it (the capsule goes back fast); the arms stay up.
        }
        break;
    case S::Knockdown: // the get-up clip plays (getUp())
    case S::Dead:
    case S::Crawling: // only with wounds (combat.body {wounds = true}), which the duel doesn't use
        break;
    case S::Idle:
    case S::Active:
    case S::Recovery:
        if (c.state() == S::Idle && !gettingUp && m_phase == Phase::MatchOver && other.wins < f.wins && !f.won)
            f.won = play(f, { "Celebration", "Dance_Loop", "Yes" }, 0.0f, true, 0.4f);
        break;
    }

    // The guard: a boxer's stance on the body (knees bent, the lead shoulder forward, leaning in, chin down) and the hands
    // to the face, the lead (left) one a little out; blocking, both up and in. Off while a strike, a flinch or a dodge
    // moves the body.
    const bool free = c.state() == S::Idle && !gettingUp && m_phase != Phase::MatchOver;
    const float guardGoal = !free ? 0.0f : c.blocking() ? 1.0f : 0.7f;
    f.guard += (guardGoal - f.guard) * (1.0f - std::exp(-(guardGoal > f.guard ? 22.0f : 8.0f) * dt));
    const float stance = std::min(1.0f, f.guard / 0.7f);
    f.shared->setStance({ 0.08f, 14.0f, 12.0f, 6.0f, stance });
    const std::vector<glm::mat4>& bones = f.shared->bones(); // as drawn last frame (model space)
    if (f.guard > 0.01f && bones.size() == m_rigData.bones.size()) {
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 fwdM = khy::modelForward(m_rigData);
        const glm::vec3 rightM = glm::normalize(glm::cross(fwdM, up));
        const glm::mat4& xf = f.shared->toWorld();
        const int head = m_rigData.findBone("Head");
        const glm::vec3 chin = head >= 0 ? glm::vec3(bones[static_cast<size_t>(head)][3]) : glm::vec3(0.0f, 1.55f, 0.0f);
        const float high = c.blocking() ? 1.0f : 0.0f;
        for (int s = 0; s < 2; ++s) {
            const float side = s == 0 ? -1.0f : 1.0f;
            const float lead = s == 0 ? 1.0f : 0.0f;
            const glm::vec3 handM = chin + fwdM * (0.22f + 0.1f * lead + 0.03f * high) + rightM * (side * (0.11f - 0.04f * high)) +
                                    up * (-0.05f + 0.08f * high - 0.03f * lead * (1.0f - high));
            const glm::vec3 shoulder = handM - fwdM * 0.3f + rightM * (0.18f * side) - up * 0.15f;
            const glm::vec3 elbowM = shoulder - up * 0.45f + rightM * (0.12f * side) + fwdM * 0.05f; // elbows down, tucked
            // From where the clip had the hand (a fading guard never pops).
            const int handBone = m_rigData.findBone(s == 0 ? "hand_l" : "hand_r");
            const glm::vec3 clipHand = handBone >= 0 ? glm::vec3(bones[static_cast<size_t>(handBone)][3]) : handM;
            const glm::vec3 goal = glm::mix(clipHand, handM, stance);
            f.shared->hand(s, glm::vec3(xf * glm::vec4(goal, 1.0f)), glm::vec3(xf * glm::vec4(elbowM, 1.0f)));
        }
    }
    // Hit stop: the pose holds.
    if (!c.held()) f.shared->update(*f.loco, w, f.body, feet, true, dt);

    // Getting up: from where the ragdoll left the body into the clip.
    if (gettingUp) {
        f.getUpAge += dt;
        const float t = khy::blendWeight(f.getUpAge, 0.45f);
        if (t >= 1.0f || f.getUpFrom.empty()) {
            f.getUpAge = -1.0f;
            f.getUpFrom.clear();
            m_models->setBoneWorldOverride(f.model, {});
        } else if (f.shared->bones().size() == f.getUpFrom.size()) {
            m_models->setBoneWorldOverride(f.model, khy::blendPoses(f.getUpFrom, f.shared->bones(), t));
        }
    }
    if (f.gotUp && !f.shared->striking()) f.gotUp = false;
}

void DuelModule::updateHitboxes(Fighter& f) {
    if (!f.model || !f.shared) return;
    const std::vector<glm::mat4> bones = m_models->boneWorld(f.model);
    if (bones.size() != m_rigData.bones.size()) return;
    if (!m_hitboxesReady) {
        // Once, for the mannequin: its body as BodyShape fitted it to the
        // mesh, and the fists, knees and feet from the first pose.
        m_hitboxes = khy::hitboxesFromBodyShape(f.shared->ik().bodyShape());
        // Boxing: a punch to the head hurts more and staggers more. One on
        // the arms met the raised guard: a partial block, a third of the
        // damage and a short stun, so punches have to get round the guard.
        khy::ZoneScales boxing;
        for (int z = 0; z < 6; ++z) boxing.damage[z] = boxing.poise[z] = 1.0f;
        boxing.damage[static_cast<int>(khy::BodyZone::Head)] = 1.3f;
        boxing.poise[static_cast<int>(khy::BodyZone::Head)] = 1.5f;
        boxing.damage[static_cast<int>(khy::BodyZone::Arm)] = 0.35f;
        boxing.poise[static_cast<int>(khy::BodyZone::Arm)] = 0.35f;
        boxing.stun[static_cast<int>(khy::BodyZone::Arm)] = 0.4f;
        khy::applyZoneScales(m_hitboxes, boxing);
        for (int s = 0; s < 2; ++s) {
            const char* side = s == 0 ? "_l" : "_r";
            auto bone = [&](const char* b) { return std::string(b) + side; };
            m_volumes.fist[s] = khy::limbEndVolume(m_rigData, bones, bone("fist"), bone("lowerarm"), bone("hand"), 0.055f, 0.45f);
            m_volumes.knee[s] = khy::limbEndVolume(m_rigData, bones, bone("knee"), bone("thigh"), bone("calf"), 0.08f, 0.0f);
            // The foot from the ankle to the ball of the foot (or a little past the ankle).
            const int foot = khy::findRagdollBone(m_rigData, bone("foot")), ball = khy::findRagdollBone(m_rigData, bone("ball"));
            if (foot >= 0 && ball >= 0)
                m_volumes.foot[s] = khy::boneVolume(foot, bones, glm::vec3(bones[static_cast<size_t>(foot)][3]), glm::vec3(bones[static_cast<size_t>(ball)][3]),
                                                    0.07f, bone("foot"));
            else
                m_volumes.foot[s] = khy::limbEndVolume(m_rigData, bones, bone("foot"), bone("calf"), bone("foot"), 0.07f, 0.2f);
        }
        m_hitboxesReady = true;
        khy::log::get(name())->info("hitboxes: {} hurt capsules on the bones; fists, knees and feet strike", m_hitboxes.capsules.size());
    }
    khy::Combatant& c = m_combat.get(f.id);
    const glm::mat4 xf = m_models->transform(f.model);
    khy::placeHitboxes(m_hitboxes, xf, bones, m_hurtScratch);
    c.setHurtBoxes(m_hurtScratch);
    // The skin with it (G1013): the boxes find who a blow can reach, the pieces where it meets the body.
    if (!m_skinPieces.empty()) {
        f.skin.resize(bones.size());
        for (size_t b = 0; b < bones.size(); ++b) f.skin[b] = bones[b] * m_rigData.bones[b].inverseBind;
        c.setSkin(&m_skinPieces, xf, f.skin);
    }

    // The current attack's limbs: punches the fists, the knee the knees, the kick the feet.
    const std::string& attack = c.currentAttack().name;
    const char* set = attack == "knee" ? "knees" : attack == "kick" ? "feet" : "fists";
    const khy::StrikeVolume* pair = attack == "knee" ? m_volumes.knee : attack == "kick" ? m_volumes.foot : m_volumes.fist;
    if (f.volumes != set) {
        c.clearStrikeVolumes(); // a new set: don't sweep from the fists to the knees
        f.volumes = set;
    }
    m_strikeScratch.clear();
    for (int s = 0; s < 2; ++s)
        if (pair[s].bone >= 0) m_strikeScratch.push_back(khy::placeStrike(pair[s], xf, bones));
    if (m_strikeScratch.empty()) c.clearStrikeVolumes(); // no limbs found: the strike sphere
    else c.setStrikeVolumes(m_strikeScratch);
}

} // namespace duel
