#pragma once
// Credit: original (no outside source): the Lua binding of khy::PoweredRagdoll (its credits are in khy/PoweredRagdoll.h) and of the
// ragdoll physics interface; plain glue, no technique of its own.
// ScriptRagdoll: powered ragdolls for Lua, ragdoll.* (task 196, khy/PoweredRagdoll.h).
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
#include "khy/Equipment.h"
#include "khy/PoweredRagdoll.h"
#include "khy/Ragdoll.h"
#include "khy/RagdollBumps.h"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

struct lua_State;

namespace khy {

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
[[nodiscard]] bool parseRagdollTuning(const nlohmann::json& j, RagdollTuning& out, std::string* error = nullptr);
// Writes a tuning as the file's JSON.
void ragdollTuningToJson(const RagdollTuning& t, nlohmann::json& out);
// Reads a tuning file (JSON or YAML).
[[nodiscard]] bool loadRagdollTuning(const std::filesystem::path& file, RagdollTuning& out, std::string* error = nullptr);
// Writes a tuning file.
[[nodiscard]] bool saveRagdollTuning(const std::filesystem::path& file, const RagdollTuning& t, std::string* error = nullptr);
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
    // Drops the bodies a script (`source`) added, ending their ragdolls.
    void release(const std::string& source);
    // How many bodies scripts have added.
    size_t count() const { return m_bodies.size(); }

    // For the editor's Ragdoll panel (EditorRagdollUi.cpp): the bodies, their tuning (changed in
    // place; retune() puts the muscles on a physical body at once, the limits with its next ragdoll)
    // and saving it as the game's file (<game>/ragdoll/<name>.ragdoll.json, read first from then on).
    std::vector<uint32_t> instances() const;
    // A body's tuning, changed in place; null for an unknown instance.
    RagdollTuning* bodyTuning(uint32_t instance);
    // The tuning file name a body uses ("humanoid" by default; "" for an unknown instance).
    std::string tuningName(uint32_t instance) const;
    // The body's state as text ("animated" while it has no ragdoll; "" for an unknown instance).
    std::string stateName(uint32_t instance) const;
    // The joints as the next fall builds them (the built ragdoll's while physical).
    RagdollDesc joints(uint32_t instance);
    // Puts the edited tuning's muscles and hit rules on a physical body at once; the limits wait for its next ragdoll.
    void retune(uint32_t instance);
    // Writes the body's tuning to the first folder (the game's); every body using that name takes it.
    [[nodiscard]] bool saveTuning(uint32_t instance, std::filesystem::path* written, std::string* error);
    // The editor's tests (task 196b): knock the body down (limp now, it gets up by itself) or hit
    // its chest from the front with `push` m/s (the hit rules decide: flinch, stagger or fall).
    // False when the game has no ragdoll physics or the body no humanoid skeleton.
    bool knockDown(uint32_t instance);
    // See knockDown().
    bool testHit(uint32_t instance, float push);

private:
    // One body a script added: its model, rig, mass, tuning, the powered ragdoll and its leg chains.
    struct Body {
        uint32_t instance = 0;
        std::string source;
        const ModelData* rig = nullptr;
        float mass = 75.0f;
        // Its tuning (from the named file, then ragdoll.setJoint).
        RagdollTuning tuning;
        PoweredRagdoll powered;
        RagdollSkinBinding binding;
        uint32_t handle = 0;
        HandRig hands[2];
        int legUpper[2] = { -1, -1 }, legLower[2] = { -1, -1 }, legEnd[2] = { -1, -1 };
        glm::vec3 modelFront{0.0f, 0.0f, 1.0f};
        // The tuning file it uses.
        std::string tuningName = "humanoid";
        int falls = 0, steps = 0, rises = 0;
        // Task 176, bodies react to each other: its ragdoll's parts this frame and the one before (world), how long until
        // a bump can land on it again, and whether it takes part (ragdoll.add {bump = false}: never).
        std::vector<glm::mat4> partsNow, partsBefore;
        float bumpWait = 0.0f;
        bool bumps = true;
    };
    // The body for the Lua argument at `index`; a Lua error naming `fn` when it has none.
    Body* body(lua_State* L, int index, const char* fn);
    // Builds the humanoid ragdoll from the model's pose now, tuned, in the physics; false when the rig lacks a bone.
    [[nodiscard]] bool start(Body& b, ModelModule& models, IRagdollPhysics& physics);
    // A hit on `b` at world `point` with `push` m/s (ragdoll.hit's rules: its nearest part, the reaction, the pushes into its
    // bodies); starts its ragdoll if it has none. `from`: where the blow came from (null: unknown). None when it can't
    // have a ragdoll. `part`: the struck part's index.
    HitReaction hitBody(Body& b, const glm::vec3& point, const glm::vec3& push, float brace, bool fall, const glm::vec3* from, const glm::vec3& guard,
                        float wall, ModelModule& models, IRagdollPhysics& physics, int* part);
    // Task 176: the moving ragdolls' parts that run into another body pass the blow on (khy/RagdollBumps.h; the
    // RagdollBump hook says so).
    void bumpBodies(float dt, ModelModule& models, IRagdollPhysics& physics);
    // Destroys the physics ragdoll and gives the bones back to the animation.
    void stop(Body& b, ModelModule& models, IRagdollPhysics* physics);
    // Where the ragdoll's root is, turned to its facing, at the instance's own scale.
    glm::mat4 rootMatrix(const Body& b) const;
    // The clip's bone targets for the muscles (the feet moved to the stepping's targets while reacting).
    std::vector<glm::mat4> animTargets(Body& b, ModelModule& models, std::vector<glm::mat4>* animModel);
    // Poses the model from the ragdoll's bodies; bones no body carries keep the clip's pose.
    void skin(Body& b, ModelModule& models, const std::vector<glm::mat4>& bodies, const std::vector<glm::mat4>& animModel);
    // A tuning by name: loaded once from the first folder that has it; null (with the reason) when none does.
    const RagdollTuning* tuning(const std::string& name, std::string* error);
    // The joints the body has (the built ragdoll's while physical, else built from the pose and tuning now).
    RagdollDesc descOf(Body& b);

    std::map<uint32_t, Body> m_bodies;
    std::map<std::string, RagdollTuning> m_tunings;
    std::vector<std::filesystem::path> m_folders;
    std::function<ModelModule*()> m_models;
    std::function<IRagdollPhysics*()> m_physics;
    ScriptVM* m_vm = nullptr;
    BumpRules m_bumpRules; // task 176: when a body running into another passes the blow on
};

} // namespace khy
