// Mannequin: the cookbook's animation recipes on the UAL mannequin (khy/Mannequin.h finds it)
#pragma once

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/BodyShape.h"
#include "khy/Module.h"
#include "khy/modules/ModelModule.h"

#include <memory>

namespace khy {
class DynamicMeshRenderer;
class RigidBodyModule;
} // namespace khy

namespace cookbook {

// Animation recipes on a real skeleton (docs/cookbook/animation.md), using
// the mannequin from Quaternius' Universal Animation Library (CC0,
// assets/animations/UAL1_Standard.fbx):
//
//   - a walker going round a circle, its speed rising and falling, blended
//     idle -> walk -> jog by a 1D blend space (khy::Animator);
//   - a stander whose head turns to look at the camera (procedural look-at
//     on top of the idle clip), whose right hand reaches for a floating
//     orb (two-bone IK), and whose feet stay planted on a step (FootPlacer).
//
// Without the file (a trimmed checkout) the module logs why and does
// nothing.
class Mannequin : public khy::Module {
public:
    Mannequin();
    ~Mannequin() override;
    const char* name() const override { return "Mannequin"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;

    glm::vec3 standAt{ 3.0f, 0.0f, 1.0f };   // the stander's feet
    static constexpr float orbRadius = 0.06f; // the ball the hand reaches for (metres)
    glm::vec3 circleAt{ -11.0f, 0.0f, 9.0f }; // centre of the walker's circle
    float circleRadius = 3.0f;

private:
    void updateWalker(float dt);
    void updateStander(float dt);
    glm::vec3 orbPosition() const;

    khy::Application* m_app = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::RigidBodyModule* m_rigid = nullptr;
    khy::ModelModule::ModelId m_model = 0;
    const khy::ModelData* m_data = nullptr;
    std::unique_ptr<khy::AnimationSet> m_set;
    float m_turnToPlusZ = 0.0f; // degrees that turn the model to face +Z

    // The walker.
    khy::ModelModule::InstanceId m_walker = 0;
    std::unique_ptr<khy::Animator> m_walkAnim;
    float m_angle = 0.0f, m_speed = 0.0f, m_speedVelocity = 0.0f;

    // The stander.
    khy::ModelModule::InstanceId m_stander = 0;
    std::unique_ptr<khy::Animator> m_standAnim;
    khy::HumanArm m_armR;               // a person's arm: elbow, shoulder and wrist ranges
    khy::BodyShape m_body;              // the body's capsules: the arm never goes through it
    khy::BodyAvoidState m_armAvoid;
    khy::FootPlacer m_feet;
    int m_head = -1;
    glm::vec3 m_headForward{ 0.0f, 0.0f, 1.0f }; // the head's forward, in the head bone's own space
    glm::vec3 m_lookAt{ 0.0f }, m_lookVelocity{ 0.0f };
    float m_time = 0.0f;
    std::unique_ptr<khy::DynamicMeshRenderer> m_orb;
};

} // namespace cookbook
