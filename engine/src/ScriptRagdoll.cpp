// Credit: see khy/ScriptRagdoll.h.
#include <cstdio>
#include <cstdlib>
// ragdoll.*: powered ragdolls for Lua (task 196). khy/ScriptRagdoll.h says how it is used.
#include "khy/ScriptRagdoll.h"

#include "khy/AnimRig.h"
#include "khy/Capabilities.h"
#include "khy/DataFile.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ModelModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <lua.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <system_error>

namespace khy {

namespace {

const char* stateText(PoweredRagdoll::State s) {
    switch (s) {
    case PoweredRagdoll::State::Animated: return "animated";
    case PoweredRagdoll::State::Reacting: return "reacting";
    case PoweredRagdoll::State::Limp: return "limp";
    case PoweredRagdoll::State::Rising: return "rising";
    case PoweredRagdoll::State::Settling: return "settling";
    }
    return "animated";
}

bool finite3(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

float num(const nlohmann::json& j, const char* k, float fallback) {
    auto it = j.find(k);
    return it != j.end() && it->is_number() ? it->get<float>() : fallback;
}

// The tuning for `name` ("knee_l"), else its pair's ("knee"), else nothing.
const RagdollJointTuning* jointTuning(const RagdollTuning& t, const std::string& name) {
    if (auto it = t.joints.find(name); it != t.joints.end()) return &it->second;
    if (name.size() > 2 && (name.compare(name.size() - 2, 2, "_l") == 0 || name.compare(name.size() - 2, 2, "_r") == 0))
        if (auto it = t.joints.find(name.substr(0, name.size() - 2)); it != t.joints.end()) return &it->second;
    return nullptr;
}

// Distance from `p` to a body's box (its long axis, as a capsule of its thickness).
float distanceToBody(const glm::mat4& body, const glm::vec3& half, const glm::vec3& p) {
    const glm::vec3 c(body[3]), y = glm::normalize(glm::vec3(body[1]));
    const float along = std::clamp(glm::dot(p - c, y), -half.y, half.y);
    return std::max(0.0f, glm::length(p - (c + y * along)) - std::max(half.x, half.z));
}

float yawOf(const glm::vec3& v) { return std::atan2(v.x, v.z); }

} // namespace

// ------------------------------------------------------------------ tuning files

bool parseRagdollTuning(const nlohmann::json& j, RagdollTuning& out, std::string* error) {
    if (!j.is_object()) {
        if (error) *error = "a ragdoll tuning is an object {tone, fingerCurl, joints = {...}}";
        return false;
    }
    PoweredRagdollSettings& s = out.settings;
    s.tone = std::clamp(num(j, "tone", s.tone), 0.0f, 1.0f);
    s.toneFrequency = std::clamp(num(j, "toneStiffness", s.toneFrequency), 0.05f, 4.0f);
    s.fingerCurl = std::clamp(num(j, "fingerCurl", s.fingerCurl), 0.0f, 1.0f);
    s.absorb = std::clamp(num(j, "absorb", s.absorb), 0.1f, 50.0f);
    s.flinchShare = std::clamp(num(j, "flinchShare", s.flinchShare), 0.0f, 1.0f);
    s.braceAbsorb = std::clamp(num(j, "braceAbsorb", s.braceAbsorb), 0.0f, 50.0f);
    s.braceSlide = std::clamp(num(j, "braceSlide", s.braceSlide), 0.0f, 1.0f);
    s.braceLean = std::clamp(num(j, "braceLean", s.braceLean), 0.0f, 30.0f);
    s.maxStep = std::clamp(num(j, "maxStep", s.maxStep), 0.05f, 1.0f);
    s.stepTime = std::clamp(num(j, "stepTime", s.stepTime), 0.08f, 1.0f);
    s.riseDelay = std::clamp(num(j, "riseDelay", s.riseDelay), 0.0f, 10.0f);
    s.riseSeconds = std::clamp(num(j, "riseSeconds", s.riseSeconds), 0.3f, 5.0f);
    s.getUpLean = num(j, "getUpLean", s.getUpLean);
    s.getUpStagger = num(j, "getUpStagger", s.getUpStagger);
    s.pushOffGetUp = num(j, "pushOffGetUp", s.pushOffGetUp ? 1.0f : 0.0f) > 0.5f; // face up: hands push the hips up (1) or the hips slide (0)
    s.reactSeconds = std::clamp(num(j, "reactSeconds", s.reactSeconds), 0.1f, 5.0f);
    s.staggerSeconds = std::clamp(num(j, "staggerSeconds", s.staggerSeconds), 0.2f, 5.0f);
    s.turnRate = std::clamp(num(j, "turnRate", s.turnRate), 30.0f, 1440.0f);
    if (auto it = j.find("joints"); it != j.end()) {
        if (!it->is_object()) {
            if (error) *error = "joints must be an object of joint name -> {rest, tone, stiffness, min, max, swing, side, twist}";
            return false;
        }
        for (auto& [name, v] : it->items()) {
            if (!v.is_object()) continue;
            RagdollJointTuning t;
            t.rest = num(v, "rest", t.rest);
            t.tone = num(v, "tone", t.tone);
            t.stiffness = num(v, "stiffness", t.stiffness);
            t.bendMin = num(v, "min", t.bendMin);
            t.bendMax = num(v, "max", t.bendMax);
            t.swing = num(v, "swing", t.swing);
            t.side = num(v, "side", t.side);
            t.twist = num(v, "twist", t.twist);
            out.joints[name] = t;
        }
    }
    return true;
}

void ragdollTuningToJson(const RagdollTuning& t, nlohmann::json& j) {
    const PoweredRagdollSettings& s = t.settings;
    j = nlohmann::json::object();
    j["tone"] = s.tone;
    j["toneStiffness"] = s.toneFrequency;
    j["fingerCurl"] = s.fingerCurl;
    j["absorb"] = s.absorb;
    j["flinchShare"] = s.flinchShare;
    j["braceAbsorb"] = s.braceAbsorb;
    j["braceSlide"] = s.braceSlide;
    j["braceLean"] = s.braceLean;
    j["maxStep"] = s.maxStep;
    j["stepTime"] = s.stepTime;
    j["riseDelay"] = s.riseDelay;
    j["riseSeconds"] = s.riseSeconds;
    j["pushOffGetUp"] = s.pushOffGetUp ? 1 : 0;
    j["getUpLean"] = s.getUpLean;
    j["getUpStagger"] = s.getUpStagger;
    j["reactSeconds"] = s.reactSeconds;
    j["staggerSeconds"] = s.staggerSeconds;
    j["turnRate"] = s.turnRate;
    nlohmann::json joints = nlohmann::json::object();
    for (const auto& [name, v] : t.joints) {
        nlohmann::json o = nlohmann::json::object();
        if (v.rest >= 0.0f) o["rest"] = v.rest;
        if (v.tone >= 0.0f) o["tone"] = v.tone;
        if (v.stiffness >= 0.0f) o["stiffness"] = v.stiffness;
        if (v.bendMin > -900.0f) o["min"] = v.bendMin;
        if (v.bendMax >= 0.0f) o["max"] = v.bendMax;
        if (v.swing >= 0.0f) o["swing"] = v.swing;
        if (v.side >= 0.0f) o["side"] = v.side;
        if (v.twist >= 0.0f) o["twist"] = v.twist;
        joints[name] = o;
    }
    j["joints"] = joints;
}

bool loadRagdollTuning(const std::filesystem::path& file, RagdollTuning& out, std::string* error) {
    nlohmann::json j;
    if (!datafile::loadFile(file, j, error)) return false;
    return parseRagdollTuning(j, out, error);
}

bool saveRagdollTuning(const std::filesystem::path& file, const RagdollTuning& t, std::string* error) {
    nlohmann::json j;
    ragdollTuningToJson(t, j);
    return datafile::saveFile(file, j, error);
}

void applyRagdollTuning(RagdollDesc& desc, const RagdollTuning& t) {
    for (RagdollJoint& j : desc.joints) {
        const RagdollJointTuning* v = jointTuning(t, j.name);
        if (!v) continue;
        if (v->tone >= 0.0f) j.tone = std::clamp(v->tone, 0.0f, 1.0f);
        if (v->stiffness >= 0.0f) j.stiffness = std::clamp(v->stiffness, 0.05f, 10.0f);
        if (j.hinge) {
            if (v->rest >= 0.0f) j.restDegrees = std::clamp(v->rest, 0.0f, 170.0f);
            // A person's range: never more than 15 degrees past straight, never more than 170 bent.
            if (v->bendMin > -900.0f) j.hingeMinDegrees = j.straightDegrees + std::clamp(v->bendMin, -15.0f, 0.0f);
            if (v->bendMax >= 0.0f) j.hingeMaxDegrees = j.straightDegrees + std::clamp(v->bendMax, 5.0f, 170.0f);
            j.restDegrees = std::clamp(j.restDegrees, j.hingeMinDegrees - j.straightDegrees, j.hingeMaxDegrees - j.straightDegrees);
        } else {
            if (v->swing >= 0.0f) j.swingDegrees = std::clamp(v->swing, 1.0f, 170.0f);
            if (v->side >= 0.0f) j.swingSideDegrees = std::clamp(v->side, 1.0f, 170.0f);
            if (v->twist >= 0.0f) j.twistDegrees = std::clamp(v->twist, 1.0f, 170.0f);
        }
    }
}

RagdollTuning ragdollTuningOf(const RagdollDesc& desc, const PoweredRagdollSettings& settings) {
    RagdollTuning t;
    t.settings = settings;
    for (const RagdollJoint& j : desc.joints) {
        RagdollJointTuning v;
        v.tone = j.tone >= 0.0f ? j.tone : settings.tone;
        v.stiffness = j.stiffness;
        if (j.hinge) {
            v.rest = j.restDegrees;
            v.bendMin = j.hingeMinDegrees - j.straightDegrees;
            v.bendMax = j.hingeMaxDegrees - j.straightDegrees;
        } else {
            v.swing = j.swingDegrees;
            v.side = j.swingSideDegrees < 0.0f ? j.swingDegrees : j.swingSideDegrees;
            v.twist = j.twistDegrees;
        }
        t.joints[j.name] = v;
    }
    return t;
}

// ------------------------------------------------------------------ ScriptRagdoll

ScriptRagdoll::ScriptRagdoll() = default;

RagdollDesc ScriptRagdoll::descOf(Body& b) {
    if (b.handle) return b.powered.desc();
    ModelModule* mm = m_models ? m_models() : nullptr;
    RagdollDesc desc;
    if (mm) {
        std::vector<glm::mat4> world = mm->boneWorld(b.instance);
        if (world.size() == b.rig->bones.size()) {
            desc = buildHumanoidRagdoll(*b.rig, world, b.mass);
            applyRagdollTuning(desc, b.tuning);
        }
    }
    return desc;
}

std::vector<uint32_t> ScriptRagdoll::instances() const {
    std::vector<uint32_t> out;
    out.reserve(m_bodies.size());
    for (const auto& [id, b] : m_bodies) out.push_back(id);
    return out;
}

RagdollTuning* ScriptRagdoll::bodyTuning(uint32_t instance) {
    auto it = m_bodies.find(instance);
    return it == m_bodies.end() ? nullptr : &it->second.tuning;
}

std::string ScriptRagdoll::tuningName(uint32_t instance) const {
    auto it = m_bodies.find(instance);
    return it == m_bodies.end() ? std::string() : it->second.tuningName;
}

std::string ScriptRagdoll::stateName(uint32_t instance) const {
    auto it = m_bodies.find(instance);
    if (it == m_bodies.end()) return std::string();
    return it->second.handle ? stateText(it->second.powered.state()) : "animated";
}

RagdollDesc ScriptRagdoll::joints(uint32_t instance) {
    auto it = m_bodies.find(instance);
    return it == m_bodies.end() ? RagdollDesc{} : descOf(it->second);
}

void ScriptRagdoll::retune(uint32_t instance) {
    auto it = m_bodies.find(instance);
    if (it == m_bodies.end()) return;
    Body& b = it->second;
    if (!b.handle) return; // the next ragdoll is built from b.tuning
    // The muscles and the hit rules at once; the limits with the next ragdoll (Jolt builds them with the joint).
    b.powered.settings() = b.tuning.settings;
    RagdollTuning muscles;
    for (auto [name, v] : b.tuning.joints) {
        v.bendMin = -999.0f;
        v.bendMax = -1.0f;
        v.swing = v.side = v.twist = -1.0f;
        muscles.joints[name] = v;
    }
    applyRagdollTuning(b.powered.desc(), muscles);
}

bool ScriptRagdoll::saveTuning(uint32_t instance, std::filesystem::path* written, std::string* error) {
    auto it = m_bodies.find(instance);
    if (it == m_bodies.end() || m_folders.empty()) {
        if (error) *error = it == m_bodies.end() ? "no such body" : "no folder to save in";
        return false;
    }
    const Body& b = it->second;
    const std::filesystem::path p = m_folders.front() / (b.tuningName + ".ragdoll.json");
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    if (!saveRagdollTuning(p, b.tuning, error)) return false;
    m_tunings[b.tuningName] = b.tuning;
    for (auto& [id, other] : m_bodies)
        if (id != instance && other.tuningName == b.tuningName) {
            other.tuning = b.tuning;
            retune(id);
        }
    if (written) *written = p;
    return true;
}
bool ScriptRagdoll::knockDown(uint32_t instance) {
    auto it = m_bodies.find(instance);
    ModelModule* mm = m_models ? m_models() : nullptr;
    IRagdollPhysics* physics = m_physics ? m_physics() : nullptr;
    if (it == m_bodies.end() || !mm || !physics) return false;
    Body& b = it->second;
    if (!b.handle && !start(b, *mm, *physics)) return false;
    b.powered.goLimp();
    ++b.falls;
    return true;
}

bool ScriptRagdoll::testHit(uint32_t instance, float push) {
    auto it = m_bodies.find(instance);
    ModelModule* mm = m_models ? m_models() : nullptr;
    IRagdollPhysics* physics = m_physics ? m_physics() : nullptr;
    if (it == m_bodies.end() || !mm || !physics || !(push > 0.0f)) return false;
    Body& b = it->second;
    if (!b.handle && !start(b, *mm, *physics)) return false;
    const int chest = std::max(0, b.powered.desc().findBody("torso"));
    const glm::vec3 front = b.powered.facing();
    const HitReaction r = b.powered.hit(chest, -front * std::min(push, 40.0f), 0.0f, false, front);
    const std::vector<glm::vec3>& pushes = b.powered.pushes();
    for (size_t i = 0; i < pushes.size(); ++i)
        if (glm::length(pushes[i]) > 1e-4f) physics->pushRagdollBody(b.handle, static_cast<int>(i), pushes[i]);
    if (r == HitReaction::Fall) ++b.falls;
    return r != HitReaction::None;
}

ScriptRagdoll::~ScriptRagdoll() = default;

void ScriptRagdoll::setFolders(std::vector<std::filesystem::path> folders) {
    m_folders = std::move(folders);
    m_tunings.clear();
}

const RagdollTuning* ScriptRagdoll::tuning(const std::string& name, std::string* error) {
    if (auto it = m_tunings.find(name); it != m_tunings.end()) return &it->second;
    std::string why = "no ragdoll tuning " + name + ".ragdoll.json in";
    for (const auto& dir : m_folders) {
        for (const char* ext : { ".ragdoll.json", ".ragdoll.yml", ".ragdoll.yaml" }) {
            const std::filesystem::path p = dir / (name + ext);
            std::error_code ec;
            if (!std::filesystem::is_regular_file(p, ec)) continue;
            RagdollTuning t;
            if (!loadRagdollTuning(p, t, error)) return nullptr;
            return &m_tunings.emplace(name, std::move(t)).first->second;
        }
        why += " " + dir.string();
    }
    if (error) *error = why;
    return nullptr;
}

ScriptRagdoll::Body* ScriptRagdoll::body(lua_State* L, int index, const char* fn) {
    const auto id = static_cast<uint32_t>(luaL_checkinteger(L, index));
    auto it = m_bodies.find(id);
    if (it == m_bodies.end()) {
        luaL_error(L, "%s: %d has no ragdoll (ragdoll.add it first)", fn, static_cast<int>(id));
        return nullptr;
    }
    return &it->second;
}

void ScriptRagdoll::release(const std::string& source) {
    ModelModule* models = m_models ? m_models() : nullptr;
    IRagdollPhysics* physics = m_physics ? m_physics() : nullptr;
    for (auto it = m_bodies.begin(); it != m_bodies.end();) {
        if (it->second.source == source) {
            if (models) stop(it->second, *models, physics);
            it = m_bodies.erase(it);
        } else {
            ++it;
        }
    }
}

glm::mat4 ScriptRagdoll::rootMatrix(const Body& b) const {
    const float yaw = yawOf(b.powered.facing()) - yawOf(b.modelFront);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), b.powered.root());
    m = glm::rotate(m, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    ModelModule* models = m_models ? m_models() : nullptr;
    if (models) {
        // Keep the instance's own scale (a model drawn smaller or larger).
        const glm::mat4 t = models->transform(b.instance);
        m = glm::scale(m, glm::vec3(glm::length(glm::vec3(t[0])), glm::length(glm::vec3(t[1])), glm::length(glm::vec3(t[2]))));
    }
    return m;
}

bool ScriptRagdoll::start(Body& b, ModelModule& models, IRagdollPhysics& physics) {
    const glm::mat4 inst = models.transform(b.instance);
    std::vector<glm::mat4> world = models.boneWorld(b.instance);
    if (world.size() != b.rig->bones.size()) return false;
    for (glm::mat4& w : world) w = inst * w;
    std::string missing;
    RagdollDesc desc = buildHumanoidRagdoll(*b.rig, world, b.mass, &missing);
    if (desc.bodies.empty()) {
        log::get("Scripts")->warn("ragdoll: no ragdoll for {} (it has no bone {})", b.instance, missing);
        return false;
    }
    applyRagdollTuning(desc, b.tuning);
    b.handle = physics.createRagdoll(desc, glm::vec3(0.0f));
    if (!b.handle) return false;
    b.binding = bindSkeletonToRagdoll(*b.rig, world, desc);
    b.powered = PoweredRagdoll(desc, b.tuning.settings);
    // The hands of a face-down get-up go on the floor under them (hand IK): a static surface's height, the flat floor's without one.
    b.powered.setFloorQuery([phys = &physics, flat = static_cast<float>(inst[3].y)](const glm::vec3& p) {
        float y = flat;
        return phys->ragdollFloorHeight(p, y) ? y : flat;
    });
    const glm::vec3 facing = glm::mat3(inst) * b.modelFront;
    b.powered.setRoot(glm::vec3(inst[3]), facing);
    glm::vec3 feet[2];
    for (int l = 0; l < 2; ++l)
        feet[l] = b.legEnd[l] >= 0 ? glm::vec3(world[static_cast<size_t>(b.legEnd[l])][3]) : glm::vec3(inst[3]);
    b.powered.plantFeet(feet[0], feet[1]);
    return true;
}

void ScriptRagdoll::stop(Body& b, ModelModule& models, IRagdollPhysics* physics) {
    if (b.handle && physics) physics->destroyRagdoll(b.handle);
    b.handle = 0;
    if (models.model(models.instanceModel(b.instance))) models.setBoneWorldOverride(b.instance, {});
}

std::vector<glm::mat4> ScriptRagdoll::animTargets(Body& b, ModelModule& models, std::vector<glm::mat4>* animModel) {
    std::vector<glm::mat4> am = models.animatedBoneWorld(b.instance);
    if (am.size() != b.rig->bones.size()) return {};
    const glm::mat4 root = rootMatrix(b), toModel = glm::inverse(root);
    if (b.powered.state() == PoweredRagdoll::State::Reacting) {
        // The feet where the stepping puts them (the stance foot planted, the other on its way).
        Pose pose = poseFromModel(*b.rig, am);
        for (int l = 0; l < 2; ++l) {
            if (b.legUpper[l] < 0) continue;
            const TwoBoneChain chain{ b.legUpper[l], b.legLower[l], b.legEnd[l] };
            const glm::vec3 target(toModel * glm::vec4(b.powered.footTarget(l), 1.0f));
            const glm::vec3 knee(am[static_cast<size_t>(b.legLower[l])][3]);
            solveTwoBone(*b.rig, pose, chain, target, knee + b.modelFront * 0.5f, 1.0f, am);
        }
    }
    if (animModel) *animModel = am;
    std::vector<glm::mat4> world(am.size());
    for (size_t i = 0; i < am.size(); ++i) world[i] = root * am[i];
    return ragdollTargetsFromPose(b.binding, world, b.powered.desc().bodies.size());
}

namespace {
// A body on the floor or getting up (Kees 2026-11-26, dungeon spar: "suddenly the toes are completely bent for no reason"): the
// toes are no body's, so they took the clip's bend (a walk's toe-off) whatever the foot was doing, and the foot kept the standing
// angle to the shin, so a kneeling shin pointed it into the floor. Now the toes lie straight on the foot (their rest pose) and
// the foot turns at the ankle toward lying along the floor (45 degrees toes-down at most, 15 toes-up).
void settleFeet(const ModelData& rig, Pose& pose, const int legEnd[2], const glm::vec3& up) {
    for (int l = 0; l < 2; ++l) {
        const int foot = legEnd[l];
        if (foot < 0 || static_cast<size_t>(foot) >= pose.size() || static_cast<size_t>(foot) >= rig.bones.size()) continue;
        int toe = -1;
        for (size_t i = 0; i < rig.bones.size() && toe < 0; ++i)
            if (rig.bones[i].parent == foot) toe = static_cast<int>(i);
        if (toe < 0 || static_cast<size_t>(toe) >= pose.size()) continue;
        const glm::mat4& rest = rig.bones[static_cast<size_t>(toe)].localRest;
        pose[static_cast<size_t>(toe)].r = glm::normalize(glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(rest[0])), glm::normalize(glm::vec3(rest[1])),
                                                                                   glm::normalize(glm::vec3(rest[2])))));
        const int parent = rig.bones[static_cast<size_t>(foot)].parent;
        if (parent < 0) continue;
        const std::vector<glm::mat4> m = poseToModel(rig, pose);
        const glm::vec3 d = glm::vec3(m[static_cast<size_t>(toe)][3]) - glm::vec3(m[static_cast<size_t>(foot)][3]);
        glm::vec3 flatD = d - up * glm::dot(d, up);
        if (glm::length(d) < 1e-4f) continue;
        if (glm::length(flatD) < 0.2f * glm::length(d)) {
            // Straight down (a kneeling shin along the floor): the toes point on the way the shin goes, the top of the foot to the floor.
            const glm::vec3 shin = glm::vec3(m[static_cast<size_t>(foot)][3]) - glm::vec3(m[static_cast<size_t>(parent)][3]);
            flatD = shin - up * glm::dot(shin, up);
            if (glm::length(flatD) < 1e-4f) continue;
        }
        const glm::vec3 from = glm::normalize(d), to = glm::normalize(flatD);
        glm::vec3 axis = glm::cross(from, to);
        // Pointing the toes away from the knee (plantar flexion) goes to 45 degrees; toward the shin (dorsiflexion) only 15.
        const glm::vec3 shinDir = glm::vec3(m[static_cast<size_t>(foot)][3]) - glm::vec3(m[static_cast<size_t>(parent)][3]);
        const bool toward = glm::dot(axis, glm::cross(from, shinDir)) < 0.0f;
        const float angle = std::min(std::acos(std::clamp(glm::dot(from, to), -1.0f, 1.0f)), glm::radians(toward ? 15.0f : 45.0f));
        if (glm::length(axis) < 1e-5f || angle < 1e-3f) continue;
        axis = glm::normalize(axis);
        const glm::mat3 pm(m[static_cast<size_t>(parent)]);
        const glm::quat parentRot = glm::normalize(glm::quat_cast(glm::mat3(glm::normalize(pm[0]), glm::normalize(pm[1]), glm::normalize(pm[2]))));
        // The turn in model space, carried into the foot's parent's frame (its local rotation is parent-relative).
        const glm::quat turn = glm::inverse(parentRot) * glm::angleAxis(angle, axis) * parentRot;
        pose[static_cast<size_t>(foot)].r = glm::normalize(turn * pose[static_cast<size_t>(foot)].r);
    }
}
} // namespace

