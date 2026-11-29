#pragma once

#include "khy/Animator.h"
#include "khy/CameraRig.h"
#include "khy/CharacterIk.h"
#include "khy/Locomotion.h"
#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"
#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <memory>
#include <optional>
#include <string>

namespace khy {
class Application;
struct AssetCatalog;
}

namespace khy_sandbox {

// Walk mode's player (Kees, 2026-09-28: "a 3rd person one where you are a
// character in a world"): a person you walk, run, jump and climb with on
// Jolt's character controller (khy::Locomotion), seen over the shoulder
// (khy::CameraRig, V for first person), animated from the Universal
// Animation Library clips with khy::CharacterIk on top: feet on the
// ground, and hands on whatever the sandbox puts in them (the bat's
// handle, the gun's grip).
//
// The same pieces as khy_demo's player (games/showcase), cut down to what a
// sandbox needs: no traversal clips, no split screen, no network.
// Without assets/animations/UAL1_Standard.fbx the body is a capsule drawn
// by the sandbox (body() is 0).
class Walker {
public:
    Walker() = default;
    ~Walker();
    Walker(const Walker&) = delete;
    Walker& operator=(const Walker&) = delete;

    // Adds the character at `feet`, facing `yaw` (degrees, the CameraRig's
    // convention: 0 looks along -Z). Loads the mannequin on first use.
    void begin(khy::Application& app, khy::RigidWorld& world, const glm::vec3& feet, float yaw);
    // Takes the character out of the world (Fly mode, shutdown).
    void end();
    bool active() const { return m_id != 0; }

    // A Synty person (an SK_ asset in `catalog`) wearing the UAL clips, or
    // "" for the mannequin. False if it can't be used (no skeleton).
    bool useCharacter(const khy::AssetCatalog* catalog, const std::string& asset);
    const std::string& character() const { return m_character; }

    struct Controls {
        glm::vec2 move{0.0f};     // stick / WASD, y forward
        glm::vec2 look{0.0f};     // degrees this frame (yaw, pitch)
        bool jump = false;        // pressed this frame
        bool sprint = false, walk = false, crouch = false;
        bool toggleView = false;  // first <-> third person
        float zoom = 0.0f;        // + = closer
    };
    // Moves the character, animates it and points the camera.
    void update(float dt, float alpha, const Controls& c, khy::Camera& camera);

    // Hands for this frame's pose (world space), applied in update(); a
    // hand without one follows the clip. Call before update().
    void hand(khy::CharacterIk::Side side, const glm::vec3& point, const std::optional<glm::vec3>& elbow = std::nullopt);
    // A one-off clip over the moves ("PickUp_Table", "Pistol_Shoot",
    // "Sword_Attack"): plays once, then back to walking. False if the
    // clip isn't in the set.
    bool playOnce(const std::string& clip, float speed = 1.0f);
    // Hold a pose while a tool is in hand ("Pistol_Idle_Loop"), "" = none.
    void holdPose(const std::string& clip);

    glm::vec3 feet() const;               // drawn position (smooth)
    glm::vec3 velocity() const;
    float facingYaw() const;              // degrees, the body's
    glm::vec3 facing() const;             // unit, horizontal
    void face(const glm::vec3& direction);
    void teleport(const glm::vec3& feet);
    // Thrown this way (m/s, added to how it moves now): a trampoline's bounce.
    void launch(const glm::vec3& push);
    // Where the shoulders are now (world), from the last pose; a fallback
    // above the feet before the first one.
    glm::vec3 shoulder(khy::CharacterIk::Side side) const;
    // The palm's transform (world) after the last pose, for holding things.
    bool palm(khy::CharacterIk::Side side, glm::mat4& out) const;
    khy::CameraRig& rig() { return m_rig; }
    bool firstPerson() const { return m_rig.mode == khy::CameraRig::Mode::FirstPerson; }
    khy::ModelModule::InstanceId body() const { return m_instance; }
    khy::RigidWorld::CharacterId id() const { return m_id; }

private:
    void loadMannequin();
    void buildAnimator();
    void animate(float dt);
    void applyIk(float dt);

    khy::Application* m_app = nullptr;
    khy::RigidWorld* m_world = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::RigidWorld::CharacterId m_id = 0;
    std::unique_ptr<khy::Locomotion> m_loco;
    khy::CameraRig m_rig;
    bool m_crouch = false;
    bool m_jump = false;

    khy::ModelModule::ModelId m_ual = 0;    // the UAL1 mannequin (and its clips)
    bool m_ualTried = false;
    khy::ModelModule::ModelId m_model = 0;  // what is drawn: the mannequin or a Synty person
    khy::ModelModule::InstanceId m_instance = 0;
    std::string m_character;
    khy::ModelData m_rigData;                 // the drawn model's bones + the UAL clips for them
    std::unique_ptr<khy::AnimationSet> m_set;
    std::unique_ptr<khy::Animator> m_anim;
    khy::CharacterIk m_ik;
    float m_modelYaw = 0.0f;                // turns the model to face -Z
    int m_stMove = -1, m_stCrouch = -1, m_stJump = -1, m_stFall = -1, m_stLand = -1;
    int m_stOnce = -1, m_stHold = -1;
    std::string m_onceClip, m_holdClip;
    std::vector<glm::mat4> m_lastBones;     // model space, after IK
    glm::mat4 m_lastWorld{1.0f};
    struct HandGoal { glm::vec3 point{0.0f}; std::optional<glm::vec3> elbow; bool set = false; };
    HandGoal m_hands[2];
    int m_handBone[2] = { -1, -1 };
};

} // namespace khy_sandbox
