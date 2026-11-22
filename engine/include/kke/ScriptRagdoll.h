#pragma once
// ScriptRagdoll: powered ragdolls for Lua, ragdoll.* (task 196, kke/PoweredRagdoll.h).
//
//   ragdoll.add(body, {mass = 95, tuning = "humanoid"})   -- a model instance (a skinned person)
//   local r = ragdoll.hit(body, e.point, e.push, {brace = 1, fall = false, from = attackerPos})
//   -- r.reaction: "flinch" (the part gives), "stagger" (the legs step), "fall" (loose), "braced"
//   local s = ragdoll.info(body)  -- {state, physical, feet, facing, balance, rise, faceUp, steps}
//   if s.physical then foePos = s.feet end -- the body's root is the ragdoll's while it is physical
//
// The physics is whichever module offers IRagdollPhysics (RigidBodyModule: Jolt, with joint
// motors). Every frame (after Think) each physical body is driven toward its clip (the muscles),
// stepped, laid limp with muscle tone or got up, and skinned from the bodies. Joint tuning (rest
// bend, tone, stiffness, limits) comes from assets/ragdoll/<name>.ragdoll.json (the editor's
// Ragdoll panel writes it) and ragdoll.setJoint. docs/COMBAT.md "Hit reactions".
#include "kke/Equipment.h"
#include "kke/PoweredRagdoll.h"
#include "kke/Ragdoll.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct lua_State;

namespace kke {

class ScriptVM;
class ModelModule;
class IRagdollPhysics;
struct ModelData;

// One joint's tuning as a person reads it (degrees from straight / the cone's middle), the
// file's "joints" entries. Negative = keep the builder's value.
struct RagdollJointTuning {
    float rest = -1.0f;      // hinge: degrees bent at rest
    float tone = -1.0f;      // 0..1 muscle left when limp
    float stiffness = -1.0f; // x the drive's frequency
    float bendMin = -999.0f; // hinge: degrees past straight it may go (negative = hyperextension)
    float bendMax = -1.0f;   // hinge: degrees it may bend
    float swing = -1.0f, side = -1.0f, twist = -1.0f; // ball: half angles
};
// How a ragdoll is tuned: its settings and the joint strengths.
struct RagdollTuning {
    PoweredRagdollSettings settings;
    // By joint name; "knee" applies to knee_l and knee_r unless they have their own.
    std::map<std::string, RagdollJointTuning> joints;
};
// Reads / writes a tuning file (JSON or YAML, assets/ragdoll/*.ragdoll.json).
bool parseRagdollTuning(const nlohmann::json& j, RagdollTuning& out, std::string* error = nullptr);
void ragdollTuningToJson(const RagdollTuning& t, nlohmann::json& out);
bool loadRagdollTuning(const std::filesystem::path& file, RagdollTuning& out, std::string* error = nullptr);
bool saveRagdollTuning(const std::filesystem::path& file, const RagdollTuning& t, std::string* error = nullptr);
// The tuning laid onto a built ragdoll (hinge ranges relative to each joint's straight).
void applyRagdollTuning(RagdollDesc& desc, const RagdollTuning& t);
// What a desc has now, as tuning (every joint, for the editor's table).
RagdollTuning ragdollTuningOf(const RagdollDesc& desc, const PoweredRagdollSettings& settings);

// Powered ragdolls for Lua (ragdoll.*).
class ScriptRagdoll {
public:
    ScriptRagdoll();
    ~ScriptRagdoll();
    ScriptRagdoll(const ScriptRagdoll&) = delete;
    ScriptRagdoll& operator=(const ScriptRagdoll&) = delete;

    // Adds the ragdoll.* functions to a script.
    void bind(ScriptVM& vm, std::function<ModelModule*()> models, std::function<IRagdollPhysics*()> physics);
    // Folders tuning files are read from, first match wins.
    void setFolders(std::vector<std::filesystem::path> folders);
    // Every frame after the scripts' Think.
    void update(float dt);
    void release(const std::string& source);
    size_t count() const { return m_bodies.size(); }

    // For the editor's Ragdoll panel (EditorRagdollUi.cpp): the bodies, their tuning (changed in
    // place; retune() puts the muscles on a physical body at once, the limits with its next ragdoll)
    // and saving it as the game's file (<game>/ragdoll/<name>.ragdoll.json, read first from then on).
    std::vector<uint32_t> instances() const;
    RagdollTuning* bodyTuning(uint32_t instance);
    std::string tuningName(uint32_t instance) const;
    std::string stateName(uint32_t instance) const;
    // The joints as the next fall builds them (the built ragdoll's while physical).
    RagdollDesc joints(uint32_t instance);
    void retune(uint32_t instance);
    // Writes the body's tuning to the first folder (the game's); every body using that name takes it.
    bool saveTuning(uint32_t instance, std::filesystem::path* written, std::string* error);
    // The editor's tests (task 196b): knock the body down (limp now, it gets up by itself) or hit
    // its chest from the front with `push` m/s (the hit rules decide: flinch, stagger or fall).
    // False when the game has no ragdoll physics or the body no humanoid skeleton.
    bool knockDown(uint32_t instance);
    bool testHit(uint32_t instance, float push);

private:
    struct Body {
        uint32_t instance = 0;
        std::string source;
        const ModelData* rig = nullptr;
        float mass = 75.0f;
        RagdollTuning tuning;
        PoweredRagdoll powered;
        RagdollSkinBinding binding;
        uint32_t handle = 0;
        HandRig hands[2];
        int legUpper[2] = { -1, -1 }, legLower[2] = { -1, -1 }, legEnd[2] = { -1, -1 };
        glm::vec3 modelFront{0.0f, 0.0f, 1.0f};
        std::string tuningName = "humanoid";
        int falls = 0, steps = 0, rises = 0;
    };
    Body* body(lua_State* L, int index, const char* fn);
    bool start(Body& b, ModelModule& models, IRagdollPhysics& physics);
    void stop(Body& b, ModelModule& models, IRagdollPhysics* physics);
    glm::mat4 rootMatrix(const Body& b) const;
    std::vector<glm::mat4> animTargets(Body& b, ModelModule& models, std::vector<glm::mat4>* animModel);
    void skin(Body& b, ModelModule& models, const std::vector<glm::mat4>& bodies, const std::vector<glm::mat4>& animModel);
    const RagdollTuning* tuning(const std::string& name, std::string* error);
    RagdollDesc descOf(Body& b);

    std::map<uint32_t, Body> m_bodies;
    std::map<std::string, RagdollTuning> m_tunings;
    std::vector<std::filesystem::path> m_folders;
    std::function<ModelModule*()> m_models;
    std::function<IRagdollPhysics*()> m_physics;
    ScriptVM* m_vm = nullptr;
};

} // namespace kke