void ScriptRagdoll::skin(Body& b, ModelModule& models, const std::vector<glm::mat4>& bodies, const std::vector<glm::mat4>& animModel) {
    const glm::mat4 root = rootMatrix(b);
    const std::vector<glm::mat4> rag = poseFromRagdoll(*b.rig, b.binding, bodies, glm::inverse(root));
    Pose pose = poseFromModel(*b.rig, rag);
    if (animModel.size() == rag.size()) {
        const Pose anim = poseFromModel(*b.rig, animModel);
        // Bones no body carries (fingers, toes, a ponytail) as the clip has them, not frozen.
        for (size_t i = 0; i < pose.size() && i < b.binding.bodyOfBone.size(); ++i)
            if (b.binding.bodyOfBone[i] < 0 && b.rig->bones[i].parent >= 0) pose[i] = anim[i];
        const PoweredRagdoll::State st = b.powered.state();
        if (st == PoweredRagdoll::State::Limp || st == PoweredRagdoll::State::Rising) {
            // Muscle tone in the hands: limp fingers rest curled, never splayed straight.
            const float curl = b.powered.settings().fingerCurl * (st == PoweredRagdoll::State::Rising ? 1.0f - b.powered.rise() : 1.0f);
            for (const HandRig& h : b.hands) wrapFingers(*b.rig, pose, h, GripSurface{}, curl, 0.6f);
            settleFeet(*b.rig, pose, b.legEnd, glm::normalize(glm::mat3(glm::inverse(root)) * glm::vec3(0, 1, 0)));
        }
        if (st == PoweredRagdoll::State::Settling) {
            Pose blended;
            blendPoses(pose, anim, b.powered.skinBlend(), blended);
            pose = std::move(blended);
        }
    }
    models.setTransform(b.instance, root);
    models.setBoneWorldOverride(b.instance, poseToModel(*b.rig, pose));
}

