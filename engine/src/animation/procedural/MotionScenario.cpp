// Headless locomotion scenarios for the verifier (khy/MotionVerifier.h runLocomotionScenario):
// the starter player's layers (CharacterIk, stand tall, the stair gait) over the UAL clips, the
// ground a kerb or a flight of stairs, every frame checked. Credit: original.
#include "khy/Parse.h"
#include "khy/AnimPlayer.h"
#include "khy/MotionVerifier.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace khy {

bool runLocomotionScenario(const ModelData& rig, const LocomotionScenario& sc, MotionVerifier::Report& out, const CharacterIk::Settings* settings,
                           const MotionVerifier::Limits* limits) {
    AnimationSet set(rig);
    if (set.find("Idle_Loop") < 0 || set.find("Walk_Loop") < 0 || set.find("Jog_Fwd_Loop") < 0) return false;
    if (sc.crouch && (set.find("Crouch_Idle_Loop") < 0 || set.find("Crouch_Fwd_Loop") < 0)) return false;
    AnimPlayer player(set);
    const float strideWalk = clipStrideSpeed(rig, set, set.find("Walk_Loop"));
    const float strideJog = clipStrideSpeed(rig, set, set.find("Jog_Fwd_Loop"));
    const float strideSprint = set.find("Sprint_Loop") >= 0 ? clipStrideSpeed(rig, set, set.find("Sprint_Loop")) : 0.0f;
    const float strideCrouch = sc.crouch ? clipStrideSpeed(rig, set, set.find("Crouch_Fwd_Loop")) : 0.0f;
    // Two statements, not one ?: of two calls: GCC 16 then reads the braced lists as temporaries that outlive the line.
    AnimState* move = nullptr;
    if (sc.crouch) move = player.linearMixer("move", { { "Crouch_Idle_Loop", 0.0f }, { "Crouch_Fwd_Loop", 1.0f } });
    else if (set.find("Sprint_Loop") >= 0) // as the starter player (Locomotion::Settings speeds)
        move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f }, { "Jog_Fwd_Loop", 3.6f }, { "Sprint_Loop", 6.2f } });
    else move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f }, { "Jog_Fwd_Loop", 3.6f } });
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
    if (const char* e = std::getenv("KHY_STAIR_GAIT")) { if (khy::toInt(e) == 0) ik.settings().stairs.on = false; } // (as the games' switch: the walk clip's feet on the stairs)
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
    glm::vec3 pos(0.0f, 0.0f, sc.standStill > 0.0f ? sc.stepAt - 0.4f : sc.stepAt - 1.0f - 1.5f * sc.speed);
    float speed = 0.0f, drawnY = 0.0f, drawnVel = 0.0f;
    const int still = static_cast<int>(sc.standStill * 60.0f);
    // KHY_VERIFY_DUMP=1: every frame with a violation, where the body was and what broke.
    // KHY_VERIFY_DUMP=2: every frame, the ankles drawn and in the clip.
    const char* dumpEnv = std::getenv("KHY_VERIFY_DUMP");
    const int dump = dumpEnv ? khy::toInt(dumpEnv) : 0;
    int footL = -1, footR = -1, calfL = -1, calfR = -1;
    for (size_t b = 0; b < rig.bones.size(); ++b) {
        const std::string n = canonicalBoneName(rig.bones[b].name);
        if (n == "foot_l") footL = static_cast<int>(b);
        if (n == "foot_r") footR = static_cast<int>(b);
        if (n == "calf_l") calfL = static_cast<int>(b);
        if (n == "calf_r") calfR = static_cast<int>(b);
    }
    // KHY_VERIFY_SKELETON=<file>: every frame's bones (world) as a text file, for drawing the walk as
    // a skeleton film (tools/verify_skeleton_film.py): "bones <n>", the parents, then "f <frame> <ground y under body> <feet down>" and n "x y z" lines.
    std::FILE* skel = nullptr;
    if (const char* sp = std::getenv("KHY_VERIFY_SKELETON")) {
        std::string path = std::string(sp) + "." + sc.name; // one file a scenario
        for (char& c : path)
            if (c == ' ' || c == '+' || c == ',') c = '_';
        skel = std::fopen(path.c_str(), "w");
    }
    if (skel) {
        std::fprintf(skel, "bones %zu\n", rig.bones.size());
        for (const auto& b : rig.bones) std::fprintf(skel, "%d ", b.parent);
        std::fprintf(skel, "\nstairs %d %.4f %.4f %.4f\n", sc.stairs, double(sc.stepAt), double(sc.stepHeight), double(sc.tread));
    }
    // KHY_VERIFY_DUMP=3: every frame's joints (world), for tools/animation/scenario_frames.py to draw.
    const char* jointNames[] = { "pelvis", "spine_03", "head", "thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r",
                                 "upperarm_l", "lowerarm_l", "hand_l", "upperarm_r", "lowerarm_r", "hand_r" };
    int jointBone[17];
    for (int j = 0; j < 17; ++j) {
        jointBone[j] = -1;
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (canonicalBoneName(rig.bones[b].name) == jointNames[j]) jointBone[j] = static_cast<int>(b);
    }
    if (dump == 3) {
        std::printf("[ verify joints ] %s ground", sc.name.c_str());
        for (int zStep = 0; -3.0f + float(zStep) * 0.02f <= 6.0f; ++zStep) {
            const float z = -3.0f + float(zStep) * 0.02f;
            std::printf(" %.2f:%.3f", double(z), double(groundY(z)));
        }
        std::printf("\n");
    }
    double askedSum = 0.0, gotSum = 0.0;
    const int frames = still + static_cast<int>(sc.seconds * 60.0f);
    for (int f = 0; f < frames; ++f) {
        float wanted = sc.speed;
        for (const auto& ph : sc.speedPlan)
            if (float(f - still) / 60.0f >= ph.first) wanted = ph.second;
        speed = f < still ? 0.0f : speed + std::clamp(wanted - speed, -sc.decel * dt, sc.accel * dt);
        const float asked = speed;
        if (const float limit = ik.stairSpeedLimit(); limit > 0.0f) speed = std::min(speed, std::max(limit, 0.3f)); // (the safety net of a game's controller: the legs are not asked for more than two treads a step)
        if (f >= still) {
            askedSum += double(asked);
            gotSum += double(speed);
        }
        pos.z += speed * dt;
        {
            // The body follows the capsule's step the way the shared player does it (PlayerBody, task 122i): on stairs it is drawn over
            // the floor of the foot that landed last (up) or the gait's eased floor (down), on a critically damped spring (half-life
            // 0.09 s), never over the capsule climbing; elsewhere followed at 14/s. (A plain 14/s lag made a 370 m/s^2 jolt of the
            // whole body at every riser: the test's own, not the game's.)
            const float ground = groundY(pos.z);
            float target = ground, lead = 0.0f;
            const bool onStairs = ik.onStairs();
            const bool climbing = onStairs && ik.leadFloor(lead) && lead < ground - 0.005f && lead > ground - 0.3f;
            const bool descending = !climbing && onStairs && ik.stairGait().goingDown() && ik.stairGait().weight() > 0.5f && ik.leadFloor(lead) && std::abs(lead - ground) < 0.3f;
            if (climbing || descending) target = lead;
            if (onStairs || std::abs(drawnVel) > 1e-3f) {
                const float y = 2.0f * 0.69314718f / 0.09f;
                const float gap = drawnY - target;
                const float j1 = drawnVel + gap * y;
                const float e = std::exp(-y * dt);
                drawnY = target + e * (gap + j1 * dt);
                drawnVel = e * (drawnVel - j1 * y * dt);
                if (climbing && drawnY > ground) {
                    drawnY = ground;
                    drawnVel = std::min(drawnVel, 0.0f);
                }
            } else {
                drawnY += (target - drawnY) * (1.0f - std::exp(-14.0f * dt));
                drawnVel = 0.0f;
            }
            drawnY = std::clamp(drawnY, ground - 0.3f, ground + 0.3f);
        }
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, drawnY, pos.z)), glm::radians(-modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(speed);
        const float stride = sc.crouch ? strideCrouch : speed > 4.9f && strideSprint > 0.3f ? strideSprint : speed > 2.6f ? strideJog : strideWalk;
        const float at = sc.crouch ? 1.0f : speed > 4.9f && strideSprint > 0.3f ? 6.2f : speed > 2.6f ? 3.6f : 1.6f;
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
        fr.ground = query; // and the footing checked against the steps
        fr.onStairs = sc.stairs > 0 && ik.stairFootWeight(CharacterIk::Left) + ik.stairFootWeight(CharacterIk::Right) > 0.0f;
        fr.context = f < still ? "standing" : speed < sc.speed ? "speeding up" : "at pace";
        const bool bad = verify.feed(fr) > 0;
        if (skel) {
            const std::vector<glm::mat4> m = poseToModel(rig, p);
            std::fprintf(skel, "f %d %.4f %d%d %.4f\n", f, double(groundY(pos.z)), ik.footDown(CharacterIk::Left) ? 1 : 0, ik.footDown(CharacterIk::Right) ? 1 : 0, double(pos.z));
            for (const glm::mat4& b : m) {
                const glm::vec3 w(toWorld * b[3]);
                std::fprintf(skel, "%.4f %.4f %.4f\n", double(w.x), double(w.y), double(w.z));
            }
        }
        if (dump == 1 && bad)
            std::printf("[ verify dump ] %s f%d z %.3f ground %.3f body %.3f feet %d%d (stair gait %.2f, its share of the feet %.2f %.2f): %s\n", sc.name.c_str(), f, double(pos.z), double(groundY(pos.z)), double(drawnY),
                        ik.footDown(CharacterIk::Left) ? 1 : 0, ik.footDown(CharacterIk::Right) ? 1 : 0, double(ik.stairFootWeight(CharacterIk::Left) > ik.stairFootWeight(CharacterIk::Right) ? ik.stairFootWeight(CharacterIk::Left) : ik.stairFootWeight(CharacterIk::Right)), double(ik.stairFootWeight(CharacterIk::Left)),
                        double(ik.stairFootWeight(CharacterIk::Right)), verify.lastLine().c_str());
        if (dump == 3) {
            const std::vector<glm::mat4> m = poseToModel(rig, p);
            std::printf("[ verify joints ] %s f%d bad %d", sc.name.c_str(), f, bad ? 1 : 0);
            for (int j = 0; j < 17; ++j) {
                const glm::vec3 w = jointBone[j] >= 0 ? glm::vec3(toWorld * m[static_cast<size_t>(jointBone[j])][3]) : glm::vec3(0.0f);
                std::printf(" %s=%.3f,%.3f,%.3f", jointNames[j], double(w.x), double(w.y), double(w.z));
            }
            std::printf(" | %s\n", bad ? verify.lastLine().c_str() : "");
        }
        if (dump == 2) {
            // Every frame: the ankles (world) and the clip's, to see a pop.
            const std::vector<glm::mat4> m = poseToModel(rig, p), mc = poseToModel(rig, clip);
            auto atHere = [&](const std::vector<glm::mat4>& mm, int b) { return b >= 0 ? glm::vec3(toWorld * mm[static_cast<size_t>(b)][3]) : glm::vec3(0.0f); };
            const glm::vec3 l = atHere(m, footL), r = atHere(m, footR), cl = atHere(mc, footL), cr = atHere(mc, footR);
            const glm::vec3 kl = atHere(m, calfL), kr = atHere(m, calfR);
            const StairGait::Foot& gl = ik.stairGait().foot(0);
            const StairGait::Foot& gr = ik.stairGait().foot(1);
            std::printf("[ verify dump ] %s f%d gait L%s t%.2f to %.2f/%.2f R%s t%.2f to %.2f/%.2f | ", sc.name.c_str(), f, gl.planted ? "=" : "^", double(gl.t), double(gl.to.z), double(gl.to.y), gr.planted ? "=" : "^", double(gr.t), double(gr.to.z), double(gr.to.y));
            std::printf("[ verify dump ] %s f%d z %.3f ground %.3f body %.3f feet %d%d L %.3f %.3f (clip %.3f %.3f) R %.3f %.3f (clip %.3f %.3f) knees %.3f %.3f %.3f / %.3f %.3f %.3f %s\n",
                        sc.name.c_str(), f, double(pos.z), double(groundY(pos.z)), double(drawnY), ik.footDown(CharacterIk::Left) ? 1 : 0, ik.footDown(CharacterIk::Right) ? 1 : 0, double(l.z), double(l.y), double(cl.z),
                        double(cl.y), double(r.z), double(r.y), double(cr.z), double(cr.y), double(kl.x), double(kl.y), double(kl.z), double(kr.x), double(kr.y), double(kr.z), bad ? verify.lastLine().c_str() : "");
            if (ik.stairGait().active())
                std::printf("[ verify dump ] %s f%d gait L %.3f %.3f %s R %.3f %.3f %s w %.2f\n", sc.name.c_str(), f, double(ik.stairGait().foot(0).at.z), double(ik.stairGait().foot(0).at.y),
                            ik.stairGait().foot(0).planted ? "down" : "air", double(ik.stairGait().foot(1).at.z), double(ik.stairGait().foot(1).at.y), ik.stairGait().foot(1).planted ? "down" : "air",
                            double(ik.stairGait().weight()));
        }
    }
    if (skel) std::fclose(skel);
    out = verify.report();
    out.speedOfAsked = askedSum > 1e-6 ? gotSum / askedSum : 1.0;
    out.clipStepRate = ik.clipStepRate();
    return true;
}

