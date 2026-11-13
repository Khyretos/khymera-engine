#pragma once

#include "kke/AnimPlayer.h"
#include "kke/CharacterIk.h"
#include "kke/Mantle.h"
#include "kke/RigidWorld.h"
#include "kke/modules/ModelModule.h"

#include <memory>

namespace kke {
class Locomotion;
} // namespace kke

namespace starter {

// The player's body: Quaternius' CC0 mannequin (assets/animations/
// UAL1_Standard.fbx, it ships with the engine) played by kke::AnimPlayer
// from what kke::Locomotion is doing, with kke::CharacterIk on top: feet
// flat on steps and slopes, a lean into speeding up and turning.
//
// Climbing onto a ledge is ALS-style (kke/Mantle.h, docs/LOCOMOTION_ALS.md):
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
    bool load(kke::ModelModule& models);
    bool loaded() const { return m_instance != 0; }
    // The mantles this body's clips were baked into: hand them to
    // Locomotion::Settings::mantles (null until load()).
    std::shared_ptr<const kke::MantleSet> mantles() const { return m_mantles; }
    // Every frame, after Locomotion::update: `feet` where the body is drawn
    // (RigidWorld::characterDrawPosition), `visible` false in first person.
    void update(const kke::Locomotion& loco, kke::RigidWorld& world, kke::RigidWorld::CharacterId id, const glm::vec3& feet, bool visible,
                float dt);

private:
    void bakeMantles();
    void animate(const kke::Locomotion& loco, float dt);
    void pose(const kke::Locomotion& loco, kke::RigidWorld& world, kke::RigidWorld::CharacterId id, float dt);
    kke::AnimState* clip(const char* name, bool loop);

    kke::ModelModule* m_models = nullptr;
    kke::ModelModule::ModelId m_model = 0;
    kke::ModelModule::InstanceId m_instance = 0;
    kke::ModelData m_rig; // UAL1's bones with every clip we use (UAL2's appended by bone name)
    std::unique_ptr<kke::AnimationSet> m_set;
    std::unique_ptr<kke::AnimPlayer> m_player;
    std::shared_ptr<const kke::MantleSet> m_mantles;
    kke::CharacterIk m_ik;
    float m_modelYaw = 0.0f; // turns the model to face -Z, like Locomotion's yaw 0
    // States (null = the clip isn't there).
    kke::AnimState *m_move = nullptr, *m_jump = nullptr, *m_fall = nullptr, *m_land = nullptr;
    kke::AnimState *m_vaultStandIn = nullptr, *m_climbStandIn = nullptr, *m_vault = nullptr;
    kke::AnimState *m_wallRunL = nullptr, *m_wallRunR = nullptr;
    kke::AnimState* m_mantleState[3] = { nullptr, nullptr, nullptr }; // by kke::MantleType
    bool m_realMantle[3] = { false, false, false };                   // baked from a clip
};

} // namespace starter