HitReaction ScriptRagdoll::hitBody(Body& b, const glm::vec3& point, const glm::vec3& push, float brace, bool fall, const glm::vec3* from,
                                   const glm::vec3& guard, float wall, ModelModule& models, IRagdollPhysics& physics, int* part) {
    if (!b.handle && !start(b, models, physics)) return HitReaction::None;
    std::vector<glm::mat4> bodies;
    physics.ragdollBodyTransforms(b.handle, bodies);
    const RagdollDesc& desc = b.powered.desc();
    int nearest = 0;
    float best = 1e9f;
    for (size_t i = 0; i < bodies.size() && i < desc.bodies.size(); ++i) {
        const float d = distanceToBody(bodies[i], desc.bodies[i].halfExtents, point);
        if (d < best) {
            best = d;
            nearest = static_cast<int>(i);
        }
    }
    if (part) *part = nearest;
    const glm::vec3 toward = from ? *from - b.powered.root() : glm::vec3(0.0f);
    if (wall >= 0.0f) b.powered.setWallQuery([wall](const glm::vec3&, const glm::vec3&) { return wall; });
    else b.powered.setWallQuery(nullptr);
    const HitReaction r = b.powered.hit(nearest, push, brace, fall, toward, guard);
    const std::vector<glm::vec3>& pushes = b.powered.pushes();
    for (size_t i = 0; i < pushes.size(); ++i)
        if (glm::length(pushes[i]) > 1e-4f) physics.pushRagdollBody(b.handle, static_cast<int>(i), pushes[i]);
    if (r == HitReaction::Fall) ++b.falls;
    return r;
}