const char* tierName(SuiteScenario::Tier t) {
    switch (t) {
    case SuiteScenario::Tier::Ok: return "ok";
    case SuiteScenario::Tier::Hard: return "hard";
    case SuiteScenario::Tier::Impossible: return "impossible";
    }
    return "ok";
}

std::vector<SuiteScenario> scenarioSuite(const std::string& layer) {
    std::vector<SuiteScenario> out;
    if (layer != "stairs") return out;
    using T = SuiteScenario::Tier;
    auto add = [&](T tier, const char* name, const char* what, float riser, float tread, int count, float speed, float still, const char* extraFilm) {
        SuiteScenario s;
        s.tier = tier;
        s.scenario.name = name;
        s.scenario.stepHeight = riser;
        s.scenario.tread = tread;
        s.scenario.stairs = count;
        s.scenario.speed = speed;
        s.scenario.standStill = still;
        s.scenario.seconds = 5.0f;
        s.what = what;
        char film[512];
        std::snprintf(film, sizeof(film), "A flight of %d stairs, riser %.0f cm, tread %.0f cm, %s; the player %s at %.1f m/s. 60 fps from the side, then from behind. %s", count,
                      double(std::abs(riser) * 100.0f), double(tread * 100.0f), riser < 0.0f ? "going down" : "going up", still > 0.0f ? "stands at the foot, then walks" : "walks", double(speed), extraFilm);
        s.film = film;
        out.push_back(std::move(s));
    };
    const char* feet = "Look at: each foot lands on a tread (not an edge), no foot in the air twice, the knees never backwards, the hips rise steadily, no speed lost.";
    add(T::Ok, "stairs-1-up-slow", "A normal flight up at a slow walk.", 0.17f, 0.30f, 8, 0.7f, 0.0f, feet);
    add(T::Ok, "stairs-2-down-slow", "A normal flight down at a slow walk.", -0.17f, 0.30f, 8, 0.7f, 0.0f, feet);
    add(T::Ok, "stairs-3-up-walk", "A normal flight up at a walk.", 0.17f, 0.30f, 8, 1.2f, 0.0f, feet);
    add(T::Ok, "stairs-4-down-walk", "A normal flight down at a walk.", -0.17f, 0.30f, 8, 1.2f, 0.0f, feet);
    add(T::Ok, "stairs-5-up-from-standing", "Standing at the foot of a flight, then walking up.", 0.17f, 0.30f, 8, 1.0f, 0.8f, "Look at the first step: no both-feet-up frame, no lunge.");
    add(T::Hard, "stairs-6-up-jog", "Jogging up a flight (tread skipping).", 0.17f, 0.30f, 8, 3.0f, 0.0f, "Look at: treads skipped, no stumble at the first riser, the hips carried up through the swing.");
    add(T::Hard, "stairs-7-down-jog", "Jogging down a flight.", -0.17f, 0.30f, 8, 3.0f, 0.0f, "Look at: feet keeping up, knees never backwards, no crouch at the bottom.");
    add(T::Hard, "stairs-8-steep-up", "A steep flight (22 cm risers, 24 cm treads) up at a walk.", 0.22f, 0.24f, 12, 1.0f, 0.0f, "Look at: the foot clearing each edge, no toe in a riser, the leg never over-stretched.");
    add(T::Impossible, "stairs-9-wall-risers", "Risers of 40 cm: a wall, not a stair.", 0.40f, 0.30f, 4, 1.0f, 0.0f, "Look at: nothing silly: no pop, no leg through the step. (The body here is only moved by the test; in a game the capsule stops at the riser.)");
    add(T::Impossible, "stairs-10-ladder-treads", "Treads 5 cm deep, a ladder rather than stairs.", 0.17f, 0.05f, 20, 1.0f, 0.0f, "Look at: nothing silly: no pop, no foot in the air for long.");
    return out;
}

} // namespace khy
