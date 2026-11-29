#pragma once

#include "khy/AnimPlayer.h"
#include "khy/CharacterIk.h"
#include "khy/Mantle.h"
#include "khy/RigidWorld.h"
#include "khy/modules/ModelModule.h"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace khy {
class Locomotion;
} // namespace khy

namespace starter {

// The player's body: Quaternius' CC0 mannequin (assets/animations/
// UAL1_Standard.fbx, it ships with the engine) played by khy::AnimPlayer
// from what khy::Locomotion is doing, with khy::CharacterIk on top: feet
// flat on steps and slopes, a lean into speeding up and turning.
//
// Climbing onto a ledge is ALS-style (khy/Mantle.h, docs/LOCOMOTION_ALS.md):
// with the Universal Animation Library 2 (UAL2.fbx next to UAL1, or the
// pack in the asset folder) its ClimbUp_1m / ClimbUp_2m clips play, and
// the body follows a curve baked from each clip's own pelvis path, so the
// hands land on the edge. SafetyVault plays for vaults, the wall-run loops
// on walls. Without UAL2 the jump clips stand in and the hands go on the
// edge with IK (the look the engine had before).
//
// Your own character: put its file in assets/ and load it here instead;
// a humanoid with the usual bone names takes these clips as they are.
class PlayerBody {
public:
    PlayerBody();
    ~PlayerBody();
    // Loads the mannequin. False: it isn't there (draw something else).
    bool load(khy::ModelModule& models);
    bool loaded() const { return m_instance != 0; }
    // The mantles this body's clips were baked into: hand them to
    // Locomotion::Settings::mantles (null until load()).
    std::shared_ptr<const khy::MantleSet> mantles() const { return m_mantles; }
    // Every frame, after Locomotion::update: `feet` where the body is drawn
    // (RigidWorld::characterDrawPosition), `visible` false in first person.
    void update(const khy::Locomotion& loco, khy::RigidWorld& world, khy::RigidWorld::CharacterId id, const glm::vec3& feet, bool visible,
                float dt);

    // What the arms do on top of the walk (an upper-body layer from the
    // spine up, Quaternius' clips): nothing, a gun held low (Pistol_Idle),
    // a gun up to the eye (Pistol_Aim_Down/Neutral/Up blended by
    // `pitch`, degrees up), or both hands out on a tool (hands placed by
    // hand(): the jackhammer's handles).
    enum class Upper : uint8_t { None, GunLow, GunAim, Tool };
    void setUpper(Upper u, float pitchDegrees = 0.0f);
    // Plays once on the arms, then back to setUpper's: a shot's kick, a
    // throw (UAL2's OverhandThrow, else a cast), a press (Interact).
    enum class Once : uint8_t { Shoot, Throw, Place };
    void playOnce(Once what);
    // Called each frame between the clip and the IK with the posed bones
    // (model space) and the model's transform: the place to put held
    // things and the hands on them (hand()).
    std::function<void(const std::vector<glm::mat4>& bones, const glm::mat4& toWorld)> beforeIk;
    // Called each frame after the IK, before the pose is drawn: the place
    // to close the fingers round what the hands hold (khy::wrapFingers).
    std::function<void(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld)> afterIk;
    // The upper body bent forward from the waist this frame, `degrees`
    // spread over the spine (task 132e: leaning over a breaker whose
    // handles are lower or further than the arms reach standing up).
    // `rightWorld`: the body's right, the axis it bends round. Set it each
    // frame (0 = upright); the caller keeps it moving at human speed.
    void bend(float degrees, const glm::vec3& rightWorld) {
        m_bend = degrees;
        m_bendRight = rightWorld;
    }
    // The pelvis's point the spine bends round, and a shoulder (0 left,
    // 1 right), world, as drawn last frame; the arm's length (shoulder to
    // wrist, m). For working out how far to bend.
    glm::vec3 bendPivot() const;
    glm::vec3 shoulder(int side) const;
    float armLength(int side) const;
    float bendNow() const { return m_bendDrawn; }
    // The upper body leans into speeding up and turning (CharacterIk); off
    // while the hands hold something placed from the clip (a gun), so the
    // lean can't pull the hands off it.
    void setLean(bool on) { m_ik.settings().lean = on ? khy::CharacterIk::Settings{}.lean : 0.0f; }
    // A hand on a world point this frame (its palm), the elbow toward
    // `elbow`, turned to `rotation` (world).
    void hand(int side, const glm::vec3& point, const std::optional<glm::vec3>& elbow = std::nullopt,
              const std::optional<glm::quat>& rotation = std::nullopt);
    // The bones as drawn (model space, after the IK) and the model's
    // transform, for what the hands hold.
    const std::vector<glm::mat4>& bones() const { return m_bones; }
    const glm::mat4& toWorld() const { return m_toWorld; }
    const khy::ModelData* skinned() const { return m_models && m_model ? m_models->model(m_model) : nullptr; }

private:
    void bakeMantles();
    void animate(const khy::Locomotion& loco, float dt);
    void pose(const khy::Locomotion& loco, khy::RigidWorld& world, khy::RigidWorld::CharacterId id, float dt);
    khy::AnimState* clip(const char* name, bool loop);

    khy::ModelModule* m_models = nullptr;
    khy::ModelModule::ModelId m_model = 0;
    khy::ModelModule::InstanceId m_instance = 0;
    khy::ModelData m_rig; // UAL1's bones with every clip we use (UAL2's appended by bone name)
    std::unique_ptr<khy::AnimationSet> m_set;
    std::unique_ptr<khy::AnimPlayer> m_player;
    std::shared_ptr<const khy::MantleSet> m_mantles;
    khy::CharacterIk m_ik;
    float m_modelYaw = 0.0f; // turns the model to face -Z, like Locomotion's yaw 0
    // States (null = the clip isn't there).
    khy::AnimState *m_move = nullptr, *m_jump = nullptr, *m_fall = nullptr, *m_land = nullptr;
    khy::AnimState *m_vaultStandIn = nullptr, *m_climbStandIn = nullptr, *m_vault = nullptr;
    khy::AnimState *m_wallRunL = nullptr, *m_wallRunR = nullptr;
    khy::AnimState* m_mantleState[3] = { nullptr, nullptr, nullptr }; // by khy::MantleType
    // The arms' layer (1): masked from the spine up.
    khy::AnimState *m_gunLow = nullptr, *m_gunAim = nullptr, *m_shoot = nullptr, *m_throw = nullptr, *m_place = nullptr;
    Upper m_upper = Upper::None;
    float m_pitch = 0.0f;        // the arms' last aim pitch (degrees)
    float m_armsTarget = -1.0f;  // the weight the arms layer last faded towards (-1: none yet)
    khy::AnimState* m_once = nullptr; // playing once on the arms
    std::vector<glm::mat4> m_bones;
    glm::mat4 m_toWorld{ 1.0f };
    bool m_realMantle[3] = { false, false, false };                   // baked from a clip
    int m_spine[3] = { -1, -1, -1 };      // spine_01..03: the bend is spread over them
    int m_upperArm[2] = { -1, -1 }, m_lowerArm[2] = { -1, -1 }, m_handBone[2] = { -1, -1 };
    float m_bend = 0.0f, m_bendDrawn = 0.0f; // degrees asked for this frame, drawn last frame
    glm::vec3 m_bendRight{ 1.0f, 0.0f, 0.0f };
};

} // namespace starter