void ScriptRagdoll::bumpBodies(float dt, ModelModule& models, IRagdollPhysics& physics) {
    // The bodies as the check sees them: a ragdoll's parts (now and a frame ago), else a standing capsule at its feet.
    auto shapeOf = [&](const Body& b) {
        BumpBody s;
        const glm::mat4 at = models.transform(b.instance);
        s.feet = glm::vec3(at[3]);
        if (b.rig) {
            const float tall = (b.rig->boundsMax.y - b.rig->boundsMin.y) * glm::length(glm::vec3(at[1]));
            if (tall > 0.3f && tall < 6.0f) s.height = tall;
        }
        if (b.handle && !b.partsNow.empty()) {
            s.parts = b.partsNow;
            s.before = b.partsBefore;
            for (const RagdollBody& rb : b.powered.desc().bodies) s.halfExtents.push_back(rb.halfExtents);
        }
        return s;
    };
    for (auto& [moverId, mover] : m_bodies) {
        if (!mover.bumps || !mover.handle || mover.partsNow.empty() || mover.partsBefore.size() != mover.partsNow.size()) continue;
        const BumpBody moving = shapeOf(mover);
        const glm::vec3 moverAt = mover.powered.root();
        for (auto& [struckId, struck] : m_bodies) {
            if (struckId == moverId || !struck.bumps || struck.bumpWait > 0.0f) continue;
            if (!models.model(models.instanceModel(struck.instance))) continue;
            const BumpBody other = shapeOf(struck);
            const glm::vec3 gap = other.feet - moverAt;
            if (glm::dot(glm::vec2(gap.x, gap.z), glm::vec2(gap.x, gap.z)) > 9.0f) continue; // more than 3 m apart: no part reaches
            const std::optional<RagdollBump> bump = findBump(moving, other, dt, m_bumpRules);
            if (!bump) continue;
            int part = -1;
            const HitReaction r = hitBody(struck, bump->point, bump->push, 0.0f, false, &moverAt, glm::vec3(0.0f), -1.0f, models, physics, &part);
            struck.bumpWait = 0.35f; // one bump a blow, not one a frame while they touch
            // 176 round 2 (Windows fe29952fc: the falling body's head sank into the other's back for about 2 frames): what the
            // struck body gets, the mover loses (the two weigh about the same), on every part, so it stops closing in
            // instead of passing through a body that is only a capsule to the check.
            for (size_t i = 0; i < mover.partsNow.size(); ++i) physics.pushRagdollBody(mover.handle, static_cast<int>(i), -bump->push);
            if (r == HitReaction::None) continue;
            const std::string partName = part >= 0 && size_t(part) < struck.powered.desc().bodies.size() ? struck.powered.desc().bodies[size_t(part)].name : std::string();
            if (std::getenv("KHY_RAGDOLL_BUMPS"))
                log::get("Scripts")->info("ragdoll: {} ran into {} at {:.1f} m/s: {} on its {}", mover.instance, struck.instance, bump->closing, toString(r), partName);
            if (m_vm) {
                const uint32_t a = struck.instance, by = mover.instance;
                const float speed = glm::length(bump->push);
                m_vm->callHookWith("RagdollBump", [a, by, r, speed, partName](lua_State* L) {
                    lua_pushinteger(L, static_cast<lua_Integer>(a));
                    lua_pushinteger(L, static_cast<lua_Integer>(by));
                    lua_createtable(L, 0, 3);
                    lua_pushstring(L, toString(r));
                    lua_setfield(L, -2, "reaction");
                    lua_pushstring(L, partName.c_str());
                    lua_setfield(L, -2, "part");
                    lua_pushnumber(L, static_cast<lua_Number>(speed));
                    lua_setfield(L, -2, "push");
                    return 3;
                });
            }
        }
    }
    for (auto& [id, b] : m_bodies) {
        b.partsBefore = b.partsNow;
        b.bumpWait = std::max(0.0f, b.bumpWait - dt);
    }
}

