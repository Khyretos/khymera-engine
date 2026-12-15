#pragma once

#include "khy/Animator.h"
#include "khy/JigglePhysics.h"
#include "khy/Module.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/ModelModule.h"

#if KHY_ENABLE_JOLT
#include "khy/HairRenderer.h"
#include "khy/RigidWorld.h"
#endif

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class OrbitCameraModule;
}

namespace khy_jiggle {

// Jiggle physics, two scenes (Tab switches, or KHY_JIGGLE_SCENE=jelly|body):
//  - Jelly: a strawberry jelly on a plate (khy::JellyBody) with balls
//    raining onto it; they dent it, it wobbles, and it throws them back.
//  - Body: Quaternius' Universal Base Characters woman (assets/bodies/ubc_female, CC0; KHY_JIGGLE_BODY=vitruvian for
//    the Vitruvian one) with soft-tissue bones
//    (khy::addHumanoidSoftTissue), jogging, jumping and stopping on UAL
//    clips, jiggling through khy::JiggleRig + khy::JiggleSkin. A twin
//    without jiggle can run alongside for comparison.
class JiggleDemoModule : public khy::Module {
public:
    const char* name() const override { return "JiggleDemo"; }
    bool drawsOnGlTier() const override { return true; } // meshes, spheres and the body through the RHI; no hair strands there (compute)
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void onCompute(const khy::ComputeContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;

private:
    enum class Scene : uint8_t { Jelly, Body };
    enum class Move : uint8_t { Idle, Walk, Jog, Sprint, Tour };
    struct Dancer {
        khy::ModelModule::InstanceId instance = 0;
        bool jiggle = false;
        glm::vec3 centre{ 0.0f }; // of its running circle
        khy::JiggleRig rig;
        khy::JiggleSkin skin;
    };

    void setScene(Scene s);
    void resetJelly();
    void dropBall(float radius, float height);
    void updateJelly(float dt);
    void setupBodies();
    void updateBodies(float dt);
    void jump();
    void squish();
    void defineInput();
    void buildPanel();
    khy::JiggleRig* jiggleRig();
    khy::JiggleSkin* jiggleSkin(); // the jiggling dancer's skin zones
    // Hair on the realistic body's bald head (khy::Hair, Jolt soft bodies).
    void findHead(const khy::ModelData& body);
    void buildHair();
    void updateHair(float dt);
    int m_sceneIndex = 0, m_moveIndex = 0; // the panel's view of m_scene / m_move

    khy::Application* m_app = nullptr;
    khy::ModelModule* m_models = nullptr;
    khy::OrbitCameraModule* m_camera = nullptr;
    Scene m_scene = Scene::Jelly;

    // --- jelly
    std::unique_ptr<khy::DynamicMeshRenderer> m_jellyMesh, m_plate, m_floor;
    std::unique_ptr<khy::SphereImpostorRenderer> m_spheres;
    khy::JellyBody m_jelly;
    std::vector<khy::JellyBody::Ball> m_balls;
    std::vector<glm::vec3> m_ballColors;
    std::vector<khy::SphereImpostorRenderer::Sphere> m_sphereScratch;
    bool m_rain = true;
    float m_rainTimer = 0.0f;
    float m_rainInterval = 0.7f;
    uint32_t m_rng = 0x9e3779b9u;
    double m_jellyMs = 0.0;
    int m_colorIndex = 0;
    int m_look = 0;
    float m_density = 1.0f, m_milkiness = 0.0f;
    bool m_translucent = true, m_fruit = true;

    // --- bodies
    bool m_bodiesReady = false;
    std::string m_bodyStatus;
    std::string m_characterName;
    khy::ModelData m_rig; // bones + retargeted clips of the reshaped character
    std::unique_ptr<khy::AnimationSet> m_animSet;
    std::unique_ptr<khy::Animator> m_anim;
    int m_stMove = -1, m_stJumpStart = -1, m_stJumpLoop = -1, m_stLand = -1;
    std::vector<Dancer> m_dancers;
    Move m_move = Move::Tour;
    float m_speed = 0.0f, m_angle = 0.0f;
    float m_jumpY = 0.0f, m_jumpV = 0.0f;
    bool m_airborne = false;
    float m_tourTime = 0.0f;
    bool m_showPoints = false;
    bool m_showTwin = false;
    bool m_follow = true;
    // Side view: the camera's yaw last set, and how far the player turned it.
    float m_sideYaw = 0.0f, m_sideYawOffset = 0.0f;
    bool m_sideViewSet = false;
    bool m_sideView = true;
    double m_jiggleUs = 0.0;
    float m_swing = 0.0f, m_stretchNow = 0.0f;
    khy::HumanoidSoftTissue m_tissue;
    // --- hair (the realistic body is bald)
    struct HeadShape {
        bool found = false;
        glm::vec3 centre{ 0.0f };            // bind pose, model space
        float radius = 0.0f;
        std::vector<khy::Vertex> scalp;      // the head's skin, to paint a cap under the hair
        std::vector<uint32_t> scalpIndices;
        glm::vec3 front{ 0.0f, 0.0f, 1.0f };   // where her face points, model space
        glm::vec3 torsoMin{ 0.0f }, torsoMax{ 0.0f }; // chest and breasts, model space: the hair lies on them
    } m_head;
    int m_hairStyle = 1, m_hairColour = 0; // kHairStyles (0 = bald), kHairColours
    glm::mat4 m_headBind{ 1.0f }, m_headNow{ 1.0f };
    // The head and chest bones the hair and its colliders follow (-1 = the
    // body stands still), and their rest pose (model space), inverted.
    int m_headBone = -1, m_chestBone = -1;
    glm::mat4 m_headRestInv{ 1.0f }, m_chestRestInv{ 1.0f }, m_chestNow{ 1.0f };
#if KHY_ENABLE_JOLT
    std::unique_ptr<khy::RigidWorld> m_world;
    khy::RigidWorld::HairId m_hair = 0;
    khy::RigidWorld::BodyId m_headCollider = khy::RigidWorld::kNoBody;
    struct Proxy { khy::RigidWorld::BodyId id; glm::vec3 pos; glm::quat rot; }; // neck, shoulders, back: rest pose, model space
    std::vector<Proxy> m_proxies;
    bool m_hairFresh = true; // just built: snap to her, don't sweep from the rest pose
    std::unique_ptr<khy::HairRenderer> m_hairDrawn;
    std::unique_ptr<khy::DynamicMeshRenderer> m_scalpCap;
    std::vector<glm::vec3> m_guides;
#endif
    khy::ModelModule::InstanceId m_staticBody = 0; // a body with no skeleton, standing
    size_t m_bones = 0, m_zones = 0;
    std::vector<size_t> m_breastZones; // which of the skin zones are her breasts (left, right)
    std::vector<size_t> m_gluteZones;  // which are her buttocks (left, right)
    // G262 r2: which solver bounces breasts and buttocks (KHY_JIGGLE_SOLVER=springs|jolt|femfx, or the panel).
    int m_solverIndex = 0;
    void setSolver(int index);
    // The stick test (KHY_JIGGLE_STICK=1): she stands, a stick passes across in front of her breasts, then behind her
    // buttocks, left to right and back, pressing in `m_stickDepth` (KHY_JIGGLE_STICK_DEPTH, metres). Push (the parts
    // feel it and bounce) or dent only (KHY_JIGGLE_STICK_MODE=dent): the skin dents, the parts don't move.
    bool m_stick = false, m_stickPush = true;
    float m_stickDepth = 0.018f, m_stickTime = 0.0f;
    std::vector<khy::JiggleCollider> m_stickNow;
    void updateStick(float dt, khy::JiggleSkin& skin);
    // The numbers line (G262 r2), every 2 s: the solver's cost and how far each part moved each way.
    struct Stats {
        float time = 0.0f;
        int frames = 0;
        double ms = 0.0, msMost = 0.0;
        glm::vec3 lo[2]{ glm::vec3(1e9f), glm::vec3(1e9f) }, hi[2]{ glm::vec3(-1e9f), glm::vec3(-1e9f) }; // breast, buttock (left ones)
        float press = 0.0f;
    } m_stats;
    void countStats(float dt, const khy::JiggleSkin& skin);
    // KHY_JIGGLE_TRACE: the front of her left breast (one skin vertex), to log how far the jiggle moves it from
    // where the animation alone puts it (bones and skin zone together: what is seen, G262).
    struct Probe {
        glm::vec3 pos{ 0.0f };
        int joints[4]{};
        float weights[4]{};
        bool ok = false;
    };
    Probe m_probe;
};

} // namespace khy_jiggle
