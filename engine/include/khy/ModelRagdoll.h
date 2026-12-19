#pragma once
// A model instance gone limp, and pulled along by one of its bodies (row 30): a kill with no death clip falls as a
// ragdoll, and a hunter drags it home by the neck, the rest of it following through its joints.
//
//   khy::ModelRagdoll body;
//   body.start(models, *physics, instance, 60.0f);              // quadruped bones if it has them, else a person's
//   every frame: body.pull("neck", hunterMouth); body.update(dt); // or body.letGo() to leave it lying
//   body.stop();                                                 // the skeleton is the model's own again
//
// The bodies are built from the instance's pose right now (khy/Ragdoll.h: buildQuadrupedRagdoll, else
// buildHumanoidRagdoll), its skeleton follows them every update (ModelModule::setBoneWorldOverride), and a pull is a
// velocity change on that body each update (IRagdollPhysics::pushRagdollBody; the others get a share): towards the target, no faster than
// maxSpeed, its own speed taken from how it moved since the last update. The same code the sandbox's animals tumble
// with (games/sandbox), in one place for any game.
#include "khy/Ragdoll.h"
#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <string>
#include <utility>
#include <vector>

namespace khy {

class IRagdollPhysics;

// How hard a pull is.
struct RagdollPull {
    float response = 0.25f; // s: it wants to close the gap this fast (the rope's give)
    float gain = 12.0f;     // per s: how much of the wanted change of speed it gets a second (1/gain s to catch up)
    float maxSpeed = 4.0f;  // m/s at most towards the target
    float others = 0.4f;    // every other body gets this much of the same change (0: the joints alone bring a heavy body along)
};
// The velocity change that pulls a body at `pos`, moving at `velocity`, towards `target` over `dt` seconds.
glm::vec3 ragdollPullChange(const glm::vec3& pos, const glm::vec3& velocity, const glm::vec3& target, float dt, const RagdollPull& pull = {});

// A skinned model's bones as linked bodies: goes limp in its pose (a kill) and can be pulled along (dragged).
class ModelRagdoll {
public:
    // Which skeleton to build: a four-legged animal, a person, or the first that fits (animal, then person).
    enum class Kind { Auto, Quadruped, Humanoid };

    ModelRagdoll() = default;
    ~ModelRagdoll();
    ModelRagdoll(const ModelRagdoll&) = delete;
    ModelRagdoll& operator=(const ModelRagdoll&) = delete;
    ModelRagdoll(ModelRagdoll&& other) noexcept;
    ModelRagdoll& operator=(ModelRagdoll&& other) noexcept;

    // Goes limp from the instance's pose now, every body moving at `velocity`, `mass` kg in all. False (with `why`)
    // when the model has no skeleton either builder knows, or the physics made no ragdoll.
    bool start(ModelModule& models, IRagdollPhysics& physics, ModelModule::InstanceId instance, float mass, Kind kind = Kind::Auto,
               const glm::vec3& velocity = glm::vec3(0.0f), std::string* why = nullptr);
    // The animal's bone names for the next start() (another rig than the Quaternius farm animals'; khy/Ragdoll.h).
    void setQuadrupedBones(QuadrupedBones bones) { m_bones = std::move(bones); }
    // Its skeleton follows the bodies; a pull set with pull() acts. Once a frame.
    void update(float dt);
    // Pulls the body called `body` ("neck", "head", "pelvis"; khy/Ragdoll.h's names) towards `target` from now on
    // (call again to move the target). False when it has no such body.
    bool pull(const std::string& body, const glm::vec3& target, const RagdollPull& settings = {});
    // No more pulling: it lies where it is.
    void letGo() { m_pulled = -1; }
    // Ends the ragdoll; the instance's skeleton is its own again (its clips).
    void stop();

    // Whether it is limp now.
    bool active() const { return m_handle != 0; }
    // The body called `name`'s position now; false when there is none (or it isn't active).
    bool bodyPosition(const std::string& name, glm::vec3& out) const;
    // The bodies as built (names, sizes).
    const RagdollDesc& desc() const { return m_desc; }

private:
    ModelModule* m_models = nullptr;
    IRagdollPhysics* m_physics = nullptr;
    ModelModule::InstanceId m_instance = 0;
    uint32_t m_handle = 0;
    RagdollDesc m_desc;
    RagdollSkinBinding m_binding;
    int m_pulled = -1;
    glm::vec3 m_target{ 0.0f }, m_last{ 0.0f };
    bool m_lastSet = false;
    RagdollPull m_pull;
    QuadrupedBones m_bones;
};

} // namespace khy