void ScriptRagdoll::update(float dt) {
    if (m_bodies.empty() || !(dt > 0.0f)) return;
    ModelModule* models = m_models ? m_models() : nullptr;
    IRagdollPhysics* physics = m_physics ? m_physics() : nullptr;
    if (!models || !physics) return;
    dt = std::min(dt, 0.1f);
    for (auto& [id, b] : m_bodies) {
        b.partsNow.clear(); // filled below while it is a ragdoll (the bumps' check)
        if (!b.handle) continue;
        if (!models->model(models->instanceModel(b.instance))) {
            stop(b, *models, physics);
            continue;
        }
        std::vector<glm::mat4> bodies;
        if (!physics->ragdollBodyTransforms(b.handle, bodies)) {
            b.handle = 0;
            models->setBoneWorldOverride(b.instance, {});
            continue;
        }
        const PoweredRagdoll::State before = b.powered.state();
        std::vector<glm::mat4> animModel;
        const std::vector<glm::mat4> targets = animTargets(b, *models, &animModel);
        b.powered.update(dt, bodies, targets);
        const PoweredRagdoll::State now = b.powered.state();
        if (now != before) {
            if (now == PoweredRagdoll::State::Limp) ++b.falls;
            if (now == PoweredRagdoll::State::Rising) ++b.rises;
            // The root moved under the body (it got up where it lies): aim from there.
            if (now == PoweredRagdoll::State::Rising) b.powered.update(1e-4f, bodies, animTargets(b, *models, &animModel));
        }
        if (!b.powered.physical()) {
            // Back to the clip: the body stands where the ragdoll left it.
            models->setTransform(b.instance, rootMatrix(b));
            stop(b, *models, physics);
            continue;
        }
        physics->driveRagdoll(b.handle, b.powered.drive());
        b.partsNow = bodies;
        if (std::getenv("KHY_RISE_TRACE") && b.powered.state() == PoweredRagdoll::State::Rising) {
            const RagdollDrive dd = b.powered.drive();
            const size_t pi = static_cast<size_t>(b.powered.pelvisIndex());
            std::fprintf(stderr, "[rise] t=%.3f pelvisY=%.3f targetY=%.3f assist=%.2f str0=%.2f\n", double(b.powered.stateTime()), double(bodies[pi][3].y), double(dd.targets[pi][3].y), double(dd.assist), dd.jointStrength.empty() ? double(0.f) : double(dd.jointStrength[0]));
        }
        skin(b, *models, bodies, animModel);
    }
    bumpBodies(dt, *models, *physics);
}

void ScriptRagdoll::bind(ScriptVM& vm, std::function<ModelModule*()> models, std::function<IRagdollPhysics*()> physics) {
    m_vm = &vm;
    m_models = std::move(models);
    m_physics = std::move(physics);

    // ragdoll.add(body, {mass = 75, tuning = "humanoid"}) -> true, or nil and why
    vm.registerFunction("ragdoll", "add", [this](lua_State* L) {
        const auto id = static_cast<uint32_t>(luaL_checkinteger(L, 1));
        ModelModule* mm = m_models ? m_models() : nullptr;
        if (!mm) return luaL_error(L, "ragdoll.add: no model module in this game");
        const ModelData* rig = mm->model(mm->instanceModel(id));
        if (!rig) return luaL_error(L, "ragdoll.add: %d is not a model instance", static_cast<int>(id));
        float mass = 75.0f;
        std::string tname = "humanoid";
        if (lua_istable(L, 2)) {
            mass = ScriptVM::fieldNumber(L, 2, "mass", mass);
            tname = ScriptVM::fieldString(L, 2, "tuning", tname);
        }
        const bool bumps = !lua_istable(L, 2) || ScriptVM::fieldBool(L, 2, "bump", true);
        if (!(mass >= 5.0f && mass <= 1000.0f)) return luaL_error(L, "ragdoll.add: mass must be 5 to 1000 kg");
        if (rig->bones.empty() || findRagdollBone(*rig, "Pelvis") < 0) {
            lua_pushnil(L);
            lua_pushstring(L, "the model has no humanoid skeleton (Pelvis, spine, thighs...)");
            return 2;
        }
        Body b;
        b.instance = id;
        b.source = m_vm ? m_vm->currentSourceCopy() : std::string();
        b.rig = rig;
        b.mass = mass;
        b.bumps = bumps;
        std::string why;
        b.tuningName = tname;
        if (const RagdollTuning* t = tuning(tname, &why)) b.tuning = *t;
        else if (lua_istable(L, 2) && !ScriptVM::fieldString(L, 2, "tuning", "").empty()) log::get("Scripts")->warn("ragdoll.add: {} (the defaults are used)", why);
        b.hands[0] = makeHandRig(*rig, true);
        b.hands[1] = makeHandRig(*rig, false);
        const char* ends[2][3] = { { "Thigh_L", "calf_l", "Foot_L" }, { "Thigh_R", "calf_r", "Foot_R" } };
        for (int l = 0; l < 2; ++l) {
            b.legUpper[l] = findRagdollBone(*rig, ends[l][0]);
            b.legLower[l] = findRagdollBone(*rig, ends[l][1]);
            b.legEnd[l] = findRagdollBone(*rig, ends[l][2]);
            if (b.legLower[l] < 0 || b.legEnd[l] < 0) b.legUpper[l] = -1;
        }
        const glm::vec3 f = modelForward(*rig);
        b.modelFront = glm::length(glm::vec2(f.x, f.z)) > 1e-4f ? glm::normalize(glm::vec3(f.x, 0.0f, f.z)) : glm::vec3(0.0f, 0.0f, 1.0f);
        if (auto it = m_bodies.find(id); it != m_bodies.end()) stop(it->second, *mm, m_physics ? m_physics() : nullptr);
        m_bodies[id] = std::move(b);
        lua_pushboolean(L, 1);
        return 1;
    });

    // ragdoll.remove(body): back to its clip, no ragdoll any more
    vm.registerFunction("ragdoll", "remove", [this](lua_State* L) {
        const auto id = static_cast<uint32_t>(luaL_checkinteger(L, 1));
        auto it = m_bodies.find(id);
        if (it == m_bodies.end()) return 0;
        if (ModelModule* mm = m_models ? m_models() : nullptr) stop(it->second, *mm, m_physics ? m_physics() : nullptr);
        m_bodies.erase(it);
        return 0;
    });

    // ragdoll.hit(body, point, push [, {brace = 0..1, fall = false, from = pos, guard = dir, wall = metres}]) -> {reaction, part, push, wall, damage}
    // `guard`: the way the shield or guard faces (a blow from its side meets it, one from behind it does not); `wall`: how far a wall is behind the
    // body along the push (a ray from the game), so it stops short, takes the rest as stagger and damage, and falls when it is hard.
    vm.registerFunction("ragdoll", "hit", [this](lua_State* L) {
        Body* b = body(L, 1, "ragdoll.hit");
        const glm::vec3 point = ScriptVM::toVec3(L, 2);
        const glm::vec3 push = ScriptVM::toVec3(L, 3);
        float brace = 0.0f;
        bool fall = false;
        glm::vec3 from(0.0f);
        glm::vec3 guard(0.0f);
        float wall = -1.0f;
        bool haveFrom = false;
        if (lua_istable(L, 4)) {
            lua_getfield(L, 4, "guard");
            if (!lua_isnil(L, -1)) guard = ScriptVM::fieldVec3(L, 4, "guard", guard);
            lua_pop(L, 1);
            wall = static_cast<float>(ScriptVM::fieldNumber(L, 4, "wall", -1.0));
            brace = std::clamp(ScriptVM::fieldNumber(L, 4, "brace", 0.0f), 0.0f, 1.0f);
            fall = ScriptVM::fieldBool(L, 4, "fall", false);
            lua_getfield(L, 4, "from");
            haveFrom = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (haveFrom) from = ScriptVM::fieldVec3(L, 4, "from", from);
        }
        if (!finite3(point) || !finite3(push) || !finite3(from)) return luaL_error(L, "ragdoll.hit: point, push and from must be numbers");
        const float speed = glm::length(push);
        if (speed > 40.0f) return luaL_error(L, "ragdoll.hit: a push of %f m/s is more than 40", static_cast<double>(speed));
        ModelModule* mm = m_models ? m_models() : nullptr;
        IRagdollPhysics* physicsHere = m_physics ? m_physics() : nullptr;
        lua_createtable(L, 0, 4);
        if (!mm || !physicsHere) {
            lua_pushstring(L, "none");
            lua_setfield(L, -2, "reaction");
            lua_pushstring(L, "no ragdoll physics in this game (RigidBodyModule)");
            lua_setfield(L, -2, "why");
            return 1;
        }
        int nearest = 0;
        const HitReaction r = hitBody(*b, point, push, brace, fall, haveFrom ? &from : nullptr, guard, wall, *mm, *physicsHere, &nearest);
        if (!b->handle) {
            lua_pushstring(L, "none");
            lua_setfield(L, -2, "reaction");
            return 1;
        }
        const RagdollDesc& desc = b->powered.desc();
        lua_pushstring(L, toString(r));
        lua_setfield(L, -2, "reaction");
        lua_pushstring(L, nearest < static_cast<int>(desc.bodies.size()) ? desc.bodies[static_cast<size_t>(nearest)].name.c_str() : "");
        lua_setfield(L, -2, "part");
        lua_pushnumber(L, static_cast<lua_Number>(speed));
        lua_setfield(L, -2, "push");
        lua_pushnumber(L, static_cast<lua_Number>(b->powered.wallImpact()));
        lua_setfield(L, -2, "wall");
        lua_pushnumber(L, static_cast<lua_Number>(b->powered.wallDamage()));
        lua_setfield(L, -2, "damage");
        return 1;
    });

    // ragdoll.limp(body): loose now (a death, a fall from a height); it gets up by itself after
    vm.registerFunction("ragdoll", "limp", [this](lua_State* L) {
        Body* b = body(L, 1, "ragdoll.limp");
        ModelModule* mm = m_models ? m_models() : nullptr;
        IRagdollPhysics* physicsHere = m_physics ? m_physics() : nullptr;
        if (!mm || !physicsHere) return 0;
        if (!b->handle && !start(*b, *mm, *physicsHere)) return 0;
        b->powered.goLimp();
        ++b->falls;
        return 0;
    });

    // ragdoll.info(body) -> {state, physical, feet, facing, balance, rise, faceUp, falls, rises, steps, stepping, fallCause, tilt, pelvis}
    vm.registerFunction("ragdoll", "info", [this](lua_State* L) {
        Body* b = body(L, 1, "ragdoll.info");
        const bool on = b->handle != 0 && b->powered.physical();
        lua_createtable(L, 0, 14);
        lua_pushstring(L, on ? stateText(b->powered.state()) : "animated");
        lua_setfield(L, -2, "state");
        lua_pushboolean(L, on);
        lua_setfield(L, -2, "physical");
        ScriptVM::pushVec3(L, b->powered.root());
        lua_setfield(L, -2, "feet");
        ScriptVM::pushVec3(L, b->powered.facing());
        lua_setfield(L, -2, "facing");
        lua_pushnumber(L, static_cast<lua_Number>(on ? b->powered.balance() : 1.0f));
        lua_setfield(L, -2, "balance");
        lua_pushnumber(L, static_cast<lua_Number>(on ? b->powered.rise() : 1.0f));
        lua_setfield(L, -2, "rise");
        lua_pushboolean(L, b->powered.faceUp());
        lua_setfield(L, -2, "faceUp");
        lua_pushinteger(L, b->falls);
        lua_setfield(L, -2, "falls");
        lua_pushinteger(L, b->rises);
        lua_setfield(L, -2, "rises");
        lua_pushinteger(L, on ? b->powered.stepsTaken() : 0);
        lua_setfield(L, -2, "steps");
        lua_pushboolean(L, on && b->powered.steppingLeg() >= 0);
        lua_setfield(L, -2, "stepping");
        // Task 196b: why it last fell (none, hit, knocked down, leaned too far, legs gave, lost its
        // balance, went limp) and how far its torso leans from the clip's now (degrees).
        lua_pushstring(L, toString(b->powered.fallCause()));
        lua_setfield(L, -2, "fallCause");
        lua_pushnumber(L, static_cast<lua_Number>(on ? b->powered.tilt() : 0.0f));
        lua_setfield(L, -2, "tilt");
        // Where the pelvis is now (world), while physical: how high and far a thrown body flies (CB 2026-11-26).
        if (IRagdollPhysics* physicsHere = m_physics ? m_physics() : nullptr; physicsHere && on && b->powered.pelvisIndex() >= 0) {
            std::vector<glm::mat4> parts;
            if (physicsHere->ragdollBodyTransforms(b->handle, parts) && static_cast<size_t>(b->powered.pelvisIndex()) < parts.size()) {
                ScriptVM::pushVec3(L, glm::vec3(parts[static_cast<size_t>(b->powered.pelvisIndex())][3]));
                lua_setfield(L, -2, "pelvis");
            }
        }
        return 1;
    });

    // ragdoll.joints(body) -> {{name, hinge, rest, tone, stiffness, min, max, swing, side, twist}}: what the
    // next fall uses (the editor's Ragdoll panel shows the same from the file)
    vm.registerFunction("ragdoll", "joints", [this](lua_State* L) {
        Body* b = body(L, 1, "ragdoll.joints");
        const RagdollDesc desc = descOf(*b);
        const RagdollTuning t = ragdollTuningOf(desc, b->tuning.settings);
        lua_createtable(L, static_cast<int>(desc.joints.size()), 0);
        int i = 0;
        for (const RagdollJoint& j : desc.joints) {
            const RagdollJointTuning& v = t.joints.at(j.name);
            lua_createtable(L, 0, 10);
            lua_pushstring(L, j.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushboolean(L, j.hinge);
            lua_setfield(L, -2, "hinge");
            auto put = [&](const char* k, float x) { lua_pushnumber(L, static_cast<lua_Number>(x)); lua_setfield(L, -2, k); };
            put("tone", v.tone);
            put("stiffness", v.stiffness);
            if (j.hinge) {
                put("rest", v.rest);
                put("min", v.bendMin);
                put("max", v.bendMax);
            } else {
                put("swing", v.swing);
                put("side", v.side);
                put("twist", v.twist);
            }
            lua_rawseti(L, -2, ++i);
        }
        return 1;
    });

    // ragdoll.setJoint(body, name, {rest, tone, stiffness, min, max, swing, side, twist}): from the next fall on
    // (tone, stiffness and rest at once)
    vm.registerFunction("ragdoll", "setJoint", [this](lua_State* L) {
        Body* b = body(L, 1, "ragdoll.setJoint");
        const std::string name = luaL_checkstring(L, 2);
        luaL_checktype(L, 3, LUA_TTABLE);
        RagdollJointTuning& v = b->tuning.joints[name];
        v.rest = ScriptVM::fieldNumber(L, 3, "rest", v.rest);
        v.tone = ScriptVM::fieldNumber(L, 3, "tone", v.tone);
        v.stiffness = ScriptVM::fieldNumber(L, 3, "stiffness", v.stiffness);
        v.bendMin = ScriptVM::fieldNumber(L, 3, "min", v.bendMin);
        v.bendMax = ScriptVM::fieldNumber(L, 3, "max", v.bendMax);
        v.swing = ScriptVM::fieldNumber(L, 3, "swing", v.swing);
        v.side = ScriptVM::fieldNumber(L, 3, "side", v.side);
        v.twist = ScriptVM::fieldNumber(L, 3, "twist", v.twist);
        retune(b->instance);
        return 0;
    });
}

} // namespace khy
